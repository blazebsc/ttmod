#!/usr/bin/env python3
"""CLI regression tests for `ttmod android` (Android patched-loader .mod export).

Usage: test_cli_android.py <path-to-ttmod-binary>
No game files needed; synthetic resource payloads only.
"""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import zipfile

TTMOD = sys.argv[1]
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def run(*args):
    return subprocess.run([TTMOD, *args], capture_output=True, text=True)


def lua_binaries():
    out = []
    for version in ("5.1", "5.2"):
        for name in (f"lua{version}", f"lua{version.replace('.', '')}"):
            path = shutil.which(name)
            if path:
                out.append((version, path))
                break
    return out


RUNNER = r"""
local path = arg[1]
local initial = arg[2] == "empty" and {} or { level = 3 }
local logs = {}
local settings = initial
local MCSM = {
  Log = function(s) logs[#logs + 1] = s end,
  Mods = { { id = "hellolua", name = "Hello", version = "1.0.0", enabled = true } },
  ReadSettings = function(mod) return settings end,
  WriteSettings = function(mod, t) settings = t end,
  Version = "2.0.1",
}
local mod = { id = "test" }
local f = assert(loadfile(path))
local ok, err = pcall(f, MCSM, mod)
if not ok then error(err) end
for _, line in ipairs(logs) do print(line) end
"""


def run_converted_lua(main_path, mode="hello"):
    """Execute a generated main.lua under every available Lua (5.1 + 5.2)."""
    with tempfile.NamedTemporaryFile("w", suffix=".lua", delete=False) as f:
        f.write(RUNNER)
        runner = f.name
    try:
        ran = False
        for version, lua in lua_binaries():
            r = subprocess.run([lua, runner, main_path, "empty" if mode == "empty" else "hello"],
                               capture_output=True, text=True)
            assert r.returncode == 0, f"lua {version} failed: {r.stdout}\n{r.stderr}"
            yield version, r.stdout
            ran = True
        if not ran:
            yield None, ""
    finally:
        os.unlink(runner)


