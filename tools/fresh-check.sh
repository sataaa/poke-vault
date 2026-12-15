#!/usr/bin/env bash
# fresh-check.sh -- does the README alone give a working app, and does one save survive the
# whole trip? Runs in WSL on a PC that can already build Poke Vault.
#
#   tools/fresh-check.sh build              clone, then run the "Build everything" commands of the clone's README
#   tools/fresh-check.sh build --update     the same in the clone that is there, after git pull
#   tools/fresh-check.sh build --recomp     also the paused "Recompiled games" builds (hours; only for the
#                                           recompiled games, which nothing else needs); --update works with it
#   tools/fresh-check.sh journey [SEED]     link-check journey three times in a row, with the fresh install
#                                           (needs build --recomp)
#   tools/fresh-check.sh window             PokeVault.exe itself: first start, two linked games, Stadium, and
#                                           Stadium in the game runtime with an end in the middle of storing
#                                           (needs build --recomp)
#   tools/fresh-check.sh verify-untouched   your own app, saves and ROMs are as they were before `build`
#
# Environment (all optional):
#   PV_FRESH        folder of the fresh install   (default $PV_USER_ROOT/build/fresh)
#   PV_USER_ROOT    your own PV_ROOT, only read   (default $PV_ROOT, else /mnt/d/games/poke-vault)
#   PV_REPO_URL, PV_REPO_BRANCH   what to clone   (default this repository on GitHub, its current branch)
#   PV_SAVE_A, PV_SAVE_B   a Red and a Blue save that stand in the Viridian Pokémon Center with the
#                   Pokédex and one Charmander, Blue's at level 6, Red's bag empty and one Potion
#                   in its item PC
#                   (default $PV_USER_ROOT/build/reference/saves/{red,blue}_viridian_pc_pokedex.sav)
#   PV_ROMS         your ROMs folder, only read   (default $PV_USER_ROOT/roms)
#   PV_RUNTIME      the game runtime folder, only read (default $PV_USER_ROOT/retroarch)
#
# `build` runs in a shell with an empty home folder and only the programs of a bare Ubuntu and
# of the packages that the README names. Without --recomp it never builds a recompiled game. That is not a new PC: libraries, headers and the
# Visual Studio components that are installed here are still there.
# Everything is written below PV_FRESH; evidence\ has the logs, lists and pictures.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)"
REPO="$(cd "$HERE/.." && pwd -P)"
USER_ROOT="$(realpath -m "${PV_USER_ROOT:-${PV_ROOT:-/mnt/d/games/poke-vault}}")"
FRESH="$(realpath -m "${PV_FRESH:-$USER_ROOT/build/fresh}")"
EVIDENCE="$FRESH/evidence"
FRESH_HOME="$FRESH/home"
CLONE="$FRESH_HOME/poke-vault"
SAVE_A="${PV_SAVE_A:-$USER_ROOT/build/reference/saves/red_viridian_pc_pokedex.sav}"
SAVE_B="${PV_SAVE_B:-$USER_ROOT/build/reference/saves/blue_viridian_pc_pokedex.sav}"
ROMS="${PV_ROMS:-$USER_ROOT/roms}"
RUNTIME="${PV_RUNTIME:-$USER_ROOT/retroarch}"
cd / # cmd.exe cannot start in a Linux folder it has no drive letter for, and says so every time

log() { printf '\n[fresh-check] %s\n' "$*"; }
die() { printf '[fresh-check] ERROR: %s\n' "$*" >&2; exit 2; }
win() { wslpath -w "$1"; }

# Nothing here may disturb a game you are playing.
refuse_while_running() {
    local list exe
    # tasklist.exe can hang for minutes while a big compile runs; Get-Process answers in seconds.
    list="$(timeout 300 powershell.exe -NoProfile -NonInteractive -Command '(Get-Process).ProcessName' | tr -d '\r')" \
        || die "cannot list the running programs"
    [[ -n "$list" ]] || die "the list of running programs is empty"
    for exe in PokeVault.exe $(python3 -I -c 'import json,sys; print(*(g["exe"] for g in json.load(open(sys.argv[1]))["games"] if g.get("exe")))' "$REPO/protocol/games.json"); do
        if grep -qixF "${exe%.exe}" <<< "$list"; then die "$exe is running. Close it and start this again."; fi
    done
}

# --- the trip of one save, and the window

LINK_CHECK="$FRESH/build/link-check/link-check.exe"
RECOMP_MARK="$FRESH/recomp-built"
need_recomp() { [[ -f "$RECOMP_MARK" ]] || die "this needs the recompiled games: run build --recomp first (paused builds, hours)"; }

