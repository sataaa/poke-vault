#!/usr/bin/env python3
"""A version release: vX.Y.Z or a pre-release such as vX.Y.Z-beta.N.

    version.py check TAG COMMIT                fails unless TAG can be released from COMMIT
    version.py publish TAG COMMIT ZIP          checks again, then publishes ZIP as TAG's release;
                                               the build.json beside it must name COMMIT

A release holds the zip and its .sha256 under the versioned name and under the fixed name of
releases/latest/download/. It is made as a draft, so a failure on the way leaves nothing public.
It becomes Latest unless a newer version is Latest already. A beta does so only until there is a full
version: then it is a pre-release, and Latest stays. A release that exists is never changed and a tag
is never moved.

Environment: GITHUB_REPOSITORY, GH_TOKEN.
"""
import re
import sys
import time

from github import ApiError, GitHub, quoted
from package import built, sha256

FIXED = "PokeVault-windows-x64.zip"
NUMBER = r"(?:0|[1-9][0-9]*)"
PART = rf"(?:{NUMBER}|[0-9]*[A-Za-z-][0-9A-Za-z-]*)"
VERSION = re.compile(rf"v({NUMBER})\.({NUMBER})\.({NUMBER})(?:-({PART}(?:\.{PART})*))?")


class Refused(Exception):
    pass


def order(tag):
    """What versions sort by (beta.9 < beta.10 < rc.1 < the version itself), or None for another name."""
    m = VERSION.fullmatch(tag)
    if not m:
        return None
    parts = [(0, int(p), "") if p.isdigit() else (1, 0, p) for p in (m[4] or "").split(".") if p]
    return tuple(int(n) for n in m.group(1, 2, 3)), not parts, parts


def commit_of(gh, tag):
    """The commit a tag names, through an annotated tag too; None when there is no such tag."""
    ref = gh.find(f"/git/ref/tags/{quoted(tag)}")
    if ref is None:
        return None
    to = ref["object"]
    while to["type"] == "tag":
        to = gh.get(f"/git/tags/{to['sha']}")["object"]
    if to["type"] != "commit":
        raise Refused(f"the tag {tag} does not name a commit")
    return to["sha"]


def check(gh, tag, commit):
    if order(tag) is None:
        raise Refused(f"not a version tag: {tag} (vX.Y.Z or vX.Y.Z-beta.N)")
    at = commit_of(gh, tag)
    if at not in (None, commit):
        raise Refused(f"the tag {tag} exists at {at}, but this run built {commit}")
    if gh.find(f"/releases/tags/{quoted(tag)}") is not None:
        raise Refused(f"{tag} is released already; a new version needs a new tag")


def previous(gh, tag):
    """The newest version tag before this one: the notes list the changes since then."""
    names, page = [], 1
    while found := gh.get(f"/tags?per_page=100&page={page}"):
        names += [t["name"] for t in found]
        page += 1
    return max((n for n in names if order(n) and order(n) < order(tag)), key=order, default=None)


def full(tag):
    """vX.Y.Z, no beta or the like."""
    return order(tag)[1]


def place(gh, tag):
    """(whether the tag's release becomes Latest, whether it is marked as a pre-release)"""
    latest = gh.find("/releases/latest")
    if latest is None:
        return True, False
    if order(latest["tag_name"]) is None:
        raise Refused(f"the Latest release is {latest['tag_name']}, which is no version to compare {tag} with")
    if full(latest["tag_name"]) and not full(tag):
        return False, True
    return order(latest["tag_name"]) < order(tag), False


def publish(gh, tag, commit, zip_path):
    check(gh, tag, commit)
    data = built(zip_path, commit)
    zip_hash = sha256(data)
    files = {}
    for name in (f"PokeVault-{tag}-windows-x64.zip", FIXED):
        files[name] = data
        files[name + ".sha256"] = f"{zip_hash}  {name}\n".encode()
    before = previous(gh, tag)
    notes = gh.send("POST", "/releases/generate-notes",
                    {"tag_name": tag, "target_commitish": commit, **({"previous_tag_name": before} if before else {})})
    draft = gh.send("POST", "/releases", {"tag_name": tag, "target_commitish": commit, "name": f"Poke Vault {tag}",
                                          "body": notes["body"], "draft": True})
    try:
        for name, content in files.items():
            asset = gh.send_file(draft, name, content)
            if asset["state"] != "uploaded" or asset.get("digest") != f"sha256:{sha256(content)}":
                raise ApiError(f"{name} did not arrive whole")
        check(gh, tag, commit)  # nothing may have changed meanwhile
        latest, prerelease = place(gh, tag)
    except (ApiError, Refused):
        try:
            gh.send("DELETE", f"/releases/{draft['id']}")
        except ApiError as e:
            print(f"::warning::the draft of {tag} is still there: {e}")
        raise
    # An answer that got lost is settled by what is public below.
    lost = None
    try:
        gh.send("PATCH", f"/releases/{draft['id']}", {"draft": False, "prerelease": prerelease,
                                                          "make_latest": "true" if latest else "false"})
    except ApiError as e:
        lost = e
    for left in reversed(range(gh.tries)):  # a new release takes a moment to show everywhere
        try:
            check_public(gh, tag, commit, files, latest)
            return latest
        except ApiError as e:
            if not left:
                raise lost or e
            time.sleep(gh.pause)


def check_public(gh, tag, commit, files, latest):
    release = gh.get(f"/releases/tags/{quoted(tag)}")
    if commit_of(gh, tag) != commit:
        raise ApiError(f"the tag {tag} is not at {commit}")
    if latest and gh.get("/releases/latest")["tag_name"] != tag:
        raise ApiError(f"{tag} is not the Latest release")
    urls = {a["name"]: a["browser_download_url"] for a in release["assets"]}
    for name, content in files.items():
        if name not in urls or gh.download(urls[name]) != content:
            raise ApiError(f"{name} of {tag} is not public as it was built")


def main(argv):
    if (argv[:1], len(argv)) not in ((["check"], 3), (["publish"], 4)):
        raise SystemExit(__doc__)
    if not re.fullmatch(r"[0-9a-f]{40}", argv[2]):
        raise SystemExit(f"not a full commit hash: {argv[2]}")
    gh = GitHub.from_env()
    try:
        if argv[0] == "check":
            check(gh, argv[1], argv[2])
            print(f"{argv[1]} can be released from {argv[2]}")
        elif publish(gh, *argv[1:]):
            print(f"{argv[1]} is published and Latest")
        else:
            print(f"::notice::{argv[1]} is published; Latest stays where it is")
    except (ApiError, Refused) as e:
        raise SystemExit(f"::error::{e}")


if __name__ == "__main__":
    main(sys.argv[1:])
