#!/usr/bin/env python3
"""CLI regression tests for `ttmod check` (legacy plugin.dll layout, declared
plugin errors, PE/arch validation) and `ttmod new --kind content`.

Usage: test_cli_check.py <path-to-ttmod-binary>
No game files needed; synthetic minimal PE headers only.
"""
import json
import os
import struct
import subprocess
import sys
import tempfile

TTMOD = sys.argv[1]


def run(*args):
    return subprocess.run([TTMOD, *args], capture_output=True, text=True)


def write_manifest(d, extra=None):
    m = {
        "id": "test.mod",
        "name": "Test Mod",
        "version": "1.0.0",
        "api": 1,
        "games": ["minecraft-story-mode:s1"],
    }
    if extra:
        m.update(extra)
    with open(os.path.join(d, "manifest.json"), "w") as f:
        json.dump(m, f)


def make_pe(machine=0x014C):
    """Minimal 512-byte PE header enough for ttmod::parse_pe_bytes."""
    b = bytearray(512)
    b[0:2] = b"MZ"
    struct.pack_into("<I", b, 0x3C, 0x40)  # e_lfanew
    b[0x40:0x44] = b"PE\0\0"
    struct.pack_into("<H", b, 0x44, machine)
    struct.pack_into("<H", b, 0x58, 0x010B)  # optional header magic
    return bytes(b)


