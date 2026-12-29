# Android patched bundle (Universal Bundle 2.0.1) — base.apk inspected 2026-12-16

Method: S1 patched/vanilla `.apks` downloads were still in progress
(browser `.part`, finals 0-byte), but the stored `base.apk` entries at
offset 0 were already complete in the partial files (payload starts
after the 30-byte local header + name; extracting `[hdr, hdr+csize)`
gives valid APKs). Episode splits are byte-identical between patched
and vanilla (same sizes), so **all patching lives in base.apk**.
S2 patched base.apk (1,069,799,777 bytes stored) is likewise already
present in its partial file; S1 was inspected in depth.

## base.apk diff (patched vs vanilla, S1)

- **Native libs**: x86 `libGameEngine/libSDL2/libfmod/libfmodstudio/libmain`
  dropped entirely. arm64-v8a + armeabi-v7a kept, rebuilt (sizes all
  change; arm64 `libmain.so` 246,672 → 69,080). New in both ABIs:
  `libBinaryPatcherMCSM.so` (169,376 arm64 / 108,788 v7a; ELF,
  Android 24+, NDK r28c, stripped).
- `classes.dex` 6,100,460 → 6,143,400; `AndroidManifest.xml`
  6,088 → 13,232 (added components/permissions for the mod UI).
- `assets/res0` 1,766,572 → 1,759,084; `assets/res2`
  780,425,335 → 842,621,298. Both are extensionless zips.

## Where the mod-loader core lives: inside the .so, no core.lua file

`libBinaryPatcherMCSM.so` embeds the loader as Lua source strings.
It hooks the engine's `AssembleResourcesStart()`:

```lua
function AssembleResourcesStart() MCSM_RegisterMods() end
```

