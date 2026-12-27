// See lua_bridge.hpp for the design contract.
#ifdef _WIN32
#include <windows.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include "MinHook.h"
#include "win32_path.hpp"
#include "ttmod/game_lua.hpp"
#include "ttmod/log.hpp"
#include "ttmod/file_io.hpp"
#include "ttmod/runtime.hpp"
#include "ttmod/theme_color.hpp"
#include "ttmod/lua_bridge.hpp"
#include "ttmod/mcsm1_addrs.hpp"
#include "ttmod/uiqueue.hpp"
#include "ttmod/script_hooks.hpp"
#include "script_runtime.hpp"
#include "lua_abi.hpp"
#include "lua_bridge.hpp"
#include "menu_bridge.hpp"
#include "stage.hpp"
#include "ttmod/runtime_owner.hpp"
#include "ttmod/script_vm.hpp"
#include "ttmod/script_api.hpp"
#include "../../../core/script/lua/lua_vm.hpp"

// RuntimeOwner created in InitThread, used by hooks and loader components.
extern ttmod::RuntimeOwner* g_runtime_owner;

// Static flag to track if real VM was created
static bool g_vm_created = false;

namespace ttmod_win {
namespace {

// Opaque game Lua state; Lua 5.2 x86 cdecl ABI (see lua_abi.hpp).
using NewstateFn = LuaNewstateFn;
using LoadstringFn = LuaLoadstringFn;
using PcallkFn = LuaPcallkFn;
using GettopFn = LuaGettopFn;
using TolstringFn = LuaTolstringFn;
using PushCClosureFn = LuaPushCClosureFn;
using SetglobalFn = LuaSetglobalFn;

static std::string g_logpath;
static NewstateFn g_origNewstate = nullptr;
static LoadstringFn g_fnLoadstring = nullptr;
static PcallkFn g_fnPcallk = nullptr;
static GettopFn g_fnGettop = nullptr;
static TolstringFn g_fnTolstring = nullptr;
static PushCClosureFn g_fnPushCClosure = nullptr;
static SetglobalFn g_fnSetglobal = nullptr;
// Game Lua state registry (see LuaStateInfo below): the game owns every
// state; g_state/g_states_seen removed in favor of identity + role.
static volatile LONG g_test_done = 0;
static volatile LONG g_dead = 0;

static void emit(const std::string& msg) {
    ttmod::Logger log;
    if (log.open(g_logpath)) log.info(msg);
}

// ScriptManager::LoadResource detour (WIN32 cdecl, verified against
// unpacked prologue + stack-arg usage). Calls orig first, then offers the
// Menu_Main wrapper exactly once when that script finishes loading.
using LoadResourceFn = int(__cdecl*)(lua_State*, char*);
static LoadResourceFn g_origLoadResource = nullptr;
static volatile LONG g_loadlog = 0;

static bool tail_matches(const char* path, const char* tail) {
    if (!path || !tail) return false;
    size_t n = strlen(path), m = strlen(tail);
    return n >= m && strcmp(path + n - m, tail) == 0;
}

// Game Lua state registry: identity + role + lifecycle (ADR-006, Step 8).
// The rules live in core (ttmod::GameLuaRegistry) where they are unit
// tested; this layer only supplies the opaque handle and does the logging.
// The game owns every state - we observe, never own or close.
static ttmod::GameLuaRegistry g_states;

static void note_script_on_state(lua_State* L, const char* filename) {
    if (!L || !filename) return;
    // The core call locks internally and returns only a bool, so file I/O
    // (emit) stays outside the critical section: logging under a registry
    // mutex would serialize unrelated LoadResource threads behind disk.
    if (!g_states.note_script(L, filename)) return;
    int order = 0;
    for (auto& e : g_states.entries())
        if (e.handle == (void*)L) {
            order = e.order;
            break;
        }
    char m[128];
    snprintf(m, sizeof m, "lua: state #%d identified as %s (%s)", order,
             ttmod::to_string(ttmod::GameLuaRegistry::role_for_script(filename)), filename);
    emit(m);
}

// Native color-setter hook addresses. The UI region unpacks progressively,
// so hook_loadresource starts the bounded retry thread below instead of
// installing in the late-hook window.
static BYTE* g_aspbase = nullptr;
using ScolFn = int(__attribute__((thiscall)) *)(void*, void*, void*, int);
static ScolFn g_origScol = nullptr;
static int __attribute__((thiscall)) hook_scol(void* self, void* desc, void* color, int flag);
static bool scol_accent(float* out);

// Picker glow gate: the engine's global light struct (see kScolLightStructRva)
// is the source every styling write reads its glow colour from. While the
// colour picker is the active screen we set it BLACK - build-time and
// hover-time styling then both carry a glow that adds nothing, so the
// per-row swatch colours render pure. On close, restore the accent (or the
// stock white when no accent is configured). The struct's address is fixed
// for the process; resolve it once.
static float* scol_light_struct() {
    static float* p = [] { return (float*)((BYTE*)GetModuleHandleA(nullptr) + ttmod::kScolLightStructRva); }();
    return p;
}

// Bounded retry for the UI-region hook: that memory unpacks progressively,
// so the anchor may take up to a minute to match. Gives up loudly.
struct UiProbeTarget {
    const char* tag;
    uint32_t rva;
    uint8_t anchor[10];
    size_t alen;
    LPVOID detour;
    LPVOID* origstore;
    volatile LONG hits;
    int cap;
    bool done;
};
static UiProbeTarget g_uiprobes[] = {
    {"scol",
     ttmod::kScolRva,
     {0x55, 0x8B, 0xEC, 0x51, 0x56, 0x57, 0x8B, 0xF1, 0xE8, 0xD3},
     10,
     (LPVOID)hook_scol,
     (LPVOID*)&g_origScol,
     0,
     5000,
     false},
};
static DWORD WINAPI ui_probe_thread(LPVOID) {
    int remaining = 1;
    for (size_t k = 0; k < sizeof g_uiprobes / sizeof g_uiprobes[0]; ++k)
        if (g_uiprobes[k].done) --remaining;
    for (int i = 0; i < 30 && !g_dead && remaining > 0; ++i) {
        Sleep(2000);
        if (g_dead) return 0;
        BYTE* rbase = (BYTE*)GetModuleHandleA(nullptr);
        if (!rbase) continue;
        for (size_t k = 0; k < sizeof g_uiprobes / sizeof g_uiprobes[0]; ++k) {
            UiProbeTarget& t = g_uiprobes[k];
            if (t.done) continue;
            if (memcmp(rbase + t.rva, t.anchor, t.alen) != 0) continue;
            g_aspbase = rbase;
            void* tgt = (void*)(rbase + t.rva);
            if (MH_CreateHook(tgt, t.detour, t.origstore) == MH_OK && MH_EnableHook(tgt) == MH_OK) {
                char m[128];
                snprintf(m, sizeof m, "%s: hook installed (anchor-verified, retry)", t.tag);
                emit(m);
            } else {
                char m[128];
                snprintf(m, sizeof m, "%s: MH_CreateHook failed, will not retry", t.tag);
                emit(m);
            }
            t.done = true;
            --remaining;
        }
    }
    for (size_t k = 0; k < sizeof g_uiprobes / sizeof g_uiprobes[0]; ++k) {
        if (!g_uiprobes[k].done) {
            char m[128];
            snprintf(m, sizeof m, "%s: anchor never matched (60s), giving up", g_uiprobes[k].tag);
            emit(m);
            g_uiprobes[k].done = true;
        }
    }
    return 0;
}

// Append-report sink for the Menu_Main wrapper (same-thread, never errors).
static int __cdecl append_log(lua_State* L) {
    const char* s = g_fnTolstring ? g_fnTolstring(L, 1, nullptr) : nullptr;
    char m[160];
    snprintf(m, sizeof m, "lua-probe: %p %s", (void*)L, s ? s : "?");
    emit(m);
    return 0;
}

// One-shot UNPACKED-MEMORY DUMP (TTMOD_DUMP_MEM=<path>, research tool).
// The exe is packed: file bytes differ from live code, so static analysis of
// the on-disk exe only sees the packer. This dumps the live module image at
// the moment Menu.lua loads - by then the engine has unpacked and is running
// its menu/UI code, which is the region we need to analyse (the hover
// highlight is engine-internal rendering; no settable property exists, so a
// native hook is the only route). Dumped once per process, then the flag is
// inert. The dump is game-derived: keep it outside the repo (policy).
static volatile LONG g_dump_done = 0;
static void dump_module_image(const char* out_path) {
    HMODULE exe = GetModuleHandleA(nullptr);
    if (!exe || out_path == nullptr || !out_path[0]) return;
    BYTE* base = (BYTE*)exe;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        emit("dump: bad DOS signature, aborting");
        return;
    }
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        emit("dump: bad NT signature, aborting");
        return;
    }
    IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    FILE* f = ttmod::file_io::open_write(out_path);
    if (!f) {
        emit("dump: cannot open output file");
        return;
    }
    // Header + every mapped section, each prefixed with its file offset so the
    // dump can be re-assembled at the right RVAs for static analysis.
    fwrite(base, 1, nt->OptionalHeader.SizeOfHeaders, f);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (sec->SizeOfRawData == 0) continue;
        // the image is mapped: VirtualAddress IS the file offset in the dump
        fseek(f, sec->PointerToRawData ? sec->PointerToRawData : sec->VirtualAddress, SEEK_SET);
        fwrite(base + sec->VirtualAddress, 1, sec->SizeOfRawData, f);
    }
    fclose(f);
    char m[160];
    snprintf(m, sizeof m, "dump: wrote unpacked image (%u sections) to %s", nt->FileHeader.NumberOfSections, out_path);
    emit(m);
}

