#include "../_shared/deep_gen.hpp"
#include "ttmod/plugin_api.h"
#include "ttmod/ttarch.hpp"
#include "ttmod/ttarch_write.hpp"

namespace {
const ttmod_host* g_host = nullptr;
void say(const std::string& m) {
    if (g_host && g_host->log) g_host->log(m.c_str());
}
} // namespace

extern "C" __declspec(dllexport) int ttmod_plugin_init(const ttmod_host* host) {
    if (!host || !host->log) return -1;
    g_host = host;
    std::string game, moddir;
    if (!deepgen::paths(game, moddir)) {
        say("texture-roulette: path resolve failed");
        return -2;
    }
    const std::string name = "MCSM_pc_Menu_txmesh.ttarch2";
    const std::string src = game + "\\archives\\" + name;
    deepgen::make_arch_out(moddir);
    const std::string out = moddir + "\\files\\archives\\" + name;
    auto info = ttmod::ttarch_inspect(src);
    if (!info.ok()) return 0;
    bool ok = false;
    const size_t shifts[] = {37, 13, 5, 3, 1};
    for (size_t s : shifts) {
        ok = ttmod::ttarch_rotate_names(src, out, info.value(), s, "", ".d3dtx");
        if (ok) break;
    }
    say(ok ? "texture-roulette: Menu_txmesh .d3dtx names rotated" : "texture-roulette: write failed");
    return 0;
}
