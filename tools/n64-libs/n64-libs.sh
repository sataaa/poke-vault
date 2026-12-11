# n64-libs.sh -- sourced by the N64 game builds (tools/stadium-build,
# tools/stadium2-build) after their own pins.env.
#
# Expects from the caller: GAME_PINS (path of the game's pins.env), the
# functions log, die, fetch_pin, submodules, stamped, stamp, retry, and the
# variables SRC, STAMPS, BUILD_ROOT.

N64_LIBS_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)"
N64_LIBS_PINS="$N64_LIBS_DIR/pins.env"
N64_SHARED_LIBS=(N64ModernRuntime rt64)
N64_ENGINE_SUBMODULES=(lib/ELFIO lib/fmt lib/rabbitizer lib/sljit lib/tomlplusplus)

# The names a pins file sets (VAR=...), one per line.
pin_names() { sed -n 's/^[[:space:]]*\(export[[:space:]]\+\)\{0,1\}\([A-Za-z_][A-Za-z0-9_]*\)=.*/\2/p' "$1" | sort -u; }

# Stops when the game's pins.env sets a variable of the shared file.
n64_check_pins() {
    local dup
    dup="$(comm -12 <(pin_names "$GAME_PINS") <(pin_names "$N64_LIBS_PINS") | head -n 1)"
    if [[ -n "$dup" ]]; then
        die "$dup is set in both $GAME_PINS and $N64_LIBS_PINS: the shared N64 library pins live only in the second"
    fi
}

# Puts the recompiler checkout in $SRC/n64recomp and the shared libraries in
# $SRC/lib/<name>, each at its pin. A library is put together beside the old one
# and only what differs is copied over, so unchanged files keep their times.
n64_fetch_libs() {
    if [[ ! -d "$SRC/n64recomp/.git" ]] || ! stamped n64recomp "$N64RECOMP_COMMIT"; then
        rm -rf "$SRC/n64recomp"
        fetch_pin "$N64RECOMP_REPO" "$N64RECOMP_COMMIT" "$SRC/n64recomp"
        submodules "$SRC/n64recomp" "${N64_ENGINE_SUBMODULES[@]}"
        stamp n64recomp "$N64RECOMP_COMMIT"
    fi
    local lib repo_var commit_var want new nested
    for lib in "${N64_SHARED_LIBS[@]}"; do
        repo_var="LIB_REPO_$lib"; commit_var="LIB_COMMIT_$lib"
        want="${!repo_var}@${!commit_var} engine=$N64RECOMP_COMMIT"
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
                # Its nested recompiler must be the one that generates the game's C.
                nested="$(git -C "$new" ls-tree HEAD N64Recomp | awk '{print $3}')"
                [[ "$nested" == "$N64RECOMP_COMMIT" ]] \
                    || die "the runtime at ${!commit_var} builds N64Recomp $nested, but N64RECOMP_COMMIT is $N64RECOMP_COMMIT"
                rm -rf "$new/N64Recomp"
                fetch_pin "$N64RECOMP_REPO" "$N64RECOMP_COMMIT" "$new/N64Recomp"
                submodules "$new/N64Recomp" "${N64_ENGINE_SUBMODULES[@]}" ;;
        esac
        mkdir -p "$SRC/lib/$lib"
        rsync -rlc --delete "$new/" "$SRC/lib/$lib/" || die "cannot copy $lib into place"
        rm -rf "$BUILD_ROOT/lib.new"
        stamp "lib-$lib" "$want"
    done
}

# n64_gen_rsp <toml>...: recompiles the RSP microcode the .toml files describe
# (paths relative to $SRC) with RSPRecomp, into the files they name under $SRC.
# Every toml must read the ROM from inside $SRC.
n64_gen_rsp() {
    local exe="$BUILD_ROOT/win-recompiler/RSPRecomp.exe" toml out
    [[ -f "$exe" ]] || die "RSPRecomp.exe is missing from $BUILD_ROOT/win-recompiler"
    for toml in "$@"; do
        [[ -f "$SRC/$toml" ]] || die "the fork has no $toml"
        out="$(cmd.exe /c "$(wslpath -w "$exe")" "$(wslpath -w "$SRC/$toml")" < /dev/null 2>&1)" \
            || die "RSPRecomp failed on $toml: $out"
        echo "  $toml"
    done
}

# Lines for BUILD-INFO.txt.
n64_build_info() {
    echo "n64recomp=$N64RECOMP_REPO@$N64RECOMP_COMMIT"
    local lib repo_var commit_var
    for lib in "${N64_SHARED_LIBS[@]}"; do
        repo_var="LIB_REPO_$lib"; commit_var="LIB_COMMIT_$lib"
        echo "$lib=${!repo_var}@${!commit_var}"
    done
}
