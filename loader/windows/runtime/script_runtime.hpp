// Live script runtime services (Windows): script events, timers, hotkeys,
// UI menu rows and a shared game-value store. A single pump thread owns all
// calls into the script VMs after entrypoints finish (VMs are not
// thread-safe).
#pragma once
#ifdef _WIN32
#include <string>
#include <utility>
#include <vector>

#include "ttmod/script_api.hpp"

namespace ttmod_win {

// Start the pump thread (after TTMod Lua/Luau entrypoints have finished).
void script_runtime_start(const char* log_path);
// Queue any named event; delivered to `ttmod.events.on(name, fn)` subscribers
// on the pump thread with `arg` as the callback's first argument.
void script_runtime_notify_event(const std::string& event, const std::string& arg);
// Convenience for the LoadResource hook (`script_loaded` + basename).
void script_runtime_notify_script_loaded(const std::string& basename);

// Register an event callback. Any non-empty event name accepted. Returns
// token > 0, or 0 on error.
int script_runtime_events_on(const std::string& event, ttmod::ScriptVm* vm, ttmod::CallbackRef cb);
// Schedule a callback after `seconds`; repeat=true reschedules every period.
int script_runtime_timer(double seconds, bool repeat, ttmod::ScriptVm* vm, ttmod::CallbackRef cb);
// Poll a key/combo ("f6", "ctrl+f6", "a", "mouse1", ...); callback fires on
// key-down transitions while the game window is foreground.
int script_runtime_input_bind(const std::string& key, ttmod::ScriptVm* vm, ttmod::CallbackRef cb);
// True while every key in the combo is currently held.
bool script_runtime_input_is_down(const std::string& key);
// Add an extra button row to the in-game Mods menu; callback runs when
// clicked. Returns token > 0, or 0 on error.
int script_runtime_ui_add(const std::string& label, ttmod::ScriptVm* vm, ttmod::CallbackRef cb);
// Registered UI rows (id, label) for the menu literal refresh.
std::vector<std::pair<std::string, std::string>> script_runtime_ui_rows();
// Called from the menu state when a UI row is clicked (queues the callback).
void script_runtime_ui_click(const std::string& id);
// Cancel any subscription by token (event, timer, input, or UI row).
bool script_runtime_cancel(int token);

// Shared key-value store readable/writable from TTMod Lua/Luau and game Lua
// hooks (ttmod_kv_get/ttmod_kv_set): gameplay values crossed between runtimes.
bool script_runtime_game_set(const std::string& key, const std::string& value);
bool script_runtime_game_get(const std::string& key, std::string* out);

} // namespace ttmod_win
#endif
