// Managed resdesc install sync. See resdesc_install.hpp.
#include "ttmod/resdesc_install.hpp"
#include "ttmod/file_io.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <map>
#include <set>
#include <vector>

namespace ttmod {
namespace {

namespace fs = std::filesystem;

constexpr uint64_t kMaxResdescBytes = 4ull << 20;
constexpr uint64_t kMaxArchiveBytes = 512ull << 20;
constexpr uint64_t kMaxLooseBytes = 64ull << 20;
constexpr uint64_t kMaxModTotalBytes = 2ull << 30;

std::string lower_of(const std::string& s) {
    std::string o = s;
    for (char& c : o) c = (char)tolower((unsigned char)c);
    return o;
}

bool ends_with(const std::string& s, const std::string& suf) {
    return s.size() >= suf.size() && s.compare(s.size() - suf.size(), suf.size(), suf) == 0;
}

bool is_resdesc_name(const std::string& lower_name) {
    return ends_with(lower_name, ".lua") &&
           (lower_name.rfind("_resdesc", 0) == 0 || lower_name.rfind("_rescdesc", 0) == 0);
}

bool is_archive_name(const std::string& lower_name) {
    return ends_with(lower_name, ".ttarch2");
}

// FNV-1a 64 over the whole file (accidental-clobber guard, not crypto).
bool hash_file(const std::string& path, uint64_t& out_hash, uint64_t& out_size) {
    FILE* f = file_io::open_read(path);
    if (!f) return false;
    uint64_t h = 1469598103934665603ull;
    uint64_t size = 0;
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) {
        size += n;
        for (size_t i = 0; i < n; ++i) {
            h ^= (uint8_t)buf[i];
            h *= 1099511628211ull;
        }
    }
    fclose(f);
    out_hash = h;
    out_size = size;
    return true;
}

std::string hex_hash(uint64_t h) {
    char buf[17];
    snprintf(buf, sizeof buf, "%016llx", (unsigned long long)h);
    return buf;
}

bool copy_atomic(const std::string& src, const std::string& dst) {
    std::string tmp = file_io::atomic_temp_name(dst);
    FILE* in = file_io::open_read(src);
    if (!in) return false;
    FILE* out = file_io::open_write(tmp);
    if (!out) {
        fclose(in);
        return false;
    }
    bool ok = true;
    // Heap buffer: a 1 MiB stack array overflows the InitThread
    // stack (1 MiB default) the first time this runs in-game.
    std::vector<char> buf(1 << 20);
    size_t n;
    while ((n = fread(buf.data(), 1, buf.size(), in)) > 0) {
        if (fwrite(buf.data(), 1, n, out) != n) {
            ok = false;
            break;
        }
    }
    if (ferror(in)) ok = false;
    fclose(in);
    if (fflush(out) != 0) ok = false;
    if (fclose(out) != 0) ok = false;
    if (!ok || file_io::rename_file(tmp, dst) != 0) {
        file_io::remove_file(tmp);
        return false;
    }
    return true;
}

struct Desired {
    std::string mod_id;
    std::string src_path;
    uint64_t hash = 0;
    uint64_t size = 0;
};

struct Recorded {
    std::string mod_id;
    uint64_t hash = 0;
};

std::map<std::string, Recorded> read_state(const std::string& path) {
    std::map<std::string, Recorded> out;
    std::string text = file_io::read_all(path);
    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        std::string line = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        pos = nl == std::string::npos ? text.size() : nl + 1;
        std::vector<std::string> f;
        size_t p = 0;
        while (true) {
            size_t tab = line.find('\t', p);
            f.push_back(line.substr(p, tab == std::string::npos ? std::string::npos : tab - p));
            if (tab == std::string::npos) break;
            p = tab + 1;
        }
        if (f.size() != 3 || f[1].empty()) continue;
        uint64_t h = 0;
        try {
            h = std::stoull(f[2], nullptr, 16);
        } catch (...) {
            continue;
        }
        out[f[1]] = Recorded{f[0], h};
    }
    return out;
}

} // namespace