static int __cdecl hook_loadresource(lua_State* L, char* filename) {
    int rc = g_origLoadResource(L, filename);
    if (!L || g_dead) return rc;
    if (InterlockedIncrement(&g_loadlog) <= 5) {
        char m[160];
        snprintf(m, sizeof m, "lua: loadresource #%ld %s", (long)g_loadlog, filename ? filename : "?");
        emit(m);
    }
    // Catch-up registration: a state created BEFORE the lua_newstate hook
    // landed never went through hook_lua_newstate, so the Mods UI was
    // never registered on it (missing Mods button). First sighting via
    // LoadResource registers it now (idempotent defs, balanced stack).
    if (!g_states.contains(L)) {
        g_states.observe(L);
        if (g_fnLoadstring && g_fnPcallk && g_fnGettop && g_fnTolstring && g_fnPushCClosure && g_fnSetglobal)
            menumods_register(L, g_fnLoadstring, g_fnPcallk, g_fnGettop, g_fnTolstring, g_fnPushCClosure,
                              g_fnSetglobal);
    }
    // Observe state and classify role via RuntimeOwner (falls back to the
    // registry directly when the owner isn't up yet - hooks can fire first).
    if (g_runtime_owner) {
        g_runtime_owner->runtime().observe_state(L, filename);
    } else {
        note_script_on_state(L, filename);
    }
    // Plugin chunk queue (v5): drained on the game's script thread right
    // after the script load, on THIS state. The dispatcher has no access to
    // L, so chunks must run here via the bridge, exactly as v0.12.0 did.
    for (const std::string& c : ttmod::uiqueue_take())
        bridge_run_chunk(L, g_fnLoadstring, g_fnPcallk, g_fnGettop, g_fnSetglobal, g_fnTolstring, "plugin", c.c_str());
    // Game-script hooks (TTMOD_SCRIPT_HOOKS["menu_main.lua"] = {fn,...}):
    // after the script loaded on this state, its globals exist - dispatch
    // registered callbacks through the same balanced-stack pcall runner.
    if (filename && g_fnLoadstring && g_fnPcallk && g_fnGettop) {
        const std::string key = ttmod::script_hook_key(filename);
        if (!key.empty()) {
            static volatile LONG s_hooklog = -1;
            if (s_hooklog < 0) {
                char v[8] = {};
                s_hooklog =
                    (GetEnvironmentVariableA("TTMOD_SCRIPT_HOOK_LOG", v, sizeof v) > 0 && strcmp(v, "0") != 0) ? 1 : 0;
            }
            if (s_hooklog) emit("lua: script-hook key=" + key);
            const std::string hook_chunk = ttmod::script_hook_dispatch_chunk(key);
            if (!hook_chunk.empty())
                bridge_run_chunk(L, g_fnLoadstring, g_fnPcallk, g_fnGettop, g_fnSetglobal, g_fnTolstring, "script-hook",
                                 hook_chunk.c_str());
            ttmod_win::script_runtime_notify_script_loaded(key);
        }
    }
    // One-shot unpacked-image dump, at the moment the menu UI code is
    // certainly unpacked and about to run.
    if (filename && tail_matches(filename, "Menu.lua")) {
        if (InterlockedCompareExchange(&g_dump_done, 1, 0) == 0) {
            DWORD need = GetEnvironmentVariableA("TTMOD_DUMP_MEM", nullptr, 0);
            if (need > 1 && need < 32768) {
                std::string dpath(need, '\0');
                if (GetEnvironmentVariableA("TTMOD_DUMP_MEM", dpath.data(), need) == need - 1)
                    dump_module_image(dpath.c_str());
            }
        }
    }
    // UI-region probes (native color setters): that memory unpacks
    // progressively, so install via bounded retry thread. One starter per
    // process. This is what makes the theme accent work.
    if (filename && tail_matches(filename, "Menu.lua")) {
        static volatile LONG ui_started = 0;
        if (InterlockedCompareExchange(&ui_started, 1, 0) == 0) {
            char roff[8] = {};
            if (GetEnvironmentVariableA("TTMOD_SETCOLOR", roff, sizeof roff) > 0 && strcmp(roff, "0") == 0) {
                emit("scol: skipped via TTMOD_SETCOLOR=0");
                for (size_t k = 0; k < sizeof g_uiprobes / sizeof g_uiprobes[0]; ++k) g_uiprobes[k].done = true;
            } else {
                HANDLE t = CreateThread(nullptr, 0, ui_probe_thread, nullptr, 0, nullptr);
                if (t) CloseHandle(t);
                else emit("uiprobe: retry thread failed, probes unavailable");
            }
        }
    }
    // Menu_Add wrapper: Menu.lua defines Menu_Add; this is what adds the
    // Mods row to the main menu. Runs the actual chunk on THIS state -
    // the flag-only maybe_install_menu_add_wrapper() never worked.
    if (filename && tail_matches(filename, "Menu.lua") && g_fnLoadstring && g_fnPcallk && g_fnGettop &&
        g_fnPushCClosure && g_fnSetglobal && g_fnTolstring) {
        // TTMOD_LUA_LRCHUNK=0: observe-only (detour stays, no chunk runs).
        char nochunk[8] = {};
        if (GetEnvironmentVariableA("TTMOD_LUA_LRCHUNK", nochunk, sizeof nochunk) > 0 && strcmp(nochunk, "0") == 0) {
            emit("lua: wrapper chunk skipped via TTMOD_LUA_LRCHUNK=0");
            return rc;
        }
        if (!menumods_button_enabled()) {
            emit("lua: Menu_Add wrapper skipped (menu disabled)");
            return rc;
        }
        g_fnPushCClosure(L, append_log, 0);
        g_fnSetglobal(L, "Menu_Main_AppendLog");
        bridge_run_chunk(L, g_fnLoadstring, g_fnPcallk, g_fnGettop, g_fnSetglobal, g_fnTolstring, "Menu_Add wrapper",
                         ttmod_win::kMenuAddWrapChunk);
        char m[96];
        snprintf(m, sizeof m, "lua: Menu_Add wrapper offered");
        emit(m);
        if (g_runtime_owner) g_runtime_owner->runtime().maybe_install_menu_add_wrapper(L);
    }
    return rc;
}

