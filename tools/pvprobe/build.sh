#!/usr/bin/env bash
# build.sh -- build pvprobe.exe with MSVC (from WSL, through cmd.exe).
#   tools/pvprobe/build.sh [out_dir]      (default /mnt/d/games/poke-vault/build/pvprobe)
#   MSVC_TOOLSET=14.44 tools/pvprobe/build.sh   dev override of the 14.35 pin
# Copies the probe source, protocol/pvproto.h, protocol/games.json and the
# input scripts next to the exe, then compiles there.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
OUT="${1:-/mnt/d/games/poke-vault/build/pvprobe}"
mkdir -p "$OUT/src"
cp "$HERE/pvprobe.cpp" "$REPO/protocol/pvproto.h" "$HERE/build.bat" "$OUT/src/"
cp "$REPO/protocol/games.json" "$OUT/"
rm -rf "$OUT/scripts"
cp -r "$HERE/scripts" "$OUT/scripts"
cd "$OUT"
cmd.exe /c "$(wslpath -w "$OUT/src/build.bat")" "$(wslpath -w "$OUT")" "${MSVC_TOOLSET:-14.35}" 2>&1 | tee "$OUT/build.log" | grep -E "error|warning|PROBE_BUILD_EXIT" || true
grep -q "PROBE_BUILD_EXIT=0" "$OUT/build.log" || { echo "pvprobe build failed, see $OUT/build.log" >&2; exit 1; }
echo "pvprobe: $(wslpath -w "$OUT")\\pvprobe.exe"
