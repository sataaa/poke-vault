// The toasts: short notes at the top of the stage or the bottom of a page. At most two show at
// once, stacked; an Undo is never pushed out by another toast; achievement unlocks wait for a free
// place rather than take one; a toast that cannot be shown now (the place it would take covers a
// game picture) waits without ageing, but an Undo's offer still runs out. Unlocks that cannot show
// while one game fills the screen are held, and summed up in one toast back on the stage. Pure
// rules; the drawing is the UI's.
#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>

namespace pv::app::toast {

enum class Kind { Plain, Link, Unlock, Undo };

struct Toast {
    uint64_t id = 0;
    Kind kind = Kind::Plain;
    std::string message, detail; // UTF-8; detail: a link's games, an unlock's game and points
    double len = 0;              // seconds it shows
    double t = 0;                // seconds shown so far
    bool logged = false;         // host.log has said where it is
    bool quiet = false;          // host.log leaves its words out (they name the account)
    double cued = -1;            // an unlock: its sounds have played up to this moment of its motion (-1: none yet)
    int count = 1;               // an unlock: how many unlocks it stands for
    // An unlock: its badge (the picture's key, "" none), the mode it was earned in, and the game's
    // count after it (`of` of `total`; 0: not known).
    std::string badge;
    bool hardcore = false;
    int of = 0, total = 0;
    // Its moment (app::moments::Moment as a number: plain, hardcore, upgrade, beaten, completed,
    // mastered); a celebration (beaten, completed, mastered) is never folded into another.
    int moment = 0;
    bool celebration = false;
    std::string game;              // the game's id (the ball's colour)
    std::string message2, detail2; // a celebration's words, after the badge has turned
    bool summary = false;          // the unlocks held in fullscreen, summed up: a press opens the panel
};

constexpr int kMaxShown = 2;
constexpr int kMaxWaiting = 3; // unlocks waiting; past it the last one stands for the rest
constexpr int kMaxHeld = 20;   // unlocks held in fullscreen; past it only their count is kept (and the celebrations)
constexpr double kFadeIn = 0.12, kFadeOut = 0.3;

// Its opacity at its age: fades in, then out at its end.
double alpha(const Toast& t);

struct Queue {
    std::vector<Toast> shown;  // the oldest first; at most kMaxShown
    std::deque<Toast> waiting; // unlocks
    std::deque<Toast> held;    // unlocks held while one game fills the screen with no margin to show them
    int held_folded = 0;                 // past kMaxHeld: plain unlocks held, kept only as a count
    std::vector<std::string> held_games; // and their games (for the summary's words)
    std::function<std::string(int)> many; // an unlock's message for n unlocks (from queue_unlock)
    uint64_t next_id = 1;

    // A toast now. A new Undo takes the place of the Undo shown, a new cable toast the place of the cable toast shown; any other toast takes a free place,
    // or the place of the oldest toast that is not an Undo. The same message shown again starts over.
    // Returns its id.
    uint64_t show(Toast t);
    // An unlock: it shows when a place is free, never in the place of another toast. Past
    // kMaxWaiting the last waiting one counts the rest (`many(n)`: its message for n unlocks).
    void queue_unlock(Toast t, const std::function<std::string(int)>& many);
    // Time passes for the first `places` toasts (the ones that can be shown now; the rest wait
    // without ageing) and for the Undo wherever it is: its offer ends on time even unseen, so
    // Ctrl+Z and Y cannot undo later. Toasts past their length end, then waiting unlocks take the
    // free places.
    // Returns the ids that ended.
    std::vector<uint64_t> step(double dt, int places);
    const Toast* undo() const; // the Undo shown, if any
    void drop(uint64_t id);
    void clear_unlocks(); // signed out: the waiting unlocks go, the ones shown and held too
    // One game fills the screen and no margin holds a toast: the unlocks shown and waiting are held
    // (they never show over the picture). Past kMaxHeld toasts held, the plain ones are kept only as
    // a count (and their games); the celebrations stay. Returns how many unlocks were held.
    int hold_unlocks();
    int held_count() const; // the unlocks held (a folded toast counts each)
    // Back on the stage: one held unlock shows as it was; more become one summary (`summary(n)`,
    // its words for n unlocks) followed by the celebrations among them, first of those waiting.
    void release_held(const std::function<Toast(int)>& summary);
    bool holding() const { return !held.empty() || held_folded > 0; }

private:
    void cap_waiting(); // past kMaxWaiting the last two plain ones waiting become one that counts both
};

// Where the toasts go: stacked from `first_y` (the first one's top when `dir` is +1, its bottom
// when -1), centred on `cx`, `gap` apart. A place is used only inside `bounds` and clear of every
// box in `avoid` (the game pictures); the stack stops at the first that is not.
struct Box {
    double x = 0, y = 0, w = 0, h = 0;
    bool intersects(const Box& o) const { return x < o.x + o.w && o.x < x + w && y < o.y + o.h && o.y < y + h; }
};
std::vector<Box> stack(const std::vector<std::pair<double, double>>& sizes, double cx, double first_y, int dir, double gap,
                       const std::vector<Box>& avoid, const Box& bounds);

// One game shown alone (fullscreen): the black margin beside its `picture` on the `page` that
// holds the widest and tallest of `sizes` at the largest scale (at most 1), `margin` in from its
// edges. A scale below kMinMarginScale means no room: the toasts wait for the stage.
constexpr double kMinMarginScale = 0.55;
struct Margin {
    double scale = 0; // 0: no margin holds them
    Box inner;        // where they stack, from its top down
};
Margin fullscreen_margin(const std::vector<std::pair<double, double>>& sizes, const Box& page, const Box& picture, double margin);
// Whether the unlocks are to be held: an unlock (not a summary) is shown and, measured by itself, no
// margin holds it. A link or Undo toast with no room never holds the unlocks.
bool hold_wanted(const std::vector<Toast>& shown, bool unlocks_fit);

} // namespace pv::app::toast
