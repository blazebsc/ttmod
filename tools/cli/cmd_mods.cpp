#include "commands.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <nlohmann/json.hpp>

#include "common.hpp"
#include "ttmod/modid.hpp"
#include "ttmod/modstate.hpp"

namespace {

std::string profiles_path(const std::string& gamedir) {
    return (std::filesystem::path(gamedir) / "config" / "profiles.json").string();
}

nlohmann::json read_profiles(const std::string& gamedir) {
    std::ifstream f(profiles_path(gamedir));
    if (!f) return nlohmann::json::object();
    try {
        auto j = nlohmann::json::parse(f);
        return j.is_object() ? j : nlohmann::json::object();
    } catch (...) {
        return nlohmann::json::object();
    }
}

bool write_profiles(const std::string& gamedir, const nlohmann::json& j) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(gamedir) / "config", ec);
    std::ofstream f(profiles_path(gamedir), std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << j.dump(2) << "\n";
    return static_cast<bool>(f);
}

// argv: profile <gamedir> list|save <name>|apply <name>|delete <name>
int cmd_mods_profile(int argc, char** argv) {
    if (argc < 3) return cmd_usage();
    std::string dir = argv[1], action = argv[2];
    auto profiles = read_profiles(dir);
    if (action == "list") {
        if (profiles.empty()) {
            std::puts("(no profiles — save one with: ttmod mods profile <gamedir> save <name>)");
            return 0;
        }
        for (auto& [name, entry] : profiles.items()) {
            int on = 0, total = 0;
            if (entry.is_object())
                for (auto& [id, v] : entry.items()) {
                    ++total;
                    if (v.is_boolean() && v.get<bool>()) ++on;
                }
            std::printf("%-24s %d/%d enabled\n", name.c_str(), on, total);
        }
        return 0;
    }
    if (argc < 4) return cmd_usage();
    std::string name = argv[3];
    if (action == "save") {
        auto st = load_state(dir);
        nlohmann::json entry = nlohmann::json::object();
        for (auto& m : scan_mods_dir(dir)) {
            if (!m.ok) continue;
            entry[m.id] = ttmod::effective_enabled(m.m, st);
        }
        profiles[name] = entry;
        if (!write_profiles(dir, profiles)) {
            std::puts("cannot write config/profiles.json");
            return 1;
        }
        std::printf("saved profile '%s' (%u mods)\n", name.c_str(), (unsigned)entry.size());
        return 0;
    }
    if (action == "apply") {
        auto it = profiles.find(name);
        if (it == profiles.end() || !it->is_object()) {
            std::printf("unknown profile '%s'\n", name.c_str());
            return 1;
        }
        auto st = load_state(dir);
        int applied = 0;
        for (auto& [idstr, v] : it->items()) {
            if (!v.is_boolean()) continue;
            auto id = ttmod::ModId::parse(idstr);
            if (!id.ok()) continue;
            st.set(id.value(), v.get<bool>());
            ++applied;
        }
        if (!save_state(dir, st)) {
            std::puts("cannot write config/mods.json");
            return 1;
        }
        std::printf("applied profile '%s' (%d mods; restart game to take effect)\n", name.c_str(), applied);
        return 0;
    }
    if (action == "delete") {
        if (profiles.erase(name) == 0) {
            std::printf("unknown profile '%s'\n", name.c_str());
            return 1;
        }
        if (!write_profiles(dir, profiles)) {
            std::puts("cannot write config/profiles.json");
            return 1;
        }
        std::printf("deleted profile '%s'\n", name.c_str());
        return 0;
    }
    return cmd_usage();
}

} // namespace

int cmd_mods(int argc, char** argv) {
    if (argc >= 1 && std::string(argv[0]) == "profile") return cmd_mods_profile(argc, argv);
    if (argc < 2) return cmd_usage();
    std::string sub = argv[0], dir = argv[1];
    if (sub == "list" && argc == 2) {
        auto mods = scan_mods_dir(dir);
        auto st = load_state(dir);
        if (mods.empty()) {
            std::puts("(no mods)");
            return 0;
        }
        for (auto& m : mods) {
            bool en = true;
            if (m.ok) {
                en = ttmod::effective_enabled(m.m, st);
            } else {
                auto id = ttmod::ModId::parse(m.id);
                if (id.ok()) en = st.enabled_for(id.value(), true);
            }
            std::printf("[%c] %-28s %-10s %s%s\n", en ? 'x' : ' ', m.id.c_str(), m.version.c_str(),
                    m.src.c_str(), m.ok ? "" : "  INVALID");
        }
        return 0;
    }
    if (sub == "info" && argc == 3) {
        for (auto& m : scan_mods_dir(dir)) {
            if (m.id != argv[2]) continue;
            auto st = load_state(dir);
            std::printf("id: %s\nversion: %s\nsource: %s\nenabled: %s\napi: %d\ngames:",
                    m.id.c_str(), m.version.c_str(), m.src.c_str(),
                    ttmod::effective_enabled(m.m, st) ? "true" : "false", m.m.compat.api);
            for (auto& g : m.m.compat.games) std::printf(" %s", g.c_str());
            std::printf("\nfiles: %u\n", (unsigned)m.m.overrides.files.size());
            return 0;
        }
        std::printf("unknown mod: %s\n", argv[2]);
        return 1;
    }
    if ((sub == "enable" || sub == "disable") && argc == 3) {
        auto id = ttmod::ModId::parse(argv[2]);
        if (!id.ok()) {
            std::printf("invalid mod id: %s\n", argv[2]);
            return 1;
        }
        bool found = false;
        for (auto& m : scan_mods_dir(dir))
            if (m.id == id.value().str()) found = true;
        if (!found) {
            std::printf("unknown mod: %s\n", argv[2]);
            return 1;
        }
        auto st = load_state(dir);
        st.set(id.value(), sub == "enable");
        if (!save_state(dir, st)) {
            std::puts("cannot write config/mods.json");
            return 1;
        }
        std::printf("%s: %sd\n", argv[2], sub.c_str());
        return 0;
    }
    return cmd_usage();
}