// (2026-10-05 cleanup) Retired diagnosis detours - asp (binding probe),
// rol (dead binding), scolB (getter: substitution was a no-op), uifx
// (flag means click-armed, not just highlighted) - lived here. What remains
// is the one load-bearing hook below: scol color substitution.

// Native color-setter probes (log-only). 0x568430 / 0x5684B0 are the engine
// setters the Rollover binding calls: thiscall (ecx=this, ret $0xc), args
// (desc, colorStruct*, flag). The detour logs the 4 floats + caller so the
// hover writer identifies itself; MinGW thiscall forwards ecx untouched, so
// the trampoline sees the original register state either way.
static void scol_log(const char* tag, volatile LONG* hits, int cap, void* color) {
    LONG n = InterlockedIncrement(hits);
    if (n <= cap && g_aspbase && color) {
        float* c = (float*)color;
        void* ret = __builtin_return_address(0);
        char m[192];
        snprintf(m, sizeof m, "%s: #%ld t=%lu c=%.3f,%.3f,%.3f,%.3f caller=%08X", tag, (long)n,
                 (unsigned long)GetTickCount(), c[0], c[1], c[2], c[3], (unsigned)((BYTE*)ret - g_aspbase));
        emit(m);
    }
}
// Accent source for scolB substitution: the same file the menu-theme mod
// reads (config/menu.theme.json {"accent": "#RRGGBB"}). Missing/invalid =
// passthrough. Read per substitution (hover-rate, tiny file, no cache).
static bool scol_accent(float* out) {
    // Cached per process ON SUCCESS ONLY: config changes need restart
    // everywhere else too, but a transient/failed first read must not
    // poison the cache forever (the old code cached failures — and its
    // fixed 512-byte mods.json buffer + offset guard silently stopped
    // matching once mods.json grew past ~512 bytes, killing hover
    // substitution while rest-state paint kept working).
    static bool have = false;
    static bool warned = false;
    static float rgb[3] = {};
    if (have) {
        out[0] = rgb[0];
        out[1] = rgb[1];
        out[2] = rgb[2];
        return true;
    }
    std::string exe = ttmod_win::module_path(nullptr);
    if (exe.empty()) return false;
    size_t slash = exe.find_last_of("\\/");
    std::string root = slash == std::string::npos ? "." : exe.substr(0, slash);
    auto theme = ttmod::file_io::read_file_bounded(root + "\\config\\menu.theme.json", 4096);
    if (!theme.ok()) return false;
    const std::string& t = theme.value();
    const char* k = strstr(t.c_str(), "\"accent\"");
    if (!k) return false;
    const char* q = strchr(k + 8, '"');
    if (!q || q[1] != '#') return false;
    char hex[8] = {};
    strncpy(hex, q + 1, 7);
    auto parsed = ttmod::parse_accent(hex);
    if (!parsed.ok()) {
        if (!warned) {
            warned = true;
            emit(std::string("theme: invalid accent: ") + parsed.error().message);
        }
        return false;
    }
    // Honor mod disable: substitution only runs while menu.theme is enabled
    // in config/mods.json (2026-10-05: it fired with the mod disabled,
    // contaminating a stock-behavior test). Parsed with the same core
    // state parser the loader uses — no hand-rolled substring scan.
    auto mods_json = ttmod::file_io::read_file_bounded(root + "\\config\\mods.json", 1u << 20);
    if (!mods_json.ok()) return false;
    auto state = ttmod::parse_state(mods_json.value());
    if (!state.ok()) return false;
    auto theme_id = ttmod::ModId::parse("menu.theme");
    if (!theme_id.ok() || !state.value().enabled_for(theme_id.value(), false)) return false;
    rgb[0] = parsed.value().r;
    rgb[1] = parsed.value().g;
    rgb[2] = parsed.value().b;
    out[0] = rgb[0];
    out[1] = rgb[1];
    out[2] = rgb[2];
    have = true;
    return true;
}
static volatile LONG g_scolBsub = 0;
static volatile LONG g_scolKeep = 0;
// Picker gate mirror: set by lua_bridge_set_light_palette(true) - the ONLY
// gate driver is the ttmod_menu_palette Lua entry point. While set, the
// global register is WHITE (identity) and hook_scol skips the accent
// substitution (see there).
static volatile LONG g_palette_white = 0;

