// Tests of the rules every page shares: the smallest text, the hint band, the toasts (two at once,
// Undo kept, unlocks waiting, held toasts not ageing, never over a game picture), a dialog's two
// buttons, and Tab as the arrows.
#pragma once

#include "app/HostNav.hpp"
#include "app/PageLayout.hpp"
#include "app/ToastQueue.hpp"

namespace page_tests {

using namespace pv;

// The text floor: 12 px for small print, 14 px for labels and buttons, times the display scale;
// above the floor the window scale rules.
inline void test_text_floor() {
    namespace pg = app::page;
    const double u720 = 2.0 / 3.0; // a 1280x720 page
    CHECK(pg::text_px(13, u720, 1.0) == 12);           // a tag: 8.7 px would be unreadable
    CHECK(pg::text_px(17, u720, 1.0) == 12);           // a caption: 11.3 px
    CHECK(pg::text_px(14, u720, 1.0) == 12);           // a greyed item's reason
    CHECK(pg::text_px(18, u720, 1.0) == 14);           // labels from 18
    CHECK(pg::text_px(20, u720, 1.0) == 14);
    CHECK(std::abs(pg::text_px(24, u720, 1.0) - 16) < 1e-9); // above the floor: as laid out
    CHECK(pg::text_px(36, u720, 1.0) == 24);
    CHECK(pg::text_px(13, 1.0, 1.0) == 13);            // 1080p: as designed
    CHECK(pg::text_px(17, 1.0, 1.0) == 17);
    CHECK(pg::text_px(13, 1.0, 1.5) == 18);            // 150 % display: the floor grows with it
    CHECK(pg::text_px(20, 1.0, 1.5) == 21);
    // A label shrunk to fit keeps the label floor.
    CHECK(pg::text_px(15, u720, 1.0, true) == 14);
    CHECK(pg::text_px(15, 1.0, 1.0, true) == 15);
    CHECK(pg::text_px(11, 1.0, 1.5, true) == 21);
    CHECK(pg::display_scale(96) == 1.0 && pg::display_scale(144) == 1.5 && pg::display_scale(0) == 1.0);
    CHECK(pg::text_floor(0, 1.0) == 0 && pg::text_px(0, u720, 1.0) == 0); // nothing to print
    // Every reference size the pages use, at every supported window: never below the floor.
    for (double u : {u720, 0.711, 768.0 / 1080, 0.85, 1.0, 1.5})
        for (double ref = 10; ref <= 40; ref += 0.5) {
            CHECK(pg::text_px(ref, u, 1.0) >= (ref < pg::kLabelFrom ? 12.0 : 14.0));
            CHECK(pg::text_px(ref, u, 1.0) >= ref * u); // never smaller than laid out
        }
}

// The hint band: its own strip at the bottom; the pages end above it.
inline void test_hint_band() {
    namespace pg = app::page;
    CHECK(pg::hint_band(1.0, 1.0) == 46);
    CHECK(pg::hint_band(2.0 / 3.0, 1.0) == 34); // 1280x720: the label floor plus its padding
    CHECK(pg::hint_band(1.0, 1.5) == 51);
    CHECK(pg::hint_band(2.0 / 3.0, 1.0) >= pg::kFloorLabel + 2 * pg::kHintPadPx);
    CHECK(pg::content_bottom(1000, 1.0, 1.0, true) == 954);
    CHECK(pg::content_bottom(720, 2.0 / 3.0, 1.0, true) == 686);
    CHECK(pg::content_bottom(720, 2.0 / 3.0, 1.0, false) == 720); // the stage keeps the page
}

// The toasts: two at once; Undo is never pushed out; unlocks wait for a free place; toasts that
// cannot show do not age; the same note again starts over.
inline void test_toast_queue() {
    using app::toast::Kind;
    using app::toast::Queue;
    using app::toast::Toast;
    Queue q;
    const uint64_t undo = q.show({0, Kind::Undo, "RED is now in Pokémon Red", "", 6});
    q.show({0, Kind::Plain, "Saved", "", 2.6});
    CHECK(q.shown.size() == 2);
    q.show({0, Kind::Link, "Link cable connected", "Red ⇄ Blue", 2.6}); // takes the place of "Saved", not the Undo
    CHECK(q.shown.size() == 2 && q.undo() && q.undo()->id == undo);
    CHECK(q.shown[1].message == "Link cable connected");
    q.show({0, Kind::Link, "Link cable unplugged", "Red ⇄ Blue", 2.6}); // the cable's news replaces its last
    CHECK(q.shown.size() == 2 && q.shown[1].message == "Link cable unplugged" && q.undo());
    q.show({0, Kind::Link, "Link cable connected", "Red ⇄ Blue", 2.6});
    // An unlock waits: both places are taken.
    auto many = [](int n) { return std::to_string(n) + " achievements unlocked"; };
    q.queue_unlock({0, Kind::Unlock, "First", "Red", 4}, many);
    q.step(0.1, 2);
    CHECK(q.shown.size() == 2 && q.waiting.size() == 1 && q.undo());
    // The link toast ends: the unlock comes in; the Undo stays.
    q.step(2.6, 2);
    CHECK(q.shown.size() == 2 && q.waiting.empty() && q.undo());
    CHECK(q.shown[1].kind == Kind::Unlock && q.shown[1].t == 0);
    // A new Undo takes the old one's place only.
    const uint64_t undo2 = q.show({0, Kind::Undo, "Deleted", "", 6});
    CHECK(q.shown.size() == 2 && q.undo()->id == undo2 && q.shown[1].kind == Kind::Unlock);
    // A plain note pushes out the unlock, which shows again later (first of those waiting).
    q.show({0, Kind::Plain, "Error", "", 2.6});
    CHECK(q.undo() && q.waiting.size() == 1 && q.waiting.front().kind == Kind::Unlock);
    // Past three waiting, the last one counts the rest.
    Queue w;
    w.show({0, Kind::Undo, "a", "", 6});
    w.show({0, Kind::Plain, "b", "", 6});
    for (int i = 0; i < 6; i++) w.queue_unlock({0, Kind::Unlock, "" + std::to_string(i), "Red", 4}, many);
    CHECK(w.waiting.size() == 3 && w.waiting.back().message == "4 achievements unlocked");
    // Held (no place now: fullscreen without a margin, a place over a game picture): no ageing.
    Queue h;
    h.show({0, Kind::Plain, "a", "", 2.6});
    h.show({0, Kind::Plain, "b", "", 2.6});
    h.step(5, 0);
    CHECK(h.shown.size() == 2 && h.shown[0].t == 0 && h.shown[1].t == 0);
    h.step(1, 1); // one place: only the first ages
    CHECK(h.shown[0].t == 1 && h.shown[1].t == 0);
    const auto ended = h.step(2, 1);
    CHECK(ended.size() == 1 && h.shown.size() == 1 && h.shown[0].message == "b" && h.shown[0].t == 0);
    // An Undo with no place still runs out on time: no undo after its 6 s, seen or not.
    Queue u;
    const uint64_t uid = u.show({0, Kind::Undo, "Deleted", "", 6});
    u.show({0, Kind::Plain, "a", "", 2.6});
    CHECK(u.step(4, 0).empty() && u.undo() && u.undo()->t == 4 && u.shown[1].t == 0);
    const auto gone = u.step(2.5, 0);
    CHECK(gone.size() == 1 && gone[0] == uid && !u.undo() && u.shown.size() == 1);
    // An unlock pushed back out of its place keeps the waiting list at kMaxWaiting: it is counted.
    Queue e;
    e.show({0, Kind::Plain, "x", "", 6});
    e.queue_unlock({0, Kind::Unlock, "A", "Red", 4}, many);
    e.step(0.1, 2); // A shows beside x
    CHECK(e.shown.size() == 2 && e.shown[1].kind == Kind::Unlock && e.waiting.empty());
    for (int i = 0; i < 3; i++) e.queue_unlock({0, Kind::Unlock, "" + std::to_string(i), "Red", 4}, many);
    CHECK(e.waiting.size() == 3);
    e.show({0, Kind::Plain, "y", "", 6}); // takes the place of x (the oldest)... then of A
    e.show({0, Kind::Plain, "z", "", 6});
    CHECK((int)e.waiting.size() == app::toast::kMaxWaiting && e.waiting.front().message == "A");
    int counted = 0;
    for (const Toast& w2 : e.waiting) counted += w2.count;
    CHECK(counted == 4 && e.waiting.back().message == "2 achievements unlocked");
    // The same note again starts over where it is; no second copy.
    h.show({0, Kind::Plain, "b", "", 2.6});
    CHECK(h.shown.size() == 1);
    // The fades.
    Toast t{0, Kind::Plain, "x", "", 2.6};
    CHECK(app::toast::alpha(t) == 0);
    t.t = 0.06;
    CHECK(std::abs(app::toast::alpha(t) - 0.5) < 1e-9);
    t.t = 1;
    CHECK(app::toast::alpha(t) == 1);
    t.t = 2.45;
    CHECK(std::abs(app::toast::alpha(t) - 0.5) < 1e-9);
    // Signed out: the unlocks go, shown or waiting.
    q.clear_unlocks();
    CHECK(q.waiting.empty() && q.undo());
    for (const Toast& s : q.shown) CHECK(s.kind != Kind::Unlock);
}

// Where toasts go: stacked, centred, and never over a game picture or off the page.
inline void test_toast_places() {
    using app::toast::Box;
    const Box page{0, 0, 1280, 720};
    const std::vector<std::pair<double, double>> two{{400, 59}, {300, 43}};
    // The stage: from the top down; the second one stays away when it would reach a picture.
    auto at = app::toast::stack(two, 640, 11, 1, 7, {}, page);
    CHECK(at.size() == 2 && at[0].y == 11 && at[1].y == 11 + 59 + 7 && at[0].x == 440 && at[1].x == 490);
    at = app::toast::stack(two, 640, 11, 1, 7, {{300, 100, 680, 400}}, page);
    CHECK(at.size() == 1);
    at = app::toast::stack(two, 640, 11, 1, 7, {{300, 0, 680, 400}}, page); // the first would cover it: none (they wait)
    CHECK(at.empty());
    // A page: from above the hint band up.
    at = app::toast::stack(two, 640, 670, -1, 7, {}, page);
    CHECK(at.size() == 2 && at[0].y == 670 - 59 && at[1].y == 670 - 59 - 7 - 43);
    // A game alone in fullscreen: the widest black margin, the toasts smaller when they must be
    // (their sizes scale with the form's k here).
    const Box screen{0, 0, 1920, 1080};
    auto scaled = [&](const app::toast::Level& lv, double) {
        std::vector<std::pair<double, double>> v;
        if (lv.thin) return std::vector<std::pair<double, double>>{}; // this test's toasts have no thin form
        for (const auto& [w, h] : two) v.push_back({lv.narrow ? 0.0 : w * lv.k, h * lv.k});
        return v;
    };
    auto mg = app::toast::margin_fit(scaled, screen, {240, 0, 1440, 1080}, 12, 4, 48, 220); // 240 px each side: 54 %, too small
    CHECK(!mg.ok);
    mg = app::toast::margin_fit(scaled, screen, {250, 0, 1420, 1080}, 12, 4, 48, 220); // 250 px each side: 55 %
    CHECK(mg.ok && mg.level.k == app::toast::kMinMarginScale && mg.inner.x == 12 && mg.inner.y == 12);
    mg = app::toast::margin_fit(scaled, screen, {320, 0, 1280, 1080}, 12, 4, 48, 220); // 320 px each side: 70 %
    CHECK(mg.ok && mg.level.k == 0.7);
    mg = app::toast::margin_fit(scaled, screen, {0, 0, 1920, 1080}, 12, 4, 48, 220); // the picture fills the screen: they wait
    CHECK(!mg.ok);
    mg = app::toast::margin_fit(scaled, screen, {420, 140, 1080, 800}, 12, 4, 48, 220); // room beside it: full size
    CHECK(mg.ok && mg.level.k == 1 && mg.inner.y == 12);
    mg = app::toast::margin_fit(scaled, screen, {150, 0, 1620, 1080}, 12, 4, 48, 220); // 150 px: no narrow form, none
    CHECK(!mg.ok);
    // In the margin the toasts are laid out at scale k: the boxes shrink with k, the text never
    // below the floor (a toast's 20 px text at 1280x720 and 55 %: 14 px, not 7.3).
    for (double k : {app::toast::kMinMarginScale, 0.7, 1.0})
        for (double ref : {15.0, 17.0, 20.0, 24.0}) {
            CHECK(app::page::text_px(ref, (2.0 / 3.0) * k, 1.0) >= app::page::text_floor(ref, 1.0));
            CHECK(app::page::text_px(ref, (2.0 / 3.0) * k, 1.0) <= std::max(app::page::text_px(ref, 2.0 / 3.0, 1.0), app::page::text_floor(ref, 1.0)));
        }
    // When the floored toast is wider than the margin it gets no place there: it waits.
    const Box narrow{12, 12, 200, 400};
    CHECK(app::toast::stack({{260, 40}}, narrow.x + narrow.w / 2, narrow.y, 1, 6, {}, narrow).empty());
    CHECK(app::toast::stack({{180, 40}}, narrow.x + narrow.w / 2, narrow.y, 1, 6, {}, narrow).size() == 1);
    // Too wide for the page: none.
    CHECK(app::toast::stack({{1400, 50}}, 640, 10, 1, 7, {}, page).empty());
}

// A dialog's buttons: focus on Cancel when something is lost, else on the action; Enter held from
// before the dialog opened does nothing; clicks, keys, the controller and a check's answer.
inline void test_dialog_footer() {
    using app::nav::FooterAnswer;
    using app::nav::FooterInput;
    CHECK(app::nav::footer_first_focus(true) == 0);
    CHECK(app::nav::footer_first_focus(false) == 1);
    CHECK(app::nav::footer_first_focus(false, 1) == 2); // the reminder with its switch: on Start
    CHECK(app::nav::footer_first_focus(true, 1) == 1);
    int focus = app::nav::footer_first_focus(true);
    FooterInput in;
    in.enter = true; // the Enter that opened it, still held
    in.open_for = 0;
    CHECK(app::nav::footer_step(focus, in) == FooterAnswer::Pending);
    in.open_for = 0.02;
    CHECK(app::nav::footer_step(focus, in) == FooterAnswer::Cancel); // Enter on the default: nothing lost
    focus = 0;
    FooterInput right;
    right.right = true;
    CHECK(app::nav::footer_step(focus, right) == FooterAnswer::Pending && focus == 1);
    CHECK(app::nav::footer_step(focus, right) == FooterAnswer::Pending && focus == 1); // stays at the end
    CHECK(app::nav::footer_step(focus, in) == FooterAnswer::Confirm);
    FooterInput left;
    left.left = true;
    CHECK(app::nav::footer_step(focus, left) == FooterAnswer::Pending && focus == 0);
    // Mouse: a click on either button, wherever the focus is.
    FooterInput click;
    click.click_confirm = true;
    focus = 0;
    CHECK(app::nav::footer_step(focus, click) == FooterAnswer::Confirm && focus == 1);
    click = {};
    click.click_cancel = true;
    CHECK(app::nav::footer_step(focus, click) == FooterAnswer::Cancel && focus == 0);
    // The controller's B cancels at once, focus anywhere.
    FooterInput b;
    b.back = true;
    focus = 1;
    CHECK(app::nav::footer_step(focus, b) == FooterAnswer::Cancel);
    // A check's scripted answer (restart dialogs).
    FooterInput sc;
    sc.scripted = 1;
    CHECK(app::nav::footer_step(focus, sc) == FooterAnswer::Confirm);
    sc.scripted = -1;
    CHECK(app::nav::footer_step(focus, sc) == FooterAnswer::Cancel);
    CHECK(app::nav::footer_step(focus, FooterInput{}) == FooterAnswer::Pending);
    // A dialog's own stop before the buttons (a switch): Left reaches it, Up jumps to it, Down to the action.
    focus = app::nav::footer_first_focus(false, 1);
    CHECK(app::nav::footer_step(focus, left, 1) == FooterAnswer::Pending && focus == 1);
    CHECK(app::nav::footer_step(focus, left, 1) == FooterAnswer::Pending && focus == 0);
    CHECK(app::nav::footer_step(focus, in, 1) == FooterAnswer::Extra && focus == 0);
    FooterInput down;
    down.down = true;
    CHECK(app::nav::footer_step(focus, down, 1) == FooterAnswer::Pending && focus == 2);
    FooterInput up;
    up.up = true;
    CHECK(app::nav::footer_step(focus, up, 1) == FooterAnswer::Pending && focus == 0);
    CHECK(app::nav::footer_step(focus, up) == FooterAnswer::Pending && focus == 0); // no own stops: Up does nothing
    focus = 7;
    CHECK(app::nav::footer_step(focus, FooterInput{}) == FooterAnswer::Pending && focus == 1); // kept in range
}

// Tab and Shift+Tab: the next and the previous stop, as the arrows go there.
// Chips side by side: as wide as their labels when they fit; else the widest give way first.
inline void test_chip_widths() {
    using app::page::fit_widths;
    using app::page::row_fits;
    CHECK(row_fits({100, 200}, 310, 10) && !row_fits({100, 200}, 309, 10) && row_fits({}, 0, 10));
    CHECK((fit_widths({100, 200}, 400, 10) == std::vector<double>{100, 200}));
    // 290 for two chips: the short one stays whole, the long one takes what is left.
    CHECK((fit_widths({100, 300}, 300, 10) == std::vector<double>{100, 190}));
    // Two long ones share alike.
    const std::vector<double> w = fit_widths({100, 300, 400}, 520, 10);
    CHECK(w[0] == 100 && w[1] == 200 && w[2] == 200);
    // No room for even the short ones whole: all alike.
    const std::vector<double> e = fit_widths({100, 300}, 110, 10);
    CHECK(e[0] == 50 && e[1] == 50);
    CHECK(fit_widths({}, 100, 10).empty());
}

// A cart's name on its label: whole, then narrower letters, then a little smaller, then "…".
inline void test_label_fit() {
    using app::page::fit_label;
    const auto whole = fit_label(40, 12, 50, 10);
    CHECK(whole.size == 12 && whole.squeeze == 1 && !whole.cut);
    const auto narrow = fit_label(60, 12, 48, 10); // 0.8 of its width
    CHECK(narrow.size == 12 && narrow.squeeze == 0.8 && !narrow.cut);
    const auto smaller = fit_label(90, 12, 48, 10); // 0.6 needs 54: 10.67 px at 0.6
    CHECK(smaller.size < 12 && smaller.size > 10 && smaller.squeeze == app::page::kLabelSqueeze && !smaller.cut);
    const auto cut = fit_label(200, 12, 48, 10); // even 10 px at 0.6 is 100
    CHECK(cut.size == 10 && cut.squeeze == app::page::kLabelSqueeze && cut.cut);
    const auto big_floor = fit_label(90, 9, 48, 10); // the tight size never grows the text
    CHECK(big_floor.size <= 9);
}

inline void test_tab_order() {
    using app::nav::Button;
    using app::nav::TabAxis;
    CHECK(app::nav::tab_arrow(TabAxis::Across, false) == Button::Right);
    CHECK(app::nav::tab_arrow(TabAxis::Across, true) == Button::Left);
    CHECK(app::nav::tab_arrow(TabAxis::Down, false) == Button::Down);
    CHECK(app::nav::tab_arrow(TabAxis::Down, true) == Button::Up);
    CHECK(app::nav::tab_arrow(TabAxis::None, false) == Button::Count);
    CHECK(app::nav::tab_arrow(TabAxis::None, true) == Button::Count);
    // In a dialog Tab walks the buttons as Right does.
    int focus = 0;
    app::nav::FooterInput tab;
    tab.right = app::nav::tab_arrow(TabAxis::Across, false) == Button::Right;
    app::nav::footer_step(focus, tab);
    CHECK(focus == 1);
}

} // namespace page_tests
