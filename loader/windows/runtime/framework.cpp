// ttmod framework DLL (M2). Windows-only; NOT built on Linux.
// DllMain does the minimum: resolve exe path + log dir, run portable
// ttmod::init_from_exe (detect -> profile -> log), log module base/size,
// then run the hook stage (validates + installs, or logs why not).
// Any failure is logged and the game continues unmodified.
#ifdef _WIN32
#include <windows.h>
#include <tlhelp32.h>
#include <wininet.h>
#include <thread>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include "ttmod/profile.hpp"
#include "ttmod/diag.hpp"
#include "ttmod/file_io.hpp"
#include "ttmod/json.hpp"
#include "ttmod/package_policy.hpp"
#include "ttmod/uiqueue.hpp"
#include "ttmod/log.hpp"
#include "ttmod/discovery.hpp"
#include "ttmod/cache.hpp"
#include "ttmod/mod_lifecycle.hpp"
#include "ttmod/version.hpp"
#include "script/lua/lua_vm.hpp"
#include "script/luau/luau_vm.hpp"
#include "ttmod/script_hooks.hpp"
#include "script_runtime.hpp"
#include "ttmod/modconfig.hpp"
#include "ttmod/validate.hpp"
#include <filesystem>
#include "ttmod/modstate.hpp"
#include "ttmod/foreign_import.hpp"
#include "ttmod/resdesc_install.hpp"
#include "ttmod/modplan.hpp"
#include "ttmod/runtime_owner.hpp"
#include "events.hpp"
#include "hooks.hpp"
#include "lua_bridge.hpp"
#include "ttmod/lua_bridge.hpp"
#include "menu_bridge.hpp"
#include "mods.hpp"
#include "stage.hpp"
#include "modscan.hpp"
#include "plugins.hpp"
#include "win32_path.hpp"

static DWORD g_t0 = 0;
static char g_exitlog[MAX_PATH] = {};
// RuntimeOwner pointer, set by InitThread, used by hooks and loader components.
// Heap-allocated so it persists beyond InitThread; NEVER freed (loader-lock
// policy, review 2026-10-16: DETACH does not destruct it - the OS reclaims).
ttmod::RuntimeOwner* g_runtime_owner = nullptr;

// Exit-time evidence (raw Win32 only: no msvcrt, no hooks, no alloc).
// Records session length + target-region state to distinguish
// "unpack never finished" from "watcher never saw it".
static void exit_dump() {
    if (!g_exitlog[0]) return;
    HMODULE exe = GetModuleHandleA(nullptr);
    char buf[256];
    int n = 0;
    DWORD dt = GetTickCount() - g_t0;
    if (exe) {
        // Image pages are committed in our own process; direct read is safe.
        const BYTE* t = (const BYTE*)exe + ttmod::kLoadResourceAnchor.rva;
        n = snprintf(buf, sizeof buf, "exit: dt=%lums target=%02X %02X %02X %02X %02X %02X %02X %02X\r\n",
                     (unsigned long)dt, t[0], t[1], t[2], t[3], t[4], t[5], t[6], t[7]);
    } else {
        n = snprintf(buf, sizeof buf, "exit: no exe module\r\n");
    }
    HANDLE f =
        CreateFileA(g_exitlog, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD w = 0;
        WriteFile(f, buf, (DWORD)n, &w, nullptr);
        char sbuf[512];
        int m = ttmod_win::events_state_summary(sbuf, sizeof sbuf);
        if (m > 0) WriteFile(f, sbuf, (DWORD)m, &w, nullptr);
        // Structured snapshot: the primary machine artifact. Human line above
        // stays byte-identical for existing grep.
        char jbuf[768];
        int j = ttmod_win::events_snapshot_json(jbuf, sizeof jbuf);
        if (j > 0) WriteFile(f, jbuf, (DWORD)j, &w, nullptr);
        CloseHandle(f);
    }
}

// InitThread outline: shared state + one function per stage so the thread
// below is a flat checklist. Blocks moved verbatim, order unchanged.
struct InitCtx {
    HMODULE self = nullptr;
    std::string exepath;  // empty when GetModuleFileNameA returned nothing
    std::string exe_base; // empty when no exe module / headers unreadable
    std::string gamedir;
    std::string logpath;
    std::string prof;
    const char* game = "unknown";
    int season = 0;
    bool safe_mode = false;
    ttmod::ModState state;
    ttmod::Discovery disc;
    ttmod::CacheSync cache;
    // The single resolution result every loader reads.
    ttmod::ModPlan plan;
    std::vector<ttmod_win::ScannedMod> all;
};

// Module/base diagnostic: never assume 0x400000 — read the headers.
static void survey_exe_base(InitCtx& ctx) {
    HMODULE exe = GetModuleHandleA(nullptr);
    char base[128] = {};
    if (exe) {
        PIMAGE_DOS_HEADER dos = (PIMAGE_DOS_HEADER)exe;
        if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
            PIMAGE_NT_HEADERS nt = (PIMAGE_NT_HEADERS)((BYTE*)exe + dos->e_lfanew);
            if (nt->Signature == IMAGE_NT_SIGNATURE)
                snprintf(base, sizeof base, "exe_base=%p image_size=0x%08lX", (void*)exe,
                         (unsigned long)nt->OptionalHeader.SizeOfImage);
        }
        if (!base[0]) snprintf(base, sizeof base, "exe_base=%p (headers unreadable)", (void*)exe);
    }
    if (base[0]) ctx.exe_base = base;
}

static void ensure_dirs(InitCtx& ctx) {
    ctx.exepath = ttmod_win::module_path(nullptr);
    ctx.gamedir = ttmod_win::dir_of(ctx.exepath.empty() ? "." : ctx.exepath.c_str());
    // M11 layout: user dirs are siblings; framework creates them on first run.
    CreateDirectoryW(ttmod::file_io::to_wide(ttmod_win::join(ctx.gamedir, "mods")).c_str(), nullptr);
    CreateDirectoryW(ttmod::file_io::to_wide(ttmod_win::join(ctx.gamedir, "config")).c_str(), nullptr);
    CreateDirectoryW(ttmod::file_io::to_wide(ttmod_win::join(ctx.gamedir, "logs")).c_str(), nullptr);
    CreateDirectoryW(ttmod::file_io::to_wide(ttmod_win::join(ctx.gamedir, "ttmod")).c_str(), nullptr);
    CreateDirectoryW(ttmod::file_io::to_wide(ttmod_win::join(ctx.gamedir, "ttmod\\cache")).c_str(), nullptr);
    ctx.logpath = ttmod_win::join(ctx.gamedir, "logs\\ttmod.log");
    std::string exlog = ttmod_win::join(ctx.gamedir, "logs\\ttmod.exit.log");
    strncpy(g_exitlog, exlog.c_str(), sizeof g_exitlog - 1);
}

// M6 §6: loaded-module survey (env-gated). Answers "is Lua in a DLL?".
static void module_survey(const InitCtx& ctx) {
    char modlist[32] = {};
    if (GetEnvironmentVariableA("TTMOD_MODLIST", modlist, sizeof modlist) > 0) {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
        if (snap != INVALID_HANDLE_VALUE) {
            MODULEENTRY32 me;
            me.dwSize = sizeof me;
            ttmod::Logger lg;
            if (lg.open(ctx.logpath) && Module32First(snap, &me)) {
                do {
                    char m[300];
                    snprintf(m, sizeof m, "modlist: %p size=0x%08X %s", me.modBaseAddr, (unsigned)me.modBaseSize,
                             me.szModule);
                    lg.info(m);
                } while (Module32Next(snap, &me));
            }
            CloseHandle(snap);
        }
    }
}

static void detect_profile(InitCtx& ctx) {
    ttmod::GameProfile prof = ttmod::init_from_exe(ctx.exepath.empty() ? "unknown" : ctx.exepath.c_str(), ctx.logpath);
    ctx.prof = prof.id;
    if (!ctx.exe_base.empty()) {
        ttmod::Logger log;
        if (log.open(ctx.logpath)) log.info(ctx.exe_base);
    }
}

static void init_events_hooks_lua(const InitCtx& ctx, ttmod::RuntimeOwner* owner) {
    ttmod_win::events_init(ctx.logpath.c_str());
    ttmod_win::hooks_init(ctx.prof.c_str(), ctx.logpath.c_str());
    ttmod_win::lua_bridge_init(ctx.prof.c_str(), ctx.logpath.c_str(), owner);
    ttmod_win::stage(ctx.logpath.c_str(), "hooks+bridge init returned");
}

