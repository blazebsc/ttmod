// ttmod new <id> <dir> [--kind lua|luau|game|plugin]
// Scaffolds a ready-to-run mod folder (manifest + stub entrypoint +
// README), the way BepInEx templates / Fabric MDK do. Refuses to
// overwrite a non-empty directory. The generated mod validates with
// `ttmod package create` as-is; drop the folder into mods/ to run it.
#include "commands.hpp"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

#include "ttmod/modid.hpp"
#include "ttmod/version.hpp"

namespace {

std::string pretty_name(const std::string& id) {
    std::string out;
    bool cap_next = true;
    for (char c : id) {
        if (c == '.' || c == '_' || c == '-') {
            out += ' ';
            cap_next = true;
        } else {
            out += cap_next ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c;
            cap_next = false;
        }
    }
    return out.empty() ? id : out;
}

bool write_file(const std::filesystem::path& p, const std::string& text) {
    std::error_code ec;
    std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::binary);
    if (!f) return false;
    f << text;
    return static_cast<bool>(f);
}

const char* kLuaMain = R"lua(-- %ID% — your first TTMod mod.
-- Runs on TTMod's own Lua VM at startup, in this mod's private
-- environment. Docs: docs/user/making-mods.md
ttmod.log.info('%ID%: hello from Lua')

-- ttmod.config: schema-declared values, persisted in config/<id>.json.
-- No permission needed: a mod can only ever touch its own config.
local level = ttmod.config.get('level')
ttmod.log.info('%ID%: level=' .. tostring(level))
ttmod.config.set('level', level + 1)
)lua";

const char* kLuauMain = R"luau(-- %ID% — your first TTMod (Luau) mod.
-- Same ttmod.* surface as the Lua backend, with Luau syntax extras.
ttmod.log.info('%ID%: hello from Luau')

local level: number = ttmod.config.get('level')
ttmod.log.info('%ID%: level=' .. tostring(level))
ttmod.config.set('level', level + 1)
)luau";

const char* kGameMain = R"lua(-- %ID% — runs on the GAME's own Lua states (5.2 semantics:
-- no _G, no type()/error()/tostring() on menu-state globals).
-- Wrap engine calls in pcall: click callbacks swallow errors.
if ttmod_menu_log then ttmod_menu_log('%ID%: hello from game Lua') end
)lua";

const char* kPluginCpp = R"cpp(// %ID% — native TTMod plugin skeleton.
// Build: use the included CMakeLists.txt with -DTTMOD_SDK_DIR pointing
// at a ttmod checkout (see its header), then ./ttmodw check .
// The plugin DLL lands in plugins/.
#include "ttmod/plugin_api.h"

extern "C" __declspec(dllexport) int ttmod_plugin_init(const ttmod_host* host) {
    if (!host || !host->log) return -1;
    if (host->api_version < 1) return -2;
    host->log("%ID%: init");
    return 0;
}
)cpp";

// Gradle-wrapper pattern: the project carries ttmodw (+ .bat) and a
// pinned CLI version; first run downloads that exact CLI into a cache
// dir. No PATH install. Resolution order: $TTMOD_CLI, ./ttmod[.exe]
// beside the wrapper, cache, download from GitHub releases.
const char* kWrapperSh = R"sh(#!/bin/sh
# ttmodw — project-local ttmod CLI launcher (no PATH install needed).
set -e
cd "$(dirname "$0")"
VER=$(cat .ttmod/ttmod-version 2>/dev/null | tr -d ' \r\n')
BIN=""
for cand in "$TTMOD_CLI" "./ttmod" "./ttmod.exe" "$HOME/.cache/ttmod/$VER/ttmod" "$HOME/.cache/ttmod/$VER/ttmod.exe"; do
  if [ -n "$cand" ] && [ -x "$cand" ]; then BIN="$cand"; break; fi
done
if [ -z "$BIN" ]; then
  DEST="$HOME/.cache/ttmod/$VER"
  mkdir -p "$DEST"
  URL="https://github.com/blazebsc/ttmod/releases/download/v$VER/ttmod-cli-$VER-linux-x64"
  curl -fsSL "$URL" -o "$DEST/ttmod" || wget -q "$URL" -O "$DEST/ttmod"
  chmod +x "$DEST/ttmod"
  BIN="$DEST/ttmod"
fi
exec "$BIN" "$@"
)sh";

