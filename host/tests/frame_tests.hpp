// Tests of the app's own window frame: what each point of the window is for the system at
// several sizes and display scales, the smallest window, the inside of a maximised window, and
// when the title strip dims.
#pragma once

#include "app/WindowFrame.hpp"

namespace frame_tests {

using namespace pv::app::frame;

// Hit areas at 100 %, 150 % and 200 % display scale, restored and maximised.
inline void test_frame_hits() {
    for (unsigned dpi : {96u, 144u, 192u}) {
        const double s = dpi / 96.0;
        const int W = (int)(1920 * s), H = (int)(1040 * s);
        const Geometry g = geometry(W, H, dpi, false, false);
        CHECK(g.strip == (int)(32 * s));
        CHECK(g.button_w == (int)(46 * s));
        CHECK(g.page() == (Box{0, g.strip, W, H - g.strip}));
        // The three buttons sit at the right end, close last.
        CHECK(g.button(Button::Close) == (Box{W - g.button_w, 0, g.button_w, g.strip}));
        CHECK(g.button(Button::Maximize) == (Box{W - 2 * g.button_w, 0, g.button_w, g.strip}));
        CHECK(g.button(Button::Minimize) == (Box{W - 3 * g.button_w, 0, g.button_w, g.strip}));
        const int mid = g.strip / 2;
        CHECK(hit_test(g, W / 2, mid) == Hit::Caption);
        CHECK(hit_test(g, 2 * g.corner, mid) == Hit::Caption);
        CHECK(hit_test(g, W - g.button_w / 2, mid) == Hit::Close);
        CHECK(hit_test(g, W - g.button_w - g.button_w / 2, mid) == Hit::Maximize);
        CHECK(hit_test(g, W - 2 * g.button_w - g.button_w / 2, mid) == Hit::Minimize);
        CHECK(hit_test(g, W - 3 * g.button_w - 1, mid) == Hit::Caption); // just left of minimise
        // The top edge resizes, diagonally near the sides, also over the buttons.
        CHECK(hit_test(g, W / 2, 0) == Hit::Top);
        CHECK(hit_test(g, W / 2, g.resize - 1) == Hit::Top);
        CHECK(hit_test(g, W / 2, g.resize) == Hit::Caption);
        CHECK(hit_test(g, 0, 0) == Hit::TopLeft);
        CHECK(hit_test(g, W - 1, 1) == Hit::TopRight);
        CHECK(hit_test(g, W - g.corner / 2, 1) == Hit::TopRight);
        CHECK(hit_test(g, W - g.button_w / 2, 1) == Hit::Top);
        CHECK(hit_test(g, W - 2 * g.button_w + 2, 1) == Hit::Top);
        // The page below the strip is the app's.
        CHECK(hit_test(g, W / 2, g.strip) == Hit::Client);
        CHECK(hit_test(g, W - 1, g.strip) == Hit::Client);
        CHECK(hit_test(g, W / 2, H - 1) == Hit::Client);
        CHECK(hit_test(g, -1, mid) == Hit::Client);
        CHECK(hit_test(g, W, mid) == Hit::Client);

        // Maximised: no resize band, the buttons reach the very top (the pointer thrown into the corner closes).
        const Geometry m = geometry(W, H, dpi, true, false);
        CHECK(m.resize == 0);
        CHECK(hit_test(m, W - 1, 0) == Hit::Close);
        CHECK(hit_test(m, W / 2, 0) == Hit::Caption);
        CHECK(hit_test(m, 0, 0) == Hit::Caption);

        // Fullscreen: no strip; everything is the app's.
        const Geometry f = geometry(W, H, dpi, true, true);
        CHECK(f.strip == 0 && !f.maximized);
        CHECK(f.page() == (Box{0, 0, W, H}));
        CHECK(f.button(Button::Close) == Box{});
        for (int y : {0, 5, 20, 40})
            for (int x : {0, W / 2, W - 1}) CHECK(hit_test(f, x, y) == Hit::Client);
    }
    // A window smaller than the strip (while it is being shown): no page, and nothing odd.
    const Geometry tiny = geometry(200, 10, 96, false, false);
    CHECK(tiny.strip == 10);
    CHECK(tiny.page().h == 0);
    CHECK(scaled(32, 0) == 32);
    CHECK(scaled(32, 120) == 40);
    CHECK(scaled(46, 120) == 58); // 57.5 rounds up
}

// The smallest window keeps a page of 1280 x 720 below the strip, at any scale.
inline void test_frame_min_size() {
    CHECK(min_inside(96).w == 1280 && min_inside(96).h == 752);
    CHECK(min_inside(144).w == 1280 && min_inside(144).h == 768);
    CHECK(min_inside(192).h == 784);
    for (unsigned dpi : {96u, 120u, 144u, 168u, 192u}) {
        const Size s = min_inside(dpi);
        CHECK(geometry(s.w, s.h, dpi, false, false).page().h == 720);
    }
}

// Maximised, the inside is the monitor's work area: never under the taskbar, never on another
// monitor; with a taskbar that hides itself, a thin line on its edge is left free.
inline void test_frame_maximized() {
    const Rect work{0, 0, 1920, 1032}; // taskbar at the bottom
    CHECK(maximized_inside(work, 0) == work);
    const Rect second{1920, -200, 1920 + 2560, -200 + 1400}; // a second monitor above-right, taskbar elsewhere
    CHECK(maximized_inside(second, 0) == second);
    const Rect full{0, 0, 1920, 1080}; // auto-hide taskbar: the work area is the whole monitor
    CHECK(maximized_inside(full, kBottom) == (Rect{0, 0, 1920, 1080 - kAutoHideGap}));
    CHECK(maximized_inside(full, kLeft) == (Rect{kAutoHideGap, 0, 1920, 1080}));
    CHECK(maximized_inside(full, kTop) == (Rect{0, kAutoHideGap, 1920, 1080}));
    CHECK(maximized_inside(full, kRight | kBottom) == (Rect{0, 0, 1920 - kAutoHideGap, 1080 - kAutoHideGap}));
}

// The strip looks the same whether the app or one of its game windows is in front; it dims only
// for another program.
inline void test_frame_front() {
    CHECK(strip_active(Front::Host));
    CHECK(strip_active(Front::Game));
    CHECK(strip_active(Front::OwnProcess)); // the folder picker, the system menu
    CHECK(strip_active(Front::Nobody));     // between two windows while the foreground moves
    CHECK(!strip_active(Front::Other));
    CHECK(std::string(front_name(Front::Game)) == "a game window");
}

// Who is in front, from the foreground window as the system gives it.
inline void test_frame_classify_front() {
    int host = 0, game = 0, dialog = 0, other = 0; // stand-ins for four windows
    const unsigned long own = 4242, theirs = 777;
    CHECK(classify_front(nullptr, &host, false, 0, own) == Front::Nobody);
    CHECK(classify_front(nullptr, &host, true, own, own) == Front::Nobody); // no window: nobody, whatever else is said
    CHECK(classify_front(&host, &host, false, own, own) == Front::Host);
    CHECK(classify_front(&game, &host, true, theirs, own) == Front::Game); // a game runs in a process of its own
    CHECK(classify_front(&game, &host, true, own, own) == Front::Game);
    CHECK(classify_front(&dialog, &host, false, own, own) == Front::OwnProcess);
    CHECK(classify_front(&other, &host, false, theirs, own) == Front::Other);
    CHECK(classify_front(&other, &host, false, 0, own) == Front::Other);  // a window whose process is not known
    CHECK(classify_front(&other, nullptr, false, theirs, own) == Front::Other); // before the app's window is known
    CHECK(classify_front(&other, &host, false, 0, 0) == Front::Other);      // no process ids at all
    // The strip: the same for the app, its games and its own dialogs; dimmed for another program.
    CHECK(strip_active(classify_front(&game, &host, true, theirs, own)));
    CHECK(!strip_active(classify_front(&other, &host, false, theirs, own)));
}

// The page picture grows in steps through a drag, and shrinks once the size has settled.
inline void test_frame_texture_size() {
    auto same = [](Size a, int w, int h) { return a.w == w && a.h == h; };
    CHECK(same(texture_size(1280, 720, 0, 0, false), 1280, 768));
    CHECK(same(texture_size(1281, 720, 1280, 768, false), 1536, 768)); // one pixel wider: a step
    for (int w = 1281; w <= 1536; w++) CHECK(same(texture_size(w, 740, 1536, 768, false), 1536, 768)); // no new picture
    CHECK(same(texture_size(1300, 700, 3840, 2048, false), 3840, 2048)); // smaller, still moving: kept
    CHECK(same(texture_size(1300, 700, 3840, 2048, true), 1536, 768));   // settled: shrunk
    CHECK(same(texture_size(1300, 700, 1536, 1024, true), 1536, 1024));  // a little room: kept
    CHECK(same(texture_size(0, 0, 0, 0, true), 256, 256));
}

// Clicks wait in order; none is lost to a second in the same frame; a full queue drops the oldest.
inline void test_frame_click_queue() {
    ClickQueue q;
    CHECK(q.pop() == Button::Count);
    q.push(Button::Maximize);
    q.push(Button::Close);
    q.push(Button::Count); // not a button: nothing
    CHECK(q.size() == 2);
    CHECK(q.pop() == Button::Maximize);
    CHECK(q.pop() == Button::Close);
    CHECK(q.pop() == Button::Count);
    for (int i = 0; i < ClickQueue::kSize + 3; i++) q.push(i % 2 ? Button::Close : Button::Minimize);
    CHECK(q.size() == ClickQueue::kSize);
    CHECK(q.pop() == Button::Close); // the first three went: the fourth (index 3) was a Close
    int n = 1;
    while (q.pop() != Button::Count) n++;
    CHECK(n == ClickQueue::kSize);
}

} // namespace frame_tests
