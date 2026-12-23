#!/usr/bin/env python3
"""Tests of snapshot.py against a small GitHub on this computer.

    python3 tools/release/snapshot-test.py
"""
import pathlib
import tempfile
import unittest

import snapshot
from fake_github import FakeGitHub
from github import ApiError

A, B = "a" * 40, "b" * 40
OLD, NEW = b"the old zip", b"the new zip"


def pair(data):
    return {snapshot.ZIP: data, snapshot.SUM: snapshot.sum_file(snapshot.sha256(data))}


class Case(unittest.TestCase):
    def setUp(self):
        self.hub = FakeGitHub()
        self.addCleanup(self.hub.close)
        self.gh = self.hub.client()
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.zip = pathlib.Path(folder.name) / "built.zip"
        self.zip.write_bytes(NEW)

    def release(self, files, body="Notes."):
        self.hub.tags["snapshot"] = A
        return self.hub.add_release("snapshot", files, body=body, prerelease=True)


class Needed(Case):
    def test_no_release_yet(self):
        self.assertTrue(snapshot.needed(self.gh, A))

    def test_a_moved_tag_is_not_enough(self):
        self.release(pair(OLD))
        self.assertTrue(snapshot.needed(self.gh, A))

    def test_published_commit(self):
        self.release(pair(NEW))
        snapshot.mark(self.gh, A, self.zip)
        self.assertFalse(snapshot.needed(self.gh, A))
        self.assertTrue(snapshot.needed(self.gh, B))

    def test_the_files_must_be_the_marked_ones(self):
        r = self.release(pair(NEW))
        snapshot.mark(self.gh, A, self.zip)
        for name in (snapshot.ZIP, snapshot.SUM):
            with self.subTest(name):
                a = next(a for a in r["assets"] if a["name"] == name)
                a["digest"], was = "sha256:" + "0" * 64, a["digest"]
                self.assertTrue(snapshot.needed(self.gh, A))
                a["digest"] = was
                r["assets"].remove(a)
                self.assertTrue(snapshot.needed(self.gh, A))
                r["assets"].append(a)
        self.assertFalse(snapshot.needed(self.gh, A))

    def test_an_error_is_not_an_absence(self):
        for status in (401, 403, 429, 500, 502):
            with self.subTest(status):
                self.hub.failing("GET", "/releases/tags/", status, times=2)
                with self.assertRaises(ApiError):
                    snapshot.needed(self.gh, A)
                self.hub.fail.clear()

    def test_a_short_outage_is_waited_out(self):
        self.hub.failing("GET", "/releases/tags/", 502)
        self.assertTrue(snapshot.needed(self.gh, A))

    def test_it_only_reads(self):
        self.release(pair(NEW))
        snapshot.needed(self.gh, A)
        self.assertEqual(self.hub.writes(), [])


class Mark(Case):
    def test_only_for_the_files_that_are_public(self):
        wrong_sum = {**pair(NEW), snapshot.SUM: pair(OLD)[snapshot.SUM]}
        for files in (pair(OLD), wrong_sum, {snapshot.ZIP: NEW}, {}):
            with self.subTest(list(files)):
                self.hub.releases.clear()
                r = self.release(files)
                with self.assertRaises(ApiError):
                    snapshot.mark(self.gh, A, self.zip)
                self.assertEqual(r["body"], "Notes.")

    def test_replaces_the_mark_before_it(self):
        r = self.release(pair(NEW))
        snapshot.mark(self.gh, B, self.zip)
        r["body"] = r["body"].replace("\n", "\r\n")
        snapshot.mark(self.gh, A, self.zip)
        self.assertEqual(r["body"].count("<!--"), 1)
        self.assertTrue(r["body"].startswith("Notes.\n\n<!-- published: commit " + A))


if __name__ == "__main__":
    unittest.main()