static void read_modstate(InitCtx& ctx) {
    if (ctx.prof == "mcsm1_pc_x86") {
        ctx.game = "minecraft-story-mode";
        ctx.season = 1;
    }

    // M11 canonical discovery: game-root/mods (.zip + unpacked dirs).
    {
        std::string sp = ttmod_win::join(ctx.gamedir, "config\\mods.json");
        FILE* f = ttmod::file_io::open_read(sp);
        if (f) {
            std::string t;
            char b[1024];
            size_t r;
            while ((r = fread(b, 1, sizeof b, f)) > 0) t.append(b, r);
            fclose(f);
            auto sf = ttmod::parse_state(t);
            if (sf.ok()) ctx.state = sf.value();
        }
    }
}

static void discover_mods(InitCtx& ctx) {
    ctx.disc = ttmod::discover_mods(ttmod_win::join(ctx.gamedir, "mods"), ctx.state, ctx.game, ctx.season);
}

static void safe_mode_gate(InitCtx& ctx) {
    // M24 safe mode: env var or config/safe-mode file disables ALL
    // third-party mods (framework hooks stay; game always continues).
    char safeenv[8] = {};
    bool safe = GetEnvironmentVariableA("TTMOD_SAFE_MODE", safeenv, sizeof safeenv) > 0;
    if (!safe) {
        // config/safe-mode.txt also accepted: Windows hides extensions, so
        // players creating "safe-mode" in Notepad usually get safe-mode.txt.
        DWORD sa = GetFileAttributesA(ttmod_win::join(ctx.gamedir, "config\\safe-mode").c_str());
        if (sa == INVALID_FILE_ATTRIBUTES)
            sa = GetFileAttributesA(ttmod_win::join(ctx.gamedir, "config\\safe-mode.txt").c_str());
        safe = sa != INVALID_FILE_ATTRIBUTES;
    }
    if (safe) {
        ttmod::Logger lg;
        if (lg.open(ctx.logpath)) lg.info("[TTMod] SAFE MODE: all third-party mods disabled");
        // Do NOT clear disc.mods: the plan blocks them through the same
        // path a broken dependency takes, so the menu can still show what
        // is installed. Discovery output stays intact for the summary.
        ctx.safe_mode = true;
    }
    {
        ttmod::Logger lg;
        if (lg.open(ctx.logpath)) {
            char h[160];
            int pkgs = 0;
            for (auto& m : ctx.disc.mods)
                if (m.packaged()) pkgs++;
            snprintf(h, sizeof h, "[TTMod] Scanning mods/ (%d entries)", ctx.disc.entries_seen);
            lg.info(h);
            for (auto& s : ctx.disc.skipped) lg.info(std::string("[TTMod] Skipped: ") + s);
            // Disabled is rendered from structs, never re-parsed from log
            // text: discovery populates disc.disabled via effective_enabled().
            size_t disabled = ctx.disc.disabled.size();
            snprintf(h, sizeof h, "[TTMod] Valid mods: %u (%d packaged) Disabled: %u Skipped: %u",
                     (unsigned)ctx.disc.mods.size(), pkgs, (unsigned)disabled, (unsigned)ctx.disc.skipped.size());
            lg.info(h);
        }
    }
}

static void sync_cache(InitCtx& ctx) {
    // Packaged mods extract to ttmod/cache/<id> (stale entries cleaned).
    std::vector<std::pair<ttmod::ModId, std::string>> pkgs;
    for (auto& m : ctx.disc.mods)
        if (m.packaged()) pkgs.emplace_back(m.id, m.source.path);
    auto synced = ttmod::sync_package_cache(ttmod_win::join(ctx.gamedir, "ttmod\\cache"), pkgs);
    if (synced.ok()) {
        ctx.cache = synced.value();
    } else {
        ttmod::Logger lg;
        if (lg.open(ctx.logpath)) lg.info(std::string("[TTMod] cache: sync failed: ") + synced.error().message);
        return;
    }
    {
        ttmod::Logger lg;
        if (lg.open(ctx.logpath))
            for (auto& l : ctx.cache.log) lg.info(std::string("[TTMod] cache: ") + l);
    }
}

static void build_plan(InitCtx& ctx) {
    // ONE resolution for the whole runtime: discovery + cache in, one
    // dependency-first plan out. The resource index, the plugin loader and
    // the menu all read this, so they cannot disagree about what loads.
    ctx.plan = ttmod::build_plan(ctx.disc, ctx.cache, ttmod::ModPlanOptions{ctx.safe_mode});
}

static void build_scanned(InitCtx& ctx) {
    // Uniform entries for both loaders, in the plan's load order (already
    // dependency-first and deterministic - no re-sorting by id here).
    for (auto& m : ctx.plan.load_order) {
        const std::string& dir = m.dir;
        std::string prel = m.manifest.plugin.path.empty() ? "plugin.dll" : m.manifest.plugin.path;
        std::string winrel = ttmod_win::to_win(prel);
        DWORD a = GetFileAttributesA(ttmod_win::join(dir, winrel).c_str());
        bool has_dll = a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
        if (!m.manifest.plugin.path.empty() && !has_dll) {
            ttmod::Logger lg;
            if (lg.open(ctx.logpath))
                lg.info("[TTMod] " + m.id.str() + ": declared plugin missing: " + m.manifest.plugin.path);
        } else if (m.manifest.plugin.path.empty() && !has_dll) {
            // A DLL sitting in plugins/ (or anywhere else) that the manifest
            // does not point at is SILENTLY ignored: the mod loads as
            // resource-only and its plugin never runs. That cost a day of
            // "the mod does nothing" (2026-10-02, menu.theme). Say so.
            DWORD sub = GetFileAttributesA(ttmod_win::join(dir, "plugins").c_str());
            if (sub != INVALID_FILE_ATTRIBUTES && (sub & FILE_ATTRIBUTE_DIRECTORY)) {
                ttmod::Logger lg;
                if (lg.open(ctx.logpath))
                    lg.info("[TTMod] " + m.id.str() +
                            ": plugins/ exists but the manifest declares no \"plugin\" "
                            "path, so it is ignored (add \"plugin\": \"plugins/<name>.dll\")");
            }
        }
        ctx.all.push_back({dir, has_dll, m.packaged(), has_dll ? prel : "", m.manifest});
    }
    {
        ttmod::Logger lg;
        if (lg.open(ctx.logpath)) {
            for (auto& m : ctx.plan.blocked_mods)
                lg.info("[TTMod] " + m.id.str() + " blocked: " + ctx.plan.blocked_reason(m.id));
            for (auto& w : ctx.plan.warnings) lg.info("[TTMod] " + w.mod.str() + " recommended: " + w.message);
            for (auto& s : ctx.plan.skipped) lg.info("[TTMod] Skipped: " + s);
        }
    }
}

static void init_plugins(const InitCtx& ctx, ttmod::RuntimeOwner* owner) {
    ttmod_win::plugins_init(ctx.all, ctx.prof.c_str(), ctx.game, ctx.season, ctx.logpath.c_str(), owner);
}

// PR 32/33: bounded entrypoint reads moved to core file_io
// (read_file_bounded): distinct unreadable/oversized errors, never a
// truncated prefix (review 2026-10-16), unit-testable on Linux. Same
// manifest-class cap - third-party text ingested by the framework.
static ttmod::Result<std::string> read_entrypoint(const std::string& path) {
    return ttmod::file_io::read_file_bounded(path, (size_t)ttmod::packlimits::kMaxManifestBytes);
}

