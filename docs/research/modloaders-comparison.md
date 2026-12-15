---
kind: research
title: How other mod loaders work (BepInEx, MelonLoader, Fabric, NeoForge, UE4SS, SKSE/ASI) — and what TTMod already matches
game: 'Minecraft: Story Mode'
date: '2026-12-15'
tags: [modloaders, bepinex, melonloader, fabric, neoforge, ue4ss, skse, asi-loader, comparison]
---

# Modloader comparison (researched 2026-12-15)

Primary docs read: BepInEx docs (v5.4.21), MelonLoader README/wiki,
Fabric `fabric.mod.json` spec, NeoForge modfiles docs, UE4SS README.
ASI Loader / SKSE rows are from their well-known public designs.
TTMod column is from `core/include/ttmod/manifest.hpp` + runtime as
built. Purpose: steal the load-bearing ideas, skip the speculative
ones (hook surface stays demand-driven per api-policy).

## The matrix

| | BepInEx (C#, Unity) | MelonLoader (C#, Unity) | Fabric (Java) | NeoForge (Java) | UE4SS (C++, UE) | TTMod (C++, Telltale) |
|---|---|---|---|---|---|---|
| **Install** | drop `BepInEx/` folder + doorstop proxy next to exe | proxy `version.dll` (renameable to winhttp/dinput8/…) + `MelonLoader/` folder | loader jar invoked by launcher; mods are jars in `mods/` | same jar model, FML-driven | proxy DLL zip extracted into `Binaries/Win64` | `dinput8.dll` + `ttmod_framework.dll` next to exe |
| **Discovery** | scan `BepInEx/plugins/*.dll`, reflect attributes; no attribute = **silently ignored** | scan `Plugins/` (loader plugins) + `Mods/` (game mods), assembly metadata | scan `mods/*.jar` (+ nested jars), read `/fabric.mod.json` at jar root | scan jars, read `META-INF/neoforge.mods.toml` | `Mods/<name>/` folders; C++ mods are DLLs in the mod folder, Lua `main.lua`; presence of `enabled.txt` toggles | scan `mods/` zips + folders, `manifest.json` required; unknown fields rejected |
| **Metadata** | attributes on the class: `[BepInPlugin(guid,name,semver)]` | assembly attributes: id/name/version/author/semver per Melon | `fabric.mod.json`: schemaVersion=1, id (2–64 chars), version (semver-ish) | `neoforge.mods.toml` + `gradle.properties` single-sourced at build | folder name is identity; loose `enabled.txt`; no manifest format | `manifest.json`: id, version, api, games[], arch, priority, enabled, runtimes, permissions, config[], entrypoints, plugin, files{}, depends[], conflicts[] |
| **Entrypoints** | class `BaseUnityPlugin` (MonoBehaviour: Awake/Start/Update…); all plugin classes instantiable | `MelonMod`/`MelonPlugin` subclasses, `OnInitializeMelon`, priority field | `entrypoints.main/client/server` ordered phases; any number of classes/methods per point | single `@Mod` class, one public ctor with injectable args (event bus, container, dist) | Lua `main.lua` per mod; C++ `on_load` mod class registered in code | manifest `entrypoints{lua,luau,game}` + native plugin exports; phase order is ours (plugins → scripts), not declared per-mod |
| **Dependencies** | `[BepInDependency(guid, flags, range)]`: hard = skip+error, soft = load anyway; node-semver ranges (`~1.2`) | semver ranges on Melon attributes; Melons declare `dependencies` with optional flag | `depends` (missing = **crash**), `recommends` (warn), `suggests` (metadata), `breaks` (crash), `conflicts` (warn); value = range or array-or-ranges; `*` = any | `[[dependencies]]` type=required/optional/incompatible/discouraged, `versionRange` (Maven ranges), `ordering` BEFORE/AFTER/NONE, `side`, user-facing `reason` | none (manual `mods.txt` order is the load order) | `depends[{id, constraint}]` hard-only + `conflicts[]`; constraints support `>=` (bare), `<=`, `<`; resolution = topological, blocked mods reported in menu, game still loads |
| **Load order** | dependency-sorted chainloader; cycles error | `loadmodeplugins/loadmodemods` (mode + priorities) | dependency graph; entrypoint phases ordered main→client/server | dependency graph honoring BEFORE/AFTER; cycle = crash (documented) | explicit `mods.txt` list wins; env paths reversed-PATH priority | topological (deps first), then manifest `priority`, then id; blocked mods appended last |
| **Duplicate ids** | GUID dedup — "absolutely must be unique", rename breaks dependents | id dedup with priority/loadmode arbitration | `provides[]` aliases count as present → competing mod not loaded | duplicate mod id prevents load | folder-name collision on filesystem | **all instances rejected** (explicit policy) |
| **Patching** | Harmony runtime patching + MonoMod + Cecil in-memory preloader patchers (separate early phase) | HarmonyX built in; plugins run before mods | Mixin configs declared in metadata; Sponge Mixin apply-time | Mixins + access transformers declared in metadata | direct C++ SDK on reflected UObject system; AOB scans per game config | demand-driven detours only; script API + archive overrides; no general patch framework (deliberate) |
| **Config** | `ConfigFile` binds: `Config.Bind<T>(section,key,default)` → per-plugin `.cfg` | `MelonPreferences` (toml) + per-ML `Loader.cfg`; every config key mirrors a launch flag | none in loader (Cloth Config ecosystem) | code-defined config specs per mod (common/client/server files) | per-mod ini-ish files by convention | **schema in manifest** (`config[]` typed options) rendered by the in-game menu; values in `config/*.json` — ahead of BepInEx/Fabric here |
| **Logging** | per-plugin `ManualLogSource`; BepInEx console + `LogOutput.log` | `MelonLogger` per mod; `MelonLoader/Logs/` rotating (max 10) | game loggers by mod id | FML logger per mod container | UE log + own output | single `ttmod.log` with per-mod tags (`menumods-lua:`, `diag|…` telemetry) |
| **Safe mode** | remove/rename folder (launch flag in newer forks) | `--no-mods` and every Loader.cfg key has a `--melonloader.*` CLI twin | n/a (launcher profiles) | n/a | `--disable-ue4ss` launch arg, no uninstall needed | `TTMOD_SAFE_MODE=1` / `config/safe-mode` ✓ parity |
| **Env gating** | `[BepInProcess(exe)]` per-game filter | per-game support modules | `environment: client/server/*` | `side: CLIENT/SERVER/BOTH` + `dist` param | per-game custom configs (AOB sets) | `games[]` (game:season) + `arch` ✓ parity |
| **Updates** | managers (r2modman/Gale) via Thunderstore | same | Modrinth app ecosystem | Modrinth/CurseForge | manual zip swap; `--ue4ss-path` for testing builds | none yet (catalog.json in mcsm-mods is the seed) |
| **Templates** | `dotnet new bepinex5plugin` official templates, PluginInfo generated from csproj | example repos (TestPlugin/TestMod) | Loom gradle template (MDK-style) | MDK with single-sourced properties | zDEV zip for devs | `examples/` in-repo (hello-lua etc.), no generator |

## C++-specific notes

- **UE4SS** is the closest cousin: proxy-DLL install, Lua-first mods,
  C++ API second, per-game config packs because AOBs drift per build.
  Its `mods.txt` explicit-order + `enabled.txt` toggle is the
  filesystem-native version of our mods.json/in-menu toggles.
  `--disable-ue4ss`/`UE4SS_MODS_PATHS` show the value of launch-time
  overrides that need no reinstall. Its weakness (also ours if we're
  careless): no metadata ⇒ no dependency/conflict intelligence.
- **Ultimate ASI Loader** is the minimalist pole: drop `<anything>.asi`
  next to the exe (or `scripts/`), filename order = load order, no
  manifest, no versions, no conflicts. Fine for 3 mods, falls over at
  30. TTMod's manifest-first design is the deliberate opposite bet.
- **SKSE** shows the strict-gate pole: plugins handshake via
  `SKSEPlugin_Query` (exact runtime-version match required, else the
  plugin refuses) then `SKSEPlugin_Load`. Our profile check
  (`mcsm1_pc_x86 status=supported`, idles otherwise) is the same
  doctrine. SKSE also has a messaging interface between plugins —
  the typed version of our `ttmod.native`/`ttmod.mods.get` sharing.

## What TTMod already matches or beats

- Manifest-first metadata with validation (unknown fields rejected)
  — Fabric/NeoForge class; BepInEx/Melon encode metadata in code,
  which silently ignores malformed mods instead of reporting them.
- depends + version constraints + conflicts + topological order with
  graceful blocked-mod reporting (Fabric/NeoForge *crash* on missing
  deps; we degrade and explain in-menu — better for this audience).
- Typed config schema rendered in-game (beats BepInEx binds and
  Fabric's no-config stance for non-programmer users).
- Safe mode, env gating (`games`/`arch`), priority, duplicate
  rejection, per-mod telemetry tags.

## Gaps worth closing (demand-driven, cheapest first)

1. **Soft dependencies** — Fabric `recommends` / BepInEx soft flag /
   NeoForge `optional`: a mod that works better with another present
   but doesn't require it. Today `depends` is hard-only; adding an
   optional form is a manifest-field + resolver-warning change, and
   the menu can show "recommended mod missing" without blocking.
2. **Relationship reasons** — NeoForge's user-facing `reason` string
   on dependencies/conflicts. Our Blocked rows could quote it.
   Trivial manifest addition.
3. **Presentation metadata** — `license`, `authors`, `homepage`,
   `icon` (Fabric/NeoForge/Thunderstore all carry these; managers
   and catalogs need them). Optional fields, no behavior change.
   mcsm-mods `catalog.json` already anticipates name/version/etc.
4. **Entrypoint phases as contract** — leaders expose ordered
   phases (main→client, plugins→mods, preloader patches before
   everything). Ours exist de facto (probe install order, plugin
   init, script init) but aren't documented as a mod-facing
   contract. Documenting costs nothing; changing order is the risk.
5. **Inter-mod API discovery** — Fabric entrypoint lookup across
   mods is how libraries expose APIs. Ours (`ttmod.mods.get`,
   `ttmod.native.*`) works but is untyped string space. A declared
   `provides`-style API name + version would let library mods exist
   properly (e.g. a future shared skin library). Demand-driven:
   build when the second consumer appears.
6. **Update metadata** — NeoForge `updateJSONURL` pattern maps
   1:1 onto mcsm-mods `catalog.json` (id/version/url/sha256 already
   shaped for it). Loader-side check stays out (offline doctrine);
   managers consume the catalog instead.
7. **Mod template generator** — BepInEx templates / MDKs lower the
   first-mod cliff more than any runtime feature. Ours today:
   copy an `examples/` folder. A tiny `tools/new-mod` script
   (like the skin-converter ride-along pattern) fits the
   make-modding-easy goal directly.

## Addendum 2026-12-15: Telltale-Modding-Group + more loaders

- **Telltale-Modding-Group** (github org): their stack is loose-file
  modding — TelltaleModLauncher (C#, TWD Definitive only, ~2021,
  downloads/copies mod folders into the game), Telltale-Texture-Tool
  (d3dtx↔PNG GUI), DDS-D3DTX-Converter, Telltale Script Editor,
  D3DMESH-Converter (C++), ttarch-docs. No loader DLL, no manifest
  format, no dependency system: mods are archive/resdesc payloads
  copied into the game folder, managed by convention. Validates the
  launcher/manager niche; nothing to adopt mechanically (and tools
  are per-game hardcoded).
- **REFramework** (C++, RE Engine): single `dinput8.dll` install
  (everything inside the proxy), Lua API + C++ plugin system,
  `WINEDLLOVERRIDES="dinput8.dll=n,b"` launch option for Proton,
  mods folder with autorun scripts. Closest install-shape cousin;
  confirms single-DLL + launch-override patterns. (Our two-DLL split
  exists because the packed exe must not be detoured at init — the
  small loader stub + framework split is ours to keep.)
- **ScriptHookV** (GTA V): native `.asi` plugins next to the exe with
  a versioned C API and exact game-version gating — the SKSE
  doctrine again. No metadata/dependencies (ASI pole).

Implemented from the gap list above (same day): soft dependencies
(`optional:true` + `reason`), conflict reasons, presentation
metadata (`license/authors/homepage/icon`), plan warnings surfaced
in log + menu hint row + `ttmod.mods.get`. Remaining gaps:
phase-contract documentation, typed inter-mod API discovery,
template generator.

## Four-audit synthesis (2026-12-15, subagents on Muse Ember)

Four parallel audits (standards / mod-author DX / end-user /
more-loaders hunt: SMAPI, Vortex hardlinks, tModLoader packs,
CyberEngineTweaks returned-table API, Godot profiles, Quilt nested
jars, Sinytra shim pattern, Doorstop flag-twins, OpenMW order-list)
merged into one ranked backlog. Convergent items first.

### P0 — do next (cheap, high leverage)
1. **Ship the `ttmod` CLI in the release zip** (+ one named framework
   zip). Quickstart assumes the CLI exists; authors can't get it.
   (DX#1, EU#2) — **Revised 2026-12-15**: players don't need the CLI
   at all (menu covers list/enable/config; release script is its only
   internal consumer). Ship it only as a separate clearly-labeled
   dev-kit asset for authors (`new`/`check`); player zip stays the
   2 DLLs. If mcsm-mods CI packaging lands, `package` commands go
   internal-only.
2. **`ttmod check <moddir>` preflight** — manifest parse, entrypoint/
   plugin existence, arch check, Lua syntax check where available;
   fix `package validate <folder>`'s misleading "package too large".
   Highest author ROI. (DX#3) — **Done 2026-12-15** (see wrapper note below).
3. **Plugin scaffold that builds**: CMakeLists/build script in
   `--kind plugin` output + SDK-headers zip; `package create` warns
   when a declared plugin is missing (today it silently writes an
   invalid zip). Until then, demote `--kind plugin` in docs. (DX#2)
   — **Done 2026-12-15**: scaffold emits CMakeLists (builds against a
   ttmod checkout via `-DTTMOD_SDK_DIR`, verified end-to-end).

**Wrapper delivery (2026-12-15)**: `ttmod new` emits `ttmodw` +
`ttmodw.bat` + `.ttmod/ttmod-version` into every scaffold — resolve
order `$TTMOD_CLI` → `./ttmod` beside the wrapper → cache → download
pinned release asset. No PATH install, project-pinned CLI, exactly
the Gradle/Maven wrapper pattern. Release packaging still owes the
`ttmod-cli-<ver>-<os>` assets the download URL expects; local
`./ttmod` resolution works today.
4. **Install page rewrite**: Windows (Browse local files) and
   Proton side-by-side, exact launch option
   `WINEDLLOVERRIDES="dinput8.dll=n,b" %command%` (present in
   research/Amethyst JSON, absent from install.md), "wrong build =
   game still plays, mods idle" up front, unsigned-DLL guidance.
   (EU#1/#12/#13)
5. **Crash recovery without the menu**: double-click
   DISABLE/RE-ENABLE-MODS bats (rename mods/ + safe-mode file),
   accept `safe-mode.txt`/`menu-disabled.txt` (hidden extensions!),
   then auto-safe-mode after unclean exit if demand shows.
   (EU#4)
6. **Error strings that name the fix**: permission errors append
   "add X to permissions in manifest.json and restart"; invalid
   config values log a warning instead of silent default;
   Blocked rows end with the next action + homepage URL. (DX#5, EU#6)
7. **Examples index README** ("I want X → copy Y → expect log Z"),
   expected outputs for the top five, Way 5 repointed to the
   minimal plugin example, one manifest exemplifying optional dep
   + reason. (DX#7)
8. **Phase contract in api-policy tiers** (orders already exist:
   plan/store → plugins → TTMod scripts → telltale queue).
   Docs-only. (Standards#1)

### P1 — next tier
9. **Conjunctive version ranges** (`>=1.2 <2.0`, `!=`) + versioned
   conflicts — freeze-point grammar, additive. (Standards#2)
10. **`ttmod.d.lua` annotation stub** shipped in lua/luau scaffolds
    and the SDK zip (UE4SS Types.lua pattern). (DX#8)
11. **`ttmod dev install` + `ttmod log --follow --mod <id>`**
    (last-run-isolated, filtered) — debug loop without full
    hot-reload. (DX#4)
12. **Support bundle bat** (logs + mod list + versions → zip on
    Desktop) and symptom-first troubleshooting (created 2026-12-15
    from install §8). (EU#5, DX#6)
13. **Manifest reference page** + lua.md restructure (shipped API
    first, archaeology below); fix the stale "conflicts keep the
    winner" table row vs reject-all policy. (DX#6)
14. **`provides[]` aliases** for shim/compat mods — build at first
    shim demand. (Standards#3)
15. **Content-pack kind** (SMAPI pattern): entrypoint-less mods
    bound to a host id — mostly declaration over today's files{}
    mods. (Hunt#1)
16. **Skin-first player quickstart**: lead with the converter flow
    (drag PNG → mod), retitle the author quickstart. (EU#7, DX#10)

### P2 — demand-gated / manager-side
17. **Inter-mod API versioning** (declared `register_api` surface +
    version in `ttmod.mods.get`) — build at second consumer.
    (Standards#4, Hunt#4 CET returned-table)
18. **Update metadata**: manifest `update_url`/catalog-shaped JSON,
    rendered from a local catalog file only — no loader network.
    (Standards#5)
19. **Profiles** (Godot pattern): named enabled-sets in menu over
    existing toggles; **pack file** (tModLoader `enabled.json`
    against catalog.json). (Hunt#3/#5)
20. **Ordering edges** (`load_before/after`): build at first
    init-order bug between independent mods. (Standards#6)
21. **Prerelease-aware compare**: only bundled with #9, loudly —
    changes existing verdicts. (Standards#7)

Explicitly rejected by all four audits: loader-side downloading/
networking, in-game console, true hot-reload (init side effects,
no teardown contract), debugger-attach tooling, manual order
lists as primary mechanism, crash-on-missing-deps.

Fixed same-day from audit finds: `--kind game` scaffold now guards
`ttmod_menu_log`; `troubleshooting.md` created (was linked but
missing); install §8 now points to it.

## Deliberate non-goals (confirmed by comparison)

- **General patch framework** (Harmony/Mixin analogues): leaders
  need it because their games expose code; MCSM mods so far need
  hooks at a handful of sites. Policy stays demand-driven.
- **Crash-on-missing-dependency doctrine**: wrong audience. Blocked
  rows with reasons are the TTMod answer.
- **Filename-order loading** (ASI/UE4SS `mods.txt`): manual order
  lists don't scale past a handful of mods and can't express
  conflicts. Topological + priority already covers the need.
