// Mod index. Takes the discovery-built mod list (shared with the plugin
// loader) and builds the ttmod::Resolver used by the CreateFileW hook.
#pragma once
#ifdef _WIN32
#include <string>
#include <vector>
#include "modscan.hpp"
#include "ttmod/discovery.hpp"
#include "ttmod/manifest.hpp"
#include "ttmod/mod_lifecycle.hpp"
#include "ttmod/modplan.hpp"
#include "ttmod/plugin_api.h"
#include "ttmod/runtime_owner.hpp"
namespace ttmod_win {
// Builds the process-wide resolver. Safe to call once at init.
void mods_init(const std::vector<ScannedMod>& all, const char* game_root, const char* log_path,
               ttmod::RuntimeOwner* owner);
// Menu store: enabled entries + disabled ones (from discovery) + the plan's
// blocked reasons + script run statuses (PR 29/33: the menu shows WHY).
// Powers ABI v4.
void mods_store_menu(const std::vector<ScannedMod>& enabled, const std::vector<ttmod::Discovered>& disabled,
                     const ttmod::ModPlan& plan, const std::vector<ttmod::ModRunStatus>& scripts);
int mods_menu_count();
int mods_menu_info(int index, ttmod_modinfo* out);
// Full manifest for snapshot assembly (internal menu bridge only, never ABI).
bool mods_menu_manifest(int index, ttmod::ModManifest* out);
// Load problem for snapshot assembly (PR 29; internal, never ABI).
// Returns false for a bad index (out untouched); otherwise writes the
// problem, which is empty when loadable.
bool mods_menu_problem(int index, std::string* out);
bool mods_menu_recommend(int index, std::string* out);
// Background update check result (framework.cpp): newer version seen,
// "" when none/current/unknown. Display-only.
void mods_set_update_available(const std::string& version);
std::string mods_update_available();
// Script failure one-liner for snapshot assembly (PR 33; internal).
// Same contract; plan problems win at merge time in the bridge.
bool mods_menu_script_warning(int index, std::string* out);
// Attach runner failure lines to already-stored entries (review
// 2026-10-16: the store is built BEFORE scripts run so ttmod.mods.list()
// sees the plan; statuses fill in after without re-storing).
void mods_store_script_warnings(const std::vector<ttmod::ModRunStatus>& scripts);
// Hot-path lookup: requested = original CreateFileW path (wide).
// Returns true + out_path (wide, caller-sized MAX_PATH buffer) on override.
bool mods_resolve(const wchar_t* requested, wchar_t* out_path);
// Narrow core used by the event path: resolve + diagnostics without conversion.
bool mods_try(const wchar_t* requested, std::string& out_requested, std::string& out_replacement,
              std::string& out_winner);
} // namespace ttmod_win
#endif