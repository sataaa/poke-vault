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

constexpr uint64_t kMaxRomFile = 512ull << 20; // bigger files are not read: no supported game is that big (Black 2 and White 2)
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
    std::string problem; // "damaged", "too big", "unreadable", "zipped disc", "pending": why it could not be looked at, else empty
    // A GameCube disc (told by DolphinTool): its game ID, revision and RetroAchievements hash.
    std::string disc_id;
    int disc_revision = -1;
    std::string ra_hash;
    // The player's Game Boy Advance BIOS (loose, or `inner` in a .zip): not a game, never "not recognised".
    bool bios = false;
    // The player's Nintendo DS BIOS or firmware (loose, or `inner` in a .zip): "bios7", "bios9" or
    // "firmware"; not a game either. A firmware's `sha1` is its own (each console's differs).
    std::string ds_file;
    // A .bin looked at only as a possible DS BIOS half or firmware (by its size) that is neither: no
    // ROM at all, so never listed (as before such files were looked at).
    bool not_rom = false;
    // A known dump that is no game to play (games.json "notGames"): "event" (an event distribution
    // cartridge) or "voice" (a game that needs a part no emulator has). Shown under Not recognised.
    std::string not_game;
    std::string not_game_label; // its name, for the note
    bool recognised() const { return !game_id.empty(); }
    bool not_recognised() const { return game_id.empty() && !bios && ds_file.empty() && !not_rom; }
};

// Whether what was found is kept for the next look (and the next start): not a file that could not
// be read or a disc still waiting for DolphinTool, nor a disc whose RetroAchievements hash could not
// be computed (it is computed again).
bool rom_entry_cacheable(const RomEntry& e);
// What the shelf shows of a file. Without DolphinTool (a game runtime with no Dolphin) a GameCube disc
// told apart earlier waits under Not recognised, as a disc never looked at does ("pending"), and no
// GameCube cartridge shows; what was found stays in the scan's memory for when Dolphin is back.
RomEntry entry_shown(const RomEntry& e, bool discs_readable);
std::vector<RomEntry> entries_shown(const std::vector<RomEntry>& files, bool discs_readable);

// The Game Boy Advance BIOS's size: any .bin of this size is looked at, whatever its name.
constexpr uint64_t kGbaBiosSize = 16384;
// The Nintendo DS BIOS halves' sizes (ARM7, ARM9).
constexpr uint64_t kDsBios7Size = 16384, kDsBios9Size = 4096;
// The sizes a Nintendo DS firmware dump has (128, 256 or 512 KB, as melonDS DS takes them).
bool ds_firmware_size(uint64_t size);
// Whether these are the first bytes of a Nintendo DS (or DS Lite, iQue DS) firmware dump, as
// melonDS DS tells one: the identifier "MAC" at 0x08, a DS console type at 0x1D and the unused
// bytes at 0x1E left at FF. A DSi firmware is not one (DS games start in DS mode). Each console's
// firmware differs (its user settings, its Wi-Fi address), so it is known by this, not by a hash.
bool ds_firmware_header(const uint8_t* head, size_t size);
// Files worth looking into: .gb .gbc .gba .nds .z64 .n64 .v64 .min .zip, GameCube discs (.iso .gcm
// .rvz .gcz .ciso) and a .bin with "bios" in its name (any case), of a BIOS's size or of a DS
// firmware's size.
bool rom_candidate(const fs::path& file, uint64_t size = 0);
// A GameCube disc image Dolphin reads: .iso .gcm .rvz .gcz .ciso.
bool disc_file(const std::string& name);

