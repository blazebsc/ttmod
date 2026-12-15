// ttmod dev install <moddir> <gamedir> [--replace]
// ttmod log <gamedir> [--follow] [--mod <id>]
// The author debug loop: install a sibling source folder into the
// game in one step, then tail only the last run's lines for your mod.

#include "commands.hpp"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>

#include "ttmod/manifest.hpp"

namespace {

bool read_all(const std::filesystem::path& p, std::string& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

bool skipped(const std::filesystem::path& rel) {
    std::string s = rel.generic_string();
    return s == "build" || s.starts_with("build/") || s == "ttmod" || s == "ttmod.exe" || s == "__pycache__" ||
           s.starts_with("__pycache__/");
}

} // namespace

int cmd_dev(int argc, char** argv) {
    // argv: install <moddir> <gamedir> [--replace]
    if (argc < 3 || std::strcmp(argv[0], "install") != 0) return cmd_usage();
    std::filesystem::path src = argv[1], game = argv[2];
    bool replace = false;
    for (int i = 3; i < argc; ++i) {
        if (std::strcmp(argv[i], "--replace") == 0)
            replace = true;
        else {
            std::printf("ttmod dev install: unknown argument '%s'\n", argv[i]);
            return 2;
        }
    }
    std::string text;
    if (!read_all(src / "manifest.json", text)) {
        std::printf("error: %s/manifest.json not found\n", src.string().c_str());
        return 1;
    }
    auto parsed = ttmod::parse_manifest(text);
    if (!parsed.ok()) {
        std::printf("error: manifest invalid: %s (run `ttmod check` for detail)\n", parsed.error().message.c_str());
        return 1;
    }
    std::filesystem::path dest = game / "mods" / src.filename();
    std::error_code ec;
    if (std::filesystem::exists(dest)) {
        if (!replace) {
            std::printf("error: %s already exists (use --replace, or remove it first)\n", dest.string().c_str());
            return 1;
        }
        std::filesystem::remove_all(dest, ec);
    }
    for (auto& e : std::filesystem::recursive_directory_iterator(src, ec)) {
        std::filesystem::path rel = std::filesystem::relative(e.path(), src, ec);
        if (skipped(rel)) continue;
        std::filesystem::path to = dest / rel;
        if (e.is_directory()) {
            std::filesystem::create_directories(to, ec);
        } else {
            std::filesystem::create_directories(to.parent_path(), ec);
            std::filesystem::copy_file(e.path(), to, std::filesystem::copy_options::overwrite_existing, ec);
        }
        if (ec) {
            std::printf("error: copying %s: %s\n", rel.string().c_str(), ec.message().c_str());
            return 1;
        }
    }
    std::printf("installed %s -> %s\nnext: launch the game, then `ttmod log --follow --mod %s %s`\n",
                parsed.value().identity.id.str().c_str(), dest.string().c_str(),
                parsed.value().identity.id.str().c_str(), game.string().c_str());
    return 0;
}

int cmd_log(int argc, char** argv) {
    // argv: <gamedir> [--follow] [--mod <id>]
    if (argc < 1) return cmd_usage();
    std::filesystem::path log = std::filesystem::path(argv[0]) / "logs" / "ttmod.log";
    bool follow = false;
    std::string mod;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--follow") == 0)
            follow = true;
        else if (std::strcmp(argv[i], "--mod") == 0 && i + 1 < argc)
            mod = argv[++i];
        else {
            std::printf("ttmod log: unknown argument '%s'\n", argv[i]);
            return 2;
        }
    }
    auto emit_segment = [&](const std::string& all, size_t from) {
        const std::string marker = "TTMod framework v";
        size_t last = all.rfind(marker);
        size_t begin = (last == std::string::npos) ? 0 : last;
        if (from > begin) begin = from;
        size_t pos = begin;
        while (pos < all.size()) {
            size_t nl = all.find('\n', pos);
            std::string line = all.substr(pos, (nl == std::string::npos ? all.size() : nl) - pos);
            if (mod.empty() || line.find(mod) != std::string::npos) std::printf("%s\n", line.c_str());
            if (nl == std::string::npos) break;
            pos = nl + 1;
        }
        return all.size();
    };
    std::string content;
    if (!read_all(log, content)) {
        std::printf("error: %s not found (has the game run yet?)\n", log.string().c_str());
        return 1;
    }
    size_t printed = emit_segment(content, 0);
    std::fflush(stdout);
    if (!follow) return 0;
    while (true) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        std::string fresh;
        if (!read_all(log, fresh)) continue;
        const std::string marker = "TTMod framework v";
        size_t last = fresh.rfind(marker);
        if (last != std::string::npos && last >= printed) printed = emit_segment(fresh, printed);
        else if (fresh.size() > printed) printed = emit_segment(fresh, printed);
        std::fflush(stdout);
    }
}