// PR 32: queue enabled mods' telltale-lua entrypoints onto the game thread
// (existing v5 queue: runs at the next script load + menu replay). ctx.all
// is the surviving ModPlan-ordered set, so safe-mode/disabled/blocked mods
// are excluded by construction - nothing extra to gate. File reads bounded
// by the manifest cap (third-party text ingested by the framework).
static void queue_telltale_entrypoints(const InitCtx& ctx) {
    std::vector<ttmod::TelltaleMod> mods;
    for (auto& s : ctx.all) {
        const auto& m = s.manifest;
        bool tt = false;
        for (auto r : m.runtime.runtimes)
            if (r == ttmod::Runtime::TelltaleLua) tt = true;
        mods.push_back({m.identity.id.str(), tt, m.entrypoints.telltale_lua, true});
    }
    ttmod::Logger lg;
    bool logopen = lg.open(ctx.logpath);
    auto emit = [&](const ttmod::DiagEvent& e) {
        if (logopen) lg.info(ttmod::diag_format(e));
    };
    for (auto& e : ttmod::collect_telltale_entrypoints(mods)) {
        std::string dir;
        for (auto& s : ctx.all)
            if (s.manifest.identity.id.str() == e.id) dir = s.dir;
        auto rd = read_entrypoint(ttmod_win::join(dir, e.entrypoint));
        if (!rd.ok()) {
            // Unreadable and oversized are distinct (review 2026-10-16): a
            // truncated script must NEVER reach the game's Lua.
            emit({ttmod::DiagKind::Bridge,
                  rd.error().category == ttmod::errcat::kLimit ? "entrypoint-oversized" : "entrypoint-unreadable",
                  e.id, e.entrypoint + ": " + rd.error().message});
            continue;
        }
        if (rd.value().empty()) {
            emit({ttmod::DiagKind::Bridge, "entrypoint-empty", e.id, e.entrypoint});
            continue;
        }
        if (!ttmod::uiqueue_push(rd.value()))
            emit({ttmod::DiagKind::Bridge, "entrypoint-dropped", e.id, e.entrypoint});
        else
            emit({ttmod::DiagKind::Bridge, "entrypoint-queued", e.id, e.entrypoint});
    }
}

// PR 33: run enabled mods' TTMod-Lua entrypoints on the shared VM (one
// environment each, PR 17 runner). Returns per-mod statuses for the menu
// model; empty when no VM (safe mode - the plan already excluded
// everything) or no lua mods. With the Null VM every lua mod records a
// Backend failure (truthful, auto-heals when a real backend lands);
// failures surface as menu warnings, never crashes.
// PR 31 wiring: the second, Luau script VM. Process-lifetime static (no
// unload path exists for anything else either - PR 21); safe mode never
// creates it (wire_script_vm guards). Null when creation fails: Luau mods
// then report Backend failures from the runner (truthful, no crashes).
static ttmod::ScriptVm* g_luau_vm = nullptr;

static std::vector<ttmod::ModRunStatus> run_ttmod_entrypoints(const InitCtx& ctx, ttmod::RuntimeOwner* owner) {
    std::vector<ttmod::ModRunStatus> none;
    ttmod::ScriptVm* vm = owner ? owner->vm() : nullptr;
    if (!vm) return none;
    // Selection through the tested collector (PR 33): one pass per script
    // runtime; a non-Lua/Luau runtime maps to a marker the collector
    // rejects. A mod may declare BOTH script runtimes (review 2026-10-16:
    // the old loop broke at the first match and silently dropped the other
    // entrypoint) - one candidate PER declared runtime, each carrying its
    // own entrypoint; the per-runtime collect passes below pick their own.
    std::vector<ttmod::ScriptModEntry> cands;
    std::map<std::string, std::string> dirs;
    std::map<std::string, std::vector<ttmod::Permission>> perms; // declared (PR 17 filtering)
    for (auto& s : ctx.all) {
        const auto& m = s.manifest;
        bool any_script = false;
        for (auto r : m.runtime.runtimes) {
            if (r == ttmod::Runtime::Lua && !m.entrypoints.lua.empty()) {
                cands.push_back({m.identity.id.str(), r, m.entrypoints.lua, true});
                any_script = true;
            } else if (r == ttmod::Runtime::Luau && !m.entrypoints.luau.empty()) {
                cands.push_back({m.identity.id.str(), r, m.entrypoints.luau, true});
                any_script = true;
            }
        }
        if (!any_script)
            cands.push_back({m.identity.id.str(), ttmod::Runtime::TelltaleLua, "", true}); // collector rejects
        dirs[m.identity.id.str()] = s.dir;
        perms[m.identity.id.str()] = m.runtime.permissions;
    }
    // Lua mods on the owner VM (created first); Luau mods on the Luau VM.
    // No VM for a runtime = every selected mod records a Backend failure
    // with the runner's matching message (no silent skips).
    std::vector<ttmod::ModRunStatus> statuses;
    // Entrypoint read: unreadable/oversized -> Entrypoint-stage failure with
    // the reader's exact error; empty file -> the runner's empty-chunk
    // Entrypoint failure. Never a truncated prefix (review 2026-10-16).
    auto fail_read = [&](const ttmod::SelectedEntrypoint& s, const ttmod::Error& e) {
        statuses.push_back(ttmod::ModRunStatus{
            s.id, ttmod::ModRunState::Failed,
            {ttmod::ModStage::Entrypoint, e}, 1});
    };
    std::vector<ttmod::ModScript> lua_items;
    for (auto& s : ttmod::collect_script_entrypoints(cands, ttmod::Runtime::Lua)) {
        auto rd = read_entrypoint(ttmod_win::join(dirs[s.id], s.entrypoint));
        if (!rd.ok()) {
            fail_read(s, rd.error());
            continue;
        }
        lua_items.push_back({s.id, ttmod::Runtime::Lua, s.entrypoint, std::move(rd.value()),
                             perms.count(s.id) ? perms[s.id] : std::vector<ttmod::Permission>{}});
    }
    if (!lua_items.empty()) {
        auto st = ttmod::run_mod_entrypoints(*vm, lua_items);
        statuses.insert(statuses.end(), st.begin(), st.end());
    }
    std::vector<ttmod::ModScript> luau_items;
    for (auto& s : ttmod::collect_script_entrypoints(cands, ttmod::Runtime::Luau)) {
        auto rd = read_entrypoint(ttmod_win::join(dirs[s.id], s.entrypoint));
        if (!rd.ok()) {
            fail_read(s, rd.error());
            continue;
        }
        luau_items.push_back({s.id, ttmod::Runtime::Luau, s.entrypoint, std::move(rd.value()),
                              perms.count(s.id) ? perms[s.id] : std::vector<ttmod::Permission>{}});
    }
    if (!luau_items.empty()) {
        if (g_luau_vm != nullptr) {
            auto st = ttmod::run_mod_entrypoints(*g_luau_vm, luau_items);
            statuses.insert(statuses.end(), st.begin(), st.end());
        } else {
            for (auto& i : luau_items)
                statuses.push_back(ttmod::ModRunStatus{
                    i.id, ttmod::ModRunState::Failed,
                    {ttmod::ModStage::Backend,
                     {"run-entrypoint", i.chunk_name, ttmod::errcat::kType, "no Luau VM (create failed)"}},
                    1});
        }
    }
    if (statuses.empty()) return none;
    ttmod::Logger lg;
    if (lg.open(ctx.logpath)) {
        char m[128];
        size_t failed = 0;
        for (auto& s : statuses)
            if (s.state == ttmod::ModRunState::Failed) {
                ++failed;
                lg.info("scripts: " + s.id + " failed: " + s.last_error_line());
            }
        snprintf(m, sizeof m, "scripts: %u ran, %u failed", (unsigned)statuses.size(), (unsigned)failed);
        lg.info(m);
    }
    return statuses;
}

static void init_mods(const InitCtx& ctx, ttmod::RuntimeOwner* owner) {
    ttmod_win::mods_init(ctx.all, ctx.gamedir.c_str(), ctx.logpath.c_str(), owner);
}

static void store_menu_snapshot(const InitCtx& ctx, const std::vector<ttmod::ModRunStatus>& scripts) {
    ttmod_win::mods_store_menu(ctx.all, ctx.disc.disabled, ctx.plan, scripts);
}

