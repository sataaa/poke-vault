#!/usr/bin/env bash
# build.sh -- build and install PokeVault.exe with MSVC (from WSL, through cmd.exe).
#
#   tools/host-build/build.sh
#
# Environment (all optional):
#   PV_ROOT        folder for everything  (default /mnt/d/games/poke-vault)
#   PV_BUILD_DIR   staging/build folder   (default $PV_ROOT/build/host)
#   PV_APP_DIR     install folder         (default $PV_ROOT/app)
#   MSVC_TOOLSET   dev override of the pinned MSVC toolset
#   PV_SKIP_TESTS  set to 1 to skip the host unit tests
#   PV_FORCE_TESTS set to 1 to run the tests even when nothing they use changed since they
#                  last passed
#   PV_LINK_CHECK  set to 1 to also build link-check.exe (the checks with real games)
#   PV_REFERENCE_SAVES  folder of real Gen 1 .sav files the tests also read
#                  (default <build dir>/../reference/saves, used when it exists)
#   PV_ROMS_DIR    the player's ROMs folder: the tests also scan it (only read, nothing is copied)
#   PV_RUNTIME_ARCHIVES folder holding RetroArch.7z and RetroArch_cores.7z: the tests then
#                  install the pinned game runtime from it into <build dir>/runtime-test
#                  (no network; unpacks about 430 MB, so it is never part of the default build)
#
# Builds are incremental: sources are copied into the build folder only when they changed
# (keeping their times), and MSBuild compiles only what changed. build.log ends with the
# time of each stage.
#
# Downloads the pinned OpenSiv3D SDK and project template, the Kosugi Maru font
# and the UI sounds (each checked against its SHA-256 in pins.env), generates
# PokeVault.vcxproj from the template, builds it, runs the host tests and
# installs PokeVault.exe, games.json and assets\ into the app folder.
# Nothing it downloads or builds lands inside the repository.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
# shellcheck source=pins.env
source "$HERE/pins.env"
# shellcheck source=../pv-root.sh
source "$HERE/../pv-root.sh"
BUILD="$(realpath -m "${PV_BUILD_DIR:-$PV_ROOT/build/host}")"
APP="$(realpath -m "${PV_APP_DIR:-$PV_ROOT/app}")"
pv_on_windows_drive "$BUILD" || pv_refuse "The build folder $BUILD is not on a Windows drive that exists."
# A folder the tests are told to use must be there: without it they would only leave its tests out.
for v in PV_REFERENCE_SAVES PV_ROMS_DIR PV_RUNTIME_ARCHIVES; do
    [[ -z "${!v:-}" || -d "${!v}" ]] || { echo "$v: there is no folder ${!v}" >&2; exit 1; }
done
DL="$BUILD/downloads"
mkdir -p "$DL"
LOG="$BUILD/build.log"
: > "$LOG"

# Stage times, printed at the end and kept at the end of build.log.
STAGES=()
STAGE_T0=$(date +%s.%N)
BUILD_T0=$STAGE_T0
diff_s() { awk -v a="$1" -v b="$2" 'BEGIN {d = b - a; if (d < 0) d += 86400; print d}'; } # <from> <to> in seconds
stage_done() { # stage_done <name>: the time since the previous stage ended
    local now
    now=$(date +%s.%N)
    STAGES+=("$(awk -v n="$1" -v d="$(diff_s "$STAGE_T0" "$now")" 'BEGIN {printf "%-12s %6.1f s", n, d}')")
    STAGE_T0=$now
}
# sync <from> <to>: copy what changed, so MSBuild sees what is new.
# By content, and dated when copied: a file edited while a build ran would keep a date older than the
# object made from its earlier version, and never be compiled.
sync() { rsync -rc --delete "$@"; }

# shellcheck source=steps.sh
source "$HERE/steps.sh"
PYTHON=python3
fetch_inputs
unpack_siv3d
stage_project
stage_assets
stage_vc_runtime 0 | tee -a "$LOG"

stage_done prepare

# Build on Windows: the app and its firewall helper, the tests and the firewall check (and
# link-check) on one static library of src/app and src/platform.
PROJECTS=PokeVault+pv-firewall+firewall-check
if [[ "${PV_SKIP_TESTS:-0}" != 1 ]]; then PROJECTS+="+host_tests"; fi
if [[ "${PV_LINK_CHECK:-0}" == 1 ]]; then PROJECTS+="+link-check"; fi
cd "$PROJ"
cmd.exe /c "$(wslpath -w "$PROJ/build.bat")" "$(wslpath -w "$PROJ")" "$(wslpath -w "$SDK/OpenSiv3D_SDK_$SIV3D_VERSION")" \
    "${MSVC_TOOLSET:-$MSVC_VCVARS_VER}" "$PROJECTS" 2>&1 | tr -d '\r' | tee -a "$LOG" \
    | grep -E "error|warning C|HOST_BUILD_EXIT|FAILED" || true
