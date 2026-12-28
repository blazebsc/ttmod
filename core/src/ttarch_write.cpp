// TTARCH2 replacement writer. See ttarch_write.hpp. Extracted verbatim from
// foreign_import.cpp so the importer and the CLI share one splice
// implementation (retail conventions, verified in-game).
#include "ttmod/ttarch_write.hpp"
#include "ttmod/file_io.hpp"
#include "miniz.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

namespace ttmod {
namespace {

namespace fs = std::filesystem;
constexpr uint32_t kWindow = 0x10000;
constexpr size_t kCopySlice = 1u << 20;

std::string lower_of(const std::string& s) {
    std::string o = s;
    for (char& c : o) c = (char)tolower((unsigned char)c);
    return o;
}

void wr32(char* p, uint32_t v) {
    for (int i = 0; i < 4; ++i) p[i] = (char)(v >> (8 * i));
}
void wr64(char* p, uint64_t v) {
    for (int i = 0; i < 8; ++i) p[i] = (char)(v >> (8 * i));
}

// Streaming container writer mirroring the retail/Python conventions:
// TTCZ: 64 KiB windows, raw-deflate, a window stored raw when its deflate
// output would not shrink it, final window zero-padded to a full window.
// TTCN: stored verbatim. Offset table patched at finish.
struct Writer {
    FILE* f = nullptr;
    bool stored = false;
    uint32_t chunks = 0;
    std::vector<char> win;
    size_t win_len = 0;
    std::vector<uint64_t> offsets;
    uint64_t written = 0;
    bool ok = true;

    ~Writer() {
        if (f) fclose(f);
    }
    Writer(const Writer&) = delete;
    Writer& operator=(const Writer&) = delete;
    Writer() = default;

    bool begin(const fs::path& path, bool stored_, uint64_t inner_length) {
        stored = stored_;
        FILE* out = fopen(path.string().c_str(), "wb");
        if (!out) return false;
        f = out;
        auto w = [&](const char* p, size_t n) {
            if (ok && n && fwrite(p, 1, n, f) != n) ok = false;
        };
        if (stored) {
            char hdr[12] = {'N', 'C', 'T', 'T'};
            wr64(hdr + 4, inner_length);
            w(hdr, 12);
        } else {
            chunks = (uint32_t)std::max<uint64_t>(1, (inner_length + kWindow - 1) / kWindow);
            char hdr[12] = {'Z', 'C', 'T', 'T'};
            wr32(hdr + 4, kWindow);
            wr32(hdr + 8, chunks);
            w(hdr, 12);
            std::vector<char> zeros(8ull * (chunks + 1), 0);
            w(zeros.data(), zeros.size());
            uint64_t first = 12 + 8ull * (chunks + 1);
            offsets.push_back(first);
            written = first;
            win.assign(kWindow, 0);
        }
        return ok;
    }

    void flush_window() {
        if (win_len < kWindow) memset(win.data() + win_len, 0, kWindow - win_len);
        size_t bound = mz_compressBound(kWindow) + 64;
        std::vector<char> comp(bound);
        size_t clen = tdefl_compress_mem_to_mem(comp.data(), comp.size(), win.data(), kWindow, TDEFL_MAX_PROBES_MASK);
        const char* data = win.data();
        size_t n = kWindow;
        if (clen != 0 && clen < kWindow) {
            data = comp.data();
            n = clen;
        }
        if (ok && fwrite(data, 1, n, f) != n) ok = false;
        written += n;
        offsets.push_back(written);
        win_len = 0;
    }

    void write(const char* data, size_t n) {
        if (stored) {
            if (ok && n && fwrite(data, 1, n, f) != n) ok = false;
            return;
        }
        while (n > 0) {
            size_t take = std::min(n, (size_t)kWindow - win_len);
            memcpy(win.data() + win_len, data, take);
            win_len += take;
            data += take;
            n -= take;
            if (win_len == kWindow) flush_window();
        }
    }

    bool write_file_stream(FILE* src, uint64_t nbytes) {
        char buf[65536];
        while (nbytes > 0) {
            size_t take = (size_t)std::min<uint64_t>(nbytes, sizeof buf);
            if (fread(buf, 1, take, src) != take) return false;
            write(buf, take);
            nbytes -= take;
        }
        return ok;
    }

