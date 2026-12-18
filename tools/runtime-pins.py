#!/usr/bin/env python3
"""Writes protocol/runtime.json: the RetroArch, core and Dolphin files that setup downloads, pinned by SHA-256.

    tools/runtime-pins.py --set-version N \
        --retroarch RetroArch.7z RETROARCH_TREE \
        --cores RetroArch_cores.7z CORES_TREE \
        --dolphin dolphin-VERSION-x64.7z DOLPHIN_TREE > protocol/runtime.json

Each archive must be the official file named by BASE / DOLPHIN_BASE below. Each tree is that archive
unpacked (for example with Windows' tar.exe -xf), so the files inside can be hashed: every .exe and
.dll of RetroArch and of Dolphin, and the cores in CORES. A cores tree needs only the files in CORES.
Nothing is downloaded here.
"""
import argparse
import hashlib
import json
import os
import sys

VERSION = "1.22.2"
BASE = f"https://buildbot.libretro.com/stable/{VERSION}/windows/x86_64/"
ROOT = "RetroArch-Win64"
CORES = {
    "gambatte": "cores/gambatte_libretro.dll",
    "mupen64plus_next": "cores/mupen64plus_next_libretro.dll",
    "mgba": "cores/mgba_libretro.dll",
    "gpsp": "cores/gpsp_libretro.dll",
    "pokemini": "cores/pokemini_libretro.dll",
    "melondsds": "cores/melondsds_libretro.dll",
}
DOLPHIN_VERSION = "2609b"
DOLPHIN_BASE = f"https://dl.dolphin-emu.org/releases/{DOLPHIN_VERSION}/"
DOLPHIN_ARCHIVE = f"dolphin-{DOLPHIN_VERSION}-x64.7z"
DOLPHIN_ROOT = "Dolphin-x64"
DOLPHIN_DEST = "dolphin"
CREDITS = [
    {"name": f"RetroArch {VERSION}", "licence": "GPL-3.0", "source": f"https://github.com/libretro/RetroArch/tree/v{VERSION}"},
    {"name": "Gambatte", "licence": "GPL-2.0", "source": "https://github.com/libretro/gambatte-libretro/tree/6924c76"},
    {"name": "Mupen64Plus-Next", "licence": "GPL-2.0", "source": "https://github.com/libretro/mupen64plus-libretro-nx/tree/680e033"},
    {"name": "mGBA", "licence": "MPL-2.0", "source": "https://github.com/libretro/mgba/tree/c758314"},
    {"name": "gpSP", "licence": "GPL-2.0", "source": "https://github.com/libretro/gpsp/tree/74db5e5"},
    {"name": "PokeMini", "licence": "GPL-3.0", "source": "https://github.com/libretro/PokeMini"},
    {"name": "melonDS DS", "licence": "GPL-3.0", "source": "https://github.com/JesseTG/melonds-ds"},
    {"name": f"Dolphin {DOLPHIN_VERSION}", "licence": "GPL-2.0-or-later",
     "source": f"https://github.com/dolphin-emu/dolphin/tree/{DOLPHIN_VERSION}"},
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


def programs_in(top, name):
    """Every .exe and .dll under top, shallow first, then by name without case."""
    found = []
    for d, _, names in os.walk(top):
        for n in names:
            if n.lower().endswith((".exe", ".dll")):
                found.append(os.path.relpath(os.path.join(d, n), top).replace(os.sep, "/"))
    found.sort(key=lambda p: (p.count("/"), p.lower()))
    if name not in found:
        sys.exit(f"no {name} in {top}")
    return found


def archive(name, path, tree, unpack, files, base=BASE, root=ROOT, dest=None):
    """One archive entry. With dest the files unpack into that folder of the runtime, and
    their pinned names start with it."""
    top = os.path.join(tree, root)
    if not os.path.isdir(top):
        sys.exit(f"{tree} has no {root} folder")
    entry = {
        "name": name,
        "url": base + name,
        "size": os.path.getsize(path),
        "sha256": sha256(path),
        "root": root,
    }
    if dest:
        entry["dest"] = dest
    entry["unpack"] = unpack
    if unpack == "all":
        size, count = tree_stats(top)
    else:
        size, count = sum(os.path.getsize(os.path.join(top, f)) for f in files), len(files)
    entry["unpackedSize"] = size
    entry["unpackedFiles"] = count
    prefix = dest + "/" if dest else ""
    entry["files"] = {prefix + f: sha256(os.path.join(top, f)) for f in files}
    return entry


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--set-version", type=int, required=True)
    ap.add_argument("--retroarch", nargs=2, required=True, metavar=("ARCHIVE", "TREE"))
    ap.add_argument("--cores", nargs=2, required=True, metavar=("ARCHIVE", "TREE"))
    ap.add_argument("--dolphin", nargs=2, required=True, metavar=("ARCHIVE", "TREE"))
    a = ap.parse_args()
    if os.path.basename(a.dolphin[0]) != DOLPHIN_ARCHIVE:
        sys.exit(f"the Dolphin archive must be {DOLPHIN_ARCHIVE}")

    programs = programs_in(os.path.join(a.retroarch[1], ROOT), "retroarch.exe")
    dolphin = programs_in(os.path.join(a.dolphin[1], DOLPHIN_ROOT), "Dolphin.exe")
    if "DolphinTool.exe" not in dolphin:
        sys.exit("no DolphinTool.exe in the Dolphin tree")

    pins = {
        "setVersion": a.set_version,
        "name": f"RetroArch {VERSION}",
        "version": VERSION,
        "executable": "retroarch.exe",
        "cores": dict(CORES),
        "dolphin": {
            "version": DOLPHIN_VERSION,
            "executable": f"{DOLPHIN_DEST}/Dolphin.exe",
            "tool": f"{DOLPHIN_DEST}/DolphinTool.exe",
        },
        "archives": [
            archive("RetroArch.7z", a.retroarch[0], a.retroarch[1], "all", programs),
            archive("RetroArch_cores.7z", a.cores[0], a.cores[1], "listed", list(CORES.values())),
            archive(DOLPHIN_ARCHIVE, a.dolphin[0], a.dolphin[1], "all", dolphin,
                    base=DOLPHIN_BASE, root=DOLPHIN_ROOT, dest=DOLPHIN_DEST),
        ],
        "credits": CREDITS,
    }
    json.dump(pins, sys.stdout, indent=2, ensure_ascii=False)
    sys.stdout.write("\n")


if __name__ == "__main__":
    main()
