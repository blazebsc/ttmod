# Manifest reference (`manifest.json`)

One file per mod, at the mod root. Unknown fields are **ignored**
(additive compatibility: old TTMod loads new manifests), malformed
known fields fail validation with a logged reason. Validate any
folder any time: `ttmod check <moddir>` (or `./ttmodw check .`).

## Core fields

| Field | Type | Required | Meaning |
|---|---|---|---|
| `id` | string | yes | Unique mod id, lowercase letters/digits/`.`/`_`/`-`. Duplicate ids across installed mods reject **all** instances. Never change after release (other mods depend on it). |
| `version` | string | no | Your version (`1.0.0`, `2.0-beta`…; `""`/absent = 0.0.0). Prereleases sort below their release. |
| `api` | int | yes | Oldest framework API you need (1..current; today 7). |
| `name` | string | no | Display name in menus (defaults to id). |
| `description` | string | no | One-paragraph pitch, shown in details. |
| `games` | string[] | no | Targets like `"minecraft-story-mode:s1"`. Absent = any? No — declare it; mismatched mods are skipped with a logged reason. |
| `arch` | string | no | `"x86"` / `"x64"` plugin architecture gate. |
| `enabled` | bool | no | Manifest default (default true); `config/mods.json` wins. |
| `priority` | int | no | Override (`files{}`) winner arbitration (default 100, higher wins). Does **not** order load init. |
| `package_format` | int | no | Package format version (1). |

## Execution

| Field | Type | Meaning |
|---|---|---|
| `runtimes` | string[] | Declared environments: `lua`, `luau`, `telltale-lua`, `native`. |
| `entrypoints` | object | `{lua: "main.lua", luau: "main.luau", "telltale-lua": "game.lua"}` (paths relative to mod root). |
| `plugin` | string | Native DLL path relative to mod root (e.g. `"plugins/foo.dll"`). Absent + no `plugin.dll` = resource/script-only mod. |
| `permissions` | string[] | Capability requests (`mods.read`, `game.read`, `game.lua`, `filesystem.read`, `filesystem.write`). Unknown names rejected. Script bindings check the **caller's** declared permissions. |
| `files` | object | Override map: game path → mod-relative replacement (validated relative subpaths). |

## Dependencies

```json
"depends": [
  {"id": "base.mod", "version": ">=1.2 <2.0"},
  {"id": "buddy.mod", "optional": true, "reason": "better together"}
],
"conflicts": ["rival.mod", {"id": "loud.mod", "version": "<1.5", "reason": "both rewrite the menu"}],
"provides": [{"id": "libx", "version": "2.3"}],
"load_after": ["other.mod"],
"load_before": ["early.mod"],
"content_for": "host.mod"
```

- `depends[].version` — constraint grammar: space-separated AND of
  clauses (`>=`, `<=`, `>`, `<`, `=`, `!=`; bare version = `>=`).
  Empty/absent = any version. Prereleases: `>=1.0.0-beta <1.0.0`
  selects betas of 1.0.0 only.
- `depends[].optional` — soft dependency: missing/blocked target
  warns (log + menu hint row) but the mod still loads; present with
  an unsatisfying version still blocks.
- `depends[].reason` / `conflicts[].reason` — user-facing why,
  quoted in Blocked rows and logs.
- `conflicts[].version` — only conflicts inside the range
  (empty = any version present).
- `provides` — alias ids this mod satisfies dependencies for, at the
  given version (shim/compat mods). A real mod with the alias id
  wins; two mods claiming one alias are both rejected.
- `load_after` / `load_before` — ordering-only edges (missing target
  ignored, never blocks by itself; cycles block like dep cycles).
- `content_for` — content-pack host id (SMAPI pattern): adds a hard
  dependency edge to the host so file-only packs disable cleanly
  with the host missing.

Semantics deep-dive: [mod-deps.md](mod-deps.md).

## Presentation / catalog metadata

| Field | Type | Shown in |
|---|---|---|
| `license` | string | Mods menu version row; catalogs (SPDX recommended) |
| `authors` | string[] | `ttmod.mods.get` rows; catalogs |
| `homepage` | string | Blocked rows in menu (next action); catalogs |
| `icon` | string | Catalogs/managers (mod-relative PNG path) |
| `update_url` | string | Catalogs/managers update checks (loader never fetches) |

## Config schema

`"config": [...]` declares typed options rendered by the in-game
Mods menu (types: `bool`, `int`, `float`, `string`, `enum` with
`options`, `color` as `#RRGGBB`) with `key/label/default` and
optional `min/max/step`. Values persist in `config/<id>.json`;
read from scripts via `ttmod.config.*`. See
[Making mods](../user/making-mods.md).