static int __attribute__((thiscall)) hook_scol(void* self, void* desc, void* color, int flag) {
    // THE REAL MECHANISM (found by decompiling the flood call sites
    // 0x2980DE/0x298116): the "hundreds of scol calls per burst" are the
    // engine's hover GLOW system writing 'Light Color Diffuse' and
    // 'Light Color Specular' from ONE static struct (kScolLightStructRva,
    // stock white) onto whichever row is selected. The substituted accent
    // in that struct is the entire accent-on-hover theme. The struct is
    // shared process-wide, so per-row glow values are impossible - the
    // colour picker instead flips the REGISTER itself to white for its
    // whole visit (see lua_bridge_set_light_palette) and this hook skips
    // the substitution for that window. Everywhere else the accent glow
    // behaves exactly as it always has.
    float* c = (float*)color;
    if (color && desc) {
        // The light struct's address is fixed for the process (exe base never
        // moves); resolve it once. Function-local static init is thread-safe.
        static const BYTE* light_struct = [] {
            return (BYTE*)GetModuleHandleA(nullptr) + ttmod::kScolLightStructRva;
        }();
        float acc[3] = {};
        bool haveAcc = scol_accent(acc);
        // DECOMPILED: the material rebuild (FUN_00698310) writes Light
        // Color Diffuse/Specular from the register through THIS hook. The
        // GLYPH render is markup-colour x material light (proven in-game
        // 2026-10-11: with the register at the green accent, every
        // markup-coloured picker label rendered as a green shade - the
        // exact multiplication the register performs). So while the picker
        // gate is open (register WHITE = identity), the rebuild's white
        // writes must stay white: substituting the accent here would
        // re-tint both the chrome and every swatch label back to the
        // accent family. Skipping the substitution makes the picker render
        // exactly like a stock screen (white light on the authored
        // textures) while the labels' ^color:#rrggbb^ markup shows TRUE
        // colours. Outside the picker, the substitution IS the
        // accent-on-hover theme, unchanged.
        bool sub = haveAcc && !g_palette_white && ttmod::should_substitute(c[0], c[1], c[2]);
        if (sub) {
            LONG n = InterlockedIncrement(&g_scolBsub);
            if (n <= 400) {
                char m[128];
                snprintf(m, sizeof m, "scol-sub: %.3f,%.3f,%.3f -> accent", c[0], c[1], c[2]);
                emit(m);
            }
            c[0] = acc[0];
            c[1] = acc[1];
            c[2] = acc[2];
        } else if (haveAcc && !(c[0] <= 0.001f && c[1] <= 0.001f && c[2] <= 0.001f)) {
            scol_log("scol", &g_uiprobes[0].hits, g_uiprobes[0].cap, color);
        } else {
            InterlockedIncrement(&g_uiprobes[0].hits);
        }
    }
    if (g_origScol) return g_origScol(self, desc, color, flag);
    return 0;
}

