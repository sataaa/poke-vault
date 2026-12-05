#!/usr/bin/env bash
# build-all.sh -- build and install the Poke Vault GB spokes (Red, Blue, Yellow,
# Gold, Silver, Crystal)
# from a clean checkout plus the user's own ROM zips. Runs in WSL; the MSVC
# steps run natively on Windows through cmd.exe.
#
#   tools/gb-build/build-all.sh [options]
#
#   --roms DIR          folder with the ROM zips      (default $PV_ROOT/roms)
#   --build-root DIR    work dir, ROM-derived output  (default $PV_ROOT/build/gb)
#   --install-root DIR  spoke install root            (default $PV_ROOT/app/games)
#   --vcpkg-root DIR    vcpkg checkout to use/create  (default <build-root>/vcpkg-win)
#   --games "LIST"      subset of: pokered pokeblue pokeyellow pokegold pokesilver
#                       pokecrystal (default all six)
#   --engine-repo URL   override the engine fork remote (e.g. a local clone while developing)
#   --engine-commit SHA override the engine pin
#   --jobs N            parallel jobs for make/gbrecomp builds (default nproc)
#   --msvc-jobs N       parallel MSVC compiles (default 3: more can run cl out of
#                       heap on the large generated Gold/Silver/Crystal sources)
#   --msvc-toolset VER  override the MSVC 14.44 pin (local testing only; warns)
#
# PV_ROOT is the folder for everything (default /mnt/d/games/poke-vault).
#
# Steps: fetch pins -> extract + verify ROMs -> build pret .sym files ->
# build gbrecomp -> generate -> assemble projects (generated source list,
# BSS-ify) -> vcpkg (once) -> MSVC build (GBRT_PV_SPOKE=ON) -> install to
# <install-root>/<gameId>/. Every ROM-derived file stays under --build-root
# and --install-root; nothing is written into this repository.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)"
REPO="$(cd "$HERE/../.." && pwd -P)"
# shellcheck source=pins.env
source "$HERE/pins.env"
# shellcheck source=../pv-root.sh
source "$HERE/../pv-root.sh"

ROMS_DIR="$PV_ROOT/roms"
BUILD_ROOT="$PV_ROOT/build/gb"
INSTALL_ROOT="$PV_ROOT/app/games"
VCPKG_DIR=""
GAMES="pokered pokeblue pokeyellow pokegold pokesilver pokecrystal"
JOBS="$(nproc)"
MSVC_JOBS=3

while [[ $# -gt 0 ]]; do
    case "$1" in
        --roms|--build-root|--install-root|--vcpkg-root|--games|--engine-repo|--engine-commit|--jobs|--msvc-jobs|--msvc-toolset)
            if [[ $# -lt 2 || "$2" == --* ]]; then echo "$1 needs a value" >&2; exit 2; fi ;;
    esac
    case "$1" in
        --roms) ROMS_DIR="$2"; shift 2 ;;
        --build-root) BUILD_ROOT="$2"; shift 2 ;;
        --install-root) INSTALL_ROOT="$2"; shift 2 ;;
        --vcpkg-root) VCPKG_DIR="$2"; shift 2 ;;
        --games) GAMES="$2"; shift 2 ;;
        --engine-repo) GB_ENGINE_REPO="$2"; shift 2 ;;
        --engine-commit) GB_ENGINE_COMMIT="$2"; shift 2 ;;
        --jobs) JOBS="$2"; shift 2 ;;
        --msvc-jobs) MSVC_JOBS="$2"; shift 2 ;;
        --msvc-toolset) MSVC_VCVARS_VER="$2"; shift 2 ;;  # dev override of the 14.44 pin
        -h|--help) sed -n '2,/^set -euo pipefail/{/^set -euo/!p}' "$0"; exit 0 ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done
