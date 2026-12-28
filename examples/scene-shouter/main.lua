-- scene-shouter: proves built-in engine events reach script mods.
local function announce(name)
    ttmod.events.on(name, function(arg)
        ttmod.log.info("scene-shouter: " .. name .. " arg=" .. tostring(arg))
        ttmod.game.set("last.event." .. name, tostring(arg))
    end)
end
announce("menu_shown")
announce("play_clicked")
announce("saves_opened")
announce("episode_start")
announce("scene_changed")
announce("choice_made")
ttmod.log.info("scene-shouter: listening")
