# Quickstart: your first mod in 15 minutes

No code experience needed for the first win; the template does the
boring parts. Full reference: [Making mods](making-mods.md).

## 1. Install TTMod (2 minutes)

Copy `dinput8.dll` and `ttmod_framework.dll` next to
`MinecraftStoryMode.exe`. That's the whole install — details in
[Install](install.md). Launch once so the game creates its `mods/`
folder, then quit.

## 2. Scaffold a mod (1 minute)

The `ttmod` CLI is an author/dev tool (players never need it —
the in-game Mods menu does everything). You don't install it:
`ttmod new` drops a **`ttmodw`** wrapper (Gradle-style) into every
scaffolded mod folder, and the wrapper finds or downloads the
pinned CLI on first use. (Building from the repo also works:
`cmake --build build --target ttmod`.)

```
ttmod new my.first.mod mods-src/my-first-mod   # or ./ttmodw inside a mod folder
```

Validate any mod folder any time — manifest, entrypoints, script
syntax, plugin arch — without launching the game:

```
./ttmodw check .
```

No CLI at all? The release zip `ttmod-templates-<ver>.zip` contains
the same five starters as plain folders: unzip, pick lua/luau/game/
plugin/content, rename the placeholder id `my.first.mod`, drop into `mods/`.

That writes a complete, valid mod folder: `manifest.json`,
`main.lua` with a working example (logging + a persisted config
value), and a README. Other kinds: `--kind luau` (typed Luau),
`--kind game` (runs on the game's own Lua), `--kind plugin`
(native C++), `--kind content` (files-only pack bound to a host mod).
`--kind content`'s manifest uses `content_for` + `files` instead of code;
set `content_for` to the host mod's id and list replacement files under
`files/`.

## 3. Make it yours (5 minutes)

Edit `main.lua`: change the log text, add lines. The one config
value (`level`) already works end-to-end — open the game and you'll
see it increment every launch. Config options are declared in the
manifest and edited from the in-game Mods menu; see
[Making mods](making-mods.md) for every `ttmod.*` call.

## 4. Run it (2 minutes)

Copy the folder into your game's `mods/` directory and launch.
Confirm in `logs/ttmod.log`:

```text
[TTMod] Valid mods: 1 ...
my.first.mod: hello from Lua
```

No log line? The mod is either disabled (check the in-game Mods
menu → your mod → Enabled), blocked (details screen shows why), or
not discovered (id problems are logged at startup). Changes to code
need a game restart — mods load once per launch.

## 5. Ship it (optional)

```
ttmod package create mods-src/my-first-mod my-first-mod.zip
```

Drop the `.zip` anywhere `mods/` accepts folders. Publishing:
[mcsm-mods](https://github.com/blazebsc/mcsm-mods) is the community
mod collection — source first, zips via releases.

## Stuck?

- `logs/ttmod.log` is the whole diagnosis; search your mod id.
- [Troubleshooting](troubleshooting.md) covers the common failures.
- Skin-swapping players: skip steps 2–3 —
  [skin converter](https://github.com/blazebsc/mcsm-mods/tree/master/tools/skin-converter)
  turns a Minecraft Java skin into a mod by dragging one file.
