-- hotkey-chaos: combos + is_down + event bus + game-Lua injection.
local count = 0
local function pulse(tag)
    count = count + 1
    local n = tostring(count)
    ttmod.game.set("chaos.hotkey.count", n)
    ttmod.events.emit("chaos.hotkey", tag .. ":" .. n)
    ttmod.log.warn("hotkey-chaos: " .. tag .. " #" .. n)
end
ttmod.input.bind("ctrl+f6", function()
    pulse("ctrl+f6")
    ttmod.ui.queue("if ttmod_kv_set then ttmod_kv_set('chaos.hotkey', 'ctrl+f6 fired') end")
end)
ttmod.input.bind("f7", function() pulse("f7") end)
ttmod.events.on("chaos.hotkey", function(arg)
    ttmod.log.info("hotkey-chaos: event " .. tostring(arg) .. " ctrl_down=" .. tostring(ttmod.input.is_down("ctrl")))
end)
ttmod.log.info("hotkey-chaos: armed (ctrl+f6, f7)")
