#include "ttmod/script_hooks.hpp"

#include <cctype>

namespace ttmod {

std::string script_hook_key(std::string_view path) {
    if (path.empty()) return {};
    size_t slash = path.find_last_of("\\/");
    std::string_view base = slash == std::string_view::npos ? path : path.substr(slash + 1);
    if (base.size() < 5 || base.size() > 128) return {}; // shortest: "a.lua"
    std::string key;
    key.reserve(base.size());
    for (char c : base) {
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-';
        if (!ok) return {};
        key.push_back(c);
    }
    if (key.size() < 4 || key.compare(key.size() - 4, 4, ".lua") != 0) return {};
    return key;
}

std::string script_hook_dispatch_chunk(std::string_view key) {
    // Re-validate: the key is interpolated into a double-quoted Lua literal.
    if (key.empty() || key.size() > 128 || key.rfind(".lua") != key.size() - 4) return {};
    for (char c : key) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-';
        if (!ok) return {};
    }
    // Two callback lists run for each loaded script, in this order:
    //   TTMOD_SCRIPT_HOOKS["*"]       - every .lua script (observer)
    //   TTMOD_SCRIPT_HOOKS["<key>"]   - only this script
    // Every callback receives the lowercase basename as its first argument.
    std::string chunk = "local __t = TTMOD_SCRIPT_HOOKS; if __t ~= nil then local __k = \"";
    chunk += key;
    chunk += "\"; local __c = function(__f) if __f ~= nil then if pcall then pcall(__f, __k) else __f(__k) end "
             "end end; local __w = __t[\"*\"]; if __w ~= nil then for __i = 1, #__w do __c(__w[__i]) end end; "
             "local __l = __t[__k]; if __l ~= nil then for __i = 1, #__l do __c(__l[__i]) end end end";
    return chunk;
}

} // namespace ttmod
