// The host's one interaction layer, without a window: the motion tokens (durations, distances,
// curves), the spring and fade every eased change uses, the Animations off rules, the page
// cross-fade, and the press/release state machine of every clickable. Plain C++ so the host
// tests check it directly; the widgets (Widgets.cpp) feed it the pointer and draw what it says.
//
// The values are the defaults of the design documents; change them here and every screen follows.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace pv::ui::motion {

// Durations, in seconds.
inline constexpr double kPress = 0.060;    // pressed look in
inline constexpr double kHoverIn = 0.080;  // hover overlay in
inline constexpr double kHoverOut = 0.120; // hover overlay out
inline constexpr double kQuick = 0.120;
inline constexpr double kDialog = 0.160;
inline constexpr double kPage = 0.160;     // tab and page change
inline constexpr double kStep = 0.180;
inline constexpr double kDevice = 0.200;
inline constexpr double kCollapse = 0.240;
inline constexpr double kSpringSettle = 0.120; // the spring is within 1 % of its target after this
inline constexpr double kOffFadeMax = 0.080;   // with Animations off, fades are at most this long

// The physical moments that keep their values (and the ease-out curve).
inline constexpr double kCartSeat = 0.18;     // the cart slides into the slot, the handheld rises
inline constexpr double kPowerOnLine = 0.22;  // a bright line opens to the full screen
inline constexpr double kShelfCollapse = 0.24;
inline constexpr double kPowerOffLine = 0.20; // the screen shrinks to a line
inline constexpr double kCablePlug = 0.26;
inline constexpr double kCableUnplug = 0.22;

// Distances, in reference pixels, and the pressed look.
inline constexpr double kPageSlide = 24;
inline constexpr double kCartLift = 20;      // the selected cart
inline constexpr double kCartHoverLift = 6;  // a hovered cart
inline constexpr double kCartPressDip = 2;   // a pressed cart
inline constexpr double kPressScale = 0.97;  // a pressed pill
inline constexpr double kPressDarken = 0.08; // ink over a pressed pill (light themes)
inline constexpr double kPressDarkenDark = 0.20; // black over a pressed pill (dark themes)

// Curves.
inline double clamp01(double t) { return t < 0 ? 0 : (t > 1 ? 1 : t); }
inline double ease_out(double t) { // cubic out
    t = clamp01(t);
    return 1 - (1 - t) * (1 - t) * (1 - t);
}
inline double ease_in_out(double t) { // cubic in-out
    t = clamp01(t);
    return t < 0.5 ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3) / 2;
}

// How long a movement and a fade last: movements are instant cuts with Animations off,
// fades shrink to at most kOffFadeMax.
inline double move_time(double seconds, bool animations) { return animations ? seconds : 0.0; }
inline double fade_time(double seconds, bool animations) {
    return animations ? seconds : std::min(seconds, kOffFadeMax);
}

// A critically damped spring: no overshoot from rest, frame-rate independent (closed form).
struct Spring {
    double x = 0, v = 0;
    // (1 + u) e^-u = 1 % at u = 6.64: the stiffness that is within 1 % after `settle` seconds.
    static double omega_for(double settle) { return 6.65 / std::max(settle, 1e-6); }
    void step(double target, double dt, bool animations, double settle = kSpringSettle) {
        if (!animations || dt <= 0) {
            if (!animations) x = target, v = 0;
            return;
        }
        const double w = omega_for(settle), x0 = x - target, e = std::exp(-w * dt);
        const double c = v + w * x0;
        x = target + (x0 + c * dt) * e;
        v = (v - w * c * dt) * e;
        if (std::abs(x - target) < 0.01 && std::abs(v) < 0.5) x = target, v = 0;
    }
};

// A level that rises in `in` seconds and falls in `out` seconds (hover, pressed look).
struct Fade {
    double v = 0;
    void step(bool on, double dt, double in, double out) {
        if (on) v = in <= 0 ? 1.0 : std::min(1.0, v + dt / in);
        else v = out <= 0 ? 0.0 : std::max(0.0, v - dt / out);
    }
    double eased() const { return ease_out(v); }
};

