# steps.sh -- the steps build.sh (WSL) and ci-build.sh (Git Bash on Windows) share.
# shellcheck shell=bash
#
# Sourced after pins.env. The caller sets HERE (this folder), REPO, BUILD, DL (downloads),
# PYTHON (a Python 3) and defines sync <from>... <to>, which copies what changed.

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

pv_unzip() { # pv_unzip <zip> <folder>: unzip where it exists (WSL), else 7-Zip (Windows runners)
    if command -v unzip >/dev/null 2>&1; then
        unzip -q "$1" -d "$2"
    else
        mkdir -p "$2"
        7z x -y -bd -o"$2" "$1" >/dev/null
    fi
}

# Every pinned input, each checked against its SHA-256 (also when it is already in $DL).
fetch_inputs() {
    mkdir -p "$DL"
    fetch "$SIV3D_SDK_URL" "$SIV3D_SDK_SHA256" "OpenSiv3D_SDK_$SIV3D_VERSION.zip"
    fetch "$SIV3D_TEMPLATE_URL" "$SIV3D_TEMPLATE_SHA256" "OpenSiv3D_$SIV3D_VERSION.zip"
    fetch "$KOSUGI_MARU_URL" "$KOSUGI_MARU_SHA256" "KosugiMaru-Regular.ttf"
    fetch "$KOSUGI_MARU_LICENSE_URL" "$KOSUGI_MARU_LICENSE_SHA256" "KosugiMaru-LICENSE.txt"
    fetch "$KENNEY_SOUNDS_URL" "$KENNEY_SOUNDS_SHA256" "kenney_interfaceSounds.zip"
}

# SDK and template, unpacked once per pinned hash. Sets SDK and TPL.
unpack_siv3d() {
    SDK="$BUILD/sdk"
    if [[ "$(cat "$SDK/.sha256" 2>/dev/null)" != "$SIV3D_SDK_SHA256" ]]; then
        rm -rf "$SDK" && mkdir -p "$SDK"
        pv_unzip "$DL/OpenSiv3D_SDK_$SIV3D_VERSION.zip" "$SDK"
        echo "$SIV3D_SDK_SHA256" > "$SDK/.sha256"
    fi
    TPL="$BUILD/template"
    if [[ "$(cat "$TPL/.sha256" 2>/dev/null)" != "$SIV3D_TEMPLATE_SHA256" ]]; then
        rm -rf "$TPL" && mkdir -p "$TPL"
        pv_unzip "$DL/OpenSiv3D_$SIV3D_VERSION.zip" "$TPL"
        echo "$SIV3D_TEMPLATE_SHA256" > "$TPL/.sha256"
    fi
}

# Project folder: our sources + the template's precompiled header and engine resources,
# then the generated projects and build.bat. Sets PROJ.
stage_project() {
    PROJ="$BUILD/proj"
    mkdir -p "$PROJ/App" "$PROJ/protocol"
    sync "$REPO/host/src/" "$PROJ/src/"
    sync "$REPO/host/tests/" "$PROJ/tests/"
    sync "$REPO/host/helper/" "$PROJ/helper/"
    sync "$REPO/host/themes/" "$PROJ/themes/"
    sync "$REPO/tools/link-check/" "$PROJ/link-check/"
    sync "$REPO/tools/firewall-check/" "$PROJ/firewall-check/"
    mkdir -p "$PROJ/third_party/lzma-sdk"
    sync "$REPO/third_party/lzma-sdk/C/" "$PROJ/third_party/lzma-sdk/C/"
    rm -f "$PROJ/protocol/pvproto.h" # older versions had the games' protocol there
    sync "$REPO/protocol/games.json" "$REPO/protocol/runtime.json" "$PROJ/protocol/"
    sync "$TPL/stdafx.h" "$TPL/stdafx.cpp" "$PROJ/"
    sync "$TPL/App/engine/" "$PROJ/App/engine/"
    "$PYTHON" "$HERE/gen_project.py" "$TPL" "$PROJ"
    # cmd.exe needs CRLF line endings for labels and goto.
    sed "s/\r\?$/\r/" "$HERE/build.bat" > "$PROJ/build.bat.new"
    if cmp -s "$PROJ/build.bat.new" "$PROJ/build.bat"; then rm "$PROJ/build.bat.new"; else mv "$PROJ/build.bat.new" "$PROJ/build.bat"; fi
}

