#!/usr/bin/env bash
# fresh-check.sh -- does docs/building.md alone give a working app? Runs in WSL on a PC that can
# already build Poke Vault.
#
# What it proves: a clone of the repository, built with only the commands of the "Building
# from source" section of docs/building.md (plus a build of link-check, which a player's build
# leaves out), gives a PokeVault.exe that passes the window checks below with your game runtime, ROMs and saves.
# It does not prove anything about a released download, or about a PC without Visual Studio.
#
#   tools/fresh-check.sh build              clone, then run the "Building from source" commands of the clone's docs/building.md
#   tools/fresh-check.sh build --update     the same in the clone that is there, after git pull
#   tools/fresh-check.sh window             PokeVault.exe itself from the fresh install: first start, a
#                                           game over its drawn screen, Red and Blue with a cable, and
#                                           Stadium and Stadium 2 in the game runtime, with an end in the
#                                           middle of storing
#   tools/fresh-check.sh journey            one library through setup on a new root (the game runtime from
#                                           PV_RUNTIME_FROM), Red and Yellow, Gold and Silver traded and in
#                                           battle on the cable, Stadium and Stadium 2 with save A
#   tools/fresh-check.sh verify-untouched   your own app, saves and ROMs are as they were before `build`
#
# Environment (all optional):
#   PV_FRESH        folder of the fresh install   (default $PV_USER_ROOT/build/fresh)
#   PV_USER_ROOT    your own PV_ROOT, only read   (default $PV_ROOT, else /mnt/d/games/poke-vault)
#   PV_REPO_URL, PV_REPO_BRANCH   what to clone   (default this repository on GitHub, its current branch)
#   PV_SAVE_A, PV_SAVE_B   a Red and a Blue save that stand in the Viridian Pokémon Center with the
#                   Pokédex and a party
#                   (default $PV_USER_ROOT/build/reference/saves/{red,blue}_viridian_pc_pokedex.sav)
#   PV_ROMS         your ROMs folder, only read   (default $PV_USER_ROOT/roms)
#   PV_RUNTIME      the game runtime folder, only read (default $PV_USER_ROOT/retroarch); the games of the
#                   journey run from it, so it must be the install that has the firewall rule (journey
#                   needs it set)
#   PV_RUNTIME_FROM for journey: a folder with the pinned archives (RetroArch.7z, RetroArch_cores.7z) or an
#                   unpacked RetroArch, only read; setup installs from it into the journey's own root
#
# `build` runs in a shell with an empty home folder and only the programs of a bare Ubuntu and
# of the packages that docs/building.md names. That is not a new PC: libraries, headers and the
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

# Nothing here may disturb a game you are playing, and nothing of an earlier run may be left.
# A RetroArch of your own is left alone: only one started from this check's folders stops it.
# Poke Vault runs once per user, so any PokeVault.exe would keep the fresh one from starting.
refuse_while_running() {
    local list fresh_win
    # tasklist.exe can hang for minutes while a big compile runs; Get-Process answers in seconds.
    list="$(timeout 300 powershell.exe -NoProfile -NonInteractive -Command \
        'Get-Process | ForEach-Object { $_.ProcessName + "|" + $_.Path }' | tr -d '\r')" \
        || die "cannot list the running programs"
    [[ -n "$list" ]] || die "the list of running programs is empty"
    if grep -qi '^PokeVault|' <<< "$list"; then die "PokeVault.exe is running. Close it and start this again."; fi
    fresh_win="$(win "$FRESH")"
    if grep -i '^retroarch|' <<< "$list" | cut -d'|' -f2- | grep -qiF "$fresh_win\\"; then
        die "a retroarch.exe from $fresh_win is still running (from an earlier check). Close it and start this again."
    fi
}

# --- the window

LINK_CHECK="$FRESH/build/link-check/link-check.exe"

window() { # the real PokeVault.exe on a desktop nobody sees, each check with an empty data folder
    local out="$EVIDENCE/window" name
    [[ -x "$LINK_CHECK" ]] || die "no $LINK_CHECK: run build first"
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
    local rt=(--save-a "$(win "$SAVE_A")" --save-b "$(win "$SAVE_B")" --runtime-dir "$(win "$RUNTIME")" --roms "$(win "$ROMS")")
    # Red's window over its drawn screen; Red and Blue with a cable between them.
    check embed embed "${rt[@]}"
    check cable cable "${rt[@]}"
    # Stadium in the game runtime; then the app ended between storing Stadium's own save and Red's.
    check n64 n64 "${rt[@]}"
    check n64-interrupt n64-interrupt "${rt[@]}"
    # Stadium 2 with Red, then Gold (gen2\gold_party_clock.sav beside the Red save).
    check n64-2 n64-2 "${rt[@]}"
    log "PASS: window checks; pictures in $out"
    play_test
}

