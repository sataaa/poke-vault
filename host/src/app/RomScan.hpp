// The player's ROMs folder: which files in it are the dumps the catalogue accepts (by hash,
// loose or inside a .zip), what the others look like, and a worker that scans a chosen folder
// and then watches it (new files, a drive that goes away and comes back).
//
// Files in the folder are only ever read, never written, and nothing read is kept on disk:
// a ROM's bytes live in memory only while they are hashed or their pictures decoded.
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Catalogue.hpp"

namespace pv::app {

namespace fs = std::filesystem;

constexpr uint64_t kMaxRomFile = 128ull << 20; // bigger files are not read: no supported game is that big
constexpr int kRomFolderDepth = 3;             // subfolders looked into below the ROMs folder

// One file of the ROMs folder and what it is.
struct RomEntry {
    std::string path;  // relative to the ROMs folder, UTF-8
    uint64_t size = 0;
    std::string mtime; // last write time, as a count (it only has to change when the file does)
    std::string game_id; // the game this accepted dump is; empty: not recognised
    std::string inner;   // the ROM's name inside the .zip, empty for a loose ROM
    std::string sha1;    // of the ROM (recognised only)
    std::string like;    // not recognised: the game it resembles, empty when none
    std::string like_detail; // "USA, Rev A", "Japan", "byte-swapped": how it differs, may be empty
    std::string problem; // "damaged", "too big", "unreadable": why it could not be looked at, else empty
    bool recognised() const { return !game_id.empty(); }
};

// Files worth looking into: .gb .gbc .z64 .n64 .v64 .zip (any case).
bool rom_candidate(const fs::path& file);

// The game a ROM's header names (Game Boy title, Nintendo 64 image name), with its region and
// revision; empty game when it names none of the catalogue's.
struct Resemblance {
    std::string game_id, detail;
};
Resemblance resemble(const uint8_t* rom, size_t size);

// Looks at one file. `rel` is its path relative to the ROMs folder. Reads it whole (at most
// kMaxRomFile), so this runs on a worker.
RomEntry identify_rom(const fs::path& file, const std::string& rel, const std::vector<CatalogGame>& catalog,
                      const std::atomic<bool>* cancel = nullptr);

// The shelf from a scan: one cartridge per game, in catalogue order, from the first file (by
// path) that is an accepted dump of it. `duplicates` gets the paths of other accepted dumps.
std::vector<InstalledGame> carts_from(const fs::path& folder, const std::vector<RomEntry>& files,
                                      const std::vector<CatalogGame>& catalog, bool folder_missing,
                                      std::vector<std::string>* duplicates = nullptr);

// Adds the recompiled builds found under the install root to the carts of the same game.
void attach_builds(std::vector<InstalledGame>& carts, const std::vector<InstalledGame>& builds);

// A cartridge's ROM bytes, read from the ROMs folder into memory (unpacked from its .zip) and
// checked against its SHA-1.
bool read_rom(const RomSource& source, std::vector<uint8_t>* out, std::string* err);

// A file as the folder listing sees it.
struct RomFileStamp {
    std::string path; // relative, UTF-8
    uint64_t size = 0;
    std::string mtime;
    bool operator==(const RomFileStamp& o) const { return path == o.path && size == o.size && mtime == o.mtime; }
};
// The candidate files under `folder`, sorted by path. False when the folder is not there.
bool list_rom_files(const fs::path& folder, std::vector<RomFileStamp>* out, const std::atomic<bool>* cancel = nullptr);

// What the UI shows of the folder.
struct RomFolderView {
    std::string folder;          // the ROMs folder in use, UTF-8; empty: none chosen
    std::vector<RomEntry> files; // its files, as last scanned
    bool missing = false;        // the folder is not there now
    bool scanning = false;       // a scan runs
    bool chosen = false;         // that scan is of a newly chosen folder (it can be cancelled)
    std::string scan_folder;
    int seen = 0, total = 0;          // files of the running scan looked at, and found
    std::vector<RomEntry> found;      // a chosen folder's files recognised so far
    std::vector<std::string> arrived; // games new on the shelf since the previous scan of the same folder
    uint64_t arrived_seq = 0;         // changes with each such arrival
    uint64_t revision = 0;            // changes with anything above
};

class RomScanner {
public:
    // Runs on the worker after each finished scan, with the folder and its files.
    using Commit = std::function<void(const std::string& folder, const std::vector<RomEntry>& files)>;

    RomScanner(std::vector<CatalogGame> catalog, Commit on_commit, double watch_seconds = 1.0);
    ~RomScanner();
    RomScanner(const RomScanner&) = delete;
    RomScanner& operator=(const RomScanner&) = delete;

    // The folder in use and its files from the last run (`scanned`: it was looked through before,
    // so games that turn up now are new); the worker checks them again (files whose size and time
    // did not change are not read again) and then watches the folder.
    void start(const std::string& folder, std::vector<RomEntry> cached, bool scanned);
    // Scans another folder; it becomes the folder in use once the scan finishes.
    void choose(const std::string& folder);
    // Stops the scan of a chosen folder: the folder in use stays.
    void cancel();
    RomFolderView view() const;
    uint64_t revision() const { return m_revision.load(); }

private:
    void run();
    bool scan(const std::string& folder, bool chosen, const std::vector<RomFileStamp>& files);
    void changed() { m_view.revision = ++m_revision; }

    const std::vector<CatalogGame> m_catalog;
    const Commit m_commit;
    const double m_watch;
    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    RomFolderView m_view;
    std::atomic<uint64_t> m_revision{1};
    std::map<std::string, RomEntry> m_cache; // "<full path>|size|mtime" -> what it was
    std::vector<RomFileStamp> m_listing;     // the folder in use, as last scanned
    bool m_retry = false;                    // a file could not be read: look again
    bool m_known = false;                    // the folder in use was looked through before
    std::string m_pending;                   // a chosen folder waiting for the worker
    bool m_have_pending = false;
    bool m_kick = false; // look at the folder now
    std::atomic<bool> m_cancel{false}, m_stop{false};
    std::thread m_thread;
};

} // namespace pv::app