// The page cross-fade: the old page's picture stays under the new page, which fades in while it
// slides `kPageSlide` px in tab order (dir +1: from the right). Instant with Animations off.
struct PageBlend {
    bool active = false; // false: only the new page, in place
    double new_alpha = 1, new_dx = 0;
};
inline PageBlend page_blend(double t, int dir, bool animations) {
    PageBlend b;
    if (!animations || t < 0 || t >= kPage) return b;
    b.active = true;
    b.new_alpha = ease_in_out(t / kPage);
    b.new_dx = dir * kPageSlide * (1 - ease_out(t / kPage));
    return b;
}

// One game fullscreen: on enter its picture grows from its handheld's screen to the fullscreen
// picture, on leave it shrinks back onto the screen (kSoloMove, eased in and out); a switch to
// another game cross-fades the two pictures (kSoloSwitch). The game's own window shows only once it
// is over. Cuts with Animations off, and when either end has no size (nowhere to grow from).
inline constexpr double kSoloMove = kDevice;   // 0.200
inline constexpr double kSoloSwitch = kStep;   // 0.180
struct Box {
    double x = 0, y = 0, w = 0, h = 0;
};
struct SoloFly {
    bool active = false; // false: over, the picture at `to` (its window may show)
    Box rect;            // where the picture is drawn now
    double k = 1;        // eased progress, 0 at `from`, 1 at `to`
};
inline SoloFly solo_fly(const Box& from, const Box& to, double t, bool animations) {
    SoloFly f;
    f.rect = to;
    const double d = move_time(kSoloMove, animations);
    if (d <= 0 || t >= d || from.w <= 0 || from.h <= 0 || to.w <= 0 || to.h <= 0) return f;
    f.active = true;
    f.k = ease_in_out(t / d);
    f.rect = Box{from.x + (to.x - from.x) * f.k, from.y + (to.y - from.y) * f.k, from.w + (to.w - from.w) * f.k,
                 from.h + (to.h - from.h) * f.k};
    return f;
}
// The switch: the new game's picture fades in over the old one's. Where both pictures take the same
// place the old one stays whole beneath (no dip in brightness, as page_blend); else it fades out.
struct SoloSwitch {
    bool active = false; // false: only the new picture, its window may show
    double new_alpha = 1, old_alpha = 0;
};
inline SoloSwitch solo_switch(double t, bool animations, bool same_place) {
    SoloSwitch s;
    const double d = move_time(kSoloSwitch, animations);
    if (d <= 0 || t >= d) return s;
    s.active = true;
    s.new_alpha = ease_in_out(t / d);
    s.old_alpha = same_place ? 1.0 : 1 - s.new_alpha;
    return s;
}
// A picture's place on a page that changed size meanwhile (the window went fullscreen, or back): its
// centre keeps its place in the page, its size grows or shrinks by one factor (its shape stays).
inline Box box_on_page(const Box& b, double from_w, double from_h, double to_w, double to_h) {
    if (from_w <= 0 || from_h <= 0) return {};
    const double sx = to_w / from_w, sy = to_h / from_h, k = std::min(sx, sy);
    const double cx = (b.x + b.w / 2) * sx, cy = (b.y + b.h / 2) * sy, w = b.w * k, h = b.h * k;
    return Box{cx - w / 2, cy - h / 2, w, h};
}

// The view's motion from frame to frame: which game's picture moves and how, for how long so far,
// and where from. Plain, so the tests drive it with made-up time; the UI draws what it says.
enum class SoloKind { None, Enter, Leave, Switch };
inline const char* solo_kind_name(SoloKind k) {
    return k == SoloKind::Enter ? "enter" : k == SoloKind::Leave ? "leave" : k == SoloKind::Switch ? "switch" : "none";
}
inline constexpr double kSoloFrameMost = 1.0 / 30; // a slow frame (the window turning fullscreen) moves it no further
inline constexpr double kSoloFailsafe = 1.0;       // past its time and still not ended where it is drawn: it ends anyway
struct SoloMotion {
    SoloKind kind = SoloKind::None;
    uint64_t serial = 0;     // the game whose picture moves (on a switch: the new one)
    uint64_t old_serial = 0; // on a switch: the game shown before
    double t = 0;            // seconds of motion so far
    int frames = 0;          // frames so far (host.log says how many when it ends)
    Box from;                // where the picture starts, on a page of from_w x from_h
    double from_w = 0, from_h = 0;
    Box drawn;               // where it was last drawn, on a page of drawn_w x drawn_h
    double drawn_w = 0, drawn_h = 0;
    bool have_drawn = false;

