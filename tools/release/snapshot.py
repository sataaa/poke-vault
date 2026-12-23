#!/usr/bin/env python3
"""The rolling `snapshot` nightly pre-release.

    snapshot.py needed COMMIT          prints true when a nightly run has to build COMMIT, else false
    snapshot.py mark COMMIT ZIP        checks the published files against ZIP, then marks them as COMMIT's

The mark is a comment at the end of the release's notes, written only after both files were
downloaded again from their public addresses. Without it, or when the files are not the ones it
names, the nightly counts as not published and the next night builds again.

Environment: GITHUB_REPOSITORY, GH_TOKEN.
"""
import hashlib
import pathlib
import re
import sys

from github import ApiError, GitHub

TAG = "snapshot"
ZIP = "PokeVault-snapshot-windows-x64.zip"
SUM = ZIP + ".sha256"
MARK = re.compile(r"\n*<!-- published: commit ([0-9a-f]{40}), zip ([0-9a-f]{64}) -->\s*$")


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def sum_file(zip_hash, name=ZIP):
    """The text of the .sha256 file, as sha256sum writes it."""
    return f"{zip_hash}  {name}\n".encode()


def mark_of(release):
    """(commit, SHA-256 of the zip) from the notes, or None."""
    m = MARK.search(release.get("body") or "")
    return m.groups() if m else None


def assets_of(release):
    return {a["name"]: a for a in release["assets"] if a["state"] == "uploaded"}


def is_published(release):
    """The notes carry a mark, and the two public files are the ones it was written for."""
    mark, assets = mark_of(release), assets_of(release)
    if not mark or ZIP not in assets or SUM not in assets:
        return False
    return (assets[ZIP].get("digest") == f"sha256:{mark[1]}"
            and assets[SUM].get("digest") == f"sha256:{sha256(sum_file(mark[1]))}")


def needed(gh, commit):
    release = gh.find(f"/releases/tags/{TAG}")
    return release is None or not is_published(release) or mark_of(release)[0] != commit


def check_public(gh, release, name, want):
    asset = assets_of(release).get(name)
    if not asset:
        raise ApiError(f"{name} is not on the release")
    got = sha256(gh.download(asset["browser_download_url"]))
    if got != want:
        raise ApiError(f"{name}: SHA-256 {got} is public, not {want}")


def mark(gh, commit, zip_path):
    zip_hash = sha256(pathlib.Path(zip_path).read_bytes())
    release = gh.get(f"/releases/tags/{TAG}")
    check_public(gh, release, ZIP, zip_hash)
    check_public(gh, release, SUM, sha256(sum_file(zip_hash)))
    notes = MARK.sub("", (release.get("body") or "").replace("\r\n", "\n")).rstrip()
    gh.send("PATCH", f"/releases/{release['id']}",
            {"body": f"{notes}\n\n<!-- published: commit {commit}, zip {zip_hash} -->"})


def main(argv):
    if len(argv) < 2 or (argv[0], len(argv)) not in (("needed", 2), ("mark", 3)):
        raise SystemExit(__doc__)
    if not re.fullmatch(r"[0-9a-f]{40}", argv[1]):
        raise SystemExit(f"not a full commit hash: {argv[1]}")
    gh = GitHub.from_env()
    try:
        if argv[0] == "needed":
            print("true" if needed(gh, argv[1]) else "false")
        else:
            mark(gh, argv[1], argv[2])
            print(f"published: {ZIP} of {argv[1]}")
    except ApiError as e:
        raise SystemExit(f"::error::{e}")


if __name__ == "__main__":
    main(sys.argv[1:])
