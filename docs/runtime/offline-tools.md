# M12 offline tooling (no runtime changes)

## `ttmod inspect <file.ttarch2>`
TTARCH2 header probe: magic, size, raw `u16[4]` / `u64[3]` / 16-byte tag.
Field semantics are Unknown (payload format = future work; references:
TelltaleToolKit MIT, TTG-Tools GPL external-only). Rejects non-archives.
Example (MCSM_pc_Boot_data.ttarch2): `ZCTT`, `{0,1,3,0}`, `{44,1171,12530}`.

## `ttmod map <ttmod.log>`
FALLBACK for forensics on logs that predate the structured snapshot in
`ttmod.exit.log` — not the primary path. New sessions: parse the exit-log
JSON line (see game-state.md). Boot file-open map: totals by category/ext,
first-seen resdesc/archive/save lists. Proven identical output on a real
400-open log. Routes through the same single classifier
(`logmap_feed()` → `classify_category()`), so replays agree with live counts.

## `ttmod archive list|extract|replace|extract-all <file.ttarch2> ...`
Archive tooling on the core TTARCH2 reader/writer (`ttmod/ttarch.hpp` +
`ttmod/ttarch_write.hpp`, shared with foreign auto-import):
`list` prints container type/version and every entry (`size name`);
`extract <archive> <entry> <out>` writes one payload to an explicit file;
`replace <archive> <entry> <replacement> <out.ttarch2>` rebuilds the
archive with one payload swapped (all other entries, gaps and tail copied
verbatim; writes `<out>.ttmod-tmp` then renames);
`extract-all <archive> <dir>` writes every entry into a fresh directory
(path-safe: unsafe entry names abort); `swap <archive> <entryA> <entryB>
<out.ttarch2>` exchanges two payloads; `rotate-names <archive> <shift>
<out.ttarch2>` rotates entry name pointers among rows (each lookup by name
resolves to a different payload with no data copied/reordered; used by the
voice-gremlin generator). Verified on the `FakeA.ttarch2` fixture (3
entries; replace/extract/extract-all/swap/rotate round-trips) and the retail
MCSM1 `MCSM_pc_Menu_data.ttarch2` (456 entries). Content-authoring only;
never modifies the input archive or game files.

## `ttmod package ...`, `ttmod detect`, `ttmod mods ...`
Dev/advanced CLI (normal users never need it): create/validate/info packages,
detect exes, list/info/enable/disable mods (state file edits).

## `ttmod android <moddir|mod.zip> [--out DIR] [--allow-skip-plugin]`
Exports a TTMod Lua/resource mod as an Android patched-loader `.mod`:
`mod.json` + `lang/english.json` + `lua/main.lua` (with a `ttmod.*`→`MCSM.*`
shim, manifest config defaults seeded, soft no-ops for unsupported APIs) and
optional `resources/` + generated `_resdesc_50_<Folder>.lua`. Native plugins
are rejected unless `--allow-skip-plugin`. Platform details and real-device
proof: `docs/user/platforms.md`, `docs/research/android-patched-bundle.md`.

## Policy
Offline tools never modify game files; extraction targets are explicit;
no RE claims beyond demonstrated parsing (see test_offline).
