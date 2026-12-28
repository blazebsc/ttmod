// See menu_bridge.hpp. Snapshot + setters over core primitives; thin
// Win32 file I/O; same-thread Lua C functions with strict stack balance.
#ifdef _WIN32
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "ttmod/log.hpp"
#include "win32_path.hpp"
#include "ttmod/file_io.hpp"
#include "ttmod/manifest.hpp"
#include "ttmod/modconfig.hpp"
#include "ttmod/runtime.hpp"
#include "ttmod/runtime_owner.hpp"
#include "ttmod/validate.hpp"
#include "ttmod/modstate.hpp"
#include "ttmod/plugin_api.h"
#include <nlohmann/json.hpp>
#include "ttmod/uiqueue.hpp"
#include "script_runtime.hpp"
#include "lua_abi.hpp"
#include "lua_bridge.hpp"
#include "menu_bridge.hpp"
#include "mods.hpp"
#include "menumods_ui.h" // generated from menumods_ui.lua (not committed)

namespace ttmod_win {
namespace {

static std::string g_logpath;
static std::string g_gamedir;
static volatile LONG g_seq = 0;

static LuaLoadstringFn g_loadstring = nullptr;
static LuaPcallkFn g_pcallk = nullptr;
static LuaGettopFn g_gettop = nullptr;
static LuaTolstringFn g_tolstring = nullptr;
static LuaSetglobalFn g_setglobal = nullptr;

static void emit(const std::string& msg) {
    ttmod::Logger log;
    if (log.open(g_logpath)) log.info(msg);
}
// PR 29: the runtime owner for menu meta (safe mode + capabilities).
// Stored, never owned; may be null in tests.
static ttmod::RuntimeOwner* g_owner = nullptr;

static std::string read_file(const std::string& path) {
    FILE* f = ttmod::file_io::open_read(path);
    if (!f) return "";
    std::string t;
    char b[1024];
    size_t r;
    while ((r = fread(b, 1, sizeof b, f)) > 0) t.append(b, r);
    fclose(f);
    return t;
}

// Profiles (config/profiles.json): {name: {modid: enabled}} written by
// `ttmod mods profile save`. Missing/unparseable = no profiles.
static nlohmann::json read_profiles_json() {
    std::string text = read_file(g_gamedir + "\\config\\profiles.json");
    if (text.empty()) return nlohmann::json::object();
    try {
        auto j = nlohmann::json::parse(text);
        return j.is_object() ? j : nlohmann::json::object();
    } catch (...) {
        return nlohmann::json::object();
    }
}

static std::string read_active_profile() {
    std::string t = read_file(g_gamedir + "\\config\\profile-active.txt");
    while (!t.empty() && (t.back() == '\n' || t.back() == '\r' || t.back() == ' ' || t.back() == '\t')) t.pop_back();
    return t;
}

// Atomic write of a per-mod config file. Delegates to the shared helper so
// the unique-temp + flush + rename policy exists in exactly one place.
static bool write_file(const std::string& path, const std::string& text) {
    return ttmod::file_io::write_file_atomic(path, text);
}

// Fresh snapshot: manifests (store time) + enabled (fresh mods.json) +
// values (fresh per-mod files). Missing files -> defaults.
static std::vector<ttmod::MenuModSnapshot> snapshot() {
    std::vector<ttmod::MenuModSnapshot> out;
    ttmod::ModState st;
    auto sf = ttmod::parse_state(read_file(g_gamedir + "\\config\\mods.json"));
    if (sf.ok()) st = sf.value();
    int n = mods_menu_count();
    for (int i = 0; i < n; ++i) {
        ttmod::ModManifest m;
        if (!mods_menu_manifest(i, &m)) continue;
        ttmod::MenuModSnapshot s;
        s.id = m.identity.id.str();
        s.name = m.presentation.name;
        s.version = m.identity.version.str();
        s.description = m.presentation.description;
        s.enabled = ttmod::effective_enabled(m, st);
        ttmod_modinfo mi{};
        if (mods_menu_info(i, &mi) == 0) {
            s.has_plugin = mi.has_plugin != 0;
            s.packaged = mi.packaged != 0;
        }
        s.schema = m.presentation.config;
        // PR 29/33: load failures ride the model, not the log. Plan
        // problems win; script failures fill in when loadable.
        std::string problem, script_warning;
        if (mods_menu_problem(i, &problem)) s.warning = problem;
        if (s.warning.empty() && mods_menu_script_warning(i, &script_warning)) s.warning = script_warning;
        std::string recommend;
        if (mods_menu_recommend(i, &recommend)) s.recommend = recommend;
        s.license = m.presentation.license;
        s.homepage = m.presentation.homepage;
        for (auto& a : m.presentation.authors) {
            if (!s.authors.empty()) s.authors += ", ";
            s.authors += a;
        }
        // A missing or corrupt config file is not fatal: fall back to
        // schema defaults (an empty ConfigFile means "no overrides").
        auto cf = ttmod::parse_config_file(read_file(g_gamedir + "\\config\\" + m.identity.id.str() + ".json"));
        s.values = ttmod::config_effective(m.presentation.config, cf.ok() ? cf.value() : ttmod::ConfigFile{});
        out.push_back(s);
    }
    return out;
}

} // namespace

// Read the error object a failed pcallk left on the stack, then restore the
// stack. pcall's return code alone ("2" = a value error) names no cause; the
// message is the only usable diagnostic and click-path errors are swallowed.
static const char* take_error(lua_State* L, LuaGettopFn gettop, LuaTolstringFn tolstring) {
    if (!tolstring || !gettop) return nullptr;
    int top = gettop(L);
    const char* msg = top >= 1 ? tolstring(L, -1, nullptr) : nullptr;
    static thread_local char buf[512];
    snprintf(buf, sizeof buf, "%s", msg ? msg : "?");
    return buf; // caller restores the stack (it owns the pop policy)
}

void bridge_run_chunk(lua_State* L, LuaLoadstringFn loadstring, LuaPcallkFn pcallk, LuaGettopFn gettop,
                      LuaSetglobalFn setglobal, LuaTolstringFn tolstring, const char* what, const char* chunk) {
    if (!L || !loadstring || !pcallk || !gettop || !chunk) return;
    int t0 = gettop(L);
    int lr = loadstring(L, chunk);
    int pr = -1;
    const char* err = nullptr;
    if (lr == 0) {
        pr = pcallk(L, 0, 0, 0, 0, nullptr);
        if (pr != 0) {
            err = take_error(L, gettop, tolstring);
            // balance first, before any other call can touch the error object
            if (setglobal) setglobal(L, "ttmod_last_error");
        }
    }
    int t1 = gettop(L);
    if (t1 != t0 && setglobal) {
        setglobal(L, "ttmod_last_error"); // sink stray leftovers, keep balance
        t1 = gettop(L);
    }
    if (lr != 0 || pr != 0 || t1 != t0) {
        char m[640];
        snprintf(m, sizeof m, "lua: %s chunk load=%d pcall=%d balanced=%d err=%s", what ? what : "?", lr, pr, t1 == t0,
                 err ? err : "-");
        emit(m);
    }
}

// ttmod_menu_refresh(): rebuild the ttmod_menu literal on this state.
static std::string lua_quote(const std::string& s); // defined below (KV bridge)

static int __cdecl fn_refresh(lua_State* L) {
    if (!g_loadstring || !g_pcallk || !g_gettop) return 0;
    unsigned seq = (unsigned)InterlockedIncrement(&g_seq);
    auto snap = snapshot();
    // PR 29 meta: safe mode + granted capabilities, read off the owner.
    // No owner (tests) = defaults: not safe, no capabilities.
    ttmod::MenuMeta meta;
    if (g_owner != nullptr) {
        meta.safe_mode = g_owner->safe_mode();
        const char* profile = g_owner->profile_id();
        for (auto c : {ttmod::Capability::FileOverrides, ttmod::Capability::Plugins, ttmod::Capability::LuaBridge,
                       ttmod::Capability::Menu, ttmod::Capability::Events, ttmod::Capability::GameState}) {
            if (ttmod::profile_has(profile, c)) meta.capabilities.push_back(ttmod::to_string(c));
            meta.update_version = mods_update_available();
        }
    }
    {
        // Profiles (config/profiles.json, CLI-authored): sorted names +
        // last-applied marker for the list-screen cycle row.
        auto pj = read_profiles_json();
        for (auto& [name, _entry] : pj.items()) meta.profiles.push_back(name);
        std::sort(meta.profiles.begin(), meta.profiles.end());
        meta.profile_active = read_active_profile();
    }
    std::string chunk = ttmod::build_menu_literal(snap, seq, meta);
    bridge_run_chunk(L, g_loadstring, g_pcallk, g_gettop, g_setglobal, g_tolstring, "refresh", chunk.c_str());
    {
        // Mod-added extra rows (ttmod.ui.menu_button): id + label table the
        // Mods list Populate renders above the installed mods.
        auto rows = ttmod_win::script_runtime_ui_rows();
        std::string s = "ttmod_ui_rows = {";
        for (size_t i = 0; i < rows.size(); ++i) {
            if (i) s += ",";
            s += "{id=" + lua_quote(rows[i].first) + ",label=" + lua_quote(rows[i].second) + "}";
        }
        s += "}";
        bridge_run_chunk(L, g_loadstring, g_pcallk, g_gettop, g_setglobal, g_tolstring, "ui-rows", s.c_str());
    }
    char m[128]; // menu opens are rare; one line each is fine
    snprintf(m, sizeof m, "menumods: refresh seq=%u mods=%u", seq, (unsigned)snap.size());
    emit(m);
    return 0; // no results; stack exactly as entered
}

static int __cdecl fn_set_enabled(lua_State* L) {
    const char* id = g_tolstring ? g_tolstring(L, 1, nullptr) : nullptr;
    const char* v = g_tolstring ? g_tolstring(L, 2, nullptr) : nullptr;
    if (!id || !id[0] || !v) return 0;
    bool en = v[0] == '1';
    std::string path = g_gamedir + "\\config\\mods.json";
    auto next = ttmod::apply_enabled_change(read_file(path), id, en);
    if (!next.ok()) {
        emit(std::string("menumods: enabled write REFUSED for ") + id + ": " + next.error().message);
        return 0;
    }
    if (!write_file(path, next.value())) {
        emit(std::string("menumods: enabled write FAILED for ") + id);
        return 0;
    }
    char m[192];
    snprintf(m, sizeof m, "menumods: %s %s (restart applies)", id, en ? "enabled" : "disabled");
    emit(m);
    return 0;
}

// Reset one mod's config to manifest defaults: delete its values file
// (schema defaults take over on next read). Id validated like set_value
// (it becomes a filename). Missing file is success (already default).
static int __cdecl fn_reset_config(lua_State* L) {
    const char* id = g_tolstring ? g_tolstring(L, 1, nullptr) : nullptr;
    if (!id || !id[0] || !ttmod::is_valid_mod_id(id)) {
        emit("menumods: reset-config rejected bad id");
        return 0;
    }
    std::error_code ec;
    std::filesystem::remove(std::filesystem::path(g_gamedir) / "config" / (std::string(id) + ".json"), ec);
    emit(std::string("menumods: reset config for ") + id + " (restart applies)");
    return 0;
}

// Apply a named profile: write its enabled map into config/mods.json
// (same file the per-mod toggles write) + remember it as active.
// Unknown profile/invalid entries are skipped with a log line.
static int __cdecl fn_apply_profile(lua_State* L) {
    const char* name = g_tolstring ? g_tolstring(L, 1, nullptr) : nullptr;
    if (!name || !name[0]) return 0;
    auto profiles = read_profiles_json();
    auto it = profiles.find(name);
    if (it == profiles.end() || !it->is_object()) {
        emit(std::string("menumods: apply-profile unknown profile: ") + name);
        return 0;
    }
    auto sf = ttmod::parse_state(read_file(g_gamedir + "\\config\\mods.json"));
    ttmod::ModState st = sf.ok() ? sf.value() : ttmod::ModState{};
    int applied = 0;
    for (auto& [idstr, v] : it->items()) {
        if (!v.is_boolean()) continue;
        auto pid = ttmod::ModId::parse(idstr);
        if (!pid.ok()) continue;
        st.set(pid.value(), v.get<bool>());
        ++applied;
    }
    if (!write_file(g_gamedir + "\\config\\mods.json", st.serialize() + "\n")) {
        emit("menumods: apply-profile write FAILED");
        return 0;
    }
    write_file(g_gamedir + "\\config\\profile-active.txt", std::string(name) + "\n");
    emit(std::string("menumods: applied profile ") + name + " (" + std::to_string(applied) + " mods, restart applies)");
    return 0;
}

static int __cdecl fn_set_value(lua_State* L) {
    const char* id = g_tolstring ? g_tolstring(L, 1, nullptr) : nullptr;
    const char* key = g_tolstring ? g_tolstring(L, 2, nullptr) : nullptr;
    const char* val = g_tolstring ? g_tolstring(L, 3, nullptr) : nullptr;
    if (!id || !id[0] || !key || !key[0] || !val) return 0;
    // Trust boundary (Lua -> filesystem): the id becomes a filename.
    // Manifest ids are validated at parse, but this is the write path.
    if (!ttmod::is_valid_mod_id(id)) {
        emit(std::string("menumods: rejecting bad id for config write"));
        return 0;
    }
    ttmod::ModManifest m;
    int n = mods_menu_count();
    bool found = false;
    for (int i = 0; i < n; ++i) {
        if (mods_menu_manifest(i, &m) && m.identity.id.str() == id) {
            found = true;
            break;
        }
    }
    if (!found || m.presentation.config.empty()) return 0;
    std::string path = g_gamedir + "\\config\\" + std::string(id) + ".json";
    auto r = ttmod::apply_config_value(m.presentation.config, read_file(path), key, val);
    if (!r.ok()) {
        char msg[256];
        snprintf(msg, sizeof msg, "menumods: value rejected %s.%s", id, key);
        emit(msg);
        return 0;
    }
    if (!write_file(path, r.value())) {
        emit(std::string("menumods: config write FAILED for ") + id);
        return 0;
    }
    return 0;
}

// ttmod_menu_log(s): Lua-side UI trace. The engine runs click callbacks via
// DoString and swallows errors silently — without this, a nil engine global
// inside a screen build presents as "button does nothing" with zero evidence.
static int __cdecl fn_log(lua_State* L) {
    const char* s = g_tolstring ? g_tolstring(L, 1, nullptr) : nullptr;
    emit(std::string("menumods-lua: ") + (s ? s : "?"));
    return 0;
}

// ttmod_menu_palette("1"/"0"): the colour picker tells native code it is the
// active screen. The engine's hover GLOW re-applies its global light colour
// (a static struct, see kScolLightStructRva) to whichever row is selected.
// While the picker is up, the register is WHITE (identity) and the scol
// hook skips the accent substitution for that window, so markup swatch
// labels render TRUE colours on stock-looking chrome; every other screen
// keeps the accent glow untouched. Set on push, cleared by the Menu_Pop
// wrapper and by every other screen builder in our chunk (belt and
// braces against a missed pop).
static volatile LONG g_palette_open = 0;
static int __cdecl fn_palette(lua_State* L) {
    const char* s = g_tolstring ? g_tolstring(L, 1, nullptr) : nullptr;
    // Boolean gate: '1' = picker open (register WHITE = identity - glyph
    // render is markup x material light, proven in-game 2026-10-11, so
    // identity shows true swatch colours - and scol accent-substitution
    // off for the same window). Anything else = closed (accent register,
    // normal substitution). No phase-2: the register stays white for the
    // whole visit; the picker's materials die with its screen and the
    // close path restores the accent.
    LONG v = (s && s[0] == '1') ? 1 : 0;
    InterlockedExchange(&g_palette_open, v);
    ttmod_win::lua_bridge_set_light_palette(v != 0);
    emit(v ? "palette: gate open (white register, substitution off)"
           : "palette: gate closed (accent register, normal)");
    return 0;
}

void menumods_set_palette_open(bool open) {
    InterlockedExchange(&g_palette_open, open ? 1 : 0);
}

bool menumods_palette_open() {
    return g_palette_open != 0;
}

// ttmod_emit(name, arg): game-Lua hooks report a named event to the script
// runtime (delivered to TTMod Lua/Luau ttmod.events.on subscribers).
static int __cdecl fn_emit(lua_State* L) {
    const char* name = g_tolstring ? g_tolstring(L, 1, nullptr) : nullptr;
    const char* arg = g_tolstring ? g_tolstring(L, 2, nullptr) : nullptr;
    if (name && name[0]) ttmod_win::script_runtime_notify_event(name, arg ? arg : "");
    return 0;
}

// ttmod_menu_ui_click(id): menu callback for mod-added Mods-menu rows.
static int __cdecl fn_ui_click(lua_State* L) {
    const char* id = g_tolstring ? g_tolstring(L, 1, nullptr) : nullptr;
    if (id && id[0]) ttmod_win::script_runtime_ui_click(id);
    return 0;
}

// Built-in game-Lua hooks (bare environment: only core Lua syntax). On every
// script load they wrap known engine functions once, emitting gameplay events
// (ttmod_emit -> pump -> ttmod.events) and mirroring a few gameplay values
// into the shared KV store (state.screen / state.last_scene / state.episode /
// state.choice / state.save_slot) for ttmod.game.state() / ttmod.game.get().
static const char* const kBuiltinGameEvents =
    "if _TTMOD_BUILTIN_EVENTS == nil then _TTMOD_BUILTIN_EVENTS = true "
    "TTMOD_SCRIPT_HOOKS = TTMOD_SCRIPT_HOOKS or {} "
    "local function add(k, f) local l = TTMOD_SCRIPT_HOOKS[k]; if l == nil then l = {}; TTMOD_SCRIPT_HOOKS[k] = l end; "
    "l[#l + 1] = f end "
    "local function ev(n, a) if ttmod_emit ~= nil then ttmod_emit(n, a or \"\") end end "
    "local function kv(k, a) if a ~= nil and ttmod_kv_set ~= nil then ttmod_kv_set(k, a) end end "
    "local function wrap(g, e, k, f) if _ENV[g] ~= nil and _ENV[\"__ttw_\" .. g] == nil then "
    "_ENV[\"__ttw_\" .. g] = true local o = _ENV[g] "
    "_ENV[g] = function(...) local a = ... if e ~= nil then ev(e, a or \"\") end "
    "if k ~= nil then kv(k, f or a) end return o(...) end end end "
    "add(\"*\", function() "
    "wrap(\"Menu_Main\", \"menu_shown\", \"state.screen\", \"main\") "
    "wrap(\"Menu_Main_Play\", \"play_clicked\", \"state.screen\", \"play\") "
    "wrap(\"Menu_Main_Exit\", \"exit_clicked\", \"state.screen\", \"exit\") "
    "wrap(\"Menu_Saves\", \"saves_opened\", \"state.screen\", \"saves\") "
    "wrap(\"Menu_Options\", \"options_opened\", \"state.screen\", \"options\") "
    "wrap(\"Menu_Store\", \"store_opened\", \"state.screen\", \"store\") "
    "wrap(\"Menu_EpisodeSelect\", \"episode_select_opened\", \"state.screen\", \"episode_select\") "
    "wrap(\"Menu_StartEpisode\", \"episode_start\", \"state.episode\", nil) "
    "wrap(\"SubProject_StartEpisode\", \"episode_start\", \"state.episode\", nil) "
    "wrap(\"SceneOpen\", \"scene_changed\", \"state.last_scene\", nil) "
    "wrap(\"SceneHide\", \"scene_hidden\", \"state.last_scene\", nil) "
    "wrap(\"SaveLoad_SetSlot\", \"save_slot_changed\", \"state.save_slot\", nil) "
    "wrap(\"PlayerChoice_Get\", \"choice_made\", \"state.choice\", nil) "
    "end) end";

// Shared game-value bridge for game Lua hooks: ttmod_kv_get("key") returns
// the string set by ttmod.game.set (or by another hook via ttmod_kv_set);
// missing keys return nil (0 results from a C function). Values are stored in
// the script runtime manager, readable from TTMod Lua/Luau too.
static std::string lua_quote(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '\\' || c == '"') {
            o += '\\';
            o += (char)c;
        } else if (c == '\n') {
            o += "\\n";
        } else if (c == '\r') {
            o += "\\r";
        } else if (c == '\t') {
            o += "\\t";
        } else if (c < 0x20 || c == 0x7f) {
            char b[8];
            snprintf(b, sizeof b, "\\%03u", (unsigned)c);
            o += b;
        } else {
            o += (char)c;
        }
    }
    o += "\"";
    return o;
}