    bool active() const { return kind != SoloKind::None; }
    // This game's window waits unseen: its picture is the one moving (or, on a switch, fading out).
    bool hides(uint64_t s) const { return active() && s != 0 && (s == serial || (kind == SoloKind::Switch && s == old_serial)); }
    // Where the picture starts on a page of this size (the window may have changed size meanwhile).
    Box start_on(double page_w, double page_h) const { return box_on_page(from, from_w, from_h, page_w, page_h); }

    struct Begun {
        bool started = false;    // false: a cut (Animations off, or no page laid out yet)
        bool turns_back = false; // it starts where the motion before left this game's picture
        SoloKind replaced = SoloKind::None; // the motion it ended, with how far that one got
        int replaced_frames = 0;
        double replaced_t = 0;
    };
    // A motion of `k` begins for game `s` (`old` the game shown before, on a switch), its picture now
    // at `screen` on a page of page_w x page_h. Any motion under way ends; one of the same game that
    // was drawn hands over where it left the picture, so a motion that turns back never jumps.
    Begun begin(SoloKind k, uint64_t s, uint64_t old, const Box& screen, double page_w, double page_h, bool animations) {
        Begun b;
        b.replaced = kind, b.replaced_frames = frames, b.replaced_t = t;
        const SoloMotion was = *this;
        *this = {};
        if (!animations || page_w <= 0 || page_h <= 0 || k == SoloKind::None) return b;
        kind = k, serial = s, old_serial = old;
        b.started = true;
        b.turns_back = was.active() && was.have_drawn && was.serial == s;
        if (b.turns_back) from = was.drawn, from_w = was.drawn_w, from_h = was.drawn_h;
        else from = screen, from_w = page_w, from_h = page_h;
        return b;
    }
    void drew(const Box& r, double page_w, double page_h) {
        if (!active()) return;
        drawn = r, drawn_w = page_w, drawn_h = page_h, have_drawn = true;
    }
    // One frame on. False when it has run past its time by kSoloFailsafe without being ended where it
    // is drawn (its game is no longer drawn): then it ends here.
    bool step(double dt) {
        if (!active()) return true;
        t += std::min(std::max(dt, 0.0), kSoloFrameMost);
        frames++;
        if (t <= std::max(kSoloMove, kSoloSwitch) + kSoloFailsafe) return true;
        *this = {};
        return false;
    }
    void end() { *this = {}; }
};

} // namespace pv::ui::motion

