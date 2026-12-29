#!/bin/sh
# Build a clean TTMod release. Usage: sh tools/make_release.sh [outdir]
# Produces <outdir>/TTMod-<version>/ with framework DLLs, example .zip
# packages (built from source, no game content), README.txt, LICENSE.txt.
# Verifies PE arch + package validity. Never touches game files.
set -u
T="$(dirname "$0")/.."
OUT="${1:-$T/release}"
VER=$(grep -m1 'project(ttmod VERSION' "$T/CMakeLists.txt" | sed 's/.*VERSION \([0-9.]*\).*/\1/')
UVER=$(sed -n 's/.*"version": *"\([^"]*\)".*/\1/p' "$T/update.json" | head -1)
[ "$UVER" = "$VER" ] || echo "WARNING: update.json says $UVER but release is $VER - bump update.json before publishing" >&2
R="$OUT/TTMod-$VER"
WORK="${TMPDIR:-/tmp}/ttmod-release-work"
rm -rf "$WORK"
mkdir -p "$WORK"
echo "TTMod release $VER -> $R"
rm -rf "$R"
mkdir -p "$R/examples"
cp "$T/build-win32/dinput8.dll" "$T/build-win32/ttmod_framework.dll" "$R/" || exit 1
# Same framework under the .asi name, for loaders that boot via ASI plugins
# (Ultimate ASI Loader alternate install, docs/user/install.md §2b). Inert
# without such a loader; never run both bootstraps at once.
cp "$T/build-win32/ttmod_framework.dll" "$R/ttmod_framework.asi" || exit 1
# Author CLI binaries (separate release assets; ttmodw downloads these).
# Players only need the 2 DLLs - the CLI is for mod authors (new/check).
cp "$T/build/ttmod" "$R/ttmod-cli-$VER-linux-x64" || exit 1
cp "$T/build-win32/ttmod.exe" "$R/ttmod-cli-$VER-windows-x86.exe" || exit 1
# Crash-recovery switches (double-click in the game folder).
cp "$T/tools/release/DISABLE-ALL-MODS.bat" "$T/tools/release/ENABLE-MODS.bat" \
   "$T/tools/release/MAKE-SUPPORT-ZIP.bat" "$R/" || exit 1
# Example mods ship DISABLED by default (enabled:false in the packaged
# manifest copy only; repo sources stay enabled): dropping every example
# zip into mods/ must not activate hello/title/theme mods unsolicited.
# Users flip them on in the in-game Mods menu (config/mods.json wins).
disable_by_default() {
  python3 - "$1" <<'PYEOF'
import json, sys
p = sys.argv[1]
with open(p) as f:
    d = json.load(f)
d["enabled"] = False
with open(p, "w") as f:
    json.dump(d, f, indent=4)
    f.write("\n")
PYEOF
}
# Example plugins (code only, no game content). The DLL lands at the path the
# manifest declares in "plugin" - an undeclared DLL is silently NOT loaded.
for ex in hello-mcsm title-mcsm event-log; do
  rm -rf "$WORK/rel_$ex"
  mkdir -p "$WORK/rel_$ex"
  cp "$T/examples/$ex/manifest.json" "$WORK/rel_$ex/"
  cp "$T/build-win32/example-plugins/$ex/plugin.dll" "$WORK/rel_$ex/plugin.dll"
  disable_by_default "$WORK/rel_$ex/manifest.json"
  "$T/build/ttmod" package create "$WORK/rel_$ex" "$R/examples/$ex.zip" || exit 1
  "$T/build/ttmod" package validate "$R/examples/$ex.zip" || exit 1
done
# menu-theme declares "plugin": "plugins/menu-theme.dll"
rm -rf "$WORK/rel_menu-theme"
mkdir -p "$WORK/rel_menu-theme/plugins"
cp "$T/examples/menu-theme/manifest.json" "$WORK/rel_menu-theme/"
cp "$T/build-win32/example-plugins/menu-theme/menu-theme.dll" \
   "$WORK/rel_menu-theme/plugins/"
