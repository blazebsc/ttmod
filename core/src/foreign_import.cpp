// Foreign loose-file mod auto-import. See foreign_import.hpp.
#include "ttmod/foreign_import.hpp"
#include "ttmod/file_io.hpp"
#include "ttmod/modid.hpp"
#include "ttmod/ttarch.hpp"
#include "ttmod/ttarch_write.hpp"
#include "miniz.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>

namespace ttmod {
namespace {

namespace fs = std::filesystem;

// Bounds for unattended conversion (foreign zips are untrusted input,
// but they are also legitimately huge - Freddy-class texture packs run
// to hundreds of MB). Generous, not infinite.
constexpr uint64_t kMaxZipBytes = 2ull << 30;
constexpr uint64_t kMaxPayloadBytes = 1ull << 30; // per loose payload
constexpr uint64_t kMaxTotalPayloadBytes = 4ull << 30;
constexpr mz_uint kMaxEntries = 16384;

std::string lower_of(const std::string& s) {
    std::string o = s;
    for (char& c : o) c = (char)tolower((unsigned char)c);
    return o;
}

std::string extension_of(const std::string& name) {
    size_t dot = name.rfind('.');
    if (dot == std::string::npos || dot == 0) return "";
    return lower_of(name.substr(dot));
}

bool payload_ext(const std::string& ext) {
    return ext == ".ttarch2" || ext == ".d3dtx" || ext == ".d3dmesh" || ext == ".skl" || ext == ".prop";
}

// Zip stem -> mod id: lowercase, non-[a-z0-9] runs collapse to '.', no
// leading/trailing dot, <= 64 chars (ModId policy), fallback generic.
std::string sanitize_id(const std::string& stem) {
    std::string out;
    bool last_dot = true; // suppresses leading dots
    for (char ch : stem) {
        unsigned char c = (unsigned char)ch;
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            out += (char)c;
            last_dot = false;
        } else if (c >= 'A' && c <= 'Z') {
            out += (char)(c - 'A' + 'a');
            last_dot = false;
        } else if (!last_dot) {
            out += '.';
            last_dot = true;
        }
    }
    while (!out.empty() && out.back() == '.') out.pop_back();
    if (out.size() > 64) {
        out.resize(64);
        while (!out.empty() && out.back() == '.') out.pop_back();
    }
    if (out.empty() || out == "." || out == "..") return "foreign.mod";
    return out;
}

std::string json_escape(const std::string& s) {
    std::string o;
    for (char ch : s) {
        unsigned char c = (unsigned char)ch;
        if (c == '"') o += "\\\"";
        else if (c == '\\') o += "\\\\";
        else if (c < 0x20) {
            char buf[8];
            snprintf(buf, sizeof buf, "\\u%04x", c);
            o += buf;
        } else o += ch;
    }
    return o;
}

std::string zip_stamp(const fs::path& p) {
    std::error_code ec;
    uint64_t size = fs::file_size(p, ec);
    auto mtime = fs::last_write_time(p, ec);
    // Seconds since epoch, NOT raw file-clock ticks: the tick counts
    // are implementation-defined (libstdc++ Linux vs mingw epochs/
    // scales differ), which made Wine-side markers never match
    // natively-written ones and triggered perpetual reconversion.
    auto sys = std::chrono::file_clock::to_sys(mtime);
    auto secs = std::chrono::duration_cast<std::chrono::seconds>(sys.time_since_epoch()).count();
    return std::to_string(size) + ":" + std::to_string((long long)secs);
}

bool read_text_file(const fs::path& p, std::string& out) {
    FILE* f = file_io::open_read(p.string());
    if (!f) return false;
    char buf[4096];
    size_t n;
    out.clear();
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    fclose(f);
    return true;
}

bool write_text_file(const fs::path& p, const std::string& data) {
    FILE* f = fopen(p.string().c_str(), "wb");
    if (!f) return false;
    bool ok = data.empty() || fwrite(data.data(), 1, data.size(), f) == data.size();
    fclose(f);
    return ok;
}

struct Payload {
    std::string basename; // as in zip
    std::string lower;    // lowercase basename (match key)
    uint64_t size = 0;
    mz_uint index = 0;
    bool whole_archive = false;
};

} // namespace

