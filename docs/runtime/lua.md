# Lua / script runtimes (shipped: TTMod Lua VM, Luau VM, telltale game.lua)

> **Writing a script mod?** Start at
> [TTMod Lua mods](#ttmod-lua-mods-pr-30-wiring--the-recommended-scripting-path)
> below for the API surface, permissions, and guarantees. The
> sections above it are the engineering record (what was proven,
> in what order) — useful archaeology, not the API contract.
> Manifest fields: [manifest.md](manifest.md).

## What is proven
> 2026-10-01 update: the in-game Mods menu SHIPPED using this bridge -
> Menu_Add wrapper + Lua screens live in the game's menu state. All verified
> idioms, the four-round bug history, and the offline decrypt/disasm pipeline
> are consolidated in `docs/runtime/in-game-mod-menu.md`.

- Lua 5.2.3, statically linked in the exe. No Lua module, imports, or API
  symbols (stripped); version/env strings only.
- All loose scripts are encrypted bytecode (`\x1bLEo`); stock Lua signature
  absent. Authoring new scripts needs the decrypt/build path (TTG-Tools
  documents it externally, GPL - not reused in-core).
- Resdesc substitution works (valid bytes consumed; corrupt bytes silently
  tolerated). See `docs/research/runtime/lua-pipeline.md`.
- Safe seams: CreateFileW IAT hook (file-level observation + override),
  late MinHook installs (timing matters - init-time detours on game code
  hang Wine; +2s installs work).

## Mod-facing surface today
- Resource-only script replacement via M5 (`files: {"archives/x.lua": ...}`).
- ABI v5 `queue_ui_chunk`: plugins queue a Lua source chunk that runs on the
  game's script thread at the next script-resource load (results/errors are
  invisible to the plugin; queue holds 16). Chunks can call
  `ttmod_menu_log(...)` to trace into `ttmod.log`.
- ABI v6/v7 `register_api` / `register_api2`: native plugins register
  functions callable from TTMod Lua and Luau as
  `ttmod.native["<plugin-id>"].<name>` (v7 adds a declared API version
  string surfaced via `ttmod.mods.get(...).apis`). Values cross by value
  for nil/bool/number/string; see `native-abi.md`.

## Thread context (observed)
- Framework init: dedicated init thread at process attach.
- Resource loads (incl. scripts): game loader thread(s); hook callbacks must
  stay reentrancy-guarded (TLS) and non-blocking - current implementation is.

## Limitations
- Archived scripts bypass CreateFileW (engine-internal reads).
- No script error surfacing beyond engine tolerance (corrupt resdesc ignored).
- No caching behavior characterized (no cache files observed).
- Script security model Unknown - treat mod scripts as fully trusted code.

## Next
General `onScriptLoaded`-style events beyond resdesc/archive opens, and
richer Lua-value APIs on top of the v5 chunk queue. M7 file/resdesc/archive
open events already ship (`events.cpp`, ABI v2); the late-install detour
timing result below is what the shipped bridge uses.

## Telltale-lua mods (PR 32, advanced)

A mod whose manifest declares the `telltale-lua` runtime with an
`entrypoints.telltale_lua` game.lua runs ON the game's own Lua states -
not the TTMod VM. At init, the loader queues each surviving mod's source
(ModPlan order; safe-mode/disabled/blocked excluded by construction)
through the v5 chunk queue: it executes on the game script thread at the
next script load, plus the menu-state replay. Consequences, stated
plainly:

- The entrypoint runs once per Lua world (engine drain + menu replay),
  with separate globals each time. Write idempotent entrypoints
  (guard with a `_TTMOD_LOADED` global) - double side effects are the
  author's bug, not the loader's.
- No return channel: results/errors are invisible to the framework.
  Debug via `ttmod_menu_log(s)` on menu states; engine-state failures
  vanish into engine tolerance (same as corrupt resdesc).
- Game-thread rules apply: never block, never yield, never touch Lua
  from another thread. No raw `lua_State*` is exposed to normal mods -
  there is nothing to hold.
- Missing/unreadable entrypoint or a full queue is a Bridge diag event
  (`entrypoint-unreadable`, `entrypoint-dropped`), not a crash.
- Treat mod game.lua as fully trusted code (same as the engine's own
  scripts); there is no sandbox on this path by design.

### Script-load hooks (`TTMOD_SCRIPT_HOOKS`)

`game.lua` runs at the first script load of each Lua world, BEFORE scripts
such as `Menu_Main.lua` define their globals — a wrappable function like
`Menu_Main_Play` does not exist yet at entry time. To act once a specific
game script has loaded (its globals now exist), register a callback in the
plain Lua table `TTMOD_SCRIPT_HOOKS`, keyed by the script's **lowercase
basename** (e.g. `"menu_main.lua"`, `"menu.lua"`, `"_engine.lua"`):

