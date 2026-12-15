// TTARCH2 header probe + inner-archive reader. See ttarch.hpp.
#include "ttmod/ttarch.hpp"
#include "ttmod/file_io.hpp"
#include "miniz.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

namespace ttmod {

Result<Ttarch2Header> inspect_ttarch2(const std::string& path) {
    Ttarch2Header h;
    auto fail = [&](const std::string& msg, const char* cat) {
        return Result<Ttarch2Header>::fail(Error{"inspect-ttarch2", path, cat, msg});
    };
    FILE* f = ttmod::file_io::open_read(path);
    if (!f) {
        return fail("cannot open", errcat::kIO);
    }
    uint8_t buf[64] = {};
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    // file_size via second open (keep it simple/portable)
    f = ttmod::file_io::open_read(path);
    if (f) {
        fseek(f, 0, SEEK_END);
        h.file_size = (uint64_t)ftell(f);
        fclose(f);
    }
    if (n < 64) {
        return fail("too small for header", errcat::kRange);
    }
    if (memcmp(buf, "ZCTT", 4) != 0) {
        return fail("bad magic (not TTARCH2)", errcat::kSyntax);
    }
    memcpy(h.magic, buf, 4);
    for (int i = 0; i < 4; ++i) h.w[i] = (uint16_t)(buf[4 + i * 2] | (buf[5 + i * 2] << 8));
    for (int i = 0; i < 3; ++i) {
        uint64_t v = 0;
        for (int b = 0; b < 8; ++b) v |= (uint64_t)buf[12 + i * 8 + b] << (b * 8);
        h.q[i] = v;
    }
    memcpy(h.tag, buf + 36, 16);
    // u64 interpretation requires the high halves zero (observed); else Unknown.
    return Result<Ttarch2Header>::ok(std::move(h));
}

} // namespace ttmod

namespace ttmod {

// ------------------------------------------------------------ inner reader
namespace {

uint16_t rd16(const char* p) {
    return (uint16_t)((uint8_t)p[0] | ((uint16_t)(uint8_t)p[1] << 8));
}
uint32_t rd32(const char* p) {
    return (uint32_t)(uint8_t)p[0] | ((uint32_t)(uint8_t)p[1] << 8) | ((uint32_t)(uint8_t)p[2] << 16) |
           ((uint32_t)(uint8_t)p[3] << 24);
}
uint64_t rd64(const char* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v |= (uint64_t)(uint8_t)p[i] << (8 * i);
    return v;
}

constexpr uint32_t kMaxWindow = 16u << 20;
constexpr uint32_t kMaxChunks = 1000000;
constexpr uint64_t kMaxHeaderBytes = 128ull << 20;
constexpr uint64_t kMaxCount = 1000000;

struct Reader {
    FILE* f = nullptr;
    bool stored = false;
    uint32_t window = 0;
    std::vector<uint64_t> offsets; // TTCZ: chunks+1 absolute offsets
    uint64_t inner_length = 0;
    int cache_idx = -1;
    std::vector<char> cache;

    ~Reader() {
        if (f) fclose(f);
    }
    Reader(const Reader&) = delete;
    Reader& operator=(const Reader&) = delete;
    Reader() = default;

