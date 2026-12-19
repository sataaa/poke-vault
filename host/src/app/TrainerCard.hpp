// The Trainer Card: every owned game's achievements in one place. Its rules, apart from any
// drawing: the games recently played (and this session's unlocks), the games closest to done, the missables still locked in
// games under way, the Hall of Fame, the totals by console, the card's stars, the search across
// every held set, the card's sizes, and the queue that asks the service about many games one at a
// time. Everything is read from the lists already held (achievements.json) and the unlock times
// known in this run (never kept); nothing here asks.
#pragma once

#include <cstdint>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "AchievementProgress.hpp"
#include "UnlockDates.hpp"

namespace pv::app::card {

using cheevos::Achievement;
using cheevos::FetchResult;
using cheevos::GameAsk;
using cheevos::GameProgress;
using cheevos::Ribbon;

// One game on the shelf as the card sees it, in shelf order.
struct Owned {
    std::string game;               // the catalogue's id
    std::string shelf;              // its console ("gb", "gbc", ...)
    const GameProgress* p = nullptr; // the list held for its ROM (null: not asked yet)
    std::string played;             // when it was last played on this PC, from its saves ("2026-12-17 21:04"; empty: never)
    const dates::GameDates* dates = nullptr; // its unlock times known in this run (null: none)
};

// The service has a set for it and its list is held.
bool has_set(const GameProgress* p);
// The furthest it has come: its ribbon now, or the `best` kept from before a set update.
Ribbon level_of(const GameProgress& g);
// The latest unlock time known in this run ("" none).
std::string latest_in(const Owned& o);
// `day` minus `n` days ("YYYY-MM-DD"; empty when it is not one).
std::string days_before(const std::string& day, int n);

// --- Recent: this session's unlocks, then the games by when they were last played

struct RecentRow {
    std::string group; // a header's key ("session", "played"); empty on a line
    int game = -1;     // index into the owned games
    int ach = -1;      // an unlock of this session: index into its list (-1: a game's line, or a header)
    std::string at;    // the unlock's time, or the game's last play ("" never played here)
};
struct Recent {
    std::vector<RecentRow> rows;
    int session = 0; // unlocks of this session shown
};
// Under "session", the unlocks made since `since` (the app's start, "2026-12-17 21:04"), newest first
// (ties: shelf order, then set order), at most `max`; their times are only ever the ones known in
// this run. Under "played", every game with a set that was played on this PC or has an unlock: the
// played ones by their last play, newest first, then the others in shelf order.
Recent recent(const std::vector<Owned>& games, const std::string& since, size_t max = 300);

// --- Almost there: games at least half done and not mastered, fewest left first

struct Almost {
    int game = -1;
    int got = 0, total = 0;
    int left = 0;            // to complete it, or (all unlocked) to master it
    bool to_master = false;  // every achievement unlocked, some only in softcore
    uint32_t points_left = 0;
    int next = -1;           // the next progression step (-1 none)
};
std::vector<Almost> almost_there(const std::vector<Owned>& games);

// --- Don't miss: locked missables in games started and not beaten, recently played first

struct MissRow {
    int game = -1;
    int ach = -1; // -1: the game's header
};
std::vector<MissRow> dont_miss(const std::vector<Owned>& games);

// --- Hall of Fame: beaten, completed and mastered games, newest first

struct Plaque {
    int game = -1;
    Ribbon level = Ribbon::None; // the furthest it came
    Ribbon now = Ribbon::None;   // its ribbon now (lower after a set update re-opened it)
    std::string at;              // the day it was reached, only when this run's times show it ("" not known)
    int reopened = 0;            // achievements left since a set update re-opened it (the "+n new")
};
// Mastered, then completed, then beaten; each by the last play on this PC (newest first), then shelf order.
std::vector<Plaque> hall_of_fame(const std::vector<Owned>& games);

// --- the card's side column

struct ConsoleTotal {
    std::string shelf;
    int games = 0;      // owned games of this console
    int got = 0, total = 0; // achievements unlocked, of every held set
    int percent() const { return total > 0 ? got * 100 / total : 0; }
};
// One per console with an owned game, in `order` (consoles not in it after them, as met).
std::vector<ConsoleTotal> by_console(const std::vector<Owned>& games, const std::vector<std::string>& order);

struct Totals {
    uint32_t hardcore_points = 0, softcore_points = 0; // unlocked in hardcore; unlocked only in softcore
    int unlocked = 0, beaten = 0, completed = 0, mastered = 0; // beaten: beaten or more, by the ribbon now
    int with_set = 0, started = 0;
    // The subsets loaded with the games, apart from everything above (never in the games' counts).
    int subset_unlocked = 0, subset_total = 0;
    uint32_t subset_points = 0; // unlocked, either mode
};
Totals totals(const std::vector<Owned>& games);

// Up to five stars, earned on this PC: 1 a game beaten; 2 a game completed or mastered; 3 five games
// beaten; 4 every owned game with a set has an unlock; 5 a game mastered (in hardcore, as mastery is).
struct Stars {
    bool earned[5] = {false, false, false, false, false};
    int count = 0;
};
Stars stars_of(const std::vector<Owned>& games);
// The card's colour by its stars: none, bronze, copper, silver, gold, black with a gold edge.
enum class Tier { Plain, Bronze, Copper, Silver, Gold, Black };
Tier tier_of(int stars);
const char* tier_name(Tier t); // "plain", "bronze", ...

// --- Search across every held set

struct Hit {
    int game = -1, ach = -1;
};
// Achievements whose title and description hold every word of `query` (case ignored, é as e):
// title matches first, then description matches, each in shelf and set order; at most `max`.
std::vector<Hit> search(const std::vector<Owned>& games, const std::string& query, size_t max = 200);
// For matching: ASCII letters lower-cased, é/É/è as e.
std::string fold(const std::string& s);

// --- sections

enum class Section { Recent, Almost, DontMiss, Hall, Search, Count };
const char* section_id(Section s); // "recent", "almost", "dont-miss", "hall", "search"
Section section_from_id(const std::string& id); // unknown: Recent
// LB/RB: the next or previous section, round.
Section step_section(Section s, int dir);

// --- sizes (physical px of the page)

struct CardLayout {
    double x = 0, y = 0, w = 0, h = 0; // the card
    double header = 0;                 // its header band
    double side_w = 0;                 // the side column (the card itself, by console)
    double chips = 0;                  // the section chips' row
    double row = 0, badge = 0;         // a list row, its badge
    bool two_columns = false;          // Almost there and Hall of Fame cards in two columns
    double tile = 0;                   // a card's height in Almost there / Hall of Fame
};
// The card over a page `page_w` x `page_h`, between `top` and `bottom` (above the hint band), at
// layout scale `u`. Badges never below 48 px.
CardLayout card_layout(double page_w, double top, double bottom, double u);

// --- asking about many games

// What a game asks for: with its set read today, only the unlocks (sets at most once a day; `force_set`
// asks it anyway). False: nothing to ask (no set for this ROM, known today, unless forced).
bool ask_for(GameAsk& a, const GameProgress* held, const std::string& today, bool force_set);
// The existing rule: a game may have changed when it was never read, its ROM changed, its last look
// failed, it ran since, or nothing was ever read.
bool may_have_changed(const GameAsk& a, const GameProgress* held, bool ran_since, bool never_updated);
// Refresh all's order: games never read (or whose last look failed) first, then those that ran
// since, then the rest, each in shelf order.
std::vector<std::string> refresh_order(const std::vector<GameAsk>& asks, const std::vector<GameProgress>& held,
                                       const std::set<std::string>& ran);
// Games asked when the card opens: at most what is left of the session's cap.
inline constexpr int kOpenAskCap = 24;
std::vector<std::string> open_asks(const std::vector<std::string>& changed, int asked_this_session, int cap = kOpenAskCap);

// One game at a time: each its own look (so sixty games never run out of one look's time).
class RefreshQueue {
public:
    void start(std::vector<std::string> games, bool all);
    bool active() const { return m_at < m_games.size() && !m_stopped; }
    bool all() const { return m_all; }
    const std::string& current() const; // the game to ask now ("" none)
    int total() const { return (int)m_games.size(); }
    int position() const { return (int)m_at + 1; } // "Checking 12 of 60"
    int done() const { return (int)m_at; }
    enum class Step { Next, Again, Stop };
    // What the look at current() said: the queue moves on, asks it again once (the service asked to
    // slow down: the shared pause makes the next request wait), or stops (refused, offline, a failed
    // secure connection, cancelled, slowed down twice, or two looks in a row timed out).
    Step answered(FetchResult r);
    void cancel();
    bool cancelled() const { return m_cancelled; }
    FetchResult stopped_by() const { return m_stop; }

private:
    std::vector<std::string> m_games;
    size_t m_at = 0;
    bool m_all = false, m_stopped = false, m_cancelled = false;
    int m_busy = 0, m_timeouts = 0;
    FetchResult m_stop = FetchResult::Ok;
};

// --- what the card shows, worked out once per change

// The held lists as one number: it changes when a list, an unlock, a hardcore flag, a date, a set
// update or the lists' place in memory changes (unlock times are not in the lists: the caller mixes
// in RunDates::version()). One pass over the lists, nothing allocated.
uint64_t progress_stamp(const std::vector<GameProgress>& held);

// The held lists by game id and ROM hash (one look-up per game instead of a walk of every list).
class HeldIndex {
public:
    explicit HeldIndex(const std::vector<GameProgress>& held);
    const GameProgress* find(const std::string& game, const std::string& md5) const;
    const GameProgress* find(const std::string& game) const; // any ROM of the game (the last held)

private:
    std::unordered_map<std::string, const GameProgress*> m_by, m_game;
};

// Every section's lists and the side column's totals for one state of the lists. The search
// keeps each achievement's folded words, so typing folds only the query.
struct Derived {
    Recent recent;
    std::vector<Almost> almost;
    std::vector<MissRow> miss;
    std::vector<Plaque> hall;
    Totals tot;
    Stars stars;
    std::vector<ConsoleTotal> consoles;
    std::vector<Hit> hits;
};
class CardCache {
public:
    // `owned` points into the held lists: give a new `stamp` whenever they or `owned` change.
    const Derived& get(const std::vector<Owned>& owned, uint64_t stamp, const std::string& since, const std::string& query,
                       const std::vector<std::string>& console_order);
    void clear() { m_ok = false; }
    int builds() const { return m_builds; }        // whole rebuilds
    int search_builds() const { return m_searches; } // searches run (the query or the lists changed)

private:
    struct Folded {
        int game, ach;
        std::string title, desc;
    };
    Derived m_d;
    std::vector<Folded> m_folded;
    bool m_ok = false, m_searched = false;
    uint64_t m_stamp = 0;
    std::string m_since, m_query;
    int m_builds = 0, m_searches = 0;
};

} // namespace pv::app::card
