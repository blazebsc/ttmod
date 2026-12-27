#pragma once
// Game-script load hooks (Telltale-lua mods): a mod's game.lua registers
// callbacks under `TTMOD_SCRIPT_HOOKS["<lowercase basename>.lua"]`, e.g.
//   TTMOD_SCRIPT_HOOKS = TTMOD_SCRIPT_HOOKS or {}
//   local l = TTMOD_SCRIPT_HOOKS["menu_main.lua"] or {}
//   l[#l + 1] = function() ... end
//   TTMOD_SCRIPT_HOOKS["menu_main.lua"] = l
// The loader dispatches after a matching ScriptManager::LoadResource returns
// on that Lua state (script's globals now exist), using the bridge's
// balanced-stack pcall wrapper. Keys are case-sensitive lowercase basenames;
// callbacks run in numeric order on the game thread. Hook errors are logged
// (`lua: script-hook chunk ... err=...`); if the state lacks `pcall`, one
// failing callback aborts the rest for that script on that state.
#include <string>
#include <string_view>

namespace ttmod {

// Lowercase basename + ".lua" for a game script path ("h:\\...\\Menu_Main.lua"
// -> "menu_main.lua"). Empty when the path is not a .lua script or its
// basename contains anything outside [a-z0-9_.-] (so it can be embedded in
// the dispatch literal without escaping).
std::string script_hook_key(std::string_view path);

// Lua dispatcher chunk for a validated key; empty for an invalid key.
std::string script_hook_dispatch_chunk(std::string_view key);

} // namespace ttmod
