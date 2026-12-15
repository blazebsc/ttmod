-- play-logger: wraps the game's Menu_Main_Play global on states where
-- it EXISTS at chunk-run time (menu state, after Menu_Main.lua has
-- loaded). No threads: the menu state has no ThreadStart/Yield
-- (proven in-game 2026-12-13: 'attempt to call global ThreadStart').
-- Other states (engine early states) simply don't wrap and stay silent.
if _TTMOD_PLAYLOG then return end
_TTMOD_PLAYLOG = true

local function say(s)
    if ttmod_menu_log then ttmod_menu_log(s) end
end

if Menu_Main_Play then
    local orig = Menu_Main_Play
    Menu_Main_Play = function(...)
        say('play-logger: Play clicked (through to original)')
        return orig(...)
    end
    say('play-logger armed')
else
    say('play-logger: Menu_Main_Play not present on this state')
end
