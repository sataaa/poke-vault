// The game catalogue (games.json: every supported game, keyed by system and core, with the
// hashes of the accepted dumps) and the cartridges on the shelf: a game found in the
// player's ROMs folder, plus its recompiled build when one is installed under the install
// root (one folder per game id, each with its exe, a copy of the ROM and a BUILD-INFO.txt).
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace pv::app {

namespace fs = std::filesystem;

// One accepted dump of a game: the file in the dump set's .zip, and the .zip itself.
struct AcceptedRom {
    std::string label;      // "Pokemon - Red Version (USA, Europe) (SGB Enhanced)"
    std::string zip_sha256; // of the dump set's .zip, empty if unknown
    uint64_t rom_size = 0;
    std::string rom_sha1;   // lower case
};

struct CatalogGame {
    std::string id, title;
    std::string platform;   // the system: "gb" or "n64"
    std::string core;       // "gambatte", "mupen64plus_next"
    std::string exe, rom_file; // its recompiled build, empty when there is none
    std::vector<AcceptedRom> accepted;
    std::vector<std::string> transfer_pak_games; // games whose cartridge its Transfer Pak takes
    uint64_t own_save_size = 0;                  // its own save (Nintendo 64), 0: none
};

// Parses protocol/games.json. Entries without an id or an accepted dump are dropped; `exe`
// and `romFile` are only there for games with a recompiled build.
std::vector<CatalogGame> parse_games_json(const std::string& text, std::string* err);

// Parses BUILD-INFO.txt: one key=value per line; a line may hold several
// space-separated key=value pairs. Blank lines and '#' comments are ignored.
std::map<std::string, std::string> parse_build_info(const std::string& text);

// Where a cartridge's ROM is: a file in the ROMs folder, or a file inside a .zip there.
struct RomSource {
    fs::path file;     // in the ROMs folder
    std::string inner; // the file inside the .zip, empty for a loose ROM
    std::string sha1;  // of the ROM itself
};

// A cartridge on the shelf.
struct InstalledGame {
    CatalogGame game;
    RomSource source;            // in the ROMs folder; empty file for a build-only entry (tests, tools)
    bool folder_missing = false; // the ROMs folder is not there now: shown greyed, not playable
    // Its recompiled build, when one is installed (until the game runtime plays this system).
    fs::path install_dir;
    fs::path exe;
    fs::path rom; // the build's own copy of the ROM
    std::map<std::string, std::string> build_info;
    bool has_build() const { return !exe.empty(); }
};

struct ScanResult {
    std::vector<InstalledGame> games; // in games.json order
    std::vector<std::string> skipped; // one human-readable reason per skipped folder
};

// A folder counts as an installed build only if its name is a catalogue id, it
// holds a BUILD-INFO.txt whose gameId matches, and the catalogue exe and ROM exist.
ScanResult scan_install_root(const fs::path& root, const std::vector<CatalogGame>& catalog);

// "Pokémon Red Version" -> {"Pokémon", "Red"}; text after ':' and a trailing " Version" are dropped.
struct CartLabel {
    std::string kicker, name;
};
CartLabel cart_label(const std::string& title);

} // namespace pv::app
