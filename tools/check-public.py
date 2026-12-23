#!/usr/bin/env python3
"""Looks at what is public, after a deploy of the home page: the page, the guide, every page of the
sitemap, robots.txt, the two badges, and the downloads of the Latest release and the nightly.

    tools/check-public.py [--base-url URL] [--repo-url URL]

It follows redirects as a browser does and reads the headers only of the zips. What is missing or
not what it should be fails. A server that does not answer or asks to wait says nothing about what
is there: that is asked again and, in the end, only a warning. Python's standard library only.
"""
import argparse
import http.client
import json
import re
import sys
import time
import urllib.error
import urllib.request

BASE_URL = "https://sataaa.github.io/poke-vault/"
REPO_URL = "https://github.com/sataaa/poke-vault"


class Wrong(Exception):
    """It is missing, or not what it should be."""


class NoAnswer(Exception):
    """The server did not say."""


class SameMethod(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, *a):
        new = super().redirect_request(req, *a)
        if new:
            new.method = req.get_method()  # a HEAD stays one
        return new


def ask(url, method="GET"):
    """(the headers, the text)"""
    req = urllib.request.Request(url, method=method, headers={"User-Agent": "link-check"})
    try:
        with urllib.request.build_opener(SameMethod).open(req, timeout=15) as r:
            return r.headers, r.read(1_000_000).decode("utf-8", "replace")
    except urllib.error.HTTPError as e:
        e.close()
        if e.code in (404, 410):
            raise Wrong(f"HTTP {e.code}") from None
        raise NoAnswer(f"HTTP {e.code}") from None
    except (OSError, http.client.HTTPException) as e:
        raise NoAnswer(str(e)) from None


def typed(headers, *want):
    kind = headers.get_content_type()
    if kind not in want:
        raise Wrong(f"it is {kind}, not {want[0]}")


def page(url):
    headers, text = ask(url)
    typed(headers, "text/html")
    if "Poke Vault" not in text:
        raise Wrong("it is another page")


def sitemap(url, base):
    headers, text = ask(url)
    typed(headers, "application/xml", "text/xml")
    listed = re.findall(r"<loc>([^<]*)</loc>", text)
    if base not in listed or not all(u.startswith(base) for u in listed):
        raise Wrong(f"it does not list the pages of {base}")
    for u in listed:
        try:
            page(u)
        except (Wrong, NoAnswer) as e:
            raise type(e)(f"{u}: {e}") from None


def robots(url, base):
    headers, text = ask(url)
    typed(headers, "text/plain")
    if f"Sitemap: {base}sitemap.xml" not in text.splitlines():
        raise Wrong("it does not name the sitemap")


def badge(url):
    headers, text = ask(url)
    typed(headers, "application/json")
    try:
        b = json.loads(text)
        good = b["schemaVersion"] == 1 and b["label"] and b["message"]
    except (ValueError, KeyError, TypeError):
        good = False
    if not good:
        raise Wrong("it is no badge")


def archive(url):
    name = url.rsplit("/", 1)[1]
    headers, _ = ask(url, "HEAD")
    typed(headers, "application/octet-stream", "application/zip", "application/x-zip-compressed")
    if headers.get_filename() != name or int(headers.get("Content-Length") or 0) < 1_000_000:
        raise Wrong(f"it is {headers.get_filename()} with {headers.get('Content-Length')} bytes")


def checksum(url):
    name = url.rsplit("/", 1)[1].removesuffix(".sha256")
    if not re.fullmatch(rf"[0-9a-f]{{64}}  {re.escape(name)}\n", ask(url)[1]):
        raise Wrong(f"it is not the SHA-256 of {name}")


def everything(base, repo):
    latest = repo + "/releases/latest/download/PokeVault-windows-x64.zip"
    nightly = repo + "/releases/download/snapshot/PokeVault-snapshot-windows-x64.zip"
    return [(page, base), (page, base + "guide/"), (page, base + "coverage/"), (sitemap, base + "sitemap.xml", base),
            (robots, base + "robots.txt", base), (badge, base + "coverage/coverage.json"), (badge, base + "coverage/checks.json"),
            (archive, latest), (checksum, latest + ".sha256"), (archive, nightly), (checksum, nightly + ".sha256")]


def look(checks, rounds=3, pause=20):
    """What is still wrong or unknown after the last round; a fresh deploy takes a moment to show."""
    for left in reversed(range(rounds)):
        again, bad = [], []
        for c in checks:
            try:
                c[0](*c[1:])
            except (Wrong, NoAnswer) as e:
                again.append(c)
                bad.append((c[1], e))
        if not bad or not left:
            return bad
        checks = again
        time.sleep(pause)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--base-url", default=BASE_URL)
    ap.add_argument("--repo-url", default=REPO_URL)
    a = ap.parse_args()
    checks = everything(a.base_url, a.repo_url)
    bad = look(checks)
    wrong = [b for b in bad if isinstance(b[1], Wrong)]
    for url, e in bad:
        print(f"::error::{url}: {e}" if isinstance(e, Wrong) else f"::warning::{url}: no answer to go by ({e})")
    print(f"check-public: {len(checks)} addresses, {len(wrong)} problem(s), {len(bad) - len(wrong)} without an answer")
    sys.exit(1 if wrong else 0)


if __name__ == "__main__":
    main()