ForeignImportReport import_foreign_mods(const std::string& mods_dir_s, const std::string& archives_dir_s) {
    ForeignImportReport report;
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path mods_dir = mods_dir_s, archives_dir = archives_dir_s;
    if (!fs::is_directory(mods_dir, ec) || !fs::is_directory(archives_dir, ec)) return report;

    // Game archives present (sorted for deterministic logs).
    std::vector<fs::path> game_archives;
    for (auto& e : fs::directory_iterator(archives_dir, ec)) {
        if (e.is_regular_file(ec) && extension_of(e.path().filename().string()) == ".ttarch2")
            game_archives.push_back(e.path());
    }
    std::sort(game_archives.begin(), game_archives.end());
    std::set<std::string> stock_names; // lowercase stock archive filenames
    for (auto& a : game_archives) stock_names.insert(lower_of(a.filename().string()));

    std::vector<fs::path> zips;
    for (auto& e : fs::directory_iterator(mods_dir, ec)) {
        if (e.is_regular_file(ec) && extension_of(e.path().filename().string()) == ".zip") zips.push_back(e.path());
    }
    std::sort(zips.begin(), zips.end());

    fs::path work_root = mods_dir / ".ttmod-importing";
    fs::path failed_root = mods_dir / ".ttmod-imported";
    fs::create_directories(failed_root, ec);

    for (auto& zip_path : zips) {
        std::string zip_name = zip_path.filename().string();
        std::string stem = zip_name.substr(0, zip_name.size() - 4);
        std::string id = sanitize_id(stem);
        if (!ModId::parse(id).ok()) {
            report.log.push_back(zip_name + ": cannot derive a mod id, skipped");
            continue;
        }
        std::string stamp = zip_stamp(zip_path);
        fs::path dest_dir = mods_dir / id;
        std::string marker;
        fs::path marker_path = dest_dir / ".ttmod-imported";
        if (read_text_file(marker_path, marker)) {
            if (marker == stamp) continue; // already converted from this exact zip
        } else if (fs::exists(dest_dir, ec)) {
            report.log.push_back(zip_name + ": mods/" + id + " already exists (not an auto-import), skipped");
            continue;
        }
        fs::path failed_path = failed_root / (id + ".failed");
        std::string failed_stamp;
        if (read_text_file(failed_path, failed_stamp) && failed_stamp == stamp) continue;

        uint64_t zip_size = fs::file_size(zip_path, ec);
        if (ec || zip_size > kMaxZipBytes) {
            report.log.push_back(zip_name + ": too large to auto-import, skipped");
            continue;
        }

        mz_zip_archive zip{};
        if (!mz_zip_reader_init_file(&zip, zip_path.string().c_str(), 0)) {
            continue; // corrupt/not a zip: discovery reports it, we stay silent
        }
        struct ZipGuard {
            mz_zip_archive& z;
            ~ZipGuard() {
                mz_zip_reader_end(&z);
            }
        } zip_guard{zip};

        mz_uint count = mz_zip_reader_get_num_files(&zip);
        if (count > kMaxEntries) {
            report.log.push_back(zip_name + ": too many entries to auto-import, skipped");
            continue;
        }
        bool has_manifest = false;
        bool has_png = false;
        std::map<std::string, Payload> payloads;         // by lowercase basename
        std::map<std::string, Payload> resdesc_payloads; // _resdesc_50_*.lua by lowercase basename
        std::map<std::string, Payload> loose_payloads;   // .ini / Custom_Cutscenes/** by lowercase path
        uint64_t total_payload = 0;
        bool over_cap = false;
        for (mz_uint i = 0; i < count; ++i) {
            mz_zip_archive_file_stat st;
            if (!mz_zip_reader_file_stat(&zip, i, &st)) continue;
            std::string name = st.m_filename;
            if (name.empty() || name.back() == '/') continue;
            size_t slash = name.find_last_of("/\\");
            std::string base = slash == std::string::npos ? name : name.substr(slash + 1);
            if (base.empty()) continue;
            std::string ext = extension_of(base);
            if (slash == std::string::npos && lower_of(base) == "manifest.json") has_manifest = true;
            if (ext == ".png") has_png = true;
            std::string lower_base = lower_of(base);
            bool is_resdesc =
                ext == ".lua" && (lower_base.rfind("_resdesc", 0) == 0 || lower_base.rfind("_rescdesc", 0) == 0);
            std::string norm_name = name;
            for (char& c : norm_name)
                if (c == '\\') c = '/';
            std::string lower_path = lower_of(norm_name);
            bool is_loose = ext == ".ini" || lower_path.find("custom_cutscenes/") != std::string::npos;
            if (!is_resdesc && !is_loose && !payload_ext(ext)) continue;
            if (st.m_uncomp_size > kMaxPayloadBytes || total_payload + st.m_uncomp_size > kMaxTotalPayloadBytes) {
                over_cap = true;
                break;
            }
            std::string key = lower_of(base);
            if (is_resdesc) {
                if (resdesc_payloads.count(key)) continue; // first wins
                total_payload += st.m_uncomp_size;
                resdesc_payloads[key] = Payload{base, key, st.m_uncomp_size, i, false};
                continue;
            }
            if (is_loose && !payload_ext(ext)) {
                std::string lkey = lower_path;
                if (loose_payloads.count(lkey)) continue; // first wins
                total_payload += st.m_uncomp_size;
                loose_payloads[lkey] = Payload{norm_name, lkey, st.m_uncomp_size, i, false};
                continue;
            }
            if (payloads.count(key)) continue; // first wins
            total_payload += st.m_uncomp_size;
            payloads[key] = Payload{base, key, st.m_uncomp_size, i, ext == ".ttarch2"};
        }
        if (has_manifest) continue; // a TTMod package (valid or broken): discovery's job
        if (over_cap) {
            report.log.push_back(zip_name + ": payloads exceed auto-import limits, skipped");
            continue;
        }
        if (payloads.empty() && resdesc_payloads.empty()) {
            write_text_file(failed_path, stamp);
            report.log.push_back(
                zip_name + ": no loose game payloads (.d3dtx/.d3dmesh/.skl/.prop) or resource descriptions found" +
                std::string(has_png ? " - looks like a uMod PNG pack; use umod_to_ttmod.py" : ", skipped"));
            continue;
        }

        fs::path staging = work_root / id;
        fs::path payload_tmp = work_root / (id + ".payloads");
        fs::remove_all(staging, ec);
        fs::remove_all(payload_tmp, ec);
        fs::create_directories(staging / "files" / "archives", ec);
        fs::create_directories(payload_tmp, ec);
        struct Cleanup {
            fs::path staging, payload_tmp;
            ~Cleanup() {
                std::error_code e;
                fs::remove_all(staging, e);
                fs::remove_all(payload_tmp, e);
            }
        } cleanup{staging, payload_tmp};

        // Extract entry payloads once (reused across archives).
        std::map<std::string, std::pair<fs::path, uint64_t>> extracted;
        bool extract_failed = false;
        for (auto& [key, pl] : payloads) {
            if (pl.whole_archive) continue;
            fs::path tmp_file = payload_tmp / key;
            if (!mz_zip_reader_extract_to_file(&zip, pl.index, tmp_file.string().c_str(), 0)) {
                extract_failed = true;
                break;
            }
            extracted[key] = {tmp_file, pl.size};
        }
        if (extract_failed) {
            report.log.push_back(zip_name + ": payload extraction failed, skipped");
            continue;
        }

        std::map<std::string, std::string> files_map; // archive name -> files/... path
        std::set<std::string> hit_payloads;
        std::vector<std::string> rebuilt;
        for (auto& arc : game_archives) {
            std::string arc_name = arc.filename().string();
            auto whole_it = payloads.find(lower_of(arc_name));
            if (whole_it != payloads.end() && whole_it->second.whole_archive) {
                fs::path dst = staging / "files" / "archives" / arc_name;
                if (mz_zip_reader_extract_to_file(&zip, whole_it->second.index, dst.string().c_str(), 0)) {
                    files_map[arc_name] = "files/archives/" + arc_name;
                    hit_payloads.insert(whole_it->first);
                    rebuilt.push_back(arc_name + " (whole archive)");
                }
                continue;
            }
            auto info = ttarch_inspect(arc.string());
            if (!info.ok()) continue; // TTCE/Oodle/corrupt: not convertible, stays stock
            std::map<std::string, std::pair<fs::path, uint64_t>> hits;
            for (auto& e : info.value().entries) {
                auto it = extracted.find(lower_of(e.name));
                if (it != extracted.end()) hits[lower_of(e.name)] = it->second;
            }
            if (hits.empty()) continue;
            fs::path dst = staging / "files" / "archives" / arc_name;
            if (!ttarch_replace_entries(arc.string(), dst, info.value(), hits)) {
                fs::remove(dst, ec);
                report.log.push_back(zip_name + ": rebuilding " + arc_name + " failed (archive left stock)");
                continue;
            }
            files_map[arc_name] = "files/archives/" + arc_name;
            for (auto& [k, v] : hits) hit_payloads.insert(k);
            rebuilt.push_back(arc_name);
        }

        // Resource-set packages (BoundBreaker/CE shape): resdesc
        // descriptions + custom (non-stock) archives go to resdesc/,
        // managed-installed into archives/ at launch by the runtime.
        size_t resdesc_copied = 0;
        size_t loose_copied = 0;
        bool resdesc_extract_failed = false;
        {
            bool any_resdesc = !resdesc_payloads.empty();
            for (auto& [k, pl] : payloads)
                if (pl.whole_archive && !stock_names.count(k)) any_resdesc = true;
            if (any_resdesc) {
                fs::path rdir = staging / "resdesc";
                fs::create_directories(rdir, ec);
                for (auto& [k, pl] : resdesc_payloads) {
                    if (mz_zip_reader_extract_to_file(&zip, pl.index, (rdir / pl.basename).string().c_str(), 0))
                        resdesc_copied++;
                    else {
                        resdesc_extract_failed = true;
                        report.log.push_back(zip_name + ": extracting " + pl.basename + " failed");
                    }
                }
                for (auto& [k, pl] : payloads) {
                    if (!pl.whole_archive || stock_names.count(k)) continue; // stock handled above
                    if (mz_zip_reader_extract_to_file(&zip, pl.index, (rdir / pl.basename).string().c_str(), 0)) {
                        resdesc_copied++;
                        hit_payloads.insert(k);
                    } else {
                        resdesc_extract_failed = true;
                        report.log.push_back(zip_name + ": extracting " + pl.basename + " failed");
                    }
                }
                // Loose data files ship alongside the sets (CE's
                // Custom_Cutscenes/*.ini): preserve their relative
                // layout under resdesc/, stripping any single common
                // top folder the zip wrapped them in.
                if (!loose_payloads.empty()) {
                    auto splitPath = [](const std::string& p) {
                        std::vector<std::string> parts;
                        size_t s = 0;
                        while (s < p.size()) {
                            size_t sl = p.find('/', s);
                            parts.push_back(p.substr(s, sl == std::string::npos ? std::string::npos : sl - s));
                            if (sl == std::string::npos) break;
                            s = sl + 1;
                        }
                        return parts;
                    };
                    std::vector<std::vector<std::string>> all;
                    for (auto& [k, pl] : loose_payloads) all.push_back(splitPath(k));
                    // Strip one leading folder only when it is a
                    // wrapper around a real data layout (every entry
                    // shares it and at least one entry goes deeper);
                    // a lone Custom_Cutscenes/*.ini keeps its folder.
                    size_t common = 0;
                    if (!all.empty()) {
                        bool strip = true;
                        bool deeper = false;
                        for (auto& parts : all) {
                            if (parts.size() < 2 || parts[0] != all[0][0]) strip = false;
                            if (parts.size() >= 3) deeper = true;
                        }
                        common = (strip && deeper) ? 1 : 0;
                    }
                    for (auto& [k, pl] : loose_payloads) {
                        auto parts = splitPath(pl.basename); // original case
                        std::string rel;
                        for (size_t i = common; i < parts.size(); ++i) {
                            if (!rel.empty()) rel += "/";
                            rel += parts[i];
                        }
                        if (rel.empty()) rel = pl.basename;
                        fs::path dst = rdir / rel;
                        fs::create_directories(dst.parent_path(), ec);
                        if (mz_zip_reader_extract_to_file(&zip, pl.index, dst.string().c_str(), 0)) {
                            loose_copied++;
                        } else {
                            resdesc_extract_failed = true;
                            report.log.push_back(zip_name + ": extracting " + pl.basename + " failed");
                        }
                    }
                }
            }
        }
        if (resdesc_extract_failed) {
            // Never swap in a partial resdesc layout: the previous
            // conversion (if any) stays intact and the next launch
            // retries from the unchanged zip.
            report.log.push_back(zip_name + ": resdesc extraction failed, skipped");
            continue;
        }

        if (files_map.empty() && resdesc_copied == 0) {
            write_text_file(failed_path, stamp);
            report.log.push_back(zip_name + ": no payload matched any game archive entry, skipped");
            continue;
        }

        std::string manifest = "{\n";
        manifest += "    \"id\": \"" + json_escape(id) + "\",\n";
        manifest += "    \"name\": \"" + json_escape(stem) + "\",\n";
        manifest += "    \"version\": \"1.0.0\",\n";
        manifest +=
            "    \"description\": \"Auto-imported from " + json_escape(zip_name) +
            " by TTMod: loose payloads swapped into rebuilt archives generated locally " + "from your game files." +
            (resdesc_copied > 0
                 ? " Resource-set files in resdesc/ install into archives/ at launch (managed; removed when disabled)."
                 : "") +
            " Restart the game to load it. The source mod's terms " +
            "apply - do not redistribute this conversion.\",\n";
        manifest += "    \"api\": 1,\n";
        manifest += "    \"games\": [\"minecraft-story-mode:s1\"],\n";
        manifest += "    \"files\": {";
        bool first = true;
        for (auto& [arc_name, rel] : files_map) {
            manifest += first ? "\n        " : ",\n        ";
            first = false;
            manifest += "\"archives/" + json_escape(arc_name) + "\": \"" + json_escape(rel) + "\"";
        }
        manifest += "\n    }\n}\n";
        if (!write_text_file(staging / "manifest.json", manifest) ||
            !write_text_file(staging / ".ttmod-imported", stamp)) {
            report.log.push_back(zip_name + ": writing converted mod failed, skipped");
            continue;
        }

        // Swap staging into place (dot-dir until rename: discovery skips it).
        fs::path old_dir = work_root / (id + ".old");
        fs::remove_all(old_dir, ec);
        bool had_old = fs::exists(dest_dir, ec);
        if (had_old) fs::rename(dest_dir, old_dir, ec);
        ec.clear();
        fs::rename(staging, dest_dir, ec);
        if (ec || !fs::exists(dest_dir, ec)) {
            report.log.push_back(zip_name + ": installing converted mod failed");
            if (had_old && !fs::exists(dest_dir, ec)) fs::rename(old_dir, dest_dir, ec);
            continue;
        }
        // staging moved: disarm its cleanup (path no longer exists: no-op anyway)
        fs::remove_all(old_dir, ec);
        cleanup.staging.clear();
        report.converted.push_back(id);
        std::string line =
            zip_name + ": auto-imported as mod '" + id + "' (" + std::to_string(files_map.size()) + " archive(s): ";
        for (size_t i = 0; i < rebuilt.size(); ++i) line += (i ? ", " : "") + rebuilt[i];
        if (resdesc_copied > 0)
            line += (rebuilt.empty() ? "" : ", ") + std::to_string(resdesc_copied) + " resdesc file(s)";
        if (loose_copied > 0)
            line +=
                (rebuilt.empty() && resdesc_copied == 0 ? "" : ", ") + std::to_string(loose_copied) + " data file(s)";
        line += ") - restart the game to load it";
        report.log.push_back(line);
        if (hit_payloads.size() < payloads.size()) {
            std::string missed;
            for (auto& [k, pl] : payloads)
                if (!hit_payloads.count(k)) missed += " " + pl.basename;
            report.log.push_back(zip_name + ": payloads with no matching game entry:" + missed);
        }
    }
    fs::remove(work_root, ec);
    return report;
}

} // namespace ttmod
