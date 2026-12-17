// Unlock dates, held for this run only and never written anywhere. They come from the service's
// own session start for a game the player started now (its unlock times), and from the moments
// a running game reports its unlocks. Nothing here asks the service; it says when the app may.
#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "AchievementProgress.hpp"

namespace pv::app::dates {

using cheevos::SessionTimes;

// One achievement's times, local "2026-12-17 21:04" (empty: not known).
struct Times {
    std::string soft, hard; // unlocked (either mode); unlocked in hardcore
};

// What is known of one game in this run.
struct GameDates {
    bool from_service = false;         // the service's times arrived for it in this run
    std::map<uint32_t, Times> at;      // by achievement id
    const Times* of(uint32_t id) const;
};

// Every game's dates in this run.
class RunDates {
public:
    const GameDates* of(const std::string& game) const; // null: nothing known
    // The service's times for a game: they replace what it held, except moments seen in this run
    // that the service did not list. `dated` false: nothing changes.
    void set_service(const std::string& game, const SessionTimes& t);
    // An unlock a running game reported at `now`: its first unlock and its first hardcore unlock
    // get the moment (`was_unlocked`, `was_hardcore`: before it). True when a time was added.
    bool seen(const std::string& game, uint32_t id, bool hardcore, bool was_unlocked, bool was_hardcore, const std::string& now);
    void clear();
    // Changes with every change (for caches).
    uint64_t version() const { return m_version; }
    bool empty() const { return m_games.empty(); }

private:
    std::map<std::string, GameDates> m_games;
    uint64_t m_version = 1;
};

// Seconds since 1970 (UTC) as the local time "2026-12-17 21:04" ("" when out of range).
std::string local_time(int64_t unix_seconds);

// The latest time an unlocked achievement is known by (either mode; "" none).
std::string latest(const cheevos::Achievement& a, const GameDates* d);
// The panel's Newest first and its day groups are offered for a game with the service's times.
bool has_dates(const GameDates* d);
// The day ("2026-12-17") a game reached `level`, when every unlock that counts for it is dated
// (hardcore ones for Mastered); "" otherwise, and for a game a set update re-opened. Never made up.
std::string reached_day(const cheevos::GameProgress& g, cheevos::Ribbon level, const GameDates* d);

// --- when the service's session start may go

// What a running game says about it.
struct StartedGame {
    std::string game;        // the catalogue's id
    uint32_t ra_id = 0;      // RetroArch's "Game N loaded" (0: not said)
    bool hardcore = false;
    bool session_account = false; // the game started with the account and achievements on
    bool running = false;         // its session is still going (not ended, not ending)
    bool asked = false;           // already asked for this session
    std::string started_user;     // the account that was signed in when its session started (memory only)
};
// One request at most per session of a game the player started in this run, once RetroArch has
// made its own session start (its "Game N loaded" line), while signed in (not refused) with that
// game holding the account. Never for a look, the Trainer Card or the panel browsing another game,
// and never with an account other than the one the game started with. `current_user`: the
// signed-in account (null when signed out).
bool may_ask(const StartedGame& s, const std::string* current_user, bool refused);

} // namespace pv::app::dates
