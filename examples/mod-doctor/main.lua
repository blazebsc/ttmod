-- Mod Doctor: audits the resolved mod list at launch (post-plan store,
-- per api-policy load phase 6) and writes doctor-report.txt in this
-- mod's folder. Pure TTMod-VM script: never touches game Lua states.
local ok_cfg, cfg = pcall(function()
    return ttmod.config.get_all()
end)
local verbose = true
local rec_warn = true
if ok_cfg and type(cfg) == "table" then
    if cfg.verbose ~= nil then verbose = cfg.verbose == true end
    if cfg.recommend_warnings ~= nil then rec_warn = cfg.recommend_warnings == true end
end

local ok_list, mods = pcall(function()
    return ttmod.mods.list()
end)
if not ok_list or type(mods) ~= "table" then
    ttmod.log.error("mod.doctor: cannot read mod list (needs mods.read permission)")
    return
end

local total, on, off, native, notices = 0, 0, 0, 0, 0
local lines = {
    "Mod Doctor report (TTMod " .. tostring(ttmod.version.string()) .. ")",
    "============================================",
    "",
}

for _, m in ipairs(mods) do
    total = total + 1
    if m.enabled then on = on + 1 else off = off + 1 end
    if m.has_plugin then native = native + 1 end
    if rec_warn and type(m.recommend) == "string" and m.recommend ~= "" then
        notices = notices + 1
        local msg = "recommended missing for " .. tostring(m.id) .. ": " .. m.recommend
        table.insert(lines, "NOTICE: " .. msg)
        ttmod.log.warn("mod.doctor: " .. msg)
    end
    if verbose then
        table.insert(lines, string.format("- %s %s [%s]%s",
            tostring(m.id), tostring(m.version),
            m.enabled and "ON" or "OFF",
            m.has_plugin and " (native)" or ""))
    end
end

local header = string.format("Scanned %d mods: %d ON, %d OFF, %d with native plugins. Notices: %d.",
    total, on, off, native, notices)
table.insert(lines, 3, header)
table.insert(lines, "")

local text = table.concat(lines, "\n")
local ok_w, err_w = pcall(function()
    ttmod.fs.write("doctor-report.txt", text)
end)
ttmod.log.info("mod.doctor: " .. header .. (ok_w and " report written to doctor-report.txt" or " report write FAILED: " .. tostring(err_w)))
