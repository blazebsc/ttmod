# M11 mod packages + discovery (PROVEN under Wine)

## Format
`.zip` = standard ZIP (open with any archive tool). Layout = unpacked mod:
```text
manifest.json          # required at root, package_format 1 (default)
files/...              # resource overrides (game-path -> payload)
plugins/<name>.dll     # optional native code (manifest "plugin" to use it)
main.lua / *.lua       # root entrypoints (also main.luau / *.luau)
scripts/ assets/ docs/ # allowed; .git/build/logs/cache/dotfiles excluded
```
Package creation is deterministic (sorted entries, fixed timestamp/level;
byte-identical given same TZ). No custom archive, no required installer.

## Manifest additions (M11, all optional)
- `"package_format": 1` (reject >1)
- `"plugin": "plugins/foo.dll"` (legacy default `plugin.dll` at root)
- `"arch": "x86"|"x64"|"any"` (MCSM1 loads x86 PEs only; others rejected)

## Validation (no extraction, no execution)
Integrity, safe paths (no traversal/absolute/drive/UNC), no symlinks or
special files, exactly one root manifest, case-fold dedupe, every declared
`files{}` target + plugin path present, manifest schema incl. new fields.
`ttmod package validate` / `ttmod package info` expose this offline.

## Discovery (`mods/`, automatic, no CLI)
Single canonical source: `<game>/mods/`, scanned once per launch by
portable `discover_mods()` (unit-tested). Legacy `plugins/` +
`mods/`-as-scanned-dirs loader paths are retired; everything flows
through discovery + `ttmod/cache/`.

| Found in `mods/` | Behavior |
|---|---|
| `Foo.zip` (valid) | validated → cached → loaded like an unpacked mod |
| `Foo/` + `manifest.json` | used in place (dev/test, no repackaging) |
| `Foo.zip` + `Foo/` same ID | directory wins, package skipped (logged) |
| `README`/screenshots/`.dll`/dotfiles | ignored silently |
| broken `.zip` / bad manifest | skipped with `id: reason` |
| disabled (state or manifest) | skipped, counted, no runtime effect |

Order: id-sorted, deterministic. State (`config/mods.json`) applies
before depends/conflicts. Every decision logged
(`[TTMod] Skipped: id: reason`).

## Foreign loose-file auto-import (GameBanana/Nexus zips)

A `.zip` dropped into `mods/` that is **not** a TTMod package (no root
`manifest.json`) but carries loose game payloads (`.ttarch2`, `.d3dtx`,
`.d3dmesh`, `.skl`, `.prop` — the classic "drop these files in
`archives/`" mod shape) is converted automatically at launch by
`import_foreign_mods()` (background thread, after safe-mode gate):

- Every game archive carrying a payload's entry name (case-insensitive)
  is rebuilt from the player's own copy with the payload swapped in
  (streaming splice; container kind preserved TTCZ/TTCN; TTCE/Oodle
  archives are skipped and stay stock). Whole-`.ttarch2` payloads copy
  through. Unmatched payloads are logged by name.
- Output is a normal unpacked mod at `mods/<sanitized-id>/`
  (manifest `files{}` overrides). It loads from the **next** launch —
  discovery for the current launch already ran; the log line says
  "restart the game to load it". From then on it toggles in the Mods
  menu like any mod; deleting the folder (or the source zip + folder)
  removes it.
- Idempotent: `.ttmod-imported` stamp (zip size+mtime) inside the
  converted folder; unchanged zips are skipped, a replaced zip is
  reconverted. No-match packs leave a marker under
  `mods/.ttmod-imported/` so they are not rescanned every launch.
- Not auto-imported: `.lua` script payloads (unattended script
  replacement is a different trust decision), PNG/uMod packs (use
  `umod_to_ttmod.py`), Android `.mod` zips. Manual control:
  `loose_to_ttmod.py` in mcsm-mods.
- Opt out: `TTMOD_NO_FOREIGN_IMPORT=1` or `config/no-foreign-import[.txt]`.
  Safe mode also skips it.
- Converted archives are generated locally from the player's game
  files; the source mod's redistribution terms still apply (the
  generated manifest description says so).

Unit-tested against synthetic TTCZ/TTCN fixtures built by an
independent reader/writer (`tests/fixtures/foreign/`).

## Resource-set (resdesc) packages — managed install

Some PC mods (BoundBreaker, the Cutscene Editor) ship as a custom
`.ttarch2` plus a loose `_resdesc_50_*.lua` that registers it as a
resource set. The engine only registers sets from loose resdesc
files in `archives/`, and `files{}` overrides can't serve new loose
scripts to engine `require` (probed 2026-12-16), so TTMod supports
them by **managed install**:

- Convention: a mod folder may carry a `resdesc/` directory holding
  `_resdesc_50_*.lua` descriptions (the `_rescdesc_` misspelling is
  tolerated, as in some shipped files), their `.ttarch2` archives,
  and any loose data subtrees (e.g. the Cutscene Editor's
  `Custom_Cutscenes/*.ini`) — the whole tree installs recursively,
  preserving relative paths. The foreign auto-import writes exactly
  this layout for resdesc-shaped GameBanana/Nexus zips (loose `.ini`
  / `Custom_Cutscenes/**` entries ride along).
- At startup, after the plan is built, the framework syncs enabled
  mods' `resdesc/` files into `<game>/archives/`, tracked in
  `ttmod/resdesc-installed.txt` (mod id, filename, content hash).
  Files are installed atomically; a same-name user file with
  different contents is never overwritten or deleted (hash
  conflict → logged, skipped). Disabling/deleting the mod, or safe
  mode (empty plan), removes its installed files next launch.
- The copy races engine boot like skip-intro's payloads: usually
  lands same launch, guaranteed next launch. Converted mods load
  from the next launch regardless (discovery already ran).

## Cache (`ttmod/cache/<id>/`, framework-owned)
Validated packages extract here when new/changed (size+mtime marker); stale
entries removed when the source vanishes (disabled counts as vanished and
re-caches on re-enable). Non-marker dirs never touched. Runtime consumes
cache dirs and unpacked dirs through ONE code path.

## State (`config/mods.json`, framework/user-owned)
`{"id": {"enabled": false}}`. Missing entry = manifest default (normally
enabled). Packages are never modified. Disabled mods: no overrides, no
plugins, no events. Kept simple on purpose; GUI-ready later.

## Layout (auto-created on first run)
```text
mods/ config/ logs/ ttmod/cache/
```
Logs live in `logs/ttmod.log` (plus `logs/ttmod.exit.log` with a state summary).

## Native code policy
Manifest-declared plugins only (never stray DLLs); PE arch verified;
`WARNING … can execute arbitrary code` logged on every native load.
Packages are NOT sandboxed - stated in logs, CLI info, and here.

## Proven (§33 + matrix case 9)
drop-in .zip → cached → override consumed → disable → silent →
delete → gone + cache cleaned → unpacked identical → originals md5-OK.
