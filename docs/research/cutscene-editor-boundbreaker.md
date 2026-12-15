# External tools inspected: Arizzble's Cutscene Editor + BoundBreaker (2026-12-16)

Local paths (not in this repo): `../Cutscene-Editor-For-Minecraft-Story-Mode-Season-One/`
(GitHub Arizzble/…, uploads 2024-06/09, no LICENSE) and
`../boundbreaker_v120_release.zip` (v1.2.0, no LICENSE). Inspection was
static + one headless probe launch; nothing was redistributed or kept
staged. Both are **resource-set mods**: loose `_resdesc_50_*.lua` files
in the game's `archives/` register a custom `.ttarch2` at priority
950–1210 whose entries shadow game entries of the same name. Lua
payloads are the usual `LEo`+Blowfish chunks (archive MCSM key
decrypts; resdesc files decrypt to plain source).

## Arizzble's Freecam Tools / Cutscene Editor (MCSM S1 port of Mawrak's TWDDS editor)

- Build output (`source code/build/`): 3 custom archives + 3 resdesc
  (priorities 1100/950/1100) + loose data not in any archive
  (`Custom_Cutscenes/cutscene_s2/*.ini`, `animation_input.ini` — read
  via LIP from the archives dir at runtime).
  - `MCSM_pc_Menu_data_ArizzblesFreecamTools.ttarch2`: patched
    `Menu_Main.lua` (adds `require("Menu_TEST_LoadScene.lua")`,
    `PlayCutscene()` button command) + the loader itself (sets S2
    project prefs, enables Project/Minecraft101 sets, `dofile`s
    `FCM_Level_FirstCutscene.lua`).
  - `MCSM_pc_Minecraft101_data_…ttarch2`: replacement level scripts
    (`ForestStage/ForestTreehouse/TownFair/TempleHub.lua`) that
    `SceneOpen` the scene under `FCM_Scene_PrepareLevel.lua` instead
    of the normal flow.
  - `SceneTest_Data_…ttarch2` (2.5 MB): the editor proper —
    `CutsceneEditor.lua` (1051 lines: pose/animation keyframes saved
    as INI clips, scene-agent browser, scene dump to TXT),
    `CutscenePlayer.lua` (944: plays INI clips on dummy+real agents
    with per-agent anim controllers, move-to interpolation, choice
    UI), freecam (WASD+mouse, FOV), LIP INI parser, assets
    (`dummy.prop`, `ui_boot_title.*`, choice-UI texture — game-derived
    bytes present).
- Editor model: run `CutsceneEditor("cutscene_s2","skM1_jesse.prop")`
  inside a real episode scene; cameras/actors are posed live;
  `Cutscene_Save` writes per-agent keyframes to INI; the player
  replays clips with dialogue choices. Sample `cutscene_s2` ships
  (Jesse/Axel/Olivia/Reuben/Lukas/Aiden/Gill/Maya …).
- Provenance/license: "originally created by Mawrak … I edited the
  functions"; no license file → treat as all-rights-reserved,
  local-use only, nothing to vendor into this MIT repo.

## BoundBreaker v1.2.0 (noclip + trainer)

- In-game part: ONE custom archive `MCSM_pc_BoundBreaker.ttarch2`
  (priority 1210) with 3 entries: patched `Menu_Main.lua` +
  `DirectControl.lua` (each game's own script + `require("BoundBreaker.lua")`)
  and `BoundBreaker.lua` itself (~248 KB bytecode, 306 functions).
  Per-frame `Callback_OnPostUpdate`; noclip wraps
  `WalkBoxesPosOnWalkBoxes` (keeps `origWalkBoxes`); freecam takeover
  per cut via camera-change callback; drone w/ inertia+banking;
  entity inspector/spawn/delete/scale; story vars; Tools.lua dev
  library loading; live log capture (wraps Print/print).
- Trainer: optional separate Windows GUI (PyInstaller x64 exe +
  full Python/tkinter source, 2489 lines, + data lists: ~4100 props,
  ~400 skies, scenes, animations, 5.4 MB symbol CRC64→name table).
  Talks to the mod ONLY via text files in
  `Documents\Telltale Games\Minecraft - Story Mode\`
  (`BoundBreaker_cmd.txt` in, `_state/_q/_act/_log/_files/_luaresult`
  out, `BBL_*.lua` loose scripts). **Proton caveat:** under Proton
  the game writes to the compat prefix's `drive_c/users/steamuser/Documents…`,
  while a host-Linux trainer watches `~/Documents/…` — the trainer
  must run inside the same prefix (or the paths symlinked) to connect.
- BoundBreaker credits Arizzble's Freecam Tools as a reference (not
  copied); itself no license → same local-use-only status. Manual
  warns: Dev Tools cutscene/death toggles least safe (one crash
  seen), save before story/console tools, episode-unloaded content
  freezes the game (mod refuses it).

## TTMod compatibility (measured, not assumed)

- Current foreign auto-import converts **neither**: custom archive
  names never match stock archive filenames (whole-archive branch
  misses) and resdesc `.lua` is outside the payload set; dry-run on
  the BoundBreaker zip = `0/2 matched`.
- Probes (scratch mods, removed after): `files{"BoundBreaker.lua": …}`
  + telltale entrypoint `pcall(require,"BoundBreaker.lua")` →
  indexed fine but engine require failed `Couldn't read file:
  BoundBreaker.lua`. Follow-up with a harmless chunk (`LIP.lua`)
  under both `LIP.lua` and `archives/LIP.lua` keys and
  `TTMOD_RESOLVE_VERBOSE=1`: across 3 launches the entrypoint
  demonstrably ran (menu-replay errors logged), yet **no**
  `CreateFileW` resolve attempt for the loose script ever occurred
  (436 resolve lines, none for LIP). Engine `require` resolves
  through registered resource sets (archive VFS), never reaching a
  loose-file open for new scripts — so new loose scripts are **not**
  servable via `files{}`; the missing piece is resource-set
  registration, which happens from loose resdesc files in
  `archives/` at engine boot, before TTMod can feed them.
  (Probe mechanics note: menu-state Lua has no `pcall`/`type`/
  `tostring` — entrypoint probes must report via literals + io.)
- Viable conversion shapes if ever wanted (demand-driven, per
  api-policy): (a) splice patched stock entries (Menu_Main/
  DirectControl/episode scripts) into rebuilt stock archives — our
  splice already does this once `.lua` entries *inside* custom
  archives are in scope; (b) serve new entries by registering the
  foreign resdesc set natively — needs a resdesc-enumeration hook or
  managed loose install into `archives/` (race vs engine boot scan;
  hash-tracked install/uninstall like the trainer's Tools page).
  BoundBreaker additionally ships patched scripts compiled from the
  author's game build — version skew vs the player's build is a real
  risk (their Menu_Main entry is ~900 B larger than this install's
  stock before patching).

## Bottom line

Both are best-in-class references for what's possible via engine Lua
(BoundBreaker especially: 745 unused engine functions catalogued,
Tools.lua loadable in retail, per-frame callback patterns). Neither
is redistributable into ttmod/mcsm-mods as-is. TTMod value options,
in order: (1) research notes like this one; (2) a demand-driven
"resource-set package" importer (resdesc + custom archives → splice
stock-entry overrides + managed loose install) if real demand shows;
(3) cherry-picked clean-room APIs (e.g. freecam keys, agent browser)
written fresh against `ttmod.*` if a mod author wants them.