static lua_State* __cdecl hook_lua_newstate(lua_Alloc alloc, void* ud) {
    lua_State* L = g_origNewstate(alloc, ud);
    if (!L || g_dead) return L;
    {
        int order = g_states.observe(L);
        if (order == 1) {
            emit("lua: lua_newstate observed, live state captured");
            stage(g_logpath.c_str(), "lua_newstate observed");
        }
    }
    // One-shot proof on the fresh state, on this same game thread.
    if (InterlockedCompareExchange(&g_test_done, 1, 0) == 0 && g_fnLoadstring && g_fnPcallk && g_fnGettop) {
        int t0 = g_fnGettop(L);
        int lr = g_fnLoadstring(L, ttmod::kLuaBridgeTestChunk);
        int pr = -1;
        if (lr == 0) pr = g_fnPcallk(L, 0, 0, 0, 0, nullptr);
        int t1 = g_fnGettop(L);
        if (t1 != t0 && g_fnSetglobal) {
            g_fnSetglobal(L, "ttmod_last_error"); // sink stray error, keep balance
            t1 = g_fnGettop(L);
        }
        if (lr == 0 && pr == 0 && t1 == t0) {
            emit("lua: bridge ready (executed ttmod_bridge_ok=true, stack balanced)");
            stage(g_logpath.c_str(), "bridge proof executed");
        } else {
            char m[256] = {};
            const char* err = "";
            if (g_fnTolstring && t1 > t0) err = g_fnTolstring(L, -1, nullptr);
            snprintf(m, sizeof m, "lua: bridge test FAILED load=%d pcall=%d top=%d->%d err=%s", lr, pr, t0, t1,
                     err ? err : "?");
            emit(m);
        }
    }
    // Mods-menu UI: idempotent defs on EVERY captured state so whichever
    // state hosts the menu gets the entry points + screens. Same-thread,
    // balanced-stack rules as the proof above.
    menumods_register(L, g_fnLoadstring, g_fnPcallk, g_fnGettop, g_fnTolstring, g_fnPushCClosure, g_fnSetglobal);
    return L;
}

