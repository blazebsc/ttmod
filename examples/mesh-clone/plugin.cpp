#include "../_shared/deep_gen.hpp"
#include "ttmod/plugin_api.h"
#include "ttmod/ttarch.hpp"
#include "ttmod/ttarch_write.hpp"
#include <map>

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
        say("mesh-clone: path resolve failed");
        return -2;
    }
    const std::string name = "MCSM_pc_Minecraft101_txmesh.ttarch2";
    const std::string src = game + "\\archives\\" + name;
    deepgen::make_arch_out(moddir);
    const std::string out = moddir + "\\files\\archives\\" + name;
    const std::string tmp = moddir + "\\clone_mesh.d3dmesh";
    auto info = ttmod::ttarch_inspect(src);
    if (!info.ok()) return 0;
    std::string chosen;
    size_t best = (size_t)-1;
    for (auto& e : info.value().entries)
        if (deepgen::ends_ci(e.name, ".d3dmesh") && e.size > 0 && e.size < best) {
            best = e.size;
            chosen = e.name;
        }
    if (chosen.empty()) return 0;
    auto mesh = ttmod::ttarch_read_entry(src, chosen);
    if (!mesh.ok() || !deepgen::write_bytes(tmp, mesh.value())) return 0;
    std::map<std::string, std::pair<std::filesystem::path, uint64_t>> map;
    size_t count = 0;
    for (auto& e : info.value().entries)
        if (deepgen::ends_ci(e.name, ".d3dmesh")) {
            map[deepgen::lower(e.name)] = {tmp, (uint64_t)mesh.value().size()};
            ++count;
        }
    bool ok = ttmod::ttarch_replace_entries(src, out, info.value(), map);
    std::remove(tmp.c_str());
    say(ok ? "mesh-clone: mapped " + std::to_string(count) + " meshes to '" + chosen + "'"
           : "mesh-clone: write failed");
    return 0;
}
