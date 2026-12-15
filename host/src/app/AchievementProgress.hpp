// What the signed-in player has unlocked: the lists of the games on the shelf as RetroAchievements
// serves them (asked with the saved sign-in, never with the password), and the unlocks RetroArch
// writes to its log while a game runs. Only what the view shows is kept: per game the service's
// title, each achievement's name, description and points, and whether it is unlocked. The file
// holds no account name or token (only a salted hash that ties it to the account), and it goes
// with Sign out.
#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "Achievements.hpp"
#include "Catalogue.hpp"
#include "../platform/Http.hpp"

namespace pv::app::cheevos {

namespace fs = std::filesystem;

// One line for host.log or the screen: at most `max` bytes, cut on a UTF-8 character boundary;
// control characters (C0, DEL, C1) and bidirectional controls become spaces.
std::string one_line(const std::string& s, size_t max);

// --- while a game runs ---------------------------------------------------------------------

// An unlock RetroArch reported: "[RCHEEVOS] Awarding achievement <id>: <title>".
struct Unlock {
    uint32_t id = 0;
    std::string title;
    bool hardcore = false; // hardcore was on when it was awarded (as the log says)
};

// The unlocks named in `text` (complete lines), in order. `hardcore` is what the log said last
// about hardcore ("Game N loaded, hardcore enabled", "Hardcore disabled", "pausing hardcore"...);
// it is updated line by line and given to each unlock.
std::vector<Unlock> unlocks_in_log(const std::string& text, bool* hardcore = nullptr);

// A growing log file read from where the last read stopped: only complete lines are handed out.
// A file that got shorter or begins differently (a new log) is read from its start again; a line
// longer than 64 KiB is dropped up to its end.
class LogTail {
public:
    // The lines written since the last call ("" when none, or when it cannot be read), at most
    // 1 MiB a call. With `last` (the writer has ended) a final line without its newline comes too.
    std::string read_new(const fs::path& file, bool last = false);

private:
    uint64_t m_offset = 0;
    std::string m_partial, m_head;
    bool m_skip = false; // dropping the rest of an over-long line
};

// --- the service's lists -------------------------------------------------------------------

// RetroAchievements' marks: a published achievement, and the warning entry it adds for clients
// it does not know (never shown as one of the game's).
inline constexpr unsigned kFlagPublished = 3;
inline constexpr uint32_t kClientWarningId = 101000001;
// The longest answer read (a set's answer carries every achievement's logic).
inline constexpr size_t kAnswerMax = 4u << 20;

struct Achievement {
    uint32_t id = 0;
    std::string title, description;
    uint32_t points = 0;
    bool unlocked = false; // in either mode
    bool hardcore = false; // unlocked in hardcore
    bool pending = false;  // seen in a game's log, the service not asked since
};

struct GameProgress {
    std::string game;     // the catalogue's id ("pokered")
    std::string md5;      // the ROM's hash it was asked by
    uint32_t ra_id = 0;   // 0: the service has no set for this ROM
    std::string title;    // the service's title
    std::vector<Achievement> achievements;
    bool unlocks_known = false;
    bool failed = false;  // the last look could not read this game (what it shows is older)

    int unlocked() const;
    int unlocked_hardcore() const;
    uint32_t points() const;          // of every achievement
    uint32_t points_unlocked() const;
};

enum class FetchResult {
    Ok,
    Refused,   // the service did not accept the saved sign-in (expired or not valid): sign in again
    Offline,   // no connection
    Secure,    // the secure connection or the service's certificate failed
    TooLong,   // an answer longer than the limit
    Server,    // the service answered with an error of its own
    Malformed, // an answer that is not the expected JSON
    Cancelled,
    TimedOut,  // the whole look took too long
};

// A game to ask about: the catalogue's id and the ROM's hash.
struct GameAsk {
    std::string game, md5;
};

// The shelf's games and their ROMs' hashes (from the catalogue's accepted dump with the ROM's
// SHA-1, case ignored), each game once. Games without a known hash go to `skipped`.
std::vector<GameAsk> progress_asks(const std::vector<InstalledGame>& games, std::vector<std::string>* skipped = nullptr);

// Request bodies. The account goes in the body only (never in an address); the caller clears it
// with wipe() once sent.
std::string sets_form(const Account& a, const std::string& md5);
std::string unlocks_form(const Account& a, uint32_t ra_id, bool hardcore);

// What the transport said, before the body is read (Ok: read the body).
FetchResult fetch_result_of(const platform::HttpReply& h, std::string* detail);
// What a reply means (HTTP 401 is a refused sign-in whatever the body). `g.ra_id` stays 0 when
// the service has no set for the ROM. `detail` is one line for host.log.
FetchResult read_sets_reply(int status, const std::string& body, GameProgress& g, std::string* detail);
FetchResult read_unlocks_reply(int status, const std::string& body, std::vector<uint32_t>& ids, std::string* detail);

struct ProgressReply {
    FetchResult result = FetchResult::Malformed;
    std::vector<GameProgress> games; // the games read (a game the service answered badly: `failed`)
    FetchResult game_failure = FetchResult::Ok; // why the first failed game failed
    std::string detail;              // for host.log; never the token
};

// Sends one request body, returns the answer.
using Poster = std::function<platform::HttpReply(const std::string& form)>;
// For each game: its set, then (when it has achievements) its unlocks, casual and hardcore. A game
// the service answers badly is marked failed and the look goes on; a refused sign-in, no
// connection, a failed secure connection, a cancel or `out_of_time` ends it (the games read so far
// stay in the reply).
ProgressReply fetch_progress(const Poster& post, const Account& a, const std::vector<GameAsk>& games,
                             const std::function<bool()>& out_of_time = {});

// An unlock seen in a game's log.
struct SeenUnlock {
    std::string game;
    Unlock unlock;
};
// Marks an unlock seen in a game's log (pending); true when it changed the list.
bool apply_unlock(std::vector<GameProgress>& games, const std::string& game, const Unlock& u);
// The service's answer into what the view holds: each game read replaces its entry (one that
// failed keeps its older entry, marked failed); games not asked stay as they were; unlocks seen
// since the look began (`since`) are applied again on top. Returns true when one of them was.
bool merge_progress(std::vector<GameProgress>& held, std::vector<GameProgress> fresh, const std::vector<SeenUnlock>& since);

// --- the view's file -----------------------------------------------------------------------

// <data>\achievements.json.
fs::path progress_file(const fs::path& data_root);
bool save_progress(const fs::path& file, const std::vector<GameProgress>& games, const std::string& updated,
                   const std::string& user, std::string* err);
// Empty when there is none or it cannot be read. A file of another account (or of none) is
// removed. `updated`: when the service was last asked.
std::vector<GameProgress> load_progress(const fs::path& file, const std::string& user, std::string* updated);
// True when no file (and no leftover .tmp) is left.
bool forget_progress(const fs::path& file);

// One look at the service at a time, on a thread of its own, like the sign-in: dropping the job
// closes its request at once and the app never waits on the network. A look ends after
// `limit_ms` at most.
class ProgressJob {
public:
    ProgressJob(std::string url, const Account& account, std::vector<GameAsk> games, int limit_ms = 90000);
    ~ProgressJob();
    ProgressJob(const ProgressJob&) = delete;
    ProgressJob& operator=(const ProgressJob&) = delete;
    bool done() const;
    ProgressReply reply() const; // once done()

private:
    struct State;
    std::shared_ptr<State> m_state;
};

} // namespace pv::app::cheevos
