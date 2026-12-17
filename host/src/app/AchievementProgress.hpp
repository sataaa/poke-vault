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

// What the set says an achievement is for (its "Type"): none, a step through the game, the end of the
// game, or one that can be missed for good in a playthrough.
enum class AchType { Standard, Progression, Win, Missable };
AchType ach_type_of(const std::string& s); // "progression", "win_condition", "missable", else Standard
const char* ach_type_name(AchType t);      // as the service names it ("" for Standard)

// Where an unlock's date in the diary comes from: none (it was unlocked before Poke Vault first
// looked), seen in a game's log as it happened, or noticed by a later look at the service.
enum class DateSource { None, Seen, Noticed };

struct Achievement {
    uint32_t id = 0;
    std::string title, description;
    uint32_t points = 0;
    bool unlocked = false; // in either mode
    bool hardcore = false; // unlocked in hardcore
    bool pending = false;  // seen in a game's log, the service not asked since
    AchType type = AchType::Standard;
    std::string badge;     // the badge's name ("12345"): its picture's key
    std::string badge_url; // the picture's address as the service gave it (empty: built from the name)
    double rarity = -1, rarity_hc = -1; // % of players who have it (-1: not given)
    // The unlock diary: local times "2026-12-17 21:04" (empty: not known).
    std::string unlocked_at;            // when it was unlocked (either mode)
    DateSource unlocked_src = DateSource::None;
    std::string hc_at;                  // when it was unlocked in hardcore
    bool is_new = false;                // came with a set update; until the panel has shown it
};

// A game's progress: Mastered, everything unlocked in hardcore; Completed, everything unlocked,
// some only in softcore; Beaten, every progression achievement and at least one win condition
// unlocked (a set with progression but no win: every progression; with neither: never beaten).
enum class Ribbon { None, Beaten, Completed, Mastered };
const char* ribbon_name(Ribbon r);           // "", "beaten", "completed", "mastered"
Ribbon ribbon_from_name(const std::string& s); // unknown: None

struct GameProgress {
    std::string game;     // the catalogue's id ("pokered")
    std::string md5;      // the ROM's hash it was asked by
    uint32_t ra_id = 0;   // 0: the service has no set for this ROM
    std::string title;    // the service's title
    std::vector<Achievement> achievements;
    bool unlocks_known = false;
    bool failed = false;  // the last look could not read this game (what it shows is older)
    std::string set_ids;     // a hash of the set's ids, to tell a set update
    std::string set_fetched; // the local day its set was last read ("2026-12-17")
    int set_added = 0;       // achievements the last set update added (0: none)
    // The furthest this ROM's list has come (kept when a set update re-opens the game; never lowered).
    Ribbon best = Ribbon::None;

    int unlocked() const;
    int unlocked_hardcore() const;
    uint32_t points() const;          // of every achievement
    uint32_t points_unlocked() const;
};

// The game's ribbon from its list as it is now (pending unlocks count).
Ribbon ribbon_of(const GameProgress& g);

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
    Busy,      // the service asked to slow down (HTTP 429): the look ends, no game counts as failed
};

// A game to ask about: the catalogue's id and the ROM's hash.
struct GameAsk {
    std::string game, md5;
    // The list held for it, when its set was read today: only its unlocks are asked (sets at most
    // once a day). Empty: the set is asked too.
    std::vector<Achievement> set;
    uint32_t ra_id = 0;
    std::string title;
};
// The hash of a set's ids, in order (set update detection).
std::string set_ids_hash(const std::vector<Achievement>& list);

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
// Marks an unlock seen in a game's log (pending), raising the game's `best`; true when it changed the list. `now` (local time,
// "2026-12-17 21:04"; empty: not dated) goes into the diary as the moment it was seen.
bool apply_unlock(std::vector<GameProgress>& games, const std::string& game, const Unlock& u, const std::string& now = {});
// The service's answer into what the view holds: each game read replaces its entry (one that
// failed keeps its older entry, marked failed); games not asked stay as they were; unlocks seen
// since the look began (`since`) are applied again on top. Returns true when one of them was.
// The diary carries over: an unlock the held list did not have is stamped noticed at `now`, but
// only for a game whose unlocks were already known (a game's first look stamps nothing). Ids that
// were not in the held set (same ROM) are new: a set update.
bool merge_progress(std::vector<GameProgress>& held, std::vector<GameProgress> fresh, const std::vector<SeenUnlock>& since,
                    const std::string& now = {});

// An unlock seen in a game's log while no list of that game was held (before its first look): its
// moment is kept in the diary and dated on the list once it comes.
struct EarlySeen {
    std::string game;
    uint32_t id = 0;
    bool hardcore = false;
    std::string at; // local time, "2026-12-17 21:04"
};
// Keeps it when `games` holds no list for `game`; true when kept.
bool keep_early(std::vector<EarlySeen>& early, const std::vector<GameProgress>& games, const std::string& game, const Unlock& u,
                const std::string& now);
// Dates the held lists' unlocks from the kept moments (seen). A moment goes once applied, when its
// game's list does not have it, or when it is older than `now`'s day. True when a list changed.
bool apply_early(std::vector<EarlySeen>& early, std::vector<GameProgress>& games, const std::string& now);

// --- the view's file -----------------------------------------------------------------------

// <data>\achievements.json.
fs::path progress_file(const fs::path& data_root);
bool save_progress(const fs::path& file, const std::vector<GameProgress>& games, const std::string& updated,
                   const std::string& user, std::string* err, const std::vector<EarlySeen>* early = nullptr);
// Empty when there is none or it cannot be read. A file of another account (or of none) is
// removed. `updated`: when the service was last asked.
std::vector<GameProgress> load_progress(const fs::path& file, const std::string& user, std::string* updated,
                                        std::vector<EarlySeen>* early = nullptr);
// True when no file (and no leftover .tmp) is left.
bool forget_progress(const fs::path& file);

// The gap kept between two requests to the service (one at a time app-wide): it publishes no
// rate for its clients, so the app stays gentle.
inline constexpr int kRequestGapMs = 250;
// Waits until the last request is at least `gap_ms` old (or `abort` is set), then counts this one.
void request_gap(const platform::HttpAbort& abort, int gap_ms = kRequestGapMs);
// After an HTTP 429: every request waits `seconds` more (shared app-wide, inside request_gap).
inline constexpr int kBusyPauseSeconds = 60;
void pause_requests(int seconds);
// The pause an answer asks for: its Retry-After (1 to 3600 s) or else kBusyPauseSeconds; 0 when not a 429.
int busy_pause_seconds(const platform::HttpReply& h);
// Seconds left of the shared pause (0: none).
double request_pause_left();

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
