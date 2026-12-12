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

} // namespace pv::ui::motion

namespace pv::ui::ix {

// The left button in one frame.
struct Pointer {
    bool down = false; // went down this frame
    bool held = false; // is down
    bool up = false;   // went up this frame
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
    // Some clickable holds the press (others show no hover meanwhile).
    bool busy() const { return m_owner != 0 && !m_ending; }
    uint64_t owner() const { return m_owner; }

private:
    Pointer m_p;
    uint64_t m_owner = 0;
    bool m_open = false, m_fired = false, m_ending = false;
};

} // namespace pv::ui::ix
