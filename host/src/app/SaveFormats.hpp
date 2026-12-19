// Save formats: what the save of each layout looks like, and how a copy of it becomes the
// library's form and back. Everything here works on bytes with the format given: no locks, no
// records, no library.json, no files written. The save library picks the format from its game's
// definition and does the storing itself.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "Catalogue.hpp"
#include "Gen1Save.hpp"

namespace pv::app {

namespace fs = std::filesystem;

// The save formats the library reads. Told from the bytes of a save, not its name.
// Stadium: the 1 Mbit FlashRAM of the Nintendo 64 cartridge. It is only known by its game.
// Gen 3: the 128 KiB flash of a Game Boy Advance cartridge, with mGBA's 16-byte clock footer
// after it for Ruby, Sapphire and Emerald once their clock was stored.
// GameCube: the game's file from its memory card, as a .gci (Dolphin's memory card folder holds one
// per game). Only known by its game.
// Battery: a cartridge's battery-backed save as the core writes it, of any size, kept as it is (no
// reading of its contents, no clock). Only known by its game.
enum class SaveFormat { Unknown, Gen1, GoldSilver, Crystal, Stadium, RubySapphire, Emerald, FireRedLeafGreen, GameCube, Battery };
constexpr size_t kStadiumSaveSize = 0x20000;
// The format of a whole Game Boy save file, with or without a clock block.
SaveFormat detect_format(const std::vector<uint8_t>& file);
// The format of a save layout of games.json ("gen1", "battery", ...); Unknown for "none" and for
// a key that is no layout.
SaveFormat layout_format(const std::string& layout);
// The games whose saves this process knows: each checked game of the catalogue with its save
// layout and its cable (use_link_cables). Set once the catalogue is read, before the library is
// loaded (a store interrupted at the last start is finished by the format of its game). Replaces
// the games set before. Every game of the catalogue counts, installed or not.
void use_game_definitions(const std::vector<CatalogGame>& games);
// The format a game reads and writes, from its definition; Unknown for a game not in the catalogue
// or one with no save ("none").
SaveFormat format_for_game(const std::string& game_id);
// The save layout key of a game in the catalogue; empty for a game that is not in it.
std::string layout_of_game(const std::string& game_id);
// A Nintendo 64 or GameCube game has exactly one save, in its own folder. It is no part of the
// saves folder and never listed, imported, exported, swapped or deleted.
bool own_save_format(SaveFormat f);
bool has_own_save(const std::string& game_id);
// Gold, Silver and Crystal: their cartridge has a clock, kept in a block after the save.
bool gen2_clock_format(SaveFormat f);
// A GameCube memory card file: its 64-byte directory entry and whole 8 KiB blocks.
bool gci_size_ok(size_t size);
// And its block count (big-endian at 0x38) matches its length.
bool gci_blocks_ok(const std::vector<uint8_t>& gci);
// Ruby, Sapphire, Emerald, FireRed and LeafGreen: a Game Boy Advance save.
bool is_gen3_format(SaveFormat f);
// Ruby, Sapphire and Emerald: their cartridge has a clock, kept after the flash.
bool gen3_clock_format(SaveFormat f);
bool gen3_has_clock(const std::string& game_id);

// What a save says about itself.
struct SaveSummary {
    bool has_data = false; // the file holds a save (not empty, blank or never saved)
    bool valid = false;    // its name and play time were read: a Gen 1 to 5 or Trading Card Game save with good checksums
    bool gen1 = false;     // valid, and of Red, Blue or Yellow
    bool gen3 = false;     // valid, and of a Game Boy Advance game: its species are read, its badges not
    // A DS game's save (Diamond to White 2) whose Pokédex is whole: info.owned is read. It is `valid`
    // too when its trainer (name, play time, badges) is read.
    bool ds_dex = false;
    // A save of the Trading Card Game: its name and play time are in `info`, its badges are not.
    // `medals` and `cards` (the album: the cards ever owned) are read instead.
    bool tcg = false;
    int medals = 0, cards = 0;
    // A save of a game the app has no reader for (Pinball, Mystery Dungeon, Ranger, Pokémon mini...):
    // `has_data`, never `valid`, and nothing to check it against, so it is no unreadable save.
    bool plain = false;
    size_t bytes = 0; // the file's size
    gen1::Info info;
};

// Reads a save file of a game with the save layout `layout` (games.json's key: "gen1",
// "diamondpearl", "tcg", ...) and what it says. Only that layout's reader is used: a save of
// another layout is never read as one of its own (a plain battery save may pass Gen 1's one-byte
// checksum by chance), and a layout without a reader gives `has_data` alone.
SaveSummary summarize_file(const fs::path& file, const std::string& layout);
SaveSummary summarize_bytes(std::vector<uint8_t> data, const std::string& layout);
// The same for a file whose game is not known at all: told from its bytes among the Game Boy, Game
// Boy Advance and DS games' own layouts.
SaveSummary summarize_file(const fs::path& file);
SaveSummary summarize_bytes(std::vector<uint8_t> data);
// The Trading Card Game's RAM as the game leaves it when it was started but never saved in: it
// still offers only New Game (the summaries call it no save).
bool tcg_never_saved(const std::vector<uint8_t>& sram);
// What a Trading Card Game save says: the player's name, play time, medals and the cards of the
// album, from the saved game, or from its backup copy when it is not whole (each checked by its byte sum). False, `out`
// unchanged, when neither copy is whole or a value is one the game never writes.
bool read_tcg(const std::vector<uint8_t>& sram, SaveSummary* out);
// The clock file beside a session's working copy (<stem>.rtc), for carts with a clock.
// In the library the clock is part of the save file itself.
fs::path rtc_companion(const fs::path& save_file);

// A save of another size is never given to a game and never kept: it would read it as garbage or
// lose the part that is missing. False with the reason (naming `file`) for a size `format` cannot have.
bool size_fits(SaveFormat format, const fs::path& file, size_t size, std::string* err);

// A file read from disk: whether it is there, whether it could be read, and its bytes.
struct FileBytes {
    bool there = false;
    bool read = false;
    std::vector<uint8_t> bytes;
};
// A file next to a copy (the library's save, a clock file), read the first time a step needs it.
class LazyFile {
public:
    LazyFile() = default;
    explicit LazyFile(fs::path path) : m_path(std::move(path)) {}
    const fs::path& path() const { return m_path; }
    bool exists() const;          // a regular file is there
    const FileBytes& get() const; // read once

private:
    fs::path m_path;
    mutable bool m_done = false;
    mutable FileBytes m_file;
};

// Why a working copy is being turned into the library's form. The steps that differ between them
// are named where they are taken.
enum class CopyPurpose {
    SessionEnd, // the copy a session leaves, at its end
    Recovery,   // the same copy again at the next start, when the host ended while storing it
};

// A session's working copy and what the library knows around it.
struct WorkingCopy {
    std::string save_id;                     // for the log
    SaveFormat format = SaveFormat::Unknown; // of the save's game, from its definition
    CopyPurpose purpose = CopyPurpose::SessionEnd;
    fs::path path; // the copy: its name tells the core's .srm and the EEPROM file (.eep) apart
    // The session put it in a Transfer Pak port. Only a session knows its ports: at the next start
    // this is false and stage_copy alone tells a cartridge.
    bool pak_port = false;
    // It is the stage's copy of a Transfer Pak cartridge (n64::staged_cart, from its path).
    bool stage_copy = false;
    int64_t now = 0;  // the Unix time a clock is read at
    LazyFile library; // the library's save as it is now
    LazyFile clock;   // the clock file beside the copy (rtc_companion)
};

enum class CopyStep {
    Store,   // `data` is what the library keeps
    Nothing, // nothing to store: the library's save stays as it is (`why`, when set, is what to log)
    Refused, // the copy may not be stored (see the reason)
};
// Turns the bytes of a working copy (`data`, read from c.path) into what the library would keep.
CopyStep library_form(const WorkingCopy& c, std::vector<uint8_t>* data, std::string* why);
// At the end of a session only (the next start stores only copies that changed): true when the
// stored copy `data` brings nothing new over the library's save, with what to log in `why`.
bool nothing_new(const WorkingCopy& c, const std::vector<uint8_t>& data, std::string* why);

// A set-aside copy kept as a new save: a Game Boy Advance one only as a whole save, its clock that
// of `now`. The clock set aside with any other copy comes back with it; one that cannot be read
// is noted in `clock_note` and the copy kept without it. False, with the reason, when it is refused.
bool set_aside_form(SaveFormat format, const fs::path& copy, int64_t now, std::vector<uint8_t>* data, std::string* err,
                    std::string* clock_note);

// What a working copy becomes when it is set aside after a crash or a forced turn off. `name`
// stays empty when the copy is moved as it is (with its clock file).
struct AsideForm {
    std::string name;
    std::vector<uint8_t> bytes;
};
// A Nintendo 64 game's .srm is set aside in the library's form; a stage's Gen 2 cartridge under its
// game's name, whole with the library's clock block (from `library`), else named for what it is.
// `game_id` names it.
AsideForm aside_form(SaveFormat format, const std::string& game_id, const fs::path& working, bool stage_copy,
                     const LazyFile& library);

// What a session's working copy is made from the library's save (`data`, read from `library`). A Gen 2
// save is split into the 32 KiB the game reads and, when it has a clock and is no cartridge of a
// stage, Gambatte's clock file (`rtc`, empty: none). A Gen 3 save becomes the flash alone. False with
// the reason when the save does not fit the format.
bool working_form(SaveFormat format, const fs::path& library, const fs::path& working, bool stage_copy, int64_t now,
                  std::vector<uint8_t>* data, std::vector<uint8_t>* rtc, std::string* err);
// Whether a working copy holds anything other than the library's save (clocks aside). `library`
// unread: true unless the copy is a Game Boy Advance flash still erased.
bool differs_from_library(SaveFormat format, std::vector<uint8_t> working, FileBytes library);

// What a file to import is checked against: its size first (a wrong file may be huge), then its bytes.
enum class ImportCheck { Ok, WrongSize, BadChecksum, WrongGame };
// The largest battery save taken in (a DS cartridge's flash is at most 1 MiB, with room for a footer).
constexpr uintmax_t kMaxBatteryImport = 2 * 1024 * 1024;
ImportCheck import_size(SaveFormat format, uintmax_t size, std::string* err);
// The file's bytes as the library keeps them (a 44-byte Gen 2 clock block becomes 48; a Game Boy
// Advance clock footer only for a game with a clock, and only when it can be read).
ImportCheck import_form(SaveFormat format, const std::string& game_id, const std::string& file_name,
                        std::vector<uint8_t>* data, std::string* err);
// A file imported into a Nintendo 64 game's own save (Stadium, Stadium 2, Snap, Puzzle League: each
// keeps it in the cartridge's 128 KiB FlashRAM), told by its name and size, as the library keeps
// it (the FlashRAM in its own byte order):
//   - the core's .srm (kSrmSize: EEPROM, four Controller Paks, SRAM, FlashRAM), under any name: its FlashRAM.
// Refused: WrongGame for a file with no FlashRAM in it (.eep, .sra, .mpk) or an .srm whose FlashRAM is
// still erased; BadChecksum for a FlashRAM file alone (.fla, or any 128 KiB file), which emulators
// write in different byte orders with nothing in it to tell which; WrongSize for any other size.
ImportCheck n64_import_form(const std::string& file_name, std::vector<uint8_t>* data, std::string* err);
// The same check from the name and size alone, before the file is read (Ok: read it).
ImportCheck n64_import_size(const std::string& file_name, uintmax_t size, std::string* err);
// A Nintendo 64 game's own save as it is exported: the core's .srm, which the game runtime and
// other Mupen64Plus builds load as it is.
bool n64_export_form(const fs::path& file, std::vector<uint8_t>* data, std::string* err);

// A memory card file of one of `disc_ids` ("GC6E01"), checked whole.
ImportCheck gci_import_check(const std::vector<uint8_t>& gci, const std::vector<std::string>& disc_ids, std::string* err);

// A backup going back: only a save of this size, for a Game Boy Advance game only a whole one (its
// own clock kept, none for a game without one).
ImportCheck restore_check(SaveFormat format, const fs::path& backup, std::vector<uint8_t>* data, std::string* err);
// A backup from before the clock was part of the save: the cartridge keeps the clock of `current`.
void keep_current_clock(SaveFormat format, const std::vector<uint8_t>& current, std::vector<uint8_t>* data);
// The library's save as it is exported: a Game Boy Advance save as the plain flash, a Nintendo 64
// game's own save as the core's .srm (n64_export_form).
bool export_form(SaveFormat format, const fs::path& file, std::vector<uint8_t>* data, std::string* err);
// Two versions of one save that differ in their clock alone (Gen 2 block or Gen 3 footer).
// `newer_has_clock` tells whether `newer` carries a clock at all.
bool clock_only_differs(const std::vector<uint8_t>& older, const std::vector<uint8_t>& newer, bool* newer_has_clock);

} // namespace pv::app
