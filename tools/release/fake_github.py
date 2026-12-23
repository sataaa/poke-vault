"""A small GitHub on 127.0.0.1 for the tests of the scripts: releases, their files and tags, and the
reports that runs left, kept in memory. `fail` makes chosen requests fail, before or after they took effect."""
import hashlib
import http.server
import json
import re
import threading
import urllib.parse

import github

REPO = "owner/app"


class FakeGitHub:
    def __init__(self):
        self.releases, self.tags, self.tag_objects, self.blobs = {}, {}, {}, {}
        self.artifacts, self.runs = [], {}
        self.ahead = {}  # (base, head) -> the status of a compare
        self.latest, self.calls, self.fail, self.fail_at, self.next_id = None, [], [], None, 1
        fake = self

        class Handler(http.server.BaseHTTPRequestHandler):
            def log_message(self, *a):
                pass

            def handle_any(self):
                body = self.rfile.read(int(self.headers.get("Content-Length") or 0))
                url = urllib.parse.urlparse(self.path)
                status, answer = fake.answer(self.command, url.path, urllib.parse.parse_qs(url.query), body,
                                             self.headers.get("Authorization"))
                self.send_response(status)
                if status == 302:
                    self.send_header("Location", answer)
                    answer = b""
                data = answer if isinstance(answer, bytes) else json.dumps(answer).encode()
                if status == 204:
                    data = b""
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                if self.command != "HEAD":
                    self.wfile.write(data)

            do_GET = do_POST = do_PATCH = do_DELETE = do_HEAD = handle_any

        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.url = f"http://127.0.0.1:{self.server.server_port}"
        threading.Thread(target=self.server.serve_forever, args=(0.02,), daemon=True).start()

    def client(self, tries=2):
        return github.GitHub(REPO, "test-token", self.url, tries=tries, pause=0)

    def close(self):
        self.server.shutdown()
        self.server.server_close()

    def id(self):
        self.next_id += 1
        return self.next_id

    def add_release(self, tag, files=(), **more):
        r = {"id": self.id(), "tag_name": tag, "name": tag, "body": "", "draft": False, "prerelease": False, "assets": [], **more}
        r["upload_url"] = f"{self.url}/upload/{r['id']}{{?name,label}}"
        self.releases[r["id"]] = r
        for name, data in dict(files).items():
            self.add_asset(r, name, data)
        return r

    def add_asset(self, release, name, data):
        if any(a["name"] == name for a in release["assets"]):
            return None
        a = {"id": self.id(), "name": name, "state": "uploaded", "size": len(data),
             "digest": "sha256:" + hashlib.sha256(data).hexdigest()}
        self.blobs[a["id"]] = data
        release["assets"].append(a)
        self.address(release)
        return a

    def address(self, release):
        for a in release["assets"]:
            a["browser_download_url"] = f"{self.url}/download/{release['tag_name']}/{a['name']}"

    def by_tag(self, tag):
        return next((r for r in self.releases.values() if r["tag_name"] == tag and not r["draft"]), None)

    def files(self, tag):
        return {a["name"]: self.blobs[a["id"]] for a in self.by_tag(tag)["assets"]}

    def failing(self, method, pattern, status=500, times=1, after=False):
        """The next `times` such requests answer `status`; with `after` they still take effect."""
        self.fail.append([method, pattern, status, times, after])

    def fail_write(self, n, after):
        """The nth write from here fails."""
        self.fail_at = len(self.writes()) + n + 1, after

    def writes(self):
        return [c for c in self.calls if c[0] != "GET"]

    def answer(self, method, path, query, body, token):
        self.calls.append((method, path))
        rule = next((f for f in self.fail if f[0] == method and f[3] and re.search(f[1], path)), None)
        if method != "GET" and self.fail_at and self.fail_at[0] == len(self.writes()):
            rule, self.fail_at = [method, "", 500, 1, self.fail_at[1]], None
        if rule:
            rule[3] -= 1
            if rule[4]:
                self.act(method, path, query, body, token)
            return rule[2], {"message": "made to fail"}
        return self.act(method, path, query, body, token)

    def act(self, method, path, query, body, token):
        gone = (404, {"message": "Not Found"})
        if m := re.fullmatch(r"/download/([^/]+)/([^/]+)", path):
            r = self.by_tag(m[1])
            a = next((a for a in r["assets"] if a["name"] == m[2]), None) if r else None
            return (302, f"{self.url}/blob/{a['id']}") if a else gone
        if m := re.fullmatch(r"/blob/(\d+)", path):
            return (400, {"message": "the token came along"}) if token else (200, self.blobs[int(m[1])])
        if token != "Bearer test-token":
            return 401, {"message": "Bad credentials"}
        if m := re.fullmatch(r"/upload/(\d+)", path):
            a = self.add_asset(self.releases[int(m[1])], query["name"][0], body)
            return (201, a) if a else (422, {"message": "already_exists"})
        prefix = f"/repos/{REPO}"
        if not path.startswith(prefix):
            return gone
        path, data = path[len(prefix):], json.loads(body) if body else {}
        if m := re.fullmatch(r"/releases/tags/([^/]+)", path):
            r = self.by_tag(m[1])
            return (200, r) if r else gone
        if path == "/releases/latest":
            return (200, self.releases[self.latest]) if self.latest else gone
        if m := re.fullmatch(r"/releases/assets/(\d+)", path):
            r, a = next(((r, a) for r in self.releases.values() for a in r["assets"] if a["id"] == int(m[1])), (None, None))
            if not a:
                return gone
            if method == "DELETE":
                r["assets"].remove(a)
                return 204, None
            if any(b["name"] == data["name"] and b is not a for b in r["assets"]):
                return 422, {"message": "already_exists"}
            a["name"] = data["name"]
            self.address(r)
            return 200, a
        if path == "/releases/generate-notes":
            return 200, {"name": data["tag_name"], "body": f"Changes since {data.get('previous_tag_name', 'the start')}"}
        if path == "/releases" and method == "POST":
            latest = data.pop("make_latest", "true")
            r = self.add_release(data.pop("tag_name"), **data)
            return self.published(r, latest, 201)
        if m := re.fullmatch(r"/releases/(\d+)", path):
            r = self.releases.get(int(m[1]))
            if not r:
                return gone
            if method == "DELETE":
                del self.releases[r["id"]]
                return 204, None
            if method == "PATCH":
                latest = data.pop("make_latest", "false")
                was_draft = r["draft"]
                r.update(data)
                self.address(r)
                return self.published(r, latest if was_draft else "false", 200)
            return 200, r
        if path == "/tags":
            page, n = int(query.get("page", ["1"])[0]), int(query.get("per_page", ["30"])[0])
            return 200, [{"name": t} for t in list(self.tags)[(page - 1) * n:page * n]]
        if m := re.fullmatch(r"/git/ref/tags/([^/]+)", path):
            return (200, {"ref": f"refs/tags/{m[1]}", "object": self.tag_object(self.tags[m[1]])}) if m[1] in self.tags else gone
        if m := re.fullmatch(r"/git/tags/(\w+)", path):
            return (200, {"object": self.tag_object(self.tag_objects[m[1]])}) if m[1] in self.tag_objects else gone
        if path == "/git/refs" and method == "POST":
            self.tags[data["ref"].removeprefix("refs/tags/")] = data["sha"]
            return 201, {}
        if m := re.fullmatch(r"/git/refs/tags/([^/]+)", path):
            self.tags[m[1]] = data["sha"]
            return 200, {}
        if path == "/actions/artifacts":
            page, n = int(query["page"][0]), int(query["per_page"][0])
            named = [a for a in self.artifacts if a["name"] == query["name"][0]]
            return 200, {"total_count": len(named), "artifacts": named[(page - 1) * n:page * n]}
        if m := re.fullmatch(r"/actions/artifacts/(\d+)/zip", path):
            return (302, f"{self.url}/blob/{m[1]}") if int(m[1]) in self.blobs else (410, {"message": "expired"})
        if m := re.fullmatch(r"/actions/runs/(\d+)", path):
            return 200, self.runs[int(m[1])]
        if m := re.fullmatch(r"/compare/(\w+)\.\.\.(\w+)", path):
            return 200, {"status": self.ahead.get((m[1], m[2]), "ahead")}
        return gone

    def tag_object(self, sha):
        return {"sha": sha, "type": "tag" if sha in self.tag_objects else "commit"}

    def published(self, release, latest, status):
        if not release["draft"]:
            self.tags.setdefault(release["tag_name"], release.get("target_commitish"))
            if latest == "true" and not release["prerelease"]:
                self.latest = release["id"]
        return status, release
