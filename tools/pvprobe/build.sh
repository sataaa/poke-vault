#!/usr/bin/env bash
# build.sh -- build pvprobe.exe with MSVC (from WSL, through cmd.exe).
#   tools/pvprobe/build.sh [out_dir]      (default /mnt/d/games/poke-vault/build/pvprobe)
#   MSVC_TOOLSET=<ver> tools/pvprobe/build.sh   dev override of the 14.44 pin
# Copies the probe source, the automated player it shares with tools/link-check,
# protocol/pvproto.h and protocol/games.json next to the exe, then compiles there.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
OUT="${1:-/mnt/d/games/poke-vault/build/pvprobe}"
mkdir -p "$OUT/src"
cp "$HERE/pvprobe.cpp" "$HERE/StadiumPlayer.hpp" "$HERE/../link-check/Gen1Player.hpp" "$REPO/protocol/pvproto.h" "$HERE/build.bat" "$OUT/src/"
cp "$REPO/protocol/games.json" "$OUT/"
rm -rf "$OUT/scripts" # older versions had recorded input there
cd "$OUT"
cmd.exe /c "$(wslpath -w "$OUT/src/build.bat")" "$(wslpath -w "$OUT")" "${MSVC_TOOLSET:-14.44}" 2>&1 | tee "$OUT/build.log" | grep -E "error|warning|PROBE_BUILD_EXIT" || true
grep -q "PROBE_BUILD_EXIT=0" "$OUT/build.log" || { echo "pvprobe build failed, see $OUT/build.log" >&2; exit 1; }
echo "pvprobe: $(wslpath -w "$OUT")\\pvprobe.exe"
