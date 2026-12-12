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
#   PV_SKIP_TESTS  set to 1 to skip the host unit tests and link-check.exe
#   PV_REFERENCE_SAVES  folder of real Gen 1 .sav files the tests also read
#                  (default <build dir>/../reference/saves, used when it exists)
#   PV_RUNTIME_ARCHIVES folder holding RetroArch.7z and RetroArch_cores.7z: the tests then
#                  install the pinned game runtime from it into <build dir>/runtime-test
#                  (no network; about 600 MB written there)
#
# The tests also decode the Pokédex pictures of the games in the install
# folder's games/, when it exists.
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
DL="$BUILD/downloads"
mkdir -p "$DL"

fetch() { # fetch <url> <sha256> <file name>
    local url="$1" sha="$2" out="$DL/$3"
    if [[ -f "$out" ]] && echo "$sha  $out" | sha256sum -c --status; then return 0; fi
    echo "downloading $3"
    curl -fL --retry 3 -o "$out.part" "$url"
    if ! echo "$sha  $out.part" | sha256sum -c --status; then
        echo "SHA-256 mismatch for $3 (expected $sha, got $(sha256sum "$out.part" | cut -d' ' -f1))" >&2
        rm -f "$out.part"
        exit 1
    fi
    mv "$out.part" "$out"
}

fetch "$SIV3D_SDK_URL" "$SIV3D_SDK_SHA256" "OpenSiv3D_SDK_$SIV3D_VERSION.zip"
fetch "$SIV3D_TEMPLATE_URL" "$SIV3D_TEMPLATE_SHA256" "OpenSiv3D_$SIV3D_VERSION.zip"
fetch "$KOSUGI_MARU_URL" "$KOSUGI_MARU_SHA256" "KosugiMaru-Regular.ttf"
fetch "$KOSUGI_MARU_LICENSE_URL" "$KOSUGI_MARU_LICENSE_SHA256" "KosugiMaru-LICENSE.txt"
fetch "$KENNEY_SOUNDS_URL" "$KENNEY_SOUNDS_SHA256" "kenney_interfaceSounds.zip"

# SDK and template, unpacked once per pinned hash.
SDK="$BUILD/sdk"
if [[ "$(cat "$SDK/.sha256" 2>/dev/null)" != "$SIV3D_SDK_SHA256" ]]; then
    rm -rf "$SDK" && mkdir -p "$SDK"
    unzip -q "$DL/OpenSiv3D_SDK_$SIV3D_VERSION.zip" -d "$SDK"
    echo "$SIV3D_SDK_SHA256" > "$SDK/.sha256"
fi
TPL="$BUILD/template"
if [[ "$(cat "$TPL/.sha256" 2>/dev/null)" != "$SIV3D_TEMPLATE_SHA256" ]]; then
    rm -rf "$TPL" && mkdir -p "$TPL"
    unzip -q "$DL/OpenSiv3D_$SIV3D_VERSION.zip" -d "$TPL"
    echo "$SIV3D_TEMPLATE_SHA256" > "$TPL/.sha256"
fi

# Project folder: our sources + the template's precompiled header and engine resources.
PROJ="$BUILD/proj"
mkdir -p "$PROJ/App" "$PROJ/protocol"
rm -rf "$PROJ/src" "$PROJ/tests" "$PROJ/link-check"
cp -r "$REPO/host/src" "$PROJ/src"
cp -r "$REPO/host/tests" "$PROJ/tests"
cp -r "$REPO/tools/link-check" "$PROJ/link-check"
cp "$REPO/protocol/pvproto.h" "$REPO/protocol/games.json" "$REPO/protocol/runtime.json" "$PROJ/protocol/"
cp "$TPL/stdafx.h" "$TPL/stdafx.cpp" "$PROJ/"
rm -rf "$PROJ/App/engine"
cp -r "$TPL/App/engine" "$PROJ/App/engine"
python3 "$HERE/gen_project.py" "$TPL" "$PROJ"
# cmd.exe needs CRLF line endings for labels and goto.
sed "s/\r\?$/\r/" "$HERE/build.bat" > "$PROJ/build.bat"

