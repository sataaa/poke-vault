// The installed-game catalogue: which games exist (games.json), and which of
// them are built and installed under the install root (one folder per game id,
// each with its exe, the player's ROM and a BUILD-INFO.txt).
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace pv::app {

namespace fs = std::filesystem;

// The size of a Nintendo 64 game's own save: the 1 Mbit FlashRAM of the cartridge.
constexpr uint32_t kN64SaveSize = 0x20000;

struct CatalogGame {
    std::string id, title, platform, exe, rom_file;
    uint32_t save_size = 0;                     // a Nintendo 64 game's own save, in bytes
    std::vector<std::string> transfer_pak_games; // a Nintendo 64 game: the games whose cartridges its Transfer Pak takes
};

// Parses protocol/games.json. Entries missing id/exe/romFile are dropped, and so is
// a Nintendo 64 entry whose saveSize is not kN64SaveSize (named in *err).
std::vector<CatalogGame> parse_games_json(const std::string& text, std::string* err);

// Parses BUILD-INFO.txt: one key=value per line; a line may hold several
// space-separated key=value pairs. Blank lines and '#' comments are ignored.
std::map<std::string, std::string> parse_build_info(const std::string& text);

struct InstalledGame {
    CatalogGame game;
    fs::path install_dir;
    fs::path exe;
    fs::path rom; // the player's ROM, copied in by the install step
    std::map<std::string, std::string> build_info;
};

struct ScanResult {
    std::vector<InstalledGame> games; // in games.json order
    std::vector<std::string> skipped; // one human-readable reason per skipped folder
};

// A folder counts as an installed game only if its name is a catalogue id, it
// holds a BUILD-INFO.txt whose gameId matches, and the catalogue exe and ROM exist.
ScanResult scan_install_root(const fs::path& root, const std::vector<CatalogGame>& catalog);

// "Pokémon Red Version" -> {"Pokémon", "Red"}; text after ':' and a trailing " Version" are dropped.
struct CartLabel {
    std::string kicker, name;
};
CartLabel cart_label(const std::string& title);

} // namespace pv::app