```lua
TTMOD_SCRIPT_HOOKS = TTMOD_SCRIPT_HOOKS or {}
local hooks = TTMOD_SCRIPT_HOOKS["menu_main.lua"] or {}
hooks[#hooks + 1] = function()
    if _TTMOD_MYMOD_ARMED then return end
    _TTMOD_MYMOD_ARMED = true
    local orig = Menu_Main_Play
    Menu_Main_Play = function(...)
        if ttmod_menu_log then ttmod_menu_log("mymod: Play clicked") end
        return orig(...)
    end
end
TTMOD_SCRIPT_HOOKS["menu_main.lua"] = hooks
```

- The loader dispatches after `ScriptManager::LoadResource` returns on that
  state (script's globals are defined), on the game thread, through the
  bridge's balanced-stack pcall runner. For each loaded `.lua` script, the
  callbacks in `TTMOD_SCRIPT_HOOKS["*"]` run first (observer for every
  script), then those in `TTMOD_SCRIPT_HOOKS["<basename>.lua"]`; each
  callback receives the lowercase basename as its first argument.
- TTMod Lua/Luau mods can register game-Lua hooks without writing
  `game.lua`: `ttmod.game.on_script("menu_main.lua", "Menu_Main_Play = ...")`
  (needs `"permissions": ["game.lua"]`) queues that function into the hooks
  table above at init.
- Per-state table: each Lua world has its own `TTMOD_SCRIPT_HOOKS`; game.lua's
  once-per-state entry registers it for that state. Keys are case-sensitive
  lowercase basenames (C++ normalizes the engine path).
- Callback errors log `lua: script-hook chunk ... err=...` in `ttmod.log`.
  Inside a callback, wrap risky engine calls in `pcall`/`xpcall` when the
  state provides them; states are bare (no `ipairs`, `type`, `table`,
  `tostring`). If `pcall` is absent a throwing callback aborts the remaining
  callbacks for that script on that state.
- No arguments/return value. Hooks are read-only from the framework's view;
  what you mutate (globals, functions) is your mod's responsibility.
- Working examples: `examples/menu-watch/game.lua` (wraps `Menu_Main`) and
  `examples/play-logger/game.lua` (wraps `Menu_Main_Play`).
- Debug: `TTMOD_SCRIPT_HOOK_LOG=1` env var logs `lua: script-hook
  key=<basename>` for every dispatched game script (off by default; useful
  for finding the key you need).

## TTMod Lua mods (PR 30 wiring — the recommended scripting path)

A mod whose manifest declares the `lua` runtime with an
`entrypoints.lua` main.lua runs on the **TTMod-owned Lua 5.4 VM** —
never the game's states. At framework init (after plugins, before the
menu), the loader replaces the Null placeholder with a real VM and runs
every enabled Lua mod's entrypoint in its own environment (PR 17):
writes are invisible to other mods, `ttmod.*` is shared.