grep -q "HOST_BUILD_EXIT=0" "$LOG" || { echo "host build failed, see $LOG" >&2; exit 1; }
# Split the Windows part by the PVSTAGE times build.bat printed (%TIME%: H:MM:SS.cc).
win_secs() { grep "^PVSTAGE $1 " "$LOG" | tail -1 | awk '{split($3, a, ":"); gsub(",", ".", a[3]); print a[1] * 3600 + a[2] * 60 + a[3]}' || true; }
T_TC=$(win_secs toolchain) T_CO=$(win_secs compile) T_END=$(win_secs end)
if [[ -n "$T_TC" && -n "$T_CO" && -n "$T_END" ]]; then
    STAGES+=("$(printf '%-12s %6.1f s' toolchain "$(diff_s "$T_TC" "$T_CO")")")
    STAGES+=("$(printf '%-12s %6.1f s' compile "$(diff_s "$T_CO" "$T_END")")")
    STAGE_T0=$(date +%s.%N)
else
    stage_done windows
fi

# Tests, unless nothing they use changed since they last passed.
if [[ "${PV_SKIP_TESTS:-0}" != 1 ]]; then
    REF_SAVES="${PV_REFERENCE_SAVES:-$BUILD/../reference/saves}"
    TEST_ARGS=("protocol\\games.json" "" "" "" "" "")
    if [[ -d "$REF_SAVES" ]]; then TEST_ARGS[1]="$(wslpath -w "$REF_SAVES")"; fi
    if [[ -n "${PV_ROMS_DIR:-}" ]]; then TEST_ARGS[5]="$(wslpath -w "$PV_ROMS_DIR")"; fi
    if [[ -n "${PV_RUNTIME_ARCHIVES:-}" ]]; then
        TEST_ARGS[3]="$(wslpath -w "$PV_RUNTIME_ARCHIVES")"
        mkdir -p "$BUILD/runtime-test"
        TEST_ARGS[4]="$(wslpath -w "$BUILD/runtime-test")"
    fi
    TESTS_EXE="$PROJ/out/host_tests/host_tests.exe"
    STAMP="$BUILD/tests.passed"
    KEY="$( { sha256sum "$TESTS_EXE" "$PROJ/protocol/games.json" "$PROJ/protocol/runtime.json" "$PROJ"/tests/golden/* "$PROJ"/themes/*/theme.json
              printf '%s\n' "${TEST_ARGS[@]}" "${PV_RUNTIME_DOWNLOAD_ROOT:-}"
              for d in "$REF_SAVES" "${PV_ROMS_DIR:-}"; do [[ -n "$d" && -d "$d" ]] && find "$d" -type f -printf '%P %s %T@\n' | sort; done
              true; } | sha256sum | cut -d' ' -f1)"
    # The runtime install tests use folders outside the build: they always run when asked for.
    if [[ -n "${PV_RUNTIME_ARCHIVES:-}${PV_RUNTIME_DOWNLOAD_ROOT:-}" ]]; then PV_FORCE_TESTS=1; fi
    if [[ "${PV_FORCE_TESTS:-0}" != 1 && "$(cat "$STAMP" 2>/dev/null)" == "$KEY" ]]; then
        echo "host tests: nothing they use changed since they passed (PV_FORCE_TESTS=1 runs them)" | tee -a "$LOG"
        echo "HOST_TESTS_EXIT=0" | tee -a "$LOG"
    else
        rm -f "$STAMP"
        echo "host tests of revision $(git -C "$REPO" describe --always --abbrev=12 --exclude='*' --dirty=+ 2>/dev/null || echo unknown)" >> "$LOG"
        set +e
        "$TESTS_EXE" "${TEST_ARGS[@]}" 2>&1 | tr -d '\r' >> "$LOG"
        RC=${PIPESTATUS[0]}
        set -e
        echo "HOST_TESTS_EXIT=$RC" | tee -a "$LOG"
        grep -E "^  FAIL|^skip |^[0-9]+ tests on |checks, [0-9]+ failed" "$LOG" || true
        if [[ $RC != 0 ]]; then echo "host tests failed, see $LOG" >&2; exit 1; fi
        echo "$KEY" > "$STAMP"
    fi
    stage_done tests
fi

# The by-hand firewall check stays in the build folder, with a copy of the helper and the pins.
mkdir -p "$BUILD/../firewall-check"
cp "$PROJ/out/firewall-check/firewall-check.exe" "$PROJ/out/pv-firewall/pv-firewall.exe" "$REPO/protocol/runtime.json" "$BUILD/../firewall-check/"
sed "s/\r\?$/\r/" "$REPO/tools/firewall-check/firewall-check.bat" > "$BUILD/../firewall-check/firewall-check.bat"

# link-check stays in the build folder: it is not part of the app.
if [[ "${PV_LINK_CHECK:-0}" == 1 ]]; then
    mkdir -p "$BUILD/../link-check"
    cp "$PROJ/out/link-check/link-check.exe" "$REPO/protocol/games.json" "$BUILD/../link-check/"
    rm -rf "$BUILD/../link-check/scripts" # older versions copied Stadium's step files there
fi

# Install.
install_app "$APP"
stage_done install
{
    echo "stage times:"
    printf '  %s\n' "${STAGES[@]}"
    printf '  %-12s %6.1f s\n' total "$(diff_s "$BUILD_T0" "$(date +%s.%N)")"
} | tee -a "$LOG"
echo "installed: $(wslpath -w "$APP")\\PokeVault.exe"
