-- my.first.mod — your first TTMod mod.
-- Runs on TTMod's own Lua VM at startup, in this mod's private
-- environment. Docs: docs/user/making-mods.md
ttmod.log.info('my.first.mod: hello from Lua')

-- ttmod.config: schema-declared values, persisted in config/<id>.json.
-- No permission needed: a mod can only ever touch its own config.
local level = ttmod.config.get('level')
ttmod.log.info('my.first.mod: level=' .. tostring(level))
ttmod.config.set('level', level + 1)