# Assets: font + licence, UI sounds + licence, the notices. Sets STAGE.
stage_assets() {
    STAGE="$BUILD/stage"
    rm -rf "$STAGE" && mkdir -p "$STAGE/assets/fonts" "$STAGE/assets/sounds"
    cp "$DL/KosugiMaru-Regular.ttf" "$STAGE/assets/fonts/"
    cp "$DL/KosugiMaru-LICENSE.txt" "$STAGE/assets/fonts/LICENSE-KosugiMaru.txt"
    local snd_dir="$BUILD/sounds-unpacked"
    rm -rf "$snd_dir" && mkdir -p "$snd_dir"
    pv_unzip "$DL/kenney_interfaceSounds.zip" "$snd_dir"
    snd() { cp "$snd_dir/Audio/$1.ogg" "$STAGE/assets/sounds/$2.ogg"; }
    snd tick_001 tick
    snd click_002 seat
    snd switch_002 power-on
    snd switch_005 power-off
    snd question_001 prompt
    snd confirmation_001 chime
    snd error_006 error
    cp "$snd_dir/License.txt" "$STAGE/assets/sounds/LICENSE-KenneyInterfaceSounds.txt"
    cp "$HERE/THIRD-PARTY-NOTICES.txt" "$STAGE/"
}

# The Microsoft Visual C++ runtime Dolphin needs, copied unchanged from Visual Studio's
# redistributable folder (VC\Redist\MSVC\<version>\x64\Microsoft.VC14x.CRT) into $STAGE/vc-runtime,
# with manifest.sha256 (each file's SHA-256, sha256sum's binary form) that the app checks before
# it copies a file beside Dolphin.exe. Only version 14.51 or newer (the runtime the pinned Dolphin
# was built with) is taken. PV_VC_REDIST_DIR, when set, is a folder collect_vc_redist filled (the
# CI's vc-runtime job, on a runner with a newer Visual Studio): it is taken first, with the same
# checks. With none: required (1) fails the build; otherwise the app folder has no copy and
# Dolphin uses the runtime installed on the PC.
VC_RUNTIME_FILES="msvcp140.dll msvcp140_1.dll msvcp140_2.dll msvcp140_atomic_wait.dll vcruntime140.dll vcruntime140_1.dll"
VC_RUNTIME_MIN=14.51

vc_version_ok() { # vc_version_ok <version>: 14.51 or newer
    [[ "$1" =~ ^[0-9]+\.[0-9]+ ]] && [[ "$(printf '%s\n%s\n' "$VC_RUNTIME_MIN" "$1" | sort -V | head -1)" == "$VC_RUNTIME_MIN" ]]
}