journey() { # one library through every leg; a new root each time (journey-1, journey-2, ...)
    local from="${PV_RUNTIME_FROM:-}" n=1 own
    [[ -x "$LINK_CHECK" ]] || die "no $LINK_CHECK: run build first"
    [[ -n "${PV_RUNTIME:-}" ]] || die "set PV_RUNTIME to the game runtime that has the firewall rule (the journey's games run from it)"
    [[ -f "$RUNTIME/retroarch.exe" ]] || die "$RUNTIME has no retroarch.exe"
    [[ -n "$from" && -d "$from" ]] || die "set PV_RUNTIME_FROM to a folder with the game runtime's archives"
    [[ -d "$ROMS" ]] || die "no ROMs folder $ROMS"
    [[ -f "$SAVE_A" ]] || die "no save A $SAVE_A"
    # Your own app folder is never a journey's root nor written to.
    own="$(realpath -m "$USER_ROOT/app")"
    [[ "$(realpath -m "$FRESH")/" != "$own/"* ]] || die "PV_FRESH is inside your own app folder $own"
    refuse_while_running
    while [[ -e "$FRESH/journey-$n" ]]; do n=$((n + 1)); done
    log "journey in $(win "$FRESH/journey-$n")"
    "$LINK_CHECK" journey --app "$(win "$FRESH/app")" --root "$(win "$FRESH/journey-$n")" --runtime-from "$(win "$from")" \
        --runtime-dir "$(win "$RUNTIME")" --roms "$(win "$ROMS")" --save-a "$(win "$SAVE_A")" \
        | tr -d '\r' || { log "FAIL: journey, see $FRESH/journey-$n/evidence"; return 1; }
}

play_test() { # play-test.bat for the checks by hand, with a data folder of its own
    rm -rf "$FRESH/play-test-data"
    mkdir -p "$FRESH/play-test-data/PokeVault"
    printf '{"version":1,"profileName":"Tester"}' > "$FRESH/play-test-data/PokeVault/config.json"
    printf '%s\r\n' '@echo off' \
        'rem The fresh install with a data folder of its own. Your own library is not used.' \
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

# The section of docs/building.md that is run.
SECTIONS=("## Building from source")
readme_section() { # [heading]
    awk -v want="${1:-${SECTIONS[0]}}" '/^## /{on = ($0 == want)} on' "$CLONE/docs/building.md"
}
readme_commands() { # <heading>: its only `sh` block
    readme_section "$1" | awk '/^ *```sh$/{on = 1; n++; next} /^ *```$/{on = 0} on {sub(/^ +/, ""); print} END {exit n != 1}'
}
readme_packages() { local s; for s in "${SECTIONS[@]}"; do readme_section "$s" | sed -n 's/^ *sudo apt install //p'; done; }

# A folder with links to every program of a bare Ubuntu and of the packages docs/building.md names.
make_shell() {
    local bin="$1" name target packages
    rm -rf "$bin" && mkdir -p "$bin"
    packages="$(readme_packages)"
    [[ -n "$packages" ]] || die "docs/building.md names no packages"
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
    # What cmd.exe needs to start.
    env -i HOME="$FRESH_HOME" USER="$USER" LANG=C.UTF-8 TERM=dumb \
        PATH="$FRESH_HOME/.local/bin:$FRESH/shell:/mnt/c/Windows/System32" \
        WSL_INTEROP="${WSL_INTEROP:-}" WSL_DISTRO_NAME="${WSL_DISTRO_NAME:-}" \
        PV_ROOT="$FRESH" bash -c "cd '$CLONE' && $1"
}

build() {
    local url branch commands line begin took section update=0
    for line in "$@"; do
        case "$line" in
            --update) update=1 ;;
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
        for line in home build app shell; do
            [[ ! -e "$FRESH/$line" ]] || die "$FRESH/$line is there already. Delete it for a fresh build, or use build --update."
        done
        mkdir -p "$FRESH_HOME"
        log "cloning $url, branch $branch"
        git clone -q --branch "$branch" "$url" "$CLONE"
    fi
    log "commit $(git -C "$CLONE" log -1 --format='%H %s')"
    make_shell "$FRESH/shell"
    for section in "${SECTIONS[@]}"; do
        commands="$(readme_commands "$section")" || die "docs/building.md must have one sh block under $section"
        while read -r line; do
            [[ -n "$line" ]] || continue
            log "$ $line"
            begin=$SECONDS
            in_shell "$line" < /dev/null || { log "FAILED after $(((SECONDS - begin) / 60)) min: $line"; return 1; }
            took=$((SECONDS - begin))
            log "done in $((took / 60)) min $((took % 60)) s: $line"
        done <<< "$commands"
    done

    # What docs/building.md promises: the app.
    [[ -f "$FRESH/app/PokeVault.exe" ]] || { log "FAIL: no PokeVault.exe"; return 1; }
    # The window step needs link-check, which a player's build leaves out.
    log "$ PV_LINK_CHECK=1 PV_SKIP_TESTS=1 tools/host-build/build.sh"
    in_shell 'PV_LINK_CHECK=1 PV_SKIP_TESTS=1 tools/host-build/build.sh' < /dev/null || { log "FAILED: the build of link-check"; return 1; }
    log "PASS: built and installed from $(git -C "$CLONE" rev-parse HEAD); $(du -sh "$FRESH" | cut -f1) in $FRESH"
}

case "${1:-}" in
    build|window|journey|verify-untouched) step="$1"; shift ;;
    *) sed -n '2,/^set -euo pipefail/{/^set -euo/!p}' "${BASH_SOURCE[0]}"; exit 2 ;;
esac
mkdir -p "$EVIDENCE"
"${step//-/_}" "$@" 2>&1 | tee -a "$EVIDENCE/$step.log"
