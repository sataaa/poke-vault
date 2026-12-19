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

// One game fullscreen: the picture grows from the handheld's screen to the fullscreen picture in
// 200 ms (shrinking back is the same the other way), eased in and out, always between the two; a
// switch cross-fades in 180 ms. Cuts with Animations off and when an end has no size.
inline void test_solo_motion() {
    const m::Box screen{100, 200, 160, 144}, full{320, 0, 1280, 1152};
    CHECK(m::kSoloMove == 0.200 && m::kSoloSwitch == 0.180);
    const m::SoloFly start = m::solo_fly(screen, full, 0, true);
    CHECK(start.active && start.k == 0 && start.rect.x == 100 && start.rect.y == 200 && start.rect.w == 160 && start.rect.h == 144);
    const m::SoloFly mid = m::solo_fly(screen, full, 0.1, true);
    CHECK(mid.active && std::abs(mid.k - 0.5) < 1e-9);
    CHECK(std::abs(mid.rect.x - 210) < 1e-9 && std::abs(mid.rect.y - 100) < 1e-9 && std::abs(mid.rect.w - 720) < 1e-9 &&
          std::abs(mid.rect.h - 648) < 1e-9);
    // Eased: slow at both ends, never past either end, every step further on.
    CHECK(m::solo_fly(screen, full, 0.02, true).k < 0.1 && m::solo_fly(screen, full, 0.18, true).k > 0.9);
    double last = -1;
    for (double t = 0; t < 0.2; t += 0.01) {
        const m::SoloFly f = m::solo_fly(screen, full, t, true);
        CHECK(f.active && f.k >= last && f.k >= 0 && f.k <= 1);
        CHECK(f.rect.w >= screen.w && f.rect.w <= full.w && f.rect.x >= screen.x && f.rect.x <= full.x);
        last = f.k;
    }
    // Shrinking back: from the fullscreen picture onto the screen.
    const m::SoloFly back = m::solo_fly(full, screen, 0.1, true);
    CHECK(back.active && std::abs(back.rect.w - 720) < 1e-9);
    // Over: at the end place, no longer active (the game's own window shows).
    for (double t : {0.2, 0.25, 5.0}) {
        const m::SoloFly f = m::solo_fly(screen, full, t, true);
        CHECK(!f.active && f.k == 1 && f.rect.x == full.x && f.rect.y == full.y && f.rect.w == full.w && f.rect.h == full.h);
    }
    // Animations off: a cut at once, at the end place.
    for (double t : {0.0, 0.05, 0.1, 0.19}) {
        const m::SoloFly f = m::solo_fly(screen, full, t, false);
        CHECK(!f.active && f.rect.x == full.x && f.rect.w == full.w);
        for (bool same : {true, false})
            CHECK(!m::solo_switch(t, false, same).active && m::solo_switch(t, false, same).new_alpha == 1 &&
                  m::solo_switch(t, false, same).old_alpha == 0);
    }
    // Nowhere to grow from (the handheld was not drawn), or nowhere to go: a cut.
    CHECK(!m::solo_fly(m::Box{}, full, 0.1, true).active);
    CHECK(!m::solo_fly(m::Box{10, 10, 0, 144}, full, 0.1, true).active);
    CHECK(!m::solo_fly(screen, m::Box{}, 0.1, true).active);
    // The switch: the new picture fades in over the old one; the old one fades out unless it is in
    // the same place (then it stays whole beneath: no dip in brightness).
    const m::SoloSwitch s0 = m::solo_switch(0, true, false), s1 = m::solo_switch(0.09, true, false), s2 = m::solo_switch(0.18, true, false);
    CHECK(s0.active && s0.new_alpha == 0 && s0.old_alpha == 1);
    CHECK(s1.active && std::abs(s1.new_alpha - 0.5) < 1e-9 && std::abs(s1.new_alpha + s1.old_alpha - 1) < 1e-9);
    CHECK(!s2.active && s2.new_alpha == 1 && s2.old_alpha == 0);
    const m::SoloSwitch same = m::solo_switch(0.09, true, true);
    CHECK(same.active && std::abs(same.new_alpha - 0.5) < 1e-9 && same.old_alpha == 1);
    CHECK(!m::solo_switch(0.18, true, true).active && m::solo_switch(0.18, true, true).old_alpha == 0);
    // A picture laid out on a 1280x720 page, shown on a 1920x1080 one: its centre at the same place
    // in the page, its size by one factor.
    const m::Box b{100, 200, 512, 448};
    const m::Box big = m::box_on_page(b, 1280, 720, 1920, 1080);
    CHECK(std::abs(big.w - 768) < 1e-9 && std::abs(big.h - 672) < 1e-9);
    CHECK(std::abs(big.x + big.w / 2 - 356 * 1.5) < 1e-9 && std::abs(big.y + big.h / 2 - 424 * 1.5) < 1e-9);
    // A page of another shape: the size by the smaller factor, so the picture keeps its shape.
    const m::Box wide = m::box_on_page(b, 1280, 720, 1920, 720);
    CHECK(std::abs(wide.w - 512) < 1e-9 && std::abs(wide.h - 448) < 1e-9 && std::abs(wide.w / wide.h - 512.0 / 448) < 1e-9);
    CHECK(std::abs(wide.x + wide.w / 2 - 356 * 1.5) < 1e-9 && std::abs(wide.y + wide.h / 2 - 424) < 1e-9);
    // The same page: the same place. No page: nothing.
    const m::Box same_page = m::box_on_page(b, 1280, 720, 1280, 720);
    CHECK(same_page.x == 100 && same_page.y == 200 && same_page.w == 512 && same_page.h == 448);
    CHECK(m::box_on_page(b, 0, 720, 1920, 1080).w == 0);
}