VCPKG_DIR="${VCPKG_DIR:-$BUILD_ROOT/vcpkg-win}"
PINNED_MSVC="$(grep -E '^MSVC_VCVARS_VER=' "$HERE/pins.env" | cut -d= -f2)"
if [[ "$MSVC_VCVARS_VER" != "$PINNED_MSVC" ]]; then
    echo "[gb-build] WARNING: MSVC toolset $MSVC_VCVARS_VER instead of the pinned $PINNED_MSVC (not a release build)" >&2
fi
LOGS="$BUILD_ROOT/logs"

log() { printf '\n[gb-build] %s\n' "$*"; }
die() { printf '[gb-build] ERROR: %s\n' "$*" >&2; exit 1; }

# --- 0. sanity ---------------------------------------------------------------
for tool in git python3 cmake ninja make gcc curl tar xz sha256sum sha1sum cmp cmd.exe wslpath; do
    command -v "$tool" >/dev/null || die "missing tool: $tool"
done
case "$(realpath -m "$BUILD_ROOT")/" in "$REPO"/*) die "--build-root must be outside the repo" ;; esac
# The MSVC side reaches these through their Windows paths: they must be on a Windows drive.
pv_on_windows_drive "$(realpath -m "$BUILD_ROOT")" || pv_refuse "The build folder $BUILD_ROOT is not on a Windows drive that exists."
pv_on_windows_drive "$(realpath -m "$VCPKG_DIR")" || pv_refuse "The vcpkg folder $VCPKG_DIR is not on a Windows drive that exists."
case "$(realpath -m "$INSTALL_ROOT")/" in "$REPO"/*) die "--install-root must be outside the repo" ;; esac
for g in $GAMES; do
    case "$g" in pokered|pokeblue|pokeyellow|pokegold|pokesilver|pokecrystal) ;; *) die "unsupported game: $g" ;; esac
done
mkdir -p "$BUILD_ROOT" "$LOGS" "$INSTALL_ROOT"
BUILD_ROOT="$(realpath "$BUILD_ROOT")"
INSTALL_ROOT="$(realpath "$INSTALL_ROOT")"
VCPKG_DIR="$(realpath -m "$VCPKG_DIR")"

# fetch_pin <repo> <commit> <dir>: clone/fetch and check out exactly <commit>.
fetch_pin() {
    local repo="$1" commit="$2" dir="$3"
    if [[ ! -d "$dir/.git" ]]; then
        rm -rf "$dir"
        git clone -q --no-checkout "$repo" "$dir"
    else
        git -C "$dir" remote set-url origin "$repo"
    fi
    git -C "$dir" fetch -q origin "$commit" 2>/dev/null || git -C "$dir" fetch -q origin
    git -C "$dir" checkout -q --force --detach "$commit"
    git -C "$dir" clean -q -fdx
    local head; head="$(git -C "$dir" rev-parse HEAD)"
    [[ "$head" == "$commit"* ]] || die "$dir is at $head, expected $commit"
    echo "  $(basename "$dir") @ ${head:0:12}"
}

rom_file() { python3 -I -c 'import json,sys; print(next(g["romFile"] for g in json.load(open(sys.argv[1]))["games"] if g["id"]==sys.argv[2]))' "$REPO/protocol/games.json" "$1"; }
rom_sha1() { python3 -I -c 'import json,sys; print(next(g for g in json.load(open(sys.argv[1]))["games"] if g["id"]==sys.argv[2])["accepted"][0]["romSha1"])' "$REPO/protocol/games.json" "$1"; }

# --- 1. pins -----------------------------------------------------------------
log "1/8 fetching pinned sources"
[[ "$GB_ENGINE_COMMIT" != __*__ ]] || die "GB_ENGINE_COMMIT is not set in pins.env"
fetch_pin "$GB_ENGINE_REPO" "$GB_ENGINE_COMMIT" "$BUILD_ROOT/gb-recompiled"
cmp -s "$BUILD_ROOT/gb-recompiled/runtime/include/pvproto.h" "$REPO/protocol/pvproto.h" \
    || die "engine's vendored runtime/include/pvproto.h differs from protocol/pvproto.h: re-vendor and re-pin"
for g in $GAMES; do
    repo_var="GB_SHELL_REPO_$g"; commit_var="GB_SHELL_COMMIT_$g"
    fetch_pin "${!repo_var}" "${!commit_var}" "$BUILD_ROOT/shell-$g"
done
# A pret build only yields the .sym files, which are fixed by the pret pin, the
# rgbds version and the ROM. Keep them with a stamp and skip pret when it matches.
# Which pret disassembly builds each game, its make targets and the ROM/.sym basename.
pret_name() { # <gameId>
    case "$1" in
        pokered|pokeblue) echo pokered ;;
        pokeyellow) echo pokeyellow ;;
        pokegold|pokesilver) echo pokegold ;;
        pokecrystal) echo pokecrystal ;;
        *) die "no pret disassembly known for $1" ;;
    esac
}
pret_targets() { # <pret name>
    case "$1" in
        pokered) echo "red blue" ;;
        pokeyellow) echo "yellow" ;;
        pokegold) echo "gold silver" ;;
        pokecrystal) echo "crystal11" ;; # Rev A (1.1), the only accepted Crystal
    esac
}
pret_out() { # <gameId>
    [[ $1 == pokecrystal ]] && echo pokecrystal11 || echo "$1"
}
pret_var() { # <pret name> <REPO|COMMIT>
    local v="PRET_${1^^}_$2"; echo "${!v}"
}
pret_stamp() { # <gameId>
    echo "pret=$(pret_var "$(pret_name "$1")" COMMIT) rgbds=$RGBDS_VERSION rom=$(rom_sha1 "$1")"
}
sym_cached() { # <gameId>
    [[ -f "$BUILD_ROOT/sym/$1.sym" && "$(cat "$BUILD_ROOT/sym/$1.sym.stamp" 2>/dev/null)" == "$(pret_stamp "$1")" ]]
}
PRET_NEEDED=""
for g in $GAMES; do
    sym_cached "$g" && continue
    n="$(pret_name "$g")"
    [[ " $PRET_NEEDED " == *" $n "* ]] || PRET_NEEDED="$PRET_NEEDED $n"
done
for n in $PRET_NEEDED; do
    fetch_pin "$(pret_var "$n" REPO)" "$(pret_var "$n" COMMIT)" "$BUILD_ROOT/pret-$n"
done

# --- 2. ROMs -----------------------------------------------------------------
log "2/8 extracting and verifying ROMs from $ROMS_DIR"
# shellcheck disable=SC2086
python3 -I "$HERE/extract_roms.py" "$REPO/protocol/games.json" "$ROMS_DIR" "$BUILD_ROOT/roms" $GAMES

# --- 3. pret .sym ------------------------------------------------------------
log "3/8 building pret disassemblies for .sym files (rgbds $RGBDS_VERSION)"
RGBDS_DIR="$BUILD_ROOT/tools/rgbds-$RGBDS_VERSION"
if [[ ! -x "$RGBDS_DIR/rgbasm" ]]; then
    mkdir -p "$RGBDS_DIR"
    curl -fsSL -o "$RGBDS_DIR.tar.xz" "$RGBDS_URL"
    echo "$RGBDS_SHA256  $RGBDS_DIR.tar.xz" | sha256sum -c --quiet - || die "rgbds download hash mismatch"
    tar -xJf "$RGBDS_DIR.tar.xz" -C "$RGBDS_DIR"
fi
mkdir -p "$BUILD_ROOT/sym"
build_pret() { # <pret dir> <make targets> -- then copy <rom>.sym for each built game
    local dir="$1"; shift
    make -C "$dir" -j"$JOBS" RGBDS="$RGBDS_DIR/" "$@" > "$LOGS/pret-$(basename "$dir").log" 2>&1 \
        || die "pret build failed, see $LOGS/pret-$(basename "$dir").log"
}
for n in $PRET_NEEDED; do
    # shellcheck disable=SC2046
    build_pret "$BUILD_ROOT/pret-$n" $(pret_targets "$n")
done
for g in $GAMES; do
    if sym_cached "$g"; then
        echo "  $g.sym (cached for this pret pin and ROM)"
        continue
    fi
    pret="$BUILD_ROOT/pret-$(pret_name "$g")"; out="$(pret_out "$g")"
    built_sha1="$(sha1sum "$pret/$out.gbc" | cut -c1-40)"
    [[ "$built_sha1" == "$(rom_sha1 "$g")" ]] \
        || die "$g: pret build ($built_sha1) does not match the catalogue ROM; .sym would not fit"
    cp "$pret/$out.sym" "$BUILD_ROOT/sym/$g.sym"
    pret_stamp "$g" > "$BUILD_ROOT/sym/$g.sym.stamp"
    echo "  $g.sym (pret build matches the ROM)"
done

# --- 4. gbrecomp ---------------------------------------------------------------
log "4/8 building gbrecomp (host tool)"
cmake -G Ninja -S "$BUILD_ROOT/gb-recompiled" -B "$BUILD_ROOT/gbrecomp-host" -DCMAKE_BUILD_TYPE=Release \
    > "$LOGS/gbrecomp-configure.log" 2>&1 || die "gbrecomp configure failed, see $LOGS/gbrecomp-configure.log"
ninja -C "$BUILD_ROOT/gbrecomp-host" -j"$JOBS" gbrecomp > "$LOGS/gbrecomp-build.log" 2>&1 \
    || die "gbrecomp build failed, see $LOGS/gbrecomp-build.log"
GBRECOMP="$BUILD_ROOT/gbrecomp-host/bin/gbrecomp"
[[ -x "$GBRECOMP" ]] || GBRECOMP="$(find "$BUILD_ROOT/gbrecomp-host" -name gbrecomp -type f -perm -u+x | head -1)"
[[ -x "$GBRECOMP" ]] || die "gbrecomp binary not found"

# --- 5/6. generate + assemble ---------------------------------------------------
# The assembled project is fixed by gbrecomp, the ROM, the .sym, the game shell
# and the assemble scripts. Skip generate + assemble when none of them changed.
gen_stamp() { # <gameId>
    local shell_var="GB_SHELL_COMMIT_$1"
    echo "shell=${!shell_var}"
    sha256sum "$GBRECOMP" "$BUILD_ROOT/roms/$(rom_file "$1")" "$BUILD_ROOT/sym/$1.sym" \
        "$HERE/assemble_project.py" "$HERE/bss_rom_data.py" | cut -c1-64
}
for g in $GAMES; do
    stamp_file="$BUILD_ROOT/gen/$g.stamp"
    if [[ -d "$BUILD_ROOT/proj-$g" && -f "$stamp_file" && "$(cat "$stamp_file")" == "$(gen_stamp "$g")" ]]; then
        log "5-6/8 $g: generated project is up to date"
        continue
    fi
    rm -f "$stamp_file"
    log "5/8 generating $g"
    rm -rf "$BUILD_ROOT/gen/$g"
    mkdir -p "$BUILD_ROOT/gen"
    "$GBRECOMP" --emit-asset-loader --prefix-symbols --symbols "$BUILD_ROOT/sym/$g.sym" \
        -o "$BUILD_ROOT/gen/$g" "$BUILD_ROOT/roms/$(rom_file "$g")" > "$LOGS/gen-$g.log" 2>&1 \
        || die "gbrecomp failed for $g, see $LOGS/gen-$g.log"
    log "6/8 assembling proj-$g"
    python3 -I "$HERE/assemble_project.py" "$BUILD_ROOT/shell-$g" "$BUILD_ROOT/gen/$g" "$BUILD_ROOT/proj-$g" "$g"
    gen_stamp "$g" > "$stamp_file"
done

# --- 7. Windows build -------------------------------------------------------------
mkdir -p "$BUILD_ROOT/scripts"
cp "$HERE/win-vcpkg-bootstrap.bat" "$HERE/win-msvc-build.bat" "$BUILD_ROOT/scripts/"
W_ROOT="$(wslpath -w "$BUILD_ROOT")"
W_VCPKG="$(wslpath -w "$VCPKG_DIR")"
W_SCRIPTS="$(wslpath -w "$BUILD_ROOT/scripts")"
cd "$BUILD_ROOT"   # cmd.exe cannot start in a \\wsl$ directory
# The stamp records what the vcpkg tree was bootstrapped with; any change re-bootstraps.
VCPKG_PORTS="sdl2"
VCPKG_STAMP_WANT="commit=$VCPKG_COMMIT toolset=$MSVC_VCVARS_VER ports=$VCPKG_PORTS"
VCPKG_STAMP="$VCPKG_DIR/.poke-vault-stamp"
if [[ ! -f "$VCPKG_DIR/installed/x64-windows/include/SDL2/SDL.h" || "$(cat "$VCPKG_STAMP" 2>/dev/null)" != "$VCPKG_STAMP_WANT" ]]; then
    log "7/8 vcpkg bootstrap ($VCPKG_STAMP_WANT)"
    rm -f "$VCPKG_STAMP"
    cmd.exe /c "$W_SCRIPTS\\win-vcpkg-bootstrap.bat" "$W_VCPKG" "$VCPKG_COMMIT" "$MSVC_VCVARS_VER" 2>&1 \
        | tee "$LOGS/vcpkg.log" | grep -E "VCPKG_EXIT|error" || true
    grep -q "VCPKG_EXIT=0" "$LOGS/vcpkg.log" || die "vcpkg bootstrap failed, see $LOGS/vcpkg.log"
    printf '%s' "$VCPKG_STAMP_WANT" > "$VCPKG_STAMP"
else
    log "7/8 vcpkg already provisioned at $VCPKG_DIR"
fi
for g in $GAMES; do
    log "7/8 MSVC $MSVC_VCVARS_VER build of $g (GBRT_PV_SPOKE=ON)"
    cmd.exe /c "$W_SCRIPTS\\win-msvc-build.bat" "$g" "$W_ROOT" "$W_VCPKG" "$MSVC_VCVARS_VER" "$MSVC_JOBS" > "$LOGS/msvc-$g.log" 2>&1 || true
    tail -n 2 "$LOGS/msvc-$g.log"
    grep -q "BUILD_EXIT=0" "$LOGS/msvc-$g.log" || die "MSVC build failed for $g, see $LOGS/msvc-$g.log"
done

# --- 8. install -------------------------------------------------------------------
for g in $GAMES; do
    log "8/8 installing $g"
    dst="$INSTALL_ROOT/$g"
    rm -rf "$dst"
    mkdir -p "$dst"
    cp "$BUILD_ROOT/win-$g/$g.exe" "$dst/"
    cp "$BUILD_ROOT/win-$g/"*.dll "$dst/"
    # A missing DLL only shows up as a Windows loader dialog at launch; fail here instead.
    [[ -f "$dst/SDL2.dll" ]] || die "$g: SDL2.dll missing from the build output (vcpkg app-local deploy)"
    # Poke Vault boots the game from the player's ROM installed beside it.
    cp "$BUILD_ROOT/roms/$(rom_file "$g")" "$dst/"
    {
        echo "gameId=$g"
        echo "engine=$GB_ENGINE_REPO@$GB_ENGINE_COMMIT"
        shell_var="GB_SHELL_COMMIT_$g"; echo "shell=${!shell_var}"
        echo "vcpkg=$VCPKG_COMMIT msvc=$MSVC_VCVARS_VER spoke=ON"
        echo "built=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
    } > "$dst/BUILD-INFO.txt"
    ls "$dst" | sed 's/^/  /'
done
log "done: spokes installed under $INSTALL_ROOT"
