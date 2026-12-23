// The save library: the only module that creates save records, grants save
// locks and writes library.json (the installed-game index, the save records
// and the locks). Games never see a canonical save: each session gets a
// working copy, and the library commits it back atomically. What a save of each
// format looks like, and how a copy becomes the library's form, is in SaveFormats.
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
#include "../platform/Fs.hpp"
#include "Paths.hpp"
#include "RomScan.hpp"
#include "SaveFormats.hpp"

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
    // The event gifts traded into it (EventGift::id): each is given once per save. Kept as `linked` is.
    std::vector<std::string> gifts;
    // The save layout of its game when the record was made or last seen with its game ("stadium",
    // "gen1", ...); empty in an older library.json until the game is seen. It keeps the save where
    // it is while its game is not in the catalogue.
    std::string layout;
};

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
    WriteFailed, // see err; nothing changed
    NotUndone,   // see err: the change failed and the save from before could not be put back in its place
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
    // A move that failed and could not put the new folder back as it was. The saves are all in the old
    // folder; both lists empty: everything is back.
    struct Renamed {
        fs::path file, was; // where the file that was there is now, and its own name
    };
    std::vector<Renamed> still_renamed;
    std::vector<fs::path> copies_left; // copies of the saves that could not be removed
    bool undone() const { return still_renamed.empty() && copies_left.empty(); }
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
    // One more is there after a change that could not be finished, until a later one or a session is.
    static constexpr int kBackupsShown = kBackupsKept + 1;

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
    // The save layout a save is read by: its game's, or the one its record kept when the catalogue
    // no longer has the game (empty: neither is known).
    std::string layout_of_save(const std::string& save_id) const;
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
    // created when it is refused. A Nintendo 64 game has one save of its own: the file replaces it,
    // as import_own_save does, and `new_id` is that save.
    SaveEdit import_save(const std::string& game_id, const fs::path& file, std::string* new_id, std::string* err);
    // A file replaces a game's own save. A GameCube game's memory card file (.gci) must be a whole
    // file (its block count matches its length) whose game code and maker are those of one of
    // `disc_ids` ("GC6E01"). A Nintendo 64 game's must be the core's .srm or a FlashRAM file
    // (n64_import_form: WrongSize, WrongGame or BadChecksum with the reason otherwise; `disc_ids`
    // unused). Refused while the save is in use. The bytes it had become its newest backup first
    // (`backup`: that file, empty when it had none). Nothing changes when it is refused.
    SaveEdit import_own_save(const std::string& game_id, const fs::path& file, const std::vector<std::string>& disc_ids,
                             std::string* err, fs::path* backup = nullptr);
    // Writes the canonical bytes to `dest`. Allowed while the save is in use. A Gen 3 save is
    // written as the plain 128 KiB flash, without its clock.
    SaveEdit export_save(const std::string& save_id, const fs::path& dest, std::string* err);
    // Records that the save was played linked (see SaveRecord::linked). Never taken back.
    bool mark_linked(const std::string& save_id, std::string* err);
    // Records that an event gift was traded into the save (see SaveRecord::gifts). Never taken back.
    bool mark_gift(const std::string& save_id, const std::string& gift_id, std::string* err);
    // A gift the running game has taken: its save gets the mark once it is stored (settle_gifts). Until
    // then has_gift says so, and a working copy that is set aside instead keeps the mark with it.
    void expect_gift(const std::string& save_id, const std::string& gift_id);
    // The session has ended: `stored`, its save (with the gift in it) is the library's now, and is marked.
    void settle_gifts(const std::string& save_id, bool stored);
    // The save has the gift, or the game running on it does.
    bool has_gift(const std::string& save_id, const std::string& gift_id) const;
    // Puts `save_id` in the game's cartridge. Moves no files.
    SaveEdit swap(const std::string& game_id, const std::string& save_id);
    // Deletes a save that is in no cartridge and not in use. Its bytes become
    // its newest backup first; its backups stay restorable as a new save. `backup`: the backup
    // file that holds its bytes now (empty: it had none). Ok with `err` set: deleted, but the file it
    // names could not be removed.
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

    // The slow part of a move to `new_dir`, for a worker: copies every save and backup there under a
    // temporary name. move_saves() then takes the copies that still match. `go_on(done, total)` is
    // asked before each file; false stops and removes the copies, those of an earlier call too.
    void copy_ahead(const fs::path& new_dir, const std::function<bool(int, int)>& go_on) const;
    // Makes `new_dir` the saves folder and moves every save file and backup there. A file
    // of the same name already in `new_dir` is first renamed to
    // <name>.backup-<time>.sav, so nothing is overwritten. `store_choice` runs
    // once the files are in place (it records the new folder in config.json);
    // if it fails, or any step before it does, everything is put back as it
    // was, and what could not be is in `out`. Refused while any save is locked.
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
    // The working copy of one save of a session as format steps see it.
    WorkingCopy working_copy(const SaveRecord& r, const fs::path& working, CopyPurpose purpose, bool pak_port) const;
    std::string next_id_locked(const std::string& game_id) const;
    bool in_cartridge_locked(const std::string& save_id) const;
    // The import of `data` (checked) as the game's own save, its bytes before kept as a backup.
    SaveEdit replace_own_save(const std::string& game_id, const std::vector<uint8_t>& data, const fs::path& file,
                              std::string* err, fs::path* backup);
    // A backup in two steps, as the change it is for can still fail. The first only adds a file, unless
    // the newest backup holds these bytes already (or all but the clock), and changes or drops none of
    // those there; the second, once the change is stored, drops the oldest beyond kBackupsKept. Without
    // the second every version stays, the added one too.
    struct BackupAdded {
        fs::path file;       // written here; empty when the newest backup holds these bytes already
        fs::path replaces;   // the newest backup before it, when only its clock differs: `file` takes its place
    };
    bool add_backup_locked(const std::string& save_id, const std::vector<uint8_t>& data, BackupAdded* added, std::string* err);
    void settle_backups_locked(const std::string& save_id, const BackupAdded& added);
    fs::path newest_backup_locked(const std::string& save_id) const;
    // `marks`: the save it comes from, whose linked and gifts marks it keeps.
    SaveEdit add_save_locked(const std::string& game_id, const std::vector<uint8_t>* data,
                             const std::string& imported_from, bool into_cartridge, std::string* new_id,
                             std::string* err, const SaveRecord* marks = nullptr);
    std::set<std::string> finish_storing_locked(const Json& locks);
    void fold_old_clocks_locked();
    void touch() { m_revision++; }
    fs::path quarantine_locked(const std::string& save_id, const std::string& instance_id, const fs::path& working,
                               std::string* err);

    DataPaths m_paths;
    std::map<std::string, std::vector<std::string>> m_expected_gifts; // by save: taken in the session that runs on it
    struct MoveItem { // one file of a move of the saves folder
        fs::path src, dst, staged, backup;
        bool has_src = false, placed = false, is_backup = false;
    };
    std::vector<MoveItem> move_items_locked(const fs::path& new_dir, std::vector<fs::path>* backup_dirs) const;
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
