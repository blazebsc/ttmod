-- luau-typed: gradual typing (erased at runtime), backtick interpolation,
-- compound assignment, and ttmod.config on the Luau VM.
local function greet(name: string): string
    return `{ttmod.config.get('greeting')}, {name}`
end

ttmod.log.info(greet('from Luau typed'))
local levels: {number} = {1, 2, 3}
local sum = 0
for _, v in levels do
    sum += v
end
ttmod.log.info('luau-typed sum=' .. sum .. ' mode=' .. ttmod.config.get('mode'))