def main():
    with tempfile.TemporaryDirectory() as root:
        # 1. hello-lua: folder -> .mod with manifest/lang/lua; shim runs cleanly
        out = os.path.join(root, "out1")
        r = run("android", os.path.join(ROOT, "examples", "hello-lua"), "--out", out)
        assert r.returncode == 0, r.stdout + r.stderr
        assert "warning: no files{} overrides" in r.stdout, r.stdout
        mod_path = os.path.join(out, "HelloLua.mod")
        assert os.path.exists(mod_path), mod_path
        with zipfile.ZipFile(mod_path) as z:
            names = set(z.namelist())
            assert names == {"HelloLua/mod.json", "HelloLua/lang/english.json", "HelloLua/lua/main.lua"}, names
            mj = json.loads(z.read("HelloLua/mod.json"))
            assert mj["id"] == "hellolua" and mj["name"] == "Hello TTMod Lua" and mj["game"] == "mcsm-season1", mj
            lang = json.loads(z.read("HelloLua/lang/english.json"))
            assert lang["label_HelloLua"] == "Hello TTMod Lua", lang
            main_text = z.read("HelloLua/lua/main.lua").decode()
            assert "ttmod compat shim" in main_text and "hello from TTMod Lua" in main_text
            assert '_c["level"] = 3' in main_text, main_text[:200]
            main_path = os.path.join(root, "hello_main.lua")
            with open(main_path, "wb") as f:
                f.write(z.read("HelloLua/lua/main.lua"))
        for version, logs in run_converted_lua(main_path):
            if version is None:
                continue
            assert "info: hello from TTMod Lua" in logs, logs
            assert "info: mods.list sees 1 mods at startup" in logs, logs
            assert "info: config level before=3" in logs, logs
            assert "info: config level after=4" in logs, logs
            assert "info: fs readback=hello from hello-lua" in logs, logs
            assert "attempt to index" not in logs, logs

        # 2. config-showcase: defaults from manifest config schema seed settings
        out2 = os.path.join(root, "out2")
        r = run("android", os.path.join(ROOT, "examples", "config-showcase"), "--out", out2)
        assert r.returncode == 0, r.stdout + r.stderr
        with zipfile.ZipFile(os.path.join(out2, "ConfigShowcase.mod")) as z:
            main_text = z.read("ConfigShowcase/lua/main.lua").decode()
            assert '_c["fancy"] = true' in main_text and '_c["accent"] = "#E0A040"' in main_text, main_text[:500]
            cfg_path = os.path.join(root, "config_main.lua")
            with open(cfg_path, "wb") as f:
                f.write(z.read("ConfigShowcase/lua/main.lua"))
        for version, logs in run_converted_lua(cfg_path, mode="empty"):
            if version is None:
                continue
            for expected in ("showcase fancy=true", "showcase level=3", "showcase ratio=0.5",
                             "showcase greeting=hello", "showcase mode=cozy", "showcase accent=#E0A040"):
                assert expected in logs, f"{version}: missing {expected}\n{logs}"

        # 3. resource-only mod: payload + generated resdesc
        moddir = os.path.join(root, "resmod")
        os.makedirs(os.path.join(moddir, "files"))
        payload = b"fake-archive-bytes"
        with open(os.path.join(moddir, "files", "Test.ttarch2"), "wb") as f:
            f.write(payload)
        with open(os.path.join(moddir, "manifest.json"), "w") as f:
            json.dump({
                "id": "res.test", "name": "Resource Test", "version": "1.2.3", "api": 1,
                "games": ["minecraft-story-mode:s1"], "priority": 150,
                "files": {"archives/Test.ttarch2": "files/Test.ttarch2"},
            }, f)
        out3 = os.path.join(root, "out3")
        r = run("android", moddir, "--out", out3)
        assert r.returncode == 0, r.stdout + r.stderr
        assert "warning: no lua entrypoint" in r.stdout, r.stdout
        mod3 = os.path.join(out3, "ResTest.mod")
        with zipfile.ZipFile(mod3) as z:
            names = set(z.namelist())
            assert "ResTest/resources/Test.ttarch2" in names, names
            assert "ResTest/resources/_resdesc_50_ResTest.lua" in names, names
            assert z.read("ResTest/resources/Test.ttarch2") == payload
            resdesc = z.read("ResTest/resources/_resdesc_50_ResTest.lua").decode()
            assert "set.priority = 150" in resdesc, resdesc
            assert '_currentDirectory .. "Test.ttarch2"' in resdesc, resdesc
            assert "RegisterSetDescription(set)" in resdesc, resdesc

        # 4. packaged .zip input works via extraction
        pkgdir = os.path.join(root, "pkgmod")
        os.makedirs(pkgdir)
        with open(os.path.join(pkgdir, "manifest.json"), "w") as f:
            json.dump({
                "id": "zip.test", "name": "Zip Test", "version": "1.0.0", "api": 1,
                "games": ["minecraft-story-mode:s1"], "runtimes": ["lua"],
                "entrypoints": {"lua": "main.lua"},
            }, f)
        with open(os.path.join(pkgdir, "main.lua"), "w") as f:
            f.write("ttmod.log.info('zip test')\n")
        pkg = os.path.join(root, "zip-test.zip")
        r = run("package", "create", pkgdir, pkg)
        assert r.returncode == 0, r.stdout + r.stderr
        out4 = os.path.join(root, "out4")
        r = run("android", pkg, "--out", out4)
        assert r.returncode == 0, r.stdout + r.stderr
        with zipfile.ZipFile(os.path.join(out4, "ZipTest.mod")) as z:
            assert "ZipTest/lua/main.lua" in z.namelist()
            assert "zip test" in z.read("ZipTest/lua/main.lua").decode()

        # 5. native plugin rejected by default, explicitly skippable
        plugdir = os.path.join(root, "plugmod")
        os.makedirs(plugdir)
        with open(os.path.join(plugdir, "manifest.json"), "w") as f:
            json.dump({
                "id": "plug.test", "name": "Plug Test", "version": "1.0.0", "api": 1,
                "games": ["minecraft-story-mode:s1"], "plugin": "plugins/x.dll",
                "runtimes": ["lua"], "entrypoints": {"lua": "main.lua"},
            }, f)
        with open(os.path.join(plugdir, "main.lua"), "w") as f:
            f.write("ttmod.log.info('plugin skipped')\n")
        out5 = os.path.join(root, "out5")
        r = run("android", plugdir, "--out", out5)
        assert r.returncode != 0 and "native plugin" in r.stdout, r.stdout
        r = run("android", plugdir, "--out", out5, "--allow-skip-plugin")
        assert r.returncode == 0 and "native plugin dropped" in r.stdout, r.stdout + r.stderr
        assert os.path.exists(os.path.join(out5, "PlugTest.mod"))

        # 6. nothing to convert -> error
        emptydir = os.path.join(root, "empty")
        os.makedirs(emptydir)
        with open(os.path.join(emptydir, "manifest.json"), "w") as f:
            json.dump({
                "id": "empty.mod", "name": "Empty", "version": "1.0.0", "api": 1,
                "games": ["minecraft-story-mode:s1"],
            }, f)
        r = run("android", emptydir, "--out", os.path.join(root, "out6"))
        assert r.returncode != 0 and "nothing to convert" in r.stdout, r.stdout

        print("cli_android PASS")


if __name__ == "__main__":
    main()
