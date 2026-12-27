# Making mods

New here? [`ttmod new <id> <dir>`](quickstart.md) scaffolds a working
mod folder in seconds — start there, come back for depth.

Five ways, simplest first. Every way needs the framework installed once
([Install](install.md)) and a folder or `.zip` in the game's `mods/`.
After every launch, confirm in `logs/ttmod.log` — each way below tells
you the exact line to look for. General breakage help:
[Troubleshooting](troubleshooting.md).

All five share one manifest. Minimum that always works:

```json
{
    "id": "my.first.mod",
    "name": "My First Mod",
    "version": "1.0.0",
    "api": 1,
    "games": ["minecraft-story-mode:s1"]
}
```

`api` is the oldest framework you need (`1` unless you use newer
features; today newest is `7`). `id` is lowercase-with-dots, unique
across all your mods. If two installed mods share an id, **all**
instances are rejected (logged + shown in the menu as Blocked) —
rename one of them; there is no silent winner.

## Load phases (what runs when)

One launch, in order — author code only runs in phases 5–7:

1. **Profile gate** — unsupported builds idle with a log line; no
   mod code runs.
2. **Discovery + manifest validation** — bad manifests are skipped
   with logged reasons.
3. **Resolution** — dependencies, conflicts, duplicates, cycles;
   load order is topological (dependencies first).
4. **Cache sync** — packaged `.zip` mods are unpacked once.
5. **Native plugins** init in load order (export
   `ttmod_plugin_init`).
6. **Script entrypoints** run: `lua`/`luau` on TTMod's own VMs at
   framework init (the menu store already exists, so
   `ttmod.mods.list()` sees the current plan); `telltale-lua`
   (`game.lua`) entrypoints run later, on the game's own Lua
   states as they load.
7. **Per-launch reads** — config values are read at call time
   (`ttmod.config.get*`), so menu edits apply on next launch
   without restart of the game process beyond the usual one.

Editor note: code/config changes need a game restart to take
effect (mods load once per launch; enable/disable too).

## Way 1: replace game files (no code)

Override loose game files with your own bytes. The framework swaps them
at file-open time; the game never knows.

```text
mymod/
  manifest.json
  files/archives/_resdesc_50_German108.lua
```

```json
{
    "id": "mymod.german",
    "name": "My German resdesc mod",
    "version": "1.0.0",
    "api": 1,
    "games": ["minecraft-story-mode:s1"],
    "priority": 100,
    "files": {
        "archives/_resdesc_50_German108.lua": "files/archives/_resdesc_50_German108.lua"
    }
}
```

Left side = game path, right side = your payload (relative, no `..`).
Higher `priority` wins when two mods replace the same file (ties go to
the smallest id — deterministic, logged).

Confirm: `override: <game path> -> <your file>` in the log.
Watch out: only files the engine opens loosely can be replaced —
content served from an already-open archive handle bypasses this layer.
Details: `../runtime/resource-overrides.md`.

## Way 2: Lua script (recommended for logic)

Runs on the TTMod-owned Lua 5.4 VM at startup — never the game's Lua,
so you can't crash the engine from here. Per-mod environments: your
writes are invisible to other mods; `ttmod.*` is shared.

```text
mymod/
  manifest.json
  main.lua
```

```json
{
    "id": "my.lua.mod",
    "name": "My Lua Mod",
    "version": "1.0.0",
    "api": 1,
    "games": ["minecraft-story-mode:s1"],
    "runtimes": ["lua"],
    "entrypoints": {"lua": "main.lua"}
}
```

```lua
ttmod.log.info('my lua mod is alive')
```

Available today: `ttmod.log.info/warn/error(msg)` (logs `scripts: <msg>`),
`ttmod.version.string()`, `ttmod.config.get(key)` / `get_all()` /
`set(key, value)` (your own mod's config, schema-validated and persisted —
see the settings section below), `ttmod.mods.list()` / `mods.get(id)`, and
`ttmod.game.state()` (observed archive/episode counters; needs
`"game.read"`), `ttmod.game.on_script(name, lua_source)` (run game-Lua
when the named game script loads; needs `"game.lua"`),
`ttmod.ui.queue(chunk)` (run Lua on the game's own states; needs
`"game.lua"`), `ttmod.events.on("script_loaded", fn)` /
`ttmod.scheduler.after(seconds, fn)` / `every` / `ttmod.input.bind("f6", fn)`
(callbacks + cancel via off/cancel/unbind; run on the script pump thread),
`ttmod.game.get(key)` / `set(key, value)` (shared values also exposed to
game Lua hooks as `ttmod_kv_get/set`), `ttmod.apis.get(id)` / `apis.list()`
(declared native API versions; needs `"mods.read"`), and
`ttmod.fs.read(rel)` /
`fs.write(rel, data)` (files inside your own mod folder; needs
`"filesystem.read"` / `"filesystem.write"`) — `mods.*` needs
`"permissions": ["mods.read"]` in your manifest, else the call fails
with `mods.read not granted`. Sandbox: base/table/string/math/utf8
only — no `os`, `io`, `package`, `debug`, file loading. Memory capped
at 256MB per VM. Working example: `examples/hello-lua/`.

Confirm: `scripts: my lua mod is alive` and `scripts: 1 ran, 0 failed`.
Failures show on the mod's in-game details screen as a
`Blocked: <file:line: message>` row — that row is your debugger.
Watch out: there is no scene/dialogue API and no access to the game's
own Lua state from here — that's Way 4.
Details: `../runtime/lua.md`.

## Way 3: Luau script

Same deal as Way 2, plus gradual-typing annotations, `+=`,
`continue`, backtick string interpolation, and `table.freeze/clone`.
Some authors prefer it; the framework treats both identically
(same registry, same `ttmod.*`, same sandbox shape plus Luau's own
`getfenv`/`setfenv` denial).

