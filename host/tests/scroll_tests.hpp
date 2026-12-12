// Tests of the shared scroller: drag after the threshold, 1:1 follow, the glide after a flick,
// rubber-band ends, catch, the eased and accumulating wheel, Animations off, a press that stays a
// click, keys after a drag, Home/End, the scrollbar thumb and the detent tick.
#pragma once

#include "ui/Interaction.hpp"

namespace scroll_tests {

namespace sc = pv::ui::scroll;
using pv::ui::ix::Pointer;
using pv::ui::ix::PressMachine;

constexpr double kPitch = 280 + 48; // a Game Boy cart and the gap after it on the shelf
constexpr double kRow = 152;        // a Pokédex row

// A scroller fed frame by frame, with a clickable (key 7) under the pointer.
struct Rig {
    sc::Scroller s;
    PressMachine pm;
    double hz = 60, pos = 0;
    bool anims = true;
    int fired = 0;
    bool caught = false, drag_started = false;
    double dt() const { return 1.0 / hz; }
    void frame(const Pointer& p) {
        pm.begin_frame(p);
        s.frame(dt(), anims);
        const sc::PointerResult r = s.pointer(p, pos, true, sc::kDragThreshold, anims, &pm);
        caught |= r.caught;
        drag_started |= r.drag_started;
        fired += pm.query(7, true).fired;
    }
    void press(double at) {
        pos = at;
        frame({true, true, false});
    }
    // Moves the pointer by `by` over `seconds`, one step per frame.
    void move(double by, double seconds) {
        const int n = std::max(1, (int)std::lround(seconds * hz));
        const double from = pos;
        for (int i = 1; i <= n; i++) {
            pos = from + by * i / n;
            frame({false, true, false});
        }
    }
    void hold(double seconds) { move(0, seconds); }
    void release() { frame({false, false, true}); }
    void idle(double seconds) {
        for (int i = 0, n = (int)std::lround(seconds * hz); i < n; i++) frame({});
    }
};

inline Rig rig(double max, double at = 0, double hz = 60) {
    Rig r;
    r.hz = hz;
    r.s.set_max(max);
    r.s.jump(at);
    return r;
}

// The content follows the pointer exactly while held.
inline void test_scroll_drag_follows() {
    Rig r = rig(5000, 1000);
    r.press(900);
    r.move(-300, 0.5);
    CHECK(std::abs(r.s.offset() - 1300) <= 1);
    CHECK(r.s.dragging() && r.drag_started);
    r.move(120, 0.2);
    CHECK(std::abs(r.s.offset() - 1180) <= 1);
    CHECK(r.fired == 0);
}

// The travel of a flick at `speed` px/s (pointer moving left: the offset grows) and when it stopped.
struct Flick {
    double travel = 0, stop_t = -1;
    bool monotonic = true, same_way = true;
};
inline Flick flick(double speed, double hz) {
    Rig r = rig(100000, 1000, hz);
    r.press(5000);
    r.move(-speed * 0.2, 0.2);
    r.release();
    const double at = r.s.offset();
    Flick f;
    double last_v = r.s.velocity(), last_x = at, t = 0;
    while (t < 3) {
        r.frame({});
        t += r.dt();
        const double v = r.s.velocity();
        if (v > last_v + 1e-9) f.monotonic = false;
        if (r.s.offset() < last_x - 1e-9) f.same_way = false;
        last_v = v, last_x = r.s.offset();
        if (f.stop_t < 0 && v < sc::kGlideStop) f.stop_t = t;
    }
    f.travel = r.s.offset() - at;
    return f;
}

// A flick glides on, slows down and stops in time, the same at any frame rate.
inline void test_scroll_glide() {
    const Flick f = flick(1500, 60);
    CHECK(f.monotonic && f.same_way);
    CHECK(f.stop_t > 0 && f.stop_t <= 1.2);
    CHECK(f.travel >= 0.5 * kPitch && f.travel <= 2 * kPitch);
    CHECK(f.travel >= 0.5 * (360 + 48) && f.travel <= 2 * (360 + 48)); // the Nintendo 64 pitch too
    const Flick g = flick(1000, 60);
    CHECK(g.travel > 0 && g.stop_t <= 1.2 && g.monotonic && g.same_way);
    const Flick fast = flick(1500, 144), slow = flick(1500, 30);
    CHECK(std::abs(fast.travel - f.travel) <= 0.03 * f.travel);
    CHECK(std::abs(slow.travel - f.travel) <= 0.06 * f.travel);
    CHECK(std::abs(fast.stop_t - f.stop_t) <= 0.05);
}

// A slow release adds no travel; neither does one after the pointer stood still.
inline void test_scroll_slow_release() {
    Rig r = rig(5000, 1000);
    r.press(500);
    r.move(-8, 0.2); // 40 px/s
    r.release();
    const double at = r.s.offset();
    r.idle(1);
    CHECK(std::abs(r.s.offset() - at) < 1e-9);
    Rig q = rig(5000, 1000);
    q.press(500);
    q.move(-300, 0.15);
    q.hold(0.12);
    q.release();
    const double at2 = q.s.offset();
    q.idle(1);
    CHECK(std::abs(q.s.offset() - at2) < 1e-9);
}

// Past an end the content moves at 0.35x and springs back in 240 ms, no overshoot;
// with nothing to scroll (fewer carts than fit) both ways do.
inline void test_scroll_rubber_band() {
    for (double max : {0.0, 2000.0}) {
        for (int way : {-1, 1}) {
            const double end = way > 0 ? 0.0 : max; // pulling right shows past the start
            Rig r = rig(max, end);
            r.press(1000);
            r.move(way * 200, 0.3);
            const double past = r.s.offset() - end;
            CHECK(std::abs(past - (-way) * (200 - sc::kDragThreshold * 0) * sc::kRubber) <= 1);
            r.hold(0.1);
            r.release();
            double t = 0;
            bool over = false;
            while (t < 0.24 - 1e-9) {
                r.frame({});
                t += r.dt();
                if (way > 0 ? r.s.offset() > end + 1e-9 : r.s.offset() < end - 1e-9) over = true;
            }
            CHECK(!over);
            CHECK(std::abs(r.s.offset() - end) <= 0.5);
            r.idle(0.2);
            CHECK(r.s.offset() == end && r.s.phase() == sc::Phase::Rest);
        }
    }
    // A flick into an end runs past it a little, then comes back to it.
    Rig r = rig(1000, 900);
    r.press(2000);
    r.move(-300, 0.1);
    r.release();
    double most = 0;
    for (int i = 0; i < 120; i++) {
        r.frame({});
        most = std::max(most, r.s.offset());
    }
    CHECK(most > 1000 && most < 1000 + 120);
    CHECK(r.s.offset() == 1000);
}

// A press during a glide stops it at once and is not a click.
inline void test_scroll_catch() {
    Rig r = rig(100000, 1000);
    r.press(5000);
    r.move(-300, 0.2);
    r.release();
    r.idle(0.1);
    CHECK(r.s.phase() == sc::Phase::Glide);
    r.press(r.pos);
    CHECK(r.caught);
    const double at = r.s.offset();
    r.hold(0.3);
    CHECK(r.s.offset() == at);
    r.release();
    r.idle(0.5);
    CHECK(r.s.offset() == at);
    CHECK(r.fired == 0);
    // A press on still content is a click.
    Rig q = rig(1000, 0);
    q.press(10);
    q.release();
    CHECK(q.fired == 1 && !q.caught);
}

// One notch is one step, eased within 160 ms; quick notches add up.
inline void test_scroll_wheel() {
    for (double step : {kPitch, kRow}) {
        Rig r = rig(100000, 0);
        r.s.wheel(1, step, true);
        r.idle(0.08);
        CHECK(r.s.offset() > 0 && r.s.offset() < step);
        r.idle(0.09);
        CHECK(std::abs(r.s.offset() - step) < 1e-9);
        for (int i = 0; i < 5; i++) {
            r.s.wheel(1, step, true);
            r.frame({});
        }
        r.idle(0.2);
        CHECK(std::abs(r.s.offset() - 6 * step) < 1e-9);
        r.s.wheel(-2, step, true);
        r.idle(0.2);
        CHECK(std::abs(r.s.offset() - 4 * step) < 1e-9);
    }
    // The wheel stops at the ends.
    Rig e = rig(500, 0);
    e.s.wheel(5, kPitch, true);
    e.idle(0.2);
    CHECK(e.s.offset() == 500);
    // Touchpad: 1:1 at once.
    e.s.nudge(-37);
    CHECK(e.s.offset() == 463);
}

// Animations off: the drag still follows, a release stops at once, the wheel jumps.
inline void test_scroll_animations_off() {
    Rig r = rig(100000, 1000);
    r.anims = false;
    r.press(5000);
    r.move(-300, 0.2);
    CHECK(std::abs(r.s.offset() - 1300) <= 1);
    r.release();
    CHECK(r.s.phase() == sc::Phase::Rest);
    const double at = r.s.offset();
    r.idle(0.5);
    CHECK(r.s.offset() == at);
    r.s.wheel(1, kPitch, false);
    CHECK(r.s.offset() == at + kPitch);
    // Past an end: back at once.
    Rig q = rig(0, 0);
    q.anims = false;
    q.press(100);
    q.move(100, 0.1);
    CHECK(q.s.offset() < 0);
    q.release();
    CHECK(q.s.offset() == 0);
}

// Under the threshold the press is a click on the cart; past it a scroll.
inline void test_scroll_click_or_drag() {
    Rig r = rig(2000, 300);
    r.press(800);
    r.move(5, 0.1);
    r.release();
    CHECK(r.fired == 1 && r.s.offset() == 300 && !r.drag_started);
    Rig q = rig(2000, 300);
    q.press(800);
    q.move(-7, 0.1);
    CHECK(q.drag_started && q.s.offset() == 307);
    q.hold(0.1);
    q.release();
    CHECK(q.fired == 0);
    CHECK(!q.pm.busy());
    // The pressed look ends when the drag starts.
    Rig h = rig(2000, 300);
    h.press(800);
    CHECK(h.pm.query(7, true).held);
    h.move(-20, 0.1);
    CHECK(!h.pm.query(7, true).held && h.pm.busy());
}

// Keys move the selection from the selected cart (a drag never changed it) and
// bring it fully into view; Home/End select the first/last.
inline void test_scroll_keys_after_drag() {
    const std::vector<double> widths(12, 280.0);
    const double lead = 288, edge = 96, view = 1920, gap = 48;
    double row_w = -gap;
    for (double w : widths) row_w += gap + w;
    const double max = lead + row_w - (view - edge);
    auto start_of = [&](int i) { return lead + i * (280 + gap); };
    auto whole = [&](const sc::Scroller& s, int i) {
        return start_of(i) >= s.offset() - 0.5 && start_of(i) + 280 <= s.offset() + view + 0.5;
    };
    int sel = 2;
    Rig r = rig(max, sc::row_follow(0, widths, gap, lead, edge, view, sel));
    CHECK(whole(r.s, sel));
    r.press(1500);
    r.move(-1800, 0.6); // the selected cart goes off the left side
    r.hold(0.1);
    r.release();
    CHECK(!whole(r.s, sel));
    sel++; // Right
    r.s.scroll_to(sc::row_follow(r.s.settled(), widths, gap, lead, edge, view, sel), true);
    r.idle(0.2);
    CHECK(sel == 3 && whole(r.s, sel) && whole(r.s, sel - 1) && whole(r.s, sel + 1));
    // Drag the other way and press Left.
    r.press(500);
    r.move(900, 0.3);
    r.hold(0.1);
    r.release();
    r.idle(0.3);
    sel--;
    r.s.scroll_to(sc::row_follow(r.s.settled(), widths, gap, lead, edge, view, sel), true);
    r.idle(0.2);
    CHECK(whole(r.s, sel) && whole(r.s, sel + 1));
    // End and Home.
    sel = 11;
    r.s.scroll_to(sc::row_follow(r.s.settled(), widths, gap, lead, edge, view, sel), true);
    r.idle(0.2);
    CHECK(whole(r.s, 11) && std::abs(r.s.offset() - max) < 1e-6);
    sel = 0;
    r.s.scroll_to(sc::row_follow(r.s.settled(), widths, gap, lead, edge, view, sel), true);
    r.idle(0.2);
    CHECK(whole(r.s, 0) && r.s.offset() == 0);
    // A list: the focused row comes into view with a margin.
    Rig l = rig(3000, 0);
    l.s.bring_into_view(1200, 1290, 600, 12, true);
    l.idle(0.2);
    CHECK(std::abs(l.s.offset() - (1290 + 12 - 600)) < 1e-6);
    l.s.bring_into_view(100, 190, 600, 12, true);
    l.idle(0.2);
    CHECK(std::abs(l.s.offset() - 88) < 1e-6);
}

// The scrollbar thumb, the detent tick and the lean.
inline void test_scroll_thumb_detent_lean() {
    const sc::Thumb t = sc::thumb(400, 600, 1800, 900);
    CHECK(std::abs(t.len - 100) < 1e-9 && std::abs(t.pos - 150) < 1e-9);
    CHECK(std::abs(sc::offset_for_thumb(t.pos, 400, 600, 1800) - 900) < 1e-6);
    CHECK(sc::offset_for_thumb(-50, 400, 600, 1800) == 0 && sc::offset_for_thumb(999, 400, 600, 1800) == 1800);
    CHECK(sc::thumb(400, 600, 0, 0).len == 400);
    CHECK(sc::thumb(400, 600, 100000, 0).len == 32);
    sc::Detent d;
    int ticks = 0;
    for (int i = 0; i < 600; i++) ticks += d.update(i, i / 600.0, true); // 600 carts a second
    CHECK(ticks <= 13 && ticks >= 11);
    sc::Detent e;
    CHECK(!e.update(0, 0, true) && e.update(1, 0.5, true) && !e.update(2, 0.51, true) && !e.update(3, 1, false));
    CHECK(sc::lean_for(1e6) == sc::kLeanMax && sc::lean_for(-1e6) == -sc::kLeanMax && sc::lean_for(0) == 0);
    CHECK(sc::kLeanMax <= 3);
}

} // namespace scroll_tests