// What DolphinTool reads from a disc: the game ID and revision in its header, and the hash
// RetroAchievements identifies it by (one read of the whole disc).
struct DiscHeader {
    std::string disc_id;
    int revision = -1;
    std::string ra_hash; // lower case, empty when it could not be computed
};
// Fills in what `out` does not have yet (an .iso or .gcm comes with its game ID and revision, read
// from its first bytes); gives up as soon as `cancel` is set.
using DiscProbe = std::function<bool(const fs::path& disc, DiscHeader* out, std::string* err, const std::atomic<bool>* cancel)>;
// A plain disc image (.iso, .gcm): the game ID in its first six bytes, the revision in its eighth.
bool plain_disc(const std::string& name);
bool read_plain_disc_header(const std::vector<uint8_t>& first, DiscHeader* out);
// The lines DolphinTool's "header" prints ("Game ID: GC6E01", "Revision: 0").
bool parse_disc_header(const std::string& text, DiscHeader* out);
// The RetroAchievements hash DolphinTool's "verify -a rchash" prints: 32 hex digits on a line.
std::string parse_ra_hash(const std::string& text);
// The names of the files a .zip holds, from its last bytes (its central directory), without
// reading the whole file: enough to tell a zipped disc. Empty when there is no directory there.
std::vector<std::string> zip_names_from_tail(const std::vector<uint8_t>& tail);

// The game a ROM's header names (Game Boy title, Game Boy Advance game code, Nintendo 64 image name), with its region and
// revision; empty game when it names none of the catalogue's.
// The header hints are the catalogue's (CatalogGame::header), and those of `not_games` with a header.
struct Resemblance {
    std::string game_id, detail;
    std::string not_game; // a known dump that is not a game ("voice"), by its header: game_id is empty then
    std::string not_game_label;
};
Resemblance resemble(const uint8_t* rom, size_t size, const std::vector<CatalogGame>& catalog,
                     const std::vector<NotGame>& not_games = {});

// --- Not recognised, grouped by reason
//
// The groups the list shows, in this order: dumps that look like a game of the catalogue but are
// another version (or the untranslated original), files that are not a supported game, event
// distribution cartridges, games that cannot be played, discs waiting for the game runtime
// (Dolphin), and files that could not be read (damaged, too big, a zipped disc, unreadable).
enum class NotRecognisedGroup { OtherVersion, NotSupported, EventCart, NotPlayable, NeedsRuntime, CannotRead };
NotRecognisedGroup not_recognised_group(const RomEntry& e);
// The not recognised entries of `files` (as indices), grouped in the order above, each group in
// the files' order. Empty groups are left out.
struct NotRecognisedSection {
    NotRecognisedGroup group;
    std::vector<int> rows;
};
std::vector<NotRecognisedSection> group_not_recognised(const std::vector<RomEntry>& files);

// Looks at one file. `rel` is its path relative to the ROMs folder. Reads it whole (at most
// kMaxRomFile), so this runs on a worker.
// A disc goes to `probe` (DolphinTool): without one it is "pending" (looked at again once there
// is one). A file of `bios`'s size and hash is the Game Boy Advance BIOS.
// A dump in `not_games` (by its hash, or its header) is a known dump that is not a game.
// With `ds`: a file of one of its halves' size and hash is that half of the Nintendo DS BIOS, and
// a .bin of a firmware's size with a DS firmware's header (no game matched) is a DS firmware.
RomEntry identify_rom(const fs::path& file, const std::string& rel, const std::vector<CatalogGame>& catalog,
                      const std::atomic<bool>* cancel = nullptr, const DiscProbe* probe = nullptr, const GbaBios* bios = nullptr,
                      const std::vector<NotGame>* not_games = nullptr, const DsBios* ds = nullptr);