    bool read_at_file(uint64_t pos, char* dst, size_t n) {
        if (fseek(f, (long)pos, SEEK_SET) != 0) return false;
        return n == 0 || fread(dst, 1, n, f) == n;
    }
    // Decode chunk i into cache (TTCZ); returns decoded length or -1.
    long chunk(int i) {
        if (i == cache_idx) return (long)cache.size();
        uint64_t begin = offsets[(size_t)i], end = offsets[(size_t)i + 1];
        size_t csize = (size_t)(end - begin);
        std::vector<char> raw(csize);
        if (!read_at_file(begin, raw.data(), csize)) return -1;
        cache_idx = i;
        if (csize == window) { // stored raw (writer convention)
            cache = std::move(raw);
            return (long)cache.size();
        }
        cache.assign(window, 0);
        size_t r = tinfl_decompress_mem_to_mem(cache.data(), window, raw.data(), csize, 0);
        if (r == TINFL_DECOMPRESS_MEM_TO_MEM_FAILED) return -1;
        cache.resize(r);
        return (long)r;
    }
    bool read_inner(uint64_t pos, char* dst, size_t n) {
        if (pos + n > inner_length) return false;
        if (stored) return read_at_file(12 + pos, dst, n);
        while (n > 0) {
            int i = (int)(pos / window);
            size_t within = (size_t)(pos % window);
            if (chunk(i) < 0) return false;
            size_t take = std::min(n, cache.size() - within);
            if (take == 0) return false;
            memcpy(dst, cache.data() + within, take);
            dst += take;
            pos += take;
            n -= take;
        }
        return true;
    }
};

Result<Reader*> open_reader(const std::string& path) {
    auto fail = [&](const std::string& msg, const char* cat) {
        return Result<Reader*>::fail(Error{"ttarch-read", path, cat, msg});
    };
    Reader* r = new Reader();
    r->f = ttmod::file_io::open_read(path);
    if (!r->f) {
        delete r;
        return Result<Reader*>::fail(Error{"ttarch-read", path, errcat::kIO, "cannot open"});
    }
    char magic[4] = {};
    bool ok = fread(magic, 1, 4, r->f) == 4;
    fseek(r->f, 0, SEEK_END);
    long fsize = ftell(r->f);
    if (fsize < 0) ok = false;
    if (ok && memcmp(magic, "NCTT", 4) == 0) {
        r->stored = true;
        r->inner_length = (uint64_t)fsize - 12;
    } else if (ok && memcmp(magic, "ZCTT", 4) == 0) {
        char hdr[8] = {};
        ok = r->read_at_file(4, hdr, 8);
        r->window = rd32(hdr);
        uint32_t chunks = rd32(hdr + 4);
        if (chunks == 0 || chunks > kMaxChunks || r->window == 0 || r->window > kMaxWindow) ok = false;
        std::vector<char> table;
        if (ok) {
            table.assign(8ull * (chunks + 1), 0);
            ok = r->read_at_file(12, table.data(), table.size());
        }
        if (ok) {
            for (uint32_t i = 0; i <= chunks; ++i) r->offsets.push_back(rd64(table.data() + 8ull * i));
            for (uint32_t i = 0; i < chunks && ok; ++i)
                ok = r->offsets[i + 1] >= r->offsets[i] && r->offsets[i + 1] <= (uint64_t)fsize;
        }
        if (ok) {
            long last = r->chunk((int)chunks - 1);
            ok = last >= 0;
            if (ok) r->inner_length = (uint64_t)r->window * (chunks - 1) + (uint64_t)last;
        }
    } else if (ok) {
        delete r;
        return fail("unsupported container (only TTCZ/TTCN)",
                    errcat::kSyntax);
    }
    if (!ok) {
        delete r;
        return fail("malformed container header", errcat::kSyntax);
    }
    return Result<Reader*>::ok(r);
}

} // namespace

Result<TtarchInfo> ttarch_inspect(const std::string& path) {
    auto fail = [&](const std::string& msg, const char* cat) {
        return Result<TtarchInfo>::fail(Error{"ttarch-inspect", path, cat, msg});
    };
    auto opened = open_reader(path);
    if (!opened.ok()) return Result<TtarchInfo>::fail(opened.error());
    Reader* r = opened.value();
    struct Guard {
        Reader* r;
        ~Guard() { delete r; }
    } guard{r};

    if (r->inner_length < 12) return fail("inner payload too small", errcat::kRange);
    char head[16] = {};
    if (!r->read_inner(0, head, 12)) return fail("cannot read inner header", errcat::kIO);
    uint32_t magic = rd32(head);
    TtarchInfo info;
    info.stored = r->stored;
    size_t rows_start = 12;
    if (magic == 0x54544134) {
        info.version = 4;
    } else if (magic == 0x54544133) {
        info.version = 3;
        rows_start = 16;
        if (!r->read_inner(12, head + 12, 4)) return fail("cannot read inner header", errcat::kIO);
    } else {
        return fail("bad inner archive magic (want TTA4/TTA3)", errcat::kSyntax);
    }
    info.names_size = rd32(head + (info.version == 3 ? 8 : 4));
    uint32_t count = rd32(head + (info.version == 3 ? 12 : 8));
    if (count > kMaxCount) return fail("implausible entry count", errcat::kRange);
    uint64_t header_bytes = rows_start + 28ull * count + info.names_size;
    if (header_bytes > kMaxHeaderBytes || header_bytes > r->inner_length)
        return fail("inner header out of bounds", errcat::kRange);
    info.data_start = header_bytes;

    std::vector<char> hdr((size_t)header_bytes);
    if (!r->read_inner(0, hdr.data(), hdr.size())) return fail("cannot read inner header", errcat::kIO);
    const char* names = hdr.data() + rows_start + 28ull * count;
    info.entries.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        const char* row = hdr.data() + rows_start + 28ull * i;
        TtarchEntryInfo e;
        e.offset = rd64(row + 8);
        e.size = rd32(row + 16);
        size_t no = (size_t)rd16(row + 24) * 0x10000 + rd16(row + 26);
        if (no >= info.names_size) return fail("entry name offset out of bounds", errcat::kRange);
        const char* end = (const char*)memchr(names + no, '\0', info.names_size - no);
        if (!end) return fail("entry name not terminated", errcat::kSyntax);
        e.name.assign(names + no, (size_t)(end - (names + no)));
        info.entries.push_back(std::move(e));
    }
    info.inner_length = r->inner_length;
    return Result<TtarchInfo>::ok(std::move(info));
}

Result<std::vector<char>> ttarch_read_inner(const std::string& path, uint64_t offset, uint64_t size) {
    auto fail = [&](const std::string& msg, const char* cat) {
        return Result<std::vector<char>>::fail(Error{"ttarch-read-inner", path, cat, msg});
    };
    if (size > (512ull << 20)) return fail("slice too large", errcat::kRange);
    auto opened = open_reader(path);
    if (!opened.ok()) return Result<std::vector<char>>::fail(opened.error());
    Reader* r = opened.value();
    struct Guard {
        Reader* r;
        ~Guard() { delete r; }
    } guard{r};
    std::vector<char> out((size_t)size);
    if (!r->read_inner(offset, out.data(), out.size())) return fail("read past end of inner payload", errcat::kRange);
    return Result<std::vector<char>>::ok(std::move(out));
}

Result<std::vector<char>> ttarch_read_entry(const std::string& path, const std::string& name) {
    auto info = ttarch_inspect(path);
    if (!info.ok()) return Result<std::vector<char>>::fail(info.error());
    std::string want = name;
    for (char& c : want) c = (char)tolower((unsigned char)c);
    for (auto& e : info.value().entries) {
        std::string have = e.name;
        for (char& c : have) c = (char)tolower((unsigned char)c);
        if (have == want) return ttarch_read_inner(path, info.value().data_start + e.offset, e.size);
    }
    return Result<std::vector<char>>::fail(Error{"ttarch-read-entry", path, errcat::kMissing, "entry not found"});
}

} // namespace ttmod

// hola el George Harris Sr: Hi