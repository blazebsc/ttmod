-- luau-counter: same persistence lifecycle as counter-lua, Luau syntax.
local n: number = ttmod.config.get('launches') or 0
n += 1
ttmod.config.set('launches', n)
ttmod.log.info(`luau-counter: launch #{n}`)
