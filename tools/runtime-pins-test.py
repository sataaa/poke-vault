#!/usr/bin/env python3
"""Checks tools/runtime-pins.py on small made-up archives and trees (nothing is downloaded).

    python3 tools/runtime-pins-test.py
"""
import hashlib
import json
import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "runtime-pins.py")


def put(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)


def sha(data):
    return hashlib.sha256(data).hexdigest()


class RuntimePins(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        d = self.dir.name
        ra = os.path.join(d, "ra", "RetroArch-Win64")
        put(os.path.join(ra, "retroarch.exe"), b"ra")
        put(os.path.join(ra, "SDL2.dll"), b"sdl")
        put(os.path.join(ra, "filters", "audio", "echo.dll"), b"echo")
        put(os.path.join(ra, "readme.txt"), b"not pinned")
        cores = os.path.join(d, "cores", "RetroArch-Win64", "cores")
        for n in ("gambatte", "mupen64plus_next", "mgba", "gpsp", "pokemini", "melondsds"):
            put(os.path.join(cores, n + "_libretro.dll"), n.encode())
        dol = os.path.join(d, "dol", "Dolphin-x64")
        put(os.path.join(dol, "Dolphin.exe"), b"dolphin")
        put(os.path.join(dol, "DolphinTool.exe"), b"tool")
        put(os.path.join(dol, "Qt6Core.dll"), b"qt")
        put(os.path.join(dol, "QtPlugins", "platforms", "qwindows.dll"), b"qwin")
        put(os.path.join(dol, "Sys", "GameSettings", "GC6E01.ini"), b"[x]")
        put(os.path.join(d, "RetroArch.7z"), b"A" * 10)
        put(os.path.join(d, "RetroArch_cores.7z"), b"B" * 20)
        put(os.path.join(d, "dolphin-2609b-x64.7z"), b"C" * 30)

    def tearDown(self):
        self.dir.cleanup()

    def run_pins(self, dolphin_archive="dolphin-2609b-x64.7z"):
        d = self.dir.name
        return subprocess.run(
            [sys.executable, SCRIPT, "--set-version", "4",
             "--retroarch", os.path.join(d, "RetroArch.7z"), os.path.join(d, "ra"),
             "--cores", os.path.join(d, "RetroArch_cores.7z"), os.path.join(d, "cores"),
             "--dolphin", os.path.join(d, dolphin_archive), os.path.join(d, "dol")],
            capture_output=True, text=True)

    def test_pins(self):
        r = self.run_pins()
        self.assertEqual(r.returncode, 0, r.stderr)
        pins = json.loads(r.stdout)
        self.assertEqual(pins["setVersion"], 4)
        self.assertEqual(pins["cores"]["gpsp"], "cores/gpsp_libretro.dll")
        self.assertEqual(list(pins["cores"]), ["gambatte", "mupen64plus_next", "mgba", "gpsp", "pokemini", "melondsds"])
        self.assertEqual(pins["dolphin"], {"version": "2609b", "executable": "dolphin/Dolphin.exe", "tool": "dolphin/DolphinTool.exe"})
        ra, cores, dol = pins["archives"]
        # RetroArch: every .exe and .dll, shallow first; the whole tree counted.
        self.assertEqual(list(ra["files"]), ["retroarch.exe", "SDL2.dll", "filters/audio/echo.dll"])
        self.assertEqual(ra["unpackedFiles"], 4)
        self.assertNotIn("dest", ra)
        # Cores: only the listed ones.
        self.assertEqual(cores["unpackedFiles"], 6)
        self.assertEqual(cores["files"]["cores/gpsp_libretro.dll"], sha(b"gpsp"))
        # Dolphin: its own URL and root, unpacked into dolphin/, its names start with it.
        self.assertEqual(dol["url"], "https://dl.dolphin-emu.org/releases/2609b/dolphin-2609b-x64.7z")
        self.assertEqual(dol["root"], "Dolphin-x64")
        self.assertEqual(list(dol)[:7], ["name", "url", "size", "sha256", "root", "dest", "unpack"])
        self.assertEqual(dol["dest"], "dolphin")
        self.assertEqual(dol["size"], 30)
        self.assertEqual(dol["sha256"], sha(b"C" * 30))
        self.assertEqual(dol["unpackedFiles"], 5)
        self.assertEqual(list(dol["files"]), ["dolphin/Dolphin.exe", "dolphin/DolphinTool.exe", "dolphin/Qt6Core.dll",
                                              "dolphin/QtPlugins/platforms/qwindows.dll"])
        self.assertEqual(dol["files"]["dolphin/Dolphin.exe"], sha(b"dolphin"))
        names = [c["name"] for c in pins["credits"]]
        self.assertEqual(names[-4:], ["gpSP", "PokeMini", "melonDS DS", "Dolphin 2609b"])
        # The same input, the same bytes.
        self.assertEqual(self.run_pins().stdout, r.stdout)
        self.assertTrue(r.stdout.endswith("}\n"))

    def test_wrong_dolphin_archive(self):
        os.rename(os.path.join(self.dir.name, "dolphin-2609b-x64.7z"), os.path.join(self.dir.name, "dolphin-x.7z"))
        r = self.run_pins("dolphin-x.7z")
        self.assertNotEqual(r.returncode, 0)

    def test_no_dolphin_tool(self):
        os.remove(os.path.join(self.dir.name, "dol", "Dolphin-x64", "DolphinTool.exe"))
        self.assertNotEqual(self.run_pins().returncode, 0)


if __name__ == "__main__":
    unittest.main()
