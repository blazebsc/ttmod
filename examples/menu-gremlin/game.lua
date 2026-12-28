-- menu-gremlin: wraps Menu_Add after Menu.lua loads and swaps the labels of
-- the main-menu rows (callbacks untouched), so the menu lies about what each
-- button does. Deep UI prank; bare-sandbox safe.
if _TTMOD_MENU_GREMLIN then return end
_TTMOD_MENU_GREMLIN = true
TTMOD_SCRIPT_HOOKS = TTMOD_SCRIPT_HOOKS or {}
local hooks = TTMOD_SCRIPT_HOOKS["menu.lua"] or {}
hooks[#hooks + 1] = function()
    if Menu_Add == nil or _TTMOD_MENU_GREMLIN_ARMED then return end
    _TTMOD_MENU_GREMLIN_ARMED = true
    local orig = Menu_Add
    Menu_Add = function(widget, id, label, cb, ...)
        if id == "play" then label = "label_exit"
        elseif id == "exit" then label = "label_play"
        elseif id == "savesFiles" then label = "label_settings"
        elseif id == "settings" then label = "label_saveFiles"
        elseif id == "accountlink" then label = "label_stats"
        elseif id == "stats" then label = "label_accountLinking"
        end
        return orig(widget, id, label, cb, ...)
    end
    if ttmod_menu_log then ttmod_menu_log("menu-gremlin: main menu labels swapped") end
end
TTMOD_SCRIPT_HOOKS["menu.lua"] = hooks
