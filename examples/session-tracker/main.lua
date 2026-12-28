-- session-tracker: persists launches/plays/seconds in own config; timer ticks
-- add wall time while the game is running (script pump thread).
local launches = (ttmod.config.get("launches") or 0) + 1
ttmod.config.set("launches", launches)
ttmod.events.on("play_clicked", function()
    local p = (ttmod.config.get("plays") or 0) + 1
    ttmod.config.set("plays", p)
    ttmod.log.info("session-tracker: play clicks=" .. tostring(p))
end)
local function stats()
    local s = "launches=" .. tostring(ttmod.config.get("launches") or 0) ..
        " plays=" .. tostring(ttmod.config.get("plays") or 0) ..
        " seconds=" .. tostring(ttmod.config.get("seconds") or 0)
    ttmod.log.info("session-tracker: " .. s)
end
ttmod.scheduler.every(30, function()
    local sec = (ttmod.config.get("seconds") or 0) + 30
    ttmod.config.set("seconds", sec)
    ttmod.log.info("session-tracker: total seconds=" .. tostring(sec))
end)
ttmod.ui.menu_button("Session Stats (log now)", stats)
ttmod.log.info("session-tracker: launch #" .. tostring(launches))
stats()
