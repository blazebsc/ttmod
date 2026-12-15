---
kind: research
title: MCSM Megathread scrape — findings useful to TTMod
game: 'Minecraft: Story Mode'
date: '2026-12-15'
tags: [megathread, android, ios, macos, mods, respawned, preservation]
---

# MCSM Megathread findings (scraped 2026-12-15)

Source: <https://www.mcsmmegathread.org> (Google Sites, "Megathread v4.2").
Full crawl: 37 pages (link graph is closed — every internal link was
followed; no orphan pages found). Raw HTML + extracted text live outside
the repo at workspace `megathread-scrape/pages|text` (game-community
content, not redistributed here). This file is the curated digest:
facts, versions, paths, and tools relevant to TTMod. Direct game-file
download URLs are deliberately not reproduced — the site's own pages
carry them; tool/mod repository links are kept.

## Site history

- v1: original Reddit megathread (r/MinecraftStoryMode) — preserved as a
  collapsible appendix on `/changelog` (still useful: per-platform
  legit-vs-homebrew routes as of 2023, Myrient/Mariocube ROM sources,
  "DO NOT USE STEAMUNLOCKED/Mercari" warnings).
- v2: Google Docs megathread; v3: Notion thread (Toastito/t0ast1t0);
  v4: current Google Sites build. Downloads for old versions are linked
  from `/changelog`.
- Community: Discord <https://discord.gg/S8GZCebfQp>, contributors get
  edit access via `#mt-requests`.
- Mirror infrastructure: primary host `fastcloud.zzahkaboom24.de`
  (zzahkaboom24, also hosts files), secondary mirror
  `cloud.entitybtw.ru/files/megathread` (entitybtw), plus Filen links,
  archive.org (notably the `telltale-games-ios-archive` collection), and
  Gofile for the plain Windows downloads.

## Game facts

- Delisted from all storefronts **2019-07-25**. Netflix version delisted
  **2022-12-05** (site also says Dec 4 in one place).
- Season One: 8 episodes (released 2015-10-13; base game = eps 1–5,
  Adventure Pass DLC = eps 6–8). `Season Pass` disc shares only Ep1
  on-disc; `Complete Adventure` disc/cartridge has all 8 on-disc.
- Season Two: 5 episodes (2017-07-11). Only one disc edition; episodes
  downloadable except Switch cartridge and Japanese PS4 (on-disc).
  Never released on PS3, Wii U, or Apple TV.
- Site performance ratings (1–10): PC 10 (mods, stable FPS), Linux
  (Wine) 10, Switch 10 ("handheld boost" mode),
  Xbox One/PS4 7 (“higher quality animations”, S2 locked 30 fps),
  Wii U 6, PS3 5, Xbox 360 4, mobile unranked (older devices often run
  it better; modern Android breaks it — see bugs below).
- Legit prices (2026): Steam keys ~$250 base + ~$100 Adventure Pass,
  S2 ~$200; discs much cheaper (Xbox One S1 $20–70, 360 $15–40, PS4
  $25–90, Switch $90/$150+, Wii U $25–45). Discs entitle downloadable
  episodes on modern consoles — not on Xbox 360 (see below).

## Versions per platform (the bits that matter)

### Windows (our TTMod target)

- Reference builds are the GOG installers: S1
  `setup_minecraft_story_mode_2018-02-22_(18805).exe` + Adventure Pass
  `setup_minecraft_story_mode_-_adventure_pass_2018-02-22_(18805).exe`
  (install eps 1–5, exit installer, then run pass for 6–8); S2
  `setup_minecraft_story_mode_-_season_two_update_1_(20515).exe`.
- Megathread offers its own repackaged installers (online: downloads
  content; offline: S1 5.5 GB / S2 7.8 GB), FitGirl repacks (torrent,
  mirrors on entitybtw cloud), SteamRIP pre-installed zips.
