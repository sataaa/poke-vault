#!/usr/bin/env bash
# coverage.sh OUT_DIR [tests|report] -- line coverage of the host's unit tests, built and run on Linux.
#
# `tests` only builds and runs them and leaves the counts in OUT_DIR.work; `report` only writes the
# report from those counts, with the same compiler on the same path. Without either: both.
#
# Builds the unit tests with g++ --coverage (each of the tests' and portable files of
# tools/host-build/sources.txt into its own object under OUT_DIR.work; the LZMA SDK's C files with
# gcc, not measured), runs them on protocol/games.json, reads the counts with gcov's JSON output and
# writes with report.py:
#   OUT_DIR/index.html       the files with their line coverage, each linked to its own page
#   OUT_DIR/coverage.json    a shields.io endpoint badge ("coverage 63%")
#   OUT_DIR/checks.json      a shields.io endpoint badge with the number of unit checks
#   OUT_DIR/report.json      the commit, time and platform of the run that was measured, and its numbers
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
PART="${2:-all}"
[[ $# -ge 1 && $# -le 2 && "$PART" =~ ^(all|tests|report)$ ]] || { echo "usage: coverage.sh OUT_DIR [tests|report]" >&2; exit 2; }
OUT="$(realpath -m "$1")"
WORK="$OUT.work" # beside it, so OUT_DIR holds the report alone
CXX="${CXX:-g++}"
CC="${CC:-gcc}"
GCOV="${GCOV:-gcov}"

cd "$REPO"
# The sources that build on Linux; it stops here when the list does not follow the repository.
listed="$(python3 tools/host-build/sources.py tests portable)"
mapfile -t sources <<< "$listed"
listed_c="$(python3 tools/host-build/sources.py vendored-c)"
mapfile -t c_sources <<< "$listed_c"

objects=()
for s in "${sources[@]}"; do objects+=("$WORK/obj/$(echo "$s" | tr '/' '_').o"); done

write_report() {
    (cd "$WORK/obj" && "$GCOV" --json-format "${objects[@]}" > /dev/null)
    python3 "$HERE/report.py" --repo "$REPO" --json-dir "$WORK/obj" --tests-log "$WORK/tests.log" --out "$OUT"
}
if [[ "$PART" == report ]]; then
    [[ -f "$WORK/tests.log" ]] || { echo "coverage.sh: no counts in $WORK, run the tests first" >&2; exit 1; }
    write_report
    exit
fi

rm -rf "$WORK"
mkdir -p "$WORK/obj" "$WORK/tmp"
pids=()
for i in "${!sources[@]}"; do
    s="${sources[$i]}"
    o="${objects[$i]}"
    "$CXX" -std=c++20 -O0 -g --coverage -Ihost/src -Iprotocol -Ithird_party/lzma-sdk/C -c "$s" -o "$o" &
    pids+=($!)
    if (( ${#pids[@]} >= $(nproc) )); then wait "${pids[0]}"; pids=("${pids[@]:1}"); fi
done
for p in "${pids[@]}"; do wait "$p"; done
# The LZMA SDK's 7z decoder (vendored, unchanged): built as C, left out of the measure.
mkdir -p "$WORK/lzma"
lzma_objects=()
for s in "${c_sources[@]}"; do
    o="$WORK/lzma/$(basename "$s" .c).o"
    "$CC" -O2 -c "$s" -o "$o"
    lzma_objects+=("$o")
done
"$CXX" --coverage "${objects[@]}" "${lzma_objects[@]}" -lpthread -o "$WORK/host_tests"

# The tests keep their files in TMPDIR.
TMPDIR="$WORK/tmp" "$WORK/host_tests" protocol/games.json > "$WORK/tests.log" 2>&1 || { tail -30 "$WORK/tests.log" >&2; exit 1; }
grep -E "^skip |^[0-9]+ tests on |^[0-9]+ checks, " "$WORK/tests.log"
# What was measured, when and where, for the report: it may be written later, on another machine.
printf '{"commit": "%s", "measured": "%s", "platform": "%s, g++ %s"}\n' \
    "$(git describe --always --abbrev=40 --dirty --exclude '*' 2>/dev/null || echo unknown)" "$(date -u +%Y-%m-%dT%H:%M:%SZ)" \
    "$(. /etc/os-release && echo "$NAME $VERSION_ID")" "$("$CXX" -dumpfullversion)" > "$WORK/measured.json"
# The test program itself: what it skips and how tests are chosen. Its counts go elsewhere, so the
# report is of the run above alone.
GCOV_PREFIX="$WORK/tmp/gcov" TMPDIR="$WORK/tmp" python3 "$HERE/../host-tests-test.py" "$WORK/host_tests" protocol/games.json > "$WORK/runner.log" 2>&1 \
    || { cat "$WORK/runner.log" >&2; exit 1; }

if [[ "$PART" == all ]]; then write_report; fi