journey() { # [SEED]: three journeys in a row, each with an empty data folder
    local seed="${1:-$(date +%s)}" n data out passed=0
    [[ $seed =~ ^[0-9]+$ ]] || die "SEED must be a number"
    need_recomp
    [[ -x "$LINK_CHECK" ]] || die "no $LINK_CHECK: run build first"
    refuse_while_running
    for n in 1 2 3; do
        data="$FRESH/journey/data-$n" out="$EVIDENCE/journey-$n"
        rm -rf "$data" "$out" # this step's own folders from an earlier run
        mkdir -p "$data"
        log "journey $n of 3, seed $((seed + n))"
        if "$LINK_CHECK" journey --install-root "$(win "$FRESH/app")" --data-dir "$(win "$data")" --save-a "$(win "$SAVE_A")" \
            --save-b "$(win "$SAVE_B")" --out "$(win "$out")" --seed "$((seed + n))" | tr -d '\r'; then
            passed=$((passed + 1))
        else
            log "FAIL: journey $n, see $out"
            return 1
        fi
    done
    log "PASS: $passed journeys in a row; evidence in $EVIDENCE/journey-{1,2,3}"
}

window() { # the real PokeVault.exe on a desktop nobody sees, with copies of the last journey's data folder
    local from="$FRESH/journey/data-3" out="$EVIDENCE/window" name
    need_recomp
    [[ -f "$from/PokeVault/library.json" ]] || die "no data folder of a journey in $from: run journey first"
    refuse_while_running
    rm -rf "$FRESH/window" "$out"
    mkdir -p "$out"
    check() { # <folder name> <case and options>...
        name="$1"
        shift
        mkdir -p "$FRESH/window/$name"
        log "window $*"
        "$LINK_CHECK" window "$@" --app "$(win "$FRESH/app")" --data-dir "$(win "$FRESH/window/$name")" --out "$(win "$out")" \
            | tr -d '\r' || { log "FAIL: window $*, see $out"; return 1; }
    }
    check onboarding onboarding
    check link link --from "$(win "$from")" --roms "$(win "$ROMS")"
    check stadium stadium --from "$(win "$from")" --roms "$(win "$ROMS")" --runtime-dir "$(win "$RUNTIME")"
    # Stadium in the game runtime; then the app ended between storing Stadium's own save and Red's.
    local rt=(--save-a "$(win "$SAVE_A")" --save-b "$(win "$SAVE_B")" --runtime-dir "$(win "$RUNTIME")" --roms "$(win "$ROMS")")
    check n64 n64 "${rt[@]}"
    check n64-interrupt n64-interrupt "${rt[@]}"
    # Stadium 2 with Red, then Gold (gen2\gold_party_clock.sav beside the Red save).
    check n64-2 n64-2 "${rt[@]}"
    log "PASS: window checks; pictures in $out"
    play_test "$from"
}

play_test() { # <data folder>: play-test.bat for the checks by hand, with a copy of the test saves
    rm -rf "$FRESH/play-test-data"
    mkdir -p "$FRESH/play-test-data"
    cp -r "$1/PokeVault" "$FRESH/play-test-data/"
    rm -rf "$FRESH/play-test-data/PokeVault/logs"
    printf '{"version":1,"profileName":"Tester"}' > "$FRESH/play-test-data/PokeVault/config.json"
    printf '%s\r\n' '@echo off' \
        'rem The fresh install with a copy of the test saves. Your own library is not used.' \
        'set "LOCALAPPDATA=%~dp0play-test-data"' \
        'start "" "%~dp0app\PokeVault.exe"' > "$FRESH/play-test.bat"
    log "for the checks by hand: $(win "$FRESH/play-test.bat")"
}

# --- your own files

user_folders() {
    local data saves
    data="$(wslpath -u "$(cd /mnt/c && cmd.exe /c 'echo %LOCALAPPDATA%' 2>/dev/null | tr -d '\r')")/PokeVault"
    printf '%s\n' "$USER_ROOT/app" "$USER_ROOT/roms" "$data"
    if [[ -f "$data/config.json" ]]; then
        saves="$(python3 -I -c 'import json,sys; print(json.load(open(sys.argv[1], encoding="utf-8")).get("savesDir") or "")' "$data/config.json")"
        if [[ -n "$saves" ]]; then wslpath -u "$saves"; fi
    fi
}
list_user_files() { # <output>: size, time and hash of every file, and every folder
    local folder
    : > "$1"
    user_folders > "$1.folders"
    while read -r folder; do
        [[ -d "$folder" ]] || { echo "absent $folder" >> "$1"; continue; }
        find "$folder" -type d -printf 'folder %p\n' | sort >> "$1"
        find "$folder" -type f -print0 | sort -z | while IFS= read -r -d '' f; do
            printf '%s %s %s\n' "$(stat -c '%s %y' "$f")" "$(sha256sum < "$f" | cut -c1-64)" "$f"
        done >> "$1"
    done < "$1.folders"
}

