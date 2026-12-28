# M17 API stability policy

## Versioning
- Plugin ABI: integer versions, append-only fields. Host v7 loads manifests
  api 1–7; v1–v6 plugins run unmodified (proven in Wine side-by-side).
  - v5 appended `queue_ui_chunk` (Lua execution; contract in
    `docs/runtime/native-abi.md`); v6 appended `register_api`
    (plugin-provided script bindings); v7 appends `register_api2`
    (same with a declared API version string).
- Manifest schema: additive optional fields only. Unknown fields are SKIPPED
  (parsers), never errors - old manifests keep working.
- Package format: `package_format` int, default 1; >1 rejected (can't fake
  understanding the future).
- Framework version (`ttmod::kVersion`, CMake project version): informational.

## Load phases (contract)
One launch, in order. Author code runs only in phases 5–7; the
ordering between phases is STABLE, the internals of each phase are
implementation detail.

1. Profile gate — unsupported builds idle; NO mod code runs.
2. Discovery + manifest validation (bad manifests skipped+logged).
3. Resolution — depends/conflicts/duplicates/cycles; plan built
   (topological order).
4. Cache sync + override indexing (packaged zips unpacked once).
5. Native plugins init, in plan order (`ttmod_plugin_init`).
6. Menu store populated, then TTMod Lua/Luau entrypoints run
   (`ttmod.mods.list()` sees the current plan — review 2026-10-16).
7. Telltale-lua (`game.lua`) entrypoints drain onto game Lua
   states as they load.

## Stability tiers
- STABLE: manifest core (id/version/api/games), discovery layout (`mods/`,
  `manifest.json`), resolver semantics (priority/conflict/scope), plugin
  load/init contract, load-phase order (above), log locations (`logs/`).
- EXPERIMENTAL: event payload details (new fields may append), `ttmod_state`
  shape (counters stable; new fields may append), cache internals,
  `TTMOD_SCRIPT_HOOKS` script-load hook convention (telltale-lua, including
  `"*"` observer callbacks), `ttmod.game.on_script`, `ttmod.apis.get/list`,
  `ttmod.events.on/off/emit`, `ttmod.scheduler.after/every/cancel`,
  `ttmod.input.bind/unbind/is_down`, `ttmod.ui.menu_button/remove_button`,
  `ttmod.game.get/set` (with `ttmod_kv_get/set` in game Lua) script
  bindings and built-in gameplay events/state keys.
- INTERNAL: IAT/detour mechanics, unpack timing, RVA tables, exit-dump format.

## Rules
- Never break a working mod without a major reason; then bump API, keep the
  old path loading (the `1..TTMOD_PLUGIN_API_VERSION` range check in discovery is the gate).
- Never silently change semantics; log behavior-affecting decisions.
- Docs mark every surface with its tier (this file is the index).
- Hook surface grows demand-driven only: a hook is a contract + a patch
  site risk on a packed exe. Add hooks when a real mod needs them, not
  speculatively (Fabric-API lesson; see native-abi.md for the growth path).
- One deliberate network exception: the background update check
  (single GET of `update.json`, async, opt-out). It displays a
  version only — it never downloads code. Everything else stays
  offline; managers own downloads.