// The player's Nintendo DS files from a scan of `folder`: the first of each kind by path. Nothing
// when the folder is missing.
DsSystemFiles ds_system_files(const fs::path& folder, const std::vector<RomEntry>& files, const DsBios& ds, bool folder_missing);
// Puts the player's DS files into a session's system folder under the names melonDS DS reads them
// by (each read with read_rom: checked by its hash again). All three go in or none: on any failure
// nothing is left there (the built-in ones start the game), and `why` says what failed (with the
// files' paths relative to the ROMs folder). Without all three, copies left from before are removed.
struct DsPlaced {
    bool placed = false;
    std::string why;
};
DsPlaced place_ds_files(const DsSystemFiles& files, const fs::path& system_dir);
// Removes the DS BIOS and firmware copies from a session's system folder (the firmware holds the
// player's name and Wi-Fi settings): done as soon as RetroArch has ended.
void remove_ds_files(const fs::path& system_dir);

// The shelf from a scan: one cartridge per game, in catalogue order, from the first file (by
// path) that is an accepted dump of it, one with achievements before one without.
// `duplicates` gets the paths of other accepted dumps.
std::vector<InstalledGame> carts_from(const fs::path& folder, const std::vector<RomEntry>& files,
                                      const std::vector<CatalogGame>& catalog, bool folder_missing,
                                      std::vector<std::string>* duplicates = nullptr);


// A cartridge's ROM bytes, read from the ROMs folder into memory (unpacked from its .zip) and
// checked against its SHA-1.
bool read_rom(const RomSource& source, std::vector<uint8_t>* out, std::string* err);
// The same source with the name of the file inside the .zip that has its SHA-1: a scan does not keep
// it for a dump that is no game. Any other source comes back as it is.
RomSource locate_in_zip(RomSource source);
// The same ROM handed to `sink` in order, in pieces, as it is read (and unpacked): never whole in
// memory. The sink may stop it early. Not checked against the SHA-1 (that needs every byte): the
// reader checks what it takes.
bool stream_rom(const RomSource& source, const std::function<bool(const uint8_t* data, size_t n)>& sink,
                std::string* err);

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
    bool looked = false;         // the first look through the folder has ended (read, found unchanged or not there)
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
    // Discs are told by DolphinTool once the game runtime has it: discs waiting for it are looked
    // at again then. Any thread.
    void set_disc_probe(DiscProbe probe);
    void set_gba_bios(GbaBios bios);
    void set_ds_bios(DsBios bios);
    // The known dumps that are not games (games.json "notGames"). Before start.
    void set_not_games(std::vector<NotGame> not_games);
    // For the tests: runs on the worker after each file a scan reads, before the next one.
    void set_file_hook(std::function<void(const RomEntry&)> hook);
    RomFolderView view() const;
    uint64_t revision() const { return m_revision.load(); }

private:
    void run();
    bool scan(const std::string& folder, bool chosen, const std::vector<RomFileStamp>& files);
    void changed() { m_view.revision = ++m_revision; }
    void first_look_done(); // with the lock held: `looked` set and logged, once

    const std::vector<CatalogGame> m_catalog;
    const Commit m_commit;
    DiscProbe m_probe;  // guarded by m_mutex
    GbaBios m_bios;     // guarded by m_mutex
    DsBios m_ds_bios;   // guarded by m_mutex
    std::vector<NotGame> m_not_games; // guarded by m_mutex
    std::function<void(const RomEntry&)> m_file_hook; // guarded by m_mutex
    const double m_watch;
    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    RomFolderView m_view;
    std::atomic<uint64_t> m_revision{1};
    std::map<std::string, RomEntry> m_cache; // "<full path>|size|mtime" -> what it was
    std::vector<RomFileStamp> m_listing;     // the folder in use, as last scanned
    bool m_retry = false;                    // a file could not be read: look again
    uint64_t m_probe_gen = 0;                // changes with each set_disc_probe
    bool m_known = false;                    // the folder in use was looked through before
    std::string m_pending;                   // a chosen folder waiting for the worker
    bool m_have_pending = false;
    bool m_kick = false; // look at the folder now
    bool m_started = false; // start() has set the folder (the worker may wake before it)
    std::atomic<bool> m_cancel{false}, m_stop{false};
    std::thread m_thread;
};

} // namespace pv::app