// Background update check (NeoForge VersionChecker shape, TTMod rules):
// one async GET of update.json from the repo, version compare against
// kVersion, result shown in the Mods menu. NEVER blocks init, never
// downloads updates (managers/players fetch), never retries. Opt out:
// TTMOD_NO_UPDATE_CHECK=1 or config/no-update-check[.txt]. All failures
// are silent (offline is a normal state). The thread is detached and
// process-lifetime: process exit reclaims it.
static void start_update_check(const InitCtx& ctx) {
    char env[8] = {};
    if (GetEnvironmentVariableA("TTMOD_NO_UPDATE_CHECK", env, sizeof env) > 0) return;
    if (GetFileAttributesA(ttmod_win::join(ctx.gamedir, "config\\no-update-check").c_str()) != INVALID_FILE_ATTRIBUTES)
        return;
    if (GetFileAttributesA(ttmod_win::join(ctx.gamedir, "config\\no-update-check.txt").c_str()) !=
        INVALID_FILE_ATTRIBUTES)
        return;
    std::string logpath = ctx.logpath;
    std::thread([logpath]() {
        HINTERNET h_internet = InternetOpenA("TTMod", INTERNET_OPEN_TYPE_DIRECT, nullptr, nullptr, 0);
        if (!h_internet) return;
        DWORD timeout_ms = 5000;
        InternetSetOptionA(h_internet, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout_ms, sizeof timeout_ms);
        InternetSetOptionA(h_internet, INTERNET_OPTION_SEND_TIMEOUT, &timeout_ms, sizeof timeout_ms);
        InternetSetOptionA(h_internet, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout_ms, sizeof timeout_ms);
        HINTERNET h_url =
            InternetOpenUrlA(h_internet, "https://raw.githubusercontent.com/blazebsc/ttmod/master/update.json", nullptr,
                             0, INTERNET_FLAG_RELOAD | INTERNET_FLAG_SECURE, 0);
        if (!h_url) {
            InternetCloseHandle(h_internet);
            return;
        }
        std::string body;
        char buf[4096];
        DWORD got = 0;
        while (body.size() < 65536 && InternetReadFile(h_url, buf, sizeof buf, &got) && got > 0) body.append(buf, got);
        InternetCloseHandle(h_url);
        InternetCloseHandle(h_internet);
        if (body.empty()) return;
        std::string remote;
        try {
            auto j = ttmod::parse_json_value(body);
            if (!j.ok()) return;
            const auto& root = j.value();
            auto it = root.find("version");
            if (it == root.end() || !it->is_string()) return;
            remote = it->get<std::string>();
        } catch (...) {
            return;
        }
        auto rv = ttmod::Version::parse(remote);
        auto cv = ttmod::Version::parse(ttmod::kVersion);
        if (!rv.ok() || !cv.ok()) return;
        if (rv.value().compare(cv.value()) > 0) {
            ttmod_win::mods_set_update_available(remote);
            ttmod::Logger lg;
            if (lg.open(logpath))
                lg.info("[TTMod] update available: " + remote + " (current " + ttmod::kVersion +
                        ") - see the Mods menu");
        }
    }).detach();
}

// Foreign loose-file mod auto-import: a GameBanana/Nexus .zip dropped in
// mods/ (no root manifest.json, loose .d3dtx/.d3dmesh payloads) is
// converted in the background into a regular TTMod mod folder. Discovery
// for THIS launch already ran, so the converted mod loads from the next
// launch - the log line says so. Safe mode skips it (third-party mods
// inert means no new third-party content materializes either). Opt out:
// TTMOD_NO_FOREIGN_IMPORT=1 or config/no-foreign-import[.txt].
static void start_foreign_import(const InitCtx& ctx) {
    if (ctx.safe_mode) return;
    char env[8] = {};
    if (GetEnvironmentVariableA("TTMOD_NO_FOREIGN_IMPORT", env, sizeof env) > 0) return;
    if (GetFileAttributesA(ttmod_win::join(ctx.gamedir, "config\\no-foreign-import").c_str()) !=
        INVALID_FILE_ATTRIBUTES)
        return;
    if (GetFileAttributesA(ttmod_win::join(ctx.gamedir, "config\\no-foreign-import.txt").c_str()) !=
        INVALID_FILE_ATTRIBUTES)
        return;
    std::string logpath = ctx.logpath;
    std::string mods_dir = ttmod_win::join(ctx.gamedir, "mods");
    std::string archives_dir = ttmod_win::join(ctx.gamedir, "archives");
    std::thread([logpath, mods_dir, archives_dir]() {
        auto report = ttmod::import_foreign_mods(mods_dir, archives_dir);
        if (report.log.empty()) return;
        ttmod::Logger lg;
        if (!lg.open(logpath)) return;
        for (auto& line : report.log) lg.info("[TTMod] foreign-import: " + line);
    }).detach();
}

// Managed resdesc install: enabled mods' resdesc/ folders (loose
// _resdesc_50_*.lua + custom .ttarch2) are synced into the game's
// archives/ folder - the only place the engine registers resource
// sets from - tracked so disable/delete/safe-mode removes them
// again. Runs right after the plan exists, before runtime prepare,
// to win the boot-scan race in practice; worst case the set lands
// next launch (the log line says what happened). Safe mode needs no
// special case: the plan blocks everything, so the desired set is
// empty and stale installs are cleaned up.
static void install_resdesc_packages(InitCtx& ctx) {
    std::vector<ttmod::ResdescSourceMod> mods;
    for (auto& m : ctx.plan.load_order) mods.push_back({m.id.str(), m.dir});
    auto report = ttmod::sync_resdesc_installs(mods, ttmod_win::join(ctx.gamedir, "archives"),
                                               ttmod_win::join(ctx.gamedir, "ttmod\\resdesc-installed.txt"));
    if (report.log.empty()) return;
    ttmod::Logger lg;
    if (!lg.open(ctx.logpath)) return;
    for (auto& line : report.log) lg.info("[TTMod] resdesc: " + line);
}

static void init_menu(const InitCtx& ctx, ttmod::RuntimeOwner* owner) {
    ttmod_win::menumods_init(ctx.gamedir.c_str(), ctx.logpath.c_str(), owner);
    ttmod_win::stage(ctx.logpath.c_str(), "init thread done (mods+plugins ready)");
}

