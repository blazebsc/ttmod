-- telltale-watch: runs on EACH game Lua state (engine + menu worlds,
-- separate globals). Idempotent guard prevents double-side-effects per
-- state. ttmod_menu_log exists only on bridge-captured (menu) states;
-- engine states stay silent, which is itself the documented semantics.
if _TTMOD_WATCH then return end
_TTMOD_WATCH = true

local function say(s)
    if ttmod_menu_log then ttmod_menu_log(s) end
end

say('telltale-watch armed')
if ThreadStart and Yield then
    ThreadStart(function()
        for _ = 1, 600 do
            if Menu_Main then
                say('telltale-watch: Menu_Main seen')
                return
            end
            Yield()
        end
    end)
end
