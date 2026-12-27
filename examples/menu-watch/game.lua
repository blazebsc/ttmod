-- menu-watch: wraps the game's Menu_Main once Menu_Main.lua loads, and
-- logs every return to the main menu. game.lua itself runs at the first
-- script load (before Menu_Main exists), so the wrapper is installed from a
-- TTMOD_SCRIPT_HOOKS["menu_main.lua"] callback fired by the loader after
-- Menu_Main.lua finishes loading on that state. Bare-sandbox safe: Lua core
-- syntax only (no ipairs/type/table/tostring/string).
if _TTMOD_MENUWATCH then return end
_TTMOD_MENUWATCH = true

local function say(s)
    if ttmod_menu_log then ttmod_menu_log(s) end
end

TTMOD_SCRIPT_HOOKS = TTMOD_SCRIPT_HOOKS or {}
local hooks = TTMOD_SCRIPT_HOOKS["menu_main.lua"] or {}

hooks[#hooks + 1] = function()
    if _TTMOD_MENUWATCH_ARMED then return end
    if Menu_Main == nil then
        say("menu-watch: Menu_Main still missing after Menu_Main.lua load")
        return
    end
    _TTMOD_MENUWATCH_ARMED = true
    local orig = Menu_Main
    Menu_Main = function(...)
        say("menu-watch: main menu shown")
        return orig(...)
    end
    say("menu-watch armed")
end

TTMOD_SCRIPT_HOOKS["menu_main.lua"] = hooks
