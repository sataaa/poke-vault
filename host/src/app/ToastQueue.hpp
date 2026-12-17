// The toasts: short notes at the top of the stage or the bottom of a page. At most two show at
// once, stacked; an Undo is never pushed out by another toast; achievement unlocks wait for a free
// place rather than take one; a toast that cannot be shown now (the place it would take covers a
// game picture) waits without ageing, but an Undo's offer still runs out. Pure rules; the drawing is the UI's.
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
    bool announced = false;      // its sound has played
    int count = 1;               // an unlock: how many unlocks it stands for
    // An unlock: its badge (the picture's key, "" none), the mode it was earned in, and the game's
    // count after it (`of` of `total`; 0: not known).
    std::string badge;
    bool hardcore = false;
    int of = 0, total = 0;
};

constexpr int kMaxShown = 2;
constexpr int kMaxWaiting = 3; // unlocks waiting; past it the last one stands for the rest
constexpr double kFadeIn = 0.12, kFadeOut = 0.3;

// Its opacity at its age: fades in, then out at its end.
double alpha(const Toast& t);

struct Queue {
    std::vector<Toast> shown;  // the oldest first; at most kMaxShown
    std::deque<Toast> waiting; // unlocks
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
    void clear_unlocks(); // signed out: the waiting unlocks go, the ones shown too

private:
    void cap_waiting(); // past kMaxWaiting the last two waiting become one that counts both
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

} // namespace pv::app::toast
