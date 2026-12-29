// ttmod CLI (portable dev/advanced tool; normal users just drop mods/).
//   ttmod detect <exe>
//   ttmod package create <moddir> <out.zip>
//   ttmod package validate <file.zip>
//   ttmod package info <file.zip>
//   ttmod mods list <gamedir>
//   ttmod mods info <gamedir> <id>
//   ttmod mods enable|disable <gamedir> <id>
//   ttmod new <id> <dir> [--kind lua|luau|game|plugin|content]
//   ttmod check <moddir>
#include <cstdio>
#include <cstring>
#include <string>

#include "commands.hpp"

int cmd_usage() {
    std::puts("usage: ttmod <detect|package|android|inspect|archive|map|mods|new|check|dev|log> ...\n"
              "  detect <exe>\n"
              "  package create <moddir> <out.zip>\n"
              "  package validate <file>\n"
              "  package info <file>\n"
              "  android <moddir|mod.zip> [--out DIR] [--allow-skip-plugin]\n"
              "      export a Lua/resource mod as an Android patched-loader .mod\n"
              "  inspect <file.ttarch2>\n"
              "  archive list <file.ttarch2>\n"
              "  archive extract <file.ttarch2> <entry> <out>\n"
              "  archive replace <file.ttarch2> <entry> <replacement> <out.ttarch2>\n"
              "  archive extract-all <file.ttarch2> <out-dir>\n"
              "  archive swap <file.ttarch2> <entryA> <entryB> <out.ttarch2>\n"
              "  archive rotate-names <file.ttarch2> <shift> <out.ttarch2> [suffix]\n"
              "  map <ttmod.log>\n"
              "  new <id> <dir> [--kind lua|luau|game|plugin|content]\n"
              "  check <moddir>\n"
              "  dev install <moddir> <gamedir> [--replace]\n"
              "  log <gamedir> [--follow] [--mod <id>]");
    return 2;
}

int main(int argc, char** argv) {
    if (argc < 2) return cmd_usage();
    std::string cmd = argv[1];
    if (cmd == "detect") return cmd_detect(argc - 2, argv + 2);
    if (cmd == "package") return cmd_package(argc - 2, argv + 2);
    if (cmd == "android") return cmd_android(argc - 2, argv + 2);
    if (cmd == "inspect") return cmd_inspect(argc - 2, argv + 2);
    if (cmd == "archive") return cmd_archive(argc - 2, argv + 2);
    if (cmd == "map") return cmd_map(argc - 2, argv + 2);
    if (cmd == "mods") return cmd_mods(argc - 2, argv + 2);
    if (cmd == "new") return cmd_new(argc - 2, argv + 2);
    if (cmd == "check") return cmd_check(argc - 2, argv + 2);
    if (cmd == "dev") return cmd_dev(argc - 2, argv + 2);
    if (cmd == "log") return cmd_log(argc - 2, argv + 2);
    return cmd_usage();
}
