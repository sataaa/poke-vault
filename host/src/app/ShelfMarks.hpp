// The shelf's achievement marks: a progress strip under each game (gold for the hardcore share,
// silver for the softcore share), a pin for a beaten game, a cart-wide plaque for a completed
// (silver) or mastered (gold) one, a gap notch on the plaque once a set update re-opens the game,
// and the line on the selected game's card. Read from the achievements kept on disk only (never a
// request of its own). The carts themselves never change. Pure rules, no drawing.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "AchievementProgress.hpp"
#include "UnlockDates.hpp"

namespace pv::app::marks {

using cheevos::GameProgress;
using cheevos::Ribbon;

struct Mark {
    bool strip = false;        // a progress strip shows under the game
    double hard = 0, soft = 0; // shares of the set: unlocked in hardcore, unlocked in softcore only
    Ribbon level = Ribbon::None; // a pin (Beaten) or a plaque (Completed, Mastered)
    bool gold = false;         // the pin's or the plaque's metal: gold for hardcore, silver for softcore
    bool gap = false;          // the plaque of what it reached before a set update re-opened it
    bool plaque() const { return level == Ribbon::Completed || level == Ribbon::Mastered; }
    bool pin() const { return level == Ribbon::Beaten; }
};

// What one game shows. `show`: Settings' "Show progress on the shelf"; `signed_in`: an account is
// held; `p`: its list as kept (null: none yet). Nothing with the switch off, while signed out (or
// never signed in), or for a game with no set or no list kept. A plaque takes the strip's place
// (it is the strip filled).
Mark mark_of(const GameProgress* p, bool show, bool signed_in);
// Beaten with hardcore unlocks only (the pin's gold).
bool beaten_in_hardcore(const GameProgress& g);

// The line on the selected game's card.
struct Line {
    enum class Kind { None, Progress, Done } kind = Kind::None;
    int got = 0, total = 0;
    int hard = 0;               // of `got`, unlocked in hardcore (the ring's gold arc)
    uint32_t points = 0;        // points unlocked
    std::string next;           // the next progression achievement's title (Progress; empty: none)
    bool beaten = false;        // Progress: the game is beaten (its pin)
    bool reopened = false;      // Progress: a set update re-opened a completed or mastered game
    Ribbon level = Ribbon::None; // Done: Completed or Mastered
    bool gold = false;
    std::string day;            // Done: the day it was reached ("2026-12-17"; empty: not known in this run)
};
// The one rule for whether the card shows the line (and so has its stop): its kind is not None.
// None with the switch off, signed out, or without a set; Done once completed or mastered (its day
// only when the unlock times known in this run, `d`, show it; never made up); else Progress.
Line line_of(const GameProgress* p, bool show, bool signed_in, const dates::GameDates* d = nullptr);
inline bool has_line(const Line& l) { return l.kind != Line::Kind::None; }

// --- motion (seconds)

// A mark landing on the board: it drops from above for kLandTime and settles with the seat click.
constexpr double kLandTime = 0.36;
// The drop left at `t` (1: a whole drop above, 0: on the board); Animations off: on the board at once.
double land_drop(double t, bool animations);
// The light across a plaque as its game is selected: where it is (0..1 along the plaque) at `t`,
// -1 when there is none (before, after, or Animations off).
constexpr double kSweepTime = 0.24;
double sweep_at(double t, bool animations);

// The moments that land a mark on the board the next time the Library shows: a game beaten,
// completed or mastered. Each game keeps its highest moment until then.
void note_reached(std::map<std::string, Ribbon>& waiting, const std::string& game, Ribbon level);
// After a look at the service: each game whose `best` rose over what was held before it (a level
// reached on another device, or before this PC looked) waits to land too. A game not held before (its
// first look) lands nothing; a level already held never lands again.
void note_raised(std::map<std::string, Ribbon>& waiting, const std::vector<GameProgress>& before,
                 const std::vector<GameProgress>& after);

} // namespace pv::app::marks
