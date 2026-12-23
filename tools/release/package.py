#!/usr/bin/env python3
"""Checks the zip that people download, unpacked in a folder of its own, and writes down what it is.

    package.py ZIP COMMIT --vc-version FILE    prints the problems and fails, or writes build.json beside ZIP

It must hold the files of tools/host-build/app-files.txt and nothing else, so no profile, save, ROM
or game runtime can slip in; the programs must be 64-bit and linked with the pinned toolset; the
files that come from the repository or a pinned download must be exactly those; and the Visual C++
runtime must match its own manifest. build.json has the commit, the zip's size and SHA-256, those
of every file in it, and what built it (runner image, toolset, Visual C++ runtime). Publishing
goes by it: another zip or another commit is refused.
"""
import argparse
import hashlib
import json
import os
import pathlib
import re
import struct
import tempfile
import zipfile
import zlib

REPO = pathlib.Path(__file__).resolve().parents[2]
SAME = {"games.json": "protocol/games.json", "runtime.json": "protocol/runtime.json",
        "themes/pokeball/theme.json": "host/themes/pokeball/theme.json",
        "themes/ultraball/theme.json": "host/themes/ultraball/theme.json",
        "LICENSE.txt": "LICENSE",
        "THIRD-PARTY-NOTICES.txt": "tools/host-build/THIRD-PARTY-NOTICES.txt"}
PINNED = {"assets/fonts/KosugiMaru-Regular.ttf": "KOSUGI_MARU_SHA256",
          "assets/fonts/LICENSE-KosugiMaru.txt": "KOSUGI_MARU_LICENSE_SHA256"}


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def expected_files():
    return set((REPO / "tools/host-build/app-files.txt").read_text(encoding="utf-8").split("\n")) - {""}


def pins():
    text = (REPO / "tools/host-build/pins.env").read_text(encoding="utf-8")
    return dict(re.findall(r"^(\w+)=(\S+)$", text, re.M))


def linked_with(data):
    """The linker version of a 64-bit Windows program ("14.44"), or None."""
    try:
        at = struct.unpack_from("<I", data, 60)[0]
        machine, magic = struct.unpack_from("<H", data, at + 4)[0], struct.unpack_from("<H", data, at + 24)[0]
        if data[:2] == b"MZ" and data[at:at + 4] == b"PE\0\0" and (machine, magic) == (0x8664, 0x20B):
            return f"{data[at + 26]}.{data[at + 27]}"
    except (struct.error, IndexError):
        pass
    return None


def look_at(zip_path):
    """(the files' contents by name, the problems)"""
    with tempfile.TemporaryDirectory() as folder:
        try:
            with zipfile.ZipFile(zip_path) as z:
                names = [i.orig_filename for i in z.infolist() if not i.is_dir()]
                odd = [n for n in names if re.search(r"\\|:|^/|(^|/)\.\.(/|$)", n)]
                if odd or len({n.lower() for n in names}) != len(names):
                    return {}, [f"names that do not unpack everywhere: {odd or 'one twice'}"]
                z.extractall(folder)  # checks each file's CRC
        except (zipfile.BadZipFile, OSError, EOFError, NotImplementedError, RuntimeError, ValueError, zlib.error) as e:
            return {}, [f"does not unpack: {e}"]
        root = pathlib.Path(folder)
        files = {f.relative_to(root).as_posix(): f.read_bytes() for f in root.rglob("*") if f.is_file()}
    want, pin = expected_files(), pins()
    out = [f"{n} is missing" for n in sorted(want - set(files))]
    out += [f"{n} does not belong there" for n in sorted(set(files) - want)]
    for n, d in files.items():
        if not d:
            out.append(f"{n} is empty")
        if n.endswith((".exe", ".dll")) and not linked_with(d):
            out.append(f"{n} is not a 64-bit Windows program")
        elif n.endswith(".exe") and linked_with(d) != pin["MSVC_VCVARS_VER"]:
            out.append(f"{n} is linked with {linked_with(d)}, not {pin['MSVC_VCVARS_VER']}")
        if n in SAME and d != (REPO / SAME[n]).read_bytes():
            out.append(f"{n} is not the repository's {SAME[n]}")
        if n in PINNED and sha256(d) != pin[PINNED[n]]:
            out.append(f"{n} is not the pinned file")
    folder, listed = "vc-runtime/", {}
    for line in files.get(folder + "manifest.sha256", b"").decode("utf-8", "replace").splitlines():
        digest, _, name = line.partition(" *")
        listed[folder + name] = digest
    dlls = {n for n in want if n.startswith(folder) and n.endswith(".dll")}
    if set(listed) != dlls:
        out.append("vc-runtime/manifest.sha256 does not list the runtime's files")
    out += [f"{n} is not the file its manifest names" for n in sorted(dlls & set(files)) if listed.get(n) != sha256(files[n])]
    return files, out


def built(zip_path, commit):
    """The zip's bytes, if build.json beside it says it is this one, built from this commit."""
    data = pathlib.Path(zip_path).read_bytes()
    info = json.loads(pathlib.Path(zip_path).with_name("build.json").read_text(encoding="utf-8"))
    if info["commit"] != commit:
        raise SystemExit(f"::error::the zip was built from {info['commit']}, not {commit}")
    if (info["zip"]["size"], info["zip"]["sha256"]) != (len(data), sha256(data)):
        raise SystemExit("::error::the zip is not the one that was built and checked")
    return data


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("zip", type=pathlib.Path)
    ap.add_argument("commit")
    ap.add_argument("--vc-version", required=True, help="the version.txt of the Visual C++ runtime")
    a = ap.parse_args()
    files, problems = look_at(a.zip)
    if problems:
        raise SystemExit("\n".join(f"::error::{a.zip.name}: {p}" for p in problems))
    data = a.zip.read_bytes()
    info = {
        "commit": a.commit,
        "zip": {"name": a.zip.name, "size": len(data), "sha256": sha256(data)},
        "toolset": linked_with(files["PokeVault.exe"]),
        "vcRuntime": pathlib.Path(a.vc_version).read_text(encoding="utf-8").strip(),
        "runner": {"image": os.environ.get("ImageOS", ""), "version": os.environ.get("ImageVersion", "")},
        "run": os.environ.get("GITHUB_RUN_ID", ""),
        "files": {n: {"size": len(d), "sha256": sha256(d)} for n, d in sorted(files.items())},
    }
    text = json.dumps(info, indent=2) + "\n"
    a.zip.with_name("build.json").write_text(text, encoding="utf-8")
    print(text, end="")


if __name__ == "__main__":
    main()