struct LateHook {
    HMODULE exe;
};

static DWORD WINAPI late_hook_thread(LPVOID p) {
    LateHook* h = (LateHook*)p;
    Sleep(1000); // proven late-install window starts at 1s (init-time detours hang Wine)
    if (g_dead) {
        delete h;
        return 0;
    }
    char off[32] = {};
    if (GetEnvironmentVariableA("TTMOD_LUA_BRIDGE", off, sizeof off) > 0 && strcmp(off, "0") == 0) {
        emit("lua: disabled via TTMOD_LUA_BRIDGE=0");
        delete h;
        return 0;
    }
    BYTE* base = (BYTE*)h->exe;
    const ttmod::LuaBridgeAddrs addrs;
    // Anchor-validate the primary target from live memory before patching.
    // The exe unpacks progressively (packed file bytes differ from live
    // code): poll every 100ms from 1s (install at the FIRST prologue match
    // — the anchor match is the safety signal, so this is strictly no
    // earlier than the old fixed 2.5s/5s/8s retries on slow boots, and it
    // closes the race where the menu Lua state is created before the
    // 2.5s install lands and therefore never gets the Mods UI registered).
    bool ok = false;
    for (int i = 0; i < 80 && !g_dead; ++i) {
        if (i) Sleep(100);
        if (memcmp(base + ttmod::kLuaNewstateAnchor.rva, ttmod::kLuaNewstateAnchor.bytes, 4) == 0) {
            ok = true;
            break;
        }
        if (i % 25 == 24) {
            char m[96];
            snprintf(m, sizeof m, "lua: anchor try%d bytes=%02X %02X %02X %02X", i, base[0x611C80], base[0x611C81],
                     base[0x611C82], base[0x611C83]);
            emit(m);
        }
    }
    if (!ok) {
        emit("lua: newstate anchor mismatch, installing nothing");
        delete h;
        return 0;
    }
    g_fnLoadstring = (LoadstringFn)(base + addrs.loadstring);
    g_fnPcallk = (PcallkFn)(base + addrs.pcallk);
    g_fnGettop = (GettopFn)(base + addrs.gettop);
    g_fnTolstring = (TolstringFn)(base + addrs.tolstring);
    g_fnPushCClosure = (PushCClosureFn)(base + addrs.pushcclosure);
    g_fnSetglobal = (SetglobalFn)(base + addrs.setglobal);
    void* target = (void*)(base + addrs.newstate);
    if (MH_CreateHook(target, (LPVOID)hook_lua_newstate, (LPVOID*)&g_origNewstate) != MH_OK) {
        emit("lua: MH_CreateHook(newstate) failed, installing nothing");
        delete h;
        return 0;
    }
    if (MH_EnableHook(target) != MH_OK) {
        emit("lua: MH_EnableHook(newstate) failed, installing nothing");
        delete h;
        return 0;
    }
    emit("lua: hook installed (late, anchor-verified)");
    // Optional split for diagnosis (TTMOD_LUA_LRHOOK=0): skip ONLY the
    // ScriptManager::LoadResource hook (no per-script chunks, no Menu_Add
    // wrapper). The lua_newstate bridge above is unaffected.
    char lr[8] = {};
    if (GetEnvironmentVariableA("TTMOD_LUA_LRHOOK", lr, sizeof lr) > 0 && strcmp(lr, "0") == 0) {
        emit("lua: loadresource hook skipped via TTMOD_LUA_LRHOOK=0");
        delete h;
        return 0;
    }
    // Script-load hook (same late window + live-anchor gate as newstate):
    // after Menu_Main.lua finishes loading, install the Menu_Main wrapper
    // exactly once. Loader-thread, same-state execution.
    if (memcmp(base + ttmod::kLoadResourceLiveAnchor.rva, ttmod::kLoadResourceLiveAnchor.bytes, 4) == 0) {
        void* lr = (void*)(base + 0x1139F0);
        if (MH_CreateHook(lr, (LPVOID)hook_loadresource, (LPVOID*)&g_origLoadResource) == MH_OK &&
            MH_EnableHook(lr) == MH_OK) {
            emit("lua: loadresource hook installed (late, anchor-verified)");
        } else {
            emit("lua: MH_CreateHook(loadresource) failed, continuing without it");
        }
    } else {
        char m[96];
        snprintf(m, sizeof m, "lua: loadresource anchor mismatch %02X %02X %02X %02X, skipping", base[0x1139F0],
                 base[0x1139F1], base[0x1139F2], base[0x1139F3]);
        emit(m);
    }
    delete h;
    return 0;
}

} // namespace

