#!/usr/bin/env python3
"""Tests of newest.py: which coverage report the home page gets, from a small GitHub on this
computer and a repository made for it.

    python3 tools/coverage/newest-test.py
"""
import contextlib
import io
import json
import os
import pathlib
import subprocess
import tempfile
import unittest
import zipfile

import newest
import report
from fake_github import FakeGitHub
from github import ApiError


def a_report(commit, **more):
    info = {"commit": commit, "measured": "2026-01-02T03:04:05Z", "platform": "Linux", "lines": {"run": 1, "all": 2}, "checks": 9, **more}
    return {"report.json": json.dumps(info), "index.html": commit, "files/a.cpp.html": "a", "coverage.json": report.badge("c", "50%", "red"),
            "checks.json": report.badge("c", "9", "blue")}


class Newest(unittest.TestCase):
    def setUp(self):
        self.hub = FakeGitHub()
        self.addCleanup(self.hub.close)
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.dir = pathlib.Path(folder.name)
        self.addCleanup(os.chdir, os.getcwd())
        (self.dir / "repo").mkdir()
        os.chdir(self.dir / "repo")
        self.git("init", "-q", "-b", "main")
        self.old, self.mid, self.tip = self.commit(), self.commit(), self.commit()
        self.git("switch", "-q", "-c", "other", self.old)
        self.elsewhere = self.commit()
        self.git("switch", "-q", "main")

    def git(self, *args):
        return subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.com", *args], check=True, capture_output=True,
                              text=True).stdout.strip()

    def commit(self):
        self.git("commit", "-q", "--allow-empty", "-m", str(self.hub.id()))
        return self.git("rev-parse", "HEAD")

    def add(self, commit, day, files=None, branch="main", path=newest.BUILD, fork=False, expired=False):
        data = io.BytesIO()
        with zipfile.ZipFile(data, "w") as z:
            for n, d in (files or a_report(commit)).items():
                z.writestr(n, d)
        a, run = self.hub.id(), self.hub.id()
        self.hub.blobs[a] = data.getvalue()
        self.hub.runs[run] = {"id": run, "path": path, "head_sha": commit}
        self.hub.artifacts.insert(0, {"id": a, "name": "coverage", "expired": expired, "created_at": f"2026-01-{day:02}T00:00:00Z", "workflow_run": {
            "id": run, "head_branch": branch, "head_sha": commit, "repository_id": 1, "head_repository_id": 2 if fork else 1}})
        return a

    def fetch(self):
        out = self.dir / f"out{self.hub.id()}"
        with contextlib.redirect_stdout(io.StringIO()):
            got = newest.fetch(self.hub.client(), out)
        self.assertEqual(out.exists(), got is not None)
        if got:
            self.assertEqual(json.loads((out / "report.json").read_text())["commit"], got)
        return got

    def test_nothing_yet(self):
        self.assertIsNone(self.fetch())

    def test_the_newest_commit_wins_not_the_newest_run(self):
        self.add(self.mid, 1)
        self.add(self.old, 2)  # an old run, started again
        self.assertEqual(self.fetch(), self.mid)

    def test_more_than_a_page_back(self):
        self.add(self.mid, 1)
        for n in range(120):
            self.add(self.elsewhere, 2, branch="other")
        self.assertEqual(self.fetch(), self.mid)

    def test_not_taken(self):
        self.add(self.old, 1)
        self.add(self.tip, 2, branch="other")
        self.add(self.tip, 3, fork=True)
        self.add(self.tip, 4, expired=True)
        self.add(self.tip, 5, path=".github/workflows/other.yml")
        self.add(self.elsewhere, 6)
        self.add("f" * 40, 7)
        no_commit = a_report(self.tip)
        del no_commit["report.json"]
        self.add(self.tip, 8, no_commit)  # as the reports before had it
        self.add(self.tip, 9, a_report(self.mid))
        self.add(self.tip, 10, {**a_report(self.tip), "files/run.js": "x"})
        self.add(self.tip, 11, {**a_report(self.tip), "../up.html": "x"})
        self.add(self.tip, 12, {**a_report(self.tip), "files/a.cpp.html": "<SCRIPT>"})
        self.hub.blobs[self.add(self.tip, 13)] = b"no zip"
        del self.hub.blobs[self.add(self.tip, 14)]
        self.assertEqual(self.fetch(), self.old)

    def test_an_error_is_not_an_absence(self):
        self.add(self.tip, 1)
        for where in ("/actions/artifacts$", "/actions/runs/", "/zip$"):
            with self.subTest(where):
                self.hub.failing("GET", where, 503, times=2)
                with self.assertRaises(ApiError):
                    self.fetch()
                self.hub.fail.clear()

    def test_it_needs_the_history(self):
        self.git("clone", "-q", "--depth", "1", f"file://{self.dir}/repo", str(self.dir / "shallow"))
        os.chdir(self.dir / "shallow")
        with self.assertRaisesRegex(SystemExit, "whole history"):
            newest.main([str(self.dir / "out")])


if __name__ == "__main__":
    unittest.main()