verify_untouched() {
    [[ -f "$EVIDENCE/user-files-before.txt" ]] || die "there is no list from before: run build first"
    list_user_files "$EVIDENCE/user-files-after.txt"
    if diff "$EVIDENCE/user-files-before.txt" "$EVIDENCE/user-files-after.txt" > "$EVIDENCE/user-files.diff"; then
        log "PASS: $(grep -vc '^folder' "$EVIDENCE/user-files-after.txt") files in $(paste -sd' ' "$EVIDENCE/user-files-after.txt.folders") are as before"
    else
        cat "$EVIDENCE/user-files.diff"
        log "FAIL: your files changed since $(stat -c %y "$EVIDENCE/user-files-before.txt") (the times above say when)"
        return 1
    fi
}

# --- the build

# A section of the README: "Build everything", or with --recomp also "Recompiled games (paused, optional)".
SECTIONS=("## Build everything")
readme_section() { # [heading]
    awk -v want="${1:-${SECTIONS[0]}}" '/^## /{on = ($0 == want)} on' "$CLONE/README.md"
}
readme_commands() { # <heading>: its only `sh` block
    readme_section "$1" | awk '/^ *```sh$/{on = 1; n++; next} /^ *```$/{on = 0} on {sub(/^ +/, ""); print} END {exit n != 1}'
}
readme_packages() { local s; for s in "${SECTIONS[@]}"; do readme_section "$s" | sed -n 's/^ *sudo apt install //p'; done; }