namespace pv::ui::ix {

// The left button in one frame.
struct Pointer {
    bool down = false; // went down this frame
    bool held = false; // is down
    bool up = false;   // went up this frame
};

// The left button as the sources see it in one frame. The engine reports the button only while
// its window has the keyboard focus, so a click that activates the window (a game window had the
// foreground) can reach it late or not at all; the window's own button messages and the device
// state fill the gap.
struct RawPointer {
    bool down = false, held = false, up = false; // the engine's report
    int message_downs = 0, message_ups = 0;      // button-down and button-up messages the window got
    bool device_held = false;                    // the button is down on the device now
};

// One press and one release per click, whichever source saw it first; a source that reports the
// same press later adds nothing.
class PointerTracker {
public:
    Pointer step(const RawPointer& r) {
        Pointer p;
        p.down = !m_held && (r.down || r.held || r.message_downs > 0);
        const bool was = m_held || p.down;
        // The engine alone letting go is no release while the device holds the button (the window
        // lost the focus mid-press).
        const bool released = r.message_ups > 0 || !(r.held || r.device_held);
        p.up = was && released && !r.held;
        p.held = was && !p.up;
        m_filled = p.down && !r.down;
        m_held = p.held;
        return p;
    }
    // This frame's press came from the window messages or a late engine report, not the engine's down.
    bool filled_in() const { return m_filled; }

private:
    bool m_held = false, m_filled = false;
};

struct PressResult {
    bool held = false;  // show the pressed look
    bool fired = false; // activate now (once per press)
};

// Activate on release inside. A press belongs to the first clickable that is under the pointer
// (and may take it) in the frame the button goes down; it shows the pressed look while the
// pointer stays on it; leaving ends the look and releasing there does nothing; coming back
// before the release shows it again (the Windows rule). Keys never come through here.
// Clickables are told apart by a key (Widgets uses the rectangle); 0 is no clickable.
class PressMachine {
public:
    void begin_frame(const Pointer& p) {
        if (m_ending || (!p.held && !p.down && !p.up)) m_owner = 0;
        m_ending = p.up;
        m_p = p;
        m_open = p.down; // this frame's press waits for its owner
        if (p.down) m_owner = 0, m_fired = false;
    }
    // `over`: the pointer is on this clickable and nothing above it took the pointer.
    PressResult query(uint64_t key, bool over) {
        PressResult r;
        if (key == 0) return r;
        if (m_open && over) {
            m_owner = key;
            m_open = false;
        }
        if (m_owner != key) return r;
        r.held = over && (m_p.held || m_p.down) && !m_p.up;
        if (over && m_p.up && !m_fired) r.fired = m_fired = true;
        return r;
    }
    // A drag or a catch takes the press: nothing fires on its release and no clickable shows it held.
    void cancel() {
        if (!m_p.held && !m_p.down) return;
        m_owner = kTaken;
        m_open = false;
    }
    bool taken() const { return m_owner == kTaken && !m_ending; }
    // Some clickable holds the press (others show no hover meanwhile).
    bool busy() const { return m_owner != 0 && !m_ending; }
    uint64_t owner() const { return m_owner; }

private:
    static constexpr uint64_t kTaken = ~uint64_t(0);
    Pointer m_p;
    uint64_t m_owner = 0;
    bool m_open = false, m_fired = false, m_ending = false;
};


// --- tooltips
//
// One tip at a time: the control under the pointer shows it after `delay` of hover, a control
// with keyboard or controller focus at once. A tip never covers a live game screen.

inline constexpr double kTooltipDelay = 0.5;

struct TooltipClock {
    uint64_t key = 0; // the control offering its tip, 0: none
    double t = 0;     // how long it has offered it
    // `offered`: this frame's control (0: none); `focused`: it has keyboard or controller focus.
    bool step(uint64_t offered, bool focused, double dt, double delay = kTooltipDelay) {
        if (offered != key) key = offered, t = 0;
        else if (offered) t += dt;
        return offered && (focused || t + 1e-9 >= delay);
    }
};

struct Box {
    double x = 0, y = 0, w = 0, h = 0;
    bool intersects(const Box& o) const {
        return w > 0 && h > 0 && o.w > 0 && o.h > 0 && x < o.x + o.w && o.x < x + w && y < o.y + o.h && o.y < y + h;
    }
};

// Where a w x h tip goes beside `anchor`: above it, else below, right, left; inside the window,
// off the anchor itself and clear of every box in `avoid` (the live game screens). `ok` false: nowhere, so no tip.
struct TipPlace {
    bool ok = false;
    Box at;
};
inline TipPlace place_tooltip(const Box& anchor, double w, double h, double gap, double win_w, double win_h,
                              const std::vector<Box>& avoid) {
    const double cx = anchor.x + anchor.w / 2 - w / 2, cy = anchor.y + anchor.h / 2 - h / 2;
    const Box tries[] = {{cx, anchor.y - gap - h, w, h},
                         {cx, anchor.y + anchor.h + gap, w, h},
                         {anchor.x + anchor.w + gap, cy, w, h},
                         {anchor.x - gap - w, cy, w, h}};
    for (Box b : tries) {
        b.x = std::clamp(b.x, 0.0, std::max(0.0, win_w - w));
        b.y = std::clamp(b.y, 0.0, std::max(0.0, win_h - h));
        if (b.w > win_w || b.h > win_h) continue;
        if (anchor.intersects(b)) continue; // pushed back over its own control by the window's edge
        if (std::none_of(avoid.begin(), avoid.end(), [&](const Box& a) { return a.intersects(b); })) return {true, b};
    }
    return {};
}

} // namespace pv::ui::ix

