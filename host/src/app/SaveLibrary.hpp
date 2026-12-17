// The save library: the only module that creates save records, grants save
// locks and writes library.json (the installed-game index, the save records
// and the locks). Games never see a canonical save: each session gets a
// working copy, and the library commits it back atomically.
#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "Catalogue.hpp"
#include "Gen1Save.hpp"
#include "../platform/Fs.hpp"
#include "Paths.hpp"
#include "RomScan.hpp"

namespace pv::app {

struct SaveRecord {
    std::string id;            // "<gameId>" for a cartridge's first save, then "<gameId>-<n>"
    std::string game_id;       // fixed at creation: decides the ROM everywhere
    std::string file;          // file name under saves/, or under gamedata/<gameId>/ for a Nintendo 64 game
    std::string last_played;   // "YYYY-MM-DD HH:MM", empty if never committed
    std::string created;       // "YYYY-MM-DD HH:MM", empty for saves older than the save library
    std::string imported_from; // file name it was imported from, if it was
    bool deleted = false;      // deleted: no file, only its backups remain
    std::string deleted_at;    // "YYYY-MM-DD HH:MM"
    // It was played linked (a Game Boy Advance game on the link core, achievements off). Only the
    // fact is kept, for the record: it changes nothing for achievements afterwards. A save
    // restored from its backups, recovered from a set-aside copy or brought back keeps it.
    bool linked = false;
    // The save layout of its game when the record was made or last seen with its game ("stadium",
    // "gen1", ...); empty in an older library.json until the game is seen. It keeps the save where
    // it is while its game is not in the catalogue.
    std::string layout;
};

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
// the games set before.
void use_game_definitions(const std::vector<CatalogGame>& games);
// The format a game reads and writes, from its definition; Unknown for a game not in the catalogue
// or one with no save ("none").
SaveFormat format_for_game(const std::string& game_id);
// The save layout key of a game in the catalogue; empty for a game that is not in it.
std::string layout_of_game(const std::string& game_id);
// A Nintendo 64 game has exactly one save, in its own folder. It is no part of the
// saves folder and never listed, imported, exported, swapped or deleted.
bool has_own_save(const std::string& game_id);
// A GameCube memory card file: its 64-byte directory entry and whole 8 KiB blocks.
bool gci_size_ok(size_t size);
// And its block count (big-endian at 0x38) matches its length.
bool gci_blocks_ok(const std::vector<uint8_t>& gci);
// Ruby, Sapphire, Emerald, FireRed and LeafGreen: a Game Boy Advance save.
bool is_gen3_format(SaveFormat f);
// Ruby, Sapphire and Emerald: their cartridge has a clock, kept after the flash.
bool gen3_has_clock(const std::string& game_id);

// What a save says about itself.
struct SaveSummary {
    bool has_data = false; // the file holds a save (not empty, blank or never saved)
    bool valid = false;    // it is a Gen 1, Gen 2 or Gen 3 save with good checksums
    bool gen1 = false;     // valid, and of Red, Blue or Yellow
    bool gen3 = false;     // valid, and of a Game Boy Advance game: its species are read, its badges not
    gen1::Info info;
};

// Reads any save file (a backup, a set-aside copy) and what it says.
SaveSummary summarize_file(const fs::path& file);
// The same for bytes already read.
SaveSummary summarize_bytes(std::vector<uint8_t> data);
// The clock file beside a session's working copy (<stem>.rtc), for carts with a clock.
// In the library the clock is part of the save file itself.
fs::path rtc_companion(const fs::path& save_file);

struct BackupInfo {
    fs::path path;
    std::string when; // "YYYY-MM-DD HH:MM:SS", from the file name
};

// A working copy set aside after a crash or a forced turn off.
struct QuarantinedCopy {
    fs::path dir;  // quarantine/<instance>-<time>/
    fs::path file; // the copy inside it
    std::string save_id, game_id;
    std::string when; // "YYYY-MM-DD HH:MM" from INFO.txt, may be empty
};

// Result of an edit of the library.
enum class SaveEdit {
    Ok,
    NoSuchSave,
    WrongGame,   // the save belongs to another game, or an import has another game's format,
                 // or the game has one save of its own
    Locked,      // a running game holds the save (or the save in that cartridge)
    InCartridge, // delete: the save is in a cartridge
    WrongSize,   // import: not the size of a Game Boy save
    BadChecksum, // import: the save data does not add up
    Unreadable,  // the file could not be read
    WriteFailed, // see err
    NoData,      // export: the save has no data yet
};

// What moving the saves folder did.
struct SavesMove {
    bool busy = false;                 // refused: a game is using a save
    bool same_folder = false;          // nothing to do: that is already the saves folder
    int moved = 0;                     // save files now in the new folder
    int moved_backups = 0;             // backup files now under the new folder's backups/
    std::vector<fs::path> backups;     // files that were already there, renamed so nothing is lost
    std::vector<fs::path> left_behind; // originals that were copied but could not be deleted
};

// One save of a running session and where its working copy is.
struct SaveUse {
    std::string save_id;
    fs::path working;
    int port = 0; // 1-4: in the Transfer Pak of this port, 0: the save of the game itself
};

// Result of storing the saves of a session.
struct CommitResult {
    bool ok = true;
    std::string failed_save;                // the save that stopped it
    std::string error;
    std::vector<std::string> not_restored;  // saves that kept their new bytes although the whole failed
    // Every file was stored, but library.json could not be written afterwards (see metadata_error).
    // The saves are stored all the same; the next start stores the same copies again if it finds
    // them still marked as being stored.
    bool metadata_pending = false;
    std::string metadata_error;
    // The files were left half stored and could not be stored again: the saves keep their locks
    // and their working copies, and the next start finishes the set.
    bool waiting = false;
};

// Result of locking the saves of a session.
enum class LockResult {
    Ok,
    InUse,       // another game holds one of them, or one is named twice
    NoSuchSave,  // one has no record, or was deleted
    NotRecorded, // library.json could not be written, so nothing is locked (see err)
    Waiting,     // one was left half stored and waits for the next start to finish it
};

// Writes library.json: the file and its whole text. Returns false with err set when it cannot.
using MetadataWriter = std::function<bool(const fs::path& file, const std::string& text, std::string* err)>;

class Json;

struct SaveLock {
    std::string instance_id;
    std::string working; // UTF-8 path of the session working copy
    bool storing = false; // it is being stored together with the others of its session
    bool waiting = false; // (not on disk) left half stored: kept until the next start finishes it
};

class SaveLibrary {
public:
    static constexpr int kBackupsKept = 10;

