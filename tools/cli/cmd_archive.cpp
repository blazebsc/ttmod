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
    return cmd_usage();
}
