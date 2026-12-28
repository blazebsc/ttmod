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
        say("pink-out: path resolve failed");
        return -2;
    }
    const std::string name = "MCSM_pc_Menu_txmesh.ttarch2";
    const std::string src = game + "\\archives\\" + name;
    deepgen::make_arch_out(moddir);
    const std::string out = moddir + "\\files\\archives\\" + name;
    const std::string tmp = moddir + "\\pink_payload.d3dtx";
    auto info = ttmod::ttarch_inspect(src);
    if (!info.ok()) return 0;
    std::vector<char> base;
    // Find an uncompressed BGRA texture (header + pixels fits) to borrow header from.
    for (auto& e : info.value().entries) {
        if (!deepgen::ends_ci(e.name, ".d3dtx") || e.size < 270) continue;
        auto payload = ttmod::ttarch_read_entry(src, e.name);
        if (!payload.ok() || payload.value().size() < 270) continue;
        uint32_t pix = deepgen::rd32(payload.value().data() + 4) + 92u;
        if (pix >= 270 || pix >= payload.value().size() || (payload.value().size() - pix) % 4 != 0) continue;
        base = std::move(payload).value();
        for (size_t p = pix; p < base.size(); p += 4) {
            base[p + 0] = (char)0xFF; // B
            base[p + 1] = (char)0x00; // G
            base[p + 2] = (char)0xFF; // R (magenta)
            base[p + 3] = (char)0xFF; // A
        }
        break;
    }
    if (base.empty() || !deepgen::write_bytes(tmp, base)) {
        say("pink-out: no suitable BGRA base texture found");
        return 0;
    }
    std::map<std::string, std::pair<std::filesystem::path, uint64_t>> map;
    size_t count = 0;
    for (auto& e : info.value().entries)
        if (deepgen::ends_ci(e.name, ".d3dtx")) {
            map[deepgen::lower(e.name)] = {tmp, (uint64_t)base.size()};
            ++count;
        }
    bool ok = ttmod::ttarch_replace_entries(src, out, info.value(), map);
    std::remove(tmp.c_str());
    say(ok ? "pink-out: replaced " + std::to_string(count) + " textures with solid magenta" : "pink-out: write failed");
    return 0;
}
