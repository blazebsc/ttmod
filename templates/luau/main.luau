-- my.first.mod — your first TTMod (Luau) mod.
-- Same ttmod.* surface as the Lua backend, with Luau syntax extras.
ttmod.log.info('my.first.mod: hello from Luau')

local level: number = ttmod.config.get('level')
ttmod.log.info('my.first.mod: level=' .. tostring(level))
ttmod.config.set('level', level + 1)
