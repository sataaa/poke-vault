#!/usr/bin/env python3
"""extract_roms.py <games.json> <zip_dir> <out_dir> <gameId>...

Finds each game's ROM zip in <zip_dir> (matched by the zip's SHA-256 from
protocol/games.json, so file names do not matter), extracts the ROM, checks
its size and SHA-1 against the catalogue and writes <out_dir>/<romFile>.
The output directory must be outside the repository (it holds ROM bytes).
Exit code 0 when every requested game was found and verified.
"""
import hashlib
import json
import os
import sys
import zipfile


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main(argv):
    if len(argv) < 5:
        print(__doc__, file=sys.stderr)
        return 2
    catalog_path, zip_dir, out_dir, game_ids = argv[1], argv[2], argv[3], argv[4:]
    if not os.path.isdir(zip_dir):
        print(f"[roms] ROM folder not found: {zip_dir} (put your ROM zips there or pass --roms DIR)",
              file=sys.stderr)
        return 1
    with open(catalog_path, encoding="utf-8") as f:
        catalog = {g["id"]: g for g in json.load(f)["games"]}

    zips = {}
    for name in sorted(os.listdir(zip_dir)):
        if name.lower().endswith(".zip"):
            p = os.path.join(zip_dir, name)
            zips[sha256_file(p)] = p

    os.makedirs(out_dir, exist_ok=True)
    ok = True
    for gid in game_ids:
        game = catalog.get(gid)
        if not game:
            print(f"[roms] unknown game id {gid}", file=sys.stderr)
            ok = False
            continue
        done = False
        for acc in game["accepted"]:
            zp = zips.get(acc["zipSha256"])
            if not zp:
                continue
            with zipfile.ZipFile(zp) as z:
                for info in z.infolist():
                    if info.file_size != acc["romSize"]:
                        continue
                    data = z.read(info)
                    if hashlib.sha1(data).hexdigest() != acc["romSha1"]:
                        continue
                    dst = os.path.join(out_dir, game["romFile"])
                    tmp = dst + ".tmp"
                    with open(tmp, "wb") as o:
                        o.write(data)
                    os.replace(tmp, dst)
                    print(f"[roms] {gid}: {os.path.basename(zp)} -> {dst} (sha1 {acc['romSha1']})")
                    done = True
                    break
            if done:
                break
        if not done:
            names = ", ".join(a["zipName"] for a in game["accepted"])
            print(f"[roms] {gid}: no matching zip in {zip_dir} (expected one of: {names})", file=sys.stderr)
            ok = False
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
