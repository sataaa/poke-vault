#!/usr/bin/env bash
# build-all.sh -- build and install Pokémon Stadium for Poke Vault from a clean
# checkout plus the user's own ROM zip. Runs in WSL; the clang-cl steps run
# natively on Windows through cmd.exe.
#
#   tools/stadium-build/build-all.sh [options]
#
#   --roms DIR          folder with the ROM zips      (default $PV_ROOT/roms)
#   --build-root DIR    work dir, ROM-derived output  (default $PV_ROOT/build/stadium)
#   --install-root DIR  games install root            (default $PV_ROOT/app/games)
#   --game-repo URL     override the game's fork (e.g. a local clone while developing)
#   --game-commit SHA   override the game's pin
#   --jobs N            parallel jobs of the pret build (default nproc)
#   --clang-jobs N      parallel clang-cl compiles      (default 6; about 500 MB each)
#   --no-install        build only
#
# PV_ROOT is the folder for everything (default /mnt/d/games/poke-vault).
#
# Steps: fetch pins -> extract + verify the ROM -> build pret's .elf -> build
# N64Recomp -> generate C -> clang-cl build (PV_SPOKE=ON) -> install to
# <install-root>/pokestadium/. Every ROM-derived file stays under --build-root
# and --install-root; nothing is written into this repository.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)"
REPO="$(cd "$HERE/../.." && pwd -P)"
# shellcheck source=pins.env
source "$HERE/pins.env"
# shellcheck source=../pv-root.sh
source "$HERE/../pv-root.sh"

GAME=pokestadium
ROMS_DIR="$PV_ROOT/roms"
BUILD_ROOT="$PV_ROOT/build/stadium"
INSTALL_ROOT="$PV_ROOT/app/games"
JOBS="$(nproc)"
CLANG_JOBS=6
INSTALL=1

while [[ $# -gt 0 ]]; do
    case "$1" in
        --roms|--build-root|--install-root|--game-repo|--game-commit|--jobs|--clang-jobs)
            if [[ $# -lt 2 || "$2" == --* ]]; then echo "$1 needs a value" >&2; exit 2; fi ;;
    esac
    case "$1" in
        --roms) ROMS_DIR="$2"; shift 2 ;;
        --build-root) BUILD_ROOT="$2"; shift 2 ;;
        --install-root) INSTALL_ROOT="$2"; shift 2 ;;
        --game-repo) STADIUM_REPO="$2"; shift 2 ;;
        --game-commit) STADIUM_COMMIT="$2"; shift 2 ;;
        --jobs) JOBS="$2"; shift 2 ;;
        --clang-jobs) CLANG_JOBS="$2"; shift 2 ;;
        --no-install) INSTALL=0; shift ;;
        -h|--help) sed -n '2,/^set -euo pipefail/{/^set -euo/!p}' "$0"; exit 0 ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done

log() { printf '\n[stadium-build] %s\n' "$*"; }
die() { printf '[stadium-build] ERROR: %s\n' "$*" >&2; exit 1; }

# --- 0. sanity ---------------------------------------------------------------
for tool in git python3 make gcc curl unzip rsync sha256sum md5sum cmp mips-linux-gnu-ld cmd.exe wslpath; do
    command -v "$tool" >/dev/null || die "missing tool: $tool (see README.md, Requirements)"
