#!/usr/bin/env python3
"""The sources of the app, its tests and its tools, from sources.txt beside this file.

    sources.py                    checks the list against the repository
    sources.py KIND...            prints the files of these kinds, one a line, after the same check

Stops with a message when a file is listed twice or is not there, or when a source of the repository
is not in the list. gen_project.py (Windows) and tools/coverage/coverage.sh (Linux) read it.
"""
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
KINDS = ("portable", "windows", "ui", "tests", "helper", "link-check", "firewall-check", "own-build", "vendored-c")
# Where every source must be in the list.
LOOKED_AT = (("host", "*.cpp"), ("tools", "*.cpp"), ("third_party/lzma-sdk/C", "*.c"))


def load(repo=HERE.parents[1], listing=None):
    """{kind: [paths from the repository's root, sorted]}"""
    listing = listing or repo / "tools" / "host-build" / "sources.txt"
    kinds, seen, wrong = {k: [] for k in KINDS}, set(), []
    for number, line in enumerate(listing.read_text(encoding="utf-8").splitlines(), 1):
        words = line.split("#")[0].split()
        if not words:
            continue
        if len(words) != 2 or words[0] not in kinds:
            wrong.append(f"line {number} is not a kind ({', '.join(KINDS)}) and a file: {line}")
            continue
        kind, path = words
        if path in seen:
            wrong.append(f"{path} is listed twice")
        elif not (repo / path).is_file():
            wrong.append(f"{path} is listed but not in the repository")
        else:
            kinds[kind].append(path)
        seen.add(path)
    for folder, pattern in LOOKED_AT:
        for f in sorted((repo / folder).rglob(pattern)):
            path = f.relative_to(repo).as_posix()
            if path not in seen:
                wrong.append(f"{path} is not listed: add a line with its kind")
    if wrong:
        sys.exit("\n".join(f"{listing.name}: {w}" for w in wrong))
    return {k: sorted(v) for k, v in kinds.items()}


if __name__ == "__main__":
    asked = sys.argv[1:]
    if [k for k in asked if k not in KINDS]:
        sys.exit(__doc__)
    found = load()
    print("\n".join(p for k in asked for p in found[k]) if asked else f"sources.txt: {sum(map(len, found.values()))} files, all there")
