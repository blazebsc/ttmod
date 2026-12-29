# MODLOG — TTMod (Minecraft: Story Mode)

Working journal for the framework. Durable engine findings live in
[`docs/research/telltale-engine.md`](docs/research/telltale-engine.md) (drafted
2026-12-01 as a field note for the
[universal-modder](https://github.com/rehan-remade/universal-modder) knowledge
base — local in `../universal-modder/knowledge/games/minecraft-story-mode/`;
PR opened 2026-12-11 as
[rehan-remade/universal-modder#568](https://github.com/rehan-remade/universal-modder/pull/568),
pending review). This file holds the
**live state and next steps**, not a second copy of the findings.

## Where things are

| Thing | Path |
|---|---|
| Project repo | `ttmod/` (own git, pushed to github.com/blazebsc/ttmod) |
| Game install | `../Minecraft - Story Mode/` (never commit, never release) |
| Toolkit | `../universal-modder/` (own git); `um` on PATH |
| Offline work | `/tmp/opencode/` — extracted archives, TTK harness, decompiles |
| Mod logs | `../Minecraft - Story Mode/logs/ttmod.log` (**appends** across runs) |

Isolate the last run, always:

```sh
cd "Minecraft - Story Mode"
awk '/TTMod framework v/{buf=""} {buf=buf $0 "\n"} END{printf "%s",buf}' logs/ttmod.log
```

## Current state

- Version **0.17.11** (2026-12-29; cross-platform packaging — Windows/Linux/
  macOS/Android, CLI `ttmod android` export with improved shim, macOS universal
  CLI CI/release asset, platform docs, real-phone Android proof, root-script
  package fix; tag push publishes through `.github/workflows/release.yml`),
  plugin ABI **v7**,
  native tests green (44/44), win32 gate green.
- Working in the real game: mod discovery, enable/disable, per-mod config,
  resource overrides, in-game Mods menu (list → details → config rows,
  paging, profiles, update check), config-driven label tinting,
  GameBanana/Nexus foreign auto-import (loose + resdesc packages),
  managed resdesc install (BoundBreaker/CE-style mods), skin converter
  (all six appearances verified in-game).
- Platform matrix: Windows native; Linux via Proton (same Win32 DLLs) +
  native CLI; macOS universal CLI (CI) and Win32 loader via Wine/CrossOver
  wrapper; Android patched-bundle `.mod` export (`ttmod android`) proven on
  real Galaxy S23 Ultra for Lua/config/resource-set mods. See
  `docs/user/platforms.md`.

## 2026-12-29 cross-platform packaging: Windows/Linux/macOS/Android (0.17.11)

- **`ttmod android <moddir|mod.zip> [--out DIR] [--allow-skip-plugin]`**
  (C++ CLI, no Python needed): emits patched-loader `.mod` with `mod.json`,
  `lang/english.json`, `lua/main.lua`, optional `resources/` + generated
  `_resdesc_50_<Folder>.lua`. Inputs can be unpacked folders or TTMod `.zip`
  packages (extracted to temp). Native plugins rejected unless
  `--allow-skip-plugin` (script/resource parts kept); Luau/telltale-lua
  skipped with warnings.
- Android shim improvements: manifest config schema defaults seeded into
  `MCSM.ReadSettings` tables (persisted across launches); `mods.get/list`
  matches original TTMod ids against Android's sanitized ids; `events`,
  `scheduler`, `input`, `ui`, `fs`, `game.get/set`, `apis` are in-memory or
  safe no-ops instead of hard errors (so session-tracker/hello-lua run);
  `native` still errors if called (and plugins are dropped).
- **Real device proof** (Galaxy S23 Ultra, Android 17 arm64, patched S1 base
  APK installed): `HelloLua.mod` + `ConfigShowcase.mod` -> `2 mod(s)
  installed, 2 script(s) run`, config persisted `{"level":4}` in
  `Mods/HelloLua/settings.json` and read back `level before=4` next launch;
  `SessionTracker.mod` loads; resource-only `ResProbe.mod` registered
  `1 resource description(s)` (3 total). Emulator's empty-`MCSM_MODS` quirk
  is device-specific and did not occur on the phone.
- **Fixed `package create` dropping every root Lua entrypoint**: `wanted_top`
  omitted `main.lua`/`game.lua`/`main.luau` (release example zips shipped only
  `manifest.json`!). Root `.lua`/`.luau` files now included; test_package
  covers it. Release `examples/*.zip` regenerated with code.
- macOS: CI `macos-14` job builds/tests universal CLI
  (`x86_64;arm64`), release workflow builds/uploads
  `ttmod-cli-<ver>-macos-universal`; `templates/_shared/ttmodw` selects
  macOS vs Linux asset; no native S1 macOS runtime (32-bit dead end) — docs
  route Win32 build through Wine/CrossOver, Linux via Proton.
- Docs: new `docs/user/platforms.md` (matrix, macOS/Android steps, Android
  shim subset, honest limits); `install.md`, `README.md`, `offline-tools.md`,
  `android-patched-bundle.md` updated with vanilla OBB dump findings
  (Android Lua plain bytecode, d3dtx/d3dmesh format differences, Adreno set).
- Tests 44/44 (new `cli_android`: structure, resources, zip input, plugin
  rejection, Lua 5.1+5.2 shim execution with mock MCSM); win32 gate green.

## 2026-12-28 deep generator pack + useful mods (0.17.10)

- `ttarch_rotate_names` now takes optional prefix/suffix filters (only
  matching entries rotate); `ttarch_replace_entries` preloads payload files
  once and writes large TTCZ results stored; `ttarch_swap_entries` reads
  inner once. CLI `archive rotate-names <archive> <shift> <out> [suffix]`;
  cli_check covers suffix-filtered rotation. Real Menu_txmesh rotation:
  168 MB output in 0.8s.
- Deep content plugin examples (all use the shared `examples/_shared/deep_gen.hpp`;
  rebuild from the player's own archives into files/archives, no game content):
  - `voice-clone`: maps every Ep1 voice ID to one FSB5 payload.
  - `texture-roulette`: rotates `.d3dtx` names in Menu_txmesh.
  - `pink-out`: replaces every Menu_txmesh `.d3dtx` with one solid-magenta
    BGRA payload (header borrowed from an existing 128x128 BGRA texture).
  - `mesh-clone`: maps every Ep1 txmesh `.d3dmesh` to one small mesh payload.
  - `char-roulette`: rotates `skM1_*.prop` names in Minecraft101_data.
- Useful mods:
  - `save-backup` plugin: copies `Documents\Telltale Games\Minecraft - Story Mode`
    to `<mod>/backups/<timestamp>/` every launch, keeps newest 5.
    Live headless: "backed up 696 file(s), 261375 bytes".
  - `screenshot-hotkey` plugin: F12 captures foreground game client area to
    `<game>/screenshots/screenshot-<ts>.bmp` (GDI BitBlt).
  - `mods-menu-hotkey` Lua: F10 queues `Menu_Mods()` on a menu state.
  - `session-tracker` Lua: launches/plays/seconds counters in config,
    30s timer tick, "Session Stats" Mods-menu button. Live headless:
    launch #1, config persisted.
- Live headless with useful mods: 12 scripts ran 0 failed; backups dir
  created; screenshot watcher armed.
- Not done from the earlier wishlist: ABI v8/modpack/catalog metadata,
  D3DTX/PNG converter tool, landb/dlog string editor.

## 2026-12-28 deep content generators: voice + model swap (0.17.9)

- Core `ttarch_swap_entries` (swap payloads of two entries, recompute row
  offsets/sizes; large TTCZ inputs written as TTCN stored for speed) and
  `ttarch_rotate_names` (rotate entry-name pointers among rows; data
  untouched); CLI `archive swap` and `archive rotate-names`; cli_check
  covers both on FakeA fixture. Real `Minecraft101_data.ttarch2` swap
  measured 0.65s (78 MB stored output).
- `examples/voice-gremlin`: plugin reads the player's own
  `archives/MCSM_pc_Minecraft101_voice.ttarch2` (FSB5 voice samples inside
  TTCN stored), rotates entry names by 1 into mod files/archives (43 MB),
  manifest files{} overrides the archive: every voice line ID now plays a
  different line. No game content shipped or modified in place.
- `examples/model-chaos`: plugin swaps `skM1_jesse.prop` <-> `skM1_axel.prop`
  and `skM1_jesse.skl` <-> `skM1_axel.skl` in the player's own
  `Minecraft101_data.ttarch2` into mod files/archives (78 MB), overridden
  via files{} (Jesse model -> Axel). No game content shipped.
- Live headless proof with both installed: plugins initialized rc=0,
  payloads regenerated, resolver logged `mods: model.chaos indexed` /
  `mods: voice.gremlin indexed`, and override lines served for both
  archives. Test mods removed afterwards.
- Wacky examples from 0.17.8 remain (menu-gremlin, auto-play, chaos-button,
  hotkey-chaos, echo-pocalypse, scene-shouter); examples/README updated.

## 2026-12-28 gameplay events/state, UI rows, input polish, wacky mods (0.17.8)

- Built-in game-Lua hooks (`kBuiltinGameEvents`, installed on every captured
  state via menumods_register) wrap known engine functions after each
  script load and emit gameplay events: menu_shown, play_clicked,
  exit_clicked, saves_opened, options_opened, store_opened,
  episode_select_opened, episode_start, scene_changed, scene_hidden,
  save_slot_changed, choice_made (best-effort PlayerChoice_Get). They also
  mirror `state.screen`, `state.last_scene`, `state.episode`, `state.choice`,
  `state.save_slot` into the shared KV; `ttmod.game.state()` now includes
  `screen`, `last_scene`, `episode`, `choice`, `save_slot`.
- `ttmod_events` generic: any `ttmod.events.on(name, fn)` accepted;
  `ttmod.events.emit(name, value)` for inter-mod signalling; game Lua
  `ttmod_emit(name, value)` C closure; pump dispatches all events.
- UI API: `ttmod.ui.menu_button(label, fn)` adds a button row to the Mods
  list; `remove_button(token)` removes it; click bridges via
  `ttmod_menu_ui_click` + `ttmod_ui_rows` literal injected on refresh.
- Input polish: combos (`ctrl+f6`), mouse buttons (mouse1..5), focus gate
  (only while game window foreground), `ttmod.input.is_down(key)`.
- Content: `ttmod archive extract-all <ttarch2> <dir>` (path-safe).
- Wacky examples added: menu-gremlin, auto-play, chaos-button,
  hotkey-chaos, echo-pocalypse, scene-shouter (not staged to the game's
  mods; `ttmod check` clean on all six).
- Live headless proof: `live.test: captured custom.ping=from-timer`,
  `captured scene_changed=test_scene` (via game Lua `ttmod_emit`),
  combo bind token 4, ui button token 5, `state.screen`/`last_scene`
  exposed; 11 scripts ran 0 failed; menumods_ui stub test covers UI rows.

## 2026-12-28 script callbacks, events/timers/input, shared game values (0.17.7)

- VM callback arguments: `CallCtx::take_callback(i)` + `CallbackReceiver`
  in script_api; Lua and Luau trampolines retain function args into their
  registry and pass the receiver so bindings can store/call callbacks.
- New Lua/Luau bindings: `ttmod.events.on/off` (`script_loaded` with
  lowercase basename arg), `ttmod.scheduler.after/every/cancel`,
  `ttmod.input.bind/unbind` (Win32 key polling), `ttmod.game.get/set`.
- `loader/windows/runtime/script_runtime.cpp`: detached pump thread started
  after entrypoints; dispatches events, timers, key-down edges; logs
  callback errors; shared value map also exposed to game Lua hooks as
  `ttmod_kv_get` / `ttmod_kv_set` (registered in menu_bridge alongside
  `ttmod_menu_log`).
- Verified live in a headless run: `after fired`, `every fired 1`,
  `every fires 2 then cancels`, `event saw _resdesc_50_boot.lua`, input
  bind token, and cross-runtime value `from_game=seen:hello` (game Lua
  read `from_lua` via ttmod_kv_get and wrote `from_game`; Lua callback
  read it via ttmod.game.get). Lua + Luau VM unit tests cover callback
  argument retention; suite 43/43; win32 gate green.
- Stub `templates/_shared/ttmod.d.lua`, lua.md, making-mods.md,
  api-policy.md updated.

## 2026-12-28 archive writer + CLI replace (0.17.6)

- Extracted the TTCZ/TTCN container writer and `ttarch_replace_entries`
  out of `foreign_import.cpp` into `core/{include/ttmod/,src/}ttarch_write.*`
  so auto-import and the CLI use one splice implementation (same
  retail conventions; gaps/tail preserved; input untouched).
- `ttmod archive replace <archive> <entry> <replacement> <out.ttarch2>`:
  swaps one payload, writes `<out>.ttmod-tmp` then renames. Verified on
  the FakeA fixture: extracted payload reads `replaced!`, other entries
  intact, input md5 unchanged; real `MCSM_pc_Menu_data.ttarch2` list still
  456 entries. `cli_check` extended (replace + missing-entry error).
  Suite 43/43; win32 gate green.

## 2026-12-27 script API + content tooling expansion (0.17.5)

- `TTMOD_SCRIPT_HOOKS["*"]` wildcard observer list runs for every loaded
  `.lua` script before the per-name list; both receive the lowercase script
  basename as their first argument (named callbacks added before wildcard).
- `ttmod.game.on_script(name, lua_source)` Lua/Luau binding (gated
  `game.lua`): queues a `TTMOD_SCRIPT_HOOKS` entry so script mods can hook
  game scripts without a telltale-lua entrypoint.
- `ttmod.apis.get(id)` / `ttmod.apis.list()` bindings (gated `mods.read`):
  declared native API versions (`name -> version`) per installed mod.
- CLI `ttmod archive list <file.ttarch2>` / `extract <entry> <out>` on the
  core TTARCH2 reader; verified on FakeA fixture (3 entries) and real
  `MCSM_pc_Menu_data.ttarch2` (456 entries).
- `examples/mixed-demo` now registers through v7 `register_api2` with
  declared API version `1.0` (falls back to `register_api` on older hosts),
  giving `ttmod.apis.get("mixed.demo").add == "1.0"`.
- Verified live in a headless run: `script.test: on_script=true`,
  `apis.get mixed.demo add=1.0`, `apis.list mods=1`, wildcard callback
  `hookwild: wildcard saw _resdesc_50_boot.lua`, and
  `script.test: game.on_script fired` from game Lua; 11 scripts ran, 0
  failed. Native suite 43/43 (cli_check extended with archive list/extract
  cases), win32 gate green. Docs: lua.md, making-mods.md, api-policy.md,
  offline-tools.md, templates/_shared/ttmod.d.lua.

## 2026-12-27 script-load hooks for telltale-lua mods

- `TTMOD_SCRIPT_HOOKS["<lowercase basename>.lua"] = {fn, ...}`: game.lua
  callbacks fired by the loader after `ScriptManager::LoadResource` returns
  on that state (script globals now exist), via `bridge_run_chunk` (balanced
  stack; inner pcall per callback when the state provides `pcall`).
  Key normalization/dispatch literal in `core/{include/ttmod/,src/}script_hooks.*`;
  bridge hook in `loader/windows/lua/lua_bridge.cpp`. Debug:
  `TTMOD_SCRIPT_HOOK_LOG=1` logs `lua: script-hook key=<basename>` per load.
- Fixes the timing gap behind 228 live `menu-watch: Menu_Main not present on
  this state` lines: `game.lua` runs before `Menu_Main.lua` defines its
  functions. `examples/menu-watch` and `examples/play-logger` now register
  hooks for `menu_main.lua` and wrap `Menu_Main` / `Menu_Main_Play` when the
  script loads (ttmod check clean; live menu-session confirm pending).
- Live headless proof with temp `hook.test` mod: callback for
  `_resdesc_50_boot.lua` fired (`menumods-lua: hooktest: _resdesc_50_boot.lua
  hook fired`); `TTMOD_SCRIPT_HOOK_LOG=1` logged 266 script keys in one boot.
  Unit test `script_hooks` added (suite 43/43).
- Docs: lua.md (script-load hooks + debug flag), making-mods.md Way 4,
  api-policy.md EXPERIMENTAL tier entry.

## 2026-12-27 docs/CLI follow-up

- `ttmod new --kind content`: help/usage/error now list `content` (the
  template kind already worked but was undocumented in the CLI);
  quickstart says five starters and describes the content pack kind.
- `CONTEXT.md`: runtime/permission/TTMod-VM glossary entries refreshed
  to shipped reality (Lua+Luau VMs ADR-010; permissions enforced for
  gated `ttmod.*` calls, not native confinement); ADR-005 header/
  index annotated as closed by ADR-010.
- Tests: new `tests/cli/test_cli_check.py` (CTest `cli_check`, case 42)
  covering legacy root `plugin.dll` accept/reject/arch, declared
  plugin missing, no-op warning, `--kind content` scaffold + bad kind.
  Suite 42/42; win32 gate green.

## 2026-12-27 post-release audit cleanup (0.17.3)

- Removed accidentally tracked `build-winmod_framework.dll` (a 96 KB copy
  of `dinput8.dll` committed at repo root) and deleted the stale 211 MB
  `cmake-build-debug/`; `.gitignore` now ignores `/cmake-build-*/`.
- `ttmod check`: legacy layout (manifest without a `plugin` key + root
  `plugin.dll`, which the loader has always accepted) is now validated
  for PE/arch and no longer falsely warns "does nothing". Declared-plugin
  path messages unchanged. Verified: ok with real plugin.dll; error for
  missing or non-PE plugin.dll; truly empty mods still warn.
- Legacy plugin example manifests (event-log, hello-mcsm, modcount,
  session-clock, title-mcsm, titleprefix) now declare
  `"plugin": "plugin.dll"` + `"arch": "x86"` (matches loader fallback +
  template); `make_release.sh` zips still build + validate.
- `docs/runtime/lua.md`: "mod-facing surface today" documents ABI
  v6/v7 `register_api`/`register_api2`; stale "no register_script /
  Lua-value API beyond this" removed.

## 2026-12-27 release automation + example mods

- `.github/workflows/release.yml`: push tag `vX.Y.Z` (matching
  CMakeLists project version) -> native build/test, win32 cross-build,
  PE gate, `tools/make_release.sh`, publish GitHub release with the
  tarball + CLI binaries + templates zip as assets (same names
  `templates/_shared/ttmodw(.bat)` download).
- `tools/make_release.sh`: work dir now `${TMPDIR:-/tmp}/ttmod-release-work`
  (no hardcoded `/tmp/opencode`), script creates
  `release/TTMod-<ver>-win32.tar.gz` itself, and packages the new
  `mod-doctor`, `engine-scout`, `mod-sheet` examples.
- `examples/mod-sheet`: real player-facing Lua mod (mods.read +
  filesystem.write + config): renders the live ModPlan as a browsable
  `mods.html` dashboard each launch. Verified live on 0.17.1:
  `scripts: mod.sheet: wrote mods.html (21 mods, 20 enabled)`.
- `examples/engine-scout`: fixed bare-sandbox crash (no `ipairs`/`type`/
  `table` on game Lua states); now logs
  `menumods-lua: engine.scout: bare state (...)` cleanly.
- Docs: `docs/user/making-mods.md` ABI v6 -> v7 corrections.

## 2026-12-16 foreign loose-file auto-import (GameBanana/Nexus zips)

- `core/src/foreign_import.cpp`: a non-TTMod `.zip` in `mods/` carrying
  loose payloads (`.ttarch2/.d3dtx/.d3dmesh/.skl/.prop`) converts at
  launch (background thread after the safe-mode gate; opt-out
  `TTMOD_NO_FOREIGN_IMPORT` / `config/no-foreign-import[.txt]`) into an
  unpacked mod at `mods/<sanitized-id>/`: payloads swapped by entry
  name (case-insensitive) into rebuilt copies of the player's game
  archives. Loads next launch (discovery already ran; log says so).
- Streaming splice generalises skip-intro's container code: retail
  MCSM1 PC archives are all TTCZ/TTCN (122+52 on this install, zero
  TTCE), so no Blowfish needed. Row table patched (offset/size/preload
  preserved otherwise), gaps+tail copied verbatim, entries streamed in
  offset order (rows are shuffled vs data order — verified).
- New `ttmod/ttarch.hpp` reader API (`ttarch_inspect/read_inner/
  read_entry`) shared by the splice + tests; writer conventions match
  the Python SDK (window-stored-raw rule, last-window zero pad).
- Idempotence via `.ttmod-imported` stamp (zip size+mtime); no-match
  packs get a `mods/.ttmod-imported/<id>.failed` marker. `.lua` and
  PNG/uMod payloads deliberately not auto-imported.
- Verified: unit test (`foreign_import`, synthetic fixtures from the
  Python SDK) + cross-read of C++ output by the Python SDK; native
  suite 41/41; win32 build + PE gate. **In-game confirmed 2026-12-16**:
  a test zip (byte-identical `ui_textBoot.prop` payload) dropped in
  `mods/` converted on launch (`foreign-import: ... 'foreigntest' (1
  archive(s): MCSM_pc_Boot_data.ttarch2) - restart the game`), the
  rebuilt archive cross-verified entry-identical (38/38) via the
  Python SDK, and the second launch loaded it (Valid mods 16→17, no
  re-conversion). Test artifacts removed from the install afterwards.

## 2026-12-16 external tools: Cutscene Editor + BoundBreaker inspected

- Full write-up: `docs/research/cutscene-editor-boundbreaker.md`.
  Both are resdesc resource-set mods (priorities 950–1210) with
  patched stock scripts + new loose scripts; neither converts under
  the new foreign auto-import (custom archive names, resdesc outside
  payload set — dry-run 0/2). Probe: `files{}` loose serving does NOT
  satisfy engine `require` (`Couldn't read file`) for a bare new
  path. No licenses on either → local-use only, nothing vendored.
  BoundBreaker trainer↔mod uses Documents text files (Proton prefix
  path caveat). Supporting resdesc packages properly = demand-driven
  future work (splice stock entries + resdesc registration hook or
  managed loose install).

## 2026-12-17 resdesc managed-install (BoundBreaker/CE-style mods on PC)

- `core/src/resdesc_install.cpp`: enabled mods' `resdesc/` folders
  (`_resdesc_50_*.lua` + custom `.ttarch2`) sync into
  `<game>/archives/`, tracked in `ttmod/resdesc-installed.txt`
  (FNV hash per file). Atomic installs; hash-conflict user files
  never overwritten/deleted; disable/delete/safe-mode cleans up
  next launch. Wired right after `build_plan` in framework init.
- Foreign auto-import extended: resdesc-shaped zips (resdesc lua +
  non-stock ttarch2) convert to the `resdesc/` layout (plus normal
  entry rebuilds for any loose payloads in the same zip).
- Unit-tested (`foreign_import` extended: fixture ResdescPack →
  convert → install → idempotent → remove → conflict-preserved).
  Native suite 41/41, Win32 gate green. In-game smoke (BoundBreaker
  zip dropped in mods/) caught a real bug: `copy_atomic`'s 1 MiB
  stack buffer overflowed the InitThread stack (crash on first
  install; adopt path masked it) — heap buffer now, verified
  end-to-end (both files installed, tracked, plugins init clean).
  Follow-up same day: recursive resdesc/ install (CE's three sets
  + Custom_Cutscenes data install/remove cleanly in-game; user
  confirmed BoundBreaker F6 freecam works in gameplay).

## 2026-11-14 skip-intro example plugin (`examples/skip-intro/`)

- The offline recipe (docs/research/telltale-engine.md "Boot resource
  chain") became a **runtime** example mod, `skip.title` (output name
  `skip-title`): at framework init a plugin thread regenerates the six
  patched Boot archives from the player's own game files into
  `files/archives/`, which the manifest `files{}` serves through the
  resource-override system. No game content ships in the mod.
- Crypto self-contained: Blowfish P/S tables + 55-byte key read from the
  exe (P[0] signature-gated), TT v7 modified variant, verified against
  known vectors. Bytecode patch = SceneHide + jump to the engine's
  quick-boot path, inserted into a structurally-recognized Startup proto
  (proto 9, >130 instructions, GETTABUP A=0 lead); any failure fails
  safe (payloads = copies of the originals, stock intro). Hole documented
  in the plugin header: if the plugin itself never loads, the shipped
  "PEND" placeholders would be served — confirm `plugins: rc=0` +
  six `patched` lines on first install.
- **In-game confirmed 2026-11-02** (~1.5s black + loading indicator →
  main menu) and re-confirmed 2026-12-01 (all six archives patched in
  the log, plugin rc=0).
- Offline check: `skip_intro_selftest` (native CMake target) runs the
  same core against the real game dir + `../re/bt_orig.{raw,dec}`
  vectors — decrypt/encrypt PASS, six archives patched+written.
  Game-derived inputs stay in gitignored `re/`.

## Open, with the next concrete step

1. **Hover tint (VERDICT 2026-10-04: no Lua route; native detour only).**
   The unpacked dump's widget property table (rva 0x84C6D8..0x84CB60) revealed
   `Trigger Entered Callback` / `Trigger Exited Callback` - settable STRING
   properties the engine fires BY NAME on mouse enter/exit. Registering them
   to re-apply the accent on exit was tried and failed (see verdict below).
   *IMPORTANT correction:* the earlier "the exe has no hover concept" finding
   was an artifact of searching the PACKED file - the strings only exist in
   unpacked memory. `TTMOD_DUMP_MEM` + string analysis is the reliable route.
   *2026-10-04 verdict: the callback route FAILED in-game.* Across every
   session the callbacks fired zero times on UI widgets (3D scene-trigger
   properties, not UI) and the mechanism was removed from menumods_ui.lua
   rather than left to mislead. User screenshot confirms the symptom: an
   unhovered row (Mods, no selection arrow) stays white instead of
   returning to accent. The 324-name sweep found no selected/hover color
   property and no Lua event fires on unhover, so instant restore is
   impossible from Lua - only a native detour into the selection
   render/state-restore path could fix it.
   *2026-10-04 audit (theme-audit, user session): the engine WRITES into
   `Text Color` - 15 of 31 painted labels overwritten. Dominant value
   0.878 gray = deselect restores STOCK, not accent; also 1.0 white
   (select) and 0.4 gray (disabled rows - leave alone). A native
   SetProperty-level filter substituting accent for near-white/stock
   writes is viable; needs the internal setter address (Lua-binding hook
   would miss engine-internal writes). Next: TTMod_DUMP_MEM unpacked
   image -> static analysis for the setter.
   *2026-10-04 (later): dump produced RVA 0x3842A0 as the Lua
   AgentSetProperty binding - but shipped a Lua-level wrapper instead
   (menumods_ui.lua theme_wrap_asp): game UI scripts drive hover writes
   through the same Lua global, so near-gray-white Text Color writes
   become the accent there. No native hook needed IF theme-sub lines
   appear in-game; native setter hunt resumes if they don't.
   *2026-10-04 (later): theme-sub ZERO in-game despite audit overwrites,
   H2 dead (wrap installed at Menu.lua load). Shipped log-only native
   probe on the binding (lua_bridge.cpp hook_aspset, anchor 55 8B EC 6A):
   logs prop + caller RVA + tick ms (cap 400). Hover session discriminates
   H1 (engine-region callers / silence) vs H3 (binding hits on hover).
   *2026-10-04 (later): 270 hits, ALL caller 0x610787 (Lua VM) - and ZERO
   Text Color traffic outside menu builds. Hover writes bypass the binding
   too: H1 confirmed (fully internal). Static analysis then found the real
   mechanism: Lua binding RolloverEnableTextColor at RVA 0x73F730 writes
   Text Color through native setters directly. Shipped Lua wrapper
   (theme_wrap_roll + cache-bypassing repaint): hover/unhover repaints
   accent. Also fixed dead early-install (literal referenced a local).
   Pending user hover verification (theme-roll lines).
   *2026-10-04 (later): theme-roll ZERO in-game, audit still overwrites.
   Enumerated the full binding registry from the dump instead: hover
   family is RolloverEnableTextColor/TextBackgroundColor/RolloverMesh/
   ResetStatus/RolledOnOffCallback + TextSetColor (0x730690). Added
   TextSetColor wrapper (number- and table-arg rules) alongside the
   rollover one - one hover session now discriminates all Lua paths at
   once via theme-sub/theme-roll/theme-tc lines. If none fire, next is
   registering our own RolledOff callback (engine fires it natively).
   *2026-10-04 (later): all three Lua wrappers ZERO in-game, audit shows
   only the legitimate disabled-gray. The Rollover binding (0x73F730) may
   still be driven natively or via localized script refs - both invisible
   to wrappers AND to the asp probe. Added log-only native probe on it
   (hook_rol, anchor = SEH prologue). Hover session decides: rol: hits
   during hover = live path -> skip-hook fix; silence = deeper setter.
   *2026-10-04 (later): 60s retry never matched - the Rollover region
   never executes in this menu flow (dead binding here). Pivoted to the
   native setters the binding would have called: 0x568430/0x5684B0
   (thiscall, ret $0xc, args desc/color*/flag per call sites). Log-only
   thiscall hooks (scol/scolB: 4 floats + caller + tick) on the same
   retry table. Hover session identifies the white-writer; then
   substitute accent floats in place (no Lua ABI needed) or skip.
   *2026-10-05 (REA/Ghidra pass): render dispatch FUN_005746a0 (per-frame
   from GameEngine::Loop) draws highlight via 0x56F820(800, flag, ...),
   flag=1 on rollover rows. Shipped highlight-flatten hook (uifx):
   flag 1->0 when a valid accent is configured (cached at install, no
   per-frame I/O), cdecl 7-arg, anchor-gated, TTMOD_UIFX=0 kills it.
   Selection still shows via arrow; dialogue highlights flatten too
   while themed (documented tradeoff).
   *2026-10-05 (close-out): uifx REVERTED same day (flag=click-armed;
   all buttons died). scol-substitute moved to the TRUE setter 0x568430
   (scolB proved a getter). Green/blue verified pixel-perfect in
   screenshots, hover lightens + sticks per engine selection model
   (stock-identical, invisible in white-on-white). Orange renders
   reddish at rest (channel-order quirk, symmetric hues unaffected).
   Removed asp/scolB/rol/uifx probes; kept scol substitute + Lua guards.
   Mod renamed to Text Recolour. Full record: docs/runtime/menu-theme.md.
   *2026-10-04 (later): scol/scolB installed; 555 hits, values ONLY pure
   white or pure black (accent never passes these setters - paint uses a
   different one), scolB white hits span the whole session incl. +20s.
   Shipped exact-white->accent SUBSTITUTE in scolB (config-gated, call
   preserved, black/gray/tints pass). scol stays log-only with raised
   cap to reveal its late traffic. Tradeoff noted: dialogue whites
   would theme too while the mod is enabled.
   Full property list found (never enumerable at runtime): Text Background
   Color, Text Shadow Color, Text Image Color, Text Color, Trigger Enabled,
   Trigger Target Name, Trigger Entered/Exited Callback, mbGameSelectable,
   mSelectionOrder, etc.
   Ghidra MCP is set up (headless server + opencode.json) if deeper RE is
   ever needed; the callback route should close this without a native detour.
2. **Offline script decryption is unsolved.**
   The "Blowfish key `Mcsm`" recipe that is repeated in community write-ups
   **does not work** (verified: distinct inputs decrypt to the same head). We
   read engine behaviour at runtime instead. Extension artifacts ("unpack-tools",
   "texpack") use the real Lua-function bridge (5 Lua globals registered via
   `AgentGetProperties`-symboled thunks at known RVAs) + `ffi`, no engine
   decryption.

3. **Ghidra RE of render loop (IN PROGRESS - WIP).**
   `TTMOD_DUMP_MEM` stage → `ghidra-mcp` server over `launch.sh`. Got this far
   (xref map, property list): two tools new to Ghidra MCP v7: 
   - `tools.ghidra.list_functions({ query: "UI_ListButton" })` to find the
     script class that owns button-logic
   - `tools.ghidra.xref_to_addr({ address: "0082C944" })` → xrefs to "Text Color"
     (props table) to walk to the Lua function that renders labels
   - `tools.ghidra.xref_from_addr({ address: ... })` similar, then flag the color-function.
   The Ghidra MCP tool is flaky between sessions (restart dies; keep a full
   server log). Diagnostic: `curl http://127.0.0.1:8089/check_connection` —
   empty = server dead. The workflow is only useful for ongoing static-analysis
   services (powered-off).

4. **Hover highlight is engine-owned.**
   `Text Color` *does* overwrite stock for us. The hover-white is rendered
   internally (no Lua property). The external probe surface that lands =
   "canvas clone". Two remaining pieces of evidence would prove this before
   you spend: 
   - In-game, from an interactive session: a row that is NOT hovered should show
     the accent. If it does, the problem exists on HOVER only (engine overrides
     entry point). If it *always* whites them, it's stock rendering.
   - The Ghidra analysis (task 3) would prove which address reads Text Color
     and what decides to write white.

5. **Interval timerhouse does not exist in engine.** We do not have a
   frame-callback hook, only the Lua init-time hooks (Menu_Add/Chore play path). The "Blowfish key `Mcsm`" recipe The "Blowfish key `Mcsm`" recipe
   that is repeated in community write-ups **does not work** (verified: distinct
   inputs decrypt to the same head). We read engine behaviour at runtime instead.
3. **MCSM2** is detection-only, deliberately out of scope.

## Hard-won rules (full list in the field note)

- The runtime is **Lua 5.1 with `_G` nil**. `setmetatable` is nil too. Any
  `_G.X` or 5.2-only global is nil, and inside an engine callback that **kills
  the process** instead of raising a catchable error.
- Offline proofs must run on **both** lua5.1 and lua5.2 *and* nil out `_G` in the
  stubs; stock 5.2 alone hides every one of these bugs.
- Declaration order in the game Lua is load-bearing: a reference to a later
  `local` is a nil global at call time → process kill.
- Two Lua states (engine vs menu). Plugin globals set on the engine state do not
  exist on the menu state.
- A `plugins/` folder with no `"plugin"` manifest key loads silently as
  resource-only. Confirm `plugins: <id> initialized (rc=0)` in the log.
- Never `tostring()` an engine agent. Never spray unknown property names during
  a screen build.
- Headless Wine exits before the menu ~99% of the time; **visual verification
  needs the human's interactive session.**

## Verification rules here

- Native `ctest` 20/20 **and** the win32 cross-build both pass before staging.
- `tools/verify_win32.sh` is a hard gate: PE32/i386, undecorated
  `DirectInput8Create`, system-DLL imports only.
- `strings <dll> | grep <marker>` to confirm a change reached the DLL the game
  loads (a stale DLL cost a debug round once).
- `um publish check .` before any release.

## 2026-10-05 reorg (architecture review + standards)

- Theme color rule unified in `core/theme_color.hpp` (`parse_accent`,
  `should_substitute`) with `tests/test_themecolor.cpp` golden vectors;
  Lua suite asserts the same literals. Native hook calls core (ADR-004).
- Standards: `.clang-format` (tuned to tree idioms, not LLVM purity),
  `.editorconfig`, `tools/check_format.py` (changed-lines gate;
  grandfathered tree), CI `format` job.
- Knowledge: `CONTEXT.md` glossary + `docs/adr/` (001 hover-restore,
  002 uifx, 003 setter-not-getter, 004 theme-color-in-core).
- Lua chunk self-test (`menumods: ui self-test defs=9/9`, load-safe, no
  `type()` calls) instead of init-phase ceremony - the chunk needs no
  runtime init. Dual-state uiqueue test deferred (one occurrence).
- Anchors/retry stay in loader/windows: thread + Win32 types can't move to
  portable core. Init-phase functions declined for the same reason the
  self-test exists - declaration order, not file count, is the hazard.

## 2026-10-05 refactor Stage A (foundation)

- `core/theme_color.hpp` already landed; this stage: `TTMOD_CORE_SRCS`
  single list, `cmake/{helpers,warnings,sanitizers}.cmake`,
  `ttmod_add_unit_test` (short ctest names preserved), baseline warnings
  (no -Werror), ASan/UBSan options (Linux-only), x86 enforcement for the
  win32 runtime, `CMakePresets.json` (linux-debug/release/asan/ubsan,
  win32-mingw), `compile_commands.json` on.
- C standard kept at gnu11 deliberately: strict `-std=c11` breaks vendored
  miniz (`fseeko`); C++ stays strict. 21/21 green on debug+ASan+UBSan,
  win32 gate green. CI jobs (native/cross/sanitize/format) all run on
  presets now.

## 2026-10-05 refactor Stage B (security)

- Canonical `is_valid_mod_id` + `validate_mod_relative_path` (core),
  single implementation (package entry validation delegates to it).
- nlohmann/json 3.11.3 vendored (MIT): strict manifest/config parsing,
  duplicate-key rejection, trailing-garbage rejection, 1MB cap.
- `tests/test_security.cpp`: traversal/absolute/dup/overflow vectors.
- Atomic config writes (tmp+flush+rename), transactional cache
  (tmp dir+rename, hash+size+schema identity, no mtime).
- Package caps centralized: 512MB file, 4096 entries, 64MB/entry,
  256MB total, 1MB manifest. Lua->filesystem ID guard at write path.

## 2026-10-05 refactor Stage C (domain model)

- `Version`/`VersionConstraint` (simplified dotted-numeric scheme by
  decision, documented in header); `compare_versions` delegates.
  `moddeps` evaluates constraints instead of raw string compare.
- Manifest split into nested structs (Identity/Compatibility/
  Dependency/Override/Plugin/Presentation); ~50 call sites migrated,
  Lua-visible shapes unchanged. `arch` is now `Architecture` enum
  (absent = Any, garbage rejected); profile status is `ProfileStatus`.
- `RuntimeMode`/`LuaDomain` deferred to Stages E/H (unused enums would
  be speculative; recorded here instead).

## 2026-10-05 refactor Stage D (discovery + dependencies)

- `ModSource{path, kind}` + `scan_mod_sources()`: one walk shared by
  runtime discovery and the CLI (CLI keeps unfiltered display incl.
  invalid entries). `Discovery` gains `invalid[]` (visible) + source
  kinds; unparseable manifests no longer vanish.
- `modgraph`: explicit `DependencyGraph` (missing/version/conflict/
  duplicate/cycle + topo load order, deterministic). Replaces
  per-mod `check_requirements` (deleted with moddeps.*); loaders
  resolve once and skip from the result. Plugin init order unchanged
  (discovery id-sorted; graph order available for a later pass).

## 2026-10-05 refactor Stage E (runtime ownership, partial)

- Fixed real use-after-free: plugin host `profile_id` pointed into the
  stack `InitCtx` that dies with the init thread; host strings are now
  static-owned copies.
- `Capability` + `profile_has()` replace hardcoded profile-ID gates in
  hooks/lua bridge (identical behavior: mcsm1 has all, rest none).
- `RuntimeMode` + `mode_for_status` (Active/Vanilla) logged at init;
  `init_from_exe` returns the profile instead of an id string.
- Full Runtime object owning cross-file statics DEFERRED (threads +
  Wine: reorganization without a behavioral need; recorded, not
  forgotten). Same for RuntimeMode::Degraded wiring.

## 2026-10-05 refactor Stage F (profiles)

- Split match/support: `match_game` (identity) + `evaluate_support`
  (exact-byte allowlist); `select_profile` composes. Detection
  (`parse_pe`) untouched.
- Hook RVAs centralized in profile-owned `core/mcsm1_addrs.hpp`
  (scol target); loader literals replaced (hooks/framework/lua_bridge).
  Profiles/ per-game dir deferred: single game, single header; the dir
  earns its keep at game two (documented deviation from the plan).

## 2026-10-05 refactor Stage G1 (loader directory split)

- loader/windows split by responsibility: proxy/, hooks/, plugins/,
  lua/, menu/, platform/, runtime/. Moves only (git mv); flat
  includes preserved via per-dir include paths; zero content edits.
- Hot path verified light (TLS guard + map lookup, capped logs, no
  I/O/allocs beyond small strings) - deliberately NOT micro-optimized
  without measured need. Async/background logger deferred: per-message
  open/close is the thread-safe pattern under game threading.

## 2026-10-05 refactor Stage G2 (Unicode/long-path file boundary)

- `core/file_io.hpp`: UTF-8 in, correct API per platform (POSIX bytes;
  Win32 UTF-16 + extended-length prefix). All core+loader fopen/rename/
  remove call sites migrated. Hot path (CreateFileW override) allocates
  only on override.
- `platform/win32_path.hpp`: dynamic module path, W exists/load-library;
  A-APIs converted at path-carrying calls (dirs, DLL, config sentinels);
  env/system names stay A (ASCII domain). Async logger deferred (see G1).

## 2026-10-05 refactor Stage H (Lua architecture)

- `LuaDomain` (Engine/Menu) documented on the queue header; typed
  `UiCommand` (ExecuteChunk live, RefreshMenu/SetValue reserved) with
  string push/take/recent kept as the compat surface (same behavior,
  extended uiqueue tests).
- Menu model layering documented (Snapshot model + literal serializer
  already existed; named, not moved).
- lua/ micro-split (hook/exec/probe files) DECLINED: probes deleted,
  exec is params-pure in menu_bridge, bridge is cohesive; splitting
  further is churn without a seam. Shared rules already unified
  (theme_color, Stage A/reorg).

## 2026-10-05 refactor Stage I (testing)

- tests/ layout: unit/, lua/, security/, fuzz/, fixtures/ (integration/
  deferred - nothing there yet). ROOT depth fixed in lua harnesses.
- Malformed-input vectors in test_security (syntax/truncation/lone
  surrogate/non-finite/negative api); hostile zips already covered in
  test_package. assert() kept (active in all test configs; helper adds
  nothing - documented).
- libFuzzer harnesses (manifest/config, validate/version) + linux-fuzz
  preset + CI smoke job (60s each, zero crashes locally). ABI plugin
  test deferred: needs a live game, cannot run in CI.

## 2026-10-05 refactor Stages 16/19/20 (ABI, CLI, examples)

- ABI: V4/V5 constants added; `struct_size`+`reserved` appended to
  `ttmod_host` (older offsets stable); host sets size; thread_id
  width documented (Windows-only ABI).
- CLI split: tools/cli/{main,common,commands.hpp,cmd_detect,package,
  inspect,map,mods}; CLI file I/O via file_io (incl. atomic save);
  display shaping stays CLI-side, walk stays core.
- Examples: `ttmod_add_example_plugin` helper (9 blocks -> 9 lines);
  parked ImGui optional-off (`TTMOD_BUILD_IMGUI`).

## 2026-10-05 refactor Stages 12-15/J (PE layer, docs close-out)

- `parse_pe_bytes(span)` (no file I/O in parser) + unit coverage;
  path wrapper fills identity/hash. sigmatch already data-based
  (span-ification declined as cosmetic). Events already structured.
- SECURITY.md (trust model, guarantees, reporting). docs/adr/README
  index. Compatibility matrix already existed (docs/games/).
  Deferred: ABI plugin live-game test, dual-state test, integration/
  dir, Runtime object, profiles/ dir, render white-datum hunt.

## 2026-10-06 modding architecture doc (grounded slice)

- Implemented from TTMOD_MODDING_ARCHITECTURE.md: manifest
  `runtimes`+`permissions` declarations (strict allowlists, CLI
  display, tests); game Lua state registry (identity/role/lifecycle
  observation); fixed stray "d" runtime identifier in §20.
- Deferred with ADRs: TTMod-owned VM/Luau + enforcement + mod-to-mod
  services (ADR-005, no demanding mod); destroyed-state tracking.
  The doc stays Proposed; this ships its pluggable subset.

## 2026-10-06 review follow-ups (enums, mutex, Result, boundary)

- Runtime/Permission are strong enums (`parse_runtime/parse_permission`
  + `to_string`); JSON strings convert once at the manifest boundary.
- Registry lock covers state only; the log line builds after unlock.
- `parse_manifest` returns `Result<ModManifest>` (ok/error fields
  removed; messages byte-stable); all callers + tests migrated.
- Declared files[]/plugin paths validated at parse (universal
  boundary); Lua-write ID guard already existed. Test asserts added.
