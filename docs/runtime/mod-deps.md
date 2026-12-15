# Dependencies / load order (current)

## Discovery
One shared discovery feeds both loaders: same registry, id-sorted
(deterministic), single manifest validation point (api 1..HOST, game
match, enabled). One resolution per run (`resolve_dependencies`),
consumed by the ModPlan — the menu, script bindings
(`ttmod.mods.*`), and both loaders read the same plan.

## Declarations (manifest, all optional)
```json
"depends": [
  {"id": "base.mod", "version": "2.0"},
  {"id": "opt", "optional": true, "reason": "better together"}
],
"conflicts": ["rival.mod", {"id": "loud.mod", "reason": "both rewrite the menu"}]
```
- `version` = constraint (`>=`/bare minimum, `<=`, `<`; `""` = any),
  dotted-numeric compare (`compare_versions`, unit-tested;
  non-numeric tails ignored, missing parts are 0).
- `optional: true` = soft dependency (Fabric `recommends` / BepInEx
  soft-flag semantics): missing or blocked target → warning only,
  the mod still loads; load order still honors the edge when the
  target is present. Present-but-wrong-version still blocks —
  running against an incompatible version is worse than not running
  together (NeoForge's rule).
- `reason` = user-facing why, quoted in blocked/warning messages
  (menu Blocked row, hint row, log). Optional everywhere.
- `conflicts` entries are bare ids or `{"id", "reason"}` objects.

## Enforcement (`resolve_dependencies`, portable, unit-tested)
- Missing hard dep / version mismatch / conflicting present mod /
  hard-edge cycle / duplicate id → mod blocked with a human reason
  (logged + menu Blocked row); knock-on blocks propagate to a fixed
  point. **The game still launches** — no fail-fast crash.
- Duplicate ids: ALL instances rejected (policy, review 2026-10-16).
- Cycles judged on hard edges only; cycle members blocked, then
  dependents re-propagated.
- Soft cycles never block.
- Asymmetric conflicts by design: A conflicting B blocks A; B is
  unaffected unless it also declares.
- present-set = enabled + api/game-valid manifests across both dirs.

## Load order
Topological (dependencies first, soft edges included when the target
is present), id-deterministic tie-break, then manifest `priority`
for override resolution (`files{}`) — blocked mods appended last by
id. No manual order list needed.

## Presentation metadata (optional, additive)
```json
"license": "MIT", "authors": ["Ada"], "homepage": "https://…", "icon": "icon.png"
```
Shown in the Mods menu details (license rides the version row) and
exposed via `ttmod.mods.get`; unknown/older readers ignore them.

## Proven (Wine, historical + suite)
```text
conflictme rejected (conflicts with present mod: german108.override)
dep-missing rejected (missing dependency: no.such.mod)
dep-ver rejected (dependency german108.override version 1.0.0 < 9.9)
```
Soft-dependency, reason-string, and metadata behavior is covered by
`tests/unit/test_manifest.cpp` (resolver + parse) and the menu
literal tests. No auto-resolution/install (documented): missing
mods are reported, never fetched silently.
