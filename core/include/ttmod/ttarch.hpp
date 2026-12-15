#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "ttmod/result.hpp"

namespace ttmod {

// TTARCH2 header probe (M12). Reads the fixed header, checks magic, exposes
// raw fields WITHOUT claiming semantics (field meanings are Unknown — the
// archive payload format is future work; TelltaleToolKit/TTG-Tools are the
// references). Observed on MCSM1 (MCSM_pc_Boot_data.ttarch2):
//   magic "ZCTT", u16[4]={0,1,3,0}, u64-ish {44,1171,12530}, 16-byte tag.
struct Ttarch2Header {
    char magic[4] = {};
    uint16_t w[4] = {};
    uint64_t q[3] = {};
    uint8_t tag[16] = {};
    uint64_t file_size = 0;
};

Result<Ttarch2Header> inspect_ttarch2(const std::string& path);

// TTARCH2 inner-archive reader (MCSM1 retail containers): TTCZ (raw-deflate
// chunks, stored-raw when a chunk's compressed size equals the window) and
// TTCN (stored) containers wrapping a TTA4 (or TTA3) inner archive. TTCE
// (encrypted) containers and Oodle are rejected - no retail MCSM1 PC
// archive uses them. Entry names/offsets come from the TTA4 row table;
// offsets are relative to data_start. All reads are bounded (header and
// chunk sizes sanity-capped) - archives are untrusted input.
struct TtarchEntryInfo {
    std::string name;
    uint64_t offset = 0;
    uint32_t size = 0;
};

struct TtarchInfo {
    std::vector<TtarchEntryInfo> entries;
    uint64_t data_start = 0; // inner offset where entry data begins
    uint64_t inner_length = 0;
    uint32_t names_size = 0;
    int version = 0; // inner 3 or 4
    bool stored = false; // TTCN container
};

Result<TtarchInfo> ttarch_inspect(const std::string& path);
// Read a decoded-inner slice [offset, offset+size). Chunk-at-a-time; the
// result is materialized, so callers slice big ranges themselves.
Result<std::vector<char>> ttarch_read_inner(const std::string& path, uint64_t offset, uint64_t size);
// One entry by name (case-insensitive, first match).
Result<std::vector<char>> ttarch_read_entry(const std::string& path, const std::string& name);

} // namespace ttmod
