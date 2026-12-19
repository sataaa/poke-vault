#include "UnlockMoments.hpp"

#include <algorithm>
#include <cmath>

namespace pv::app::moments {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTurned = kGrey + kFlip;                  // the badge is in colour
constexpr double kBallIn = kTurned + kBallTurn;            // the ball is in the badge's place
constexpr double kShut = kBallIn + 3 * kWobble;            // the ball clicks shut
constexpr double kPinDown = kTurned + kPin;                // the pin lands
// A moment asked for at a time a step begins (a picture at 360 ms) shows that step, whatever the rounding.
constexpr double kEps = 1e-8;

double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }
double ease_in_out(double p) { return p < 0.5 ? 4 * p * p * p : 1 - std::pow(-2 * p + 2, 3) / 2; }
double ease_out(double p) { return 1 - std::pow(1 - p, 3); }

bool sweeps(Moment m, bool hardcore) { return hardcore && m != Moment::Completed && m != Moment::Mastered; }
bool has_ball(Moment m) { return m == Moment::Completed || m == Moment::Mastered; }

} // namespace

const char* moment_name(Moment m) {
    switch (m) {
    case Moment::Plain: return "plain";
    case Moment::Hardcore: return "hardcore";
    case Moment::Upgrade: return "upgrade";
    case Moment::Beaten: return "beaten";
    case Moment::Completed: return "completed";
    case Moment::Mastered: return "mastered";
    }
    return "plain";
}

Before before_unlock(const cheevos::GameProgress* game, uint32_t id) {
    Before b;
    if (!game) return b;
    // In the game's own set or one of its subsets (whose unlocks never move the game's ribbon).
    if (const cheevos::Achievement* a = cheevos::find_achievement(*game, id)) {
        b.listed = true;
        b.unlocked = a->unlocked;
        b.hardcore = a->hardcore;
    }
    if (b.listed) b.ribbon = badges::ribbon_of(*game);
    return b;
}

Moment moment_of(const Before& before, bool hardcore, badges::Ribbon after) {
    const Moment mode = hardcore ? Moment::Hardcore : Moment::Plain;
    if (!before.listed) return mode;
    const bool changed = !before.unlocked || (hardcore && !before.hardcore);
    if (!changed) return mode; // the same unlock again
    if (after != before.ribbon) {
        if (after == badges::Ribbon::Mastered) return Moment::Mastered;
        if (after == badges::Ribbon::Completed) return Moment::Completed;
        if (after == badges::Ribbon::Beaten && before.ribbon == badges::Ribbon::None) return Moment::Beaten;
    }
    if (before.unlocked && !before.hardcore && hardcore) return Moment::Upgrade;
    return mode;
}

double toast_length(Moment m, int waiting) {
    switch (m) {
    case Moment::Upgrade: return 3.0;
    case Moment::Beaten: return 5.0;
    case Moment::Completed:
    case Moment::Mastered: return 6.0;
    default: return waiting >= 2 ? 3.0 : 4.0;
    }
}

Look look_at(Moment m, bool hardcore, double t, bool animations) {
    Look l;
    l.gold = hardcore ? 1 : 0;
    t = std::max(0.0, t) + kEps;
    if (!animations) {
        // One 80 ms fade to the end: no turning, no light, no wobble, no stars.
        const double k = clamp01(t / kOffFade);
        if (m == Moment::Upgrade) {
            l.gold = k;
        } else {
            l.colour = k;
            l.frame = k;
        }
        if (celebrates(m)) l.line = k;
        if (m == Moment::Beaten) l.pin = 1;
        if (has_ball(m)) {
            l.ball = 1;
            l.shut = true;
        }
        return l;
    }
    l.bar = ease_out(clamp01(t / kBar));
    if (m == Moment::Upgrade) {
        // Already in colour: its silver frame turns gold.
        l.gold = ease_in_out(clamp01((t - kGrey) / kFlip));
    } else if (t < kGrey) {
        l.colour = 0;
        l.frame = 0;
    } else if (t < kTurned) {
        // It turns over on its upright axis: grey on the way out, in colour on the way back, its frame drawing on.
        const double e = ease_in_out((t - kGrey) / kFlip);
        l.flip = std::abs(std::cos(kPi * e));
        l.colour = e >= 0.5 ? 1 : 0;
        l.frame = clamp01((e - 0.5) * 2);
    }
    if (sweeps(m, hardcore) && t >= kTurned && t < kTurned + kSweep) l.sweep = (t - kTurned) / kSweep;
    if (celebrates(m)) l.line = t < kTurned ? 0 : ease_out(clamp01((t - kTurned) / kLine));
    if (m == Moment::Beaten && t >= kTurned) l.pin = clamp01((t - kTurned) / kPin);
    if (has_ball(m) && t >= kTurned) {
        if (t < kBallIn) {
            // The badge turns over once more and the ball comes round in its place.
            const double e = ease_in_out((t - kTurned) / kBallTurn);
            if (e < 0.5) {
                l.flip = std::abs(std::cos(kPi * e));
            } else {
                l.ball = 1;
                l.ball_turn = std::abs(std::cos(kPi * e));
            }
        } else {
            l.ball = 1;
            if (t < kShut) {
                // Three wobbles, each smaller, side to side.
                const int i = std::min(2, (int)((t - kBallIn) / kWobble));
                const double q = (t - kBallIn - i * kWobble) / kWobble;
                static const double amp[3] = {0.32, 0.24, 0.16};
                l.tilt = std::sin(kPi * q) * amp[i] * (i % 2 ? -1 : 1);
            } else {
                l.shut = true;
                if (t < kShut + kStars) l.stars = (t - kShut) / kStars;
            }
        }
    }
    return l;
}

