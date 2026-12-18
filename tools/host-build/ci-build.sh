#!/usr/bin/env bash
# ci-build.sh -- the host build of build.sh, in Git Bash on Windows (the release build).
#
#   PV_BUILD_DIR=D:/a/_temp/pv-build PV_APP_DIR=D:/a/_temp/app tools/host-build/ci-build.sh
#
# The same pinned downloads, generated projects, build.bat, unit tests and app folder as
# build.sh, without WSL: no rsync (the build folder starts empty), cygpath instead of wslpath,
# and Visual Studio found by vswhere. Runs host_tests.exe as build.sh does by default: no
# reference saves, no ROMs folder, no game runtime. Then checks that the app folder holds the
# app's own files (and the Visual C++ runtime for Dolphin, from Visual Studio) and nothing else.
#
# Environment:
#   PV_BUILD_DIR  downloads, unpacked SDK and template, generated project (required)
#   PV_APP_DIR    the app folder to fill; must not exist yet (required)
#   PYTHON        a Python 3 (default python)
#   VSDEVCMD      VsDevCmd.bat (default: found by vswhere)
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
# A checkout with CRLF line endings must not put \r into the pins.
# shellcheck source=pins.env
source <(tr -d '\r' < "$HERE/pins.env")
[[ -n "${PV_BUILD_DIR:-}" && -n "${PV_APP_DIR:-}" ]] || { echo "set PV_BUILD_DIR and PV_APP_DIR" >&2; exit 2; }
# Windows paths (D:\a\_temp\pv-build) as well as /d/a/_temp/pv-build.
BUILD="$(realpath -m "$(cygpath -u "$PV_BUILD_DIR")")"
APP="$(realpath -m "$(cygpath -u "$PV_APP_DIR")")"
[[ ! -e "$APP" ]] || { echo "$APP exists already" >&2; exit 2; }
DL="$BUILD/downloads"
PYTHON="${PYTHON:-python}"
mkdir -p "$BUILD"

# sync <from>... <to>: copy (a folder given as from/ copies its content).
sync() {
    local dest="${*: -1}" src
    mkdir -p "$dest"
    for src in "${@:1:$#-1}"; do
        if [[ -d "$src" ]]; then cp -R "$src/." "$dest"; else cp "$src" "$dest"; fi
    done
}

# shellcheck source=steps.sh
source "$HERE/steps.sh"
fetch_inputs
unpack_siv3d
stage_project
stage_assets
# The release ships the Visual C++ runtime for Dolphin: a build without it (14.51 or newer) fails.
stage_vc_runtime 1

# Build: what build.sh builds by default (the app, its firewall helper, the by-hand firewall
# check and the unit tests), with the pinned MSVC toolset.
if [[ -z "${VSDEVCMD:-}" ]]; then
    VSWHERE="/c/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe"
    VS="$("$VSWHERE" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 \
        -property installationPath | tr -d '\r')"
    [[ -n "$VS" ]] || { echo "no Visual Studio with the C++ build tools found" >&2; exit 1; }
    VSDEVCMD="$VS\\Common7\\Tools\\VsDevCmd.bat"
fi
PROJECTS=PokeVault+pv-firewall+firewall-check+host_tests
# One .bat without arguments, so no quoting passes between Git Bash and cmd.exe.
printf '@echo off\r\nset "VSDEVCMD=%s"\r\ncall "%s" "%s" "%s" %s %s\r\nexit /b %%ERRORLEVEL%%\r\n' \
    "$VSDEVCMD" "$(cygpath -w "$PROJ/build.bat")" "$(cygpath -w "$PROJ")" \
    "$(cygpath -w "$SDK/OpenSiv3D_SDK_$SIV3D_VERSION")" "$MSVC_VCVARS_VER" "$PROJECTS" > "$PROJ/ci-build.bat"
cmd //c "$(cygpath -w "$PROJ/ci-build.bat")"

# Unit tests, with the arguments build.sh gives them when nothing else is set.
cd "$PROJ"
"$PROJ/out/host_tests/host_tests.exe" 'protocol\games.json' "" "" "" "" ""

# The app folder.
install_app "$APP"
EXPECTED="assets/fonts/KosugiMaru-Regular.ttf
assets/fonts/LICENSE-KosugiMaru.txt
assets/sounds/chime.ogg
assets/sounds/error.ogg
assets/sounds/LICENSE-KenneyInterfaceSounds.txt
assets/sounds/power-off.ogg
assets/sounds/power-on.ogg
assets/sounds/prompt.ogg
assets/sounds/seat.ogg
assets/sounds/tick.ogg
games.json
PokeVault.exe
pv-firewall.exe
runtime.json
themes/pokeball/theme.json
themes/ultraball/theme.json
THIRD-PARTY-NOTICES.txt
vc-runtime/manifest.sha256
vc-runtime/msvcp140.dll
vc-runtime/msvcp140_1.dll
vc-runtime/msvcp140_2.dll
vc-runtime/msvcp140_atomic_wait.dll
vc-runtime/vcruntime140.dll
vc-runtime/vcruntime140_1.dll"
GOT="$(cd "$APP" && find . -type f | sed 's|^\./||' | LC_ALL=C sort -f)"
if [[ "$GOT" != "$(LC_ALL=C sort -f <<< "$EXPECTED")" ]]; then
    echo "the app folder holds other files than the app's own:" >&2
    diff <(LC_ALL=C sort -f <<< "$EXPECTED") <(echo "$GOT") >&2 || true
    exit 1
fi
echo "app folder: $(cygpath -w "$APP")"
