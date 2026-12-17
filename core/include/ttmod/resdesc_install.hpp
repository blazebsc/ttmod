#pragma once
#include <string>
#include <vector>

namespace ttmod {

// Managed install of resource-set (resdesc) mods.
//
// BoundBreaker/Cutscene-Editor-style PC mods ship a loose
// `_resdesc_50_*.lua` plus custom `.ttarch2` archives that the engine
// only registers when the files sit loose in the game's `archives/`
// folder (probed 2026-12-16: engine require() never reaches loose
// serving for new scripts, so files{} overrides cannot express
// these). Convention: a mod folder may carry a `resdesc/` directory
// holding `_resdesc_50_*.lua` descriptions and their `.ttarch2`
// archives; at startup the framework syncs enabled mods' resdesc/
// files into `<game>/archives/`, tracked in a state file so managed
// files are removed again when the mod is disabled/deleted (or safe
// mode is on). User files with the same name but different content
// are never overwritten or deleted (hash-conflict: logged, skipped).
// Effect lands on the same launch when the copy wins the boot race,
// otherwise the next (documented; same semantics as foreign
// auto-import). The foreign importer writes this layout for
// GameBanana/Nexus resdesc packages.

struct ResdescSourceMod {
    std::string id;
    std::string dir; // effective mod dir (unpacked or cache)
};

struct ResdescReport {
    std::vector<std::string> log;
    std::vector<std::string> installed; // filenames newly installed/adopted
    std::vector<std::string> removed;   // filenames removed as stale
};

// enabled_mods: plan load order (first claimant wins filename
// collisions). archives_dir: <game>/archives. state_path:
// <game>/ttmod/resdesc-installed.txt (created on demand).
ResdescReport sync_resdesc_installs(const std::vector<ResdescSourceMod>& enabled_mods, const std::string& archives_dir,
                                    const std::string& state_path);

} // namespace ttmod
