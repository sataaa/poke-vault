"""The few GitHub calls the release scripts make, over the REST API. Python's standard library only.

An answer of 404 is the only one that means "not there": everything else that goes wrong raises
ApiError, so an outage is never taken for a release, a tag or a report that does not exist.
"""
import http.client
import json
import os
import re
import time
import urllib.error
import urllib.parse
import urllib.request


class ApiError(Exception):
    def __init__(self, text, status=None):
        super().__init__(text)
        self.status = status


def quoted(name):
    return urllib.parse.quote(name, safe="")


class GitHub:
    def __init__(self, repo, token="", api="https://api.github.com", tries=4, pause=5):
        self.repo, self.token, self.tries, self.pause = repo, token, tries, pause
        self.api = api.rstrip("/")

    @classmethod
    def from_env(cls):
        """GITHUB_REPOSITORY, GH_TOKEN and GITHUB_API_URL, as a workflow has them."""
        repo = os.environ.get("GITHUB_REPOSITORY", "")
        if not re.fullmatch(r"[\w.-]+/[\w.-]+", repo):
            raise SystemExit("set GITHUB_REPOSITORY to owner/name")
        return cls(repo, os.environ.get("GH_TOKEN", ""), os.environ.get("GITHUB_API_URL") or "https://api.github.com")

    def request(self, method, url, data=None, kind="application/json", signed=True):
        """The answer's bytes. Reads are tried again after an outage; a write is sent once."""
        if url.startswith("/"):
            url = f"{self.api}/repos/{self.repo}{url}"
        req = urllib.request.Request(url, data=data, method=method, headers={"User-Agent": "release-scripts"})
        if signed:
            req.add_header("Accept", "application/vnd.github+json")
            if self.token:  # not passed on to the storage server a download leads to
                req.add_unredirected_header("Authorization", f"Bearer {self.token}")
        if data is not None:
            req.add_header("Content-Type", kind)
        for left in reversed(range(self.tries if method == "GET" else 1)):
            try:
                with urllib.request.urlopen(req, timeout=60) as r:
                    return r.read()
            except urllib.error.HTTPError as e:
                text, status = f"{method} {url}: HTTP {e.code}", e.code
                again = e.code == 429 or e.code >= 500
            except (OSError, http.client.HTTPException) as e:
                text, status, again = f"{method} {url}: {e}", None, True
            if not left or not again:
                raise ApiError(text, status)
            time.sleep(self.pause)

    def get(self, path):
        data = self.request("GET", path)
        try:
            return json.loads(data)
        except ValueError:
            raise ApiError(f"GET {path}: the answer is not JSON") from None

    def find(self, path):
        """get(), or None when GitHub says it is not there."""
        try:
            return self.get(path)
        except ApiError as e:
            if e.status == 404:
                return None
            raise

    def send(self, method, path, body=None):
        data = self.request(method, path, None if body is None else json.dumps(body).encode())
        return json.loads(data) if data else None

    def send_file(self, release, name, data):
        """Puts a file on a release; the answer is its asset."""
        url = release["upload_url"].split("{")[0] + "?name=" + quoted(name)
        return json.loads(self.request("POST", url, data, "application/octet-stream"))

    def download(self, url):
        """What anyone gets from a public address."""
        return self.request("GET", url, signed=False)
