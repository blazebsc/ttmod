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
bool ttarch_replace_entries(const std::string& src, const std::filesystem::path& dst, const TtarchInfo& info,
                            const std::map<std::string, std::pair<std::filesystem::path, uint64_t>>& payload_files);

} // namespace ttmod
