-- my.first.mod — runs on the GAME's own Lua states (5.2 semantics:
-- no _G, no type()/error()/tostring() on menu-state globals).
-- Wrap engine calls in pcall: click callbacks swallow errors.
if ttmod_menu_log then ttmod_menu_log('my.first.mod: hello from game Lua') end
