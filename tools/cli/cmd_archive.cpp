// ttmod archive list <file.ttarch2>
// ttmod archive extract <file.ttarch2> <entry> <out-file>
// ttmod archive replace <file.ttarch2> <entry> <replacement-file> <out.ttarch2>
// Content-authoring tool: enumerate entries, extract one payload, or rebuild
// an archive with one payload swapped in (core TTARCH2 reader/writer,
// ttmod/ttarch.hpp + ttmod/ttarch_write.hpp). Read-only on the input
// archive; output goes to an explicit path (never overwrites in place:
// writes <out>.ttmod-tmp then renames).
#include "commands.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <string>

#include "ttmod/ttarch.hpp"
#include "ttmod/ttarch_write.hpp"

namespace {
std::string lower_of(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
} // namespace

int cmd_archive(int argc, char** argv) {
    if (argc < 2) return cmd_usage();
    std::string sub = argv[0];
    if (sub == "list") {
        if (argc != 2) return cmd_usage();
        auto info = ttmod::ttarch_inspect(argv[1]);
        if (!info.ok()) {
            std::printf("error: %s\n", info.error().message.c_str());
            return 1;
        }
        const auto& a = info.value();
        std::printf("entries: %zu  version: %d  container: %s  data_start: %llu\n", a.entries.size(), a.version,
                    a.stored ? "TTCN(stored)" : "TTCZ(deflate)", (unsigned long long)a.data_start);
        for (auto& e : a.entries) std::printf("%8u  %s\n", e.size, e.name.c_str());
        return 0;
    }
    if (sub == "extract") {
        if (argc != 4) return cmd_usage();
        auto data = ttmod::ttarch_read_entry(argv[1], argv[2]);
        if (!data.ok()) {
            std::printf("error: %s\n", data.error().message.c_str());
            return 1;
        }
        FILE* f = std::fopen(argv[3], "wb");
        if (!f) {
            std::printf("error: cannot open output '%s'\n", argv[3]);
            return 1;
        }
        size_t w = std::fwrite(data.value().data(), 1, data.value().size(), f);
        std::fclose(f);
        if (w != data.value().size()) {
            std::printf("error: short write to '%s'\n", argv[3]);
            return 1;
        }
        std::printf("wrote %zu bytes from %s to %s\n", data.value().size(), argv[2], argv[3]);
        return 0;
    }
    if (sub == "replace") {
        if (argc != 5) return cmd_usage();
        auto info = ttmod::ttarch_inspect(argv[1]);
        if (!info.ok()) {
            std::printf("error: %s\n", info.error().message.c_str());
            return 1;
        }
        const std::string want = lower_of(argv[2]);
        bool found = false;
        for (auto& e : info.value().entries)
            if (lower_of(e.name) == want) {
                found = true;
                break;
            }
        if (!found) {
            std::printf("error: entry '%s' not found in %s\n", argv[2], argv[1]);
            return 1;
        }
        std::error_code ec;
        auto psize = std::filesystem::file_size(argv[3], ec);
        if (ec) {
            std::printf("error: cannot read replacement '%s'\n", argv[3]);
            return 1;
        }
        std::map<std::string, std::pair<std::filesystem::path, uint64_t>> payloads;
        payloads[want] = {std::filesystem::path(argv[3]), (uint64_t)psize};
        const std::string tmp = std::string(argv[4]) + ".ttmod-tmp";
        if (!ttmod::ttarch_replace_entries(argv[1], tmp, info.value(), payloads)) {
            std::remove(tmp.c_str());
            std::printf("error: archive replace failed\n");
            return 1;
        }
        if (std::rename(tmp.c_str(), argv[4]) != 0) {
            std::remove(tmp.c_str());
            std::printf("error: cannot write '%s'\n", argv[4]);
            return 1;
        }
        std::printf("replaced %s in %s -> %s\n", argv[2], argv[1], argv[4]);
        return 0;
    }
    if (sub == "swap") {
        if (argc != 5) return cmd_usage();
        auto info = ttmod::ttarch_inspect(argv[1]);
        if (!info.ok()) {
            std::printf("error: %s\n", info.error().message.c_str());
            return 1;
        }
        const std::string tmp = std::string(argv[4]) + ".ttmod-tmp";
        if (!ttmod::ttarch_swap_entries(argv[1], tmp, info.value(), argv[2], argv[3])) {
            std::remove(tmp.c_str());
            std::printf("error: archive swap failed (missing or equal entry names)\n");
            return 1;
        }
        if (std::rename(tmp.c_str(), argv[4]) != 0) {
            std::remove(tmp.c_str());
            std::printf("error: cannot write '%s'\n", argv[4]);
            return 1;
        }
        std::printf("swapped %s <-> %s in %s -> %s\n", argv[2], argv[3], argv[1], argv[4]);
        return 0;
    }
    if (sub == "rotate-names") {
        if (argc != 4 && argc != 5) return cmd_usage();
        auto info = ttmod::ttarch_inspect(argv[1]);
        if (!info.ok()) {
            std::printf("error: %s\n", info.error().message.c_str());
            return 1;
        }
        char* end = nullptr;
        unsigned long shift = std::strtoul(argv[2], &end, 10);
        if (!end || *end) {
            std::printf("error: invalid shift '%s'\n", argv[2]);
            return 1;
        }
        const std::string suffix = argc == 5 ? argv[4] : "";
        const std::string tmp = std::string(argv[3]) + ".ttmod-tmp";
        if (!ttmod::ttarch_rotate_names(argv[1], tmp, info.value(), (size_t)shift, "", suffix)) {
            std::remove(tmp.c_str());
            std::printf("error: archive rotate-names failed (zero shift or unreadable)\n");
            return 1;
        }
        if (std::rename(tmp.c_str(), argv[3]) != 0) {
            std::remove(tmp.c_str());
            std::printf("error: cannot write '%s'\n", argv[3]);
            return 1;
        }
        std::printf("rotated %lu entry name(s) in %s -> %s\n", shift, argv[1], argv[3]);
        return 0;
    }
    if (sub == "extract-all") {
        if (argc != 3) return cmd_usage();
        auto info = ttmod::ttarch_inspect(argv[1]);
        if (!info.ok()) {
            std::printf("error: %s\n", info.error().message.c_str());
            return 1;
        }
        std::filesystem::path root(argv[2]);
        std::error_code ec;
        std::filesystem::create_directories(root, ec);
        if (ec) {
            std::printf("error: cannot create output directory '%s'\n", argv[2]);
            return 1;
        }
        size_t written = 0;
        for (auto& e : info.value().entries) {
            // Path hygiene: '/' separators, no absolute/drive/.. components.
            std::string rel = e.name;
            for (char& c : rel)
                if (c == '\\') c = '/';
            bool bad = rel.empty() || rel[0] == '/' || rel.find(':') != std::string::npos;
            size_t pos = 0;
            while (!bad && pos <= rel.size()) {
                size_t sl = rel.find('/', pos);
                std::string part = rel.substr(pos, sl == std::string::npos ? std::string::npos : sl - pos);
                if (part == ".." || part == ".") bad = true;
                if (sl == std::string::npos) break;
                pos = sl + 1;
            }
            if (bad) {
                std::printf("error: unsafe entry name '%s' (skipped, aborting)\n", e.name.c_str());
                return 1;
            }
            auto data = ttmod::ttarch_read_inner(argv[1], info.value().data_start + e.offset, e.size);
            if (!data.ok()) {
                std::printf("error: cannot read entry '%s'\n", e.name.c_str());
                return 1;
            }
            std::filesystem::path out = root / rel;
            std::filesystem::create_directories(out.parent_path(), ec);
            FILE* f = std::fopen(out.string().c_str(), "wb");
            if (!f) {
                std::printf("error: cannot write '%s'\n", out.string().c_str());
                return 1;
            }
            size_t w = std::fwrite(data.value().data(), 1, data.value().size(), f);
            std::fclose(f);
            if (w != data.value().size()) {
                std::printf("error: short write '%s'\n", out.string().c_str());
                return 1;
            }
            ++written;
        }
        std::printf("extracted %zu entries from %s to %s\n", written, argv[1], argv[2]);
        return 0;
    }
    return cmd_usage();
}