const char* kWrapperBat = R"bat(@echo off
rem ttmodw.bat — project-local ttmod CLI launcher (no PATH install).
setlocal
set "DIR=%~dp0"
set "VER=0"
if exist "%DIR%.ttmod\ttmod-version" set /p VER=<"%DIR%.ttmod\ttmod-version"
set "BIN="
if defined TTMOD_CLI set "BIN=%TTMOD_CLI%"
if not defined BIN if exist "%DIR%ttmod.exe" set "BIN=%DIR%ttmod.exe"
if not defined BIN if exist "%USERPROFILE%\.cache\ttmod\%VER%\ttmod.exe" set "BIN=%USERPROFILE%\.cache\ttmod\%VER%\ttmod.exe"
if not defined BIN (
  set "DEST=%USERPROFILE%\.cache\ttmod\%VER%"
  if not exist "%DEST%" mkdir "%DEST%"
  powershell -NoProfile -Command "Invoke-WebRequest -Uri 'https://github.com/blazebsc/ttmod/releases/download/v%VER%/ttmod-cli-%VER%-windows-x64.exe' -OutFile '%DEST%\ttmod.exe'"
  set "BIN=%DEST%\ttmod.exe"
)
"%BIN%" %*
endlocal
)bat";

const char* kPluginCMake = R"cmake(# Build this native plugin against a ttmod checkout (SDK headers).
#   cmake -B build -DTTMOD_SDK_DIR=/path/to/ttmod -DCMAKE_TOOLCHAIN_FILE=<ttmod>/cmake/mingw-i686.cmake
#   cmake --build build
# The DLL is copied into ./plugins/ next to this file when built.
cmake_minimum_required(VERSION 3.20)
project(%ID% CXX)
if(NOT DEFINED TTMOD_SDK_DIR OR TTMOD_SDK_DIR STREQUAL "")
  set(TTMOD_SDK_DIR "$ENV{TTMOD_SDK_DIR}")
endif()
if(NOT TTMOD_SDK_DIR)
  message(FATAL_ERROR "set -DTTMOD_SDK_DIR=<ttmod checkout> (folder containing core/include)")
endif()
add_library(ttmod_plugin SHARED plugin.cpp)
target_include_directories(ttmod_plugin PRIVATE ${TTMOD_SDK_DIR}/core/include)
set_target_properties(ttmod_plugin PROPERTIES OUTPUT_NAME "%ID%" SUFFIX ".dll" PREFIX "")
add_custom_command(TARGET ttmod_plugin POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_SOURCE_DIR}/plugins
  COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:ttmod_plugin> ${CMAKE_CURRENT_SOURCE_DIR}/plugins/)
)cmake";

std::string fill(std::string text, const std::string& id) {
    const std::string tag = "%ID%";
    size_t pos = 0;
    while ((pos = text.find(tag, pos)) != std::string::npos) {
        text.replace(pos, tag.size(), id);
        pos += id.size();
    }
    return text;
}

} // namespace

