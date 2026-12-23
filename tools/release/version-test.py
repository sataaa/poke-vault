#!/usr/bin/env python3
"""Tests of version.py against a small GitHub on this computer.

    python3 tools/release/version-test.py
"""
import json
import pathlib
import tempfile
import unittest

import version
from fake_github import FakeGitHub
from github import ApiError

A, B = "a" * 40, "b" * 40


class Order(unittest.TestCase):
    def test_sorted_as_versions(self):
        want = ["v0.1.0-alpha", "v0.1.0-beta", "v0.1.0-beta.1", "v0.1.0-beta.9", "v0.1.0-beta.10", "v0.1.0-rc.1", "v0.1.0", "v0.1.1-beta.1",
                "v0.2.0", "v0.10.0", "v1.0.0"]
        self.assertEqual(sorted(reversed(want), key=version.order), want)

    def test_other_names(self):
        for tag in ("", "v", "v1", "v1.2", "1.2.3", "v1.2.3.4", "v01.2.3", "v1.2.3-", "v1.2.3-beta.01", "v1.2.3-beta..1", "v1.2.3+build",
                    "V1.2.3", "v1.2.3 ", "v1.2.3\n", "v1.2.3-$(id)", "../v1.2.3", "snapshot"):
            with self.subTest(tag):
                self.assertIsNone(version.order(tag))


class Case(unittest.TestCase):
    def setUp(self):
        self.hub = FakeGitHub()
        self.addCleanup(self.hub.close)
        self.gh = self.hub.client()
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.zip = pathlib.Path(folder.name) / "built.zip"
        self.zip.write_bytes(b"the zip")
        for n in (1, 2, 9):
            self.released(f"v0.1.0-beta.{n}")
        self.hub.tags["snapshot"] = A
        self.hub.add_release("snapshot", prerelease=True)

    def released(self, tag):
        self.hub.tags[tag] = A
        self.hub.latest = self.hub.add_release(tag, {version.FIXED: tag.encode()})["id"]

    def publish(self, tag, commit=B):
        self.zip.with_name("build.json").write_text(json.dumps({"commit": commit, "zip": {"size": 7, "sha256": version.sha256(b"the zip")}}))
        return version.publish(self.gh, tag, commit, self.zip)

    def latest(self):
        return self.hub.releases[self.hub.latest]["tag_name"]


class Check(Case):
    def test_new_tag_and_tag_at_this_commit(self):
        version.check(self.gh, "v0.1.0-beta.10", B)
        self.hub.tags["v0.1.0-beta.10"] = B
        version.check(self.gh, "v0.1.0-beta.10", B)

    def test_annotated_tag(self):
        self.hub.tags["v0.1.0"], self.hub.tag_objects = "c" * 40, {"c" * 40: "d" * 40, "d" * 40: B}
        version.check(self.gh, "v0.1.0", B)
        with self.assertRaisesRegex(version.Refused, B):
            version.check(self.gh, "v0.1.0", A)

    def test_refused(self):
        self.hub.tags["v0.1.0"] = A
        for tag, why in (("v0.1.0", "exists at"), ("v0.1", "not a version"), ("snapshot", "not a version")):
            with self.subTest(tag), self.assertRaisesRegex(version.Refused, why):
                version.check(self.gh, tag, B)
        with self.assertRaisesRegex(version.Refused, "released already"):
            version.check(self.gh, "v0.1.0-beta.9", A)

    def test_an_error_is_not_an_absence(self):
        for where in ("/git/ref/", "/releases/tags/"):
            with self.subTest(where):
                self.hub.failing("GET", where, 503, times=2)
                with self.assertRaises(ApiError):
                    version.check(self.gh, "v0.1.0", B)
                self.hub.fail.clear()