def main():
    with tempfile.TemporaryDirectory() as root:
        # 1. truly empty mod -> warning, exit 0
        d = os.path.join(root, "empty")
        os.makedirs(d)
        write_manifest(d)
        r = run("check", d)
        assert r.returncode == 0, r.stdout + r.stderr
        assert "does nothing" in r.stdout, r.stdout

        # 2. declared plugin missing -> error
        d = os.path.join(root, "missing")
        os.makedirs(d)
        write_manifest(d, {"plugin": "plugins/missing.dll"})
        r = run("check", d)
        assert r.returncode != 0 and "declared plugin missing" in r.stdout, r.stdout

        # 3. legacy layout: root plugin.dll (no manifest "plugin" key)
        d = os.path.join(root, "legacy_ok")
        os.makedirs(d)
        write_manifest(d, {"arch": "x86"})
        with open(os.path.join(d, "plugin.dll"), "wb") as f:
            f.write(make_pe(0x014C))
        r = run("check", d)
        assert r.returncode == 0, r.stdout + r.stderr
        assert "warning: mod declares no entrypoint" not in r.stdout, r.stdout
        assert "0 error(s), 0 warning(s)" in r.stdout, r.stdout

        # 4. legacy non-PE plugin.dll -> error
        d = os.path.join(root, "legacy_bad")
        os.makedirs(d)
        write_manifest(d)
        with open(os.path.join(d, "plugin.dll"), "wb") as f:
            f.write(b"not a dll")
        r = run("check", d)
        assert r.returncode != 0 and "plugin is not a PE image: plugin.dll" in r.stdout, r.stdout

        # 5. legacy wrong arch -> error
        d = os.path.join(root, "legacy_x64")
        os.makedirs(d)
        write_manifest(d, {"arch": "x86"})
        with open(os.path.join(d, "plugin.dll"), "wb") as f:
            f.write(make_pe(0x8664))
        r = run("check", d)
        assert r.returncode != 0 and "plugin arch mismatch" in r.stdout, r.stdout

        # 6. content scaffold kind is accepted and checks clean
        d = os.path.join(root, "content")
        r = run("new", "test.content", d, "--kind", "content")
        assert r.returncode == 0, r.stdout + r.stderr
        r = run("check", d)
        assert r.returncode == 0, r.stdout + r.stderr

        # 7. bad kind message mentions content
        r = run("new", "test.bad", os.path.join(root, "bad"), "--kind", "bogus")
        assert r.returncode != 0 and "content" in r.stdout, r.stdout

        # 8. archive list/extract on a real TTARCH2 fixture
        arch = os.path.join("tests", "fixtures", "foreign", "game", "archives", "FakeA.ttarch2")
        r = run("archive", "list", arch)
        assert r.returncode == 0 and "entries: 3" in r.stdout and "notes.txt" in r.stdout, r.stdout
        out = os.path.join(root, "notes.txt")
        r = run("archive", "extract", arch, "notes.txt", out)
        assert r.returncode == 0, r.stdout + r.stderr
        with open(out, "rb") as f:
            assert f.read() == b"keep me verbatim", "extracted payload mismatch"
        r = run("archive", "extract", arch, "no-such-entry", out)
        assert r.returncode != 0, r.stdout

        # 9. archive replace: rebuild with one swapped payload
        rep = os.path.join(root, "repl.txt")
        with open(rep, "wb") as f:
            f.write(b"replaced!")
        rebuilt = os.path.join(root, "rebuilt.ttarch2")
        r = run("archive", "replace", arch, "notes.txt", rep, rebuilt)
        assert r.returncode == 0, r.stdout + r.stderr
        r = run("archive", "list", rebuilt)
        assert r.returncode == 0 and "entries: 3" in r.stdout and "notes.txt" in r.stdout, r.stdout
        out2 = os.path.join(root, "notes2.txt")
        r = run("archive", "extract", rebuilt, "notes.txt", out2)
        assert r.returncode == 0, r.stdout + r.stderr
        with open(out2, "rb") as f:
            assert f.read() == b"replaced!", "rebuilt payload mismatch"
        r = run("archive", "replace", arch, "missing-entry", rep, rebuilt)
        assert r.returncode != 0, r.stdout

        # 10. archive extract-all (all entries, path-safe)
        outdir = os.path.join(root, "extracted")
        r = run("archive", "extract-all", arch, outdir)
        assert r.returncode == 0 and "extracted 3 entries" in r.stdout, r.stdout + r.stderr
        for name, want in (("notes.txt", b"keep me verbatim"),
                           ("skM1_test_head.d3dmesh", None),
                           ("skM1_test_torso.d3dmesh", None)):
            p = os.path.join(outdir, name)
            assert os.path.exists(p), p
            if want is not None:
                with open(p, "rb") as f:
                    assert f.read() == want, name

        # 11. archive swap: payloads of two entries exchange places
        swapped = os.path.join(root, "swapped.ttarch2")
        r = run("archive", "swap", arch, "notes.txt", "skM1_test_head.d3dmesh", swapped)
        assert r.returncode == 0, r.stdout + r.stderr
        r = run("archive", "list", swapped)
        assert r.returncode == 0, r.stdout
        # swapped entry sizes: notes.txt now 400 bytes, head mesh now 16 bytes
        assert any("400" in l and "notes.txt" in l for l in r.stdout.splitlines()), r.stdout
        assert any("16" in l and "skM1_test_head.d3dmesh" in l for l in r.stdout.splitlines()), r.stdout
        out3 = os.path.join(root, "swapped_notes.txt")
        r = run("archive", "extract", swapped, "notes.txt", out3)
        assert r.returncode == 0, r.stdout + r.stderr
        with open(out3, "rb") as f:
            assert len(f.read()) == 400, "notes.txt should hold head mesh payload"
        r = run("archive", "swap", arch, "notes.txt", "no-such", swapped)
        assert r.returncode != 0, r.stdout

        # 12. archive rotate-names: name pointer rotation moves payload ownership
        rotated = os.path.join(root, "rotated.ttarch2")
        r = run("archive", "rotate-names", arch, "1", rotated)
        assert r.returncode == 0, r.stdout + r.stderr
        out4 = os.path.join(root, "rot_notes.txt")
        r = run("archive", "extract", rotated, "notes.txt", out4)
        assert r.returncode == 0, r.stdout + r.stderr
        with open(out4, "rb") as f:
            assert f.read() != b"keep me verbatim", "notes.txt should now map to a different payload"
        r = run("archive", "rotate-names", arch, "0", rotated)
        assert r.returncode != 0, r.stdout
        # suffix-filtered rotation: only .d3dmesh names rotate, notes.txt intact
        r = run("archive", "rotate-names", arch, "1", rotated + ".s", ".d3dmesh")
        assert r.returncode == 0, r.stdout + r.stderr
        out5 = os.path.join(root, "s_notes.txt")
        r = run("archive", "extract", rotated + ".s", "notes.txt", out5)
        assert r.returncode == 0, r.stdout
        with open(out5, "rb") as f:
            assert f.read() == b"keep me verbatim", "filtered rotation touched notes.txt"

    print("cli-check: all cases passed")


if __name__ == "__main__":
    main()
