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

// One GameCube disc of a game, known by the game ID and revision in its header (read by
// DolphinTool). `ra_hash` is the hash RetroAchievements accepts for it; empty when it accepts
// none of this disc's dumps (the game then plays with achievements off).
struct AcceptedDisc {
    std::string label;   // "Pokemon Colosseum (USA)"
    std::string disc_id; // "GC6E01"
    int revision = -1;   // -1: any
    std::string ra_hash; // lower case, 32 hex digits, or empty
    int ra_game = 0;
};

struct CatalogGame {
    std::string id, title;
    std::string platform;   // the system: "gb", "gba", "n64" or "gc"
    std::string console;    // the console it was made for, when it is not the system's own ("gbc"), else empty
    std::string core;       // "gambatte", "mgba", "mupen64plus_next", "dolphin"
    std::vector<AcceptedRom> accepted;
    std::vector<AcceptedDisc> discs;             // a GameCube game's discs
    std::vector<std::string> gba_port_games;     // games whose cartridge its GBA port (port 2) takes
    std::vector<std::string> transfer_pak_games; // games whose cartridge its Transfer Pak takes
    uint64_t own_save_size = 0;                  // its own save (Nintendo 64), 0: none
    // A Super Game Boy enhanced cartridge that starts on mGBA in Super Game Boy mode when no
    // cable is plugged in (Red and Blue only; see super_game_boy_game).
    bool super_game_boy = false;
    // A handheld's game (Game Boy or Game Boy Advance): a cartridge with saves, drawn on the stage.
    bool handheld() const { return platform == "gb" || platform == "gba"; }
    bool gba() const { return platform == "gba"; }
    bool n64() const { return platform == "n64"; }
    bool gamecube() const { return platform == "gc"; }
    // A game on a TV (Nintendo 64 or GameCube): it runs alone on the stage.
    bool tv() const { return n64() || gamecube(); }
};

// The genuine Game Boy Advance BIOS (the player's own dump; never shipped). Dolphin's built-in
// Game Boy Advance needs it to answer a GameCube game's link.
struct GbaBios {
    uint64_t size = 0;
    std::string sha1; // lower case
};
GbaBios parse_gba_bios(const std::string& games_json);

// The game whose disc has this game ID in its header (the entry with the same revision when
// there is one), or null.
const CatalogGame* game_by_disc(const std::vector<CatalogGame>& catalog, const std::string& disc_id, int revision,
                                const AcceptedDisc** disc = nullptr);
// Whether RetroAchievements accepts this disc hash for the game.
bool disc_ra_accepted(const CatalogGame& game, const std::string& ra_hash);
// A disc's standing with RetroAchievements: its hash computed and accepted, computed and not
// accepted, or not computed (DolphinTool failed: it is computed again at the next start).
enum class DiscRa { Accepted, NotAccepted, Unknown };
DiscRa disc_ra_state(const CatalogGame& game, const std::string& ra_hash);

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
    RomSource source;            // in the ROMs folder (empty in some tests); a GameCube disc: the disc file
    std::string disc_id;         // a GameCube disc: its game ID ("GC6E01")
    std::string ra_hash;         // a GameCube disc: its RetroAchievements hash, empty when unknown
    bool ra_accepted() const { return !ra_hash.empty() && disc_ra_accepted(game, ra_hash); }
    DiscRa ra_state() const { return disc_ra_state(game, ra_hash); }
    bool folder_missing = false; // the ROMs folder is not there now: shown greyed, not playable
};

// The shelves of the cartridge row: one per console the player has games for, and All.
enum class Shelf { All, GameBoy, GameBoyColor, GameBoyAdvance, Nintendo64, GameCube };
constexpr int kShelfCount = 6;
// The console a game stands with: its catalogue "console" when it has one, else its system.
Shelf shelf_of(const CatalogGame& game);
// As stored in config.json: "all", "gb", "gbc", "gba", "n64", "gc". Unknown: All.
const char* shelf_id(Shelf s);
Shelf shelf_from_id(const std::string& id);
// The shelf tabs to show: All, then each console with at least one cartridge, in a fixed order.
// Empty when the cartridges are of one console (or none): no tabs then.
std::vector<Shelf> shelf_tabs(const std::vector<InstalledGame>& games);
// The shelf shown: the chosen one when it has a tab, else All (the choice itself is kept).
Shelf shown_shelf(Shelf chosen, const std::vector<Shelf>& tabs);
// The cartridges on a shelf, as indices into `games`, in order.
std::vector<int> shelf_games(const std::vector<InstalledGame>& games, Shelf shelf);

// "Pokémon Red Version" -> {"Pokémon", "Red"}; text after ':' and a trailing " Version" are dropped.
struct CartLabel {
    std::string kicker, name;
};
CartLabel cart_label(const std::string& title);

} // namespace pv::app
