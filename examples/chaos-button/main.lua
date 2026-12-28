-- chaos-button: a mod-added Mods-menu row. Each press bumps a shared game
-- value, emits a custom event, warns the log, and injects game Lua.
local presses = 0
ttmod.ui.menu_button("CHAOS BUTTON", function()
    presses = presses + 1
    local n = tostring(presses)
    ttmod.game.set("chaos.presses", n)
    ttmod.events.emit("chaos.pressed", n)
    ttmod.log.warn("chaos-button: pressed " .. n)
    ttmod.ui.queue("if ttmod_kv_set then ttmod_kv_set('chaos.injected', '" .. n .. "') end")
end)
ttmod.log.info("chaos-button: armed (open Mods and press CHAOS BUTTON)")
