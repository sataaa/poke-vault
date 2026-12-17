// Unlock moments: what an achievement's unlock looks and sounds like in its toast. Which moment an
// unlock is (a plain unlock, a hardcore one, a softcore one earned again in hardcore, the game
// beaten, completed or mastered), how long its toast stays, what its picture does at each moment of
// its life (the badge turning over from grey to colour, the light across a gold frame, the ball that
// wobbles three times and clicks shut, the pin) and when its sounds play. Also where the panel may
// open beside a game on the stage. Pure rules; the drawing is the UI's.
#pragma once

#include <string>
#include <vector>

#include "AchievementProgress.hpp"
#include "BadgeCase.hpp"
#include "Stage.hpp"

namespace pv::app::moments {

enum class Moment { Plain, Hardcore, Upgrade, Beaten, Completed, Mastered };
const char* moment_name(Moment m); // "plain", "hardcore", "upgrade", "beaten", "completed", "mastered"
// A celebration: the game beaten, completed or mastered. It is never folded into "N unlocked".
inline bool celebrates(Moment m) { return m == Moment::Beaten || m == Moment::Completed || m == Moment::Mastered; }

// What was known before the unlock was put in the game's list.
struct Before {
    bool listed = false;   // the game's list was held and has this achievement
    bool unlocked = false; // it was unlocked already (in either mode)
    bool hardcore = false; // it was unlocked in hardcore already
    badges::Ribbon ribbon = badges::Ribbon::None;
};
// The state of the game's list before an unlock of `id` goes in (`game` null: no list held).
Before before_unlock(const cheevos::GameProgress* game, uint32_t id);
// The moment of an unlock earned in `hardcore`, with the game's ribbon after it. The game reaching
// a ribbon wins (mastered, completed, beaten); then a softcore unlock earned again in hardcore;
// then the mode. An unlock of a game with no list held, or one already unlocked in that mode, is
// a plain (or hardcore) unlock.
Moment moment_of(const Before& before, bool hardcore, badges::Ribbon after);

// Seconds the toast stays: 4 (3 each with two or more waiting), an upgrade 3, beaten 5, completed
// or mastered 6.
double toast_length(Moment m, int waiting);

// --- its picture over time ------------------------------------------------------------------
// The clock `t` starts once the toast has faded in. With animations off nothing turns, wobbles or
// bursts: the picture fades to its end in 80 ms.
constexpr double kGrey = 0.12;      // the badge sits grey with its padlock
constexpr double kFlip = 0.24;      // then turns over to colour
constexpr double kSweep = 0.20;     // a light across a gold frame
constexpr double kLine = 0.12;      // the second line changes (beaten, the celebration's words)
constexpr double kPin = 0.24;       // the pin drops in
constexpr double kBallTurn = 0.12;  // the badge turns over into the ball
constexpr double kWobble = 0.16;    // each of the three wobbles
constexpr double kStars = 0.44;     // the stars burst
constexpr double kOffFade = 0.08;   // animations off: the one fade
constexpr double kBar = 0.6;        // the game's bar ticks forward

struct Look {
    double flip = 1;    // the badge's width as it turns (1 flat, 0 edge on)
    double colour = 1;  // 0 grey with its padlock .. 1 in colour (a fade only with animations off)
    double frame = 1;   // how far its frame has drawn on (0..1)
    double gold = 1;    // the frame's metal: 0 silver .. 1 gold (an upgrade turns it)
    double sweep = -1;  // the light across a gold frame, 0..1 (-1: none)
    double line = 0;    // 0 the unlock's words .. 1 the celebration's words (beaten, completed, mastered)
    double pin = -1;    // the pin dropping in, 0..1 (-1: none)
    double ball = 0;    // 0 the badge .. 1 the ball in its place (completed, mastered)
    double ball_turn = 1; // the ball's width as it turns into view (1 flat)
    double tilt = 0;    // the ball's wobble, radians (its bottom stays put)
    bool shut = false;  // the ball has clicked shut
    double stars = -1;  // the six stars, 0..1 (-1: none)
    double bar = 1;     // the game's bar, from the count before (0) to the count after (1)
};
Look look_at(Moment m, bool hardcore, double t, bool animations);
// When the moment's motion is over (its picture stays as it is then).
double motion_end(Moment m, bool hardcore, bool animations);
// A name for the checks: "grey", "turning", "colour", "sweep", "pin", "ball", "wobble", "shut", "stars", "still".
std::string phase_name(Moment m, bool hardcore, double t, bool animations);

// --- its sounds ------------------------------------------------------------------------------
enum class Cue { Tick, Chime, Seat };
struct Cued {
    double at = 0;
    Cue cue = Cue::Chime;
};
// Every sound of the moment and when (an unlock chimes; an upgrade ticks then chimes; beaten and
// mastered add the seat click as the pin lands or the ball shuts).
std::vector<Cued> cues(Moment m, bool hardcore, bool animations);
// The sounds due in (from, to] (from < 0: from the start, its first sound included). None with
// sounds off (Settings' UI sounds off, or a muted run).
std::vector<Cue> cues_between(Moment m, bool hardcore, bool animations, bool sounds, double from, double to);

// --- beside a game ----------------------------------------------------------------------------
// The panel may open beside the games (no scrim, the game keeps the keyboard) only when its
// rectangle, `gap` px apart, touches none of the handhelds. No handhelds known (a TV and console
// stage): never beside.
bool beside_fits(const StageRect& panel, const std::vector<StageRect>& devices, double gap);
// The panel's width beside the games: as wide as `panel`, narrowed (never below `min_w`) to end
// `gap` px left of every handheld beside it; 0 when even `min_w` would touch one, or none is known.
double beside_width(const StageRect& panel, const std::vector<StageRect>& devices, double gap, double min_w);
// The room beside the handhelds for a panel at `panel` (at most its width; it may be below any
// floor, or negative); -1 when no handheld is known.
double beside_room(const StageRect& panel, const std::vector<StageRect>& devices, double gap);

} // namespace pv::app::moments
