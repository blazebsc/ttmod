# CONTEXT.md — TTMod domain glossary

Names for the seams. Use these terms exactly; do not invent synonyms.

- **menu state** — the game's Lua state that hosts menu scripts (`Menu.lua`
  and everything the Mods menu is built in). Distinct from the **engine
  state** (engine scripts). Plugin chunks run on the engine state unless
  replayed; menu code must live as bare globals (`_G` is nil).
- **paint** — writing the accent into `Text Color` (label clones) and
  `Selection Color` (button clone) via `AgentSetProperty`. Accent form is
  0..1 floats in named `{r,g,b,a}` fields on the Lua path; the rule also
  accepts 0..255 ints (same test, either scale) — see
  `core/theme_color.hpp` for the single source of the rule.
- **substitute** — the native `scol` hook rewriting near-gray-bright color
  structs to the accent in place. Catches engine-side writes that bypass Lua.
- **probe** — retired diagnosis detours (`asp`, `scolB`, `rol`, `uifx`). Their
  questions are answered (see `docs/adr/`); do not re-add them.
- **wrapper** — a Lua global replacement (e.g. `Menu_Add`,
  `theme_wrap_asp`) that tail-calls the original. Install idempotently;
  chunk top-level must only DEFINE, never CALL (libs open after capture).
- **drain** — `theme_drain()`: runs on every `Menu_Add`, retries unpopulated
  widgets and runs the read-only audit.
- **audit** — `theme_audit()`: re-reads painted labels, logs overwrites with
  `own:`/`menu:` attribution. Skips not-yet-painted labels (template reads
  false-flag).
- **accent** — the configured `#RRGGBB` in `config/menu.theme.json`.
- **scope** — `"all"` (every menu) vs `"ttmod"` (Mods screens only).
- **anchor** — byte patterns validating a live-memory hook target before
  MinHook installs. Mismatch installs nothing, game continues.
- **chunk** — a Lua string the bridge runs on the game state
  (`bridge_run_chunk`: balanced-stack + error-sink).
- **runtime** — a declared execution environment (`lua`, `luau`,
  `telltale-lua`, `native`); see `RuntimeSpec`. `lua`/`luau` run on
  TTMod-owned VMs (ADR-010), `telltale-lua` on game Lua states, `native`
  via plugin DLLs.
- **permission** — a declared capability request (`game.read`, `mods.read`,
  `game.lua`, `filesystem.read`, `filesystem.write`, …); validated against
  the allowlist and enforced for gated `ttmod.*` calls. A boundary for
  script capabilities, never confinement for native plugin code.
- **state registry** — observed identity + role per game Lua state
  (ADR-006); the game owns every state.
- **mod id** — validated identity (`ModId`, parsed once at the manifest
  boundary; ADR-007 for the version grammar that rides alongside it).
  Everything downstream trusts it and never re-validates. Strings appear
  only at serialization/UI boundaries (mods.json, menu snapshot, lifecycle
  status, C-ABI/event strings, logs).
- **mod source** — origin (`ModSource`: directory or package), distinct from manifest identity/content; a package cache path is only an effective location.
- **TTMod VM** — the scripting VM TTMod owns and destroys (doc §2, §71).
  Never the game's. Lua 5.4 and Luau backends behind the same
  ScriptVm contract (ADR-010).
- **Game Lua** — Lua states the game creates and owns. We observe them
  (state registry) and never close one.
- **value** — the only thing that crosses a VM boundary (`Value`). No
  function, thread or userdata kind exists, so a VM handle cannot leak into a
  mod script by accident; a game object crosses as an opaque
  `GameObjectHandle`.
- **dispatcher** — the one place a script thread may ask the game thread to
  do something. Ops carry values, never Lua objects.
- **callback token** — a registry token the VM stores instead of a plugin
  function pointer, which is why revoking an API cannot dangle.