int cmd_new(int argc, char** argv) {
    // argv: <id> <dir> [--kind lua|luau|game|plugin]
    if (argc < 2) return cmd_usage();
    std::string id = argv[0], dir = argv[1], kind = "lua";
    for (int i = 2; i < argc; ++i) {
        if (std::strcmp(argv[i], "--kind") == 0 && i + 1 < argc) {
            kind = argv[++i];
        } else {
            std::printf("ttmod new: unknown argument '%s'\n", argv[i]);
            return 2;
        }
    }
    auto parsed = ttmod::ModId::parse(id);
    if (!parsed.ok()) {
        std::printf("ttmod new: bad mod id '%s' (use lowercase letters, digits, '.', '_', '-')\n", id.c_str());
        return 2;
    }
    if (kind != "lua" && kind != "luau" && kind != "game" && kind != "plugin") {
        std::printf("ttmod new: --kind must be lua|luau|game|plugin\n");
        return 2;
    }
    std::filesystem::path root(dir);
    std::error_code ec;
    if (std::filesystem::exists(root) && !std::filesystem::is_empty(root, ec)) {
        std::printf("ttmod new: '%s' already exists and is not empty - refusing to overwrite\n", dir.c_str());
        return 2;
    }
    const std::string name = pretty_name(id);
    std::string manifest, entry_rel, entry_text;
    if (kind == "lua" || kind == "luau") {
        const bool luau = kind == "luau";
        entry_rel = luau ? "main.luau" : "main.lua";
        entry_text = fill(luau ? kLuauMain : kLuaMain, id);
        manifest = "{\n"
                   "    \"id\": \"" +
                   id +
                   "\",\n"
                   "    \"name\": \"" +
                   name +
                   "\",\n"
                   "    \"version\": \"1.0.0\",\n"
                   "    \"description\": \"TODO: what does this mod do?\",\n"
                   "    \"api\": 1,\n"
                   "    \"games\": [\"minecraft-story-mode:s1\"],\n"
                   "    \"runtimes\": [\"" +
                   kind +
                   "\"],\n"
                   "    \"license\": \"MIT\",\n"
                   "    \"config\": [\n"
                   "        {\"key\": \"level\", \"type\": \"int\", \"label\": \"Level\", \"default\": 1, \"min\": 0, "
                   "\"max\": 99, \"step\": 1}\n"
                   "    ],\n"
                   "    \"entrypoints\": {\"" +
                   kind + "\": \"" + entry_rel +
                   "\"}\n"
                   "}\n";
    } else if (kind == "game") {
        entry_rel = "game.lua";
        entry_text = fill(kGameMain, id);
        manifest = "{\n"
                   "    \"id\": \"" +
                   id +
                   "\",\n"
                   "    \"name\": \"" +
                   name +
                   "\",\n"
                   "    \"version\": \"1.0.0\",\n"
                   "    \"description\": \"TODO: what does this mod do?\",\n"
                   "    \"api\": 1,\n"
                   "    \"games\": [\"minecraft-story-mode:s1\"],\n"
                   "    \"runtimes\": [\"telltale-lua\"],\n"
                   "    \"license\": \"MIT\",\n"
                   "    \"entrypoints\": {\"telltale-lua\": \"game.lua\"}\n"
                   "}\n";
    } else { // plugin
        entry_rel = "plugin.cpp";
        entry_text = fill(kPluginCpp, id);
        manifest = "{\n"
                   "    \"id\": \"" +
                   id +
                   "\",\n"
                   "    \"name\": \"" +
                   name +
                   "\",\n"
                   "    \"version\": \"1.0.0\",\n"
                   "    \"description\": \"TODO: what does this mod do?\",\n"
                   "    \"api\": 1,\n"
                   "    \"games\": [\"minecraft-story-mode:s1\"],\n"
                   "    \"plugin\": \"plugins/" +
                   id +
                   ".dll\",\n"
                   "    \"arch\": \"x86\",\n"
                   "    \"runtimes\": [\"native\"],\n"
                   "    \"license\": \"MIT\"\n"
                   "}\n";
    }
    std::string readme = "# " + name +
                         "\n\n"
                         "TODO: what this mod does.\n\n"
                         "## Install\n"
                         "Copy this folder (or its .zip) into your game folder's `mods/` directory,\n"
                         "then launch the game. Manage it from the in-game Mods menu.\n\n"
                         "Generated by `ttmod new " +
                         id + " . --kind " + kind +
                         "`.\n\n"
                         "## Check before installing\n"
                         "`./ttmodw check .` (Windows: `ttmodw.bat check .`) validates the\n"
                         "manifest, entrypoint files, and script syntax without launching\n"
                         "the game. The wrapper downloads the pinned ttmod CLI on first\n"
                         "use — nothing to install into PATH.\n";
    if (kind == "plugin")
        readme += "\n## Build the plugin first\n"
                  "This mod is native code: compile `plugin.cpp` into\n"
                  "`plugins/" +
                  id +
                  ".dll` (x86) before packaging —\n"
                  "`ttmod package validate` rejects zips whose declared\n"
                  "plugin DLL is missing. Easiest path: build with the\n"
                  "included CMakeLists.txt against a ttmod checkout\n"
                  "(see its header comment), or copy this folder into\n"
                  "a ttmod checkout's `examples/` and rebuild ttmod.\n";
    bool ok = write_file(root / "manifest.json", manifest) && write_file(root / entry_rel, entry_text) &&
              write_file(root / "README.md", readme) && write_file(root / "ttmodw", kWrapperSh) &&
              write_file(root / "ttmodw.bat", kWrapperBat) &&
              write_file(root / ".ttmod" / "ttmod-version", std::string(ttmod::kVersion) + "\n");
    if (kind == "plugin")
        ok = write_file(root / "CMakeLists.txt", fill(kPluginCMake, id)) &&
             write_file(root / "plugins" / ".gitkeep", "") && ok;
    if (!ok) {
        std::printf("ttmod new: failed to write into '%s'\n", dir.c_str());
        return 1;
    }
    std::filesystem::permissions(root / "ttmodw",
                                 std::filesystem::perms::owner_exec | std::filesystem::perms::group_exec |
                                     std::filesystem::perms::others_exec,
                                 std::filesystem::perm_options::add, ec);
    std::printf("created %s mod in %s/\n  %s\n  %s\n  README.md\nnext: ttmod package create %s mod.zip  (or just drop "
                "the folder in mods/)\n",
                kind.c_str(), dir.c_str(), (root / "manifest.json").string().c_str(),
                (root / entry_rel).string().c_str(), dir.c_str());
    return 0;
}
