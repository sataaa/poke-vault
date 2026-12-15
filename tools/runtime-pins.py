#!/usr/bin/env python3
"""Writes protocol/runtime.json: the RetroArch and core files that setup downloads, pinned by SHA-256.

    tools/runtime-pins.py --set-version N \
        --retroarch RetroArch.7z RETROARCH_TREE \
        --cores RetroArch_cores.7z CORES_TREE > protocol/runtime.json

Each archive must be the official file named in URLS below. Each tree is that archive unpacked
(for example with Windows' tar.exe -xf), so the files inside can be hashed: every .exe and .dll
of RetroArch, and the cores in CORES. Nothing is downloaded here.
"""
import argparse
import hashlib
import json
import os
import sys

VERSION = "1.22.2"
BASE = f"https://buildbot.libretro.com/stable/{VERSION}/windows/x86_64/"
ROOT = "RetroArch-Win64"
CORES = ["cores/gambatte_libretro.dll", "cores/mupen64plus_next_libretro.dll", "cores/mgba_libretro.dll"]
CREDITS = [
    {"name": f"RetroArch {VERSION}", "licence": "GPL-3.0", "source": f"https://github.com/libretro/RetroArch/tree/v{VERSION}"},
    {"name": "Gambatte", "licence": "GPL-2.0", "source": "https://github.com/libretro/gambatte-libretro/tree/6924c76"},
    {"name": "Mupen64Plus-Next", "licence": "GPL-2.0", "source": "https://github.com/libretro/mupen64plus-libretro-nx/tree/680e033"},
    {"name": "mGBA", "licence": "MPL-2.0", "source": "https://github.com/libretro/mgba/tree/c758314"},
]


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def tree_stats(root):
    size = count = 0
    for d, _, names in os.walk(root):
        for n in names:
            size += os.path.getsize(os.path.join(d, n))
            count += 1
    return size, count


def archive(name, path, tree, unpack, files):
    top = os.path.join(tree, ROOT)
    if not os.path.isdir(top):
        sys.exit(f"{tree} has no {ROOT} folder")
    entry = {
        "name": name,
        "url": BASE + name,
        "size": os.path.getsize(path),
        "sha256": sha256(path),
        "root": ROOT,
        "unpack": unpack,
    }
    if unpack == "all":
        size, count = tree_stats(top)
    else:
        size, count = sum(os.path.getsize(os.path.join(top, f)) for f in files), len(files)
    entry["unpackedSize"] = size
    entry["unpackedFiles"] = count
    entry["files"] = {f: sha256(os.path.join(top, f)) for f in files}
    return entry


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--set-version", type=int, required=True)
    ap.add_argument("--retroarch", nargs=2, required=True, metavar=("ARCHIVE", "TREE"))
    ap.add_argument("--cores", nargs=2, required=True, metavar=("ARCHIVE", "TREE"))
    a = ap.parse_args()

    top = os.path.join(a.retroarch[1], ROOT)
    programs = []
    for d, _, names in os.walk(top):
        for n in names:
            if n.lower().endswith((".exe", ".dll")):
                programs.append(os.path.relpath(os.path.join(d, n), top).replace(os.sep, "/"))
    programs.sort(key=lambda p: (p.count("/"), p.lower()))
    if "retroarch.exe" not in programs:
        sys.exit("no retroarch.exe in the RetroArch tree")

    pins = {
        "setVersion": a.set_version,
        "name": f"RetroArch {VERSION}",
        "version": VERSION,
        "executable": "retroarch.exe",
        "cores": {"gambatte": CORES[0], "mupen64plus_next": CORES[1], "mgba": CORES[2]},
        "archives": [
            archive("RetroArch.7z", a.retroarch[0], a.retroarch[1], "all", programs),
            archive("RetroArch_cores.7z", a.cores[0], a.cores[1], "listed", CORES),
        ],
        "credits": CREDITS,
    }
    json.dump(pins, sys.stdout, indent=2, ensure_ascii=False)
    sys.stdout.write("\n")


if __name__ == "__main__":
    main()
