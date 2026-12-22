#!/usr/bin/env bash
# coverage.sh OUT_DIR -- line coverage of the host's unit tests, built and run on Linux.
#
# Builds the unit tests with g++ --coverage (each file of the list below, the ones that build on
# Linux, into its own object under OUT_DIR.work; the LZMA SDK's C files with gcc, not measured),
# runs them on protocol/games.json, reads the counts with gcov's JSON output and writes with
# report.py:
#   OUT_DIR/index.html       the files with their line coverage, each linked to its own page
#   OUT_DIR/coverage.json    a shields.io endpoint badge ("coverage 63%")
#   OUT_DIR/checks.json      a shields.io endpoint badge with the number of unit checks
# A listed file that is missing stops it: the list must follow the sources.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
[[ $# -eq 1 ]] || { echo "usage: coverage.sh OUT_DIR" >&2; exit 2; }
OUT="$(realpath -m "$1")"
WORK="$OUT.work" # beside it, so OUT_DIR holds the report alone
CXX="${CXX:-g++}"
CC="${CC:-gcc}"
GCOV="${GCOV:-gcov}"

# The app and platform files the Linux unit tests build (the others need Windows).
APP="Json Catalogue Config InputMap SaveLibrary SessionSaves TransferPak Gen1Save Gen2Save SessionPolicy Paths Stage
LinkRules Pokedex DexPictures RomScan RuntimePins RuntimeInstall FirewallSetup RetroArchConfig CableRelay EventBox EventGifts GiftWheel PlayCharms PadFeed DsGiftServer HostNav WindowFrame
N64Stage Achievements AchievementProgress Gen3Save Gen3Link DolphinSession ControlLabels ShelfLayout BadgeCase BadgeCache
PageLayout ToastQueue UnlockMoments PanelKeys ShelfMarks TrainerCard LaunchPlan PokemonRules ToastLayout UnlockDates GameCopies
SettingsPages SavesPage SaveSummaries SaveFormats Gen45Save NitroFs Collection ThemeFiles Placeholder PlayedLine Onboarding"
PLATFORM="RetroArchCommands Fs Log Sha256 Sha1 Inflate Zip Http Unpack Firewall LinkRelay Dpapi DolphinTool"

cd "$REPO"
sources=(host/tests/test_main.cpp)
for n in $APP; do sources+=("host/src/app/$n.cpp"); done
for n in $PLATFORM; do sources+=("host/src/platform/$n.cpp"); done
for s in "${sources[@]}"; do [[ -f "$s" ]] || { echo "coverage.sh: $s is in the list but not in the repository" >&2; exit 1; }; done

rm -rf "$WORK"
mkdir -p "$WORK/obj" "$WORK/tmp"
objects=()
pids=()
for s in "${sources[@]}"; do
    o="$WORK/obj/$(echo "$s" | tr '/' '_').o"
    objects+=("$o")
    "$CXX" -std=c++20 -O0 -g --coverage -Ihost/src -Iprotocol -Ithird_party/lzma-sdk/C -c "$s" -o "$o" &
    pids+=($!)
    if (( ${#pids[@]} >= $(nproc) )); then wait "${pids[0]}"; pids=("${pids[@]:1}"); fi
done
for p in "${pids[@]}"; do wait "$p"; done
# The LZMA SDK's 7z decoder (vendored, unchanged): built as C, left out of the measure.
mkdir -p "$WORK/lzma"
lzma_objects=()
for s in third_party/lzma-sdk/C/*.c; do
    o="$WORK/lzma/$(basename "$s" .c).o"
    "$CC" -O2 -c "$s" -o "$o"
    lzma_objects+=("$o")
done
"$CXX" --coverage "${objects[@]}" "${lzma_objects[@]}" -lpthread -o "$WORK/host_tests"

# The tests keep their files in TMPDIR.
TMPDIR="$WORK/tmp" "$WORK/host_tests" protocol/games.json > "$WORK/tests.log" 2>&1 || { tail -30 "$WORK/tests.log" >&2; exit 1; }
tail -1 "$WORK/tests.log"

(cd "$WORK/obj" && "$GCOV" --json-format "${objects[@]}" > /dev/null)
python3 "$HERE/report.py" --repo "$REPO" --json-dir "$WORK/obj" --tests-log "$WORK/tests.log" --out "$OUT"
