// Live script runtime services (Windows): script events, timers, hotkeys and
// a shared game-value store. A single pump thread owns all calls into the
// script VMs after entrypoints finish (VMs are not thread-safe).
#pragma once
#ifdef _WIN32
#include <string>

#include "ttmod/script_api.hpp"

namespace ttmod_win {

// Start the pump thread (after TTMod Lua/Luau entrypoints have finished).
void script_runtime_start(const char* log_path);
// Queue a `script_loaded` event (called from the game's LoadResource hook).
void script_runtime_notify_script_loaded(const std::string& basename);

// Register a callback. Returns token > 0, or 0 on error. Events supported:
// "script_loaded" (cb receives the lowercase script basename as arg 0).
int script_runtime_events_on(const std::string& event, ttmod::ScriptVm* vm, ttmod::CallbackRef cb);
// Schedule a callback after `seconds`; repeat=true reschedules every period.
int script_runtime_timer(double seconds, bool repeat, ttmod::ScriptVm* vm, ttmod::CallbackRef cb);
// Poll a key (Win32 VK name: "f6", "ctrl", "a", "space", ...); callback fires
// on key-down transitions while the script runtime pump is alive.
int script_runtime_input_bind(const std::string& key, ttmod::ScriptVm* vm, ttmod::CallbackRef cb);
// Cancel any subscription by token (event, timer, or input). False if unknown.
bool script_runtime_cancel(int token);

// Shared key-value store readable/writable from TTMod Lua/Luau and game Lua
// hooks (ttmod_kv_get/ttmod_kv_set): gameplay values crossed between runtimes.
bool script_runtime_game_set(const std::string& key, const std::string& value);
bool script_runtime_game_get(const std::string& key, std::string* out);

} // namespace ttmod_win
#endif
