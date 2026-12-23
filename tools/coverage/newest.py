#!/usr/bin/env python3
"""Fetches the coverage report of the newest commit of main that has one, for the home page.

    newest.py OUT_DIR

Only reports that a Build run of this repository's main left count, only while GitHub keeps them,
and only when they say what they measured and that is the commit their run built. The newest is the
one furthest along main, so a run that ends late or is started again never brings an older one
back. Only the report's own files are taken from the zip, and nothing in it is run. Without a
report OUT_DIR is not made; when GitHub does not answer, it fails.

Environment: GITHUB_REPOSITORY, GH_TOKEN. Needs the whole history of main checked out.
"""
import io
import json
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

import report

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "release"))
from github import ApiError, GitHub  # noqa: E402

BUILD = ".github/workflows/build.yml"
OWN = re.compile(r"index\.html|(report|coverage|checks)\.json|files/[\w.-]+\.html")
MOST = 200_000_000  # bytes unpacked


def git(*args, ok=(0,)):
    end = subprocess.run(["git", *args], capture_output=True, text=True)
    if end.returncode not in ok:
        raise SystemExit(f"::error::git {' '.join(args)}: {end.stderr.strip()}")
    return end.stdout.strip() if end.returncode == 0 else None


def place(commit):
    """How far along main a commit is; None when it is not on it."""
    if git("merge-base", "--is-ancestor", commit, "HEAD", ok=(0, 1, 128)) is None:
        return None
    return int(git("rev-list", "--count", commit))


def candidates(gh):
    """The reports of main that can still be had, the newest commit's first."""
    found, page = [], 1
    while some := gh.get(f"/actions/artifacts?name=coverage&per_page=100&page={page}")["artifacts"]:
        for a in some:
            run = a["workflow_run"]
            if a["expired"] or run["head_branch"] != "main" or run["head_repository_id"] != run["repository_id"]:
                continue
            at = place(run["head_sha"])
            if at is not None:
                found.append((at, a["created_at"], a))
        page += 1
    return [a for _, _, a in sorted(found, key=lambda f: f[:2], reverse=True)]


def unpack(data, folder):
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        names = [i.filename for i in z.infolist() if not i.is_dir()]
        if not all(OWN.fullmatch(n) for n in names) or sum(i.file_size for i in z.infolist()) > MOST:
            raise ValueError("it holds other files than a report's")
        z.extractall(folder)
    if any("<script" in f.read_text(encoding="utf-8").lower() for f in pathlib.Path(folder).rglob("*.html")):
        raise ValueError("a page of it has a script")


def fetch(gh, out):
    """The commit whose report is in `out` now, or None."""
    for a in candidates(gh):
        run = gh.get(f"/actions/runs/{a['workflow_run']['id']}")
        why = None if run["path"] == BUILD else f"it comes from {run['path']}"
        if not why:
            with tempfile.TemporaryDirectory() as folder:
                try:
                    unpack(gh.request("GET", f"/actions/artifacts/{a['id']}/zip"), folder)
                    why = report.problem_with(pathlib.Path(folder))
                    if not why and json.loads((pathlib.Path(folder) / "report.json").read_text(encoding="utf-8"))["commit"] != run["head_sha"]:
                        why = "it measured another commit than its run built"
                except ApiError as e:
                    if e.status not in (404, 410):
                        raise
                    why = "GitHub no longer has it"
                except (zipfile.BadZipFile, ValueError, OSError) as e:
                    why = str(e)
                if not why:
                    shutil.copytree(folder, out)
                    return run["head_sha"]
        print(f"the report of run {run['id']} ({run['head_sha'][:12]}) is not taken: {why}")
    return None


def main(argv):
    if len(argv) != 1 or pathlib.Path(argv[0]).exists():
        raise SystemExit(__doc__ if len(argv) != 1 else f"{argv[0]} exists already")
    if git("rev-parse", "--is-shallow-repository") != "false":
        raise SystemExit("::error::this needs the whole history (fetch-depth: 0)")
    try:
        commit = fetch(GitHub.from_env(), pathlib.Path(argv[0]))
    except ApiError as e:
        raise SystemExit(f"::error::{e}")
    print(f"coverage report of {commit}" if commit else "::notice::no coverage report: the page and the badges say so")


if __name__ == "__main__":
    main(sys.argv[1:])