# The newest redistributable folder of Visual Studio, 14.51 or newer: "<version> <folder>", or nothing.
find_vc_redist() {
    local best="" best_ver="" dir ver
    for dir in /mnt/c/Program\ Files*/Microsoft\ Visual\ Studio/*/*/VC/Redist/MSVC/*/x64/Microsoft.VC14*.CRT \
               /c/Program\ Files*/Microsoft\ Visual\ Studio/*/*/VC/Redist/MSVC/*/x64/Microsoft.VC14*.CRT; do
        [[ -d "$dir" ]] || continue
        ver="$(basename "$(dirname "$(dirname "$dir")")")"
        vc_version_ok "$ver" || continue
        if [[ -z "$best_ver" || "$(printf '%s\n%s\n' "$best_ver" "$ver" | sort -V | tail -1)" == "$ver" ]]; then best="$dir" best_ver="$ver"; fi
    done
    [[ -n "$best" ]] && echo "$best_ver $best"
    return 0
}

# Copies the six files of the newest redistributable into <folder>, with version.txt, and logs each
# file's version and SHA-256. Fails without one.
collect_vc_redist() { # collect_vc_redist <folder>
    local out="$1" found ver dir f fv
    found="$(find_vc_redist)"
    [[ -n "$found" ]] || { echo "no Visual C++ redistributable $VC_RUNTIME_MIN or newer in Visual Studio's VC\\Redist\\MSVC folder" >&2; exit 1; }
    ver="${found%% *}" dir="${found#* }"
    mkdir -p "$out"
    echo "vc-runtime: version $ver from $dir"
    for f in $VC_RUNTIME_FILES; do
        [[ -f "$dir/$f" ]] || { echo "vc-runtime: $dir has no $f" >&2; exit 1; }
        cp "$dir/$f" "$out/$f"
        fv=""
        if command -v powershell.exe >/dev/null 2>&1; then
            fv="$(powershell.exe -NoProfile -Command "(Get-Item -LiteralPath '$(cygpath -w "$out/$f" 2>/dev/null || echo "$out/$f")').VersionInfo.FileVersion" | tr -d '\r')"
        fi
        echo "vc-runtime: $f ${fv:-?} $(sha256sum "$out/$f" | cut -d' ' -f1)"
    done
    echo "$ver" > "$out/version.txt"
}

stage_vc_runtime() { # stage_vc_runtime <required: 0 or 1>
    local required="$1" src="" ver="" found f
    rm -rf "$STAGE/vc-runtime"
    if [[ -n "${PV_VC_REDIST_DIR:-}" ]]; then
        src="$PV_VC_REDIST_DIR"
        command -v cygpath >/dev/null 2>&1 && src="$(cygpath -u "$src")"
        ver="$(tr -d '\r\n' < "$src/version.txt" 2>/dev/null || true)"
        if ! vc_version_ok "$ver"; then
            echo "vc-runtime: $src holds version '${ver:-none}', not $VC_RUNTIME_MIN or newer" >&2
            exit 1
        fi
    else
        found="$(find_vc_redist)"
        if [[ -n "$found" ]]; then ver="${found%% *}" src="${found#* }"; fi
    fi
    if [[ -z "$src" ]]; then
        if [[ "$required" == 1 ]]; then
            echo "no Visual C++ redistributable $VC_RUNTIME_MIN or newer in Visual Studio's VC\\Redist\\MSVC folder (nor PV_VC_REDIST_DIR)" >&2
            exit 1
        fi
        echo "vc-runtime: no Visual C++ redistributable $VC_RUNTIME_MIN or newer found; the app folder gets no copy (Dolphin uses the PC's runtime)"
        return 0
    fi
    mkdir -p "$STAGE/vc-runtime"
    echo "vc-runtime: version $ver from $src"
    for f in $VC_RUNTIME_FILES; do
        [[ -f "$src/$f" ]] || { echo "vc-runtime: $src has no $f" >&2; exit 1; }
        cp "$src/$f" "$STAGE/vc-runtime/$f"
    done
    # shellcheck disable=SC2086 # the file names, one word each
    (cd "$STAGE/vc-runtime" && sha256sum -b $VC_RUNTIME_FILES > manifest.sha256)
    sed 's/^/vc-runtime: /' "$STAGE/vc-runtime/manifest.sha256"
}

# The app folder: the app's own files and nothing else (no game runtime, no game content).
install_app() { # install_app <app folder>
    local app="$1"
    mkdir -p "$app"
    cp "$PROJ/Intermediate/PokeVault/Release/PokeVault.exe" "$app/PokeVault.exe"
    cp "$PROJ/out/pv-firewall/pv-firewall.exe" "$app/pv-firewall.exe"
    cp "$REPO/LICENSE" "$app/LICENSE.txt"
    cp "$REPO/protocol/games.json" "$app/games.json"
    cp "$REPO/protocol/runtime.json" "$app/runtime.json"
    rm -rf "$app/themes"
    cp -R "$REPO/host/themes" "$app/themes"
    rm -rf "$app/assets" "$app/vc-runtime"
    cp -R "$STAGE/assets" "$app/assets"
    if [[ -d "$STAGE/vc-runtime" ]]; then cp -R "$STAGE/vc-runtime" "$app/vc-runtime"; fi
    cp "$STAGE/THIRD-PARTY-NOTICES.txt" "$app/"
}
