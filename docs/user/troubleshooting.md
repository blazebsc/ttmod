# Troubleshooting (players first, log last)

Work top-to-bottom; most problems end at step 2 or 3.

## No "Mods" button on the main menu?

1. The two DLLs (`dinput8.dll`, `ttmod_framework.dll`) must sit
   **beside `MinecraftStoryMode.exe`** — not in a subfolder.
   Steam: right-click game → Manage → Browse local files.
2. **Proton/Linux:** Steam launch options must include
   `WINEDLLOVERRIDES="dinput8.dll=n,b" %command%`
   (append it; don't replace what's there). Native Windows: don't
   add it.
3. Fully quit and relaunch (mods load once per launch).

Still nothing? `logs/ttmod.log` should start with
`TTMod framework v…` + `Profile: mcsm1_pc_x86 status=supported`.
No log at all = the framework DLLs never loaded (step 1 again —
another `dinput8.dll` may have won the folder).

## A mod doesn't appear, or shows OFF / Blocked

Open the in-game **Mods** menu → your mod: the details screen says
why (Blocked reason, or a soft-dependency recommendation).

| Log/menu says | What it means → next step |
|---|---|
| `missing dependency …` | Install the named mod into `mods/` too |
| `recommended mod missing: X` | Optional partner mod absent — your mod still works; install X for the full feature |
| `conflicts with present mod` | Two mods fight — disable/remove one (the menu shows which) |
| `Skipped: unsupported API …` | Mod needs a newer TTMod — update the 2 DLLs (log header shows your version) |
| `Skipped: game not supported` | Mod targets another game/season; nothing to fix here |
| `rejected (arch … != x86)` | 64-bit plugin on this 32-bit game; needs an x86 build |
| `declared plugin missing` | Broken download — re-download the mod |
| `invalid package: …` | Corrupt zip — re-download |
| `Skipped: invalid manifest …` | For mod authors: fix the named field in `manifest.json` |

## Game won't start / crashes with mods on

You don't need the menu for this — it must work even when the game
never reaches it:

1. **Safe mode (all mods off):** set environment
   `TTMOD_SAFE_MODE=1`, or create an empty file `config/safe-mode`
   in the game folder, then launch. Works → a mod is the culprit:
   re-enable mods in halves via the Mods menu (or
   `config/mods.json`) until it breaks again.
2. Delete `config/safe-mode` (or unset the env) to leave safe mode.
3. **Proton first launch is slow/black** while shaders compile —
   wait a couple of minutes before relaunching.
4. Still broken? `logs/ttmod.log` ends mid-bootstrap: note the last
   line — that's the report that helps.

## Something else

`logs/ttmod.log` (plus `logs/ttmod.exit.log`, a one-line session
summary) is the whole diagnosis. When asking for help, bring:
last log lines mentioning your mod id, the mod's name + version
from the Mods menu, and whether safe mode launches clean.

## Unsigned-DLL warnings (Windows)

Windows may warn about unsigned DLLs (`Windows protected your PC`
→ **More info → Run anyway** is the normal path for TTMod).
Never disable your antivirus wholesale; if Defender quarantines a
DLL, restore just that file from quarantine.
