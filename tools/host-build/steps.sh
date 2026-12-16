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
    sync "$REPO/tools/link-check/" "$PROJ/link-check/"
    sync "$REPO/tools/firewall-check/" "$PROJ/firewall-check/"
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

# The app folder: the app's own files and nothing else (no game runtime, no game content).
install_app() { # install_app <app folder>
    local app="$1"
    mkdir -p "$app"
    cp "$PROJ/Intermediate/PokeVault/Release/PokeVault.exe" "$app/PokeVault.exe"
    cp "$PROJ/out/pv-firewall/pv-firewall.exe" "$app/pv-firewall.exe"
    cp "$REPO/protocol/games.json" "$app/games.json"
    cp "$REPO/protocol/runtime.json" "$app/runtime.json"
    rm -rf "$app/assets"
    cp -R "$STAGE/assets" "$app/assets"
    cp "$STAGE/THIRD-PARTY-NOTICES.txt" "$app/"
}