// Production script bindings (PR 30 wiring): the minimal host surface —
// ttmod.log.info(msg) — so a script mod can prove it ran and talk to the
// same log everything else does. The fuller ttmod.* surface is planned;
// this is the one binding verification actually needs.
static std::string g_script_logpath;
static std::string g_script_gamedir;
static ttmod::RuntimeOwner* g_script_owner = nullptr;
static ttmod::Result<ttmod::Value> script_log_info(ttmod::CallCtx& c) {
    ttmod::Logger lg;
    if (lg.open(g_script_logpath)) lg.info("scripts: " + c.arg_str(0));
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::nil());
}
static ttmod::Result<ttmod::Value> script_log_warn(ttmod::CallCtx& c) {
    ttmod::Logger lg;
    if (lg.open(g_script_logpath)) lg.warn("scripts: " + c.arg_str(0));
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::nil());
}
static ttmod::Result<ttmod::Value> script_log_error(ttmod::CallCtx& c) {
    ttmod::Logger lg;
    if (lg.open(g_script_logpath)) lg.error("scripts: " + c.arg_str(0));
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::nil());
}
// ttmod.version: read-only, ungated (knowing the host version harms nothing).
static ttmod::Result<ttmod::Value> script_version(ttmod::CallCtx&) {
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::string(ttmod::kVersion));
}
// Mod identity rows come from the owner's prepared ModPlan (the
// runtime-owned source of truth), NOT the loader menu store: script
// bindings must not depend on menu-store population order. Semantics
// mirror the menu store exactly (load_order = enabled, disabled =
// off, id-sorted; has_plugin = resolved DLL on disk for loadable
// mods, declared plugin path for disabled ones).
struct PlanRow {
    std::string id;
    std::string version;
    bool enabled = false;
    bool has_plugin = false;
    bool packaged = false;
    std::string recommend; // soft-dependency notice, empty when none
    const ttmod::ModManifest* manifest = nullptr;
};
static std::vector<PlanRow> plan_rows() {
    std::vector<PlanRow> rows;
    if (!g_script_owner) return rows;
    const ttmod::ModPlan& plan = g_script_owner->plan();
    for (auto& m : plan.load_order) {
        PlanRow r;
        r.id = m.id.str();
        r.version = m.manifest.identity.version.str();
        r.enabled = true;
        std::string prel = m.manifest.plugin.path.empty() ? "plugin.dll" : m.manifest.plugin.path;
        DWORD a = GetFileAttributesA(ttmod_win::join(m.dir, ttmod_win::to_win(prel)).c_str());
        r.has_plugin = a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
        r.packaged = m.packaged();
        r.recommend = plan.warning_reason(m.id);
        r.manifest = &m.manifest;
        rows.push_back(std::move(r));
    }
    for (auto& d : plan.disabled) {
        PlanRow r;
        r.id = d.id.str();
        r.version = d.manifest.identity.version.str();
        r.enabled = false;
        r.has_plugin = !d.manifest.plugin.path.empty();
        r.packaged = d.packaged();
        r.manifest = &d.manifest;
        rows.push_back(std::move(r));
    }
    std::sort(rows.begin(), rows.end(), [](const PlanRow& a, const PlanRow& b) { return a.id < b.id; });
    return rows;
}
static ttmod::Value plan_row_value(const PlanRow& r) {
    auto fields = std::make_shared<ttmod::Value::Fields>();
    fields->emplace_back("id", ttmod::Value::string(r.id));
    fields->emplace_back("version", ttmod::Value::string(r.version));
    fields->emplace_back("enabled", ttmod::Value::boolean(r.enabled));
    fields->emplace_back("has_plugin", ttmod::Value::boolean(r.has_plugin));
    fields->emplace_back("packaged", ttmod::Value::boolean(r.packaged));
    fields->emplace_back("recommend", ttmod::Value::string(r.recommend));
    if (r.manifest) {
        const auto& p = r.manifest->presentation;
        fields->emplace_back("license", ttmod::Value::string(p.license));
        std::string authors;
        for (auto& a : p.authors) {
            if (!authors.empty()) authors += ", ";
            authors += a;
        }
        fields->emplace_back("authors", ttmod::Value::string(authors));
        fields->emplace_back("homepage", ttmod::Value::string(p.homepage));
        fields->emplace_back("update_url", ttmod::Value::string(p.update_url));
        auto apis = std::make_shared<ttmod::Value::Fields>();
        for (auto& [name, ver] : ttmod_win::plugins_api_versions(r.id))
            apis->emplace_back(name, ttmod::Value::string(ver));
        fields->emplace_back("apis", ttmod::Value::object(apis));
    }
    return ttmod::Value::object(fields);
}
// Manifest by id from the plan (load order, then blocked, then disabled).
static bool plan_manifest(const std::string& id, ttmod::ModManifest& out) {
    if (!g_script_owner) return false;
    auto parsed = ttmod::ModId::parse(id);
    if (!parsed.ok()) return false;
    const ttmod::ModPlan& plan = g_script_owner->plan();
    if (const ttmod::LoadedMod* m = plan.find(parsed.value())) {
        out = m->manifest;
        return true;
    }
    for (auto& m : plan.blocked_mods)
        if (m.id.str() == id) {
            out = m.manifest;
            return true;
        }
    for (auto& d : plan.disabled)
        if (d.id.str() == id) {
            out = d.manifest;
            return true;
        }
    return false;
}
// ttmod.mods.list: gated on the CALLING MOD's declared mods.read (PR 17
// capability filtering - undeclared -> structured refusal). Reads the
// owner's ModPlan, the same source the menu store is built from.
static ttmod::Result<ttmod::Value> script_mods_list(ttmod::CallCtx&) {
    if (!ttmod::caller_permitted(ttmod::Permission::ModsRead))
        return ttmod::Result<ttmod::Value>::fail(ttmod::Error{
            "mods", "list", ttmod::errcat::kType,
            "mods.read not granted (add \"mods.read\" to \"permissions\" in manifest.json, then restart)"});
    auto items = std::make_shared<ttmod::Value::ArrayVec>();
    for (auto& r : plan_rows()) items->push_back(plan_row_value(r));
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::array(items));
}
// ttmod.mods.get(id): one mod row, or nil when not installed. Same gate.
static ttmod::Result<ttmod::Value> script_mods_get(ttmod::CallCtx& c) {
    if (!ttmod::caller_permitted(ttmod::Permission::ModsRead))
        return ttmod::Result<ttmod::Value>::fail(ttmod::Error{
            "mods", "get", ttmod::errcat::kType,
            "mods.read not granted (add \"mods.read\" to \"permissions\" in manifest.json, then restart)"});
    std::string want = c.arg_str(0);
    for (auto& r : plan_rows())
        if (r.id == want) return ttmod::Result<ttmod::Value>::ok(plan_row_value(r));
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::nil());
}
// ttmod.game.state: passive observed-state counters (same snapshot the
// plugins' get_state reads). Gated on game.read.
static ttmod::Result<ttmod::Value> script_game_state(ttmod::CallCtx&) {
    if (!ttmod::caller_permitted(ttmod::Permission::GameRead))
        return ttmod::Result<ttmod::Value>::fail(ttmod::Error{
            "game", "state", ttmod::errcat::kType,
            "game.read not granted (add \"game.read\" to \"permissions\" in manifest.json, then restart)"});
    ttmod::GameSnapshot s = ttmod_win::events_game_snapshot();
    auto eps = std::make_shared<ttmod::Value::ArrayVec>();
    for (int e : s.episodes_seen) eps->push_back(ttmod::Value::number(e));
    auto fields = std::make_shared<ttmod::Value::Fields>();
    fields->emplace_back("episodes", ttmod::Value::array(eps));
    fields->emplace_back("archives", ttmod::Value::number(s.archives_opened));
    fields->emplace_back("resdesc", ttmod::Value::number(s.resdesc_opened));
    fields->emplace_back("saves", ttmod::Value::number(s.saves_observed));
    fields->emplace_back("others", ttmod::Value::number(s.others_opened));
    fields->emplace_back("save_dir", ttmod::Value::string(s.save_dir));
    std::string v;
    auto add_state = [&](const char* name, const char* key) {
        if (ttmod_win::script_runtime_game_get(key, &v)) fields->emplace_back(name, ttmod::Value::string(v));
        else fields->emplace_back(name, ttmod::Value::string(""));
    };
    add_state("screen", "state.screen");
    add_state("last_scene", "state.last_scene");
    add_state("episode", "state.episode");
    add_state("choice", "state.choice");
    add_state("save_slot", "state.save_slot");
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::object(fields));
}
// ttmod.config.get/set: the CALLING mod's own config (schema from its
// manifest, values from config/<id>.json), validated by the same core
// rules the Mods menu uses. Own-config only, so no permission gate -
// the caller id comes from the entrypoint guard, never from arguments.
static bool config_caller(ttmod::ModManifest& out, std::string& id) {
    id = ttmod::caller_mod_id();
    if (id.empty()) return false;
    return plan_manifest(id, out);
}
static std::string config_path(const std::string& id) {
    return g_script_gamedir + "\\config\\" + id + ".json";
}
static ttmod::Result<ttmod::Value> script_config_get(ttmod::CallCtx& c) {
    ttmod::ModManifest m;
    std::string id;
    if (!config_caller(m, id))
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"config", "get", ttmod::errcat::kType, "no caller context (own config only)"});
    std::string key = c.arg_str(0);
    auto text = ttmod::file_io::read_file_bounded(config_path(id), 1u << 20);
    ttmod::ConfigFile file;
    if (text.ok()) {
        auto parsed = ttmod::parse_config_file(text.value());
        if (parsed.ok()) file = parsed.value();
    }
    auto eff = ttmod::config_effective(m.presentation.config, file);
    auto it = eff.find(key);
    if (it == eff.end())
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"config", "get", ttmod::errcat::kRange, "unknown key '" + key + "'"});
    const ttmod::ConfigValue& v = it->second;
    switch (v.type) {
        case ttmod::ConfigValue::Type::BOOL: return ttmod::Result<ttmod::Value>::ok(ttmod::Value::boolean(v.b));
        case ttmod::ConfigValue::Type::INT: return ttmod::Result<ttmod::Value>::ok(ttmod::Value::number((double)v.i));
        case ttmod::ConfigValue::Type::FLOAT: return ttmod::Result<ttmod::Value>::ok(ttmod::Value::number(v.f));
        case ttmod::ConfigValue::Type::STR: return ttmod::Result<ttmod::Value>::ok(ttmod::Value::string(v.s));
        default: return ttmod::Result<ttmod::Value>::ok(ttmod::Value::nil());
    }
}
// ttmod.config.get_all(): every effective value as one object (schema order).
static ttmod::Result<ttmod::Value> script_config_get_all(ttmod::CallCtx&) {
    ttmod::ModManifest m;
    std::string id;
    if (!config_caller(m, id))
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"config", "get_all", ttmod::errcat::kType, "no caller context (own config only)"});
    auto text = ttmod::file_io::read_file_bounded(config_path(id), 1u << 20);
    ttmod::ConfigFile file;
    if (text.ok()) {
        auto parsed = ttmod::parse_config_file(text.value());
        if (parsed.ok()) file = parsed.value();
    }
    auto eff = ttmod::config_effective(m.presentation.config, file);
    auto fields = std::make_shared<ttmod::Value::Fields>();
    for (auto& o : m.presentation.config) {
        const ttmod::ConfigValue& v = eff[o.key];
        ttmod::Value val;
        switch (v.type) {
            case ttmod::ConfigValue::Type::BOOL: val = ttmod::Value::boolean(v.b); break;
            case ttmod::ConfigValue::Type::INT: val = ttmod::Value::number((double)v.i); break;
            case ttmod::ConfigValue::Type::FLOAT: val = ttmod::Value::number(v.f); break;
            case ttmod::ConfigValue::Type::STR: val = ttmod::Value::string(v.s); break;
            default: val = ttmod::Value::nil(); break;
        }
        fields->emplace_back(o.key, std::move(val));
    }
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::object(fields));
}
static ttmod::Result<ttmod::Value> script_config_set(ttmod::CallCtx& c) {
    ttmod::ModManifest m;
    std::string id;
    if (!config_caller(m, id))
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"config", "set", ttmod::errcat::kType, "no caller context (own config only)"});
    std::string key = c.arg_str(0);
    const ttmod::Value* v = c.arg(1);
    std::string valstr;
    if (!v || v->kind() == ttmod::Value::Kind::Nil)
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"config", "set", ttmod::errcat::kType, "nil value"});
    if (v->kind() == ttmod::Value::Kind::Bool) {
        valstr = v->as_bool() ? "true" : "false";
    } else if (v->kind() == ttmod::Value::Kind::Number) {
        double d = v->as_number();
        char buf[64];
        if (d == (double)(long long)d && d > -9.0e18 && d < 9.0e18)
            snprintf(buf, sizeof buf, "%lld", (long long)d);
        else
            snprintf(buf, sizeof buf, "%.17g", d);
        valstr = buf;
    } else if (v->kind() == ttmod::Value::Kind::String) {
        valstr = v->as_string();
    } else {
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"config", "set", ttmod::errcat::kType, "unsupported value type"});
    }
    std::string path = config_path(id);
    auto cur = ttmod::file_io::read_file_bounded(path, 1u << 20);
    auto applied = ttmod::apply_config_value(m.presentation.config, cur.ok() ? cur.value() : std::string(),
                                             key, valstr);
    if (!applied.ok()) return ttmod::Result<ttmod::Value>::fail(applied.error());
    if (!ttmod::file_io::write_file_atomic(path, applied.value()))
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"config", path, ttmod::errcat::kIO, "cannot write config file"});
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::boolean(true));
}
// ttmod.game.on_script(name, lua_source): register a function on the game's
// Lua states via TTMOD_SCRIPT_HOOKS that runs when the named game script
// loads (after ScriptManager::LoadResource returns; globals are defined).
// The source is Lua for the game's Lua world (bare sandbox), not TTMod Lua.
// Gated on game.lua (same power class as ttmod.ui.queue).
static ttmod::Result<ttmod::Value> script_game_on_script(ttmod::CallCtx& c) {
    if (!ttmod::caller_permitted(ttmod::Permission::GameLua))
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"game", "on_script", ttmod::errcat::kType,
                         "game.lua not granted (add \"game.lua\" to \"permissions\" in manifest.json, then restart)"});
    std::string raw = c.arg_str(0);
    std::string key = ttmod::script_hook_key(raw);
    if (key.empty())
        return ttmod::Result<ttmod::Value>::fail(ttmod::Error{
            "game", "on_script", ttmod::errcat::kType, "script name must be a lowercase basename like menu_main.lua"});
    std::string src = c.arg_str(1);
    if (src.empty() || src.size() > 65536 || src.find('\0') != std::string::npos)
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"game", "on_script", ttmod::errcat::kRange, "lua source empty, NUL, or over 64KiB"});
    std::string chunk;
    chunk.reserve(src.size() + 320);
    chunk += "TTMOD_SCRIPT_HOOKS = TTMOD_SCRIPT_HOOKS or {} ";
    chunk += "do local __t = TTMOD_SCRIPT_HOOKS[\"" + key + "\"] or {} ";
    chunk += "__t[#__t + 1] = function(__script_name) ";
    chunk += src;
    chunk += "\nend TTMOD_SCRIPT_HOOKS[\"" + key + "\"] = __t end";
    if (!ttmod::uiqueue_push(chunk))
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"game", "on_script", ttmod::errcat::kRange, "ui queue full (hook dropped)"});
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::boolean(true));
}
// ttmod.ui.queue(source): queue a Lua chunk into the GAME's Lua states
// (same bridge drain native plugins use via queue_ui_chunk). Gated on
// the game.lua permission - this is telltale-lua-class power.
static ttmod::Result<ttmod::Value> script_ui_queue(ttmod::CallCtx& c) {
    if (!ttmod::caller_permitted(ttmod::Permission::GameLua))
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"ui", "queue", ttmod::errcat::kType,
                         "game.lua not granted (add \"game.lua\" to \"permissions\" in manifest.json, then restart)"});
    std::string code = c.arg_str(0);
    if (code.empty() || code.size() > 65536)
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"ui", "queue", ttmod::errcat::kRange, "chunk empty or over 64KiB"});
    if (!ttmod::uiqueue_push(code))
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"ui", "queue", ttmod::errcat::kRange, "ui queue full (chunk dropped)"});
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::boolean(true));
}
// Caller's effective mod dir (load_order only - scripts only run for
// loadable mods). Empty when unknown/outside an entrypoint run.
static std::string caller_mod_dir() {
    std::string id = ttmod::caller_mod_id();
    if (id.empty() || !g_script_owner) return "";
    auto parsed = ttmod::ModId::parse(id);
    if (!parsed.ok()) return "";
    const ttmod::LoadedMod* m = g_script_owner->plan().find(parsed.value());
    return m ? m->dir : std::string();
}
// ttmod.fs.read(rel) / write(rel, data): files inside the CALLING mod's
// own effective dir only (unpacked mods: their folder; packaged mods:
// their cache dir). Relative paths validated by core rules (no escape,
// no absolute/drive); 1MiB caps. Gated filesystem.read/write.
static ttmod::Result<ttmod::Value> script_fs_read(ttmod::CallCtx& c) {
    if (!ttmod::caller_permitted(ttmod::Permission::FilesystemRead))
        return ttmod::Result<ttmod::Value>::fail(ttmod::Error{
            "fs", "read", ttmod::errcat::kType,
            "filesystem.read not granted (add \"filesystem.read\" to \"permissions\" in manifest.json, then restart)"});
    std::string dir = caller_mod_dir();
    if (dir.empty())
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"fs", "read", ttmod::errcat::kType, "no caller context (own dir only)"});
    auto rel = ttmod::validate_mod_relative_path(c.arg_str(0));
    if (!rel.ok()) return ttmod::Result<ttmod::Value>::fail(rel.error());
    auto data = ttmod::file_io::read_file_bounded(dir + "/" + rel.value(), 1u << 20);
    if (!data.ok()) return ttmod::Result<ttmod::Value>::fail(data.error());
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::string(data.value()));
}
static ttmod::Result<ttmod::Value> script_fs_write(ttmod::CallCtx& c) {
    if (!ttmod::caller_permitted(ttmod::Permission::FilesystemWrite))
        return ttmod::Result<ttmod::Value>::fail(ttmod::Error{"fs", "write", ttmod::errcat::kType,
                                                              "filesystem.write not granted (add \"filesystem.write\" "
                                                              "to \"permissions\" in manifest.json, then restart)"});
    std::string dir = caller_mod_dir();
    if (dir.empty())
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"fs", "write", ttmod::errcat::kType, "no caller context (own dir only)"});
    auto rel = ttmod::validate_mod_relative_path(c.arg_str(0));
    if (!rel.ok()) return ttmod::Result<ttmod::Value>::fail(rel.error());
    std::string data = c.arg_str(1);
    if (data.size() > (1u << 20))
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"fs", "write", ttmod::errcat::kRange, "data over 1MiB"});
    std::string path = dir + "/" + rel.value();
    std::error_code ec;
    std::filesystem::path parent = std::filesystem::path(path).parent_path();
    if (!parent.empty()) std::filesystem::create_directories(parent, ec);
    if (!ttmod::file_io::write_file_atomic(path, data))
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"fs", path, ttmod::errcat::kIO, "cannot write file"});
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::boolean(true));
}
// ttmod.apis.get(id): declared native API map (name -> version) for an
// installed mod, or nil for an unknown id. Gated mods.read.
static ttmod::Result<ttmod::Value> script_apis_get(ttmod::CallCtx& c) {
    if (!ttmod::caller_permitted(ttmod::Permission::ModsRead))
        return ttmod::Result<ttmod::Value>::fail(ttmod::Error{
            "apis", "get", ttmod::errcat::kType,
            "mods.read not granted (add \"mods.read\" to \"permissions\" in manifest.json, then restart)"});
    std::string want = c.arg_str(0);
    bool installed = false;
    for (auto& r : plan_rows())
        if (r.id == want) {
            installed = true;
            break;
        }
    if (!installed) return ttmod::Result<ttmod::Value>::ok(ttmod::Value::nil());
    auto fields = std::make_shared<ttmod::Value::Fields>();
    for (auto& [name, ver] : ttmod_win::plugins_api_versions(want))
        fields->emplace_back(name, ttmod::Value::string(ver));
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::object(fields));
}
// ttmod.apis.list(): object map mod id -> {api name -> version}, only for
// installed mods that declared at least one API. Gated mods.read.
static ttmod::Result<ttmod::Value> script_apis_list(ttmod::CallCtx&) {
    if (!ttmod::caller_permitted(ttmod::Permission::ModsRead))
        return ttmod::Result<ttmod::Value>::fail(ttmod::Error{
            "apis", "list", ttmod::errcat::kType,
            "mods.read not granted (add \"mods.read\" to \"permissions\" in manifest.json, then restart)"});
    auto root = std::make_shared<ttmod::Value::Fields>();
    for (auto& r : plan_rows()) {
        auto ver = ttmod_win::plugins_api_versions(r.id);
        if (ver.empty()) continue;
        auto fields = std::make_shared<ttmod::Value::Fields>();
        for (auto& [name, v] : ver) fields->emplace_back(name, ttmod::Value::string(v));
        root->emplace_back(r.id, ttmod::Value::object(fields));
    }
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::object(root));
}
// ttmod.events.on("script_loaded", fn): callback receives the lowercase
// script basename on the script pump thread. Returns a cancellation token.
static ttmod::Result<ttmod::Value> script_events_on(ttmod::CallCtx& c) {
    std::string ev = c.arg_str(0);
    auto cb = c.take_callback(1);
    if (!cb.ok()) return ttmod::Result<ttmod::Value>::fail(cb.error());
    ttmod::ScriptVm* vm = c.callback_vm();
    if (!vm) return ttmod::Result<ttmod::Value>::fail(ttmod::Error{"events", "on", ttmod::errcat::kIO, "no script VM"});
    int tok = ttmod_win::script_runtime_events_on(ev, vm, cb.value());
    if (tok <= 0)
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"events", "on", ttmod::errcat::kType, "invalid event name"});
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::number(tok));
}
// ttmod.events.emit(name, arg): fire an event to ttmod.events.on subscribers
// (any mod; inter-mod signalling; callbacks run on the pump thread).
static ttmod::Result<ttmod::Value> script_events_emit(ttmod::CallCtx& c) {
    std::string name = c.arg_str(0);
    if (name.empty() || name.size() > 64 || name.rfind("__", 0) == 0)
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"events", "emit", ttmod::errcat::kType, "invalid event name"});
    ttmod_win::script_runtime_notify_event(name, c.arg_str(1));
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::boolean(true));
}
// ttmod.events.off(token) / scheduler.cancel(token) / input.unbind(token).
static ttmod::Result<ttmod::Value> script_cancel_token(ttmod::CallCtx& c) {
    int tok = (int)c.arg_num(0, 0);
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::boolean(ttmod_win::script_runtime_cancel(tok)));
}
static ttmod::Result<ttmod::Value> script_schedule(ttmod::CallCtx& c, bool repeat, const char* name) {
    double sec = c.arg_num(0, 0);
    auto cb = c.take_callback(1);
    if (!cb.ok()) return ttmod::Result<ttmod::Value>::fail(cb.error());
    ttmod::ScriptVm* vm = c.callback_vm();
    if (!vm)
        return ttmod::Result<ttmod::Value>::fail(ttmod::Error{"scheduler", name, ttmod::errcat::kIO, "no script VM"});
    if (!(sec > 0.0))
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"scheduler", name, ttmod::errcat::kRange, "seconds must be > 0"});
    int tok = ttmod_win::script_runtime_timer(sec, repeat, vm, cb.value());
    if (tok <= 0)
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"scheduler", name, ttmod::errcat::kRange, "cannot schedule timer"});
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::number(tok));
}
static ttmod::Result<ttmod::Value> script_scheduler_after(ttmod::CallCtx& c) {
    return script_schedule(c, false, "after");
}
static ttmod::Result<ttmod::Value> script_scheduler_every(ttmod::CallCtx& c) {
    return script_schedule(c, true, "every");
}
// ttmod.input.bind("f6", fn): fires on key-down transitions (Win32 VK names:
// f1..f12, a..z, 0..9, space, enter, esc, tab, shift, ctrl, alt, arrows...).
static ttmod::Result<ttmod::Value> script_input_bind(ttmod::CallCtx& c) {
    std::string key = c.arg_str(0);
    auto cb = c.take_callback(1);
    if (!cb.ok()) return ttmod::Result<ttmod::Value>::fail(cb.error());
    ttmod::ScriptVm* vm = c.callback_vm();
    if (!vm)
        return ttmod::Result<ttmod::Value>::fail(ttmod::Error{"input", "bind", ttmod::errcat::kIO, "no script VM"});
    int tok = ttmod_win::script_runtime_input_bind(key, vm, cb.value());
    if (tok <= 0)
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"input", "bind", ttmod::errcat::kType,
                         "unknown key name (f1..f12, a..z, 0..9, space, enter, esc, tab, shift, ctrl, alt, arrows)"});
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::number(tok));
}
// ttmod.input.is_down("ctrl+f6"): true while every key in the combo is held.
static ttmod::Result<ttmod::Value> script_input_is_down(ttmod::CallCtx& c) {
    return ttmod::Result<ttmod::Value>::ok(
        ttmod::Value::boolean(ttmod_win::script_runtime_input_is_down(c.arg_str(0))));
}
// ttmod.ui.menu_button(label, fn): adds a button row to the Mods list screen;
// fn runs (pump thread) when clicked. Returns a token for ui.remove_button.
static ttmod::Result<ttmod::Value> script_ui_menu_button(ttmod::CallCtx& c) {
    std::string label = c.arg_str(0);
    auto cb = c.take_callback(1);
    if (!cb.ok()) return ttmod::Result<ttmod::Value>::fail(cb.error());
    ttmod::ScriptVm* vm = c.callback_vm();
    if (!vm)
        return ttmod::Result<ttmod::Value>::fail(ttmod::Error{"ui", "menu_button", ttmod::errcat::kIO, "no script VM"});
    int tok = ttmod_win::script_runtime_ui_add(label, vm, cb.value());
    if (tok <= 0)
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"ui", "menu_button", ttmod::errcat::kRange, "invalid label or callback"});
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::number(tok));
}
// ttmod.game.get(key) / ttmod.game.set(key, value): shared gameplay values
// crossed between TTMod Lua/Luau and game Lua hooks (ttmod_kv_get/set).
static ttmod::Result<ttmod::Value> script_game_get(ttmod::CallCtx& c) {
    std::string key = c.arg_str(0);
    if (key.empty())
        return ttmod::Result<ttmod::Value>::fail(ttmod::Error{"game", "get", ttmod::errcat::kType, "empty key"});
    std::string val;
    if (!ttmod_win::script_runtime_game_get(key, &val)) return ttmod::Result<ttmod::Value>::ok(ttmod::Value::nil());
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::string(val));
}
static ttmod::Result<ttmod::Value> script_game_set(ttmod::CallCtx& c) {
    std::string key = c.arg_str(0);
    if (key.empty())
        return ttmod::Result<ttmod::Value>::fail(ttmod::Error{"game", "set", ttmod::errcat::kType, "empty key"});
    const ttmod::Value* v = c.arg(1);
    std::string s;
    if (!v || v->is_nil()) {
        s = "";
    } else if (v->kind() == ttmod::Value::Kind::String) {
        s = v->as_string();
    } else if (v->kind() == ttmod::Value::Kind::Bool) {
        s = v->as_bool() ? "1" : "0";
    } else if (v->kind() == ttmod::Value::Kind::Number) {
        char b[64];
        snprintf(b, sizeof b, "%.17g", v->as_number());
        s = b;
    } else {
        return ttmod::Result<ttmod::Value>::fail(
            ttmod::Error{"game", "set", ttmod::errcat::kType, "value must be string, number, boolean, or nil"});
    }
    ttmod_win::script_runtime_game_set(key, s);
    return ttmod::Result<ttmod::Value>::ok(ttmod::Value::boolean(true));
}
static const ttmod::BindingDesc kScriptBindings[] = {
    {"log", "info", &script_log_info, 1, 1},
    {"log", "warn", &script_log_warn, 1, 1},
    {"log", "error", &script_log_error, 1, 1},
    {"version", "string", &script_version, 0, 0},
    {"mods", "list", &script_mods_list, 0, 0},
    {"mods", "get", &script_mods_get, 1, 1},
    {"config", "get", &script_config_get, 1, 1},
    {"config", "get_all", &script_config_get_all, 0, 0},
    {"config", "set", &script_config_set, 2, 2},
    {"game", "state", &script_game_state, 0, 0},
    {"game", "on_script", &script_game_on_script, 2, 2},
    {"game", "get", &script_game_get, 1, 1},
    {"game", "set", &script_game_set, 2, 2},
    {"events", "on", &script_events_on, 2, 2},
    {"events", "off", &script_cancel_token, 1, 1},
    {"events", "emit", &script_events_emit, 1, 2},
    {"scheduler", "after", &script_scheduler_after, 2, 2},
    {"scheduler", "every", &script_scheduler_every, 2, 2},
    {"scheduler", "cancel", &script_cancel_token, 1, 1},
    {"input", "bind", &script_input_bind, 2, 2},
    {"input", "unbind", &script_cancel_token, 1, 1},
    {"input", "is_down", &script_input_is_down, 1, 1},
    {"ui", "queue", &script_ui_queue, 1, 1},
    {"ui", "menu_button", &script_ui_menu_button, 2, 2},
    {"ui", "remove_button", &script_cancel_token, 1, 1},
    {"apis", "get", &script_apis_get, 1, 1},
    {"apis", "list", &script_apis_list, 0, 0},
    {"fs", "read", &script_fs_read, 1, 1},
    {"fs", "write", &script_fs_write, 2, 2},
};