    bool finish() {
        if (!ok) return false;
        if (!stored) {
            if (win_len > 0) flush_window();
            if ((uint32_t)offsets.size() - 1 != chunks) return false;
            if (fseek(f, 12, SEEK_SET) != 0) return false;
            for (uint64_t off : offsets) {
                char b[8];
                wr64(b, off);
                if (fwrite(b, 1, 8, f) != 8) return false;
            }
        }
        return fclose(f) == 0 ? (f = nullptr, true) : false;
    }
};

bool copy_inner_slice(Writer& w, const std::string& src, uint64_t data_from, uint64_t n) {
    while (n > 0) {
        size_t take = (size_t)std::min<uint64_t>(n, kCopySlice);
        auto slice = ttarch_read_inner(src, data_from, take);
        if (!slice.ok()) return false;
        w.write(slice.value().data(), take);
        data_from += take;
        n -= take;
    }
    return w.ok;
}

} // namespace

bool ttarch_rotate_names(const std::string& src, const fs::path& dst, const TtarchInfo& info, size_t shift,
                         const std::string& prefix, const std::string& suffix) {
    const size_t n = info.entries.size();
    std::vector<size_t> ids;
    const std::string pf = lower_of(prefix), sf = lower_of(suffix);
    for (size_t i = 0; i < n; ++i) {
        const std::string k = lower_of(info.entries[i].name);
        if (k.rfind(pf, 0) != 0) continue;
        if (k.size() < sf.size() || k.compare(k.size() - sf.size(), sf.size(), sf) != 0) continue;
        ids.push_back(i);
    }
    if (ids.size() < 2) return false;
    shift %= ids.size();
    if (shift == 0) return false;
    auto innerr = ttarch_read_inner(src, 0, info.inner_length);
    if (!innerr.ok()) return false;
    std::vector<char> inner = std::move(innerr).value();
    const size_t rows_start = info.version == 3 ? 16 : 12;
    if (rows_start + 28 * n > info.data_start || info.data_start > inner.size()) return false;
    std::vector<char> names_fields(ids.size() * 4);
    for (size_t k = 0; k < ids.size(); ++k)
        memcpy(names_fields.data() + 4 * k, inner.data() + rows_start + 28 * ids[k] + 24, 4);
    for (size_t k = 0; k < ids.size(); ++k) {
        const size_t from = (k + shift) % ids.size();
        memcpy(inner.data() + rows_start + 28 * ids[k] + 24, names_fields.data() + 4 * from, 4);
    }
    const bool out_stored = info.stored || info.inner_length > (16u << 20);
    Writer w;
    if (!w.begin(dst, out_stored, info.inner_length)) return false;
    w.write(inner.data(), inner.size());
    return w.finish();
}

bool ttarch_swap_entries(const std::string& src, const fs::path& dst, const TtarchInfo& info, const std::string& name_a,
                         const std::string& name_b) {
    const std::string a = lower_of(name_a), b = lower_of(name_b);
    const size_t n = info.entries.size();
    size_t ia = n, ib = n;
    for (size_t i = 0; i < n; ++i) {
        const std::string k = lower_of(info.entries[i].name);
        if (k == a) ia = i;
        if (k == b) ib = i;
    }
    if (ia == n || ib == n || ia == ib) return false;
    auto innerr = ttarch_read_inner(src, 0, info.inner_length);
    if (!innerr.ok()) return false;
    std::vector<char> inner = std::move(innerr).value();
    if (info.data_start > inner.size()) return false;
    const char* data = inner.data() + info.data_start;
    std::vector<char> pa(data + info.entries[ia].offset, data + info.entries[ia].offset + info.entries[ia].size);
    std::vector<char> pb(data + info.entries[ib].offset, data + info.entries[ib].offset + info.entries[ib].size);

    const size_t rows_start = info.version == 3 ? 16 : 12;
    if (rows_start + 28 * n > info.data_start) return false;

    std::vector<size_t> order(n);
    for (size_t i = 0; i < n; ++i) order[i] = i;
    std::sort(order.begin(), order.end(),
              [&](size_t x, size_t y) { return info.entries[x].offset < info.entries[y].offset; });
    std::vector<uint64_t> new_off(n, 0);
    uint64_t cursor = 0, prev_end = 0;
    for (size_t idx : order) {
        const auto& e = info.entries[idx];
        cursor += e.offset - prev_end;
        new_off[idx] = cursor;
        cursor += idx == ia ? pb.size() : idx == ib ? pa.size() : e.size;
        prev_end = e.offset + e.size;
    }
    uint64_t data_len = info.inner_length - info.data_start;
    uint64_t tail_gap = data_len > prev_end ? data_len - prev_end : 0;
    uint64_t new_inner_length = info.data_start + cursor + tail_gap;

    for (size_t i = 0; i < n; ++i) {
        char* row = inner.data() + rows_start + 28 * i;
        for (int k = 0; k < 8; ++k) row[8 + k] = (char)(new_off[i] >> (8 * k));
        uint64_t sz = i == ia ? pb.size() : i == ib ? pa.size() : info.entries[i].size;
        for (int k = 0; k < 4; ++k) row[16 + k] = (char)(sz >> (8 * k));
    }

    // Large TTCZ archives: write the rebuilt container stored (TTCN) so the
    // swap is a fast copy instead of recompressing every window (the game
    // accepts all containers our reader accepts; speed matters for plugin init).
    const bool out_stored = info.stored || info.inner_length > (16u << 20);
    Writer w;
    if (!w.begin(dst, out_stored, new_inner_length)) return false;
    w.write(inner.data(), info.data_start);
    uint64_t orig_cursor = 0;
    auto write_gap = [&](uint64_t from, uint64_t len) {
        if (len == 0) return;
        w.write(data + from, (size_t)len);
    };
    for (size_t idx : order) {
        const auto& e = info.entries[idx];
        if (e.offset > orig_cursor) write_gap(orig_cursor, e.offset - orig_cursor);
        if (idx == ia) {
            w.write(pb.data(), pb.size());
        } else if (idx == ib) {
            w.write(pa.data(), pa.size());
        } else if (e.size > 0) {
            write_gap(e.offset, e.size);
        }
        orig_cursor = e.offset + e.size;
    }
    if (tail_gap > 0) write_gap(orig_cursor, tail_gap);
    return w.finish();
}

bool ttarch_replace_entries(const std::string& src, const fs::path& dst, const TtarchInfo& info,
                            const std::map<std::string, std::pair<fs::path, uint64_t>>& payload_files) {
    // Preload distinct replacement files once (many rows may share one).
    std::map<std::string, std::vector<char>> payload_bytes;
    for (auto& [key, path_sz] : payload_files) {
        FILE* f = file_io::open_read(path_sz.first.string());
        if (!f) return false;
        std::vector<char> buf;
        char block[65536];
        size_t n;
        uint64_t total = 0;
        while ((n = std::fread(block, 1, sizeof block, f)) > 0) {
            buf.insert(buf.end(), block, block + n);
            total += n;
            if (total > (uint64_t)path_sz.second) {
                std::fclose(f);
                return false;
            }
        }
        std::fclose(f);
        if (buf.size() != path_sz.second) return false;
        payload_bytes[lower_of(key)] = std::move(buf);
    }

    auto innerr = ttarch_read_inner(src, 0, info.inner_length);
    if (!innerr.ok()) return false;
    std::vector<char> inner = std::move(innerr).value();
    size_t rows_start = info.version == 3 ? 16 : 12;
    const size_t n = info.entries.size();
    if (rows_start + 28 * n > info.data_start || info.data_start > inner.size()) return false;
    const char* data = inner.data() + info.data_start;

    std::vector<size_t> order(n);
    for (size_t i = 0; i < n; ++i) order[i] = i;
    std::sort(order.begin(), order.end(),
              [&](size_t a, size_t b) { return info.entries[a].offset < info.entries[b].offset; });

    std::vector<uint64_t> new_off(n, 0);
    uint64_t cursor = 0;
    uint64_t prev_end = 0;
    for (size_t idx : order) {
        const auto& e = info.entries[idx];
        cursor += e.offset - prev_end;
        new_off[idx] = cursor;
        auto it = payload_bytes.find(lower_of(e.name));
        cursor += it != payload_bytes.end() ? it->second.size() : e.size;
        prev_end = e.offset + e.size;
    }
    uint64_t data_len = info.inner_length - info.data_start;
    uint64_t tail_gap = data_len > prev_end ? data_len - prev_end : 0;
    uint64_t new_inner_length = info.data_start + cursor + tail_gap;

    for (size_t i = 0; i < n; ++i) {
        char* row = inner.data() + rows_start + 28 * i;
        for (int b = 0; b < 8; ++b) row[8 + b] = (char)(new_off[i] >> (8 * b));
        auto it = payload_bytes.find(lower_of(info.entries[i].name));
        uint64_t sz = it != payload_bytes.end() ? it->second.size() : info.entries[i].size;
        for (int b = 0; b < 4; ++b) row[16 + b] = (char)(sz >> (8 * b));
    }

    const bool out_stored = info.stored || info.inner_length > (16u << 20);
    Writer w;
    if (!w.begin(dst, out_stored, new_inner_length)) return false;
    w.write(inner.data(), info.data_start);
    uint64_t orig_cursor = 0;
    auto write_gap = [&](uint64_t from, uint64_t len) {
        if (len) w.write(data + from, (size_t)len);
    };
    for (size_t idx : order) {
        const auto& e = info.entries[idx];
        if (e.offset > orig_cursor) write_gap(orig_cursor, e.offset - orig_cursor);
        auto it = payload_bytes.find(lower_of(e.name));
        if (it != payload_bytes.end()) {
            w.write(it->second.data(), it->second.size());
        } else if (e.size > 0) {
            write_gap(e.offset, e.size);
        }
        orig_cursor = e.offset + e.size;
    }
    if (tail_gap > 0) write_gap(orig_cursor, tail_gap);
    return w.finish();
}

} // namespace ttmod
