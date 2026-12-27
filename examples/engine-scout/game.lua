-- Engine Scout: runs on the game's own Lua states (telltale-lua).
-- Read-only: touches ONE ttmod-prefixed guard global per state and reads
-- type() of well-known menu/game symbols. Never calls engine functions,
-- never mutates game tables. Runs once per Lua world (per-world globals).
if _TTMOD_ENGINE_SCOUT == nil then
    _TTMOD_ENGINE_SCOUT = true
    if ttmod_menu_log then
        local names = {
            "Menu_Options", "Menu_Saves", "Menu_Main", "Menu_Add",
            "ListButton", "ListMenu", "Menu_Push", "Menu_Pop",
            "Menu_Refresh", "SaveLoad_GetSlot", "SaveLoad_LoadEpisode",
            "Game", "ScriptManager", "AgentExists", "PropertyGet"
        }
        local found = {}
        local env = _ENV or {} -- Lua 5.2 lexical environment (works even if _G is nil)
        for _, n in ipairs(names) do
            local t = type(env[n])
            if t ~= "nil" then
                table.insert(found, n .. "=" .. t)
            end
        end
        local count = 0
        for _ in pairs(found) do count = count + 1 end
        if count > 0 then
            ttmod_menu_log("engine.scout: found " .. table.concat(found, " "))
        else
            ttmod_menu_log("engine.scout: bare state (no tracked menu/save symbols)")
        end
    end
end
