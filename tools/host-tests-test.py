#!/usr/bin/env python3
"""Checks how the unit test program itself behaves: what it skips and fails, how tests are chosen,
and that two runs at once leave each other's files alone.

    python3 tools/host-tests-test.py HOST_TESTS protocol/games.json
"""
import os
import pathlib
import re
import subprocess
import sys
import tempfile
import unittest

EXE, GAMES = "", ""


class HostTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.parent = pathlib.Path(self.tmp.name)
        # The folder of older versions, which every run emptied, and one that looks like another run's.
        self.kept = [self.parent / "pokevault-host-tests" / "keep", self.parent / "pokevault-host-tests-0" / "keep"]
        for f in self.kept:
            f.parent.mkdir()
            f.write_text("keep")

    def tearDown(self):
        self.assertEqual([f.read_text() for f in self.kept], ["keep", "keep"])
        self.assertEqual(len(list(self.parent.iterdir())), 2, "a run left its folder behind")

    def start(self, *args):
        env = {**os.environ, "TMPDIR": self.tmp.name, "TMP": self.tmp.name, "TEMP": self.tmp.name}
        env.pop("PV_RUNTIME_DOWNLOAD_ROOT", None)
        return subprocess.Popen([EXE, GAMES, *args], env=env, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)

    def run_tests(self, *args):
        p = self.start(*args)
        return p.communicate()[0], p.returncode

    def test_list(self):
        out, code = self.run_tests("--list")
        names = out.split()
        self.assertEqual(code, 0)
        self.assertGreater(len(names), 300)
        self.assertEqual(len(names), len(set(names)))

    def test_nothing_given_is_skipped(self):
        for name in ("gen1_reference_saves", "rom_real_folder", "runtime_real_folder", "runtime_real_download"):
            out, code = self.run_tests("", "", "", "", "", "--only", name)
            self.assertRegex(out, rf"(?m)^skip {name} \(.+\)$")
            self.assertRegex(out, r"(?m)^1 tests on \w+: 0 ok, 0 not ok, 1 skipped$")
            self.assertRegex(out, r"0 checks, 0 failed\nHOST_TESTS_EXIT=0\n$")
            self.assertEqual(code, 0)

    def test_missing_folder_fails(self):
        gone = str(self.parent / "gone")
        for name, args in (("gen1_reference_saves", [gone]), ("rom_real_folder", ["", "", "", "", gone]),
                           ("runtime_real_folder", ["", "", gone, gone]), ("runtime_real_folder", ["", "", gone, ""])):
            out, code = self.run_tests("--only", name, *args)
            self.assertRegex(out, rf"(?m)^FAIL {name} ")
            self.assertRegex(out, r"[1-9]\d* failed\nHOST_TESTS_EXIT=1\n$")
            self.assertEqual(code, 1)

    def test_choosing(self):
        def ran(*args):
            out, code = self.run_tests(*args)
            self.assertEqual(code, 0, out)
            return re.findall(r"(?m)^ok   (\S+) \(\d+\.\d\d s\)$", out)

        self.assertEqual(ran("--only", "json"), ["json"])
        self.assertEqual(ran("--only", "solo_motion"), ["solo_motion"])  # not solo_motion_state too
        self.assertEqual(ran("--only", "placeholder"), ["placeholder_sizes", "placeholder_picture"])
        self.assertEqual(ran("--only", "placeholder", "", "--only", "placeholder", "--only", "json"),
                         ["placeholder_sizes", "placeholder_picture", "json"])

    def test_unknown(self):
        for args in (["--only", "no_such_test"], ["--only", "json", "--only", "jso"], ["--only", ""], ["--only"], ["--onyl", "json"]):
            out, code = self.run_tests(*args)
            self.assertEqual(code, 2, args)
            self.assertRegex(out, r"^host_tests: ")
            self.assertNotIn("checks,", out)

    def test_two_at_once(self):
        runs = [self.start("--only", "session_saves") for _ in range(2)]
        for p in runs:
            out = p.communicate()[0]
            self.assertEqual(p.returncode, 0, out)
            self.assertNotIn("FAIL", out)


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    EXE, GAMES = os.path.abspath(sys.argv.pop(1)), os.path.abspath(sys.argv.pop(1))
    unittest.main()