static int __cdecl fn_kv_get(lua_State* L) {
    const char* key = g_tolstring ? g_tolstring(L, 1, nullptr) : nullptr;
    if (!key || !g_loadstring || !g_pcallk) return 0;
    std::string val;
    if (!ttmod_win::script_runtime_game_get(key, &val)) return 0; // no result => nil
    std::string src = "return " + lua_quote(val);
    if (g_loadstring(L, src.c_str()) != 0) return 0;
    if (g_pcallk(L, 0, 1, 0, 0, nullptr) != 0) return 0;
    return 1;
}

static int __cdecl fn_kv_set(lua_State* L) {
    const char* key = g_tolstring ? g_tolstring(L, 1, nullptr) : nullptr;
    const char* val = g_tolstring ? g_tolstring(L, 2, nullptr) : nullptr;
    if (!key || !key[0] || !val) return 0;
    ttmod_win::script_runtime_game_set(key, val);
    return 0;
}

static void reg_fn(lua_State* L, LuaPushCClosureFn pushcclosure, LuaSetglobalFn setglobal, lua_CFunction fn,
                   const char* name) {
    if (!pushcclosure || !setglobal) return;
    pushcclosure(L, fn, 0);
    setglobal(L, name);
}

void menumods_init(const char* game_dir, const char* log_path, ttmod::RuntimeOwner* owner) {
    g_gamedir = game_dir ? game_dir : "";
    g_logpath = log_path ? log_path : "";
    g_owner = owner;
}

