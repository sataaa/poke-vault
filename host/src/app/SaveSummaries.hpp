// What the pages show of the saves (name, play time, badges, owned Pokémon, a memory card file's
// blocks), read once per version of each file. A file is looked at again only after the save
// library's revision moved, and read again only when its size or last write time changed since it
// was read, so one stored save costs one read however many saves there are (and one look through
// the folders, not one per file). Two cases are not trusted to the stamp: a read that failed is
// tried again (at the next revision, or after a second), and a file written within two seconds of
// its read (a second write that soon may keep the same size and time) is read once more after that
// window. Parsed values only: the words are made from them in the language shown at the time.
#pragma once

#include <cstdint>
#include <chrono>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>

#include "DolphinSession.hpp"
#include "SaveLibrary.hpp"

namespace pv::app {

class SaveSummaries {
public:
    // A memory card file as read: unreadable (not there or no bytes), else its blocks.
    struct Gci {
        bool read = false;
        dolphin::GciInfo info;
    };

    // A save of the library, by id (an empty summary for an unknown id or a missing file).
    const SaveSummary& save(const SaveLibrary& library, const std::string& save_id);
    // Any save file (a backup, a set-aside copy), by path, read by the save layout of its game
    // (layout_of_game, or a record's own; empty: told from its bytes).
    const SaveSummary& file(const SaveLibrary& library, const std::filesystem::path& path, const std::string& layout);
    // A GameCube save's memory card file, by save id (nullopt: none readable) or by path.
    const std::optional<dolphin::GciInfo>& gci(const SaveLibrary& library, const std::string& save_id);
    const Gci& gci_file(const SaveLibrary& library, const std::filesystem::path& path);

    // Everything is read again at the next ask.
    void forget();
    // The time now, as file times count it (the checks set their own clock).
    using Clock = std::function<std::filesystem::file_time_type()>;
    void set_clock(Clock now) { m_now = std::move(now); }
    // How long a failed read waits for its next try, and how close to its read a file's write
    // time makes an equal stamp untrusted.
    static constexpr std::chrono::seconds kRetry{1}, kRacy{2};
    // How many entries are held (for the checks).
    size_t size() const { return m_files.size(); }

private:
    struct Stamp {
        bool there = false;
        uintmax_t size = 0;
        std::filesystem::file_time_type written{};
        bool operator==(const Stamp&) const = default;
    };
    // A file's stamp from one look through its folder per revision (one listing of the saves folder
    // costs far less than a look at each of its files; on Windows the listing carries sizes and times).
    // Files of that folder missing from a new listing are dropped from the cache.
    Stamp stamp_of(const std::filesystem::path& p, uint64_t revision);
    static Stamp stat_file(const std::filesystem::path& p);
    struct Listing {
        uint64_t revision = 0;
        std::map<std::filesystem::path, Stamp> files; // by file name
    };
    std::map<std::filesystem::path, Listing> m_listings; // by folder
    struct Entry {
        Stamp stamp;
        uint64_t checked = 0; // the library revision at which the stamp was last compared
        bool fresh = false;   // checked at least once
        // Read again at `due` (or at the next revision) whatever the stamp says: a read failed,
        // or the file was written too close to its read.
        bool unsure = false;
        std::filesystem::file_time_type due{};
        std::optional<SaveSummary> summary;
        std::string summary_layout; // the layout `summary` was read by
        std::optional<Gci> gci;
        std::optional<std::optional<dolphin::GciInfo>> gci_of_save;
    };
    // The entry of `path`, its stamp compared again when the revision moved (taken before the
    // stamp: a save stored meanwhile moves it again, so it is looked at once more).
    Entry& entry(const SaveLibrary& library, const std::filesystem::path& path);
    struct Id {
        std::filesystem::path path;
        std::string layout;
        uint64_t revision = 0;
        bool known = false;
    };
    const std::filesystem::path& path_of(const SaveLibrary& library, const std::string& save_id);
    // After a read of `e`'s file at `now`: whether it worked, and whether the stamp can be trusted.
    void read_done(Entry& e, bool ok);
    Clock m_now = [] { return std::filesystem::file_time_type::clock::now(); };

    std::map<std::filesystem::path, Entry> m_files;
    std::map<std::string, Id> m_ids;
};

} // namespace pv::app