disable_by_default "$WORK/rel_menu-theme/manifest.json"
"$T/build/ttmod" package create "$WORK/rel_menu-theme" "$R/examples/menu-theme.zip" || exit 1
"$T/build/ttmod" package validate "$R/examples/menu-theme.zip" || exit 1
# skip-intro declares "plugin": "plugins/skip-title.dll" plus six archive
# payloads. The DLL regenerates those payloads from the player's own game
# archives at load time; the copies shipped here are 4-byte placeholders the
# manifest's files{} requires to exist.
rm -rf "$WORK/rel_skip-intro"
mkdir -p "$WORK/rel_skip-intro/plugins"
cp "$T/examples/skip-intro/manifest.json" "$WORK/rel_skip-intro/"
cp -r "$T/examples/skip-intro/files" "$WORK/rel_skip-intro/"
cp "$T/build-win32/example-plugins/skip-intro/skip-title.dll" \
   "$WORK/rel_skip-intro/plugins/"
disable_by_default "$WORK/rel_skip-intro/manifest.json"
"$T/build/ttmod" package create "$WORK/rel_skip-intro" "$R/examples/skip-intro.zip" || exit 1
"$T/build/ttmod" package validate "$R/examples/skip-intro.zip" || exit 1
# Script mods (no DLL, just manifest + script; package the same way).
for ex in hello-lua hello-telltale counter-lua config-showcase luau-typed telltale-watch luau-counter state-snap play-logger menu-watch mod-doctor engine-scout mod-sheet; do
  rm -rf "$WORK/rel_$ex"
  mkdir -p "$WORK/rel_$ex"
  cp "$T/examples/$ex/manifest.json" "$WORK/rel_$ex/"
  cp "$T/examples/$ex"/*.*lua "$WORK/rel_$ex/"
  disable_by_default "$WORK/rel_$ex/manifest.json"
  "$T/build/ttmod" package create "$WORK/rel_$ex" "$R/examples/$ex.zip" || exit 1
  "$T/build/ttmod" package validate "$R/examples/$ex.zip" || exit 1
done
# mixed-demo: native plugin + Lua entrypoint (manifest declares the DLL path)
rm -rf "$WORK/rel_mixed-demo"
mkdir -p "$WORK/rel_mixed-demo/plugins"
cp "$T/examples/mixed-demo/manifest.json" "$WORK/rel_mixed-demo/"
cp "$T/examples/mixed-demo/main.lua" "$WORK/rel_mixed-demo/"
cp "$T/build-win32/example-plugins/mixed-demo/mixed-demo.dll" \
   "$WORK/rel_mixed-demo/plugins/"
disable_by_default "$WORK/rel_mixed-demo/manifest.json"
"$T/build/ttmod" package create "$WORK/rel_mixed-demo" "$R/examples/mixed-demo.zip" || exit 1
"$T/build/ttmod" package validate "$R/examples/mixed-demo.zip" || exit 1
# chunk-ticker: native plugin only (queue_ui_chunk thread demo)
rm -rf "$WORK/rel_chunk-ticker"
mkdir -p "$WORK/rel_chunk-ticker/plugins"
cp "$T/examples/chunk-ticker/manifest.json" "$WORK/rel_chunk-ticker/"
cp "$T/build-win32/example-plugins/chunk-ticker/chunk-ticker.dll" \
   "$WORK/rel_chunk-ticker/plugins/"
disable_by_default "$WORK/rel_chunk-ticker/manifest.json"
"$T/build/ttmod" package create "$WORK/rel_chunk-ticker" "$R/examples/chunk-ticker.zip" || exit 1
"$T/build/ttmod" package validate "$R/examples/chunk-ticker.zip" || exit 1
# Resource-mod template (manifest + instructions; user adds payload files)
mkdir -p "$R/examples/resource-template/files"
cp "$T/tests/fixtures/german108-override/manifest.json" "$R/examples/resource-template/manifest.json"
cat > "$R/examples/resource-template/README.txt" <<'EOF'
Example resource mod template.
1. Copy a game file you want to replace into files/ (same relative path as
   listed in manifest.json), e.g. files/archives/_resdesc_50_German108.lua
2. Edit manifest.json id/name as needed.
3. Either drop this folder into the game's mods/ (development) or package it:
     ttmod package create resource-template MyMod.zip
   and drop MyMod.zip into mods/.
Only replace files you understand; keep the original game files untouched
(they stay untouched - overrides live in your mod).
EOF
# Mod templates zip: the same folders `ttmod new` embeds (templates/).
# Unzip, pick a kind, rename the placeholder id my.first.mod, drop in mods/.
TDIR="$WORK/rel_templates"
rm -rf "$TDIR"
mkdir -p "$TDIR"
for k in lua luau game plugin content; do
  mkdir -p "$TDIR/$k"
  cp -r "$T/templates/$k/." "$TDIR/$k/"
  cp "$T/templates/_shared/ttmodw" "$T/templates/_shared/ttmodw.bat" "$TDIR/$k/"
  mkdir -p "$TDIR/$k/.ttmod"
  cp "$T/templates/_shared/.ttmod/ttmod-version" "$TDIR/$k/.ttmod/"
done
cat > "$TDIR/README.txt" <<'EOF'
TTMod mod templates. Pick a folder (lua / luau / game / plugin), copy it
anywhere, replace the placeholder id "my.first.mod" with your own unique
id everywhere in the folder, edit the code, then drop the folder into
your game folder's mods/ directory. Validate first with ./ttmodw check .
(Windows: ttmodw.bat check .) - it downloads the pinned ttmod CLI on
first use, nothing to install. "plugin" needs a build step (see its
README/CMakeLists.txt).
EOF
python3 -c "
import pathlib, sys, zipfile
root = pathlib.Path(sys.argv[1])
z = zipfile.ZipFile(sys.argv[2], 'w', zipfile.ZIP_DEFLATED)
for p in sorted(root.rglob('*')):
    if p.is_file():
        z.write(p, p.relative_to(root).as_posix())
z.close()
" "$TDIR" "$R/ttmod-templates-$VER.zip" || exit 1
cp "$T/LICENSE" "$R/LICENSE.txt"
cp "$T/docs/third-party.md" "$R/THIRD-PARTY.txt"
cat > "$R/README.txt" <<EOF
TTMod $VER - native modding framework for Minecraft: Story Mode (Season 1).

INSTALL
1. Copy dinput8.dll and ttmod_framework.dll next to MinecraftStoryMode.exe
   (Steam: right-click game -> Manage -> Browse local files).
   Proton/Linux (and Wine-based macOS setups) also needs this launch option:
     WINEDLLOVERRIDES="dinput8.dll=n,b" %command%
   (append it; don't replace existing options. Native Windows: don't add it.)
   Android: use the patched bundle's loader and export mods with
     ttmod android <moddir|mod.zip> --out dist-android
   Platforms guide: docs/user/platforms.md
2. Launch the game once (creates mods/, config/, logs/). The Mods button
   on the main menu confirms TTMod is active.
3. Drop .zip files from examples/ (or your own) into mods/.
   Example mods ship disabled - enable them in the in-game Mods menu.
4. Launch the game. See logs/ttmod.log to confirm mods loaded.

MOD BROKE THE GAME? Double-click DISABLE-ALL-MODS.bat in the game folder
(all mods parked + safe mode on), launch to confirm, then ENABLE-MODS.bat
to bring them back - enable half at a time to find the culprit.

MAKE YOUR OWN: ttmod-templates-$VER.zip (repo root) contains starter
mod folders for lua/luau/game-lua/native-plugin - unzip, rename the
placeholder id, edit, drop into mods/.

UNINSTALL: delete the two DLLs (plus mods/, config/, logs/, ttmod/ if wanted).
Game files are never modified.

SAFETY: mods with native plugins log a WARNING on load and can run arbitrary
code - only use mods you trust. Trouble? Set TTMOD_SAFE_MODE=1 or create an
empty file config/safe-mode to launch with all mods disabled.

SCRIPT MODS: a mod with "runtimes": ["lua"] + main.lua runs on TTMod's own
Lua VM at startup (never the game's Lua); see examples/hello-lua.zip.
"telltale-lua" mods run on the game's own Lua states (advanced); see
examples/hello-telltale.zip and docs/runtime/lua.md.

Docs: full documentation ships with the source tree under docs/ -
runtime docs (lua.md, luau.md, native-abi.md, plugins.md) and user
guides (docs/user/).
EOF
echo "--- verify ---"
file "$R/dinput8.dll" "$R/ttmod_framework.dll" | sed 's/^/  /'
ls "$R/examples"
tar -czf "$OUT/TTMod-$VER-win32.tar.gz" -C "$OUT" "TTMod-$VER" || exit 1
echo "OK: $R"