namespace pv::ui::scroll {

// The one scroller of every list and row: drag with a threshold, 1:1 follow, an inertial glide
// after the release, rubber-band ends, catch, an eased and accumulating wheel, keys and a thumb.
// Units are the caller's (the host uses reference pixels); the offset is how far the content is
// moved back (0 shows its start, max() its end).
inline constexpr double kDragThreshold = 6;    // px of pointer travel before a press becomes a drag
inline constexpr double kGlideDecay = 4.0;     // 1/s: the glide speed falls by e every 250 ms
inline constexpr double kGlideStop = 20;       // px/s: slower is still
inline constexpr double kMinFlick = 50;        // px/s: a slower release adds no travel
inline constexpr double kRubber = 0.35;        // content movement per pointer movement past an end
inline constexpr double kReturn = 0.240;       // s: back to the end after a release past it
inline constexpr double kOverDecay = 30;       // 1/s: a glide that runs past an end stops quickly
inline constexpr double kWheelEase = 0.160;    // s: one wheel step (a cart pitch, a row)
inline constexpr double kVelocityWindow = 0.08; // s of pointer history for the release speed
inline constexpr double kLeanMax = 3;          // degrees a cart leans against fast motion
inline constexpr double kLeanSpeed = 2000;     // px/s at which the lean is full
inline constexpr double kDetentRate = 12;      // ticks per second at most
inline constexpr double kDetentVolume = 0.5;   // of the UI volume
// Choices that may change: Animations off also stops the glide and the wheel ease (instead of
// keeping them); the carts lean and tick while the shelf moves. The scroll is free: no snapping.
inline constexpr bool kInertiaWhenAnimationsOff = false;
inline constexpr bool kLeanAndDetent = true;

enum class Phase { Rest, Pressed, Dragging, Glide, Return, Ease };

// What a frame's pointer did to the scroller.
struct PointerResult {
    bool caught = false;       // the press stopped moving content: it is not a click
    bool drag_started = false; // the press became a drag this frame: it is not a click
};

class Scroller {
public:
    double offset() const { return m_x; }
    double max() const { return m_max; }
    Phase phase() const { return m_phase; }
    bool held() const { return m_phase == Phase::Pressed || m_phase == Phase::Dragging; }
    bool dragging() const { return m_phase == Phase::Dragging; }
    bool moving() const { return m_phase == Phase::Glide || m_phase == Phase::Return || m_phase == Phase::Ease; }
    // Where the content is heading (the end of an ease or a return; the offset otherwise).
    double settled() const {
        if (m_phase == Phase::Ease || m_phase == Phase::Return) return m_to;
        return std::clamp(m_x, 0.0, m_max);
    }
    // The content's speed in px/s (positive: the offset grows), for the lean.
    double velocity() const { return m_phase == Phase::Glide ? m_v : m_phase == Phase::Dragging ? m_drag_v : 0.0; }

    // The scrollable length (content minus view, at least 0). The offset stays inside it
    // unless the content is held or runs past an end.
    void set_max(double max) {
        m_max = std::max(0.0, max);
        if (m_phase == Phase::Rest) m_x = std::clamp(m_x, 0.0, m_max);
        if (m_phase == Phase::Ease) m_to = std::clamp(m_to, 0.0, m_max);
    }

    // Advances the clock and the motion by dt seconds.
    void frame(double dt, bool animations) {
        animations = animations || kInertiaWhenAnimationsOff;
        m_t += std::max(0.0, dt);
        if (!animations && moving()) {
            m_x = m_phase == Phase::Glide ? std::clamp(m_x, 0.0, m_max) : m_to;
            stop();
            return;
        }
        switch (m_phase) {
        case Phase::Glide: glide(dt); break;
        case Phase::Return:
        case Phase::Ease: {
            m_ease_t += dt;
            const double k = m_ease_t / m_ease_len;
            if (k >= 1) {
                m_x = m_to;
                stop();
            } else {
                m_x = m_from + (m_to - m_from) * motion::ease_out(k);
            }
            break;
        }
        default: break;
        }
    }

    // The left button and the pointer along the scroll axis. `inside`: the press may start here
    // (the pointer is on the scroll area and nothing above it took the press). `threshold`:
    // pointer travel that turns a press into a drag. The press machine, when given, loses the
    // press to a drag or a catch, so the clickable under the pointer does not fire.
    PointerResult pointer(const ix::Pointer& p, double pos, bool inside, double threshold, bool animations,
                          ix::PressMachine* pm = nullptr) {
        animations = animations || kInertiaWhenAnimationsOff;
        PointerResult r;
        if (p.down && inside) {
            r.caught = moving();
            m_phase = Phase::Pressed;
            m_v = 0;
            m_press_pos = pos;
            m_raw0 = unband(m_x);
            m_samples.clear();
            sample(pos);
            if (r.caught && pm) pm->cancel();
        }
        if (!held()) return r;
        if (p.held || p.down) {
            if (m_phase == Phase::Pressed && std::abs(pos - m_press_pos) >= threshold) {
                m_phase = Phase::Dragging;
                r.drag_started = true; // from here the content follows the whole way from the press
                if (pm) pm->cancel();
            }
            sample(pos);
            if (m_phase == Phase::Dragging) {
                m_x = band(m_raw0 - (pos - m_press_pos));
                m_drag_v = -pointer_speed();
            }
        }
        if (p.up || (!p.held && !p.down)) release(animations);
        return r;
    }

