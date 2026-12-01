// The save library: the only module that creates save records, grants save
// locks and writes library.json (the installed-game index, the save records
// and the locks). Games never see a canonical save: each session gets a
// working copy, and the library commits it back atomically.
#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "Catalogue.hpp"
#include "Paths.hpp"

namespace pv::app {

struct SaveRecord {
    std::string id;          // save id; one per cartridge for now ("<gameId>")
    std::string game_id;     // fixed at creation: decides the ROM everywhere
    std::string file;        // file name under saves/
    std::string last_played; // "YYYY-MM-DD HH:MM", empty if never committed
};

// What moving the saves folder did.
struct SavesMove {
    bool busy = false;                 // refused: a game is using a save
    bool same_folder = false;          // nothing to do: that is already the saves folder
    int moved = 0;                     // save files now in the new folder
    std::vector<fs::path> backups;     // files that were already there, renamed so nothing is lost
    std::vector<fs::path> left_behind; // originals that were copied but could not be deleted
};

struct SaveLock {
    std::string instance_id;
    std::string working; // UTF-8 path of the session working copy
};

class SaveLibrary {
public:
    explicit SaveLibrary(DataPaths paths);

    // Loads library.json. Locks still present belong to a host that did not
    // shut down cleanly: their working copies are quarantined (never
    // committed) and the locks dropped. Returns the quarantine paths.
    std::vector<fs::path> load(std::string* err);

    // Records the installed games and makes sure each cartridge holds a save record.
    void set_installed(const std::vector<InstalledGame>& games);

    std::string cartridge_save(const std::string& game_id) const;
    std::optional<SaveRecord> record(const std::string& save_id) const;
    fs::path canonical_path(const std::string& save_id) const;
    bool has_save_data(const std::string& save_id) const;

    bool acquire(const std::string& save_id, const std::string& instance_id, const fs::path& working);
    void release(const std::string& save_id);
    bool is_locked(const std::string& save_id) const;

    // Puts a copy of the canonical save at `working`. With no canonical save,
    // makes sure no file is there, so the game starts fresh.
    bool prepare_working_copy(const std::string& save_id, const fs::path& working, std::string* err);
    // True if `working` exists and its bytes differ from the canonical save.
    bool differs_from_canonical(const std::string& save_id, const fs::path& working) const;
    // Atomically replaces the canonical save with the working copy.
    bool commit(const std::string& save_id, const fs::path& working, std::string* err);
    // Moves the working copy aside, under quarantine/; the canonical save is untouched.
    // Returns the new path, or empty if there was nothing to keep.
    fs::path quarantine(const std::string& save_id, const std::string& instance_id, const fs::path& working,
                        std::string* err);

    // Makes `new_dir` the saves folder and moves every save file there. A file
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

private:
    bool persist_locked(std::string* err = nullptr);
    fs::path quarantine_locked(const std::string& save_id, const std::string& instance_id, const fs::path& working,
                               std::string* err);

    DataPaths m_paths;
    mutable std::mutex m_mutex;
    std::vector<std::string> m_installed; // game ids
    std::map<std::string, SaveRecord> m_saves;
    std::map<std::string, std::string> m_cartridges; // game id -> save id
    std::map<std::string, SaveLock> m_locks;         // save id -> lock
};

} // namespace pv::app
