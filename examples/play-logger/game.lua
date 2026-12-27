-- play-logger: wraps Menu_Main_Play once Menu_Main.lua loads (game.lua's
-- own entry runs before that script), logging Play clicks and calling
-- through to the original. Registered through TTMOD_SCRIPT_HOOKS, fired by
-- the loader after Menu_Main.lua loads on that state. Bare-sandbox safe:
-- Lua core syntax only (no ipairs/type/table/tostring/string).
if _TTMOD_PLAYLOG then return end
_TTMOD_PLAYLOG = true

local function say(s)
    if ttmod_menu_log then ttmod_menu_log(s) end
end

TTMOD_SCRIPT_HOOKS = TTMOD_SCRIPT_HOOKS or {}
local hooks = TTMOD_SCRIPT_HOOKS["menu_main.lua"] or {}

hooks[#hooks + 1] = function()
    if _TTMOD_PLAYLOG_ARMED then return end
    if Menu_Main_Play == nil then
        say("play-logger: Menu_Main_Play still missing after Menu_Main.lua load")
        return
    end
    _TTMOD_PLAYLOG_ARMED = true
    local orig = Menu_Main_Play
    Menu_Main_Play = function(...)
        say("play-logger: Play clicked (through to original)")
        return orig(...)
    end
    say("play-logger armed")
end

TTMOD_SCRIPT_HOOKS["menu_main.lua"] = hooks