int menumods_queue_ui_chunk(const char* code) {
    if (!code || !code[0] || !ttmod::uiqueue_push(code)) {
        emit("menumods: ui chunk dropped (queue full or empty)");
        return -1;
    }
    return 0;
}

bool menumods_button_enabled() {
    static bool checked = false;
    static bool enabled = true;
    if (!checked) {
        checked = true;
        char env[8] = {};
        if (GetEnvironmentVariableA("TTMOD_MENU", env, sizeof env) > 0 && strcmp(env, "0") == 0) {
            enabled = false;
            emit("menumods: menu button disabled via TTMOD_MENU=0");
        } else if (ttmod_win::exists(g_gamedir + "/config/menu-disabled") ||
                   ttmod_win::exists(g_gamedir + "/config/menu-disabled.txt")) {
            enabled = false;
            emit("menumods: menu button disabled via config/menu-disabled");
        }
    }
    return enabled;
}

void menumods_register(lua_State* L, LuaLoadstringFn loadstring, LuaPcallkFn pcallk, LuaGettopFn gettop,
                       LuaTolstringFn tolstring, LuaPushCClosureFn pushcclosure, LuaSetglobalFn setglobal) {
    if (!L || !loadstring || !pcallk || !gettop || !tolstring || !pushcclosure || !setglobal) return;
    g_loadstring = loadstring;
    g_pcallk = pcallk;
    g_gettop = gettop;
    g_tolstring = tolstring;
    g_setglobal = setglobal;
    reg_fn(L, pushcclosure, setglobal, fn_refresh, "ttmod_menu_refresh");
    reg_fn(L, pushcclosure, setglobal, fn_set_enabled, "ttmod_menu_set_enabled");
    reg_fn(L, pushcclosure, setglobal, fn_set_value, "ttmod_menu_set_value");
    reg_fn(L, pushcclosure, setglobal, fn_reset_config, "ttmod_menu_reset_config");
    reg_fn(L, pushcclosure, setglobal, fn_apply_profile, "ttmod_menu_apply_profile");
    reg_fn(L, pushcclosure, setglobal, fn_log, "ttmod_menu_log");
    reg_fn(L, pushcclosure, setglobal, fn_palette, "ttmod_menu_palette");
    reg_fn(L, pushcclosure, setglobal, fn_kv_get, "ttmod_kv_get");
    reg_fn(L, pushcclosure, setglobal, fn_kv_set, "ttmod_kv_set");
    reg_fn(L, pushcclosure, setglobal, fn_emit, "ttmod_emit");
    reg_fn(L, pushcclosure, setglobal, fn_ui_click, "ttmod_menu_ui_click");
    // Replay plugin chunks ON THE MENU STATE. The LoadResource drain already ran
    // them, but on the engine state (_engine.lua et al) - a different lua_State.
    // Globals a plugin sets (TTMOD_ACCENT, ...) therefore never reach the state
    // menumods_ui.lua runs in, so the menu could never be themed. Queued chunks
    // are already drained, so replay from the retained queue snapshot instead.
    for (const std::string& c : ttmod::uiqueue_recent())
        bridge_run_chunk(L, loadstring, pcallk, gettop, setglobal, tolstring, "menu-plugin", c.c_str());
    // Colour-property probe: TTMOD_PROBE=1 (env) or config/probe-props makes the
    // UI dump every candidate AgentSetProperty name against a real label clone
    // and log which one reads back. Diagnostic only, logged, off by default.
    {
        char probe[8] = {};
        bool on = GetEnvironmentVariableA("TTMOD_PROBE", probe, sizeof probe) > 0 && strcmp(probe, "0") != 0;
        if (!on && ttmod_win::exists(g_gamedir + "/config/probe-props")) {
            on = true;
        }
        if (on) {
            emit("menumods: probe mode on, will dump colour properties to the log");
            bridge_run_chunk(L, g_loadstring, g_pcallk, g_gettop, g_setglobal, g_tolstring, "probe-enable",
                             "TTMOD_PROBE_PROPS = 1");
        }
    }
    bridge_run_chunk(L, g_loadstring, g_pcallk, g_gettop, g_setglobal, g_tolstring, "game-events", kBuiltinGameEvents);
    bridge_run_chunk(L, g_loadstring, g_pcallk, g_gettop, g_setglobal, g_tolstring, "ui-defs", kMenuModsUi);
    emit("menumods: ui registered on state");
}

} // namespace ttmod_win
#endif
