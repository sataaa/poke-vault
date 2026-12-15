// The game catalogue (games.json: every supported game, keyed by system and core, with the
// hashes of the accepted dumps) and the cartridges on the shelf: the games found in the
// player's ROMs folder.
#pragma once

#include <cstdint>
#include <filesystem>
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
    std::string rom_md5;    // lower case, empty if unknown: the ROM's hash at RetroAchievements
};

struct CatalogGame {
    std::string id, title;
    std::string platform;   // the system: "gb", "gba" or "n64"
    std::string core;       // "gambatte", "mgba", "mupen64plus_next"
    std::vector<AcceptedRom> accepted;
    std::vector<std::string> transfer_pak_games; // games whose cartridge its Transfer Pak takes
    uint64_t own_save_size = 0;                  // its own save (Nintendo 64), 0: none
    // A Super Game Boy enhanced cartridge that starts on mGBA in Super Game Boy mode when no
    // cable is plugged in (Red and Blue only; see super_game_boy_game).
    bool super_game_boy = false;
    // A handheld's game (Game Boy or Game Boy Advance): a cartridge with saves, drawn on the stage.
    bool handheld() const { return platform == "gb" || platform == "gba"; }
    bool gba() const { return platform == "gba"; }
    bool n64() const { return platform == "n64"; }
};

// Parses protocol/games.json. Entries without an id or an accepted dump are dropped; keys it
// does not know are ignored.
std::vector<CatalogGame> parse_games_json(const std::string& text, std::string* err);

// Where a cartridge's ROM is: a file in the ROMs folder, or a file inside a .zip there.
struct RomSource {
    fs::path file;     // in the ROMs folder
    std::string inner; // the file inside the .zip, empty for a loose ROM
    std::string sha1;  // of the ROM itself
};

// A cartridge on the shelf.
struct InstalledGame {
    CatalogGame game;
    RomSource source;            // in the ROMs folder (empty in some tests)
    bool folder_missing = false; // the ROMs folder is not there now: shown greyed, not playable
};

// "Pokémon Red Version" -> {"Pokémon", "Red"}; text after ':' and a trailing " Version" are dropped.
struct CartLabel {
    std::string kicker, name;
};
CartLabel cart_label(const std::string& title);

} // namespace pv::app
