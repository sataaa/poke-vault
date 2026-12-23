#!/usr/bin/env python3
"""Tests of the coverage report and of what the home page does with it, on a made-up measurement.

    python3 tools/coverage/report-test.py
"""
import gzip
import json
import pathlib
import subprocess
import sys
import tempfile
import unittest

import report

HERE = pathlib.Path(__file__).resolve().parent
COMMIT = "0123456789ab" + "c" * 28
NOTED = {"commit": COMMIT, "measured": "2026-01-02T03:04:05Z", "platform": "Ubuntu 26.04, g++ 15.2.0"}


class Reports(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.dir = pathlib.Path(folder.name)
        (self.dir / "repo/host/src").mkdir(parents=True)
        (self.dir / "repo/host/src/a.cpp").write_text("int a;\nint b;\nint c;\n")
        lines = [{"line_number": n, "count": n - 1} for n in (1, 2, 3)]
        (self.dir / "work").mkdir()
        (self.dir / "work/a.gcov.json.gz").write_bytes(gzip.compress(json.dumps(
            {"current_working_directory": str(self.dir / "repo"), "files": [{"file": "host/src/a.cpp", "lines": lines}]}).encode()))

    def measure(self, log="1234 checks, 0 failed\n", noted=NOTED):
        out = self.dir / "report"
        (self.dir / "work/tests.log").write_text(log)
        (self.dir / "work/measured.json").write_text(json.dumps(noted))
        end = subprocess.run([sys.executable, HERE / "report.py", "--repo", self.dir / "repo", "--json-dir", self.dir / "work",
                              "--tests-log", self.dir / "work/tests.log", "--out", out], capture_output=True, text=True)
        self.assertEqual(end.returncode, 0, end.stderr)
        return out

    def site(self, *args):
        out = self.dir / "site"
        end = subprocess.run([sys.executable, HERE.parents[1] / "site/build.py", "--out", out, *args], capture_output=True, text=True)
        self.assertEqual(end.returncode, 0, end.stderr)
        links = subprocess.run([sys.executable, HERE.parent / "check-links.py", "--site", out], capture_output=True, text=True)
        self.assertEqual(links.returncode, 0, links.stdout)
        badges = [json.loads((out / "coverage" / n).read_text()) for n in ("coverage.json", "checks.json")]
        self.assertTrue(all(set(b) == {"schemaVersion", "label", "message", "color"} and b["schemaVersion"] == 1 for b in badges))
        return (out / "coverage/index.html").read_text(), {b["label"]: b["message"] for b in badges}

    def check_none(self, page, badges):
        self.assertIn("no coverage report at the moment", page)
        self.assertNotRegex(page.split("<body>")[1], r"\d %|\d checks")
        self.assertEqual(badges, {"Linux portable coverage": "unavailable", "Linux unit checks": "unavailable"})

    def test_it_says_what_was_measured(self):
        page, badges = self.site("--coverage", self.measure())
        self.assertIn(f'Measured on 2026-01-02 at 03:04 UTC from commit <a href="{report.REPO_URL}/commit/{COMMIT}">0123456789ab</a>, on Ubuntu 26.04', page)
        self.assertEqual(badges, {"Linux portable coverage": "67%", "Linux unit checks": "1,234"})
        info = json.loads((self.dir / "site/coverage/report.json").read_text())
        self.assertEqual({k: info[k] for k in NOTED}, NOTED)
        self.assertEqual((info["lines"], info["checks"]), ({"run": 2, "all": 3}, 1234))

    def test_named_tests_and_skips_when_the_log_has_them(self):
        page = (self.measure("9 tests on Linux: 7 ok, 0 not ok, 2 skipped\n1234 checks, 0 failed\n") / "index.html").read_text()
        self.assertIn("9 tests (2 skipped) with 1,234 checks", page)

    def test_local_changes_are_told(self):
        self.assertIn("</a> with local changes, on", (self.measure(noted={**NOTED, "commit": COMMIT + "-dirty"}) / "index.html").read_text())

    def test_no_report(self):
        self.check_none(*self.site())
        self.check_none(*self.site("--coverage", self.dir / "nothing"))

    def test_older_report_without_a_commit(self):
        out = self.measure()
        (out / "report.json").unlink()
        self.check_none(*self.site("--coverage", out))

    def test_malformed(self):
        good = json.loads((self.measure() / "report.json").read_text())
        for name, text in [("report.json", t) for t in ("", "[]", "{", json.dumps({**good, "commit": "main"}), json.dumps({**good, "measured": "today"}),
                                                        json.dumps({**good, "lines": {"run": 0, "all": 0}}), json.dumps({**good, "checks": 7}),
                                                        json.dumps({**good, "commit": "d" * 40}))] + [
                          ("coverage.json", "{}"), ("checks.json", ""), ("index.html", "")]:
            with self.subTest(name=name, text=text):
                out = self.measure()
                (out / name).write_text(text)
                self.check_none(*self.site("--coverage", out))


if __name__ == "__main__":
    unittest.main()
