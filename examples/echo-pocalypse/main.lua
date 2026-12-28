-- echo-pocalypse: timer -> event -> state -> self-cancel (wacky feedback loop).
local echoes = 0
local timer_id
ttmod.events.on("echo.ping", function(arg)
    echoes = echoes + 1
    ttmod.game.set("echo.count", tostring(echoes))
    ttmod.log.info("echo-pocalypse: echo #" .. tostring(echoes) .. " (" .. tostring(arg) .. ")")
    if echoes >= 8 and timer_id ~= nil then
        ttmod.scheduler.cancel(timer_id)
        timer_id = nil
        ttmod.log.warn("echo-pocalypse: loop stopped at 8")
    end
end)
timer_id = ttmod.scheduler.every(0.25, function()
    if timer_id ~= nil then ttmod.events.emit("echo.ping", "tick") end
end)
ttmod.log.info("echo-pocalypse: armed")
