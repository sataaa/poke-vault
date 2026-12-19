// The game catalogue (games.json: every supported game, keyed by system and core, with the
// hashes of the accepted dumps) and the cartridges on the shelf: the games found in the
// player's ROMs folder.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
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

// How a game looks on the shelf (games.json "looks", keyed by game id; a row may stand there
// before its game does). Colours are "#RRGGBB", empty when not known: the console's own then.
// A part of a label, in fractions of the label (0,0 top left; 1,1 bottom right): a band runs
// across it from `from` to `to`; a box has its centre and size.
struct LookBand {
    std::string colour;
    double from = 0, to = 1;
};
struct LookBox {
    std::string colour; // empty: none
    double cx = 0.5, cy = 0.5, w = 0, h = 0;
};
struct GameLook {
    std::string shell;     // the real cartridge plastic, or a GameCube disc's face
    std::string back;      // a two-coloured shell's second half, else empty
    std::string band;      // the label's colour band (the app's own colour for the game)
    bool clear = false;    // translucent plastic
    std::string release;   // "YYYY-MM-DD", the first release in the dump's region
    bool main_series = false;
    // The real label as flat colours (no art): its bands top to bottom, where the title stands and
    // in which colour, one block of the mascot's colour, the plastic or strip below the label.
    std::vector<LookBand> label;
    LookBox title, mascot;
    std::string strip;
    // A GameCube game: the disc's printed face, its hub and its logo colour; the case.
    std::string disc_face, disc_hub, disc_logo, case_colour;
    std::string name, short_name, console; // for a game not in the catalogue yet
    std::string confidence;                // how sure the colours are (from the photos, or not)
};
// The colour of the label's widest band ("" without bands): a spine's colour.
std::string main_label_colour(const GameLook& look);
// WCAG contrast of two "#RRGGBB" colours (1 when either is not one).
double colour_contrast(const std::string& a, const std::string& b);
// The colours under the title: the bands across the middle half of its box, and the mascot block
// where the box overlaps it.
std::vector<std::string> colours_under_title(const GameLook& look);
// The ink the title is printed in: the data's title colour where it stands out (3:1) from every
// colour under it; else dark or light, whichever stands out more. Where neither does against all
// of them (a light band beside a dark block), the title stands on a plate of the band's colour
// under its middle. Dark ink under 4.5:1 becomes the deeper dark where that reaches it.
// `outline`: still under 4.5:1, so it gets a thin edge in the other ink.
struct TitleInk {
    std::string colour;
    bool outline = false;
    std::string plate; // empty: none
};
inline constexpr const char* kLabelInkDark = "#3A2A31";
inline constexpr const char* kLabelInkLight = "#FFFFFF";
inline constexpr const char* kLabelInkDeep = "#140E12";
TitleInk title_ink(const GameLook& look);

// A console the shelf has a board for (games.json "consoles", in shelf order).
struct ConsoleInfo {
    std::string id;         // "gb", "gbc", "gba", "n64", "gc", ...
    std::string name;       // "Game Boy Advance"
    std::string short_name; // "GBA"
    std::string form;       // how its games are drawn: "gb", "gba", "n64", "disc", "ds", "mini"
    std::string shell;      // the plain plastic of its games
    bool clear = false;
};

// The cable a game links over (games.json "cable"): the Game Boy cable (Gambatte's, through the
// app's relay), the Game Boy Advance cable (gpSP's, through RetroArch's netplay on this PC), or none.
enum class LinkCable { None, GameBoy, GameBoyAdvance };

