#pragma once
// TTARCH2 replacement writer (content-authoring): rebuild one archive with
// entry payloads swapped in. Used by the foreign importer and by
// `ttmod archive replace`. No game files are read past the source archive;
// output is written to an explicit destination path.
#include <filesystem>
#include <map>
#include <string>

#include "ttmod/ttarch.hpp"

namespace ttmod {

// payload_files maps a lowercase entry name to an extracted temp file path
// and its byte size. Every other entry (and all gaps/tail bytes) is copied
// verbatim. Returns false on error; callers remove partial output.
// Swap the payloads of two entries (names matched case-insensitively). The
// entry names stay in place; row offsets/sizes are recomputed so all other
// entries, gaps and tail bytes copy verbatim. False on missing/equal names.
bool ttarch_swap_entries(const std::string& src, const std::filesystem::path& dst, const TtarchInfo& info,
                         const std::string& name_a, const std::string& name_b);

// Rotate entry name pointers among rows (payloads stay at their offsets):
// each row receives the name of row (i + shift) % n, so game lookups by name
// resolve to a different payload without moving any bytes. Writer rebuilds
// the container. False on empty/zero shift or read error.
bool ttarch_rotate_names(const std::string& src, const std::filesystem::path& dst, const TtarchInfo& info, size_t shift,
                         const std::string& prefix = "", const std::string& suffix = "");

bool ttarch_replace_entries(const std::string& src, const std::filesystem::path& dst, const TtarchInfo& info,
                            const std::map<std::string, std::pair<std::filesystem::path, uint64_t>>& payload_files);

} // namespace ttmod
