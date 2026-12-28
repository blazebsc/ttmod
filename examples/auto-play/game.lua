-- auto-play: wraps Menu_Main after menu_main.lua loads; after the menu is
-- built it immediately calls Menu_Main_Play(), skipping the user's choice.
-- The guard prevents recursion when Play rebuilds the menu. Bare-safe.
if _TTMOD_AUTOPLAY then return end
_TTMOD_AUTOPLAY = true
TTMOD_SCRIPT_HOOKS = TTMOD_SCRIPT_HOOKS or {}
local hooks = TTMOD_SCRIPT_HOOKS["menu_main.lua"] or {}
hooks[#hooks + 1] = function()
    if Menu_Main == nil or _TTMOD_AUTOPLAY_ARMED then return end
    _TTMOD_AUTOPLAY_ARMED = true
    local orig = Menu_Main
    Menu_Main = function(...)
        local r = orig(...)
        if _TTMOD_AUTOPLAY_DONE == nil and Menu_Main_Play ~= nil then
            _TTMOD_AUTOPLAY_DONE = true
            if ttmod_menu_log then ttmod_menu_log("auto-play: triggering Menu_Main_Play") end
            Menu_Main_Play()
        end
        return r
    end
end
TTMOD_SCRIPT_HOOKS["menu_main.lua"] = hooks
