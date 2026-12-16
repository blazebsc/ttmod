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

## Implications for TTMod-side work

- The Android `.mod` format (`ttmod_to_android.py` output) matches
  this loader's expectations (mod.json, lua/ re-run per scene,
  resources/ + generated `_resdesc_50_` sets) — shape confirmed
  against the real loader binary, still not device-tested.
- PC has no equivalent native hook: PC resdesc mods remain the
  documented gap (see cutscene-editor-boundbreaker.md).
- Episode split APKs need no inspection (identical patched/vanilla).
