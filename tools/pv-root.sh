# pv-root.sh -- sourced by the build scripts: where games, builds and the app go.
#
# PV_ROOT is one folder on a Windows drive, with roms/ (your ROM zips), build/
# (everything that is downloaded, generated or compiled) and app/ (the installed app).
PV_ROOT_IS_SET="${PV_ROOT:+1}"
PV_ROOT="$(realpath -m -- "${PV_ROOT:-/mnt/d/games/poke-vault}")"

# The compilers run on Windows and reach every file by its drive letter.
pv_on_windows_drive() { # <absolute path>
    [[ "$1/" =~ ^/mnt/[a-z]/ && "$(wslpath -w "${1:0:6}" 2>/dev/null)" =~ ^[A-Za-z]: ]]
}
pv_refuse() {
    echo "ERROR: $* Set PV_ROOT to a folder on a Windows drive, such as /mnt/c/poke-vault (see docs/building.md)." >&2
    exit 2
}
if [[ -n "$PV_ROOT_IS_SET" ]]; then
    pv_on_windows_drive "$PV_ROOT" || pv_refuse "PV_ROOT=$PV_ROOT is not on a Windows drive that exists."
    [[ "$PV_ROOT" != *[[:space:]]* ]] || pv_refuse "PV_ROOT=$PV_ROOT has a space in it, which the disassemblies cannot be built with."
fi
