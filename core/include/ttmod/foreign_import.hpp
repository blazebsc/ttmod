#pragma once
#include <string>
#include <vector>

namespace ttmod {

// Auto-import of foreign loose-file mods (GameBanana/Nexus style): a .zip
// dropped into mods/ that is NOT a TTMod package (no root manifest.json)
// but carries loose game payloads (.ttarch2/.d3dtx/.d3dmesh/.skl/.prop)
// is converted on launch into a regular unpacked TTMod mod:
//   mods/<id>/manifest.json + files/archives/<rebuilt game archives>
// rebuilt from the player's own archives with the payloads swapped in
// by entry name (case-insensitive). Runs on a background thread at
// startup; the converted mod loads from the NEXT launch (discovery for
// this launch already ran). Idempotent: a stamp file records the source
// zip's size/mtime, so unchanged zips are skipped and a replaced zip is
// reconverted. Script payloads (.lua) and PNG (uMod) packs are NOT
// auto-imported - those stay manual (tools/loose_to_ttmod.py,
// umod_to_ttmod.py in mcsm-mods). Output archives are built from the
// player's game files; source-mod redistribution terms still apply.
struct ForeignImportReport {
    std::vector<std::string> log;       // human lines for ttmod.log
    std::vector<std::string> converted; // mod ids created or replaced
};

ForeignImportReport import_foreign_mods(const std::string& mods_dir, const std::string& archives_dir);

} // namespace ttmod
