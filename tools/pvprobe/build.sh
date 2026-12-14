#!/usr/bin/env bash
# build.sh -- build pvprobe.exe with MSVC (from WSL, through cmd.exe).
#   tools/pvprobe/build.sh [out_dir]      (default $PV_ROOT/build/pvprobe)
#   MSVC_TOOLSET=<ver> tools/pvprobe/build.sh   dev override of the 14.44 pin
# Copies the probe source, the automated players it shares with tools/link-check,
# protocol/pvproto.h and protocol/games.json next to the exe, then compiles there.
#   PV_ROOT is the folder for everything (default /mnt/d/games/poke-vault)
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
# shellcheck source=../pv-root.sh
source "$HERE/../pv-root.sh"
OUT="$(realpath -m "${1:-$PV_ROOT/build/pvprobe}")"
pv_on_windows_drive "$OUT" || pv_refuse "The build folder $OUT is not on a Windows drive that exists."
mkdir -p "$OUT/src/app" "$OUT/src/platform"
rsync -rt "$REPO"/host/src/app/{*.hpp,Catalogue.cpp,FirewallSetup.cpp,Gen1Save.cpp,Json.cpp,RetroArchConfig.cpp,RomScan.cpp} "$OUT/src/app/"
rsync -rt "$REPO"/host/src/platform/{*.hpp,Firewall.cpp,Fs.cpp,Inflate.cpp,Log.cpp,RetroArchCommands.cpp,RetroArchProcess.cpp,Sha1.cpp,Sha256.cpp,Win32Util.cpp,Zip.cpp} "$OUT/src/platform/"
cp "$REPO/tools/link-check/RuntimeJourney.cpp" "$OUT/src/"
cp "$HERE/pvprobe.cpp" "$HERE/../link-check/"{Gen1Player,RuntimePad,StadiumPlayer,StadiumSteps}.hpp "$REPO/protocol/pvproto.h" "$HERE/build.bat" "$OUT/src/"
cp "$REPO/protocol/games.json" "$OUT/"
wslpath -w "$PV_ROOT" > "$OUT/root.txt" # where the games, ROMs and saves are, wherever the exe is
rm -rf "$OUT/scripts" # older versions had recorded input there
cd "$OUT"
cmd.exe /c "$(wslpath -w "$OUT/src/build.bat")" "$(wslpath -w "$OUT")" "${MSVC_TOOLSET:-14.44}" 2>&1 | tee "$OUT/build.log" | grep -E "error|warning|PROBE_BUILD_EXIT" || true
grep -q "PROBE_BUILD_EXIT=0" "$OUT/build.log" || { echo "pvprobe build failed, see $OUT/build.log" >&2; exit 1; }
echo "pvprobe: $(wslpath -w "$OUT")\\pvprobe.exe"
