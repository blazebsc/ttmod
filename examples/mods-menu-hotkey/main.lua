-- F10 opens the in-game Mods screen on the next script load on a menu state.
ttmod.input.bind("f10", function()
    ttmod.ui.queue("if Menu_Mods then Menu_Mods() end")
    ttmod.log.info("mods-menu-hotkey: F10 pressed")
end)
ttmod.log.info("mods-menu-hotkey: armed (F10)")