    // `write_metadata` writes library.json; by default atomically, through a temporary file.
    explicit SaveLibrary(DataPaths paths, MetadataWriter write_metadata = {});

    // Loads library.json. Locks still present belong to a host that did not
    // shut down cleanly: their working copies are quarantined (never
    // committed) and the locks dropped. Returns the quarantine paths.
    std::vector<fs::path> load(std::string* err);

    // Records the installed games and makes sure each cartridge holds a save record.
    void set_installed(const std::vector<InstalledGame>& games);

    // The last scan of the ROMs folder, kept so the shelf is there at once on the next start and
    // unchanged files are not read again.
    void set_rom_scan(const std::string& folder, const std::vector<RomEntry>& files);
    std::vector<RomEntry> rom_scan(std::string* folder) const;

    std::string cartridge_save(const std::string& game_id) const;
    std::optional<SaveRecord> record(const std::string& save_id) const;
    fs::path canonical_path(const std::string& save_id) const;
    bool has_save_data(const std::string& save_id) const;
    // Reads the canonical save and what it says (name, badges, play time).
    SaveSummary summarize(const std::string& save_id) const;
    // Changes every time a save file, a record or a cartridge changes, so the
    // UI knows when to read the saves again.
    uint64_t revision() const { return m_revision.load(); }

    // The saves of one game (deleted ones left out), oldest first.
    std::vector<SaveRecord> saves_for_game(const std::string& game_id) const;
    // Deleted saves of one game that still have backups.
    std::vector<SaveRecord> deleted_saves(const std::string& game_id) const;