- Entry API today: `ttmod.log.info(msg)` / `ttmod.log.warn(msg)` /
  `ttmod.log.error(msg)` → `logs/ttmod.log` as `scripts: <msg>` at the
  matching level; `ttmod.version.string()` → framework version;
  `ttmod.config.get(key)` / `ttmod.config.get_all()` /
  `ttmod.config.set(key, value)` → the **calling mod's own** config
  (schema from its manifest, values persisted in `config/<id>.json`,
  validated by the same rules as the Mods menu; unknown keys fail
  structured, no permission needed since it can only ever touch the
  caller's own file);
  `ttmod.mods.list()` / `ttmod.mods.get(id)` → installed-mod rows
  `{id, version, enabled, has_plugin, packaged, recommend, license,
  authors, homepage, update_url, apis}` (`recommend` = soft-dependency
  notice or ""; `apis` = declared native API versions from
  `register_api2`, name → version; get returns nil for unknown ids) - **gated**: the calling mod's manifest must declare
  `"permissions": ["mods.read"]`, else the call fails with
  `mods.read not granted` (PR 17 per-env capability filtering; outside
  an entrypoint run, framework code is trusted);
  `ttmod.game.state()` → passive observed-state snapshot `{episodes,
  archives, resdesc, saves, others, save_dir}` (same tracker the plugin
  ABI reads; counters are whatever had been observed by call time) -
  **gated** on `"game.read"`;
  `ttmod.ui.queue(source)` → queue a Lua chunk into the **game's** Lua
  states (the native `queue_ui_chunk` bridge; drains at the next script
  load per state, replayed on captured states - a chunk can only touch
  globals that exist on the state that drains it) - **gated** on
  `"game.lua"` (telltale-lua-class power);
  `ttmod.game.on_script(name, lua_source)` → register game-Lua source to
  run when the named game script loads (after `LoadResource`, globals
  defined; `name` is the lowercase basename like `"menu_main.lua"`).
  Same `game.lua` gate; sugar over `TTMOD_SCRIPT_HOOKS` below;
  `ttmod.events.on("script_loaded", fn)` → callback gets the lowercase
  script basename whenever any game `.lua` script loads; returns a token
  for `ttmod.events.off(token)`. Any event name works; built-in gameplay
  events: `script_loaded`, `menu_shown`, `play_clicked`, `exit_clicked`,
  `saves_opened`, `options_opened`, `store_opened`,
  `episode_select_opened`, `episode_start`, `scene_changed`,
  `scene_hidden`, `save_slot_changed`, `choice_made` (best-effort);
  `ttmod.events.emit(name, value)` fires a custom event to all
  `events.on` subscribers (inter-mod signalling); callbacks run on the
  script pump thread; `ttmod.scheduler.after(seconds, fn)` /
  `every(seconds, fn)` → timer callbacks (token for
  `ttmod.scheduler.cancel(token)`); `ttmod.input.bind(key, fn)` → hotkey
  on key-down (single keys or combos like `"ctrl+f6"`; supports `f1`..`f12`,
  `a`..`z`, `0`..`9`, `space`, `enter`, `esc`, `tab`, `shift`, `ctrl`,
  `alt`, arrows, `mouse1`..`mouse5`; fires only while the game window is
  foreground; token for `ttmod.input.unbind(token)`);
  `ttmod.input.is_down(key)` → true while the key/combo is held;
  `ttmod.ui.menu_button(label, fn)` → adds a button row to the Mods menu
  (fn runs when clicked; token for `ttmod.ui.remove_button(token)`);
  `ttmod.game.get(key)` /
  `ttmod.game.set(key, value)` → shared game values (strings; numbers/
  booleans stored as text) also readable/writable from game Lua hooks as
  `ttmod_kv_get("key")` / `ttmod_kv_set("key", "value")`; built-in
  gameplay state keys (updated by the built-in game hooks and also exposed
  as `ttmod.game.state().screen/.last_scene/.episode/.choice/.save_slot`):
  `state.screen`, `state.last_scene`, `state.episode`, `state.choice`,
  `state.save_slot`; game Lua hooks can also report events with
  `ttmod_emit(name, value)`; callbacks run on the script pump thread (not
  the game thread; never block); `ttmod.apis.get(id)` / `ttmod.apis.list()` → declared native API
  versions per installed mod (`name -> version`; get returns nil for an
  unknown id, list includes mods with at least one declared API) - **gated**
  on `"mods.read"`;
  `ttmod.fs.read(rel)` / `ttmod.fs.write(rel, data)` → files inside the
  **calling mod's own** effective dir only (relative paths validated by
  core rules, 1MiB caps, parent dirs auto-created on write) -
  **gated** on `"filesystem.read"` / `"filesystem.write"`.
  Memory is capped at 256MB per VM
  (approximate check at budget cadence); instruction budget
  is the backend default. Mod identity/schema for all of the above
  comes from the owner's prepared `ModPlan`, not the menu store.
- Script failures surface on the mod's in-game details screen as a
  `Blocked: <file:line: message>` row and in the log
  (`scripts: <id> failed: ...`); success logs `scripts: N ran, M failed`.
- Safe mode: no VM is created, every Lua mod reports a Backend failure
  (truthful, no silent skips).
- Plugin-registered bindings (ABI v6) are installed before entrypoints
  run, on BOTH script VMs: `ttmod.native["<plugin-id>"].<fn>` is
  callable from Lua and Luau mods alike.
- Luau is wired too (since the PR 31 link-in): Luau mods run on the
  TTMod-owned Luau VM, same registry, same bindings, same envs. See
  `examples/hello-luau`.
- See `examples/hello-lua` for the minimal working mod.

**CONFIRMED IN-GAME (user session, 2026-10-15, release 0.13.0):** the
full chain logged on one launch - `script VM live`, `scripts: hello
from TTMod Lua`, `scripts: 1 ran, 0 failed`, hello-lua listed in the
in-game Mods menu, hello-telltale running on the game's Lua states
(once per state - 5 worlds that session, per the documented
per-world semantics), and PR 24 diag events for the native plugin.
Script mods are live, not claimed. `ttmod.config.get/set` confirmed
in-game 2026-12-11 (hello-lua: default 3 → set 4 → persisted
`config/hello.lua.json`); `get_all`/`mods.get`/`game.state`/`log.warn`
confirmed same day (plan-sourced rows, persisted across launches).
`ttmod.fs.read/write` confirmed same day (own-dir write + readback);
`ttmod.ui.queue` confirmed draining on game states (target-global
presence is drain-state-dependent).

## Mixed-runtime mods (PR 33)

One mod may ship all three runtimes (`plugin.dll` + `main.lua` +
`game.lua`); one init pass runs each part through its own runtime in
ModPlan order: native init, game.lua queue, TTMod-Lua run (shared VM,
per-mod env). Runtimes never share objects - native code and Lua meet
only through events, the chunk queue, marshaled values, and
`GameObjectHandle`s. TTMod-Lua failures record `ModRunStatus`s that
surface as menu warnings (`Blocked:` rows). Native script-API
registration shipped with ABI v6 (PR 34). Per-env capability filtering
gates `ttmod.mods.list` on the calling mod's manifest today
(`mods.read`); extending it to native-registered bindings is future work.