# Assets: font + licence, UI sounds + licence.
STAGE="$BUILD/stage"
rm -rf "$STAGE" && mkdir -p "$STAGE/assets/fonts" "$STAGE/assets/sounds"
cp "$DL/KosugiMaru-Regular.ttf" "$STAGE/assets/fonts/"
cp "$DL/KosugiMaru-LICENSE.txt" "$STAGE/assets/fonts/LICENSE-KosugiMaru.txt"
SND="$BUILD/sounds-unpacked"
rm -rf "$SND" && mkdir -p "$SND"
unzip -q "$DL/kenney_interfaceSounds.zip" -d "$SND"
snd() { cp "$SND/Audio/$1.ogg" "$STAGE/assets/sounds/$2.ogg"; }
snd tick_001 tick
snd click_002 seat
snd switch_002 power-on
snd switch_005 power-off
snd question_001 prompt
snd confirmation_001 chime
snd error_006 error
cp "$SND/License.txt" "$STAGE/assets/sounds/LICENSE-KenneyInterfaceSounds.txt"
cp "$HERE/THIRD-PARTY-NOTICES.txt" "$STAGE/"

# Build (and test) on Windows.
REF_SAVES="${PV_REFERENCE_SAVES:-$BUILD/../reference/saves}"
REF_SAVES_WIN=""
if [[ -d "$REF_SAVES" ]]; then REF_SAVES_WIN="$(wslpath -w "$REF_SAVES")"; fi
GAMES_WIN=""
if [[ -d "$APP/games" ]]; then GAMES_WIN="$(wslpath -w "$APP/games")"; fi
RT_ARCHIVES_WIN="" RT_WORK_WIN=""
if [[ -n "${PV_RUNTIME_ARCHIVES:-}" ]]; then
    RT_ARCHIVES_WIN="$(wslpath -w "$PV_RUNTIME_ARCHIVES")"
    mkdir -p "$BUILD/runtime-test"
    RT_WORK_WIN="$(wslpath -w "$BUILD/runtime-test")"
fi
cd "$PROJ"
cmd.exe /c "$(wslpath -w "$PROJ/build.bat")" "$(wslpath -w "$PROJ")" "$(wslpath -w "$SDK/OpenSiv3D_SDK_$SIV3D_VERSION")" \
    "${MSVC_TOOLSET:-$MSVC_VCVARS_VER}" "${PV_SKIP_TESTS:-0}" "$REF_SAVES_WIN" "$GAMES_WIN" "$RT_ARCHIVES_WIN" "$RT_WORK_WIN" 2>&1 | tr -d '\r' | tee "$BUILD/build.log" \
    | grep -E "error|warning C|HOST_TESTS_EXIT|HOST_BUILD_EXIT|FAILED" || true
grep -q "HOST_BUILD_EXIT=0" "$BUILD/build.log" || { echo "host build failed, see $BUILD/build.log" >&2; exit 1; }

# The link check stays in the build folder: it is not part of the app.
if [[ "${PV_SKIP_TESTS:-0}" != 1 ]]; then
    mkdir -p "$BUILD/../link-check"
    cp "$PROJ/link-check/link-check.exe" "$REPO/protocol/games.json" "$BUILD/../link-check/"
    rm -rf "$BUILD/../link-check/scripts"
    cp -r "$REPO/tools/pvprobe/scripts/stadium-pak" "$BUILD/../link-check/scripts"
fi

# Install.
EXE="$PROJ/Intermediate/PokeVault/Release/PokeVault.exe"
mkdir -p "$APP"
cp "$EXE" "$APP/PokeVault.exe"
cp "$REPO/protocol/games.json" "$APP/games.json"
cp "$REPO/protocol/runtime.json" "$APP/runtime.json"
rm -rf "$APP/assets"
cp -r "$STAGE/assets" "$APP/assets"
cp "$STAGE/THIRD-PARTY-NOTICES.txt" "$APP/"
echo "installed: $(wslpath -w "$APP")\\PokeVault.exe"