    // A new, empty save that goes straight into the game's cartridge. The save
    // that was in it stays in the library.
    SaveEdit create_save(const std::string& game_id, std::string* new_id, std::string* err);
    // A new, empty save of the game in no cartridge (a second copy of a running game starts on it:
    // the cartridge keeps the save the first copy is using).
    SaveEdit create_loose_save(const std::string& game_id, std::string* new_id, std::string* err);
    // Takes back a save just made that never ran: gone from the library with no trace (no deleted
    // entry). Refused once it holds bytes or has backups (WrongGame, `err` says so), or is in use or
    // in a cartridge.
    SaveEdit discard_new_save(const std::string& save_id, std::string* err);
    // A copy of `file` as a new save in the game's cartridge. It must be a save
    // in the game's format with a good checksum: 32 KiB, and for Gen 2 also with
    // the clock block emulators append (44 or 48 bytes, stored as 48); for Gen 3
    // 128 KiB, or 128 KiB and mGBA's 16-byte clock footer (kept for Ruby,
    // Sapphire and Emerald, dropped for FireRed and LeafGreen). Nothing is
    // created when it is refused.
    SaveEdit import_save(const std::string& game_id, const fs::path& file, std::string* new_id, std::string* err);
    // A GameCube game's memory card file (.gci) replaces the game's own save: it must be a whole
    // file (its block count matches its length) whose game code and maker are those of one of
    // `disc_ids` ("GC6E01"). Refused while the save is in use. The bytes it had become its newest
    // backup first (`backup`: that file, empty when it had none). Nothing changes when it is refused.
    SaveEdit import_own_save(const std::string& game_id, const fs::path& file, const std::vector<std::string>& disc_ids,
                             std::string* err, fs::path* backup = nullptr);
    // Writes the canonical bytes to `dest`. Allowed while the save is in use. A Gen 3 save is
    // written as the plain 128 KiB flash, without its clock.
    SaveEdit export_save(const std::string& save_id, const fs::path& dest, std::string* err);
    // Records that the save was played linked (see SaveRecord::linked). Never taken back.
    bool mark_linked(const std::string& save_id, std::string* err);
    // Puts `save_id` in the game's cartridge. Moves no files.
    SaveEdit swap(const std::string& game_id, const std::string& save_id);
    // Deletes a save that is in no cartridge and not in use. Its bytes become
    // its newest backup first; its backups stay restorable as a new save. `backup`: the backup
    // file that holds its bytes now (empty: it had none).
    SaveEdit delete_save(const std::string& save_id, std::string* err, fs::path* backup = nullptr);
    // Takes a deletion back: the save returns under its own id, in no cartridge, with the bytes of
    // `backup` (what delete_save named), or with no data when `backup` is empty.
    SaveEdit undelete(const std::string& save_id, const fs::path& backup, std::string* err);
    // Whether "Put in cartridge" can still be taken back: the cartridge holds `named` (the save
    // that was put in) and `previous` is still there to go back in.
    bool swap_undoable(const std::string& game_id, const std::string& named, const std::string& previous) const;

    // Backups: <saves folder>/backups/<saveId>/<time>.sav, the newest kBackupsKept per save.
    // Of a Nintendo 64 game: gamedata/<gameId>/backups/<time>.sav.
    fs::path backups_dir(const std::string& save_id) const;
    // Copies the canonical save to a new backup, unless it is identical to the
    // newest backup (or there is nothing to back up). Drops the oldest beyond kBackupsKept.
    bool backup_before_session(const std::string& save_id, std::string* err);
    // Newest first.
    std::vector<BackupInfo> list_backups(const std::string& save_id) const;
    // Replaces the canonical save with `backup`, after backing up the current
    // save, so the restore can itself be undone.
    SaveEdit restore_backup(const std::string& save_id, const fs::path& backup, std::string* err);
    // A deleted save's backup becomes a new save of the same game (not put in a cartridge).
    SaveEdit restore_deleted(const std::string& save_id, const fs::path& backup, std::string* new_id,
                             std::string* err);

    // Set-aside working copies of this game's saves, newest first.
    std::vector<QuarantinedCopy> list_quarantined(const std::string& game_id) const;
    // Keeps a set-aside copy as a new save of its game (never overwriting a
    // save) and removes it from quarantine/.
    SaveEdit recover_quarantined(const fs::path& dir, std::string* new_id, std::string* err);

    // Locks one save: true only when it is locked and the lock is in library.json.
    bool acquire(const std::string& save_id, const std::string& instance_id, const fs::path& working);
    // Locks every save or none, with one write of library.json. A lock that is not on disk is no
    // lock: a host that ended early would not find its working copy again. `refused` gets the save
    // that is in use or missing, and stays empty when library.json could not be written (see err).
    LockResult acquire_all(const std::vector<SaveUse>& uses, const std::string& instance_id, std::string* refused,
                           std::string* err);
    // Gives saves back. A save left half stored (see commit_all) keeps its lock until the next start.
    void release(const std::string& save_id);
    void release_all(const std::vector<SaveUse>& uses);
    bool is_locked(const std::string& save_id) const;
    // A save, or any save of a session, left half stored and waiting for the next start.
    bool store_waiting(const std::string& save_id) const;
    bool store_waiting_in(const std::string& instance_id) const;