`MCSM_RegisterMods()` (runs in the global environment after the
game's own resdescs registered) scans installed mods on device
storage, registers each mod's `resources/` descriptions
(`_resdesc_50_*.lua` sets at the mod's priority), and after the
core, runs every enabled mod's `lua/*.lua` **after every scene
load**, called with `(MCSM, mod)`. The `MCSM.*` API surface mirrors
the samples decoded earlier: `Mods` list, `Text`, `AddSettingsEntry`,
`HideSettingsEntry`, `OnCheck`, `ReadSettings/WriteSettings`,
`OnMenuPush`, `AddVideoRow`, `ConfigRows` (cross-mod rows),
`SetModEnabled`, `UninstallMod`, `Log`, `Version`, `PushPage`,
`InPauseMenu`. Settings persist per-mod in `settings.json` (the
PC-side samples had no persistence API; Android does).

There is **no loose `core.lua`** anywhere in base.apk — grep of the
.so strings finds zero `core.lua`/`.mod` path literals; mod
discovery root is constructed natively (Java/dex side likely).

## assets/core/ (new in patched): two always-on resource sets

Plain-text (unencrypted!) resdesc Lua, unlike PC LEo chunks:

- `Android_MCSM_Fixes` priority 900, `enableMode="constant"`,
  archive `MCSM_android_Android_MCSM_Fixes_compressed.ttarch2`
  (1,238 B, TTCZ readable with the PC MCSM key): only 3 entries —
  `ui_panelsStoreBig_buttonReference_pageButton{Down,Both,Up}.chore`
  fixing the Classic Episodes page list chores.
- `Android_MCSM_ChineseFonts` priority 2200, `enableMode="localization"`,
  `setName="Chinese"`: repaired Chinese font set (6.6 MB archive).

## assets/res2 → patch.obb: where patched resources install

`res2` is a zip of two OBBs: `main.10129…obb` (777,022,337 —
byte-size identical patched/vanilla) and
`patch.10135…obb` (**3,402,570 → 65,598,533**, all the growth).
The OBB is itself a TTCN ttarch2 (54 entries, PC key reads it):
per-episode HD texture sets (`HDTexturesMenu_all` 39 MB, 101–105,
Female102/104, UI, Boot), shader fixes (`…_Shdrs_shaders`),
Boot/Menu fixes (BF/GP/CR sets), and `101-NNN_Available` data sets
(episode-unlock), **each paired with an `_resdesc_50_*.lua` entry
inside the archive**. So on Android, patched content installs by
mounting a bigger patch.obb whose internal resdescs register sets —
the same resdesc mechanism as PC foreign mods, delivered inside
the OBB instead of loose files in `archives/`.

## Split equality verification (from partial downloads, 2026-12-16)

Bundles download slowly via LibreWolf (`.part` files, finals
0-byte); local-header walk + payload CRC32 over arrived regions:

- **S1 episodes 8, 7, 6**: payload CRC32 computed from the arrived
  bytes equals patched ≡ vanilla (and equals each header CRC) —
  byte-identical, no segment holes. Episode 5: headers match,
  payload complete on patched side only. Episode 4: headers match,
  neither side complete yet.
- **S2**: patched side has base + 9 langpack splits arrived;
  vanilla side lags (different entry order). `split_episode5.apk`
  headers match; payload CRC comparison pending arrival.
- `base.apk` headers differ patched-vs-vanilla as expected (the
  diff above).

Final verification (2026-12-16, bundles landed): all four finals
pass full `testzip` CRC (S1 patched 5.2 GB sha256 713c765e…,
S1 vanilla 5.1 GB c2c1dc59…, S2 patched 4.9 GB 34d78efb…,
S2 vanilla 3.6 GB cec9e084…). Central-directory comparison:
S1 — same 8 entries, only `base.apk` differs, all 7 episode
splits size+CRC identical. S2 — patched adds 8 `split_langpack-*`
entries the vanilla bundle lacks; of the common entries only
`base.apk` differs, all 4 episode splits identical. Android
recon closed except on-device `.mod` acceptance testing
(needs a device/emulator with the patched bundle installed).

## S2 patched base.apk (same partial-download extraction)

S2 entry order differs (vanilla starts with `split_episode2.apk`;
patched starts with `base.apk` 1,069,799,777 B). Diff is simpler
and **additive only** — nothing removed, x86 kept (unlike S1):

- Added `libBinaryPatcherMCSM2.so` in **all three ABIs**
  (arm64 97,848 / v7a 93,404 / x86 96,508).
- Engine libs (`libGameEngine`, SDL2, fmod…), `libmain` unchanged
  in size — S2's patcher does not replace engine binaries (S1's did).
- `assets/core/MCSM2_android_Core_compressed.ttarch2` (2,926 B,
  priority 500, `logicalDestination="<Menu>"`): 9 chore entries
  (carousel slide transitions + locked-toggle/button chores).
  Opens with the **S1 archive key** (same Blowfish key both seasons).
- `assets/res2` 1,037,102,553 → 1,104,518,645 (+67 MB patch.obb
  growth, same mechanism as S1); dex +47 KB, manifest +7 KB.

## Official .mod decompiles + TTMod→Android chain (2026-12-16)

All 10 official mods re-downloaded from the megathread fastcloud
links (`/s/<token>/download` — Nextcloud shares) and decompiled:

- Structure uniform: one top folder, `mod.json`, `lang/*.json`,
  `lua/*.lua` (plain source), optional `resources/` ttarch2 +
  `_resdesc_50_*.lua`. **New finding: loader supports native mods** —
  Pillarbox ships `native/{arm64-v8a,armeabi-v7a,x86}/libpillarbox.so`
  loaded by its Lua (UIProfile likewise tiny `.so` per ABI). TTMod
  native plugins use a different ABI and still can't convert.
- Resdesc priorities vary by purpose: DebugMenu S1 101 / S2 5000,
  Pillarbox 950, PocketUI sets ~950-class; ours defaults 101.
- Config mod (S1) API surface in use: AddSettingsEntry, PushPage,
  AddToggle/AddWideButton/AddInfoRow, ConfigRows, Mods list,
  SetModEnabled/UninstallMod (marker-file semantics in core Lua).
  Borders/Pillarbox use ReadSettings/WriteSettings (persistence
  exists on Android loader — converter shim's in-memory config is
  now known-lossy; wiring ttmod.config→MCSM.ReadSettings is a
  follow-up).
- PocketUI S1 is 255 MB: 8 resource sets (Menu ttarch2 alone
  258 MB) — full Pocket UI port, not a tweak.

Conversion chain tested end-to-end (offline): TTMod mods
hello-lua/counter-lua/config-showcase → `.mod` OK; mixed-demo/
skip-intro rejected (native plugin, by design); menu-theme not
convertible (no lua entrypoint/files{}). GameBanana chain:
Nexus Freddy torso-only → loose_to_ttmod → ttmod_to_android →
structurally valid `.mod` (generated resdesc matches official
format field-for-field; PC-named rebuilt archives in resources/).

**On-device acceptance (Pixel_10 emulator, patched S1):** bundle
installs and runs; loader logs `mods: HelloLua.mod installed
(1 folder(s))` and `Hello TTMod Lua 1.0.0 (0 resource
description(s), 1 script(s), 0 native libraries)`, `2 installed`
(with official Config). Mod scripts run after the Data Folder
tree is confirmed in Settings → Data Folder (SAF picker; confirm
affordance not found via UI automation on API 37 DocumentsUI —
mods visible in picker under MCSM > Mods). Full Freddy on-device
visual test still pending.

**Update 2026-12-17 (emulator, Pixel_10 wiped to 16 GB userdata):**
patched S1 installs (needs ≥ ~15 GB device-free for PM's check)
and runs. Loader (Java `ConfigApplication`, decompiled with jadx)
installs pushed `.mod`s and scans them into the `MCSM_MODS` env
string (tab-separated M/L/R/N/S/C records) — logcat proves our
conversions accepted at that level, including Freddy:
`Freddy Torso (test) 1.0.0 (1 resource description(s), …)`,
`3 installed`. `DataFolderActivity` turns out to merely open the
external `Mods/` dir in a file manager (no SAF grant involved).
However the native→Lua handoff returns empty on this emulator:
core Lua logs `0 mod(s) installed, 0 script(s) run` in menu and
gameplay envs and `0 resource description(s) registered`, so
mod *scripts* don't execute and resource sets don't mount here —
`getenv("MCSM_MODS")` in the patcher sees nothing despite Java
`Os.setenv` (load-order/environ quirk; possibly emulator-specific).
On-device acceptance is therefore proven to the install/count
level, not yet to script execution.

**Loose-drop path works today (2026-12-17):** dropping a PC
`.d3dmesh` loose into `files/Archives/` gets it converted in place
by `ConfigApplication.convertPcTextures` (`mods: Archives: 1 PC
model(s) converted to Android's`, file shrank 1,051,577 → ~869K)
and served over the game's own via the generated `MCSMArchives`
set (priority 5000) — no MCSM_MODS env involvement (pure Java +
engine loose-file lookup). So GameBanana-style loose payload mods
work on Android *now* by unzipping into `Archives/`; PC textures
get BGRA→ARGB + format-byte conversion and PC meshes go through
the loader's MeshConverter. Entries *inside* ttarch2 archives are
not converted — for those, extract entries loose into `Archives/`
instead of wrapping in a `.mod` ttarch2. Native `.so` mods are
gated by the same empty env handoff (Pillarbox counted by Java,
never loaded on this emulator).

## Vanilla OBB resource dump (downloaded zip inspected 2026-12-29)

`MCSM Episode 1 - Android-20261229T021508Z-1-001.zip` (1.3 GB) is not an APK:
`readme.docx` + four nested zips of extracted **vanilla** Episode 1 OBB
contents, two GPU variants only:

- `androidGPU1-*` = Mali (build 10129 main / 10135 patch), 111 + 34 files
  (71 + 19 `.ttarch2`, 40 + 15 plaintext `_resdesc` Lua).
- `androidGPU3-*` = Adreno (30129 / 30135), same counts. Adreno is the new
  set; the Mali sizes match the vanilla S1 `.apks` base `res2` OBBs.
- No APK/loader libs, no episodes 2–8, no Tegra/PowerVR, vanilla small patch
  (not the patched 65 MB patch OBB).

Useful properties verified with TTMod's own tools (`ttmod inspect/archive`
reads every sampled archive; stored TTCN prints the magic warning but works):

- Android `.lua` archive entries are **plain Lua 5.2 bytecode** (`\x1bLuaR`),
  not PC's encrypted `\x1bLEn`; `tools/lua52_dis.py` disassembles them
  directly. Engine Lua has 38 scripts (`PurchaseManager.lua` differs from PC);
  `Menu_Store.lua` / `Menu_DLC.lua` live in Android menu data archives.
- `.d3dtx` header format field at `0x6c` is `7` on Android (PC `2`); Android
  Ep1 `Minecraft101_txmesh` has 5658 entries vs PC 5630 (`resize_*` textures);
  101 textures differ between Mali and Adreno (e.g. `2,097,450` vs
  `1,048,874` bytes).
- `.d3dmesh` differs too (MSV5 header version 15 vs PC 13; sample 4535 vs
  4475 bytes). Good corpus for an Android-native texture/mesh converter.

## TTMod `android` export + real-device proof (2026-12-29)

`ttmod android <moddir|mod.zip> [--out DIR] [--allow-skip-plugin]` replaces
the standalone Python converter for practical use: same `.mod` layout,
generated / seeded config defaults from manifest schema, sanitized-id
matching for `ttmod.mods.get`/`list`, soft no-op shims for input/ui/scheduler/
events/fs/game-KV on Android, and native-plugin rejection unless skipped.

**Real phone (Galaxy S23 Ultra, Android 17 arm64):** installed patched S1
`base.apk` only (first launch extracted `main.10129` 777 MB + `patch.10135`
65.6 MB OBBs from `assets/res2`; a `DeprecatedTargetSdkVersionDialog` needs
OK), pushed exported `HelloLua.mod` + `ConfigShowcase.mod` into
`/sdcard/Android/data/com.telltalegames.minecraft100/files/Mods/`, restarted:

- loader unzipped both, logged `2 installed`, `2 script(s) run`;
  `ttmod.log.info` lines reached logcat under `BinaryPatcherMCSM`;
  config persisted in `Mods/HelloLua/settings.json` (`{"level":4}`) across a
  second launch (`level before=4`).
- `SessionTracker.mod` loaded (events/scheduler/ui shims no-op safely).
- `ResProbe.mod` (resource-only, `resources/ProbeA.ttarch2` + generated
  resdesc) registered: `Android Resource Probe ... (1 resource description(s))`
  and total `3 resource description(s) registered`.
- Unlike the emulator, `MCSM_MODS` handoff works on this real device; the
  earlier empty-env blocker is emulator-specific.

## Implications for TTMod-side work

- The Android `.mod` format (`ttmod_to_android.py` output) matches
  this loader's expectations (mod.json, lua/ re-run per scene,
  resources/ + generated `_resdesc_50_` sets) — shape confirmed
  against the real loader binary, still not device-tested.
- PC has no equivalent native hook: PC resdesc mods remain the
  documented gap (see cutscene-editor-boundbreaker.md).
- Episode split APKs need no inspection (identical patched/vanilla).
