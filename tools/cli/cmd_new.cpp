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
// Build: copy this folder into a ttmod checkout's examples/ and build
// ttmod (32-bit MinGW cross-build), or point your build at the ttmod
// SDK headers (core/include). The plugin DLL lands in plugins/.
#include "ttmod/plugin_api.h"

extern "C" __declspec(dllexport) int ttmod_plugin_init(const ttmod_host* host) {
    if (!host || !host->log) return -1;
    if (host->api_version < 1) return -2;
    host->log("%ID%: init");
    return 0;
}
)cpp";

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
                         id + " . --kind " + kind + "`.\n";
    if (kind == "plugin")
        readme += "\n## Build the plugin first\n"
                  "This mod is native code: compile `plugin.cpp` into\n"
                  "`plugins/" +
                  id +
                  ".dll` (x86) before packaging —\n"
                  "`ttmod package validate` rejects zips whose declared\n"
                  "plugin DLL is missing. Easiest path: copy this folder\n"
                  "into a ttmod checkout's `examples/` and rebuild ttmod,\n"
                  "or compile against the SDK headers in `core/include`.\n";
    bool ok = write_file(root / "manifest.json", manifest) && write_file(root / entry_rel, entry_text) &&
              write_file(root / "README.md", readme);
    if (kind == "plugin") ok = write_file(root / "plugins" / ".gitkeep", "") && ok;
    if (!ok) {
        std::printf("ttmod new: failed to write into '%s'\n", dir.c_str());
        return 1;
    }
    std::printf("created %s mod in %s/\n  %s\n  %s\n  README.md\nnext: ttmod package create %s mod.zip  (or just drop "
                "the folder in mods/)\n",
                kind.c_str(), dir.c_str(), (root / "manifest.json").string().c_str(),
                (root / entry_rel).string().c_str(), dir.c_str());
    return 0;
}