    // The press went to something else that drags on its own (a slider): no drag, no motion.
    void disarm() {
        if (held()) {
            m_x = std::clamp(m_x, 0.0, m_max);
            stop();
        }
    }

    // Wheel: `steps` notches (positive: towards the end), one `step` each, eased; notches
    // that come while the last ones still ease add up. Instant with Animations off.
    void wheel(double steps, double step, bool animations) {
        if (steps == 0 || held()) return;
        const double base = m_phase == Phase::Ease ? m_to : std::clamp(m_x, 0.0, m_max);
        ease_to(base + steps * step, animations);
    }
    // Touchpad: the content moves by `delta` at once (1:1).
    void nudge(double delta) {
        if (delta == 0 || held()) return;
        m_x = std::clamp((m_phase == Phase::Ease ? m_to : m_x) + delta, 0.0, m_max);
        stop();
    }
    // Keys: eases to an offset (clamped).
    void scroll_to(double target, bool animations) {
        if (held()) return;
        ease_to(target, animations);
    }
    // Keys: makes [lo, hi] fully visible in a view of `view`, with `margin` around it.
    void bring_into_view(double lo, double hi, double view, double margin, bool animations) {
        if (held()) return;
        const double at = settled();
        double to = at;
        if (hi + margin > to + view) to = hi + margin - view;
        if (lo - margin < to) to = lo - margin;
        to = std::clamp(to, 0.0, m_max);
        if (std::abs(to - at) > 0.01) ease_to(to, animations);
    }
    // The thumb or a reset: straight to an offset.
    void jump(double target) {
        m_x = std::clamp(target, 0.0, m_max);
        if (!held()) stop();
    }

private:
    Phase m_phase = Phase::Rest;
    double m_x = 0, m_max = 0, m_v = 0, m_drag_v = 0, m_t = 0;
    double m_from = 0, m_to = 0, m_ease_t = 0, m_ease_len = kWheelEase;
    double m_press_pos = 0, m_raw0 = 0;
    struct Sample {
        double t, pos;
    };
    std::vector<Sample> m_samples;

