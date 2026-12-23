#!/usr/bin/env python3
"""Tests of check-public.py against a made-up site and download server on this computer.

    python3 tools/check-public-test.py
"""
import http.server
import importlib.util
import pathlib
import threading
import unittest

spec = importlib.util.spec_from_file_location("check_public", pathlib.Path(__file__).with_name("check-public.py"))
public = importlib.util.module_from_spec(spec)
spec.loader.exec_module(public)

LATEST, NIGHTLY = "PokeVault-windows-x64.zip", "PokeVault-snapshot-windows-x64.zip"
HTML, BADGE = "text/html; charset=utf-8", '{"schemaVersion": 1, "label": "coverage", "message": "unavailable"}'


class Public(unittest.TestCase):
    def setUp(self):
        test = self
        self.asked = []

        class Handler(http.server.BaseHTTPRequestHandler):
            def log_message(self, *a):
                pass

            def do_GET(self):
                test.asked.append((self.command, self.path))
                status, headers, text = test.answers.get(self.path, (404, {}, ""))
                if isinstance(status, list):  # one answer after another, the last one stays
                    status = status.pop(0) if len(status) > 1 else status[0]
                self.send_response(status)
                for k, v in {"Content-Length": len(text.encode()), **headers}.items():
                    self.send_header(k, str(v))
                self.end_headers()
                if self.command == "GET":
                    self.wfile.write(text.encode())

            do_HEAD = do_GET

        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        threading.Thread(target=self.server.serve_forever, args=(0.02,), daemon=True).start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)
        self.at = f"http://127.0.0.1:{self.server.server_port}"
        self.base, self.repo = self.at + "/app/", self.at + "/repo"
        self.answers = {
            "/app/coverage/coverage.json": (200, {"Content-Type": "application/json"}, BADGE),
            "/app/coverage/checks.json": (200, {"Content-Type": "application/json"}, BADGE),
            "/app/robots.txt": (200, {"Content-Type": "text/plain"}, f"User-agent: *\nSitemap: {self.base}sitemap.xml\n"),
            "/app/sitemap.xml": (200, {"Content-Type": "application/xml"}, "".join(f"<loc>{self.base}{p}</loc>" for p in ("", "guide/", "more/"))),
        }
        for p in ("", "guide/", "coverage/", "more/"):
            self.answers["/app/" + p] = (200, {"Content-Type": HTML}, "Poke Vault")
        for at, name in (("/repo/releases/latest/download/", LATEST), ("/repo/releases/download/snapshot/", NIGHTLY)):
            for n, size, text in ((name, 11_000_000, ""), (name + ".sha256", None, "0" * 64 + f"  {name}\n")):
                self.answers[at + n] = (302, {"Location": f"{self.at}/files/{n}"}, "")
                self.answers["/files/" + n] = (200, {"Content-Type": "application/octet-stream", "Content-Disposition": f"attachment; filename={n}",
                                                     **({"Content-Length": size} if size else {})}, text)

    def look(self):
        return [(url.removeprefix(self.at), type(e).__name__, str(e)) for url, e in public.look(public.everything(self.base, self.repo), pause=0)]

    def test_all_there_and_no_zip_downloaded(self):
        self.assertEqual(self.look(), [])
        self.assertEqual({m for m, p in self.asked if p.endswith(".zip")}, {"HEAD"})

    def test_missing(self):
        for path in list(self.answers):
            with self.subTest(path):
                was = self.answers.pop(path)
                self.assertEqual({k for _, k, _ in self.look()}, {"Wrong"})
                self.answers[path] = was

    def test_no_answer_is_not_missing(self):
        for status in (403, 429, 500, 503):
            with self.subTest(status):
                for path in ("/files/" + LATEST, "/app/more/", "/app/coverage/checks.json"):
                    was, self.answers[path] = self.answers[path], (status, {}, "")
                    self.assertEqual([k for _, k, _ in self.look()], ["NoAnswer"])
                    self.answers[path] = was

    def test_nobody_there(self):
        self.server.shutdown()
        self.server.server_close()
        self.assertEqual({k for _, k, _ in self.look()}, {"NoAnswer"})

    def test_it_shows_after_a_moment(self):
        path = "/files/" + NIGHTLY
        self.answers[path] = ([404, 503, 200], *self.answers[path][1:])
        self.assertEqual(self.look(), [])

    def test_something_else(self):
        for path, answer in (("/files/" + LATEST, (200, {"Content-Type": HTML, "Content-Length": 11_000_000}, "")),
                             ("/files/" + LATEST, (200, {"Content-Type": "application/octet-stream", "Content-Length": 11_000_000,
                                                         "Content-Disposition": "attachment; filename=other.zip"}, "")),
                             ("/files/" + LATEST, (200, {**self.answers["/files/" + LATEST][1], "Content-Length": 9}, "")),
                             ("/files/" + LATEST + ".sha256", (200, {}, "0" * 64 + f"  {NIGHTLY}\n")),
                             ("/app/guide/", (200, {"Content-Type": HTML}, "Site not found")),
                             ("/app/coverage/coverage.json", (200, {"Content-Type": "application/json"}, "[]")),
                             ("/app/robots.txt", (200, {"Content-Type": "text/plain"}, "")),
                             ("/app/sitemap.xml", (200, {"Content-Type": "application/xml"}, "<loc>https://example.com/</loc>"))):
            with self.subTest(path=path, answer=answer):
                was, self.answers[path] = self.answers[path], answer
                self.assertIn("Wrong", {k for _, k, _ in self.look()})
                self.answers[path] = was


if __name__ == "__main__":
    unittest.main()