    // Puts a copy of the canonical save at `working`. With no canonical save,
    // makes sure no file is there, so the game starts fresh. A Gen 2 save is
    // split into what the game reads: the 32 KiB save RAM and, when the save has
    // a clock, Gambatte's .rtc beside it. A Gen 3 save becomes the 128 KiB flash
    // mGBA reads (its clock is the computer's); a clock footer that cannot be read
    // refuses the copy.
    bool prepare_working_copy(const std::string& save_id, const fs::path& working, std::string* err);
    // True if `working` exists and its bytes differ from the canonical save (clock aside).
    bool differs_from_canonical(const std::string& save_id, const fs::path& working) const;
    // Atomically replaces the canonical save with the working copy, with the
    // clock from its .rtc (either form) appended for a Gen 2 save, and the clock
    // footer of now for Ruby, Sapphire and Emerald.
    bool commit(const std::string& save_id, const fs::path& working, std::string* err);
    // The same for every save of a session, all or none: a trade changes two of them. Nothing is
    // written before every copy was read and checked, and no save keeps new bytes when one fails.
    // A copy from a Transfer Pak must be there and be a whole Gen 1 save with a good checksum.
    // Two or more files are replaced only once library.json says they are being stored; when that
    // cannot be written, nothing is replaced. When a file could not be put back after a failure
    // (not_restored), the whole set is stored again from the checked copies; when that fails too,
    // the mark and the locks stay (waiting) and the next start finishes the set.
    CommitResult commit_all(const std::vector<SaveUse>& uses,
                            const platform::ReplaceStep& replace = platform::replace_with_temporary);
    // Moves the working copy aside, under quarantine/; the canonical save is untouched.
    // Returns the new path, or empty if there was nothing to keep.
    fs::path quarantine(const std::string& save_id, const std::string& instance_id, const fs::path& working,
                        std::string* err);

    // Makes `new_dir` the saves folder and moves every save file and backup there. A file
    // of the same name already in `new_dir` is first renamed to
    // <name>.backup-<time>.sav, so nothing is overwritten. `store_choice` runs
    // once the files are in place (it records the new folder in config.json);
    // if it fails, or any step before it does, everything is put back as it
    // was. Refused while any save is locked.
    bool move_saves(const fs::path& new_dir, const std::function<bool()>& store_choice, SavesMove* out,
                    std::string* err);
    fs::path saves_folder() const;

    // The data root and its fixed folders. The saves folder can change: ask saves_folder().
    const DataPaths& paths() const { return m_paths; }

    // The Unix time the clock conversions use (the system clock unless set, for tests).
    void set_unix_clock(std::function<int64_t()> now) { m_now = std::move(now); }
    // Changes how library.json is written (tests make it fail). Empty: the default.
    void set_metadata_writer(MetadataWriter write_metadata) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_write_metadata = std::move(write_metadata);
    }
    int64_t unix_now() const;

private:
    bool persist_locked(std::string* err = nullptr);
    bool release_locked(const std::string& save_id);
    fs::path canonical_locked(const SaveRecord& r) const;
    // The save is in gamedata/<gameId>/ (a game with one save of its own), not the saves folder:
    // by its game's definition, else by the layout kept in the record, else where its file is.
    bool own_folder_locked(const SaveRecord& r) const;
    // Edits of saves of a game the catalogue does not have are refused: their saves stay as they are.
    bool refuse_missing_game(const std::string& game_id, std::string* err) const;
    fs::path backups_dir_locked(const std::string& save_id) const;
    bool read_working_copy(const SaveRecord& r, const SaveUse& use, bool must_exist, std::vector<uint8_t>* data,
                           std::string* err) const;
    bool check_size(const SaveRecord& r, const fs::path& file, size_t size, std::string* err) const;
    std::string next_id_locked(const std::string& game_id) const;
    bool in_cartridge_locked(const std::string& save_id) const;
    bool backup_bytes_locked(const std::string& save_id, const std::vector<uint8_t>& data, std::string* err);
    SaveEdit add_save_locked(const std::string& game_id, const std::vector<uint8_t>* data,
                             const std::string& imported_from, bool into_cartridge, std::string* new_id,
                             std::string* err, bool linked = false);
    std::set<std::string> finish_storing_locked(const Json& locks);
    void fold_old_clocks_locked();
    void touch() { m_revision++; }
    fs::path quarantine_locked(const std::string& save_id, const std::string& instance_id, const fs::path& working,
                               std::string* err);

    DataPaths m_paths;
    mutable std::mutex m_mutex;
    std::vector<std::string> m_installed; // game ids
    std::string m_rom_folder;              // the scanned ROMs folder
    std::vector<RomEntry> m_rom_files;     // and its files
    std::map<std::string, SaveRecord> m_saves;
    std::map<std::string, std::string> m_cartridges; // game id -> save id
    std::map<std::string, SaveLock> m_locks;         // save id -> lock
    std::atomic<uint64_t> m_revision{1};
    std::function<int64_t()> m_now;
    MetadataWriter m_write_metadata;
};

} // namespace pv::app
