#!/usr/bin/env python3
"""Checks tools/host-build/sources.py on small made-up repositories.

    python3 tools/sources-test.py
"""
import pathlib
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent / "host-build"))
import sources  # noqa: E402

LIST = """# a comment
portable host/src/app/Json.cpp
windows host/src/app/Session.cpp   # needs Windows

tests host/tests/test_main.cpp
vendored-c third_party/lzma-sdk/C/7zDec.c
"""


class Sources(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.repo = pathlib.Path(tmp.name)
        for f in ("host/src/app/Json.cpp", "host/src/app/Session.cpp", "host/tests/test_main.cpp",
                  "third_party/lzma-sdk/C/7zDec.c", "tools/host-build/sources.txt"):
            self.put(f)

    def put(self, path):
        f = self.repo / path
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text("")

    def load(self, text=LIST):
        (self.repo / "tools/host-build/sources.txt").write_text(text)
        return sources.load(self.repo)

    def refused(self, text, *said):
        with self.assertRaises(SystemExit) as stop:
            self.load(text)
        self.assertEqual(str(stop.exception).splitlines(), [f"sources.txt: {s}" for s in said])

    def test_whole(self):
        for text in (LIST, LIST.replace("\n", "\r\n")):
            got = self.load(text)
            self.assertEqual(got["portable"], ["host/src/app/Json.cpp"])
            self.assertEqual(got["windows"], ["host/src/app/Session.cpp"])
            self.assertEqual(got["ui"], [])

    def test_new_source(self):
        self.put("host/src/ui/New.cpp")
        self.put("tools/new-tool/main.cpp")
        self.refused(LIST, "host/src/ui/New.cpp is not listed: add a line with its kind",
                     "tools/new-tool/main.cpp is not listed: add a line with its kind")

    def test_missing(self):
        (self.repo / "host/src/app/Json.cpp").unlink()
        self.refused(LIST, "host/src/app/Json.cpp is listed but not in the repository")

    def test_twice(self):
        self.refused(LIST + "windows host/src/app/Json.cpp\n", "host/src/app/Json.cpp is listed twice")

    def test_unknown_kind(self):
        kinds = ", ".join(sources.KINDS)
        self.refused(LIST + "linux a.cpp\n", f"line 7 is not a kind ({kinds}) and a file: linux a.cpp")

    def test_this_repository(self):
        self.assertIn("host/tests/test_main.cpp", sources.load()["tests"])


if __name__ == "__main__":
    unittest.main()