struct CatalogGame {
    std::string id, title;
    std::string short_name; // games.json "short": the name on a small label or a spine, when the title's is too long
    std::string platform;   // the system: "gb", "gba", "n64" or "gc"
    std::string console;    // the console it was made for, when it is not the system's own ("gbc"), else empty
    std::string core;       // "gambatte", "mgba", "mupen64plus_next", "dolphin"
    std::string save_layout; // games.json "save": how its save is kept (see save_layouts)
    std::vector<AcceptedRom> accepted;
    std::vector<AcceptedDisc> discs;             // a GameCube game's discs
    std::vector<std::string> gba_port_games;     // games whose cartridge its GBA port (port 2) takes
    std::vector<std::string> transfer_pak_games; // games whose cartridge its Transfer Pak takes
    // games.json "header": what a dump's header says when it is this game, so a dump that is not an
    // accepted one can be named under Not recognised (a hint only: a dump is accepted by its hash).
    // A Game Boy game's title (its start), a Game Boy Advance game's code (three letters), a Nintendo
    // 64 game's image name (its start), a Pokémon mini game's code (three letters).
    std::string header;
    // games.json "playerPatched": the accepted dump is the original with a translation the player
    // applies (never shipped); the unpatched original is told so under Not recognised.
    bool player_patched = false;
    uint64_t own_save_size = 0;                  // its own save (Nintendo 64), 0: none
    // A Super Game Boy enhanced cartridge that starts on mGBA in Super Game Boy mode when no
    // cable is plugged in (Red and Blue only; see super_game_boy_game in PokemonRules).
    bool super_game_boy = false;
    // games.json "cable": "gb" (a Game Boy game) or "gba" (a Game Boy Advance game); absent: none.
    // "cableGroup" names the games it may be joined to (the same group only); it defaults to the
    // cable's own name, so every Game Boy game with a cable links with every other by default.
    LinkCable cable = LinkCable::None;
    std::string cable_group;
    // games.json "cableGroups": {"<group>": {"selfLink": true}}: a Game Boy cable group whose games
    // also link with another copy of themselves (the Trading Card Games: two copies duel and trade).
    // Every game of that group gets it; a Game Boy Advance group never does (noted).
    bool self_link = false;
    GameLook look;    // games.json "looks", with the console's plastic where the game's is not known
    std::string form; // how it is drawn: its console's form ("gb", "gba", "n64", "disc", "ds", "mini")
    // A handheld's game (Game Boy, Game Boy Advance, Pokémon mini or Nintendo DS): a cartridge with
    // saves, drawn on the stage.
    bool handheld() const { return platform == "gb" || platform == "gba" || platform == "mini" || platform == "nds"; }
    bool gba() const { return platform == "gba"; }
    bool mini() const { return platform == "mini"; }
    bool ds() const { return platform == "nds"; }
    bool n64() const { return platform == "n64"; }
    bool gamecube() const { return platform == "gc"; }
    // A game on a TV (Nintendo 64 or GameCube): it runs alone on the stage.
    bool tv() const { return n64() || gamecube(); }
    // A game that runs alone on the stage: a TV game, or a Nintendo DS game (its two screens take the stage).
    bool alone() const { return tv() || ds(); }
};

// A BIOS dump known by its size and hash (the player's own; never shipped).
struct BiosDump {
    uint64_t size = 0;
    std::string sha1; // lower case
    bool known() const { return size != 0 && sha1.size() == 40; }
};
// The genuine Game Boy Advance BIOS. Dolphin's built-in Game Boy Advance needs it to answer a
// GameCube game's link.
using GbaBios = BiosDump;
GbaBios parse_gba_bios(const std::string& games_json);
// The genuine Nintendo DS BIOS, its two halves (ARM7 and ARM9): with both, melonDS DS starts DS
// games on the player's own BIOS instead of its built-in one.
struct DsBios {
    BiosDump arm7, arm9;
    bool known() const { return arm7.known() && arm9.known(); }
};
DsBios parse_ds_bios(const std::string& games_json);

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

// A system and the core that plays it in the game runtime (the Game Boy Color games run on the
// Game Boy's: their console only puts them on their own shelf).
struct Runtime {
    const char* system;
    const char* core;
};
// The runtimes of this version: gb on Gambatte, gba on mGBA, n64 on Mupen64Plus-Next, gc on Dolphin,
// mini (the Pokémon mini) on PokeMini, nds (the Nintendo DS) on melonDS DS.
const std::vector<Runtime>& supported_runtimes();
bool supported_runtime(const std::string& system, const std::string& core);
// The save layouts of this version, by their games.json "save" key: "gen1" (Red, Blue, Yellow),
// "goldsilver", "crystal", "stadium", "n64flash" (a Nintendo 64 cartridge's flash RAM, kept as
// Stadium's is), "rubysapphire", "emerald", "fireredleafgreen", "gamecube",
// "battery" (a cartridge's battery-backed save as the core writes it, any size, kept as it is),
// "tcg" (the Trading Card Game's, kept as "battery" is, its saved game read), "none" (on the shelf, never played: no save), and the DS games whose save holds a Pokédex:
// "diamondpearl", "platinum", "heartgoldsoulsilver", "blackwhite", "black2white2" (kept as "battery" is).
const std::vector<std::string>& save_layouts();
bool known_save_layout(const std::string& key);

// The cable of each game of the process, as the last use_link_cables set it (the save library's
// use_game_definitions sets it with the save layouts). A game it does not know has none.
void use_link_cables(const std::vector<CatalogGame>& games);
LinkCable link_cable_of(const std::string& game_id);
// Whether another game of the catalogue takes the same cable in the same group as `game_id`.
bool link_partner_exists(const std::string& game_id);
// Whether its cable group links a game with a second copy of itself (games.json "cableGroups"
// "selfLink"). A game with neither a partner game nor this has no cable item.
bool link_self(const std::string& game_id);
// The group of games it may be joined to (empty: none).
std::string link_group_of(const std::string& game_id);

// An entry of games.json that does not reach the shelf, and why.
struct LeftOutGame {
    std::string id; // "#<n>" (its place, from 1) when it has no id
    std::string reason;
};
// A dump that is known and is not a game to play (games.json "notGames"): an event distribution
// cartridge, known by its hash, or a game no emulator can play, known by its header. It never
// reaches the shelf: Not recognised names it with its reason.
enum class NotGameReason { EventCart, NeedsVoiceUnit };
struct NotGame {
    std::string label;
    NotGameReason reason = NotGameReason::EventCart;
    uint64_t rom_size = 0;
    std::string rom_sha1; // lower case; empty: known by its header
    std::string system;   // with `header`: "gb", "gba", "n64", "mini" or "nds"
    std::string header;
};
// The reason as kept in the scan ("event", "voice") and back (EventCart for anything else).
const char* not_game_reason_key(NotGameReason r);
NotGameReason not_game_reason_from(const std::string& key);
// games.json "notGames"; rows without a valid SHA-1 or a system and header, or with an unknown
// reason, are left out.
std::vector<NotGame> parse_not_games(const std::string& text);