// The view's motion from frame to frame, with made-up time: it begins (or cuts with Animations off),
// hides only its own game's window (and the old one's on a switch), keeps its start across a page
// resize, turns back from where it was drawn, is replaced by the next one, steps at most a 30th of
// a second a frame, and ends by itself when it is never drawn to its end.
inline void test_solo_motion_state() {
    using K = m::SoloKind;
    const m::Box screen{100, 200, 512, 448};
    m::SoloMotion s;
    CHECK(!s.active() && !s.hides(1));
    // Animations off: nothing begins; a motion under way ends.
    m::SoloMotion::Begun b = s.begin(K::Enter, 1, 0, screen, 1280, 720, false);
    CHECK(!b.started && !s.active() && b.replaced == K::None);
    // No page laid out yet: a cut too.
    CHECK(!s.begin(K::Enter, 1, 0, screen, 0, 0, true).started && !s.active());
    // Enter: game 1's window waits, game 2's does not.
    b = s.begin(K::Enter, 1, 0, screen, 1280, 720, true);
    CHECK(b.started && !b.turns_back && s.kind == K::Enter && s.hides(1) && !s.hides(2) && !s.hides(0));
    // Its start follows the page: the window went fullscreen.
    const m::Box start = s.start_on(1920, 1080);
    CHECK(std::abs(start.w - 768) < 1e-9 && std::abs(start.h - 672) < 1e-9);
    // Frames: a slow one (the window turning fullscreen) moves it a 30th of a second only.
    CHECK(s.step(0.5) && std::abs(s.t - 1.0 / 30) < 1e-12 && s.frames == 1);
    CHECK(s.step(0.016) && std::abs(s.t - (1.0 / 30 + 0.016)) < 1e-12 && s.frames == 2);
    CHECK(s.step(-1) && s.frames == 3 && std::abs(s.t - (1.0 / 30 + 0.016)) < 1e-12); // no step back
    s.drew(m::Box{300, 100, 900, 800}, 1920, 1080);
    // Esc mid-enter: the leave starts where the enter left the picture, on that page.
    b = s.begin(K::Leave, 1, 0, m::Box{448, 92, 1024, 896}, 1920, 1080, true);
    CHECK(b.started && b.turns_back);
    CHECK(b.replaced == K::Enter && b.replaced_frames == 3 && s.kind == K::Leave && s.t == 0 && s.frames == 0);
    CHECK(s.from.x == 300 && s.from.w == 900 && s.from_w == 1920 && s.from_h == 1080 && !s.have_drawn);
    // Another game's motion never starts from this one's picture.
    s.drew(m::Box{10, 10, 20, 20}, 1280, 720);
    b = s.begin(K::Enter, 2, 0, screen, 1280, 720, true);
    CHECK(b.started && !b.turns_back && b.replaced == K::Leave && s.from.x == 100 && s.serial == 2);
    // A switch hides both games' windows, no other.
    b = s.begin(K::Switch, 3, 2, m::Box{}, 1920, 1080, true);
    CHECK(b.started && s.hides(3) && s.hides(2) && !s.hides(1));
    // Not drawn to its end (its game no longer drawn): it ends by itself, after its time and a second more.
    int frames = 0;
    while (s.step(1.0 / 30) && frames < 1000) frames++;
    CHECK(!s.active() && frames >= 35 && frames <= 37);
    // Drawn while none runs: nothing.
    s.drew(screen, 1280, 720);
    CHECK(!s.active() && !s.have_drawn);
    // Ended: nothing hides any more.
    s.begin(K::Enter, 1, 0, screen, 1280, 720, true);
    s.end();
    CHECK(!s.active() && !s.hides(1) && s.frames == 0);
}

} // namespace interaction_tests