ResdescReport sync_resdesc_installs(const std::vector<ResdescSourceMod>& enabled_mods, const std::string& archives_dir,
                                    const std::string& state_path) {
    ResdescReport report;
    std::error_code ec;
    if (!fs::is_directory(archives_dir, ec)) {
        report.log.push_back("archives folder missing (" + archives_dir + ") - resdesc install skipped");
        return report;
    }

    // Desired set from enabled mods, first claimant wins collisions.
    std::map<std::string, Desired> desired;
    for (const auto& mod : enabled_mods) {
        fs::path rdir = fs::path(mod.dir) / "resdesc";
        if (!fs::is_directory(rdir, ec)) continue;
        uint64_t mod_total = 0;
        std::vector<fs::path> entries;
        for (auto& e : fs::recursive_directory_iterator(rdir, ec)) {
            if (e.is_regular_file(ec)) entries.push_back(e.path());
        }
        std::sort(entries.begin(), entries.end());
        for (const auto& p : entries) {
            // Install layout mirrors resdesc/ recursively (CE ships
            // Custom_Cutscenes/*.ini data next to its sets).
            std::string rel = fs::relative(p, rdir, ec).generic_string();
            if (ec || rel.empty() || rel.find('\t') != std::string::npos ||
                rel.find('\n') != std::string::npos) {
                report.log.push_back("skipped unusable path " + p.string() + " from " + mod.id);
                continue;
            }
            std::string name = rel;
            std::string lower = lower_of(p.filename().string());
            bool resdesc = is_resdesc_name(lower);
            bool archive = is_archive_name(lower);
            uint64_t cap = resdesc ? kMaxResdescBytes : archive ? kMaxArchiveBytes : kMaxLooseBytes;
            uint64_t size = fs::file_size(p, ec);
            if (ec || size > cap || mod_total + size > kMaxModTotalBytes) {
                report.log.push_back("skipped oversize " + name + " from " + mod.id);
                continue;
            }
            mod_total += size;
            uint64_t hash = 0, hsize = 0;
            if (!hash_file(p.string(), hash, hsize)) {
                report.log.push_back("cannot read " + p.string() + " - skipped");
                continue;
            }
            auto it = desired.find(name);
            if (it != desired.end()) {
                if (it->second.hash != hash)
                    report.log.push_back("conflict: " + name + " claimed by " + it->second.mod_id + " and " + mod.id +
                                         " - kept " + it->second.mod_id);
                continue;
            }
            desired[name] = Desired{mod.id, p.string(), hash, size};
        }
    }

    std::map<std::string, Recorded> previous = read_state(state_path);

    // Removals: previously installed files no longer desired (or
    // replaced by a different mod/content). Only ever delete bytes
    // that still hash to what we installed.
    for (auto& [name, rec] : previous) {
        auto dit = desired.find(name);
        if (dit != desired.end() && dit->second.hash == rec.hash) continue;
        std::string dst = (fs::path(archives_dir) / name).string();
        uint64_t cur = 0, csize = 0;
        if (!file_io::exists(dst)) continue;
        if (hash_file(dst, cur, csize) && cur == rec.hash) {
            if (file_io::remove_file(dst) == 0) {
                report.removed.push_back(name);
                report.log.push_back("removed " + name + " (was " + rec.mod_id + ")");
                // Prune directories we created that are now empty.
                fs::path dir = fs::path(dst).parent_path();
                while (!dir.empty() && dir != fs::path(archives_dir) && fs::remove(dir, ec)) dir = dir.parent_path();
            }
        } else {
            report.log.push_back("conflict: " + name + " changed on disk - left untouched");
        }
    }

    // Installs.
    std::map<std::string, Recorded> next_state;
    for (auto& [name, want] : desired) {
        std::string dst = (fs::path(archives_dir) / name).string();
        auto pit = previous.find(name);
        uint64_t cur = 0, csize = 0;
        bool present = hash_file(dst, cur, csize);
        if (present && cur == want.hash) {
            if (pit == previous.end()) {
                report.log.push_back("adopted " + name + " for " + want.mod_id); // identical user file
                report.installed.push_back(name);
            }
            next_state[name] = Recorded{want.mod_id, want.hash};
            continue;
        }
        if (present && pit == previous.end()) {
            report.log.push_back("conflict: " + name + " exists with different contents - left untouched");
            continue;
        }
        {
            fs::path parent = fs::path(dst).parent_path();
            if (!parent.empty()) fs::create_directories(parent, ec);
        }
        if (copy_atomic(want.src_path, dst)) {
            next_state[name] = Recorded{want.mod_id, want.hash};
            report.installed.push_back(name);
            report.log.push_back("installed " + name + " for " + want.mod_id + " (" + std::to_string(want.size) +
                                 " bytes)");
        } else {
            report.log.push_back("failed to install " + name + " for " + want.mod_id);
        }
    }

    // Persist tracking state (sorted by filename via std::map order).
    std::string state_text;
    for (auto& [name, rec] : next_state) state_text += rec.mod_id + "\t" + name + "\t" + hex_hash(rec.hash) + "\n";
    {
        fs::path parent = fs::path(state_path).parent_path();
        if (!parent.empty()) fs::create_directories(parent, ec);
        file_io::write_file_atomic(state_path, state_text);
    }
    return report;
}

} // namespace ttmod