    void stop() {
        m_phase = Phase::Rest;
        m_v = 0;
        m_drag_v = 0;
    }
    // An ease-out of fixed length: never past its target. A return is the same motion, 240 ms.
    void ease_to(double target, bool animations, Phase phase = Phase::Ease) {
        m_to = std::clamp(target, 0.0, m_max);
        if (!animations) {
            m_x = m_to;
            stop();
            return;
        }
        m_from = m_x;
        m_ease_t = 0;
        m_ease_len = phase == Phase::Return ? kReturn : kWheelEase;
        m_phase = phase;
        m_v = 0;
    }
    // Past an end the content moves at kRubber times the pointer.
    double band(double raw) const {
        if (raw < 0) return raw * kRubber;
        if (raw > m_max) return m_max + (raw - m_max) * kRubber;
        return raw;
    }
    double unband(double x) const {
        if (x < 0) return x / kRubber;
        if (x > m_max) return m_max + (x - m_max) / kRubber;
        return x;
    }
    void sample(double pos) {
        m_samples.push_back({m_t, pos});
        while (m_samples.size() > 2 && m_samples[1].t <= m_t - kVelocityWindow) m_samples.erase(m_samples.begin());
    }
    // The pointer's speed over the last kVelocityWindow (0 when it stood still meanwhile).
    double pointer_speed() const {
        if (m_samples.size() < 2) return 0;
        const Sample& last = m_samples.back();
        const Sample* first = &m_samples.front();
        for (const Sample& s : m_samples)
            if (s.t >= last.t - kVelocityWindow) {
                first = &s;
                break;
            }
        if (first->t < last.t - kVelocityWindow) return 0;
        const double span = last.t - first->t;
        return span > 1e-4 ? (last.pos - first->pos) / span : 0.0;
    }
    void release(bool animations) {
        const bool dragged = m_phase == Phase::Dragging;
        const double v = dragged ? -pointer_speed() : 0.0;
        m_samples.clear();
        stop();
        const bool out = m_x < 0 || m_x > m_max;
        if (!animations) {
            m_x = std::clamp(m_x, 0.0, m_max);
            return;
        }
        if (out) return ease_to(std::clamp(m_x, 0.0, m_max), true, Phase::Return);
        if (std::abs(v) >= kMinFlick) {
            m_phase = Phase::Glide;
            m_v = v;
        }
    }
    // Exponential decay in closed form, so the travel does not depend on the frame rate.
    void glide(double dt) {
        const bool out = m_x < 0 || m_x > m_max;
        const double k = out ? kOverDecay : kGlideDecay, e = std::exp(-k * dt);
        double x = m_x + m_v / k * (1 - e);
        m_v *= e;
        // Crossing an end in this step: the rest of the step decays fast.
        if (!out && (x < 0 || x > m_max)) {
            const double edge = x < 0 ? 0.0 : m_max;
            const double past = x - edge;
            x = edge + past * (kGlideDecay / kOverDecay);
            m_v *= kGlideDecay / kOverDecay;
        }
        m_x = x;
        if (std::abs(m_v) < kGlideStop) {
            m_v = 0;
            if (m_x < 0 || m_x > m_max) ease_to(std::clamp(m_x, 0.0, m_max), true, Phase::Return);
            else stop();
        }
    }
};

// A scrollbar thumb in a track of length `track` for a view of `view` and a scrollable length
// `max`: its start and length; and the offset for a thumb start.
struct Thumb {
    double pos = 0, len = 0;
};
inline Thumb thumb(double track, double view, double max, double offset, double min_len = 32) {
    Thumb t;
    if (max <= 0 || track <= 0) return {0, track};
    t.len = std::clamp(track * view / (view + max), std::min(min_len, track), track);
    t.pos = (track - t.len) * std::clamp(offset / max, 0.0, 1.0);
    return t;
}
inline double offset_for_thumb(double pos, double track, double view, double max, double min_len = 32) {
    const Thumb t = thumb(track, view, max, 0, min_len);
    const double free = track - t.len;
    return free > 0 ? std::clamp(pos / free, 0.0, 1.0) * max : 0.0;
}

// The row of items (widths, a gap) starting `lead` into the scrolled content: the offset that
// shows item `sel` and its neighbours whole, `edge` away from the view's sides, moving as little
// as possible from `at` and going back to the start by the second item.
inline double row_follow(double at, const std::vector<double>& widths, double gap, double lead, double edge,
                         double view, int sel) {
    const int n = (int)widths.size();
    if (n == 0) return 0;
    const int s = std::clamp(sel, 0, n - 1);
    double row_w = -gap, sel_x = 0;
    for (int i = 0; i < n; i++) {
        if (i == s) sel_x = row_w + gap;
        row_w += gap + widths[i];
    }
    const double left = sel_x - (s > 0 ? widths[s - 1] + gap : 0);
    const double right = sel_x + widths[s] + (s + 1 < n ? gap + widths[s + 1] : 0);
    double to = std::max(at, lead + right - (view - edge));
    to = std::min(to, s <= 1 ? 0.0 : lead + left - edge);
    return std::clamp(to, 0.0, std::max(0.0, lead + row_w - (view - edge)));
}

// The detent tick: once per item passing the centre while dragging, at most kDetentRate a second.
class Detent {
public:
    // `index`: the item at the centre now; `clock`: seconds. True: play the tick.
    bool update(int index, double clock, bool dragging) {
        const bool changed = m_known && index != m_index;
        m_index = index;
        m_known = true;
        if (!dragging || !changed) return false;
        if (clock - m_last < 1.0 / kDetentRate) return false;
        m_last = clock;
        return true;
    }

private:
    int m_index = 0;
    bool m_known = false;
    double m_last = -1e9;
};

// The lean of a cart (degrees, clockwise) for a content speed: against the motion, at most kLeanMax.
inline double lean_for(double velocity) { return kLeanMax * std::clamp(velocity / kLeanSpeed, -1.0, 1.0); }

} // namespace pv::ui::scroll
