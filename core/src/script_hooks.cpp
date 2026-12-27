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
    std::string chunk = "local __t = TTMOD_SCRIPT_HOOKS; if __t ~= nil then local __l = __t[\"";
    chunk += key;
    chunk += "\"]; if __l ~= nil then for __i = 1, #__l do local __f = __l[__i]; if __f ~= nil then "
             "if pcall then pcall(__f) else __f() end end end end end";
    return chunk;
}

} // namespace ttmod