double motion_end(Moment m, bool hardcore, bool animations) {
    if (!animations) return kOffFade;
    double end = kBar;
    if (sweeps(m, hardcore)) end = std::max(end, kTurned + kSweep);
    if (m == Moment::Beaten) end = std::max(end, kPinDown);
    if (has_ball(m)) end = std::max(end, kShut + kStars);
    return end;
}

std::string phase_name(Moment m, bool hardcore, double t, bool animations) {
    const Look l = look_at(m, hardcore, t, animations);
    t = std::max(0.0, t) + kEps;
    if (t >= motion_end(m, hardcore, animations)) return "still";
    if (!animations) return "fade";
    if (l.stars >= 0) return "stars";
    if (l.shut) return "shut";
    if (l.ball > 0 && l.ball_turn >= 1) return "wobble";
    if (l.ball > 0 || (has_ball(m) && t >= kTurned)) return "ball";
    if (l.pin >= 0 && l.pin < 1) return "pin";
    if (l.sweep >= 0) return "sweep";
    if (m == Moment::Upgrade) return l.gold > 0 && l.gold < 1 ? "gold" : t < kGrey ? "silver" : "colour";
    if (l.flip < 1 || (t >= kGrey && t < kTurned)) return "turning";
    if (l.colour <= 0) return "grey";
    return "colour";
}

std::vector<Cued> cues(Moment m, bool hardcore, bool animations) {
    (void)hardcore;
    std::vector<Cued> out;
    const double later = animations ? 0 : kOffFade;
    switch (m) {
    case Moment::Upgrade:
        out.push_back({0, Cue::Tick});
        out.push_back({animations ? kTurned : later, Cue::Chime});
        break;
    case Moment::Beaten:
        out.push_back({0, Cue::Chime});
        out.push_back({animations ? kPinDown : later, Cue::Seat});
        break;
    case Moment::Completed:
    case Moment::Mastered:
        out.push_back({0, Cue::Chime});
        out.push_back({animations ? kShut : later, Cue::Seat});
        break;
    default: out.push_back({0, Cue::Chime}); break;
    }
    return out;
}

std::vector<Cue> cues_between(Moment m, bool hardcore, bool animations, bool sounds, double from, double to) {
    std::vector<Cue> out;
    if (!sounds) return out;
    for (const Cued& c : cues(m, hardcore, animations))
        if ((from < 0 ? c.at >= 0 : c.at > from) && c.at <= to) out.push_back(c.cue);
    return out;
}

bool beside_fits(const StageRect& panel, const std::vector<StageRect>& devices, double gap) {
    if (devices.empty() || panel.w <= 0 || panel.h <= 0) return false;
    for (const StageRect& d : devices) {
        const bool apart = panel.x + panel.w + gap <= d.x || d.x + d.w + gap <= panel.x || panel.y + panel.h + gap <= d.y ||
                           d.y + d.h + gap <= panel.y;
        if (!apart) return false;
    }
    return true;
}

double beside_room(const StageRect& panel, const std::vector<StageRect>& devices, double gap) {
    if (devices.empty() || panel.w <= 0 || panel.h <= 0) return -1;
    double w = panel.w;
    for (const StageRect& d : devices) {
        const bool apart_v = panel.y + panel.h + gap <= d.y || d.y + d.h + gap <= panel.y;
        if (!apart_v && d.x + d.w + gap > panel.x) w = std::min(w, d.x - gap - panel.x);
    }
    return w;
}

double beside_width(const StageRect& panel, const std::vector<StageRect>& devices, double gap, double min_w) {
    const double w = beside_room(panel, devices, gap);
    return w > 0 && w >= min_w ? w : 0;
}

} // namespace pv::app::moments
