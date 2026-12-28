# Examples index

Copy the closest one, rename its id, make it yours. Player-facing
mods live in [mcsm-mods](https://github.com/blazebsc/mcsm-mods);
everything here is a teaching example or a CI fixture (`ttmod new`
in a checkout root generates fresh starters from `templates/`).

## Start here (copy these)

| I want to… | Copy | Expect in `logs/ttmod.log` |
|---|---|---|
| Write my first Lua mod | `hello-lua/` | `hello from TTMod Lua` |
| Persist a value across launches | `counter-lua/` | counter increments each launch |
| Offer settings in the Mods menu | `config-showcase/` | every config type read back (also demos an *optional* dependency: remove `counter-lua` and watch the recommendation row) |
| Typed Luau instead of Lua | `hello-luau/`, `luau-typed/` | `hello from Luau` |
| Run code on the game's own Lua | `hello-telltale/` | game-state log line via `ttmod_menu_log` |
| Audit installed mods (mods.read + fs.write + config) | `mod-doctor/` | `mod.doctor: Scanned …` + `doctor-report.txt` in the mod folder |
| Export a shareable mod list (HTML dashboard) | `mod-sheet/` | `mod.sheet: wrote mods.html (N mods, M enabled)` + `mods.html` in the mod folder |
| Call native code from Lua | `mixed-demo/` | `add binding registered` |
| Recolour the Mods menu | `menu-theme/` | menu text tinted per `config/menu.theme.json` |
| Skip the intro screens | `skip-intro/` | straight to main menu (~1 s) |

## Wacky & deep (change the game hard — not auto-installed)

| Mod | What it does deep |
|---|---|
| `menu-gremlin/` | Wraps `Menu_Add` after `Menu.lua` loads and swaps the main-menu button labels (Play/Exit, Saves/Settings, Account/Stats). |
| `auto-play/` | Wraps `Menu_Main` and immediately calls `Menu_Main_Play()` every time the main menu is built (once per Lua world). |
| `chaos-button/` | Adds a CHAOS BUTTON row to the Mods menu; each click scrambles shared game state, emits events and injects game Lua. |
| `hotkey-chaos/` | `ctrl+f6` / `f7` combos bump shared state, emit events, inject game Lua, and demo `input.is_down`. |
| `echo-pocalypse/` | Self-amplifying timer → event → state feedback loop that stops itself at 8 echoes. |
| `scene-shouter/` | Listens to built-in gameplay events (`menu_shown`, `play_clicked`, `saves_opened`, `episode_start`, `scene_changed`, `choice_made`) and mirrors them to the log + shared state. |
| `voice-gremlin/` | Deep content: at load, regenerates a name-rotated copy of the player's `MCSM_pc_Minecraft101_voice.ttarch2` (every voice line resolves to the next FSB5 payload) and overrides it. No game content shipped. |
| `model-chaos/` | Deep content: swaps `skM1_jesse.prop/.skl` with `skM1_axel.prop/.skl` inside the player's Episode 1 data archive at load and overrides it (Jesse becomes Axel). No game content shipped. |
| `voice-clone/` | Deep content: maps every Episode 1 voice line ID to ONE FSB5 payload (all dialogue becomes the same line). |
| `texture-roulette/` | Deep content: rotates `.d3dtx` entry names inside `Menu_txmesh` (every texture slot shows another texture's image; 168 MB stored archive). |
| `pink-out/` | Deep content: replaces every `.d3dtx` in `Menu_txmesh` with one generated solid-magenta BGRA texture. |
| `mesh-clone/` | Deep content: maps every `.d3dmesh` in Episode 1's `txmesh` to one small mesh payload (geometry everywhere clones). |
| `char-roulette/` | Deep content: rotates `skM1_*.prop` names among character prop rows so characters spawn with each other's props. |

## Useful mods

| Mod | What it does |
|---|---|
| `save-backup/` | Copies `Documents\Telltale Games\Minecraft - Story Mode` into `<mod>/backups/<timestamp>/` on every launch and keeps the newest 5. |
| `screenshot-hotkey/` | F12 (while focused) saves `screenshots/screenshot-<timestamp>.bmp` via GDI BitBlt. |
| `mods-menu-hotkey/` | F10 queues `Menu_Mods()` on a menu state. |
| `session-tracker/` | Persists launches / Play clicks / seconds in config, timer ticks every 30 s, plus a "Session Stats" Mods-menu button. |

## Probes (CI fixtures, not starters)

`chunk-ticker`, `telltale-watch`, `state-snap`, `play-logger`,
`menu-watch`, `demo-config`, `event-log`, `mod-count`,
`session-clock`, `title-*`, `hello-mcsm`, `engine-scout` — each proves one loader
behavior under test. Read them when you need that exact trick;
don't ship them as-is.
