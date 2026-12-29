# ttmod - Telltale Mod Framework (Minecraft: Story Mode first)

## Normal use

1. Install TTMod Framework once (copy `dinput8.dll` + `ttmod_framework.dll`
   beside `MinecraftStoryMode.exe`).
2. Launch MCSM once - the framework creates `mods/`, `config/`, `logs/`, `ttmod/`.
3. Download a mod (`.zip` file).
4. Drag it into `mods/`:
   ```text
   Minecraft Story Mode/
   ├── mods/
   │   ├── BetterDialogue.zip
   │   └── MyTestMod/
   │       └── manifest.json
   ├── config/      ← framework/user state (mods.json)
   ├── logs/        ← ttmod.log
   └── ttmod/       ← framework-owned cache (do not touch)
   ```
5. Launch the game. The mod loads automatically.
6. Delete the `.zip` to uninstall. Disable via `config/mods.json`
   (`{"MyMod": {"enabled": false}}`) without deleting anything.

You may also place an unpacked mod directory containing `manifest.json`
directly into `mods/` for development/testing - same system, no repackaging.

Mod format, discovery, state, and security: `docs/runtime/mod-packages.md`.
Making your own mod, all five ways:
`docs/user/making-mods.md`.

## Developer builds

```sh
cmake -S . -B build && cmake --build build && ctest --test-dir build
./build/ttmod detect "/path/MinecraftStoryMode.exe"
./build/ttmod package create mymod/ mymod.zip
```

Windows cross-build + Wine validation: `docs/development/cross-compiling-windows.md`,
`docs/testing/mcsm1-wine.md`.

Platforms (Windows, Linux/Proton, macOS/Wine, Android patched bundle):
`docs/user/platforms.md`. Android export: `ttmod android <moddir|mod.zip> --out DIR`.