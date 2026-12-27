// ttmod archive list <file.ttarch2>
// ttmod archive extract <file.ttarch2> <entry> <out-file>
// Content-authoring tool: enumerate entries or extract one payload from a
// TTARCH2 container using the core reader (ttmod/ttarch.hpp). Read-only on
// the archive; never touches game files.
#include "commands.hpp"

#include <cstdio>
#include <string>

#include "ttmod/ttarch.hpp"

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
    return cmd_usage();
}
