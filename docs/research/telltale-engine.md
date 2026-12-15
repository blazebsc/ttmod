---
kind: game
title: Hooking a Telltale engine (Minecraft Story Mode) with a proxy DLL and a Lua bridge
game: 'Minecraft: Story Mode'
games_also: []
game_version: 'MCSM1 x86 (mcsm1_pc_x86, build 101 2024-RC 2016.05.23, SHA256 88443673…27817f7), Season 1, Steam/pirated retail install, tested under Wine'
platform: windows
engine: unknown
route: native-hook
tools: ['cmake', 'mingw-w64-gcc (Arch)', 'MinHook', 'miniz', 'TelltaleToolKit (archive reading only)', 'python3 + lua5.1/5.2 for offline proofs']
anti_cheat: 'none - single-player, offline. No DRM/anti-cheat was present or touched.'
status: working
agents:
- OpenCode (space-bunny-free)
humans: []
date: '2026-10-03'
links: []
tags: [proxy-dll, packed-exe, lua, minhook, mingw-cross, telltale, menu-ui, agent-properties]
---

# Telltale engine (Minecraft Story Mode) - reverse-engineering field notes

> This doubles as a field note in the [universal-modder](https://github.com/rehan-remade/universal-modder)
> knowledge base (`um kb new --game "Minecraft: Story Mode"`), where there was no prior Telltale entry.
> Kept here because it is the project's memory: the engine facts below cost a full debug cycle each and are
> invisible from static inspection.

> A working mod-loader framework for Minecraft: Story Mode, built clean-room with no game files shipped.
> Route: `dinput8.dll` proxy + MinHook detours, verified in the real game by the human in an interactive
> session. Ships an in-game Mods menu, resource overrides, a plugin ABI, and config-driven menu theming.

## Setup

- **Game:** MCSM1, x86 PE32. The build is identified by PE machine + timestamp + size + FNV-1a64, not by
  name. Unknown/cracked variants (NoDVD/ALI213/CODEX) boot to **idle by design** — the framework detects but
  does not hook, so the game still runs vanilla.
- **Toolchain:** the DLLs are cross-compiled i686 MinGW-w64 from Linux. The system toolchain
  (`mingw-w64-gcc` on Arch/CachyOS, `mingw-w64` on Debian/Ubuntu) provides `i686-w64-mingw32-{gcc,g++}`.
  CI installs it via apt, so local and CI build the same way.
- **Validation gate:** a script checks both DLLs are PE32/i386, export an undecorated `DirectInput8Create`,
  and import **only system DLLs** (no game DLLs). Run it after every win32 build; it catches accidental
  static linking of something odd.
- **Runtime proof needs a human.** Headless/Xvfb Wine exits before the menu ~99% of the time. All visual
  verification was done by the human launching the game and reading `logs/ttmod.log`.

## Route and why

`native-hook`. Rejected: a resource-only override route (too narrow - it cannot change behaviour, and the
whole point was a menu), and reimplementing the engine (weeks). The proxy DLL is the cheapest thing the
Windows loader will run for us, and the game imports DirectInput, so `dinput8.dll` is picked up for free
with no exe patching.

The engine is a proprietary Telltale engine (Lua 5.x scripting, `Agent*` property system, `Menu_Add`-based
menus). No public modding framework for it. The community reference project `telltale_hook` is unlicensed, so
nothing was copied from it - only its broad approach was noted, and clean-room reimplementation used.

## How the game works (what we had to learn)

**Injection.** The exe is packed and unpacks progressively at runtime. Consequences:
- Never detour game code at process init. Doing so hangs Wine reproducibly. File-IO hooks early; everything
  else installs late (~2.5 s), after unpacking.
- Addresses in the packed file bytes are wrong. Find functions by AOB byte pattern and **validate the anchor
  against live memory** before patching, retrying a few times. If the pattern does not match, install nothing
  and log it.

**Two Lua states.** The game runs engine scripts (`_engine.lua`, `StoryBoardTracker.lua`) and menu scripts
(`Menu.lua` and the states menus are built in) in **separate `lua_State`s**. Anything a plugin sets as a
global during a script-load callback does not exist where menus are built. This is the single most surprising
fact in the note.

**The Lua runtime is 5.1 despite version strings.** Exe strings say 5.2.3, but at runtime
`setmetatable` and `_G` are both **nil**. It behaves as a stripped 5.1 environment. `_G` being nil is brutal:
`_G.Foo` throws, and inside an engine callback that kills the process instead of raising a catchable error.
Use bare globals.

**The widget property system.** UI is built with `Menu_Create(ListMenu, ...)`, `Menu_Add(Header|ListButton, id,
label, cb)`, `Menu_Pop()`, and populated **inside** `menu.Populate` (which runs on `Menu_Push`; rows added
before a push land on the *current* menu and vanish). Properties go through `AgentSetProperty` /
`AgentGetProperty` on a widget's `.agent`. `Clone_Find` **throws** on a wrong target and wants the agent, not
the widget table - always wrap engine calls in `pcall`.

- The label text property is exactly `Text Color` - value is a **table with named fields,
  0..1 FLOATS**: `{ r = ri/255, g = gi/255, b = bi/255, a = 1 }`. Integers 0..255 get CLAMPED and render
  stock, which masquerades as "the engine overwrote us". A positional array `{r,g,b}` and a hex string
  are silently ignored. Guessed names (`Color`, `Tint Color`, `Font Color`, `Diffuse`) do **not** exist
  on a label; only `Text Color` read back.
- **Hover/press highlight is engine-owned.** After the float fix the write provably holds
  (`verify-ok (exact)`), yet hover still reverts: a 297-name read-only sweep found no state property, and
  the exe contains no hover concept (`MouseClick` only). The row-highlight is drawn by the engine from
  internal state; changing it needs a native detour, not a Lua property.

**Script crypto does not work (unresolved).** Loose scripts are `\x1bLEo` + opaque bytes; archived ones
`\x1bLEn` + opaque. The widely repeated recipe "strip the 4-byte magic, Blowfish with the profile key
`Mcsm`, prepend `\x1bLua`" **does not decrypt them** - verified: different inputs decrypt to the identical
head, which real encryption cannot do. Do not trust older write-ups of this; the container reports
`IsRawDeflateCompressed` (not encrypted) while entry bytes remain random. Offline decryption is unsolved, so
**read the engine's own UI behaviour at runtime instead** - see below.

## Build steps

```sh
# native tests
cmake -S . -B build && cmake --build build && ctest --test-dir build

# win32 cross-build (separate dir, never mixed)
cmake -S . -B build-win32 -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake \
  -DTTMOD_BUILD_WIN_RUNTIME=ON && cmake --build build-win32
sh tools/verify_win32.sh build-win32

# deploy (after the gate passes)
cp build-win32/dinput8.dll build-win32/ttmod_framework.dll "<game dir>/"
```

A mod is a folder in `mods/` with `manifest.json`, or a `.zip` package. Config lives in `config/<mod-id>.json`.

## Verification

Oracle: the human launches the real game, clicks through the in-game Mods menu, and the framework writes
every decision to `logs/ttmod.log`. Verified working in the real game: mod discovery, enable/disable,
per-mod config, resource overrides, the in-game Mods menu (list -> details -> config rows), and
config-driven label tinting. **Not** verified: MCSM2, and any offline
script decryption. (Hover/press tint states were closed by ADR-001/002:
engine-owned, out of scope.)

## History
Pipeline research in chronological order (all frozen, dead ends kept):
`runtime.md` (M1 probes) → `runtime/load-resource.md` (M2 detour) →
`runtime/lua-pipeline.md` (M6 hunter diary) → the shipped Mods menu
(`../runtime/in-game-mod-menu.md`).

## The Boot resource chain (2026-10/11, skip-intro mod)

`bootTitle.lua` (the press-anywhere intro driver) exists in **six** archives,
and the engine takes the highest-priority copy. Priority order (from the
resdescs' `logicalDestination`/`priority`): episode patch sets
`MCSM_pc_PC_103/104/105/D102_Boot_compressed.ttarch2` (resdescs
`_resdesc_50_PC_*_Boot_01.lua`) > base patch set
`MCSM_pc_PC_P_Boot_compressed.ttarch2` (`_resdesc_50_PC_P_Boot_03.lua`,
priority 550) > `MCSM_pc_Boot_data.ttarch2` (priority 10). Overriding only
Boot_data does nothing — every attempt "didn't take" until all five
higher-priority copies were handled. Discovery via `TTMOD_FILELOG_N`
env (logs every hooked CreateFileW, hit or miss) after Wine minidump
forensics (see `../runtime/in-game-mod-menu.md` bug history).

Patch recipe (what `mods/skip-title` ships):
1. Decrypt the target script: container = ZCTT (TTCZ) — u32 magic,
   u32 window (0x10000), u32 numPages, then (numPages+1) u64 **absolute**
   file offsets (element 0 = payload start; TTK's writer wrongly writes 0,
   which crashes the engine), then raw-deflate chunks. Inner = TTA4:
   u32 version, u32 name-stream **byte** length (page-aligned, NOT a page
   count — same class of bug), u32 entry count, 28-byte rows
   (crc64, abs offset, size, preload, namePage, nameOff), padded name
   pages, entry data. Script chunks are `\x1bLEn` (compiled) with
   modified-Blowfish ECB over `(len-4) & ~7` bytes + raw remainder
   (55-byte key at exe VA 0xc3ea70 — see in-game-mod-menu.md).
2. Patch the bytecode with `tools/lua52_edit.py` (proven round-trip:
   parse → serialize byte-identical). Working patch on
   `bootTitle.lua`'s `Startup` proto: insert
   `SceneHide('ui_boot', true)` + `JMP` to the game's own quick-boot
   path (`GetResetCode()==1` branch: `UserManager_LogIn`,
   `DLCStatus_Refresh`, `SubProject_Switch('Menu','Menu_Main.lua')`).
3. Splice into the inner payload (grow the entry, shift later offsets),
   re-wrap, and serve via the resource-override system
   (`files{"archives/<name>": ...}`) — byte-verified against the raw
   entry dumps after every step. Remove `bootTitle.lua` from the five
   higher-priority archives so the engine falls through to the patched
   copy.
CONFIRMED IN-GAME 2026-11-02: black screen with the loading indicator
~1.5s, then the main menu. No logos, no title, no press.

Shareable form (2026-12, code only — no game content in the repo):
`examples/skip-intro` is a small native plugin that performs steps
1–3 at load time, on the player's own archives: Blowfish tables and key
are read from the game exe (signature-checked), the chunk is patched by
a Lua 5.2 proto-walker, the five shadow entries are removed, and the
results are written into the mod's own `files/archives/` payloads
(4-byte placeholders in the repo satisfy `files{}`). Outputs were
verified byte-identical to the hand-spliced staging above. The older
timed-volley example (same mod id) was removed from the repo.
Re-confirmed in-game
2026-12-11 with the plugin-generated payloads: ~1.5s black, main menu.

## Custom skins (character-select textures, 2026-12-15)

Appearances are texture swaps on one Jesse mesh: `Menu_CharacterSelect`
sets the model's Texture property to `skM1_jesse{Male,Female}{A,B}.d3dtx`
(empty slot = base `skM1_jesse{Male,Female}.d3dtx`). Screen order:
top row female (base/A/B), bottom row male (base/A/B) — bottom-middle
is Male A. Portrait tiles are static pre-rendered images (they do NOT
follow the texture swap; only the 3D model does).

The skin textures live in **eight** archives (same shadow-chain trap as
bootTitle): `MCSM_pc_Menu_txmesh.ttarch2` (base) plus patch sets
`PC_P_Menu`, `PC_103/104/105/106/107_Menu`, `PC_D102_Menu`
(`_compressed`). Swapping only the base copy silently does nothing.

Texture format: raw **128×128 BGRA**, single level, 270-byte header
(`len == 270 + 128*128*4`). Recolor proof (2026-12-15, in-game
confirmed): hue-rotate +140° the pixels with HSV saturation > 0.5
(clothes shift; skin at ~0.4 saturation mostly survives but saturated
skin accents tint too — tune threshold per look), splice the entry
into all eight archives (mcsm-sdk `Archive.create` with source
settings, or inner-payload splice), serve via `files{}` overrides.
Result: Male A with teal pants/hair and purple suspenders, all other
appearances stock. Magenta-fill variant used first to prove the load
path before any aesthetic edit.

Shareable form (not yet built): a generator plugin in the skip-intro
pattern — read the player's own Male A texture at init, recolor by
config-driven rules, write the eight payloads. Ships no game content.

Java-skin import (proven 2026-12-15): a Minecraft Java 64×64 skin's
body regions convert cleanly onto the Jesse atlas components
(flood-fill components of the atlas; torso block ← Java
(12,16,20×16), leg strips ← (16,48)/(32,48) 16×16, arm strips ←
(40,16) 16×16, nearest-neighbor fit into each component bbox,
masked). Synthetic test skin (red shirt, purple sleeves, teal pants)
wore correctly on Male A in-game: torso/arms/legs took the Java
colors, head untouched at first (portrait tiles are static and never
follow). A shareable importer is the same generator pattern — user
drops a Java skin PNG, a converter tool writes the payloads; no game
content shipped either way.

Head mapping (added 2026-12-15): Jesse's face is five meshes
(`skM1_jesseMale_{head,eyes,mouthDefault,brows,hair}.d3dmesh`, split
per part in Menu_txmesh) sharing one atlas. Their UVs were dumped
via TelltaleToolKit's meta parser (extractor `-m` mode in `re/`):
positions in vertex buffer 0 (24 B verts: pos float3 @0, bones @12,
normal s16n @16), UVs as fp16 pairs in buffer 1, indices u16.
Rasterizing triangles in UV space and classifying by dominant
normal gives an atlas-pixel → Java-texel table (798 px): base layer
for head/eyes/mouth/brows, overlay (second head box) for hair,
front = +Z (eyes mesh z=+0.252). The table ships embedded in the
converter; converter output verified byte-identical to the
body-only in-game-proven texture plus this head mapping; head
mapping then confirmed in-game 2026-12-15 (Java-skin blue eyes,
skin tone and hair fringe on the Male A model; default-expression
mouth still Jesse's teeth — mouth variants not yet mapped).
Female mapping (same day): FemaleA texture uses a 272-byte header
(pixel offset = u32@4 + 92, varies per texture — MaleA 270, MaleB
266); body-job origins identical to Male; female UV table (730 px)
from skM1_jesseFemale_{head,eyes,mouthDefault,brows,hair} meshes.
**Female A confirmed in-game 2026-12-15** (screenshot: Java-skin
body/face on the Female A model). Canonical
home: github.com/blazebsc/mcsm-mods `tools/skin-converter/`
(drag-drop `convert-skin.bat`, stdlib-only Python, vendored MIT
mcsm-sdk). Limits: Male meshes only, default-expression mouth.

## Gotchas

1. **A mod's plugin never loads, silently.** A `plugins/` folder with no `"plugin"` key in the manifest
   loads as resource-only; the mod appears in the menu and does nothing, with no warning. Declare
   `"plugin": "plugins/<name>.dll"`. The loader now logs this case. Always confirm
   `plugins: <id> initialized (rc=0)` appears in the log; zero `plugins:` lines means it is not loading.
2. **Two Lua states.** Plugin globals set on the engine state do not exist on the menu state. Replay queued
   chunks per menu state.
3. **`_G` is nil.** Any `_G.X` throws, and in a callback that kills the process. Bare globals only.
   `setmetatable` is nil too (5.1).
4. **The runtime is 5.1, but stock `lua5_1` and `lua5_2` both provide `_G` and `setmetatable`.** An offline
   harness running the real Lua file will stay green while the game is broken. Run proofs under **both**
   interpreters *and nil out `_G`* in the stubs.
5. **Declaration order is load-bearing in game Lua.** A reference to a later `local` is a nil global at call
   time, and inside a callback that is a hard process kill, not an error. This crashed the game twice.
6. **Do not `tostring()` an engine agent.** Agents are userdata; `__tostring` can fault. Log property
   names, never the object. Compare read-back values only when `type()` says string/number.
7. **Never spray unknown property names during a screen build.** Discover properties once, explicitly, then
   reuse the proven one. A per-label retry loop over guesses is what crashed a menu.
8. **The engine renders a fixed number of list rows per menu.** Rows past that are added but render blank
   (hovering one shows its label). Paginate any generated list, e.g. a colour picker.
9. **A labelled colour property does not imply a state-specific one exists.** A
   297-name read-only sweep found only `Text Color`; no hover/press variant
   exists, and the exe has no hover concept at all. The white you see on hover
   is the engine's own row-highlight rendering. Themed base colour verified
   holding exactly (0..1 floats); hover tint is an engine-owned limitation
   unless a native detour is authorized.
10. **`AgentGetProperties` returns `(type-name, props-table)`-shaped values;**
    accept answers from ANY return, not the first. Its first return is a type
    name (`__ScriptObject`), which a first-value-only parser mistakes for the
    answer.
11. **Menus have a hard row budget** and generated palettes must be paged or they render as empty boxes.

## Assets

None. No art, audio, or 3D were needed; the framework ships no game content.

## Why this note exists

There was no prior field note for any Telltale game. The engine-specific facts above (two Lua states, nil
`_G`, `Text Color` as a named-field table, the packed-exe detour timing, and the plugin-declaration trap)
each cost a full debug cycle to find and are all invisible from static inspection.

## Meta streams + full-corpus decompile (added 2026-10-21)

- `.prop/.scene/.dlog/.landb` are ALL Meta-stream (class-ID-serialized) data; TelltaleToolKit ships
  NO `metaClassDatabase` profile for *any* game, so typed decode requires the engine's own registry.
- The registry was found statically in the Ghidra bulk decompile of the unpacked image: static
  initializers write class descriptors into `.data` (e.g. `_DAT_00dff2a8 = "Baseclass_PropertySet";`
  then per-property `{name, type-token, offset}` triples; 1,334 name assignments in one cluster) and
  `FUN_00433170(size,"ClassName")` is the object-factory registry. Recovering it = the offline MCDB.
- Full-corpus numbers (scripts/native dumps, census of 174 archives) live in the research sandbox:
  `re/MODLOG.md` in the workspace root (game-derived, never shipped/committed).

## ttarch2 container format (verified 2026-10-22, 174/174 archives)

Reconstructed from the shipped data, then implemented in C++ and checked entry-for-entry against
TelltaleToolKit's dump on **all 174 installed archives** (byte-identical). Implementation:
`re/mcsm-cpp/` (research sandbox, not shipped).

- **Container header** (little-endian): u32 magic — `TTCN` 0x5454434E (52 files), `TTCZ` 0x5454435A
  (122 files); the bytes on disk are byte-reversed (`ZCTT`), i.e. read the u32, don't match ASCII.
  - `TTCN`: i64 payload length, raw payload at +12.
  - `TTCZ`: u32 window size (65536), u32 chunk count, then chunk count+1 **u64 ABSOLUTE file
    offsets**. Chunks are **raw DEFLATE** (no zlib wrapper) and **not encrypted** in MCSM's
    archives; a chunk whose stored size equals the window size is stored raw.
- **The offset trap**: element 0 of the cumulative table is the *payload start* (absolute file
  offset), not 0 — treating the table as relative offsets yields garbage that still "inflates"
  sometimes. The engine writes absolute offsets too; relative ones crash the game at boot.
- **Inner TTA header**: u32 version — on disk `4ATT` (= `TTA4` read as LE u32 0x54544134; the
  ASCII marker is byte-reversed), `2ATT`/`3ATT` for TTA2/TTA3. TTA2/TTA3 carry an extra reserved
  u32; TTA4 does not. Then u32 name-stream byte length, i32 file count, then per entry:
  u64 name CRC, u64 offset (relative to files_offset), u32 size, u32 preload size, u16 name page
  index, u16 name page offset (TTA2 swaps the last two for an extra u32). Names live in a
  page stream (64 KiB pages, name at page*0x10000 + offset); resource bytes start at
  files_offset + entry.offset.
- **Resource-level crypto**: Lua chunks inside archives carry a 4-byte marker `\x1bLE` + `n`/`o`,
  then a Blowfish-ECB body in 8-byte blocks (55-byte key), then an unencrypted tail. Tools
  re-magic decrypted chunks as `\x1bLua` and write the tail to a sidecar file.
- **Tooling caveat**: TelltaleToolKit's *current* reader reads an extra u32 compression type for
  `TTCZ`/`TTCe` that the shipped MCSM archives do not contain — the older prebuilt DLL parses
  these files, the current source tree does not. Don't trust upstream's newer container reader
  for `TTCZ` without re-checking against real bytes.

