# Install + use TTMod (normal users)

## 1. Requirements
- A legitimate Minecraft: Story Mode Season 1 PC install (Steam-era build).
  Only the builds in `docs/games/mcsm1-support.md` are tested - other builds
  safely idle with a log message instead of loading mods (the game still
  plays normally; you just get no mods).
- Windows, or Linux via Steam Proton (Wine 8+), or macOS via a Wine-based
  wrapper capable of running the 32-bit PC build. Android uses the patched
  bundle's loader + `ttmod android` export; see [platforms.md](platforms.md).

## 2. Install the framework (once)

**Windows (Steam):** right-click the game → Manage → *Browse local
files*. Copy these two files into that folder (beside
`MinecraftStoryMode.exe`):

```text
dinput8.dll
ttmod_framework.dll
```

**Linux / Proton:** same folder, **plus** this Steam launch option
(game Properties → General → Launch options; append it, don't
replace what's there):

```text
WINEDLLOVERRIDES="dinput8.dll=n,b" %command%
```

Native Windows: do **not** add the launch option. First Proton
launch may sit black for a minute or two while shaders compile —
that's normal, wait before relaunching.

That is the whole installation. Nothing is patched; remove the two
DLLs to uninstall the framework itself. Windows may warn that these
are unsigned files ("Windows protected your PC" → More info → Run
anyway is the normal path; never disable your antivirus wholesale).

## 2b. Alternate: load via Ultimate ASI Loader (optional, advanced)
TTMod's framework also runs as a plain ASI plugin. If you already use
[Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader)
(e.g. for other `.asi` mods) — or a future game build lacks a `dinput8`
import — you can load TTMod through it instead of the bundled proxy:

1. Remove the bundled `dinput8.dll` (TTMod's proxy).
2. Copy Ultimate ASI Loader's **Win32** `dinput8.dll` into the game
   folder (32-bit loader for this 32-bit game; its other proxy names
   like `version.dll` also work).
3. Copy `ttmod_framework.dll` as **`ttmod_framework.asi`** into the
   same folder (the release zip ships this copy ready-made).
4. Proton: the `WINEDLLOVERRIDES` entry from §2 must name whichever
   file you used as the loader (`dinput8.dll=n,b`, or `version.dll=n,b`
   if you named UAL `version.dll`).

Verified in-game (Wine): single framework start, hooks + mods live.
**Never run both loaders at once** (e.g. UAL as `version.dll` *and*
TTMod's `dinput8.dll` proxy): the framework refuses a second init in
the same process, but don't rely on it — pick one bootstrap. To go
back: delete the UAL DLL + `ttmod_framework.asi`, restore the two
DLLs from §2. TTMod itself is **not** bundled with or dependent on
UAL; this is only an alternate entry door.

## 3. First launch — check the Mods button

Launch the game. TTMod creates `mods/`, `config/`, `logs/` and the
internal `ttmod/` directory, and a **Mods** button appears on the
main menu — that's your proof it worked, no log reading needed.

No Mods button? See [Troubleshooting](troubleshooting.md) (DLLs in a
subfolder and the missing Proton launch option cover almost every
case). The log agrees: `logs/ttmod.log` starts with
`TTMod framework v…` + `Profile: mcsm1_pc_x86 status=supported`.

**Other platforms:** Linux = Proton, macOS = Wine/CrossOver wrapper around
the same DLLs (native macOS S1 is 32-bit only), Android = export a `.mod`
with `ttmod android` for the patched bundle. Full details:
[platforms.md](platforms.md).

## 4. Install a mod
Drop a `.zip` file (or an unpacked mod folder with `manifest.json`) into
`mods/` and launch the game. No commands needed.

**Old GameBanana/Nexus mods work too.** Those usually ship as loose game
files (`.d3dmesh`, `.d3dtx`, whole `.ttarch2`) meant to be copied into
the game's `archives/` folder. Don't do that — just drop the `.zip` in
`mods/` instead. On launch TTMod spots it isn't a TTMod package,
converts it in the background (one `foreign-import` line per zip in
`logs/ttmod.log`), and from the **next** launch it behaves like any
other mod (toggle it in the Mods menu; delete its folder to remove).
Resource-set mods (BoundBreaker/Cutscene-Editor shape: a custom
archive plus a `_resdesc_50_*.lua`) convert the same way — their
files are managed-installed into `archives/` (tracked, removed when
you disable/delete the mod; `resdesc:` lines in the log). Check the
original mod page's terms before sharing anything.

**Want your own Minecraft skin on Jesse?** You don't edit game files:
the [skin converter](https://github.com/blazebsc/mcsm-mods/tree/master/tools/skin-converter)
turns a 64×64 Java skin PNG into a ready mod (drag the PNG onto
`convert-skin.bat`), body + face + hair. Drop the result into
`mods/`, launch, pick the bottom-middle portrait.

```text
Minecraft Story Mode/mods/
├── SomeMod.zip           # packaged: just drop it in
└── DevMod/              # unpacked: manifest.json + files/ + plugins/
```

## 5. Enable / disable
**In-game** (recommended): launch the game → main menu → **Mods**.
It lists every installed mod with version and [ON]/[OFF]; click a mod for
details, toggle Enabled, or edit its settings. Changes apply after a game
restart. A mod the loader blocked (conflict, missing dependency) shows a
`Blocked: <reason>` row on its details screen instead of failing silently.

**By file**: to disable without deleting, create/edit
`config/mods.json`:

```json
{
    "SomeMod": {"enabled": false}
}
```

Delete the file entry (or the whole file) to re-enable to manifest default.

## 5b. Profiles (saved enable sets)
Save named snapshots of which mods are on with the dev CLI
(`ttmod mods profile save <name>`), then tap the **Profile** row on
the Mods list to cycle/apply them in-game. Applying rewrites
`config/mods.json` — restart the game to take effect. Manage
profiles from the CLI (`ttmod mods profile list|apply|delete`).

## 6. Turn the in-game menu off
Set env `TTMOD_MENU=0`, or create an empty file `config/menu-disabled`.
The start menu stays pixel-stock; mods still load and work (only the button
is gone). Delete the file / unset the env to bring it back.

## 7. Remove a mod
Delete the `.zip` (or folder) from `mods/`. Next launch it's gone; stale
cache under `ttmod/cache/` is cleaned automatically.

## 8. If a mod breaks the game
See [Troubleshooting](troubleshooting.md) — symptom-first checklist
(no Mods button, blocked mods, crash recovery via safe mode). Short
version: all diagnostics live in `logs/ttmod.log` (plus
`logs/ttmod.exit.log`, a one-line session summary); `TTMOD_SAFE_MODE=1`
or an empty `config/safe-mode` file turns all third-party mods off
for the next launch.

## 8b. Updates
TTMod checks once per launch (background thread, never blocks
startup) whether a newer framework exists, by fetching
`update.json` from this repo. If yours is behind, the Mods menu
shows an "Update available" row and the log notes it — download
the new tarball from the release page and replace the 2 DLLs.
The check never downloads anything itself. Opt out:
`TTMOD_NO_UPDATE_CHECK=1` or an empty `config/no-update-check`
file. Offline players simply see nothing.

## 9. Native-code warning
A mod with a DLL logs `WARNING ... can execute arbitrary code` on load.
Only use native mods you trust — the trust model is in `SECURITY.md`
(root). Resource-only mods (no DLL) only replace data files the game
reads.

## 10. Uninstall everything
1. Delete `dinput8.dll` + `ttmod_framework.dll` (framework gone).
2. Optionally delete `mods/`, `config/`, `logs/`, `ttmod/` (your mods/state).
3. Verify the game directory contains only original files again.
4. The game was never patched: archives/exe are byte-identical (check MD5 if
   you like).
