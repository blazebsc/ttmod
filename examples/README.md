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

## Probes (CI fixtures, not starters)

`chunk-ticker`, `telltale-watch`, `state-snap`, `play-logger`,
`menu-watch`, `demo-config`, `event-log`, `mod-count`,
`session-clock`, `title-*`, `hello-mcsm`, `engine-scout` — each proves one loader
behavior under test. Read them when you need that exact trick;
don't ship them as-is.