// PR 30 wiring: replace the owner's Null placeholder with a real Lua VM
// (TTMod-owned, never the game's states). Lua mods then run at init via
// run_ttmod_entrypoints with per-mod envs; failures surface as menu
// warnings. Luau mods run on the Luau VM (same wiring; the library is
// linked since PR 31's completion - see docs/runtime/luau.md).
// Safe mode never reaches here (prepare returns false and vm() is null).
static void wire_script_vm(const InitCtx& ctx, ttmod::RuntimeOwner* owner) {
    if (owner->vm() == nullptr) return; // safe mode / prepare failed: Null-less is fine
    g_script_logpath = ctx.logpath;
    g_script_gamedir = ctx.gamedir;
    g_script_owner = owner;
    // Memory caps (both VMs): 256MB default - generous for mods, bounded
    // for the game process. Instruction budget stays the backend default.
    ttmod::LuaVmOptions lopt;
    lopt.memory_budget_mb = 256;
    auto vm = ttmod::make_lua_vm(owner->api_registry(), nullptr,
                                 std::span<const ttmod::BindingDesc>(kScriptBindings), lopt);
    if (!vm.ok()) {
        ttmod::Logger lg;
        if (lg.open(ctx.logpath))
            lg.info("[TTMod] script VM create failed, mods will report backend failures: " +
                    vm.error().message);
        return; // keep the Null VM: structured failures, never a crash
    }
    owner->set_vm(std::move(vm.value()));
    ttmod::Logger lg;
    bool logopen = lg.open(ctx.logpath);
    if (logopen) lg.info("[TTMod] script VM live (lua 5.4, ttmod.log.info bound)");
    // PR 31 wiring: the Luau VM - same registry (plugin bindings install on
    // both via plugins_set_luau_vm), same bindings table, process-lifetime.
    // Creation failure is logged and leaves g_luau_vm null: Luau mods then
    // record Backend failures (truthful, the Lua path is unaffected).
    ttmod::LuauVmOptions uopt;
    uopt.memory_budget_mb = 256;
    auto luau = ttmod::make_luau_vm(owner->api_registry(), nullptr,
                                    std::span<const ttmod::BindingDesc>(kScriptBindings), uopt);
    if (luau.ok()) {
        static std::unique_ptr<ttmod::ScriptVm> luau_holder; // process lifetime, like the owner
        luau_holder = std::move(luau.value());
        g_luau_vm = luau_holder.get();
        ttmod_win::plugins_set_luau_vm(g_luau_vm);
        if (logopen) lg.info("[TTMod] luau script VM live");
    } else if (logopen) {
        lg.info("[TTMod] luau VM create failed, luau mods report backend failures: " + luau.error().message);
    }
}