- **UWP builds exist, patched to run normally, Windows-only — explicitly
  will NOT work under Wine.** This is a separate binary lineage from the
  classic Steam/GOG build TTMod targets (Denis got the MS Store version
  booting with all episodes and wrote its instructions). If a future
  profile ever targets UWP, expect a different exe/packing story.
- Linux route is just Lutris/Wine on the Windows build; GOG needs the
  Adventure Pass installer run separately via “Run EXE inside Wine
  prefix”. (Matches our Proton testing.)

### Android — the tractable expansion target

Two native **64-bit rebuilt** lineages, by riley + zzahkaboom24:

- **Original Bundle v1.2.1** — vanilla game rebuilt to run on modern
  64-bit devices.
- **Patched Bundle v2.0.1** — same base **plus a built-in mod loader**
  (the `.mod` system below). This is presumably a native-injected build;
  inspecting its `.so` libraries/assets is the first recon step once a
  download completes.

Older 32-bit builds: per-GPU APKs (Adreno / Mali / Tegra / PowerVR,
bundle v1.3.0) — S1 shipped a different binary per GPU family. Legacy
PDALife route (.apk + .obb + data + Telltale folder).

- Package names: `com.telltalegames.minecraft100` (S1),
  `com.telltalegames.minecraft200` (S2).
- Layout: `.obb` in `/Android/obb/<pkg>/`, data in
  `/Android/data/<pkg>/`, and a **`Telltale` folder that must sit at the
  storage root** (outside `Android/`) — misplacement = “Coming Soon”
  episodes (FAQ Q5). FAQ Q6: the Adreno legacy variant reportedly only
  carried Ep1; Mali has all episodes.
- Episodes ship as **feature splits** (`split_episodeX.apk` alongside
  `base.apk`, selected under “Feature Splits” in InstallerX) — the
  low-storage page offers per-episode split packs for both bundles.
- Installers: ZArchiver (recommended), InstallerX Revived (Shizuku/No
  Privilege), Split APKs Installer, SAI / SAI Pro.
- Runs on any Android-based thing: Oculus/Meta headsets, Ouya, Fire
  tablets, Chromebooks (Developer Mode, wipes device), Android TV,
  Fire TV (via the Android package + controller).
- Modern-Android breakage is real (see Common bugs) — that's precisely
  why the 64-bit rebuilds exist.

#### The `.mod` system (patched bundles only)

