// Shared helper for deep content generator example plugins (header-only).
// Each plugin reads the player's own archives and writes a rebuilt archive
// into its own files/archives/ for the manifest files{} override. No game
// content is shipped in these sources.
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace deepgen {

inline std::string lower(std::string s) {
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

inline bool ends_ci(const std::string& s, const std::string& suf) {
    std::string a = lower(s), b = lower(suf);
    return a.size() >= b.size() && a.compare(a.size() - b.size(), b.size(), b) == 0;
}

inline uint32_t rd32(const char* p) {
    return (uint32_t)(unsigned char)p[0] | ((uint32_t)(unsigned char)p[1] << 8) |
           ((uint32_t)(unsigned char)p[2] << 16) | ((uint32_t)(unsigned char)p[3] << 24);
}

// Resolves game root and this mod's folder from the plugin DLL path
// (<game>/mods/<id>/plugins/<dll>.dll).
inline bool paths(std::string& game, std::string& moddir) {
    char p[MAX_PATH] = {};
    HMODULE self = nullptr;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCSTR)&paths, &self))
        return false;
    if (!GetModuleFileNameA(self, p, sizeof p)) return false;
    std::string s(p);
    for (char& c : s)
        if (c == '/') c = '\\';
    size_t pos = s.find("\\mods\\");
    if (pos == std::string::npos) return false;
    size_t id_end = s.find('\\', pos + 6);
    if (id_end == std::string::npos) return false;
    game = s.substr(0, pos);
    moddir = s.substr(0, id_end);
    return true;
}

inline void make_arch_out(const std::string& moddir) {
    CreateDirectoryA((moddir + "\\files").c_str(), nullptr);
    CreateDirectoryA((moddir + "\\files\\archives").c_str(), nullptr);
}

inline bool write_bytes(const std::string& path, const std::vector<char>& data) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    size_t w = data.empty() ? 0 : std::fwrite(data.data(), 1, data.size(), f);
    std::fclose(f);
    return w == data.size();
}

} // namespace deepgen