static DWORD WINAPI InitThread(LPVOID self) {
    g_t0 = GetTickCount();
    ttmod_win::stage_mark_start();
    InitCtx ctx;
    ctx.self = (HMODULE)self;
    survey_exe_base(ctx);
    ensure_dirs(ctx);
    module_survey(ctx);
    detect_profile(ctx);

    // Hooks + Lua bridge FIRST (v0.12.0 order): the LoadResource detour must
    // be live before plugins queue UI chunks, because the hook is what runs
    // them. A RuntimeOwner is created before the hooks so hooks can observe
    // states through it; it is prepared (non-blocking) after the plan exists.
    ttmod::RuntimeOwner* owner = new ttmod::RuntimeOwner(ctx.prof.c_str(), ctx.logpath.c_str());
    g_runtime_owner = owner; // hooks see it from the first callback
    init_events_hooks_lua(ctx, owner);

    read_modstate(ctx);
    discover_mods(ctx);
    safe_mode_gate(ctx);
    start_foreign_import(ctx); // background; converted mods load next launch
    sync_cache(ctx);
    build_plan(ctx);
    install_resdesc_packages(ctx);

    if (!owner->prepare_runtime(ctx.plan)) {
        ttmod::Logger lg;
        if (lg.open(ctx.logpath)) lg.info("[TTMod] RuntimeOwner prepare failed, continuing without script runtime");
    }

    build_scanned(ctx);
    wire_script_vm(ctx, owner);
    init_plugins(ctx, owner);
    queue_telltale_entrypoints(ctx);
    init_mods(ctx, owner);
    // Menu store BEFORE script entrypoints (review 2026-10-16): the store is
    // what ttmod.mods.list() reads, so populating it after the runner meant
    // scripts saw an EMPTY list at startup. Script statuses attach after the
    // run, keeping the menu's Blocked rows without re-storing everything.
    store_menu_snapshot(ctx, {});
    auto script_status = run_ttmod_entrypoints(ctx, owner);
    ttmod_win::mods_store_script_warnings(script_status);
    init_menu(ctx, owner);
    start_update_check(ctx);
    ttmod_win::script_runtime_start(ctx.logpath.c_str());

    return 0;
}

