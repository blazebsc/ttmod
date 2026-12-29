# Platforms (Windows, Linux, macOS, Android)

TTMod has one mod format and one core runtime. Where the game itself has no
native platform (Linux, modern macOS for S1), TTMod runs through the same
Win32-compatible game build. Android uses the loader already embedded in the
patched MCSM bundle and exports `.mod` packages for it.

| Platform | In-game runtime | TTMod CLI | Status |
|---|---|---|---|
| Windows (S1 PC x86) | `dinput8.dll` + `ttmod_framework.dll` | `windows-x86.exe` | native, supported |
| Linux | Steam Proton / Wine running the PC build | `linux-x64` | same Win32 loader as Windows; documented & tested under Wine |
| macOS | Wine-based wrapper running the PC build (native S1 is 32-bit dead end) | `macos-universal` (x86_64 + arm64) | CLI built/tested on CI; runtime follows the same Wine path as Linux |
| Android | patched S1 bundle's own `.mod` loader | `ttmod android` export | Lua/resource subset + real-device proof (below); native plugins unsupported |

## Windows

Standard install from [install.md](install.md): copy `dinput8.dll` and
`ttmod_framework.dll` beside `MinecraftStoryMode.exe` and launch. No launch
option is needed. The CLI is `ttmod-cli-<ver>-windows-x86.exe`; the source
tree builds tests and CLI natively or cross-compiles the game DLLs with
MinGW (`docs/development/cross-compiling-windows.md`).

## Linux

There is no native Linux build of MCSM Season 1. Run the Windows game through
Steam Proton (or Wine) and copy the same two DLLs into the game folder. Add
this to the Steam launch options:

```text
WINEDLLOVERRIDES="dinput8.dll=n,b" %command%
```

The native CLI is `ttmod-cli-<ver>-linux-x64`; build from source with
`cmake --preset linux-release` on other architectures. Details and
troubleshooting: [install.md](install.md), [troubleshooting.md](troubleshooting.md).

## macOS

Native MCSM Season 1 for macOS is 32-bit only and does not run on current
macOS; Season Two is out of scope. Two routes exist:

- **PC build under a Wine-based wrapper** (CrossOver or a Wine setup capable
  of 32-bit Windows apps; Boot Camp/VM also works). Install the Windows build
  inside the wrapper, copy `dinput8.dll` and `ttmod_framework.dll` beside
  `MinecraftStoryMode.exe`, and set `WINEDLLOVERRIDES="dinput8.dll=n,b"` in the
  wrapper's environment. This uses the identical Win32 loader path proven
  under Proton/Wine on Linux.
- **iOS IPA on Apple Silicon** is a separate Arm64 app, not a desktop macOS
  runtime; TTMod's Win32 DLLs do not load into it.

The CLI is shipped as `ttmod-cli-<ver>-macos-universal` (x86_64 + arm64).
`templates/_shared/ttmodw` selects it automatically on Darwin. Building from
source works with the standard CMake/Xcode command-line tools.

## Android

Android does not load TTMod's Win32 DLLs or native plugins. The patched
Season 1 bundle (`MCSM-S1-Universal-Bundle-2.0.1.apks`) already has a mod
loader that runs `Mods/<Name>/lua/*.lua` and mounts `resources/` sets. TTMod
exports Lua/resource mods into that `.mod` format:

```sh
ttmod android path/to/MyMod --out dist-android
# also accepts a packaged MyMod.zip
```

This writes `dist-android/<Folder>.mod` (a ZIP with one top-level folder:
`mod.json`, `lang/english.json`, `lua/main.lua`, and optional
`resources/*` + generated `_resdesc_50_<Folder>.lua`).

Install:

1. Install the patched S1 bundle; the mods folder is
   `/sdcard/Android/data/com.telltalegames.minecraft100/files/Mods`.
   (First launch extracts the OBBs from the APK; allow it to finish.)
2. Push/copy the `.mod` into `Mods/` and restart the game.
3. Check the in-game Mods/Config UI or `adb logcat | grep BinaryPatcherMCSM`
   for `mods: ... installed` and script log lines.

What runs through the generated shim:

- `ttmod.log.*`, `ttmod.version.string()`
- `ttmod.config.*` — manifest `config` defaults are seeded; values persist
  through the loader's `MCSM.ReadSettings` / `WriteSettings`
  (`Mods/<Folder>/settings.json`).
- `ttmod.mods.list/get` — Android sanitizes ids (removes dots); the shim
  matches both the original TTMod id and the sanitized id.
- `ttmod.game.state/get/set`, `ttmod.fs.read/write` — `state` is a passive
  zero snapshot; `get/set` and `fs` are in-memory per script run.
- `ttmod.events.on/off/emit` — in-memory bus for callbacks emitted by the mod
  itself; built-in gameplay events and timers do not run natively.
- `ttmod.scheduler.*`, `ttmod.input.*`, `ttmod.ui.*`, `ttmod.apis.*` — safe
  no-ops/empty results so script mods load instead of crashing; `ui.queue` is
  ignored and `ui.menu_button` does not add a real row.
- Native plugins (`plugin` / `plugin.dll`) cannot run. Export fails unless
  `--allow-skip-plugin` is passed, which drops the native part and keeps the
  script/resource parts. Luau and Telltale-Lua entrypoints are skipped.

Resources: `files{}` payloads are copied into `resources/` and registered by a
generated resdesc matching the official loader fields. On a real Galaxy S23
Ultra (Android 17, arm64) with patched S1, exported HelloLua + ConfigShowcase
ran (`2 mod(s) installed, 2 script(s) run`, config persisted across launches)
and a resource-only probe registered its description (`1 resource
description(s)`, 3 total). The emulator's empty-`MCSM_MODS` case does not
occur on that device. A resource payload must already be Android-compatible
(`.ttarch2`/formats for the device GPU); TTMod's Android export is a packager,
not a texture/mesh format converter.

Also see `docs/research/android-patched-bundle.md` for the loader format,
GPU variants, and loose `Archives/` auto-conversion path.