struct CatalogueRead {
    std::vector<CatalogGame> games;     // the checked games, in file order
    std::vector<LeftOutGame> left_out;  // entries that failed a check
    std::vector<LeftOutGame> notes;     // games kept with a remark (a console the shelf does not know, a port's game dropped)
};
// Reads protocol/games.json and checks every entry before it can reach the shelf or the save
// library. A game is left out, with its reason, when its id is missing, not a valid game id or
// the same as an earlier checked entry's; a dump has no valid SHA-1 or a disc no valid disc ID;
// its system is missing or has no runtime with its core; its save layout is missing or unknown;
// or it accepts no dump or disc, or one an earlier checked entry accepts. A port that names a game
// not in the checked catalogue drops it, with a note. Keys it does not know are ignored. Each game
// gets its look and its console's form.
CatalogueRead read_catalogue(const std::string& text, std::string* err);
// The checked games alone.
std::vector<CatalogGame> parse_games_json(const std::string& text, std::string* err);
// games.json "consoles", in shelf order (the built-in list when it has none).
std::vector<ConsoleInfo> parse_consoles(const std::string& text);
// games.json "looks": every row, keyed by game id, in file order.
std::vector<std::pair<std::string, GameLook>> parse_looks(const std::string& text);
// A game id: lower-case letters and digits only, at most 24 (a hyphen is kept for the saves and
// sessions named after it: "<id>-<n>").
bool valid_game_id(const std::string& id);
// "#RRGGBB" (six hex digits after '#').
bool valid_hex_colour(const std::string& s);
// The console with this id, or one made up from the id (drawn as a Game Boy cartridge).
ConsoleInfo console_info(const std::vector<ConsoleInfo>& consoles, const std::string& id);

// Where a cartridge's ROM is: a file in the ROMs folder, or a file inside a .zip there.
struct RomSource {
    fs::path file;     // in the ROMs folder
    std::string inner; // the file inside the .zip, empty for a loose ROM
    std::string sha1;  // of the ROM itself
};

// The player's own Nintendo DS files found in the ROMs folder, for melonDS DS: both BIOS halves
// (bios7.bin, bios9.bin) and a firmware dump (firmware.bin). They are used only all three together:
// melonDS DS 1.2.0 given the BIOS without a firmware falls back to its built-in BIOS anyway (its log:
// "Falling back to built-in firmware", then "Falling back to FreeBIOS").
struct DsSystemFiles {
    std::optional<RomSource> bios7, bios9, firmware;
    std::string bios7_path, bios9_path, firmware_path; // relative to the ROMs folder, for host.log
    bool native() const { return bios7 && bios9 && firmware; }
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

// Whether RetroAchievements has a set for the dump on the shelf: a cartridge whose accepted dump
// has its hash there (games.json "romMd5"), a disc whose hash it accepts. False only when known not
// to (Stadium's Rev A, Togepi's dump, an American Channel disc): "No achievements for this version".
// A cartridge whose dump is not known yet (no SHA-1) and a disc not hashed yet count as having one.
bool dump_has_achievements(const InstalledGame& g);

// The shelves of the cartridge row: All, and one per console the player has games for. A shelf
// is a console id from games.json ("gb", "gbc", "gba", ...), or "all".
using Shelf = std::string;
inline const Shelf kShelfAll = "all";
// The console a game stands with: its catalogue "console" when it has one, else its system.
Shelf shelf_of(const CatalogGame& game);
// A shelf id as kept in config.json: a short lower-case id, else All.
Shelf clean_shelf_id(const std::string& id);
// The shelf tabs to show: All, then each console with at least one cartridge, in the order of
// `consoles` (consoles not in it after them, as first met). Empty when the cartridges are of one
// console (or none): no tabs then.
std::vector<Shelf> shelf_tabs(const std::vector<InstalledGame>& games, const std::vector<ConsoleInfo>& consoles);
// The shelf shown: the chosen one when it has a tab, else All (the choice itself is kept).
Shelf shown_shelf(const Shelf& chosen, const std::vector<Shelf>& tabs);
// The cartridges on a shelf, as indices into `games`, in shelf order: by console (the order of
// `consoles`), then the main series before the other games, each by release date, then by
// their place in the catalogue.
std::vector<int> shelf_games(const std::vector<InstalledGame>& games, const Shelf& shelf, const std::vector<ConsoleInfo>& consoles);

// "Pokémon Red Version" -> {"Pokémon", "Red"}; text after ':' and a trailing " Version" are dropped.
struct CartLabel {
    std::string kicker, name;
};
CartLabel cart_label(const std::string& title);

} // namespace pv::app