void lua_bridge_set_light_palette(bool white_phase) {
    // DECOMPILED MODEL (Ghidra, 2026-10-11): FUN_00698310 rebuilds a
    // widget's full PropertySet on every state change (hover/unhover),
    // calling the material styler FUN_00697a60 for all 14 states, which
    // writes 'Light Color Diffuse/Specular' = THIS REGISTER into every
    // button material. Glyph render is markup-colour x material light:
    // proven in-game 2026-10-11 - with the register at the green accent,
    // every markup-coloured picker label rendered as a green shade.
    // White_phase (colour picker open): register = WHITE (identity).
    // Chrome rebuilds exactly like a stock screen, and the labels'
    // ^color:#rrggbb^ markup shows TRUE swatch colours. hook_scol skips
    // the accent substitution for the same window, or the white rebuild
    // writes would re-tint chrome and glyphs back to the accent family.
    // Closed: register back to the accent (stock white when no accent
    // is configured); the picker's materials die with its screen.
    InterlockedExchange(&g_palette_white, white_phase ? 1 : 0);
    float* light = scol_light_struct();
    if (!light) return;
    float acc[3] = {};
    if (!white_phase && scol_accent(acc)) {
        light[0] = acc[0];
        light[1] = acc[1];
        light[2] = acc[2];
    } else {
        light[0] = light[1] = light[2] = 1.0f;
    }
    light[3] = 1.0f;
}

void lua_bridge_init(const char* profile_id, const char* log_path, ttmod::RuntimeOwner* owner) {
    g_logpath = log_path ? log_path : "";
    if (!ttmod::profile_has(profile_id, ttmod::Capability::LuaBridge)) return;
    HMODULE exe = GetModuleHandleA(nullptr);
    if (!exe) {
        emit("lua: no exe module, skipping");
        return;
    }
    HANDLE t = CreateThread(nullptr, 0, late_hook_thread, new LateHook{exe}, 0, nullptr);
    if (t) CloseHandle(t);
    else emit("lua: late thread failed, skipping");
}

void lua_bridge_shutdown() {
    // LOADER-LOCK POLICY (review 2026-10-16): called from DllMain DETACH
    // under the loader lock. Flag-only: other threads are NOT suspended by
    // the loader lock, so clearing the observation registry there could
    // race a concurrent hook observation. The flag makes every hook a
    // no-op; the observations (plain data, no resources) die with the
    // process. No Lua calls, no frees, no locks.
    InterlockedExchange(&g_dead, 1);
}

} // namespace ttmod_win
#endif
