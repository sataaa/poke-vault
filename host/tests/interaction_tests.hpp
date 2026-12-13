// Tests of the interaction layer: activate on release inside, the pressed look, Animations off,
// the spring, the hover fade, the page cross-fade, and the values of the approved motions.
#pragma once

#include "ui/Interaction.hpp"

namespace interaction_tests {

namespace m = pv::ui::motion;
using pv::ui::ix::Pointer;
using pv::ui::ix::PressMachine;
using pv::ui::ix::PressResult;

constexpr uint64_t kButton = 11, kOther = 22;

// One frame: the button's state, then the clickables in drawing order (key, pointer over it).
struct Frame {
    Pointer p;
    bool over_button = false, over_other = false;
};
inline Pointer down() { return {true, true, false}; }
inline Pointer held() { return {false, true, false}; }
inline Pointer up() { return {false, false, true}; }
inline Pointer idle() { return {}; }

// Runs the frames and counts what fired for the button and the other clickable.
struct Run {
    int fired = 0, other_fired = 0;
    std::vector<bool> held; // the button's pressed look per frame
};
inline Run run(const std::vector<Frame>& frames) {
    PressMachine pm;
    Run r;
    for (const Frame& f : frames) {
        pm.begin_frame(f.p);
        const PressResult a = pm.query(kButton, f.over_button);
        const PressResult a2 = pm.query(kButton, f.over_button); // asked twice in a frame: still once
        const PressResult b = pm.query(kOther, f.over_other);
        r.fired += a.fired + a2.fired;
        r.other_fired += b.fired;
        r.held.push_back(a.held);
    }
    return r;
}

inline void test_press_release() {
    // Press and release inside: fires once, on the release.
    Run r = run({{down(), true}, {held(), true}, {up(), true}, {idle(), true}});
    CHECK(r.fired == 1);
    CHECK(r.held[0] && r.held[1] && !r.held[2] && !r.held[3]);
    // Nothing fires on the press itself.
    CHECK(run({{down(), true}, {held(), true}}).fired == 0);
    // Press, move off, release: nothing, and the pressed look ends when leaving.
    r = run({{down(), true}, {held(), false}, {up(), false}});
    CHECK(r.fired == 0);
    CHECK(r.held[0] && !r.held[1]);
    // Press, off, back on, release: the look comes back and it fires (the Windows rule).
    r = run({{down(), true}, {held(), false}, {held(), true}, {up(), true}});
    CHECK(r.fired == 1 && r.held[2]);
    // Pressed outside, released on it: nothing (the press belonged to nobody).
    CHECK(run({{down(), false}, {held(), true}, {up(), true}}).fired == 0);
    // Pressed on one, released on another: neither fires.
    r = run({{down(), true, false}, {held(), false, true}, {up(), false, true}});
    CHECK(r.fired == 0 && r.other_fired == 0);
    // A click inside one frame (down and up together) still fires once.
    CHECK(run({{{true, false, true}, true}}).fired == 1);
    // Two clicks: two activations.
    CHECK(run({{down(), true}, {up(), true}, {down(), true}, {up(), true}}).fired == 2);
    // Overlapping clickables: the first one asked takes the press, only it fires.
    r = run({{down(), true, true}, {up(), true, true}});
    CHECK(r.fired == 1 && r.other_fired == 0);
    // Covered (a dialog took the pointer) when pressed: it never fires.
    CHECK(run({{down(), false}, {up(), true}}).fired == 0);
    // Covered at the release: nothing.
    CHECK(run({{down(), true}, {up(), false}}).fired == 0);
    // An earlier press that ended does not leak into the next frames.
    PressMachine pm;
    pm.begin_frame(down());
    pm.query(kButton, true);
    CHECK(pm.busy());
    pm.begin_frame(up());
    CHECK(pm.query(kButton, true).fired);
    pm.begin_frame(idle());
    CHECK(!pm.busy() && !pm.query(kButton, true).fired && !pm.query(kButton, true).held);
    CHECK(!pm.query(0, true).fired); // no key, no clickable
}

// The left button from the engine, the window messages and the device: one press and one release
// per click, also for the click that brings the window to the front (the engine reports it late,
// or not at all while the window lacks the keyboard focus).
inline void test_pointer_sources() {
    using pv::ui::ix::PointerTracker;
    using pv::ui::ix::RawPointer;
    auto clicks = [](const std::vector<RawPointer>& frames, std::vector<Pointer>* out = nullptr) {
        PointerTracker t;
        PressMachine pm;
        int fired = 0, downs = 0, ups = 0;
        for (const RawPointer& r : frames) {
            const Pointer p = t.step(r);
            if (out) out->push_back(p);
            downs += p.down, ups += p.up;
            pm.begin_frame(p);
            fired += pm.query(kButton, true).fired;
        }
        CHECK(downs == ups);
        return fired;
    };
    RawPointer idle_raw;
    RawPointer engine_down{true, true, false, 1, 0, true}, engine_held{false, true, false, 0, 0, true};
    RawPointer engine_up{false, false, true, 0, 1, false};
    // An ordinary click: the engine and the messages agree, one press, one release, it fires once.
    std::vector<Pointer> ps;
    CHECK(clicks({engine_down, engine_held, engine_up, idle_raw}, &ps) == 1);
    CHECK(ps[0].down && ps[0].held && ps[1].held && !ps[1].down && ps[2].up && !ps[2].held && !ps[3].held);
    // The activating click: the messages and the device see it, the engine never does.
    RawPointer msg_down{false, false, false, 1, 0, true}, dev_held{false, false, false, 0, 0, true};
    RawPointer msg_up{false, false, false, 0, 1, false};
    ps.clear();
    CHECK(clicks({msg_down, dev_held, dev_held, msg_up, idle_raw}, &ps) == 1);
    CHECK(ps[0].down && ps[1].held && ps[2].held && ps[3].up);
    // The engine reports the same press a frame late (focus came in between): still one press.
    RawPointer late_engine{true, true, false, 0, 0, true};
    ps.clear();
    CHECK(clicks({msg_down, late_engine, engine_held, engine_up, idle_raw}, &ps) == 1);
    CHECK(ps[0].down && !ps[1].down && ps[3].up);
    // The engine shows it held without ever reporting its down: the press is filled in.
    PointerTracker t;
    CHECK(t.step(engine_held).down && t.filled_in());
    CHECK(!t.step(engine_held).down && !t.filled_in());
    CHECK(t.step(engine_up).up);
    // A whole click between two frames (messages only): pressed and released in one frame, it fires.
    CHECK(clicks({RawPointer{false, false, false, 1, 1, false}, idle_raw}) == 1);
    // The engine lags the release message: the release comes once, when the engine lets go.
    RawPointer up_msg_engine_held{false, true, false, 0, 1, true}, engine_up_only{false, false, true, 0, 0, false};
    ps.clear();
    CHECK(clicks({engine_down, up_msg_engine_held, engine_up_only, idle_raw}, &ps) == 1);
    CHECK(!ps[1].up && ps[2].up);
    // The button is down in another program's window (no message, no engine report): nothing.
    CHECK(clicks({dev_held, dev_held, idle_raw}) == 0);
    t = PointerTracker{};
    CHECK(!t.step(dev_held).down);
    // A press of ours dragged out of the window: held while the device holds it, released after.
    ps.clear();
    CHECK(clicks({engine_down, RawPointer{false, false, true, 0, 0, true}, dev_held, idle_raw}, &ps) == 1);
    CHECK(ps[1].held && !ps[1].up && ps[2].held && ps[3].up);
    // A double click: the second press (a double-click message) is a press of its own.
    CHECK(clicks({engine_down, engine_up, engine_down, engine_up}) == 2);
}

inline void test_motion_tokens() {
    // The approved physical motions keep their values.
    CHECK(m::kCartSeat == 0.18 && m::kPowerOnLine == 0.22 && m::kShelfCollapse == 0.24);
    CHECK(m::kPowerOffLine == 0.20 && m::kCablePlug == 0.26 && m::kCableUnplug == 0.22);
    // The tokens of the design.
    CHECK(m::kPress == 0.060 && m::kHoverIn == 0.080 && m::kHoverOut == 0.120 && m::kPage == 0.160);
    CHECK(m::kPageSlide == 24 && m::kCartLift == 20 && m::kCartHoverLift == 6 && m::kCartPressDip == 2);
    CHECK(m::kPressScale == 0.97 && m::kPressDarken == 0.08);
    // Curves: ease-out is the host's cubic out; in-out is symmetric.
    CHECK(m::ease_out(0) == 0 && m::ease_out(1) == 1 && std::abs(m::ease_out(0.5) - 0.875) < 1e-12);
    CHECK(std::abs(m::ease_in_out(0.5) - 0.5) < 1e-12 && m::ease_in_out(0) == 0 && m::ease_in_out(1) == 1);
    CHECK(std::abs(m::ease_in_out(0.25) + m::ease_in_out(0.75) - 1) < 1e-12);
}

inline void test_animations_off() {
    // Movements are instant cuts; fades last at most 80 ms.
    for (double d : {m::kPress, m::kHoverIn, m::kHoverOut, m::kPage, m::kCartSeat, m::kShelfCollapse}) {
        CHECK(m::move_time(d, false) == 0);
        CHECK(m::fade_time(d, false) <= 0.080 + 1e-12);
        CHECK(m::move_time(d, true) == d && m::fade_time(d, true) == d);
    }
    // Tab change: no blend at all.
    for (double t : {0.0, 0.04, 0.08, 0.159}) CHECK(!m::page_blend(t, 1, false).active);
    CHECK(m::page_blend(0.0, 1, false).new_alpha == 1 && m::page_blend(0.0, 1, false).new_dx == 0);
    // Lifts and hover rise: the spring jumps to its target.
    m::Spring s;
    s.step(20, 1.0 / 60, false);
    CHECK(s.x == 20 && s.v == 0);
    // Hover with Animations off fades within 80 ms.
    m::Fade f;
    const double in = m::fade_time(m::kHoverIn, false), out = m::fade_time(m::kHoverOut, false);
    for (int i = 0; i < 5; i++) f.step(true, 1.0 / 60, in, out); // 83 ms
    CHECK(f.v == 1);
    for (int i = 0; i < 5; i++) f.step(false, 1.0 / 60, in, out);
    CHECK(f.v == 0);
}

inline void test_spring_and_fade() {
    // From rest the spring never passes its target and has settled by 300 ms, at 60, 144 and 30
    // frames a second alike; it is within 1 % at 120 ms.
    for (double fps : {60.0, 144.0, 30.0}) {
        m::Spring s;
        double t = 0, most = 0;
        while (t < 0.3) {
            s.step(20, 1 / fps, true);
            t += 1 / fps;
            most = std::max(most, s.x);
        }
        CHECK(most <= 20 + 1e-9);
        CHECK(s.x == 20 && s.v == 0);
    }
    m::Spring once;
    once.step(20, m::kSpringSettle, true);
    CHECK(std::abs(once.x - 20) <= 0.2 + 1e-6); // within 1 % at 120 ms
    // The same time in one step or many lands in the same place (frame-rate independent).
    m::Spring a, b;
    a.step(6, 0.05, true);
    for (int i = 0; i < 10; i++) b.step(6, 0.005, true);
    CHECK(std::abs(a.x - b.x) < 1e-9);
    // A hovered cart is about 6 px up within 100 ms.
    m::Spring h;
    for (int i = 0; i < 6; i++) h.step(m::kCartHoverLift, 1.0 / 60, true);
    CHECK(h.x > 5.7 && h.x <= 6);
    // Hover fades in over 80 ms and out over 120 ms.
    m::Fade f;
    f.step(true, 0.04, m::kHoverIn, m::kHoverOut);
    CHECK(std::abs(f.v - 0.5) < 1e-9);
    f.step(true, 0.04, m::kHoverIn, m::kHoverOut);
    CHECK(f.v == 1);
    f.step(false, 0.06, m::kHoverIn, m::kHoverOut);
    CHECK(std::abs(f.v - 0.5) < 1e-9);
    f.step(false, 0.06, m::kHoverIn, m::kHoverOut);
    CHECK(f.v == 0);
}

inline void test_page_blend() {
    // Mid-change both pages show; after 160 ms only the new one, in place.
    const m::PageBlend mid = m::page_blend(0.08, 1, true);
    CHECK(mid.active && mid.new_alpha > 0.3 && mid.new_alpha < 0.7);
    CHECK(mid.new_dx > 0 && mid.new_dx < 24);
    CHECK(m::page_blend(0.08, -1, true).new_dx < 0); // to an earlier tab: from the left
    const m::PageBlend start = m::page_blend(0, 1, true);
    CHECK(start.active && start.new_alpha == 0 && start.new_dx == 24);
    const m::PageBlend done = m::page_blend(0.16, 1, true);
    CHECK(!done.active && done.new_alpha == 1 && done.new_dx == 0);
    CHECK(!m::page_blend(-1, 1, true).active); // no change running
}

} // namespace interaction_tests