```json
{
    "id": "my.luau.mod",
    "name": "My Luau Mod",
    "version": "1.0.0",
    "api": 1,
    "games": ["minecraft-story-mode:s1"],
    "runtimes": ["luau"],
    "entrypoints": {"luau": "main.luau"}
}
```

Working example: `examples/hello-luau/`.
Details: `../runtime/luau.md`.

## Way 4: game Lua, `game.lua` (advanced)

Runs **on the game's own Lua states** (engine + menu worlds, separate
globals each). This is the only script path that can touch game
behavior directly — and the only one that can break the game, so the
rules are strict:

- Entry runs once per world: write idempotent code, guard with a
  `_TTMOD_LOADED` global — double side effects are your bug.
- Never block, never yield, never touch Lua from another thread.
- No return channel: debug with `ttmod_menu_log(s)` on menu states
  (lands in the log as `menumods-lua:`); engine-state failures vanish
  silently, same as the engine's own tolerance.

```json
{
    "id": "my.game.mod",
    "name": "My Game Mod",
    "version": "1.0.0",
    "api": 1,
    "games": ["minecraft-story-mode:s1"],
    "runtimes": ["telltale-lua"],
    "entrypoints": {"telltale-lua": "game.lua"}
}
```

Working example: `examples/hello-telltale/`. For wrapping functions that
are defined by a later script (e.g. `Menu_Main_Play` from
`Menu_Main.lua`), register callbacks in `TTMOD_SCRIPT_HOOKS["<lowercase
script>.lua"]` — see `docs/runtime/lua.md` ("Script-load hooks") and
`examples/menu-watch` / `examples/play-logger`. Details:
`../runtime/lua.md` ("Telltale-lua mods").

## Way 5: native plugin, C DLL (advanced)

Full native code: file/event observation, UI chunks, and registering
new `ttmod.*` functions that Ways 2–3 can call. x86 only (MCSM1 is
32-bit; the loader rejects anything else). Your DLL exports:

```c
int ttmod_plugin_init(const ttmod_host* host);
```

Return 0. Check `host->api_version` before touching newer fields;
append-only ABI, v7 current (`queue_ui_chunk` for UI chunks,
`register_api` / `register_api2` for script bindings). `host->log` works anytime, any
thread. Every load logs a WARNING that native code runs wild — that
is the trust model, stated openly.

```json
{
    "id": "my.native.mod",
    "name": "My Native Mod",
    "version": "1.0.0",
    "api": 1,
    "games": ["minecraft-story-mode:s1"],
    "plugin": "plugins/mymod.dll",
    "arch": "x86"
}
```

Confirm: `plugins: <id> validated` and `plugins: <id> initialized
(rc=0)`. Zero `plugins:` lines = the declared path is wrong; a
`plugins/` folder with no `"plugin"` key loads as resource-only,
silently.
Details: `../runtime/native-abi.md`.
Working examples: `examples/mixed-demo/` (smallest useful plugin:
registers a `ttmod.native` function Lua can call) and
`examples/menu-theme/` (a fuller plugin reading a config file).
Full index with expected log output: `examples/README.md`.

## Shared: one mod, several ways

A single mod may ship any combination (`plugin.dll` + `main.lua` +
`game.lua` + `files/`). One init pass runs each part through its own
runtime in plan order; runtimes never share objects — native code and
Lua meet only through events, the chunk queue, and registered
bindings.

## Shared: settings your users can change

Add a `"config"` schema and the Mods menu builds the settings screen
(bool/int/float/string/enum/color rows); values land in
`config/<your-id>.json`, missing entries fall back to your defaults.
Never write that file yourself — the framework owns it.

```json
{
    "id": "my.themed.mod",
    "name": "My Themed Mod",
    "version": "1.0.0",
    "api": 1,
    "games": ["minecraft-story-mode:s1"],
    "config": [
        {"key": "accent", "type": "color", "label": "Accent color", "default": "#E0A040"}
    ]
}
```

Types: `bool` `int` (`min`/`max`/`step`) `float` `string` `enum`
(`options`) `color` (`#RRGGBB` — the menu row opens a 16-swatch palette
instead of a text box). Enable/disable stays in framework-owned
`config/mods.json` — never write it yourself. Effective rule, one
query everywhere: manifest `enabled` is the default, `config/mods.json`
wins when present (logged as `Skipped: <id>: disabled`).

## Shared: dependencies, enable/disable, packaging

- `"depends": [{"id": "base.mod", "version": "2.0"}]`,
  `"conflicts": ["rival.mod"]` — unmet means skipped with a logged
  reason. Add `"optional": true` for a soft dependency (warns in the
  menu, still loads) and `"reason": "…"` to explain either in plain
  words. Optional `"license"`, `"authors"`, `"homepage"`, `"icon"`
  fields are shown in the Mods menu. Details:
  `../runtime/mod-deps.md`.
- Ship `"enabled": true`; users override in `config/mods.json`
  without touching your files. Test both states.
- Ship it: develop as an unpacked folder (no repackaging loop), then
  `ttmod package create mymod/ mymod.zip` for a deterministic,
  validated ZIP. Drop the folder or the `.zip` into `mods/` — same
  system. Details: `../runtime/mod-packages.md`.

## What doesn't exist (so you don't go looking)

Scene/character/dialogue APIs, archived-script overrides (the engine
reads those past the file layer), general Lua-value APIs beyond the
documented `ttmod.*`, MCSM Season 2 support (profile defined, not
implemented — see `docs/games/mcsm2.md`). Policy for what gets added and
why: `../runtime/api-policy.md`.