// Single-init guard. The framework is entered two ways: our dinput8 proxy
// LoadLibrary("ttmod_framework.dll") (DllMain only), or an ASI loader
// (e.g. Ultimate ASI Loader) loading this DLL renamed ttmod_framework.asi
// (DllMain fires, then InitializeASI is called). A named mutex makes init
// once-per-process even across two DLL copies (both loaders active); the
// handle is intentionally never closed.
static volatile LONG g_init_started = 0;
static HANDLE g_init_mutex = nullptr;

static void start_init_once(HMODULE self) {
    if (InterlockedCompareExchange(&g_init_started, 1, 0) != 0) return;
    g_init_mutex = CreateMutexA(nullptr, FALSE, "Local\\TTModFrameworkInit");
    if (g_init_mutex && GetLastError() == ERROR_ALREADY_EXISTS) return; // sibling copy owns init
    DisableThreadLibraryCalls(self);
    HANDLE t = CreateThread(nullptr, 0, InitThread, self, 0, nullptr);
    if (t) CloseHandle(t);
}

// Ultimate ASI Loader entry point: called after LoadLibrary, outside the
// loader lock. No-op when DllMain already started init.
extern "C" __declspec(dllexport) void InitializeASI() {
    HMODULE self = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)&InitializeASI, &self))
        start_init_once(self);
}

BOOL APIENTRY DllMain(HMODULE self, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        start_init_once(self);
    } else if (reason == DLL_PROCESS_DETACH) {
        // LOADER-LOCK POLICY (review 2026-10-16): DETACH runs under the OS
        // loader lock, with other threads still running. Complex teardown
        // there (owner shutdown: destroying mutexes, closing the script
        // VMs, stopping the dispatcher) can deadlock or race - and is
        // pointless at process exit, where the OS reclaims everything. We
        // do not support unloading the framework from a live process (PR
        // 21 policy), so detach does the one safe thing: arm the dead flag
        // (every hook becomes a no-op) and write the exit dump.
        ttmod_win::lua_bridge_shutdown();
        exit_dump();
    }
    return TRUE; // never block the game
}
#endif
