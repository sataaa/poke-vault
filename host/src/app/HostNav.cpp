#include "HostNav.hpp"

#include <algorithm>
#include <cmath>

namespace pv::app::nav {

namespace {

bool has(const std::vector<int>& v, int x) { return std::find(v.begin(), v.end(), x) != v.end(); }

// Directions of a stick, with a lower threshold to let go than to press, so a stick resting
// near the edge does not flicker.
uint32_t stick_directions(double x, double y, uint32_t& stick) {
    auto axis = [&](double v, Button neg, Button pos) {
        uint32_t m = 0;
        const bool had_neg = stick & bit(neg), had_pos = stick & bit(pos);
        if (v <= -(had_neg ? kStickRelease : kStickPress)) m |= bit(neg);
        if (v >= (had_pos ? kStickRelease : kStickPress)) m |= bit(pos);
        return m;
    };
    const uint32_t h = axis(x, Button::Left, Button::Right), v = axis(y, Button::Up, Button::Down);
    // Slanted: the larger axis only.
    stick = h && v ? (std::abs(x) >= std::abs(y) ? h : v) : (h | v);
    return stick;
}

} // namespace

int xinput_code(Button b) {
    switch (b) {
    case Button::Up: return xi::DpadUp;
    case Button::Down: return xi::DpadDown;
    case Button::Left: return xi::DpadLeft;
    case Button::Right: return xi::DpadRight;
    case Button::Confirm: return xi::A;
    case Button::Back: return xi::B;
    case Button::TabPrev: return xi::LShoulder;
    case Button::TabNext: return xi::RShoulder;
    case Button::Menu: return xi::Start;
    case Button::Extra: return xi::X;
    case Button::Undo: return xi::Y;
    case Button::View: return xi::Back;
    default: return -1;
    }
}

int generic_code(const Bindings& b, Button button) {
    switch (button) {
    case Button::Confirm: return b.generic[(int)GbButton::A];
    case Button::Back: return b.generic[(int)GbButton::B];
    case Button::Menu: return b.generic[(int)GbButton::Start];
    default: return -1;
    }
}

uint32_t from_xinput(const std::vector<int>& held, double x, double y, uint32_t& stick, double lt, double rt) {
    uint32_t m = stick_directions(x, y, stick);
    if (lt >= kTriggerPress) m |= bit(Button::PagePrev);
    if (rt >= kTriggerPress) m |= bit(Button::PageNext);
    for (int i = 0; i < (int)Button::Count; i++)
        if (const int code = xinput_code((Button)i); code >= 0 && has(held, code)) m |= bit((Button)i);
    return m;
}

uint32_t from_generic(const Bindings& b, const std::vector<int>& held, double x, double y, uint32_t hat, uint32_t& stick) {
    uint32_t m = stick_directions(x, y, stick);
    if (hat & gb_button_bit(GbButton::Up)) m |= bit(Button::Up);
    if (hat & gb_button_bit(GbButton::Down)) m |= bit(Button::Down);
    if (hat & gb_button_bit(GbButton::Left)) m |= bit(Button::Left);
    if (hat & gb_button_bit(GbButton::Right)) m |= bit(Button::Right);
    // Directions the player bound to buttons count too.
    const std::pair<GbButton, Button> dirs[] = {
        {GbButton::Up, Button::Up}, {GbButton::Down, Button::Down}, {GbButton::Left, Button::Left}, {GbButton::Right, Button::Right}};
    for (const auto& [gb, nav] : dirs)
        if (b.generic[(int)gb] != kNoBinding && has(held, b.generic[(int)gb])) m |= bit(nav);
    for (Button nav : {Button::Confirm, Button::Back, Button::Menu})
        if (const int code = generic_code(b, nav); code != kNoBinding && has(held, code)) m |= bit(nav);
    return m;
}

uint32_t Repeat::step(uint32_t held, double now) {
    blocked &= held; // let go: no longer held back
    const uint32_t live = held & ~blocked;
    uint32_t pressed = live & ~last;
    const uint32_t dirs = live & kDirections;
    if ((pressed & kDirections) || dirs != (last & kDirections)) {
        next = now + kRepeatDelay;
    } else if (dirs && now >= next) {
        pressed |= dirs;
        next = now + kRepeatRate;
    }
    last = live;
    return pressed;
}

uint32_t presses(PadState& p, uint32_t held, bool host, double now) {
    if (!p.seen || !host) {
        p.seen = true;
        p.repeat.reset(held);
        p.repeat.step(held, now);
        return 0;
    }
    return p.repeat.step(held, now);
}

void keep_connected(std::map<int, PadState>& pads, const std::vector<int>& keys) {
    for (auto it = pads.begin(); it != pads.end();)
        it = has(keys, it->first) ? std::next(it) : pads.erase(it);
}

uint32_t dialog_gb_buttons(uint32_t nav) {
    const std::pair<Button, GbButton> map[] = {{Button::Up, GbButton::Up},     {Button::Down, GbButton::Down},
                                               {Button::Left, GbButton::Left}, {Button::Right, GbButton::Right},
                                               {Button::Confirm, GbButton::A}, {Button::Back, GbButton::B},
                                               {Button::Menu, GbButton::Start}};
    uint32_t out = 0;
    for (const auto& [b, gb] : map)
        if (nav & bit(b)) out |= gb_button_bit(gb);
    return out;
}

const char* hint_label_name(HintLabel l) {
    switch (l) {
    case HintLabel::Play: return "Play";
    case HintLabel::Choose: return "Choose";
    case HintLabel::Back: return "Back";
    case HintLabel::Close: return "Close";
    case HintLabel::Tabs: return "Tabs";
    case HintLabel::Menu: return "Menu";
    case HintLabel::Manage: return "Manage";
    case HintLabel::Filter: return "Filter";
    case HintLabel::Undo: return "Undo";
    case HintLabel::Scroll: return "Scroll";
    case HintLabel::Shelves: return "Shelves";
    case HintLabel::ChangeTab: return "Change tab";
    case HintLabel::ChooseGame: return "Choose game";
    case HintLabel::ToGame: return "Back to the game";
    case HintLabel::Expand: return "Expand";
    case HintLabel::Show: return "Show";
    case HintLabel::Sort: return "Sort";
    case HintLabel::Refresh: return "Refresh";
    case HintLabel::Shelf: return "Shelf";
    case HintLabel::Achievements: return "Achievements";
    case HintLabel::TypeJump: return "Type to jump";
    case HintLabel::Section: return "Section";
    case HintLabel::OpenGame: return "Open game";
    case HintLabel::Generation: return "Generation";
    case HintLabel::Category: return "Category";
    default: return "?";
    }
}

std::vector<HintItem> hint_items(const HintPage& p) {
    if (p.onboarding || p.transfer_pak) return {};
    if (p.badges && !p.modal && !p.dex) {
        std::vector<HintItem> h = {{Button::Confirm, HintLabel::Expand}, {Button::TabNext, HintLabel::Show}, {Button::Extra, HintLabel::Sort},
                                   {Button::View, HintLabel::Close}};
        if (p.badges_docked) h.push_back({Button::Right, HintLabel::Shelf});
        if (p.badges_beside) h.push_back({Button::Back, HintLabel::ToGame});
        h.push_back({Button::Count, HintLabel::TypeJump});
        if (p.undo) h.push_back({Button::Undo, HintLabel::Undo});
        else h.push_back({Button::Undo, HintLabel::Refresh});
        return h;
    }
    if (p.stage && !p.modal && !p.dex) {
        if (p.frame) return {{Button::Confirm, HintLabel::Choose}, {Button::Back, HintLabel::Back}, {Button::Down, HintLabel::Tabs}};
        if (p.row) return {{Button::Confirm, HintLabel::Choose}, {Button::TabNext, HintLabel::Shelves}, {Button::Menu, HintLabel::Tabs}};
        if (p.host_keys) return {{Button::Count, HintLabel::ChooseGame}, {Button::Back, HintLabel::ToGame}};
        return {};
    }
    std::vector<HintItem> h;
    if (p.card) { // the Trainer Card over the page
        // Signed in: the sections and the games; signed out: its one button (Open Settings).
        if (p.card_games) h = {{Button::TabNext, HintLabel::Section}, {Button::Confirm, HintLabel::OpenGame}};
        else h = {{Button::Confirm, HintLabel::Choose}};
        h.push_back({Button::Back, HintLabel::Close});
        return h;
    }
    if (p.modal) {
        h = {{Button::Confirm, HintLabel::Choose}, {Button::Back, HintLabel::Back}};
        if (p.scroll) h.push_back({Button::Down, HintLabel::Scroll});
        return h; // nothing of the page under a dialog, Undo neither
    }
    if (p.frame) { // the title strip's buttons (they leave as a dialog or the Pokédex opens)
        h = {{Button::Confirm, HintLabel::Choose}, {Button::Back, HintLabel::Back}, {Button::Down, HintLabel::Tabs}};
        return h;
    }
    if (p.dex) {
        if (p.dex_sections) h.push_back({Button::TabNext, HintLabel::Generation});
        h.push_back({Button::Confirm, HintLabel::Choose});
        h.push_back({Button::Back, HintLabel::Close});
    } else if (p.shelf && p.shelves) {
        h = {{Button::Confirm, HintLabel::Choose}, {Button::TabNext, HintLabel::Shelves}, {Button::Menu, HintLabel::Tabs}};
    } else {
        h.push_back({Button::Confirm, p.shelf && p.detail_line ? HintLabel::Achievements : p.shelf ? HintLabel::Play : HintLabel::Choose});
        if (p.shelf && p.manage) h.push_back({Button::Extra, HintLabel::Manage});
        h.push_back({Button::TabNext, (p.shelf && p.boards) || p.saves_chips ? HintLabel::Shelves
                                      : p.settings                      ? HintLabel::Category
                                                                        : HintLabel::ChangeTab});
        if (p.settings_pane) h.push_back({Button::Back, HintLabel::Back});
        h.push_back({Button::Menu, HintLabel::Tabs});
        if (p.saves) h.push_back({Button::Count, HintLabel::TypeJump});
    }
    if (p.undo) h.push_back({Button::Undo, HintLabel::Undo});
    return h;
}

std::vector<HintItem> one_per_key(std::vector<HintItem> items, HintDevice device) {
    if (device != HintDevice::Keys) return items;
    auto esc = [](Button b) { return b == Button::Back || b == Button::Menu; };
    bool seen = false;
    std::vector<HintItem> out;
    for (const HintItem& it : items) {
        if (esc(it.button)) {
            if (seen) continue;
            seen = true;
        }
        out.push_back(it);
    }
    return out;
}

Button tab_arrow(TabAxis axis, bool shift) {
    switch (axis) {
    case TabAxis::Across: return shift ? Button::Left : Button::Right;
    case TabAxis::Down: return shift ? Button::Up : Button::Down;
    default: return Button::Count;
    }
}

FooterAnswer footer_step(int& focus, const FooterInput& in, int extra) {
    const int last = extra + 1;
    focus = std::clamp(focus, 0, last);
    if (in.left) focus = std::max(0, focus - 1);
    if (in.right) focus = std::min(last, focus + 1);
    if (extra > 0 && in.up) focus = 0;
    if (extra > 0 && in.down) focus = last;
    if (in.click_cancel) return focus = extra, FooterAnswer::Cancel;
    if (in.click_confirm) return focus = last, FooterAnswer::Confirm;
    if (in.open_for > 0 && in.enter) return focus < extra ? FooterAnswer::Extra : focus == extra ? FooterAnswer::Cancel : FooterAnswer::Confirm;
    if (in.back) return FooterAnswer::Cancel;
    if (in.scripted != 0) return in.scripted > 0 ? FooterAnswer::Confirm : FooterAnswer::Cancel;
    return FooterAnswer::Pending;
}

int footer_first_focus(bool action_loses, int extra) { return action_loses ? extra : extra + 1; }

int shelf_detail_focus(int focus, bool on_library_content, bool tabs) {
    return focus == -2 && !(on_library_content && tabs) ? -1 : focus;
}

int detail_focus_step(int focus, bool left, bool right, bool up, bool manage, bool line) {
    if (focus == kDetailLine && !line) focus = 1;
    if (focus == 0 && !manage) focus = 1;
    if (up) return -1;
    // The stops in order, left to right.
    int order[3], n = 0;
    if (line) order[n++] = kDetailLine;
    if (manage) order[n++] = 0;
    order[n++] = 1;
    int at = n - 1;
    for (int k = 0; k < n; k++)
        if (order[k] == focus) at = k;
    if (left && at > 0) at--;
    if (right && at + 1 < n) at++;
    return order[at];
}

bool snap_selection_to_shelf(bool shelf_changed, bool selected_shown, bool modal, bool running, bool pending) {
    return shelf_changed && !selected_shown && !modal && !running && !pending;
}

HintDevice hint_device(HintDevice before, bool key_pressed, bool pad_pressed, ControllerKind pad_kind) {
    if (pad_pressed) return pad_kind == ControllerKind::XInput ? HintDevice::XInput : HintDevice::Generic;
    if (key_pressed) return HintDevice::Keys;
    return before;
}

Use pad_use(const Gate& g, ControllerKind kind, int index, int key) {
    if (!g.window_active || g.capturing) return Use::Off;
    if (g.dialog) return Use::Host;
    if (g.game_has_pad || key == g.menu_pad || has(g.game_pads, key)) return Use::Game;
    const bool runtime = std::any_of(g.runtime_slots.begin(), g.runtime_slots.end(), [](int s) { return s >= 0; });
    if (runtime && (kind == ControllerKind::Generic || g.generic_connected)) return Use::Game;
    if (kind == ControllerKind::XInput && has(g.runtime_slots, index)) return Use::Game;
    return Use::Host;
}

int next_game(const std::vector<bool>& live, int focus, int dir) {
    const int n = (int)live.size();
    if (n == 0 || (dir != 1 && dir != -1)) return -1;
    int at = focus >= 0 && focus < n ? focus : (dir > 0 ? -1 : n);
    for (int step = 0; step < n; step++) {
        at = ((at + dir) % n + n) % n;
        if (at == focus) return -1;
        if (live[at]) return at;
    }
    return -1;
}

int tab_stop(int focus, int dir, bool mark, bool dex, bool gba) {
    std::vector<int> order{0, 1, 2};
    if (mark) order.push_back(kTabStopMark);
    order.push_back(kTabStopProfile);
    if (dex) order.push_back(3);
    if (focus == kTabStopGba && !gba) return order.back(); // the button went: the last stop left
    if (gba) order.push_back(kTabStopGba);
    int at = 0;
    for (int i = 0; i < (int)order.size(); i++)
        if (order[i] == focus) at = i;
    if (focus == kTabStopMark && !mark) return dir < 0 ? 2 : kTabStopProfile; // the mark went: Left Settings, else the profile
    if (focus == 3 && !dex) return kTabStopProfile; // no dock: the last stop is the profile
    return order[std::clamp(at + (dir < 0 ? -1 : dir > 0 ? 1 : 0), 0, (int)order.size() - 1)];
}

} // namespace pv::app::nav