class Publish(Case):
    def test_next_beta(self):
        self.assertTrue(self.publish("v0.1.0-beta.10"))
        r = self.hub.by_tag("v0.1.0-beta.10")
        self.assertEqual((self.latest(), self.hub.tags["v0.1.0-beta.10"]), ("v0.1.0-beta.10", B))
        self.assertEqual((r["name"], r["body"], r["prerelease"]), ("Poke Vault v0.1.0-beta.10", "Changes since v0.1.0-beta.9", False))
        files = self.hub.files("v0.1.0-beta.10")
        full = "PokeVault-v0.1.0-beta.10-windows-x64.zip"
        self.assertEqual(set(files), {full, full + ".sha256", version.FIXED, version.FIXED + ".sha256"})
        self.assertEqual(files[full], files[version.FIXED])
        self.assertRegex(files[version.FIXED + ".sha256"].decode(), rf"^[0-9a-f]{{64}}  {version.FIXED}\n$")

    def test_first_version(self):
        self.hub.releases.clear()
        self.hub.tags.clear()
        self.hub.latest = None
        self.assertTrue(self.publish("v0.1.0-beta.1"))
        self.assertEqual(self.hub.by_tag("v0.1.0-beta.1")["body"], "Changes since the start")

    def test_the_final_version_follows_its_betas(self):
        self.assertTrue(self.publish("v0.1.0"))
        self.assertEqual(self.hub.by_tag("v0.1.0")["body"], "Changes since v0.1.0-beta.9")

    def test_an_older_version_does_not_become_latest(self):
        self.assertFalse(self.publish("v0.1.0-beta.3"))
        self.assertEqual(self.latest(), "v0.1.0-beta.9")
        self.assertEqual(self.hub.by_tag("v0.1.0-beta.3")["body"], "Changes since v0.1.0-beta.2")
        self.released("v0.1.0")
        self.assertFalse(self.publish("v0.1.0-beta.10"))
        self.assertEqual(self.latest(), "v0.1.0")

    def test_a_beta_leaves_latest_to_a_full_version(self):
        self.released("v0.1.0")
        self.assertFalse(self.publish("v0.2.0-beta.1"))
        self.assertEqual(self.latest(), "v0.1.0")
        self.assertTrue(self.hub.by_tag("v0.2.0-beta.1")["prerelease"])
        self.assertTrue(self.publish("v0.2.0"))
        self.assertEqual((self.latest(), self.hub.by_tag("v0.2.0")["prerelease"]), ("v0.2.0", False))

    def test_many_tags(self):
        self.hub.tags = {**{f"v0.0.{n}": A for n in range(150)}, **self.hub.tags}
        self.assertEqual(version.previous(self.gh, "v0.1.0"), "v0.1.0-beta.9")

    def test_refused_without_a_write(self):
        self.hub.tags["v0.1.0"] = A
        for tag in ("v0.1.0", "v0.1.0-beta.9", "v0.1.x"):
            with self.subTest(tag), self.assertRaises(version.Refused):
                self.publish(tag)
        self.assertEqual(self.hub.writes(), [])

    def test_a_failure_before_it_is_public_leaves_nothing(self):
        for method, where, times in (("POST", "/releases/generate-notes", 1), ("POST", "/releases$", 1), ("POST", "/upload/", 1),
                                     ("GET", "/releases/latest", 2)):
            with self.subTest(where):
                before = list(self.hub.releases)
                self.hub.failing(method, where, times=times)
                with self.assertRaises(ApiError):
                    self.publish("v0.1.0-beta.10")
                self.assertEqual((list(self.hub.releases), self.latest()), (before, "v0.1.0-beta.9"))
                self.assertNotIn("v0.1.0-beta.10", self.hub.tags)
        self.assertTrue(self.publish("v0.1.0-beta.10"))

    def test_a_tag_that_appears_elsewhere_meanwhile(self):
        real = self.gh.send_file

        def send_file(*a):
            self.hub.tags["v0.1.0-beta.10"] = A
            return real(*a)
        self.gh.send_file = send_file
        with self.assertRaisesRegex(version.Refused, "exists at"):
            self.publish("v0.1.0-beta.10")
        self.assertIsNone(self.hub.by_tag("v0.1.0-beta.10"))

    def test_a_lost_answer_to_the_last_step(self):
        self.hub.failing("PATCH", "/releases/", 502, after=True)
        self.assertTrue(self.publish("v0.1.0-beta.10"))
        self.hub.failing("PATCH", "/releases/", 502)
        with self.assertRaisesRegex(ApiError, "PATCH"):
            self.publish("v0.1.0-beta.11")
        self.assertEqual(self.latest(), "v0.1.0-beta.10")


if __name__ == "__main__":
    unittest.main()
