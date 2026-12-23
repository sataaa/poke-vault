#!/usr/bin/env python3
"""Tests of the built home page: what each page tells search engines and link previews.

    python3 site/build-test.py
"""
import html.parser
import pathlib
import subprocess
import sys
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
BASE = "https://example.com/some/app/"


class Page(html.parser.HTMLParser):
    def __init__(self, path):
        super().__init__()
        self.meta, self.headings, self.ids, self.canonical, self.title, self.in_title = {}, [], [], None, "", False
        self.feed(path.read_text(encoding="utf-8"))

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        self.in_title = tag == "title"
        if "id" in a:
            self.ids.append(a["id"])
        if tag == "meta":
            self.meta[a.get("name") or a.get("property")] = a.get("content")
        if tag == "link" and a.get("rel") == "canonical":
            self.canonical = a["href"]
        if len(tag) == 2 and tag[0] == "h" and tag[1].isdigit():
            self.headings.append(int(tag[1]))

    def handle_data(self, data):
        if self.in_title:
            self.title += data

    def handle_endtag(self, tag):
        self.in_title = False


class Site(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.folder = tempfile.TemporaryDirectory()
        cls.out = pathlib.Path(cls.folder.name) / "site"
        subprocess.run([sys.executable, HERE / "build.py", "--out", cls.out, "--base-url", BASE], check=True, stdout=subprocess.DEVNULL)
        cls.pages = {p.parent.relative_to(cls.out).as_posix().replace(".", "", 1): Page(p) for p in cls.out.rglob("index.html")}
        del cls.pages["coverage"]  # a report for developers, not a page to be found

    @classmethod
    def tearDownClass(cls):
        cls.folder.cleanup()

    def test_the_sitemap_lists_every_page_and_no_other(self):
        text = (self.out / "sitemap.xml").read_text(encoding="utf-8")
        listed = [u.split("</loc>")[0] for u in text.split("<loc>")[1:]]
        self.assertEqual(sorted(listed), sorted(BASE + (f"{n}/" if n else "") for n in self.pages))
        self.assertNotIn("lastmod", text)

    def test_each_page_has_its_own_head(self):
        for name, p in self.pages.items():
            with self.subTest(name):
                at = BASE + (f"{name}/" if name else "")
                self.assertEqual((p.canonical, p.meta["og:url"], p.meta["og:title"]), (at, at, p.title))
                self.assertTrue(p.meta["og:description"] and p.meta["twitter:title"] and p.meta["twitter:description"])
                for image in (p.meta["og:image"], p.meta["twitter:image"]):
                    self.assertTrue((self.out / image.removeprefix(BASE)).is_file(), image)
        for what in ([p.title for p in self.pages.values()], [p.meta["description"] for p in self.pages.values()]):
            self.assertTrue(all(what))
            self.assertEqual(len(set(what)), len(self.pages))

    def test_headings_and_ids(self):
        for name, p in self.pages.items():
            with self.subTest(name):
                self.assertEqual((p.headings[0], p.headings.count(1)), (1, 1))
                self.assertEqual([(a, b) for a, b in zip(p.headings, p.headings[1:]) if b > a + 1], [])
                self.assertEqual(len(p.ids), len(set(p.ids)))


if __name__ == "__main__":
    unittest.main()
