// voice-gremlin: regenerates a name-rotated copy of the player's own
// Episode 1 voice archive at init. Every voice line ID now resolves to the
// next line's FSB5 payload (voice lines play shuffled; archive bytes are
// copied, only entry-name pointers rotate). Writes into THIS mod's
// files/archives/ so the manifest files{} override serves it. No game
// content ships here.
#include "ttmod/plugin_api.h"
#include "ttmod/ttarch.hpp"
#include "ttmod/ttarch_write.hpp"
#include <windows.h>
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
        say("voice-gremlin: cannot resolve game/mod paths");
        return -2;
    }
    const std::string name = "MCSM_pc_Minecraft101_voice.ttarch2";
    const std::string src = game + "\\archives\\" + name;
    const std::string out = moddir + "\\files\\archives\\" + name;
    CreateDirectoryA((moddir + "\\files").c_str(), nullptr);
    CreateDirectoryA((moddir + "\\files\\archives").c_str(), nullptr);
    auto info = ttmod::ttarch_inspect(src);
    if (!info.ok()) {
        say("voice-gremlin: cannot inspect source archive: " + info.error().message);
        return 0; // game stays stock; override index logs the missing payload
    }
    if (!ttmod::ttarch_rotate_names(src, out, info.value(), 1)) {
        say("voice-gremlin: rotate-names write failed");
        return 0;
    }
    say("voice-gremlin: Episode 1 voice archive regenerated (names rotated by 1)");
    return 0;
}
