// ttmod check <moddir> — preflight a mod folder before installing it:
// manifest parses under the same rules the loader uses, entrypoint
// and plugin files exist (plugin arch matches the manifest), script
// files compile, override replacements exist. Catches in seconds
// what used to take a full game restart + log archaeology.
//
// Syntax checking links the language libraries ONLY (lua54 via manual
// decls to avoid the lua.h collision with Luau's headers; Luau via
// the luacode C API, whose error bytecode is a leading NUL + message).
// Nothing executes: no VM is created for Luau, and the Lua state is
// used purely as a compiler (load-only, never called).

#include "commands.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "ttmod/detect.hpp"
#include "ttmod/manifest.hpp"
#include "ttmod/version.hpp"

#include "luacode.h"

extern "C" {
struct lua_State;
lua_State* luaL_newstate();
int luaL_loadbufferx(lua_State* L, const char* buff, size_t sz, const char* name, const char* mode);
const char* lua_tolstring(lua_State* L, int idx, size_t* len);
void lua_close(lua_State* L);
}

namespace {

bool read_file(const std::filesystem::path& p, std::string& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

bool lua_syntax_ok(const std::string& src, const std::string& name, std::string& err) {
    lua_State* L = luaL_newstate();
    if (!L) {
        err = "cannot create Lua state";
        return false;
    }
    int rc = luaL_loadbufferx(L, src.data(), src.size(), name.c_str(), "t");
    if (rc != 0) {
        const char* m = lua_tolstring(L, -1, nullptr);
        err = m ? m : "syntax error";
        lua_close(L);
        return false;
    }
    lua_close(L);
    return true;
}

bool luau_syntax_ok(const std::string& src, std::string& err) {
    size_t out_size = 0;
    char* bytecode = luau_compile(src.data(), src.size(), nullptr, &out_size);
    if (!bytecode) {
        err = "luau_compile failed";
        return false;
    }
    bool ok = out_size > 0 && bytecode[0] != 0;
    if (!ok) err = std::string(bytecode + 1);
    std::free(bytecode);
    return ok;
}

bool file_exists(const std::filesystem::path& p) {
    std::error_code ec;
    return std::filesystem::is_regular_file(p, ec);
}

} // namespace

int cmd_check(int argc, char** argv) {
    if (argc != 1) return cmd_usage();
    std::filesystem::path dir = argv[0];
    std::string text;
    if (!read_file(dir / "manifest.json", text)) {
        std::printf("error: %s/manifest.json not found (is that a mod folder?)\n", dir.string().c_str());
        return 1;
    }
    auto parsed = ttmod::parse_manifest(text);
    if (!parsed.ok()) {
        std::printf("error: manifest invalid: %s\n", parsed.error().message.c_str());
        return 1;
    }
    const ttmod::ModManifest& m = parsed.value();
    int errors = 0;
    int warnings = 0;
    auto fail = [&](const std::string& msg) {
        std::printf("error: %s\n", msg.c_str());
        ++errors;
    };
    auto warn = [&](const std::string& msg) {
        std::printf("warning: %s\n", msg.c_str());
        ++warnings;
    };

    struct Ep {
        const char* kind;
        const std::string* rel;
        bool syntax; // compile-check (lua54 for lua/telltale, luau for luau)
    };
    const Ep eps[] = {
        {"lua", &m.entrypoints.lua, true},
        {"luau", &m.entrypoints.luau, true},
        {"telltale-lua", &m.entrypoints.telltale_lua, true},
    };
    for (auto& ep : eps) {
        if (ep.rel->empty()) continue;
        std::filesystem::path p = dir / *ep.rel;
        if (!file_exists(p)) {
            fail(std::string(ep.kind) + " entrypoint missing: " + *ep.rel);
            continue;
        }
        if (ep.syntax) {
            std::string src, err;
            read_file(p, src);
            bool ok = std::strcmp(ep.kind, "luau") == 0 ? luau_syntax_ok(src, err) : lua_syntax_ok(src, *ep.rel, err);
            if (!ok) fail(std::string(ep.kind) + " syntax error in " + *ep.rel + ": " + err);
        }
    }

    // Legacy layout: a manifest with no "plugin" key still loads a root
    // plugin.dll (framework.cpp/modscan.hpp fallback). Check it the same
    // way instead of claiming the mod "does nothing".
    std::filesystem::path plugin_file;
    if (!m.plugin.path.empty()) {
        plugin_file = dir / m.plugin.path;
        if (!file_exists(plugin_file))
            fail("declared plugin missing: " + m.plugin.path + " (build it first — see README)");
    } else if (file_exists(dir / "plugin.dll")) {
        plugin_file = dir / "plugin.dll";
    }
    if (!plugin_file.empty() && file_exists(plugin_file)) {
        const std::string shown = m.plugin.path.empty() ? std::string("plugin.dll") : m.plugin.path;
        auto pe = ttmod::parse_pe(plugin_file.string());
        if (!pe.ok()) {
            fail("plugin is not a PE image: " + shown);
        } else if (m.compat.arch != ttmod::Architecture::Any) {
            const char* want = m.compat.arch == ttmod::Architecture::X64 ? "x64" : "x86";
            if (std::strcmp(ttmod::arch_name(pe.value().machine), want) != 0)
                fail(std::string("plugin arch mismatch: manifest says ") + want + " but DLL is " +
                     ttmod::arch_name(pe.value().machine) + " (" + shown + ")");
        }
    }

    for (auto& [from, to] : m.overrides.files) {
        if (!file_exists(dir / to)) fail("override replacement missing: " + to + " (for " + from + ")");
    }

    if (m.entrypoints.empty() && plugin_file.empty() && m.overrides.files.empty())
        warn("mod declares no entrypoint, plugin, or file overrides — it does nothing");

    std::printf("%s: %s %s — %d error(s), %d warning(s)\n", errors ? "INVALID" : "ok", m.identity.id.str().c_str(),
                m.identity.version.str().c_str(), errors, warnings);
    return errors ? 1 : 0;
}
