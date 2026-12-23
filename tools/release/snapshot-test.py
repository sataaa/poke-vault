#!/usr/bin/env python3
"""Tests of snapshot.py against a small GitHub on this computer.

    python3 tools/release/snapshot-test.py
"""
import json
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

    def release(self, files, commit=None):
        """The nightly as it is on GitHub; with `commit` marked as published from it."""
        self.hub.tags["snapshot"] = commit or A
        body = snapshot.NOTES.format(commit=commit, date="2026-01-01", zip=snapshot.ZIP, hash=snapshot.sha256(files[snapshot.ZIP])) if commit else "Notes."
        return self.hub.add_release("snapshot", files, body=body, prerelease=True)

    def publish(self, commit=B):
        self.zip.with_name("build.json").write_text(json.dumps({"commit": commit, "zip": {"size": len(NEW), "sha256": snapshot.sha256(NEW)}}))
        return snapshot.publish(self.gh, commit, self.zip, "2026-01-02")


class Needed(Case):
    def test_no_release_yet(self):
        self.assertTrue(snapshot.needed(self.gh, A))

    def test_a_moved_tag_is_not_enough(self):
        self.release(pair(OLD))
        self.assertTrue(snapshot.needed(self.gh, A))

    def test_published_commit(self):
        self.release(pair(OLD), A)
        self.assertFalse(snapshot.needed(self.gh, A))
        self.assertTrue(snapshot.needed(self.gh, B))

    def test_the_files_must_be_the_marked_ones(self):
        r = self.release(pair(OLD), A)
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
        self.release(pair(OLD), A)
        snapshot.needed(self.gh, A)
        self.assertEqual(self.hub.writes(), [])


class CutOff(BaseException):
    """The runner is gone: nothing after it happens."""


class Publish(Case):
    def check_new(self):
        r = self.hub.by_tag("snapshot")
        self.assertEqual((self.hub.files("snapshot"), self.hub.tags["snapshot"]), (pair(NEW), B))
        self.assertEqual((r["name"], r["prerelease"], self.hub.latest), ("Poke Vault nightly (2026-01-02)", True, None))
        self.assertIn("from commit bbbbbbbbbbbb on 2026-01-02 (UTC)", r["body"])
        self.assertFalse(snapshot.needed(self.gh, B))

    def check_old(self, commit):
        self.assertEqual((self.hub.files("snapshot"), self.hub.tags["snapshot"]), (pair(OLD), A))
        self.assertEqual(snapshot.needed(self.gh, A), not commit)

    def test_the_first_one(self):
        self.assertTrue(self.publish())
        self.check_new()

    def test_after_a_nightly_with_and_without_a_mark(self):
        for commit in (None, A):
            with self.subTest(commit):
                self.hub.releases.clear()
                self.release(pair(OLD), commit)
                self.assertTrue(self.publish())
                self.check_new()

    def test_the_same_commit_again(self):
        self.release(pair(OLD), B)
        self.assertTrue(self.publish())
        self.check_new()

    def test_only_the_zip_that_was_built_from_this_commit(self):
        self.release(pair(OLD), A)
        self.publish()
        self.hub.calls.clear()
        with self.assertRaisesRegex(SystemExit, "was built from"):
            snapshot.publish(self.gh, A, self.zip, "2026-01-03")
        self.zip.write_bytes(NEW + b"!")
        with self.assertRaisesRegex(SystemExit, "not the one that was built"):
            snapshot.publish(self.gh, B, self.zip, "2026-01-03")
        self.assertEqual(self.hub.calls, [])

    def test_an_old_run_replaces_nothing(self):
        self.release(pair(OLD), A)
        self.hub.ahead[A, B] = "behind"
        self.assertFalse(self.publish())
        self.check_old(A)
        self.assertEqual(self.hub.writes(), [])

    def writes_of_a_run(self, commit):
        self.release(pair(OLD), commit)
        self.hub.calls.clear()
        self.publish()
        n = len(self.hub.writes())
        self.hub.releases.clear()
        return n

    def test_every_write_can_fail(self):
        for commit in (None, A):
            for n in range(self.writes_of_a_run(commit)):
                for after in (False, True):
                    with self.subTest(commit=commit, write=n, after=after):
                        self.hub.releases.clear()
                        self.release(pair(OLD), commit)
                        self.hub.fail_write(n, after)
                        try:
                            self.publish()
                        except ApiError:
                            self.check_old(commit)
                            self.publish()
                        else:
                            self.publish() # what was left lying goes with the next one
                        self.check_new()

    def test_the_run_can_be_cut_off_at_every_write(self):
        real = self.gh.request
        for commit in (None, A):
            for n in range(self.writes_of_a_run(commit)):
                with self.subTest(commit=commit, write=n):
                    self.hub.releases.clear()
                    self.release(pair(OLD), commit)
                    left = [n]

                    def request(method, *a, **k):
                        if method != "GET":
                            if not left[0]:
                                raise CutOff
                            left[0] -= 1
                        return real(method, *a, **k)
                    self.gh.request = request
                    with self.assertRaises(CutOff):
                        self.publish()
                    self.gh.request = real
                    files = self.hub.files("snapshot")
                    whole = [p for p in (pair(OLD), pair(NEW)) if p.items() <= files.items()]
                    kept = {f.removesuffix(snapshot.PREVIOUS): d for f, d in files.items() if d in pair(OLD).values()}
                    self.assertTrue(kept == pair(OLD) or not snapshot.needed(self.gh, B))
                    if not whole:
                        self.assertTrue(snapshot.needed(self.gh, A) and snapshot.needed(self.gh, B))
                    self.publish()
                    self.check_new()

    def test_never_the_zip_of_one_build_with_the_sum_of_another(self):
        self.release(pair(OLD), A)
        real, seen = self.gh.request, []

        def request(*a, **k):
            answer = real(*a, **k)
            files = self.hub.files("snapshot")
            seen.append((files.get(snapshot.ZIP), files.get(snapshot.SUM)))
            return answer
        self.gh.request = request
        self.publish()
        for zip_, sum_ in seen:
            if zip_ and sum_:
                self.assertEqual(sum_, snapshot.sum_file(snapshot.sha256(zip_)))

    def test_files_that_arrive_damaged_are_not_published(self):
        self.release(pair(OLD), A)
        real = self.gh.send_file
        self.gh.send_file = lambda release, name, data: real(release, name, data[:-1])
        with self.assertRaisesRegex(ApiError, "not public as it was built"):
            self.publish()
        self.check_old(A)

    def test_an_error_is_not_an_absence(self):
        self.release(pair(OLD), A)
        self.hub.failing("GET", "/releases/tags/", 503, times=2)
        with self.assertRaises(ApiError):
            self.publish()
        self.assertEqual(self.hub.writes(), [])


if __name__ == "__main__":
    unittest.main()
