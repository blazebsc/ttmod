// model-chaos: swaps character model descriptors in the player's own
// Episode 1 data archive: skM1_jesse.prop <-> skM1_axel.prop and
// skM1_jesse.skl <-> skM1_axel.skl, written to this mod's files/archives/
// for the manifest files{} override. Deep visual body-swap; no game files
// are shipped or modified in place.
#include "ttmod/plugin_api.h"
#include "ttmod/ttarch.hpp"
#include "ttmod/ttarch_write.hpp"
#include <windows.h>
#include <cstdio>
#include <string>

namespace {
const ttmod_host* g_host = nullptr;
void say(const std::string& m) {
    if (g_host && g_host->log) g_host->log(m.c_str());
}
bool game_and_mod_dirs(std::string& game, std::string& moddir) {
    char p[MAX_PATH] = {};
    HMODULE self = nullptr;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCSTR)&game_and_mod_dirs, &self))
        return false;
    if (!GetModuleFileNameA(self, p, sizeof p)) return false;
    std::string s(p);
    for (char& c : s)
        if (c == '/') c = '\\';
    size_t pos = s.find("\\mods\\");
    if (pos == std::string::npos) return false;
    game = s.substr(0, pos);
    size_t id_end = s.find('\\', pos + 6);
    if (id_end == std::string::npos) return false;
    moddir = s.substr(0, id_end);
    return true;
}
} // namespace

extern "C" __declspec(dllexport) int ttmod_plugin_init(const ttmod_host* host) {
    if (!host || !host->log) return -1;
    g_host = host;
    std::string game, moddir;
    if (!game_and_mod_dirs(game, moddir)) {
        say("model-chaos: cannot resolve game/mod paths");
        return -2;
    }
    const std::string name = "MCSM_pc_Minecraft101_data.ttarch2";
    const std::string src = game + "\\archives\\" + name;
    const std::string out = moddir + "\\files\\archives\\" + name;
    const std::string tmp = out + ".tmp";
    CreateDirectoryA((moddir + "\\files").c_str(), nullptr);
    CreateDirectoryA((moddir + "\\files\\archives").c_str(), nullptr);
    auto info = ttmod::ttarch_inspect(src);
    if (!info.ok()) {
        say("model-chaos: cannot inspect source archive: " + info.error().message);
        return 0;
    }
    if (!ttmod::ttarch_swap_entries(src, tmp, info.value(), "skM1_jesse.prop", "skM1_axel.prop")) {
        say("model-chaos: prop swap failed");
        return 0;
    }
    auto mid = ttmod::ttarch_inspect(tmp);
    if (!mid.ok() || !ttmod::ttarch_swap_entries(tmp, out, mid.value(), "skM1_jesse.skl", "skM1_axel.skl")) {
        say("model-chaos: skeleton swap failed");
        std::remove(tmp.c_str());
        return 0;
    }
    std::remove(tmp.c_str());
    say("model-chaos: Episode 1 archive regenerated (Jesse prop/skeleton <-> Axel)");
    return 0;
}