- A `.mod` file is **a renamed zip**. Import methods: tap the file in a
  browser, share-sheet into the game, in-game Settings → Data Folder
  (Android file manager paste into the game's `Mods` folder), or on
  Android ≤10 directly at
  `/sdcard/Android/data/com.telltalegames.minecraftN00/files/Mods`
  (`N` = 1 S1 / 2 S2). Unpacked folders work too. **Restart required**
  for the game to read mods. Wrong-season mods trigger a warning.
- Official mods listed (all fastcloud-hosted, versions current):
  - **Config** v1.0.1 (S1+S2) — adds a “Config” settings option: bundle
    version display, account bundler, **installed-mods display/manager**.
    Closest analogue to TTMod's Mods menu.
  - **Debug Menu** v1.0.0 — hijacks/relocates the debug-menu access
    (S1: via pause menu; S2: settings option; nests under Config when
    Config is installed). Same PlanetMinecraft mod as the PC restored
    debug menu below.
  - **Cutscene Borders** v1.0.0 — option to disable the non-interaction
    border.
  - **Pillarboxes** v1.0.1 — disable side black bars (use full screen).
  - **Pocket UI** v1.0.1 (S1) — ports the iOS 1.7 2D “Pocket UI” to
    Android with a 2D/3D switch; **UI Profile** v1.0.0 is the S2 version.
- TTMod relevance: if our zip packages match this layout (unpacked
  folder trees into `Mods/`), the same mod zip might load on both
  Windows TTMod and patched Android. **Deciding test: download one
  official `.mod` (Config S1) and diff its structure against ours.**
  That single artifact answers the Android data-mod question.

**Answered 2026-12-15** (downloaded Config S1 v1.0.1 + Debug Menu
S1 v1.0.0 `.mod` samples via the site's fastcloud links):
- Structure: zip with ONE top folder (`Config/`, `DebugMenu/`)
  holding `mod.json` `{id, name, version, game: "mcsm-season1",
  description}`, `lang/*.json`, `lua/*.lua`, and optionally
  `resources/*.ttarch2` + `_resdesc_50_*.lua` (loose game-file
  payloads the loader installs).
- Loader API is a rich injected `MCSM` Lua object (mod chunks are
  called as `local MCSM, mod = ...`, re-run after every scene load
  by the loader's core.lua): `MCSM.AddSettingsEntry`,
  `HideSettingsEntry`, `AddWideButton`, `AddInfoRow`, `Text`,
  `Version`, `Mods` (installed list), `InPauseMenu()`, `Log`, and
  cross-mod registration via `MCSM.ConfigRows[name] = fn` (the
  Debug Menu mod adds its Config row that way).
- **Not TTMod-compatible as-is**: different manifest field
  (`game` singular vs our `games[]`), no entrypoints convention
  (loader runs `lua/*.lua`), different API namespace. **Converter
  built 2026-12-15** (`mcsm-mods/tools/ttmod_to_android.py`): wraps
  TTMod lua mods in a `ttmod.*`→`MCSM.*` shim (log/mods/version
  mapped; config in-memory — no persistence API in samples;
  ui/fs/native hard-error stubs), maps `files{}` payloads to a
  generated `_resdesc` resource set; hello-lua + resource fixture
  verified offline (structure + Lua syntax). On-device acceptance
  untested — patched-bundle `.apks` recon (still downloading) will
  show where core.lua lives and how `resources/` payloads install.

### iOS

- S1: **1.7.0** is the one to get; 1.4.0 is a fallback for 32-bit iOS
  (also runs on 64-bit devices; its episode-select UI is more faithful
  to PC/console on iPhone — no difference on iPad — at lower resolution
  on iPhone 6+). S2: **v1.6** (a labelled 64-Bit copy) and v1.0
  (OdinTap) alternates. Episodes are separate zips (`Episodes/`) merged
  into the app's `Documents`.
- Sideloading (Sideloadly recommended): 7-day expiry/reinstall cycle;
  **Advanced Options → file sharing must be ON** or the app can't read
  episode files. Jailbroken route: TrollStore (iOS 14–17.0) + Filza,
  replace `Documents` under
  `/private/var/mobile/Containers/Data/Application/Minecraft`.
- Non-jailbroken equivalent via the Files app “My iPhone” share folder.
- **Precedent for injection:** the official iOS refresh-rate mod is a
  bare `.dylib` (`CAHighFPS.dylib`) injected into the S2 IPA — unlocks
  device refresh rate + fixes audio cutoffs. Proves the sideloaded-tweak
  route works on this binary; signing is the only real constraint.

### macOS

- S1 native: **32-bit only** (dead above Mojave 10.14). S2 native:
  32+64-bit (Sierra 10.12+). Both .dmg-based.
- On Apple Silicon the documented route is **sideloading the iOS IPA**
  with Sideloadly — i.e. macOS support ≈ iOS support. Episodes land in
  `~/Library/Containers/Minecraft (or MCSM S2)/Documents`; resolution
  scaling may be poor. Intel Macs: Bootcamp → Windows build. UTM also
  offered for the Windows build.
- A native TTMod on old-macOS S1 would be a DYLD-insert dylib for a dead
  OS range — low priority by construction.

### Consoles (reference only — no TTMod plans)

- **Xbox 360**: store closed 2024-07-29. Episodes were never disc-
  entitled — the season pass was a $0-purchase entitlement, so delisting
  killed downloads (modern consoles link DLC to the disc license; 360
  didn't). Homebrew route centrepieces: BadUpdate exploit (dash
  17559, Rock Band Blitz demo vehicle; DashLaunch = brick risk),
  Aurora dashboard, XeUnshackle, 360 Content Manager (DLC unlock +
  patch). Title IDs: S1 `5841149E`, S2 `584114C6`. Title updates: S1
  v9, S2 v2 (renamed `tu00000002_00000000` / `tu00000001_00000000` on
  USB). Full step-by-step is the site's longest page.
- **Xbox One/Series**: discs fine; episode downloads are region-locked
  to the account region. Dev Mode (sandboxed, user-accessible) +
  Xenia Canary to run the 360 build (USB game folder + Manage DLC +
  Title Update).
- **PS4/5**: jailbreakable ≤ firmware 13.00 (as of Aug 2025); GoldHEN
  Package Installer for PKGs (dlpsgame named as best source). Japanese
  S2 has episodes on-disc but cannot recreate an S1 save (S1 never
  released in Japan). Vita: remote-play only, never native. PS5 plays
  discs fine.
- **PS3**: Complete Adventure is the only sensible disc; CFW vs HEN by
  model (CECH-25xx mixed — check ps3toolset; 3000x/Super Slim = HEN
  only). MultiMAN/WebMAN from `PS3ISO/` folder; ~20 fps.
- **Switch/2**: cartridges contain all episodes (S1 8, S2 5). Switch 2
  runs them boosted (site claims 1080p60 handheld S1 — treat as
  marketing). No Switch 2 jailbreak. Installers: Awoo+NS-USBLoader or
  DBI+Backend; Linkalho fake-account trick to skip account linking.
- **Wii U**: S1 Complete Adventure only (S2 never released). Aroma
  CFW + sigpatches, NUSspli/WUP Installer GX2, install to USB not NAND.
  Quirk: USA download with DLC only yields eps 1–5 — eps 6–8 were
  Complete-Adventure-exclusive in all regions.
- **Apple TV**: **lost media.** 32-bit only, tvOS 7.1–10.3.3 on ATV 3/4,
  eps 1–5 only (Adventure Pass and S2 never released), hangs at title
  if signed into iCloud. Only artifacts: one YouTube playthrough series
  (Ep1–5) + a store-page screenshot. Fire TV noted as reachable via the
  Android package.
- **Browser/WASM**: q8j's “WASM Edition” at mcsm-web.pages.dev —
  fully playable in-browser. Interesting as a reference build (assets
  must be embedded somehow) and as prior art that the engine ports.

## Mods and Extras (the modding prior art)

Install convention for almost everything on the page: **drop files into
the game's `Archives` folder** — i.e. the community's mods are loose
archive payloads copied over the install. TTMod's override serving is
the non-destructive version of exactly this.

### RESPAWNED (flagship modpack, S1 Windows only, “coming soon”)

Notable because it proves several things we care about:

- Bundles Eveep23's **Advanced Audio** (uncompressed voice/audio pulled
  from the **Wii U** build) and **Advanced Animations** (updated
  animations from the **PS4** build) — cross-version asset grafting
  works on the PC binary.
- Fixes pulled from **beta builds**: `.anm` files restoring missing/
  bugged lip-sync lines; optional beta dialogue variants.
- Targeted fixes: infamous sideways-minecart bug (Ep1), Reuben-minecart
  animation, 3 bugged camera cuts, Ellegaard's right-shoulder
  model/texture, Ep5 notification popups, Ep2 object flicker, invisible
  bridge segment (Redstonia Witherstorm chase), subtitle corrections.
- “choice.prop editing” help (playtester credit) — save/progression
  file is editable text-ish.
- Optional: button-prompt sets for Xbox One / Wii U / Switch /
  DualShock (PC defaults to 360 prompts); armourless Soren (Netflix
  look) scoped to Ep3–4 only — smarter than the older always-on texture
  swap. Knollad additionally credited for uncompressed Petra/Gabriel
  “sick” textures.
- Tool credits worth knowing: **TTG Tools** (HeitorSpectre +
  zenderovpaulo95 — the toolkit we already studied re GPL-3), and
  **Telltale Explorer** (Bennyboy). Respawned lead: Pixel/pixelsent.

### Individual mods listed

- Eveep's **Texture Update** (GameBanana 542393) — newer-Minecraft
  textures (Nether etc.). **Advanced Animations** (546811, in
  Respawned), **Advanced Audio** (546812, in Respawned).
- **Crowd Play Respawned** (github.com/xM4KRO/Story-Mode-Crowd-Play-Respawned)
  — restores S2 Crowd Play online and adds it to S1. Multiplayer choice
  voting over the network on a single-player engine: the most
  TTMod-shaped external project on the page; worth a look for hooks.
  (Cloned locally 2026-12-15 and read: **not** a TTMod mod — it's a
  parallel loader. Season-specific `dinput8.dll` proxies (S1 32-bit,
  S2 64-bit — confirming S2's exe is x64) launch a separate C# host
  exe that watches the game process, serves phone voting over HTTP
  (S1 port 26844 / S2 26845; loopback game-control 17861/17862),
  and optionally exposes it via a bundled `cloudflared` Quick
  Tunnel. The installer hash-checks the GOG builds, applies bundled
  xdelta3 patches to the player's own archives in a temp dir to
  regenerate patched Lua sidecars (same no-game-content pattern as
  our skip-intro generator), and installs loose sidecar archives +
  a SHA-256 ownership manifest with a matching uninstaller.
  Polling is plain HTTP `/api/state` every ~400 ms, no WebSockets;
  room state is in-memory only. **License: PolyForm Noncommercial
  1.0** — reference only, code cannot be reused in MIT ttmod, and
  the release EXE cannot be rebuilt from a public checkout (private
  generated sidecars/patches are intentionally omitted).)
- Ultrawide: S1 via Flawless Widescreen's *Wolf Among Us* profile; S2
  via PhantomGamers' TellTale Widescreen Patcher (github). PC only.
- **Netflix Reshade** preset (572277) — recreates Netflix lighting via
  ReShade (also reshades menus; external program).
- **Soren Without Armor** (580469), **Beta/Cowboy Lukas** (restores the
  Minecon-trailer design; Drive link), **Emote Keybinds** (589867 —
  adds emote buttons; precedent for input-added UI).
- Restored **debug menu** (PlanetMinecraft) — skip to any scene in any
  episode; same mod family as Android's Debug Menu mod.
- **Choice statistics file** — works on all platforms, just sits in
  `archives/` (one per season; frozen post-delisting stats; also inside
  Respawned).
- **S2 language packs** (Knollad) — unzip into the S2 `Archives` folder;
  other platforms need renaming. PC-only as shipped. FAQ: subtitles on
  consoles, dubs on regional discs, Japanese dub PS4-exclusive, no S2
  languages on Android at all.
- **LanguageSwitcher32/64.exe** — fork of InWILL's Locale Remulator;
  picks `GameApp.exe`, chooses UI language, emits a named shortcut
  that launches with that locale.
- **107 and 204 beta builds** on archive.org — drag-and-drop into
  `archives/` replaces files. (Beta-build diffing is a proven RE route
  here, cf. Respawned's `.anm` grafts.)
- Lossless music rip of S1+S2+Netflix (AsteroidBK; Drive + entitybtw
  mirror) — provenance for any audio-format questions.
- Netflix images/logos archive (Pox1016) — Netflix-version asset
  reference.

### Netflix preservation (two distinct projects)

- **The Netflix Archive** (YouTube, @MinecraftStoryModeNetflix):
  AsteroidBK + SrBig archived the delisted Netflix cut (eps 1–5,
  remastered lighting, higher-quality VO, “movie-like”), adapted to
  YouTube end-screens as a point-and-click. Playlists = save files.
  Male Jesse only so far; Female Jesse in development. Trailers/ports
  by Pox1016.
- **Eveep23's Netflix Interactive Player** (github.com/Eveep23/Interactive-Player):
  offline player for the extracted “Internal Videos” (all paths as
  video; language tracks muxed in with MKVToolNix). All eps/genders/
  languages (EN/Latin-ES subs). Windows, Android, Android TV, macOS,
  Linux. Separate codebase — but its video-file layout documents the
  Netflix build's structure.

### Common bugs (Respawned “Fixed in Respawned” flags)

- Texture clipping/flicker (notably Nether portal), animation
  cutoffs — worse on mobile. Voice-line cutoffs, esp. eps 1–5.
- Android-exclusive black/broken textures = wrong GPU APK/cache pairing.
- Ep5 notification text missing on some platforms (standalone fix patch
  linked; also in Respawned).
- **Windows texture compression vs console/MS Store builds** — most
  visible on Ep101 bookshelves. (Consistent with our finding that
  console/UWP-lineage textures are the uncompressed source.)
- “Completely ruined Android experience” on newer Android/devices —
  graphical glitches; motivation for the 64-bit rebuilds.

### Lost media

- Apple TV build (above). PS4 Season Two pre-order **dynamic theme**
  (Beacontown) — wanted by the team if anyone has it on a modifiable
  PS4.

## People / projects worth tracking

- **zzahkaboom24** — file host (fastcloud), Xbox 360 guide author,
  Android packages + 64-bit port help, co-editor.
- **riley** — S1 64-bit Android port (got original S1 running on modern
  64-bit devices), packaged Complete Adventure for Android.
- **entitybtw** — second mirror (`cloud.entitybtw.ru/files/megathread`);
  also a fanmade **PSP port** (github.com/entitybtw/mcsm_portable) built
  from the Netflix videos, up to Ep5.
- **Eveep23** — texture/animations/audio mods, Netflix Interactive
  Player, iOS refresh-rate tweak lineage.
- **q8j** — the WASM browser port.
- **Denis** — made the Microsoft Store (UWP) version boot with all
  episodes; wrote UWP + Apple Silicon instructions.
- **Knollad Knolladious** — S2 subtitles/dubs/languages; uncompressed
  character textures; button-prompt mods.
- **Pixel/pixelsent** — founder, Respawned lead developer/bug-fixer.
- **AsteroidBK** (deceased — “Rest in peace”) — first Netflix-video
  archivist, lossless music ripper.
- **Pox1016 / SrBig** — Netflix Archive channel and subtitle/video
  archival. **KrusherDS** — VPhoneOS Android method. **ksagaming** —
  jailbreak-free iOS install method. **Aster** — archived iOS S1+S2
  episodes. **John** — dumped iOS S2 episodes (anonymous).

## Online modding landscape (researched 2026-12-15)

What exists today for skin/texture modding, and the gap:

- **uMod runtime swapping** — the current "easy" route. GameBanana
  tutorial 19324 (CourageReborn, "MCSM: uMod Texture Modding Guide")
  plus his **Jesse Skin Pack** (mod 629640): install uMod
  (`uMod_alpha_v2_r53`), DX9 legacy runtime, run as admin, launch the
  game *through* uMod (windowed/borderless for the overlay), then
  load a texture-package zip in the uMod GUI; textures swap live.
  Same guide covers extracting textures hotkey-by-hotkey. Fragile
  corners: DX9-only hook, fullscreen blocks the overlay, Discord/
  Steam overlay conflicts, occasional crash-on-apply (relaunch
  through uMod fixes).
- **Model/prop swapping (2017 Steam guides)** — MISTENHEIMER's guides
  (S1 544036100; S2 1108435036, since removed/incompatible):
  ttarchext with a hardcoded Blowfish key extracted, rename e.g.
  `skM1_jack.prop` → `skM1_jesse201.prop`, drop loose into
  `archives/`. Destructive and brittle — a 2024 commenter (Palexite)
  notes props aren't models: real meshes are `.d3dmesh` inside
  `_txmesh.ttarch2`, textures are `.d3dtx` needing a converter or
  the game crashes; swapping props breaks free-walks/interactions.
- **Nexus**: S1 and S2 game pages both exist and are active.
  S1 (nexusmods.com/games/minecraftstorymodeseasonone/mods, seen
  2026-12-16): Jesse Skin Pack (uMod build), Beta Style Characters
  Restoration, Play as Axel, Conker/Jack/Freddy-Fazbear/Amongus
  character replacements, Jesse redesigns, and an "Armorless Netflix
  Soren — NO UMOD" (archive-payload) mod. Character-replacement mods
  are archive/model swaps delivered loose into `archives/` (one
  listing literally says "extract the zip, put those 3 files in the
  archives folder") — TTMod-convertible by zipping the same payloads
  as `files{}` overrides. uMod packs (Jesse Skin Pack) are a
  different delivery mechanism and do not run under TTMod.
- **PlanetMinecraft "Jesse skin"** is a Minecraft Java Custom Player
  Models skin — not MCSM texture replacement at all (a common dead
  end for people searching "jesse skin").
- **The gap**: nobody ships a Java-skin → Jesse converter, and no
  guide accounts for the eight-archive shadow chain (patch archives
  silently override a base-only swap — the trap we hit). Existing
  routes are either a fragile runtime hook (uMod) or manual/destructive
  archive surgery with hex keys.
- **uMod packs → TTMod converter (built 2026-12-15)**:
  `mcsm-mods/tools/umod_to_ttmod.py` converts hash-named uMod PNG
  packs (Nexus/GameBanana Jesse skin packs) into permanent TTMod
  mods by perceptual matching against stock skin textures (uMod's
  own T_ hashes are D3D-surface hashes, not file hashes — verified
  no match over crc32/fnv/md5 of file bytes). Verified on the Nexus
  Jesse Skin Pack: 4/7 textures matched at MAD 2.0–6.2, alternates
  reported unmatched; converted mod staged for in-game check.
- **Our answer (built 2026-12-15)**: the skin converter in github.com/blazebsc/mcsm-mods
  (`tools/skin-converter/`) — drag-a-PNG-onto-`convert-skin.bat` on
  Windows; Python-stdlib-only converter (vendored MIT mcsm-sdk for
  .ttarch2) maps a 64×64 Java skin's torso/arms/legs **and head/face/
  hair** (UV-derived pixel table from the JesseMale head/eyes/mouth/
  brows/hair meshes) onto Jesse's atlas, rebuilds all eight archives,
  and emits a ready TTMod mod folder. Output verified byte-identical
  to the texture already proven in-game. v1 limits: Male A slot,
  modern 64×64 skins, default-expression mouth only.

## TTMod implications (ordered)

1. **Android patched bundle (.apks v2.0.1) is the expansion recon
   target.** When a download finishes: list its splits/libs (which
   `.so` carries the mod loader? is it the patched-in native lib or a
   Java-side zip reader?), and grab the official Config `.mod` to learn
   the container layout. If `.mod` = folder tree of archive payloads,
   our existing zips may be near-compatible; a TTMod Android profile
   then becomes mostly a loader port (arm64 .so via the same proxy
   pattern), not a format invention.
2. **iOS IPA recon** similarly: arch check on the Mach-O, where the
   archives sit in the bundle, and the `CAHighFPS.dylib` injection
   precedent. Sideloading constraints (7-day resign, file-sharing flag)
   shape any loader design. macOS support falls out of the iOS route
   (Sideloadly on Apple Silicon per the megathread's own guide).
3. **RESPAWNED/Eveep23/Knollad mods are the prior-art catalogue** for
   what players actually install — Advanced Audio (Wii U audio graft),
   Advanced Animations (PS4 .anm graft), texture updates. Their
   delivery (loose files into `archives/`) is exactly what our
   override generator plugins now do non-destructively; several could
   be re-expressed as shareable TTMod mods.
4. **Beta builds 107/204 (archive.org)** are sanctioned RE diff targets
   — Respawned already grafts `.anm` from them. Worth pulling if a
   future hook needs a beta-vs-final difference.
5. **Crowd Play Respawned** (xM4KRO) is the closest external analogue to
   a networked TTMod feature — read its approach before designing any
   multiplayer-adjacent API.
6. Confirmed non-goals by the site's own framing: Apple TV (lost),
   Switch 2 homebrew (nonexistent), native macOS S1 (32-bit dead end),
   UWP under Wine (explicitly won't run — different lineage).

## iOS recon (IPAs downloaded 2026-12-15)

Both base IPAs finished downloading (Episodes zips for both seasons
were still in flight). Unzipped and inspected locally:

- **S1 `MCSM-1.7.0.ipa`** (953 MB, 1115 MB uncompressed): single app
  `Payload/GameApp.app`, executable `GameApp` is a **fat Mach-O
  (armv7 + arm64 slices)**, 50 MB. Info.plist: version 1.7,
  MinimumOSVersion **7.1**, capabilities = front-facing-camera only.
  80 `.ttarch2` archives under `GameApp.app/Archives/` with the
  `MCSM_ios_…` naming (e.g. `MCSM_ios_Menu_txmesh.ttarch2` — same
  container family as PC, ios_ prefix). **This dump is pre-injected**:
  `Frameworks/` carries `ScaleHook.dylib`, `Cycript.dylib`, and
  `CydiaSubstrate.framework`, and the executable has linked strings
  for `@executable_path/…ScaleHook`/`Cycript` — i.e. a jailbreak-device
  dump with tweak injection baked in, useful as proof of the mechanism.
- **S2 `MCSM-S2-v1.6.ipa`** (1.2 GB): `GameApp.app/GameApp` is a
  **thin arm64-only Mach-O**, 34.8 MB. Info.plist: version 1.6,
  MinimumOSVersion 10.0, capabilities `metal` + `arm64`. 188
  `.ttarch2` archives (incl. macOS AppleDouble `._*` junk files from
  zipping on a Mac). No bundled dylibs/frameworks — clean binary.

TTMod implications: an iOS loader is the `CAHighFPS.dylib` pattern —
an injected arm64 dylib loaded from `Frameworks/` (sideload/jailbreak
signing is the only gate). S1’s fat binary means any dylib must cover
both slices or strip to arm64; S2 is arm64-only already. Archive
overrides would target `GameApp.app/Archives/` payloads in-bundle,
with episode files landing in the app's Documents (per the site's
install instructions). Nothing built yet — recon only.

## Appendix: crawled URLs (37)

Top level: `/start` (= `/`), `/windows`, `/linux`, `/macos`,
`/xbox-oneseries-xs`, `/xbox-360`, `/playstation-45`, `/playstation-3`,
`/nintendo-switch2`, `/wii-u`, `/ios`, `/android`, `/apple-tv`,
`/youtubenetflix`, `/browser-port`, `/mods-and-extras`, `/faq`,
`/credits`, `/changelog`, `/respawned`.

Subpages: `/others/windows/s1-install-instructions`,
`/others/windows/s2-install-instructions`,
`/others/windows/megathread-installers`, `/others/windows/fitgirl-repacks`,
`/others/windows/steamrip`, `/others/windows/uwp`,
`/others/android/modding`, `/others/android/modding/how-to-mod`,
`/others/android/legacy-downloads`, `/others/android/zarchiver`,
`/others/android/installerx-revived`,
`/others/android/split-apks-installer`, `/others/android/sai`,
`/others/android/sai-pro`, `/others/android/low-storage-players`,
`/others/respawned-extras/respawned-credits`.
