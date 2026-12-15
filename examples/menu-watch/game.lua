-- menu-watch: wraps the game's Menu_Main constructor on states where
-- it EXISTS at chunk-run time (menu state). No threads: the menu state
-- has no ThreadStart/Yield (proven in-game 2026-12-13). Every later
-- call logs one line, then calls through untouched. Idempotent per
-- state.
if _TTMOD_MENUWATCH then return end
_TTMOD_MENUWATCH = true

local function say(s)
    if ttmod_menu_log then ttmod_menu_log(s) end
end

if Menu_Main then
    local orig = Menu_Main
    Menu_Main = function(...)
        say('menu-watch: main menu shown')
        return orig(...)
    end
    say('menu-watch armed')
else
    say('menu-watch: Menu_Main not present on this state')
end