# A folder with links to every program of a bare Ubuntu and of the README's packages.
make_shell() {
    local bin="$1" name target packages
    rm -rf "$bin" && mkdir -p "$bin"
    packages="$(readme_packages)"
    [[ -n "$packages" ]] || die "the README names no packages"
    # shellcheck disable=SC2086
    {
        dpkg-query -W -f '${Package} ${Essential}\n' | awk '$2 == "yes" {print $1}'
        apt-cache depends --recurse --installed --no-{recommends,suggests,conflicts,breaks,replaces,enhances} $packages | grep '^[a-z0-9]'
    } | sort -u > "$EVIDENCE/shell-packages.txt"
    xargs dpkg -L < "$EVIDENCE/shell-packages.txt" 2>/dev/null | grep -E '^(/usr)?/s?bin/[^/]+$' | sort -u | while read -r target; do
        [[ -x "$target" && ! -d "$target" ]] && ln -sf "$target" "$bin/"
    done
    # cc, c++, awk and others are chosen by the package system.
    for target in /usr/bin/* /usr/sbin/*; do
        name="$(basename "$target")"
        if [[ -L "$target" && "$(readlink "$target")" == /etc/alternatives/* && -e "$bin/$(basename "$(readlink -f "$target")")" ]]; then
            ln -sf "$target" "$bin/$name"
        fi
    done
    ln -sf "$(command -v wslpath)" "$bin/wslpath" # part of WSL
    ls "$bin" > "$EVIDENCE/shell-programs.txt"
}
in_shell() { # <command line>
    # What cmd.exe needs to start, and no packages that vcpkg kept from an earlier build.
    env -i HOME="$FRESH_HOME" USER="$USER" LANG=C.UTF-8 TERM=dumb \
        PATH="$FRESH_HOME/.local/bin:$FRESH/shell:/mnt/c/Windows/System32" \
        WSL_INTEROP="${WSL_INTEROP:-}" WSL_DISTRO_NAME="${WSL_DISTRO_NAME:-}" \
        VCPKG_BINARY_SOURCES=clear WSLENV=VCPKG_BINARY_SOURCES \
        PV_ROOT="$FRESH" bash -c "cd '$CLONE' && $1"
}

build() {
    local url branch commands line begin took g want section update=0 recomp=0
    for line in "$@"; do
        case "$line" in
            --update) update=1 ;;
            --recomp) recomp=1; SECTIONS+=("## Recompiled games (paused, optional)") ;;
            *) die "unknown option $line" ;;
        esac
    done
    refuse_while_running
    url="${PV_REPO_URL:-$(git -C "$REPO" remote get-url origin)}"
    branch="${PV_REPO_BRANCH:-$(git -C "$REPO" branch --show-current)}"
    [[ -n "$branch" ]] || die "no branch is checked out here; set PV_REPO_BRANCH"
    if [[ -n "$(git -C "$REPO" status --porcelain --untracked-files=no)" || -n "$(git -C "$REPO" log --oneline '@{u}..HEAD' 2>/dev/null)" ]]; then
        log "note: this folder has changes that are not pushed; the fresh build uses what is on $url"
    fi
    mkdir -p "$EVIDENCE"
    if [[ ! -f "$EVIDENCE/user-files-before.txt" ]]; then
        log "listing your own files"
        list_user_files "$EVIDENCE/user-files-before.tmp"
        rm "$EVIDENCE/user-files-before.tmp.folders"
        mv "$EVIDENCE/user-files-before.tmp" "$EVIDENCE/user-files-before.txt"
    fi
    if [[ $update == 1 ]]; then
        git -C "$CLONE" pull -q --ff-only || die "cannot update $CLONE"
    else
        for line in home build app roms shell; do
            [[ ! -e "$FRESH/$line" ]] || die "$FRESH/$line is there already. Delete it for a fresh build, or use build --update."
        done
        mkdir -p "$FRESH_HOME"
        log "cloning $url, branch $branch"
        git clone -q --branch "$branch" "$url" "$CLONE"
        mkdir -p "$FRESH/roms"
        if [[ $recomp == 1 ]]; then # only the recompiled games are built from ROMs
            log "copying your ROM zips"
            compgen -G "$USER_ROOT/roms/*.zip" >/dev/null || die "no ROM zips in $USER_ROOT/roms"
            cp "$USER_ROOT"/roms/*.zip "$FRESH/roms/"
        fi
    fi
    log "commit $(git -C "$CLONE" log -1 --format='%H %s')"
    make_shell "$FRESH/shell"
    rm -f "$RECOMP_MARK"
    for section in "${SECTIONS[@]}"; do
        if readme_section "$section" | grep -q 'pipx install cmake'; then
            in_shell 'pipx install cmake' || die "pipx install cmake failed"
            in_shell 'cmake --version' | head -1
        fi
        commands="$(readme_commands "$section")" || die "the README must have one sh block under $section"
        while read -r line; do
            [[ -n "$line" ]] || continue
            log "$ $line"
            begin=$SECONDS
            in_shell "$line" < /dev/null || { log "FAILED after $(((SECONDS - begin) / 60)) min: $line"; return 1; }
            took=$((SECONDS - begin))
            log "done in $((took / 60)) min $((took % 60)) s: $line"
        done <<< "$commands"
    done

    # What the README promises: the app, and with --recomp every game, from the pinned commits.
    [[ -f "$FRESH/app/PokeVault.exe" ]] || { log "FAIL: no PokeVault.exe"; return 1; }
    if [[ $recomp != 1 ]]; then
        log "PASS: built and installed from $(git -C "$CLONE" rev-parse HEAD) without recompiled games; $(du -sh "$FRESH" | cut -f1) in $FRESH"
        return 0
    fi
    for g in $(python3 -I -c 'import json,sys; print(*(g["id"] for g in json.load(open(sys.argv[1]))["games"] if g.get("exe")))' "$CLONE/protocol/games.json"); do
        if [[ "$g" == pokestadium ]]; then want="$(. "$CLONE/tools/stadium-build/pins.env" && echo "game=$STADIUM_REPO@$STADIUM_COMMIT")"
        else want="$(. "$CLONE/tools/gb-build/pins.env" && echo "engine=$GB_ENGINE_REPO@$GB_ENGINE_COMMIT")"; fi
        grep -qxF "$want" "$FRESH/app/games/$g/BUILD-INFO.txt" || { log "FAIL: $g is not installed from $want"; return 1; }
        echo "  $g: $want"
    done
    touch "$RECOMP_MARK"
    log "PASS: built and installed from $(git -C "$CLONE" rev-parse HEAD); $(du -sh "$FRESH" | cut -f1) in $FRESH"
}

case "${1:-}" in
    build|journey|window|verify-untouched) step="$1"; shift ;;
    *) sed -n '2,/^set -euo pipefail/{/^set -euo/!p}' "${BASH_SOURCE[0]}"; exit 2 ;;
esac
mkdir -p "$EVIDENCE"
"${step//-/_}" "$@" 2>&1 | tee -a "$EVIDENCE/$step.log"