done
case "$(realpath -m "$BUILD_ROOT")/" in "$REPO"/*) die "--build-root must be outside the repo" ;; esac
# clang-cl reaches it through its Windows path: it must be on a Windows drive.
pv_on_windows_drive "$(realpath -m "$BUILD_ROOT")" || pv_refuse "The build folder $BUILD_ROOT is not on a Windows drive that exists."
case "$(realpath -m "$INSTALL_ROOT")/" in "$REPO"/*) die "--install-root must be outside the repo" ;; esac
[[ "$STADIUM_COMMIT" != __*__ ]] || die "STADIUM_COMMIT is not set in pins.env"
mkdir -p "$BUILD_ROOT"
BUILD_ROOT="$(realpath "$BUILD_ROOT")"
INSTALL_ROOT="$(realpath -m "$INSTALL_ROOT")"
if [[ -d "$STADIUM_REPO" ]]; then STADIUM_REPO="$(realpath "$STADIUM_REPO")"; fi
SRC="$BUILD_ROOT/src"
LOGS="$BUILD_ROOT/logs"
STAMPS="$BUILD_ROOT/stamps"
mkdir -p "$LOGS" "$STAMPS"

# These repositories are large and bring many submodules: a connection that
# stops moving is dropped after 20 s and tried again.
export GIT_HTTP_LOW_SPEED_LIMIT=1000 GIT_HTTP_LOW_SPEED_TIME=20
retry() {
    local i
    for i in 1 2 3 4 5 6 7 8; do
        "$@" && return 0
        echo "  attempt $i failed: $1 $2 ..." >&2
        sleep 5
    done
    return 1
}

stamped() { [[ "$(cat "$STAMPS/$1" 2>/dev/null)" == "$2" ]]; } # <name> <content>
stamp() { printf '%s' "$2" > "$STAMPS/$1"; }

# fetch_pin <repo> <commit> <dir>: clone/fetch and check out exactly <commit>.
# Ignored files (build results, nested checkouts) stay. Unchanged files keep
# their times, so a build after it only redoes what changed.
fetch_pin() {
    local repo="$1" commit="$2" dir="$3"
    if [[ ! -d "$dir/.git" ]]; then
        mkdir -p "$dir"
        git -C "$dir" init -q
        git -C "$dir" config core.autocrlf false
        git -C "$dir" config core.fileMode false
    fi
    if ! git -C "$dir" cat-file -e "$commit^{commit}" 2>/dev/null; then
        retry git -C "$dir" fetch -q --no-recurse-submodules --depth 1 "$repo" "$commit" || die "cannot fetch $commit from $repo"
    fi
    git -C "$dir" checkout -q --force --detach "$commit"
    git -C "$dir" clean -q -fd
    local head; head="$(git -C "$dir" rev-parse HEAD)"
    [[ "$head" == "$commit"* ]] || die "$dir is at $head, expected $commit"
    echo "  $(basename "$dir") @ ${head:0:12}"
}

submodules() { # <dir> [--recursive] [paths...]
    local dir="$1"; shift
    retry git -C "$dir" submodule update -q --init --depth 1 "$@" \
        || retry git -C "$dir" submodule update -q --init "$@" || die "cannot fetch the submodules of $dir"
}
ENGINE_SUBMODULES=(lib/ELFIO lib/fmt lib/rabbitizer lib/sljit lib/tomlplusplus)

rom_field() { python3 -I -c 'import json,sys; g=next(g for g in json.load(open(sys.argv[1]))["games"] if g["id"]==sys.argv[2]); print(g.get(sys.argv[3]) or g["accepted"][0][sys.argv[3]])' "$REPO/protocol/games.json" "$GAME" "$1"; }
ROM_FILE="$(rom_field romFile)"

# --- 1. pins -----------------------------------------------------------------
log "1/7 fetching pinned sources"
fetch_pin "$STADIUM_REPO" "$STADIUM_COMMIT" "$SRC"
cmp -s "$SRC/include/pvproto.h" "$REPO/protocol/pvproto.h" \
    || die "the fork's vendored include/pvproto.h differs from protocol/pvproto.h: re-vendor and re-pin"
if [[ ! -d "$SRC/n64recomp/.git" ]] || ! stamped n64recomp "$N64RECOMP_COMMIT"; then
    rm -rf "$SRC/n64recomp"
    fetch_pin "$N64RECOMP_REPO" "$N64RECOMP_COMMIT" "$SRC/n64recomp"
    submodules "$SRC/n64recomp" "${ENGINE_SUBMODULES[@]}"
    stamp n64recomp "$N64RECOMP_COMMIT"
fi
# A library is its pin plus the fork's numbered patches. It is put together again
# when either changed, beside the old one, and only what differs is copied over: the
# other files keep their times, so a changed patch does not compile everything again.
for lib in N64ModernRuntime rt64 concurrentqueue SlotMap; do
    repo_var="LIB_REPO_$lib"; commit_var="LIB_COMMIT_$lib"
    patches=()
    if [[ -d "$SRC/patches/$lib" ]]; then mapfile -t patches < <(find "$SRC/patches/$lib" -name '*.patch' | sort); fi
    want="${!commit_var} engine=$N64RECOMP_COMMIT"
    if (( ${#patches[@]} )); then want+=" $(cat "${patches[@]}" | sha256sum | cut -c1-64)"; fi
    if [[ -d "$SRC/lib/$lib/.git" ]] && stamped "lib-$lib" "$want"; then
        echo "  $lib is up to date"
        continue
    fi
    rm -f "$STAMPS/lib-$lib"
    new="$BUILD_ROOT/lib.new/$lib"
    rm -rf "$new"
    fetch_pin "${!repo_var}" "${!commit_var}" "$new"
    case "$lib" in
        rt64) submodules "$new" --recursive ;;
        N64ModernRuntime)
            submodules "$new" thirdparty/miniz thirdparty/o1heap thirdparty/xxHash
            # Its own engine pin is an unpublished commit, and the generated code needs ours.
            rm -rf "$new/N64Recomp"
            fetch_pin "$N64RECOMP_REPO" "$N64RECOMP_COMMIT" "$new/N64Recomp"
            submodules "$new/N64Recomp" "${ENGINE_SUBMODULES[@]}" ;;
    esac
    for patch in "${patches[@]}"; do
        git -C "$new" apply --whitespace=nowarn "$patch" || die "$(basename "$patch") does not apply to $lib"
    done
    mkdir -p "$SRC/lib/$lib"
    rsync -rlc --delete "$new/" "$SRC/lib/$lib/" || die "cannot copy $lib into place"
    rm -rf "$BUILD_ROOT/lib.new"
    stamp "lib-$lib" "$want"
done
if [[ ! -d "$BUILD_ROOT/sdl2" ]] || ! stamped sdl2 "$SDL2_SHA256"; then
    mkdir -p "$BUILD_ROOT/dl"
    zip="$BUILD_ROOT/dl/SDL2-$SDL2_VERSION.zip"
    if ! echo "$SDL2_SHA256  $zip" | sha256sum -c --quiet - >/dev/null 2>&1; then
        rm -f "$zip"
        retry curl -fsSL -C - --speed-limit 1000 --speed-time 20 -o "$zip" "$SDL2_URL" || die "SDL2 download failed"
    fi
    echo "$SDL2_SHA256  $zip" | sha256sum -c --quiet - || die "SDL2 download hash mismatch"
    rm -rf "$BUILD_ROOT/sdl2" "$BUILD_ROOT/sdl2.tmp"
    unzip -q "$zip" -d "$BUILD_ROOT/sdl2.tmp"
    mv "$BUILD_ROOT/sdl2.tmp/SDL2-$SDL2_VERSION" "$BUILD_ROOT/sdl2"
    rmdir "$BUILD_ROOT/sdl2.tmp"
    stamp sdl2 "$SDL2_SHA256"
fi

# --- 2. ROM ------------------------------------------------------------------
log "2/7 extracting and verifying the ROM from $ROMS_DIR"
python3 -I "$REPO/tools/gb-build/extract_roms.py" "$REPO/protocol/games.json" "$ROMS_DIR" "$BUILD_ROOT/roms" "$GAME"
ROM="$BUILD_ROOT/roms/$ROM_FILE"

# --- 3. pret .elf --------------------------------------------------------------
# Many small files: built in the Linux file system, only the .elf is kept.
ELF="$BUILD_ROOT/elf/pokestadium-us.elf"
ELF_STAMP="pret=$PRET_COMMIT rom=$(rom_field romMd5) py=$(sha256sum "$HERE/pret-requirements.txt" | cut -c1-64)"
if [[ -f "$ELF" ]] && stamped elf "$ELF_STAMP"; then
    log "3/7 pret .elf is up to date"
else
    log "3/7 building the pret disassembly for its .elf"
    rm -f "$STAMPS/elf"
    work="$(mktemp -d /var/tmp/stadium-pret.XXXXXX)"
    trap 'rm -rf "$work"' EXIT
    fetch_pin "$PRET_REPO" "$PRET_COMMIT" "$work"
    submodules "$work"
    mkdir -p "$work/baseroms/us" "$BUILD_ROOT/elf"
    cp "$ROM" "$work/baseroms/us/baserom.z64"
    python3 -m venv "$work/.venv" || die "python3 -m venv failed: install python3-venv"
    retry "$work/.venv/bin/python" -m pip install -q -r "$HERE/pret-requirements.txt" || die "pip install failed"
    (
        export PATH="$work/.venv/bin:$PATH"
        cd "$work" && make setup && make extract && make -j"$JOBS" rom
    ) > "$LOGS/pret.log" 2>&1 || die "pret build failed, see $LOGS/pret.log"
    built="$(md5sum "$work/build/pokestadium-us.z64" | cut -c1-32)"
    [[ "$built" == "$(rom_field romMd5)" ]] || die "pret build ($built) does not match the ROM; its .elf would not fit"
    cp "$work/build/pokestadium-us.elf" "$ELF"
    rm -rf "$work"
    trap - EXIT
    stamp elf "$ELF_STAMP"
    echo "  the rebuilt ROM equals yours"
fi

# --- Windows steps ---------------------------------------------------------------
mkdir -p "$BUILD_ROOT/scripts"
sed 's/\r\?$/\r/' "$HERE/win-clang-build.bat" > "$BUILD_ROOT/scripts/win-clang-build.bat"
W_ROOT="$(wslpath -w "$BUILD_ROOT")"
cd "$BUILD_ROOT"   # cmd.exe cannot start in a \\wsl$ directory
win_step() { # <step> <log name>
    cmd.exe /c "$W_ROOT\\scripts\\win-clang-build.bat" "$1" "$W_ROOT" "$MSVC_VCVARS_VER" "$CLANG_JOBS" "$CLANG_VERSION" \
        < /dev/null > "$LOGS/$2.log" 2>&1 || true
    grep -q "BUILD_EXIT=0" "$LOGS/$2.log" || die "$1 failed, see $LOGS/$2.log"
}

# --- 4. recompiler ---------------------------------------------------------------
log "4/7 building N64Recomp"
win_step recompiler recompiler-build

# --- 5. generate -----------------------------------------------------------------
GEN_STAMP="$(sha256sum "$BUILD_ROOT/win-recompiler/N64Recomp.exe" "$ELF" "$ROM" "$SRC/game.toml" "$SRC/fragments_relocatable.txt" | cut -c1-64)"
if [[ -f "$SRC/generated/funcs.h" ]] && stamped generated "$GEN_STAMP"; then
    log "5/7 generated C is up to date"
else
    log "5/7 generating C from the ROM"
    rm -f "$STAMPS/generated"
    rm -rf "$SRC/generated"
    mkdir -p "$SRC/generated" "$SRC/disasm/build"
    cp "$ELF" "$SRC/disasm/build/pokestadium-us.elf"
    cp "$ROM" "$SRC/baserom.z64"
    win_step generate generate
    stamp generated "$GEN_STAMP"
fi

# --- 6. game ---------------------------------------------------------------------
log "6/7 clang-cl build (PV_SPOKE=ON); the first one compiles 2.7 GB of C and takes about 45 minutes"
win_step game game-build
tail -n 1 "$LOGS/game-build.log"

# --- 7. install --------------------------------------------------------------------
if (( ! INSTALL )); then
    log "done: built in $BUILD_ROOT/win, not installed"
    exit 0
fi
log "7/7 installing $GAME"
# Put together beside the installed game, which stays until the new one is complete.
final="$INSTALL_ROOT/$GAME"
dst="$INSTALL_ROOT/.$GAME.new"
rm -rf "$dst"
mkdir -p "$dst"
cp "$BUILD_ROOT/win/$(rom_field exe)" "$dst/"
cp "$BUILD_ROOT/win/"*.dll "$dst/"
for dll in SDL2.dll dxcompiler.dll dxil.dll; do
    # A missing DLL only shows up as a Windows loader dialog at launch; fail here instead.
    [[ -f "$dst/$dll" ]] || die "$dll is missing from the build output"
done
# Poke Vault boots the game from the player's ROM installed beside it.
cp "$ROM" "$dst/"
{
    echo "gameId=$GAME"
    echo "game=$STADIUM_REPO@$(git -C "$SRC" rev-parse HEAD)"
    for lib in N64ModernRuntime rt64 concurrentqueue SlotMap; do v="LIB_COMMIT_$lib"; echo "$lib=${!v}"; done
    echo "n64recomp=$N64RECOMP_COMMIT pret=$PRET_COMMIT sdl2=$SDL2_VERSION"
    echo "clang=$CLANG_VERSION msvc=$MSVC_VCVARS_VER spoke=ON"
    echo "built=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
} > "$dst/BUILD-INFO.txt"
if [[ -d "$final" ]]; then
    mv "$final" "$INSTALL_ROOT/.$GAME.old" || die "cannot replace $final: turn Pokémon Stadium off and run this again"
fi
mv "$dst" "$final"
rm -rf "$INSTALL_ROOT/.$GAME.old"
ls "$final" | sed 's/^/  /'
log "done: installed in $final"
