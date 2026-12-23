#!/usr/bin/env python3
"""The rolling `snapshot` nightly pre-release.

    snapshot.py needed COMMIT          prints true when a nightly run has to build COMMIT, else false
    snapshot.py publish COMMIT ZIP     replaces the published nightly with ZIP, built from COMMIT

The new zip and its .sha256 go up beside the public ones (as NAME.next) and are read back. Then the
old two are renamed to NAME.previous and the new two take their names. GitHub has no way to swap
files in one step: for these four calls, a second or two, the public addresses may answer 404, but
never with the zip of one build and the SHA-256 of another. Last, the new files are read back from
the public addresses, the tag moves, the notes are written and the previous files go.

When a step fails, the previous files get their names back, at once or, if the run was cut off, at
the start of the next. The notes end in a mark, a comment with the commit and the zip's SHA-256,
written only when all of it is public. Without it, or when the files are not the ones it names, the
nightly counts as not published and the next night builds again.

Environment: GITHUB_REPOSITORY, GH_TOKEN.
"""
import datetime
import hashlib
import pathlib
import re
import sys
import time

from github import ApiError, GitHub

TAG = "snapshot"
ZIP = "PokeVault-snapshot-windows-x64.zip"
SUM = ZIP + ".sha256"
NEXT, PREVIOUS = ".next", ".previous"
NOTES = """The nightly build of Poke Vault, from commit {commit:.12} on {date} (UTC). It is replaced by the next nightly build that has changes. For the newest version, see the Latest release.

Download {zip}, check it against {zip}.sha256 if you like, unpack it into a folder of its own and start PokeVault.exe. No ROMs or game content are included: you supply your own dumps.

<!-- published: commit {commit}, zip {hash} -->"""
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


def tag_commit(gh):
    ref = gh.find(f"/git/ref/tags/{TAG}")
    return ref and ref["object"]["sha"]


def move_tag(gh, commit):
    at = tag_commit(gh)
    if at is None:
        gh.send("POST", "/git/refs", {"ref": f"refs/tags/{TAG}", "sha": commit})
    elif at != commit:
        gh.send("PATCH", f"/git/refs/tags/{TAG}", {"sha": commit, "force": True})


def rename(gh, asset, name):
    gh.send("PATCH", f"/releases/assets/{asset['id']}", {"name": name})


def delete(gh, asset):
    gh.send("DELETE", f"/releases/assets/{asset['id']}")


def settle(gh, tag_before=None):
    """Clears up after a publication that stopped anywhere: the previous files get their names back,
    unless the new ones were marked as published. Doing it twice changes nothing more."""
    release = gh.get(f"/releases/tags/{TAG}")
    assets = {a["name"]: a for a in release["assets"]}  # half-uploaded ones too
    published = is_published(release)
    for name in (ZIP, SUM):
        if name + NEXT in assets:
            delete(gh, assets[name + NEXT])
        if name + PREVIOUS in assets:
            if not published:
                if name in assets:
                    delete(gh, assets[name])
                rename(gh, assets[name + PREVIOUS], name)
            else:
                delete(gh, assets[name + PREVIOUS])
    if not published:
        release = gh.get(f"/releases/tags/{TAG}")
        # Back to the commit of the files, when these are the marked ones again or the caller knows it.
        commit = mark_of(release)[0] if is_published(release) else tag_before
        if commit:
            move_tag(gh, commit)
    return release


def check_public(gh, files, suffix=""):
    """The files as anyone downloads them are the ones just built."""
    for left in reversed(range(gh.tries)):  # a new name takes a moment to show everywhere
        urls = {n: a["browser_download_url"] for n, a in assets_of(gh.get(f"/releases/tags/{TAG}")).items()}
        try:
            for name, content in files.items():
                if name + suffix not in urls or gh.download(urls[name + suffix]) != content:
                    raise ApiError(f"{name + suffix} is not public as it was built")
            return
        except ApiError:
            if not left:
                raise
            time.sleep(gh.pause)


def replace(gh, release, commit, files, date):
    for name, content in files.items():
        gh.send_file(release, name + NEXT, content)
    check_public(gh, files, NEXT)
    old, new = assets_of(release), assets_of(gh.get(f"/releases/tags/{TAG}"))
    for name in files:
        if name in old:
            rename(gh, old[name], name + PREVIOUS)
    for name in files:
        rename(gh, new[name + NEXT], name)
    check_public(gh, files)
    move_tag(gh, commit)
    gh.send("PATCH", f"/releases/{release['id']}", {
        "name": f"Poke Vault nightly ({date})", "prerelease": True, "make_latest": "false",
        "body": NOTES.format(commit=commit, date=date, zip=ZIP, hash=sha256(files[ZIP]))})


def publish(gh, commit, zip_path, date, tries=3):
    """False when a newer commit's nightly is published already (an old run started again)."""
    data = pathlib.Path(zip_path).read_bytes()
    files = {ZIP: data, SUM: sum_file(sha256(data))}
    if gh.find(f"/releases/tags/{TAG}") is None:
        move_tag(gh, commit)
        gh.send("POST", "/releases", {"tag_name": TAG, "name": "Poke Vault nightly", "prerelease": True, "make_latest": "false",
                                      "body": "The first nightly build is on its way."})
    release = settle(gh)
    before = tag_commit(gh)
    if is_published(release):
        order = gh.find(f"/compare/{mark_of(release)[0]}...{commit}")  # None: that commit is gone
        if order and order["status"] == "behind":
            return False
    try:
        replace(gh, release, commit, files, date)
    except Exception:
        for left in reversed(range(tries)):
            try:
                if is_published(settle(gh, before)) and mark_of(gh.get(f"/releases/tags/{TAG}"))[1] == sha256(data):
                    return True  # only the answer to the last step was lost
                break
            except ApiError as e:
                if not left:
                    print(f"::error::the previous nightly is not back yet, the next run restores it: {e}")
        raise
    try:
        settle(gh)
    except ApiError as e:
        print(f"::warning::the nightly is published; the previous files go with the next one: {e}")
    return True


def main(argv):
    if len(argv) < 2 or (argv[0], len(argv)) not in (("needed", 2), ("publish", 3)):
        raise SystemExit(__doc__)
    if not re.fullmatch(r"[0-9a-f]{40}", argv[1]):
        raise SystemExit(f"not a full commit hash: {argv[1]}")
    gh = GitHub.from_env()
    try:
        if argv[0] == "needed":
            print("true" if needed(gh, argv[1]) else "false")
        elif publish(gh, argv[1], argv[2], f"{datetime.datetime.now(datetime.timezone.utc):%Y-%m-%d}"):
            print(f"published: {ZIP} of {argv[1]}")
        else:
            print(f"::notice::the published nightly is newer than {argv[1]}: nothing replaced")
    except ApiError as e:
        raise SystemExit(f"::error::{e}")


if __name__ == "__main__":
    main(sys.argv[1:])
