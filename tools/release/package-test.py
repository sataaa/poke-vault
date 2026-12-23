#!/usr/bin/env python3
"""Tests of package.py with made-up programs in a zip like the app's.

    python3 tools/release/package-test.py
"""
import json
import pathlib
import struct
import subprocess
import sys
import tempfile
import unittest
import zipfile
from unittest import mock

import package


def program(linker=(14, 44), machine=0x8664):
    pe = b"PE\0\0" + struct.pack("<H", machine) + bytes(18) + struct.pack("<HBB", 0x20B, *linker)
    return b"MZ".ljust(60, b"\0") + struct.pack("<I", 64) + pe


def app():
    files = {n: b"x" for n in package.expected_files()}
    files.update({n: (package.REPO / p).read_bytes() for n, p in package.SAME.items()})
    files.update({n: program() for n in files if n.endswith(".exe")})
    dlls = [n for n in files if n.endswith(".dll")]
    files.update({n: program((14, 52)) + n.encode() for n in dlls})
    files["vc-runtime/manifest.sha256"] = "".join(f"{package.sha256(files[n])} *{n.split('/')[1]}\n" for n in dlls).encode()
    return files


class Zip(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.zip = pathlib.Path(folder.name) / "app.zip"
        # The font is not in the repository: its pin is that of the made-up one here.
        pins = {**package.pins(), **{k: package.sha256(b"x") for k in package.PINNED.values()}}
        patch = mock.patch.object(package, "pins", lambda: pins)
        patch.start()
        self.addCleanup(patch.stop)

    def problems(self, files, more=()):
        with zipfile.ZipFile(self.zip, "w", zipfile.ZIP_DEFLATED) as z:
            for n, d in [*files.items(), *more]:
                z.writestr(n, d)
        return package.look_at(self.zip)[1]

    def test_the_app(self):
        self.assertEqual(self.problems(app()), [])

    def test_missing(self):
        for name in ("vc-runtime/msvcp140_2.dll", "PokeVault.exe", "THIRD-PARTY-NOTICES.txt", "vc-runtime/manifest.sha256"):
            with self.subTest(name):
                files = app()
                del files[name]
                self.assertIn(f"{name} is missing", self.problems(files))

    def test_what_must_never_ship(self):
        for name in ("profiles/me/profile.json", "saves/red.sav", "roms/red.gb", "retroarch/retroarch.exe", "retroachievements.dat", "host.log"):
            with self.subTest(name):
                self.assertIn(f"{name} does not belong there", self.problems({**app(), name: b"x"}))

    def test_changed_files(self):
        for name, data, why in (("vc-runtime/msvcp140.dll", program((14, 52)), "not the file its manifest names"),
                                ("PokeVault.exe", program((14, 52)), "linked with 14.52, not 14.44"),
                                ("PokeVault.exe", program(machine=0x14C), "not a 64-bit"),
                                ("pv-firewall.exe", b"MZ", "not a 64-bit"),
                                ("runtime.json", b"{}", "not the repository's"),
                                ("assets/fonts/KosugiMaru-Regular.ttf", b"y", "not the pinned file"),
                                ("assets/sounds/tick.ogg", b"", "is empty"),
                                ("vc-runtime/manifest.sha256", b"\xff", "does not list")):
            with self.subTest(name=name, why=why):
                self.assertRegex("\n".join(self.problems({**app(), name: data})), why)

    def test_names(self):
        for name in ("../up.txt", "/abs.txt", "C:/abs.txt", "assets\\back.txt", "pokevault.EXE"):
            with self.subTest(name):
                self.assertRegex(self.problems(app(), [(name, b"x")])[0], "names that do not unpack")

    def test_damaged(self):
        self.problems(app())
        whole = self.zip.read_bytes()
        at = whole.index(b"PokeVault.exe") + 20
        for data in (b"", whole[:len(whole) // 2], whole[:at] + bytes([whole[at] ^ 0xFF]) + whole[at + 1:]):
            self.zip.write_bytes(data)
            self.assertRegex(package.look_at(self.zip)[1][0], "does not unpack")

    def test_build_json(self):
        self.problems(app())
        version = self.zip.with_name("version.txt")
        version.write_text("14.52.1\n")
        with mock.patch.object(sys, "argv", ["package.py", str(self.zip), "a" * 40, "--vc-version", str(version)]), mock.patch("builtins.print"):
            package.main()
        info = json.loads(self.zip.with_name("build.json").read_text())
        self.assertEqual((info["commit"], info["toolset"], info["vcRuntime"]), ("a" * 40, "14.44", "14.52.1"))
        self.assertEqual(set(info["files"]), package.expected_files())
        self.assertEqual(package.built(self.zip, "a" * 40), self.zip.read_bytes())

    def test_a_bad_zip_fails_and_writes_nothing(self):
        self.problems({})
        end = subprocess.run([sys.executable, package.__file__, str(self.zip), "a" * 40, "--vc-version", "none"], capture_output=True, text=True)
        self.assertEqual(end.returncode, 1)
        self.assertIn("::error::app.zip: PokeVault.exe is missing", end.stderr)
        self.assertFalse(self.zip.with_name("build.json").exists())


if __name__ == "__main__":
    unittest.main()
