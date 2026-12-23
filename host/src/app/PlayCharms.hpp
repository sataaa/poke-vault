// Achievements in play: what an emulator holds about each achievement while a game runs (a challenge
// under way, a count going up), read from the emulator's own memory, and the charms that show it
// beside the game. The emulator decides everything about achievements; nothing is worked out here,
// and nothing is ever written to it. No Windows or Siv3D code, so it can be tested on its own.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "Stage.hpp"

namespace pv::app::charms {

// One achievement as the emulator has it now.
struct Live {
    uint32_t id = 0;
    bool active = false;  // not unlocked (nor turned off)
    bool primed = false;  // a challenge under way: only its last condition is missing
    bool percent = false; // its count is meant as a percentage
    uint32_t value = 0, target = 0; // its count (target 0: it counts nothing)
    uint8_t unlocked = 0;  // bit 0: in softcore, bit 1: in hardcore
};

// Where one exact build of an emulator keeps its achievements (rcheevos' rc_client). A build that is
// not listed is never read.
struct Build {
    const char* sha256;   // of the program
    uint64_t client_at;   // where the pointer to the client is, from the program's start
    uint32_t game_subsets; // the fields' places
    uint32_t subset_count, subset_list, subset_next;
    uint32_t item_size, item_id, item_state, item_category, item_unlocked, item_trigger;
    uint32_t trigger_value, trigger_target, trigger_state, trigger_percent;
};
// The build with this SHA-256 (lower case), or null.
const Build* known_build(const std::string& sha256);

// The program of one running game: its build, when it is a known one, and where it lies in memory.
struct Program {
    const Build* build = nullptr;
    uint64_t base = 0;
    bool readable() const { return build && base; }
};
// Asked once for every game started, never kept for the next: the file at the same path may be another
// one by then (the runtime installed, updated or repaired meanwhile). `base` is asked for a known build
// only, so nothing at all is read of any other program.
Program identify(const std::filesystem::path& program, const std::function<std::string(const std::filesystem::path&)>& sha256,
                 const std::function<uint64_t()>& base);

// Reads `size` bytes at an address of the emulator; false when it cannot.
using ReadAt = std::function<bool(uint64_t address, void* out, size_t size)>;
// The achievements of the game (its id on RetroAchievements) the program at `base` runs. False, and
// nothing in `out`, when it has no such game loaded or anything does not add up. Only the game's lists
// are followed: never the account's fields.
bool read_live(const ReadAt& read, uint64_t base, const Build& build, uint32_t game_id, std::vector<Live>* out);

// The achievements unlocked between two looks at one game. What was unlocked before is there from the first
// look on (the emulator fills it in before the game counts as loaded).
struct Gained {
    uint32_t id = 0;
    bool hardcore = false;
};
std::vector<Gained> gained(const std::vector<Live>& was, const std::vector<Live>& now);

// Whether a count going from `was` to `now` is worth a charm: a step up, not a save being loaded; large
// counts (steps, money) and percentages only as another percent is reached.
bool worth_showing(uint32_t was, uint32_t now, uint32_t target, bool percent);

enum class Kind { Primed, Counting, Over };
struct Charm {
    uint32_t id = 0;
    Kind kind = Kind::Primed;
    double age = 0;  // since it dropped
    double t = 0;    // since what it says last changed
    double out = -1; // since it began to go (-1: it stays)
    uint32_t value = 0, target = 0;
    bool percent = false;
    // Whether its words show: a challenge's name only at first, then just the badge.
    bool words() const;
};

inline constexpr double kWords = 5.0;  // a challenge's name shows this long
inline constexpr double kCount = 4.0;  // a count's charm stays this long after its last step
inline constexpr double kOver = 2.5;   // "Challenge over"
inline constexpr double kGone = 0.35;  // a charm going away
inline constexpr int kMostShown = 3;   // charms at once beside one game; the rest as a number

// One game's charms.
class Tracker {
public:
    void step(double dt);
    void look(const std::vector<Live>& now); // what the emulator says now; empty: no game, all charms go
    void clear();
    const std::vector<Charm>& charms() const { return m_charms; }
    // The charms that show, oldest first (indices): counts and endings before challenges, the newest
    // challenges first. `more`: the challenges left out.
    std::vector<size_t> shown(int* more) const;

private:
    struct Seen {
        uint32_t value = 0;
        double primed_at = -1, off_at = -1, rose_at = -1;
    };
    Charm* find(uint32_t id);
    double m_now = 0, m_loaded_at = -10; // when a save last seemed to load
    std::map<uint32_t, Seen> m_seen;
    std::vector<Charm> m_charms;
};

// A game's achievement list, needed before anything of it can be told while it runs: asked for when a
// game starts without one (the achievements were never opened), again a few times when that fails.
class ListAsk {
public:
    static constexpr int kTries = 3;
    static constexpr double kAgain = 60;
    // Whether to ask now; counted as asked. `busy`: another look is on its way.
    bool due(bool missing, bool busy, double now);

private:
    int m_tries = 0;
    double m_next = 0;
};

// Where a charm hangs. Beside the handheld (`anchor`) at `hang_y`, on either side, else under it; with one
// game fullscreen, from the page's top in the black beside its picture (`anchor`). Never on anything of
// `avoid` (game pictures, handhelds, cables' boxes, toasts, the other charms): empty when there is no place.
struct Wish {
    double w = 0, h = 0;
    bool right_first = false; // counts hang on the right, challenges on the left
    StageRect was;            // where it hung in the frame before: kept while it is free
    double shorter = 0;       // under the handheld its cord may be this much shorter
};
StageRect hang(const Wish& wish, const StageRect& anchor, double hang_y, bool fullscreen, const StageRect& page,
               const std::vector<StageRect>& avoid, double gap);

} // namespace pv::app::charms
