#!/usr/bin/env python3
"""Checks the README, the docs and the built home page: every relative link and picture points at
a file that exists, every #anchor at a heading or id that exists, and every picture has alt text.
Links to other sites are not fetched
(tools/check-public.py looks at the public ones). Python's standard library only.

    tools/check-links.py [--site DIR] FILE_OR_FOLDER...
"""
import argparse
import html.parser
import pathlib
import re
import sys
import urllib.parse

errors = []


def slug(heading):
    """GitHub's anchor for a Markdown heading."""
    s = re.sub(r"<[^>]+>", "", heading).strip().lower()
    s = re.sub(r"[^\w\- ]", "", s, flags=re.UNICODE)
    return s.replace(" ", "-")


def md_anchors(path):
    anchors, seen = set(), {}
    in_code = False
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.startswith("```"):
            in_code = not in_code
        if in_code:
            continue
        m = re.match(r"#{1,6}\s+(.*?)\s*#*\s*$", line)
        if m:
            base = slug(m.group(1))
            n = seen.get(base, 0)
            seen[base] = n + 1
            anchors.add(base if n == 0 else f"{base}-{n}")
    return anchors


class Html(html.parser.HTMLParser):
    def __init__(self):
        super().__init__()
        self.links, self.ids, self.imgs = [], set(), []

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if "id" in a:
            self.ids.add(a["id"])
        if tag == "a" and "href" in a:
            self.links.append(a["href"])
        if tag in ("img", "source", "link", "script"):
            for k in ("src", "srcset", "href"):
                if k in a and not (tag == "link" and a.get("rel") in ("canonical",)):
                    self.links.append(a[k].split()[0])
        if tag == "img":
            self.imgs.append(a)


def check_target(src, target, anchors_of):
    if not target or target.startswith(("http://", "https://", "mailto:", "data:")):
        return
    parsed = urllib.parse.urlparse(target)
    path = urllib.parse.unquote(parsed.path)
    dest = (src.parent / path).resolve() if path else src.resolve()
    if path.endswith("/") or (dest.is_dir() and path):
        dest = dest / "index.html" if (dest / "index.html").exists() or src.suffix == ".html" else dest
    if not dest.exists():
        errors.append(f"{src}: {target}: no such file")
        return
    if parsed.fragment and dest.is_file() and dest.suffix in (".md", ".html"):
        if parsed.fragment not in anchors_of(dest):
            errors.append(f"{src}: {target}: no such anchor")


def anchors_of_factory():
    cache = {}

    def anchors_of(path):
        if path not in cache:
            if path.suffix == ".md":
                cache[path] = md_anchors(path)
            else:
                p = Html()
                p.feed(path.read_text(encoding="utf-8"))
                cache[path] = p.ids
        return cache[path]
    return anchors_of


def check_md(path, anchors_of):
    text = path.read_text(encoding="utf-8")
    text = re.sub(r"```.*?```", "", text, flags=re.S)
    # The URL may hold balanced parentheses, as in .../Foo_(bar).
    for m in re.finditer(r"!?\[([^\]]*)\]\(((?:[^()\s]|\([^()\s]*\))+)\)", text):
        if m.group(0).startswith("!") and not m.group(1).strip():
            errors.append(f"{path}: picture {m.group(2)} has no alt text")
        check_target(path, m.group(2), anchors_of)
    p = Html()
    p.feed(text)
    for img in p.imgs:
        if not (img.get("alt") or "").strip():
            errors.append(f"{path}: <img src={img.get('src')}> has no alt text")
    for target in p.links:
        check_target(path, target, anchors_of)


def check_html(path, anchors_of):
    p = Html()
    p.feed(path.read_text(encoding="utf-8"))
    for img in p.imgs:
        if "alt" not in img:
            errors.append(f"{path}: <img src={img.get('src')}> has no alt attribute")
    for target in p.links:
        check_target(path, target, anchors_of)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--site", help="the built home page")
    ap.add_argument("paths", nargs="*")
    a = ap.parse_args()
    anchors_of = anchors_of_factory()
    files = []
    for p in map(pathlib.Path, a.paths):
        files += sorted(p.rglob("*.md")) if p.is_dir() else [p]
    for f in files:
        check_md(f, anchors_of)
    if a.site:
        site = pathlib.Path(a.site)
        index = site / "index.html"
        if not index.exists():
            errors.append(f"{site}: no index.html")
        for f in sorted(site.rglob("*.html")):  # every page, the coverage report's too
            check_html(f, anchors_of)
    for e in errors:
        print(e)
    print(f"check-links: {len(files)} Markdown file(s){' and the site' if a.site else ''}, {len(errors)} problem(s)")
    sys.exit(1 if errors else 0)


if __name__ == "__main__":
    main()
