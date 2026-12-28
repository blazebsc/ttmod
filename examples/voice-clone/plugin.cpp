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
        say("voice-clone: path resolve failed");
        return -2;
    }
    const std::string name = "MCSM_pc_Minecraft101_voice.ttarch2";
    const std::string src = game + "\\archives\\" + name;
    deepgen::make_arch_out(moddir);
    const std::string out = moddir + "\\files\\archives\\" + name;
    const std::string tmp = moddir + "\\clone_payload.tmp";
    auto info = ttmod::ttarch_inspect(src);
    if (!info.ok()) {
        say("voice-clone: inspect failed");
        return 0;
    }
    std::string chosen;
    for (auto& e : info.value().entries)
        if (deepgen::ends_ci(e.name, ".wav")) {
            chosen = e.name;
            break;
        }
    if (chosen.empty()) return 0;
    auto line = ttmod::ttarch_read_entry(src, chosen);
    if (!line.ok() || !deepgen::write_bytes(tmp, line.value())) {
        say("voice-clone: source line read failed");
        return 0;
    }
    std::map<std::string, std::pair<std::filesystem::path, uint64_t>> map;
    size_t count = 0;
    for (auto& e : info.value().entries)
        if (deepgen::ends_ci(e.name, ".wav")) {
            map[deepgen::lower(e.name)] = {tmp, (uint64_t)line.value().size()};
            ++count;
        }
    bool ok = ttmod::ttarch_replace_entries(src, out, info.value(), map);
    std::remove(tmp.c_str());
    say(ok ? "voice-clone: mapped " + std::to_string(count) + " voice lines to '" + chosen + "'"
           : "voice-clone: archive write failed");
    return 0;
}
