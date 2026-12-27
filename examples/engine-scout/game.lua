-- Engine Scout: runs on the game's own Lua states (telltale-lua).
-- Read-only: touches ONE ttmod-prefixed guard global per state and checks
-- which well-known menu/game symbols exist. Never calls engine functions,
-- never mutates game tables. Runs once per Lua world (per-world globals).
--
-- IMPORTANT: game Lua states are BARE sandboxes - no ipairs/pairs/type/
-- table/tostring (a live run died on `ipairs` nil). Only Lua core syntax
-- (numeric for, #, .., table literals) and _ENV are safe to use here.
if _TTMOD_ENGINE_SCOUT == nil then
    _TTMOD_ENGINE_SCOUT = true
    if ttmod_menu_log then
        local names = {
            "Menu_Options", "Menu_Saves", "Menu_Main", "Menu_Add",
            "ListButton", "ListMenu", "Menu_Push", "Menu_Pop",
            "Menu_Refresh", "SaveLoad_GetSlot", "SaveLoad_LoadEpisode",
            "Game", "ScriptManager", "AgentExists", "PropertyGet"
        }
        local env = _ENV
        if env == nil then env = _G end
        local found = ""
        local count = 0
        for i = 1, #names do
            local n = names[i]
            if env ~= nil and env[n] ~= nil then
                count = count + 1
                if found == "" then
                    found = n
                else
                    found = found .. " " .. n
                end
            end
        end
        if count > 0 then
            ttmod_menu_log("engine.scout: found " .. count .. "/" .. #names .. ": " .. found)
        else
            ttmod_menu_log("engine.scout: bare state (no tracked menu/save symbols)")
        end
    end
end
