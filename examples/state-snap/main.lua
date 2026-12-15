-- state-snap: reads passive game counters and another mod's row at init.
-- Note: script entrypoints run before the boot archives open, so the
-- counters are near-zero here - they fill in over the session and are
-- visible to plugins via get_state / ttmod.game.state at call time.
local gs = ttmod.game.state()
ttmod.log.info('state-snap archives=' .. gs.archives .. ' episodes=' .. #gs.episodes)
local s = ttmod.mods.get('skip.title')
ttmod.log.info('state-snap skip.title packaged=' .. tostring(s and s.packaged))
