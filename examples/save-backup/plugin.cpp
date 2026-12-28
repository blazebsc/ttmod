// save-backup: on plugin init (every launch) copies the player's own save
// folder (Documents\Telltale Games\Minecraft - Story Mode) into
// <mod>/backups/<YYYYMMDD-HHMMSS>/ and prunes to the newest 5 backups.
// Local recovery convenience; no game content ships, saves never leave the PC.
#include "../_shared/deep_gen.hpp"
#include "ttmod/plugin_api.h"
#include <algorithm>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

namespace {
const ttmod_host* g_host = nullptr;
void say(const std::string& m) {
    if (g_host && g_host->log) g_host->log(m.c_str());
}
} // namespace

extern "C" __declspec(dllexport) int ttmod_plugin_init(const ttmod_host* host) {
    if (!host || !host->log) return -1;
    g_host = host;
    namespace fs = std::filesystem;
    std::string game, moddir;
    if (!deepgen::paths(game, moddir)) {
        say("save-backup: cannot resolve mod folder");
        return -2;
    }
    char up[260] = {};
    if (!GetEnvironmentVariableA("USERPROFILE", up, sizeof up)) {
        say("save-backup: USERPROFILE not set, skipping");
        return 0;
    }
    fs::path saves = fs::path(up) / "Documents" / "Telltale Games" / "Minecraft - Story Mode";
    std::error_code ec;
    if (!fs::is_directory(saves, ec)) {
        say("save-backup: save folder not found (" + saves.string() + "), skipping");
        return 0;
    }
    fs::path root = fs::path(moddir) / "backups";
    fs::create_directories(root, ec);
    std::time_t now = std::time(nullptr);
    std::tm tmv{};
    localtime_s(&tmv, &now);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tmv);
    fs::path dest = root / stamp;
    // Avoid piling up duplicate backups in the same second.
    if (fs::exists(dest, ec)) {
        say("save-backup: backup already exists for this second, skipping");
        return 0;
    }
    fs::create_directories(dest, ec);
    size_t files = 0;
    uintmax_t bytes = 0;
    for (auto& e : fs::directory_iterator(saves, ec)) {
        if (!e.is_regular_file(ec)) continue;
        fs::copy_file(e.path(), dest / e.path().filename(), fs::copy_options::overwrite_existing, ec);
        if (!ec) {
            ++files;
            bytes += e.file_size(ec);
        }
    }
    if (files == 0) {
        fs::remove_all(dest, ec);
        say("save-backup: no save files found yet, skipping");
        return 0;
    }
    // Prune: keep newest 5 backup dirs (names sort chronologically).
    std::vector<fs::path> all;
    for (auto& e : fs::directory_iterator(root, ec))
        if (e.is_directory(ec)) all.push_back(e.path());
    std::sort(all.begin(), all.end());
    while (all.size() > 5) {
        fs::remove_all(all.front(), ec);
        all.erase(all.begin());
    }
    say("save-backup: backed up " + std::to_string(files) + " file(s), " + std::to_string(bytes) +
        " bytes -> backups/" + stamp);
    return 0;
}
