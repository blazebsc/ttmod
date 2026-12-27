// ttmod new <id> <dir> [--kind lua|luau|game|plugin|content]
// Scaffolds a ready-to-run mod folder from the embedded templates/
// (same folders ship as ttmod-templates-<ver>.zip in releases — one
// source of truth). Refuses to overwrite a non-empty directory.
// The generated mod validates with `ttmod check` as-is; drop the
// folder into mods/ to run it.
#include "commands.hpp"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

#include "ttmod/modid.hpp"
#include "ttmod/version.hpp"
#include "ttmod_templates.h"

namespace {

std::string pretty_name(const std::string& id) {
    std::string out;
    bool cap_next = true;
    for (char c : id) {
        if (c == '.' || c == '_' || c == '-') {
            out += ' ';
            cap_next = true;
        } else {
            out += cap_next ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c;
            cap_next = false;
        }
    }
    return out.empty() ? id : out;
}

bool write_file(const std::filesystem::path& p, const std::string& text) {
    std::error_code ec;
    std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::binary);
    if (!f) return false;
    f << text;
    return static_cast<bool>(f);
}

std::string replace_all(std::string text, const std::string& from, const std::string& to) {
    size_t pos = 0;
    while ((pos = text.find(from, pos)) != std::string::npos) {
        text.replace(pos, from.size(), to);
        pos += to.size();
    }
    return text;
}

} // namespace

int cmd_new(int argc, char** argv) {
    // argv: <id> <dir> [--kind lua|luau|game|plugin|content]
    if (argc < 2) return cmd_usage();
    std::string id = argv[0], dir = argv[1], kind = "lua";
    for (int i = 2; i < argc; ++i) {
        if (std::strcmp(argv[i], "--kind") == 0 && i + 1 < argc) {
            kind = argv[++i];
        } else {
            std::printf("ttmod new: unknown argument '%s'\n", argv[i]);
            return 2;
        }
    }
    auto parsed = ttmod::ModId::parse(id);
    if (!parsed.ok()) {
        std::printf("ttmod new: bad mod id '%s' (use lowercase letters, digits, '.', '_', '-')\n", id.c_str());
        return 2;
    }
    bool known = false;
    for (auto& f : kTemplateFiles)
        if (kind == f.kind) known = true;
    if (!known) {
        std::printf("ttmod new: --kind must be lua|luau|game|plugin|content\n");
        return 2;
    }
    std::filesystem::path root(dir);
    std::error_code ec;
    if (std::filesystem::exists(root) && !std::filesystem::is_empty(root, ec)) {
        std::printf("ttmod new: '%s' already exists and is not empty - refusing to overwrite\n", dir.c_str());
        return 2;
    }
    const std::string name = pretty_name(id);
    bool ok = true;
    int written = 0;
    for (auto& f : kTemplateFiles) {
        if (kind != f.kind) continue;
        std::string text = replace_all(replace_all(f.text, "my.first.mod", id), "My First Mod", name);
        ok = write_file(root / f.rel, text) && ok;
        ++written;
        if (std::string(f.rel) == "ttmodw")
            std::filesystem::permissions(root / f.rel,
                                         std::filesystem::perms::owner_exec | std::filesystem::perms::group_exec |
                                             std::filesystem::perms::others_exec,
                                         std::filesystem::perm_options::add, ec);
    }
    if (!ok || written == 0) {
        std::printf("ttmod new: failed to write into '%s'\n", dir.c_str());
        return 1;
    }
    std::printf("created %s mod in %s/ (%d files)\nnext: ./ttmodw check .  then drop the folder in mods/\n",
                kind.c_str(), dir.c_str(), written);
    return 0;
}
