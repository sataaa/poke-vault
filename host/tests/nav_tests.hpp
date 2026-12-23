// Tests of the host UI by controller: printed buttons, held directions that repeat, which
// controllers may move the host UI while games run, the shortcuts taken from a game window,
// Ctrl+Tab between games, tooltips that stay off the game screens, the hint bar, and Undo of a
// save swap or deletion.
#pragma once

#include <random>

#include "app/Config.hpp"
#include "app/HostNav.hpp"
#include "app/RetroArchConfig.hpp"
#include "app/Stage.hpp"
#include "ui/Interaction.hpp"

namespace nav_tests {

using namespace pv;
using app::ControllerKind;
using app::nav::bit;
using app::nav::Button;

// Printed buttons on an XInput controller; the stick with its two thresholds; a generic
// controller through the player's Game Boy bindings.
inline void test_nav_buttons() {
    uint32_t stick = 0;
    CHECK(app::nav::from_xinput({app::xi::A}, 0, 0, stick) == bit(Button::Confirm));
    CHECK(app::nav::from_xinput({app::xi::B}, 0, 0, stick) == bit(Button::Back)); // B goes back, as printed
    CHECK(app::nav::from_xinput({app::xi::LShoulder, app::xi::RShoulder}, 0, 0, stick) ==
          (bit(Button::TabPrev) | bit(Button::TabNext)));
    CHECK(app::nav::from_xinput({app::xi::Start}, 0, 0, stick) == bit(Button::Menu));
    CHECK(app::nav::from_xinput({app::xi::X, app::xi::Y}, 0, 0, stick) == (bit(Button::Extra) | bit(Button::Undo)));
    CHECK(app::nav::from_xinput({app::xi::DpadLeft, app::xi::DpadDown}, 0, 0, stick) == (bit(Button::Left) | bit(Button::Down)));
    // The View (Back) button opens the achievements panel; the sticks' presses mean nothing here.
    CHECK(app::nav::from_xinput({app::xi::Back, app::xi::LThumb, app::xi::RThumb}, 0, 0, stick) == bit(Button::View));
    // Stick: 0.5 to press, it stays down to 0.35, then lets go.
    stick = 0;
    CHECK(app::nav::from_xinput({}, 0.45, 0, stick) == 0);
    CHECK(app::nav::from_xinput({}, 0.55, 0, stick) == bit(Button::Right));
    CHECK(app::nav::from_xinput({}, 0.40, 0, stick) == bit(Button::Right));
    CHECK(app::nav::from_xinput({}, 0.30, 0, stick) == 0);
    CHECK(app::nav::from_xinput({}, 0, -0.9, stick) == bit(Button::Up)); // y is down-positive
    // Slanted: the larger axis only, never two directions at once.
    stick = 0;
    CHECK(app::nav::from_xinput({}, 0.8, 0.6, stick) == bit(Button::Right));
    CHECK(app::nav::from_xinput({}, 0.6, 0.8, stick) == bit(Button::Down));
    CHECK(app::nav::from_xinput({}, -0.7, -0.71, stick) == bit(Button::Up));
    // Generic: Game Boy A, B and Start as bound; no tabs, X or Y.
    const app::Bindings b = app::default_bindings();
    stick = 0;
    CHECK(app::nav::from_generic(b, {b.generic[(int)app::GbButton::A]}, 0, 0, 0, stick) == bit(Button::Confirm));
    CHECK(app::nav::from_generic(b, {b.generic[(int)app::GbButton::B]}, 0, 0, 0, stick) == bit(Button::Back));
    CHECK(app::nav::from_generic(b, {b.generic[(int)app::GbButton::Start]}, 0, 0, 0, stick) == bit(Button::Menu));
    CHECK(app::nav::from_generic(b, {}, 0, 0, app::gb_button_bit(app::GbButton::Up), stick) == bit(Button::Up));
    CHECK(app::nav::generic_code(b, Button::TabNext) == -1 && app::nav::generic_code(b, Button::Undo) == -1);
    CHECK(app::nav::xinput_code(Button::Confirm) == app::xi::A && app::nav::xinput_code(Button::Menu) == app::xi::Start);
}

// A button counts once when it goes down; a held direction repeats after 0.4 s, every 0.09 s.
inline void test_nav_repeat() {
    app::nav::Repeat r;
    const uint32_t a = bit(Button::Confirm), right = bit(Button::Right);
    CHECK(r.step(a, 0.0) == a);
    CHECK(r.step(a, 0.5) == 0); // held A never repeats
    CHECK(r.step(0, 0.6) == 0);
    CHECK(r.step(right, 1.0) == right);
    CHECK(r.step(right, 1.3) == 0);
    CHECK(r.step(right, 1.40) == right);
    CHECK(r.step(right, 1.45) == 0);
    CHECK(r.step(right, 1.50) == right);
    CHECK(r.step(0, 1.6) == 0);
    // Back from a game: what is held then does not count until it is pressed again.
    r.reset(a | right);
    CHECK(r.step(a | right, 2.0) == 0);
    CHECK(r.step(a | right, 2.5) == 0); // no repeat of a direction held from before (no fresh press)
    CHECK(r.step(0, 2.6) == 0);
    CHECK(r.step(a, 2.7) == a);
    // Two directions held, one let go: the other waits the first delay again.
    const uint32_t down = bit(Button::Down);
    app::nav::Repeat two;
    CHECK(two.step(right | down, 0.0) == (right | down));
    CHECK(two.step(right | down, 0.45) == (right | down));
    CHECK(two.step(right, 1.0) == 0); // long past the next repeat: still nothing at once
    CHECK(two.step(right, 1.3) == 0);
    CHECK(two.step(right, 1.41) == right);
    // A dialog opens while Right and A are held: neither acts in it until let go.
    app::nav::Repeat dlg;
    CHECK(dlg.step(right | a, 0.0) == (right | a));
    dlg.hold_back();
    CHECK(dlg.step(right | a, 0.5) == 0 && dlg.step(right | a, 2.0) == 0);
    CHECK(dlg.step(a, 2.1) == 0);         // Right let go; A still held back
    CHECK(dlg.step(a | right, 2.2) == right); // Right pressed again acts
    CHECK(dlg.step(right, 2.3) == 0 && dlg.step(right | a, 2.4) == a);
}

// A controller seen for the first time (plugged in, or the PC woke up) with a button held: the
// button does nothing until released. Back from a game, the same. Unplugged ones are forgotten.
inline void test_nav_pads() {
    const uint32_t a = bit(Button::Confirm), up = bit(Button::Up);
    app::nav::PadState p;
    CHECK(app::nav::presses(p, a | up, true, 0.0) == 0);
    CHECK(app::nav::presses(p, a | up, true, 1.0) == 0); // no repeat of what was held at first sight
    CHECK(app::nav::presses(p, 0, true, 1.1) == 0);
    CHECK(app::nav::presses(p, a, true, 1.2) == a);
    app::nav::PadState q;
    CHECK(app::nav::presses(q, 0, true, 0.0) == 0);
    CHECK(app::nav::presses(q, a, false, 0.1) == 0); // the game's
    CHECK(app::nav::presses(q, a, true, 0.2) == 0);  // the host's again, A still held
    CHECK(app::nav::presses(q, 0, true, 0.3) == 0 && app::nav::presses(q, a, true, 0.4) == a);
    app::nav::PadState d; // a dialog opens on the frame A is first seen down: A waits for its release
    CHECK(app::nav::presses(d, 0, true, 0.0) == 0);
    d.repeat.hold_back(), d.repeat.reset(a);
    CHECK(app::nav::presses(d, a, true, 0.1) == 0 && app::nav::presses(d, 0, true, 0.2) == 0 && app::nav::presses(d, a, true, 0.3) == a);
    std::map<int, app::nav::PadState> pads;
    pads[1];
    pads[2];
    pads[7];
    app::nav::keep_connected(pads, {2, 9});
    CHECK(pads.size() == 1 && pads.count(2) == 1);
}

// The Transfer Pak picker and the Stadium confirm read printed buttons as the Game Boy's: printed
// B goes back, printed A confirms, whatever the Game Boy bindings are.
inline void test_nav_dialog_buttons() {
    using app::gb_button_bit;
    using app::GbButton;
    CHECK(app::nav::dialog_gb_buttons(bit(Button::Back)) == gb_button_bit(GbButton::B));
    CHECK(app::nav::dialog_gb_buttons(bit(Button::Confirm)) == gb_button_bit(GbButton::A));
    CHECK(app::nav::dialog_gb_buttons(bit(Button::Menu)) == gb_button_bit(GbButton::Start));
    CHECK(app::nav::dialog_gb_buttons(bit(Button::Left) | bit(Button::Up)) ==
          (gb_button_bit(GbButton::Left) | gb_button_bit(GbButton::Up)));
    CHECK(app::nav::dialog_gb_buttons(bit(Button::Undo) | bit(Button::Extra) | bit(Button::TabNext)) == 0);
    // An Xbox controller's printed B reaches the dialog as B (with the default bindings, the Game
    // Boy's A sits on printed B: that must not confirm).
    uint32_t stick = 0;
    CHECK(app::nav::dialog_gb_buttons(app::nav::from_xinput({app::xi::B}, 0, 0, stick)) == gb_button_bit(GbButton::B));
}

// The hint bar: what it lists where, and whose names.
inline void test_nav_hints() {
    using app::nav::HintLabel;
    using app::nav::HintPage;
    auto labels = [](const HintPage& p) {
        std::vector<HintLabel> v;
        for (const auto& h : app::nav::hint_items(p)) v.push_back(h.label);
        return v;
    };
    HintPage shelf;
    shelf.shelf = true;
    CHECK((labels(shelf) == std::vector<HintLabel>{HintLabel::Play, HintLabel::ChangeTab, HintLabel::Tabs}));
    shelf.manage = true;
    CHECK((labels(shelf) == std::vector<HintLabel>{HintLabel::Play, HintLabel::Manage, HintLabel::ChangeTab, HintLabel::Tabs}));
    shelf.undo = true;
    CHECK(labels(shelf).back() == HintLabel::Undo);
    HintPage tabs = shelf; // the keys on the shelf tabs: Enter shows one, LB/RB change the shelf
    tabs.shelves = true;
    CHECK((labels(tabs) == std::vector<HintLabel>{HintLabel::Choose, HintLabel::Shelves, HintLabel::Tabs, HintLabel::Undo}));
    CHECK(app::nav::hint_items(tabs)[1].button == app::nav::Button::TabNext);
    HintPage boards = shelf; // the keys on the boards, with shelf tabs above: LB/RB change the shelf there too
    boards.boards = true;
    CHECK((labels(boards) == std::vector<HintLabel>{HintLabel::Play, HintLabel::Manage, HintLabel::Shelves, HintLabel::Tabs, HintLabel::Undo}));
    // The top row's shelves while games run: Choose, LB/RB Shelves, Menu or Esc to the tabs; else no bar there.
    HintPage row;
    row.stage = true;
    CHECK(labels(row).empty());
    row.row = true;
    CHECK((labels(row) == std::vector<HintLabel>{HintLabel::Choose, HintLabel::Shelves, HintLabel::Tabs}));
    CHECK(app::nav::hint_items(row)[2].button == app::nav::Button::Menu);
    row.modal = true;
    CHECK((labels(row) == std::vector<HintLabel>{HintLabel::Choose, HintLabel::Back}));
    // The Trainer Card, on the stage or the shelf: LB/RB (Tab) the sections, Enter opens a game, Esc closes;
    // signed out only its button and Close.
    row.card = true;
    CHECK((labels(row) == std::vector<HintLabel>{HintLabel::Choose, HintLabel::Close}));
    row.card_games = true;
    CHECK((labels(row) == std::vector<HintLabel>{HintLabel::Section, HintLabel::OpenGame, HintLabel::Close}));
    CHECK(app::nav::hint_items(row)[0].button == app::nav::Button::TabNext && app::nav::hint_items(row)[2].button == app::nav::Button::Back);

    // The keys on the shelf tabs (-2) go back to the carts once they leave the library page's
    // content (another zone or page, a game started) or the tabs are gone; other places pass.
    CHECK(app::nav::shelf_detail_focus(-2, true, true) == -2);
    CHECK(app::nav::shelf_detail_focus(-2, false, true) == -1);
    CHECK(app::nav::shelf_detail_focus(-2, true, false) == -1);
    for (int f : {-1, 0, 1}) CHECK(app::nav::shelf_detail_focus(f, false, false) == f);
    // The selection moves onto the shown shelf only when the shelf (or its carts) changed, it is
    // not already on it, and no dialog, game, waiting start or Transfer Pak picker uses it.
    CHECK(app::nav::snap_selection_to_shelf(true, false, false, false, false));
    CHECK(!app::nav::snap_selection_to_shelf(false, false, false, false, false)); // never every frame
    CHECK(!app::nav::snap_selection_to_shelf(true, true, false, false, false));
    CHECK(!app::nav::snap_selection_to_shelf(true, false, true, false, false)); // a dialog is open
    CHECK(!app::nav::snap_selection_to_shelf(true, false, false, true, false)); // games run
    CHECK(!app::nav::snap_selection_to_shelf(true, false, false, false, true)); // a start or the picker uses it
    HintPage dlg = shelf;
    dlg.modal = true; // nothing of the page, and no Undo, under a dialog
    CHECK((labels(dlg) == std::vector<HintLabel>{HintLabel::Choose, HintLabel::Back}));
    HintPage list = dlg; // a dialog whose keys are on a scrolling list: Down scrolls
    list.scroll = true;
    CHECK((labels(list) == std::vector<HintLabel>{HintLabel::Choose, HintLabel::Back, HintLabel::Scroll}));
    CHECK(app::nav::hint_items(list)[2].button == app::nav::Button::Down);
    // Settings: LB/RB change the category; in a category's settings Esc goes back to the column.
    HintPage set;
    set.settings = true;
    CHECK((labels(set) == std::vector<HintLabel>{HintLabel::Choose, HintLabel::Category, HintLabel::Tabs}));
    set.settings_pane = true;
    CHECK((labels(set) == std::vector<HintLabel>{HintLabel::Choose, HintLabel::Category, HintLabel::Back, HintLabel::Tabs}));
    // On the keyboard Back and Tabs are both Esc: the bar names Esc once (Back); a controller keeps both.
    {
        using app::nav::HintDevice;
        std::vector<HintLabel> keys, pad;
        for (const auto& h : app::nav::one_per_key(app::nav::hint_items(set), HintDevice::Keys)) keys.push_back(h.label);
        for (const auto& h : app::nav::one_per_key(app::nav::hint_items(set), HintDevice::XInput)) pad.push_back(h.label);
        CHECK((keys == std::vector<HintLabel>{HintLabel::Choose, HintLabel::Category, HintLabel::Back}));
        CHECK((pad == std::vector<HintLabel>{HintLabel::Choose, HintLabel::Category, HintLabel::Back, HintLabel::Tabs}));
        CHECK(app::nav::one_per_key(app::nav::hint_items(shelf), HintDevice::Keys).size() == app::nav::hint_items(shelf).size()); // one Esc only: all kept
        CHECK(app::nav::one_per_key(app::nav::hint_items(set), HintDevice::Generic).size() == 4);
    }
    // Saves: letters jump to a game; with chips LB/RB change the chip.
    HintPage sv;
    sv.saves = true;
    CHECK((labels(sv) == std::vector<HintLabel>{HintLabel::Choose, HintLabel::ChangeTab, HintLabel::Tabs, HintLabel::TypeJump}));
    sv.saves_chips = true;
    CHECK(labels(sv)[1] == HintLabel::Shelves);
    CHECK(app::nav::hint_items(sv).back().button == app::nav::Button::Count);
    HintPage stage;
    stage.stage = true;
    CHECK(labels(stage).empty());
    stage.dex = true; // the Pokédex: Enter chooses (a species opens its card), LB/RB (Tab) the generations when it has more than one
    CHECK((labels(stage) == std::vector<HintLabel>{HintLabel::Choose, HintLabel::Close}));
    stage.dex_sections = true;
    CHECK((labels(stage) == std::vector<HintLabel>{HintLabel::Generation, HintLabel::Choose, HintLabel::Close}));
    CHECK(app::nav::hint_items(stage)[0].button == app::nav::Button::TabNext);
    stage.dex_sections = false;
    HintPage pak;
    pak.modal = pak.transfer_pak = true;
    CHECK(labels(pak).empty());
    HintPage saves; // Saves or Settings: Choose, not Play; no Manage there
    saves.manage = true;
    CHECK((labels(saves) == std::vector<HintLabel>{HintLabel::Choose, HintLabel::ChangeTab, HintLabel::Tabs}));
    HintPage strip = shelf; // the keys on the title strip's buttons: their own three, no Undo
    strip.frame = true;
    CHECK((labels(strip) == std::vector<HintLabel>{HintLabel::Choose, HintLabel::Back, HintLabel::Tabs}));
    CHECK(app::nav::hint_items(strip)[2].button == app::nav::Button::Down);
    HintPage strip_stage = strip; // on the stage the host has the keys there: the same three
    strip_stage.stage = true;
    strip_stage.shelf = false;
    CHECK((labels(strip_stage) == std::vector<HintLabel>{HintLabel::Choose, HintLabel::Back, HintLabel::Tabs}));
    // The stage with the keys on the tabs: F1-F4 a game (no controller name), Esc back to the game.
    HintPage host = stage;
    host.dex = false;
    host.host_keys = true;
    CHECK((labels(host) == std::vector<HintLabel>{HintLabel::ChooseGame, HintLabel::ToGame}));
    CHECK(app::nav::hint_items(host)[0].button == app::nav::Button::Count);
    CHECK(app::nav::hint_items(host)[1].button == app::nav::Button::Back);
    host.modal = true; // a dialog's own bar
    CHECK((labels(host) == std::vector<HintLabel>{HintLabel::Choose, HintLabel::Back}));
    // Every label has its name for host.log; "Menu" is no longer listed anywhere.
    for (int l = 0; l < (int)HintLabel::Count; l++) CHECK(std::string(app::nav::hint_label_name((HintLabel)l)) != "?");
    for (const HintPage& p : {shelf, tabs, boards, row, saves, strip, strip_stage, host})
        for (const auto& it : app::nav::hint_items(p)) CHECK(it.label != HintLabel::Menu);
    using app::nav::HintDevice;
    CHECK(app::nav::hint_device(HintDevice::Keys, false, true, ControllerKind::XInput) == HintDevice::XInput);
    CHECK(app::nav::hint_device(HintDevice::XInput, true, false, ControllerKind::XInput) == HintDevice::Keys);
    CHECK(app::nav::hint_device(HintDevice::Keys, false, true, ControllerKind::Generic) == HintDevice::Generic);
    CHECK(app::nav::hint_device(HintDevice::Generic, false, false, ControllerKind::XInput) == HintDevice::Generic);
    CHECK(app::nav::hint_device(HintDevice::Keys, true, true, ControllerKind::XInput) == HintDevice::XInput);
}

// A game in the game runtime that is still booting holds its slot as one that runs.
inline void test_nav_booting_slot() {
    app::nav::Gate g;
    g.window_active = true;
    g.runtime_slots = {1}; // its handheld exists from its start, with its slot
    CHECK(app::nav::pad_use(g, ControllerKind::XInput, 1, app::pad_key(ControllerKind::XInput, 1)) == app::nav::Use::Game);
}

// The host UI and a game never both take a controller. Random games in the game runtime (handhelds
// or Stadium alone), each given its slot as the app gives it; which controllers RetroArch reads
// is taken from each game's own config (its joypad driver and player 1's index; with a controller
// that is not XInput connected, the runtime's order of controllers is not known, so any). The
// gate the app builds must give those to the games and every other one to the host UI.
inline void test_nav_routing_agrees() {
    using app::nav::Use;
    std::mt19937 rng(32);
    int read_by_games = 0, host = 0;
    for (int round = 0; round < 3000; round++) {
        const bool stadium = rng() % 4 == 0;
        const int games = stadium ? 1 : (int)(rng() % 5);
        std::vector<int> taken;
        app::nav::Gate g;
        g.window_active = true;
        std::vector<bool> reads_xinput(4, false);
        bool any_runtime = false;
        for (int i = 0; i < games; i++) {
            app::RetroArchSession s;
            s.dir = "C:\\x";
            s.runtime = "C:\\rt";
            s.core = stadium ? "mupen64plus_next" : "gambatte";
            s.controller_index = (int)(rng() % 4); // one controller: the same for every game that is open
            taken.push_back(s.controller_index);
            const app::Settings cfg = app::retroarch_settings(s);
            std::string driver, index = "0";
            for (const auto& [k, v] : cfg) {
                if (k == "input_joypad_driver") driver = v;
                if (k == "input_player1_joypad_index") index = v;
            }
            // Only a game that runs alone may have a button of the controller: RetroArch reads it without
            // the focus too, and input goes to one game at a time.
            bool reads = driver == "xinput", profile = false;
            for (const auto& [k, v] : cfg) profile = profile || (k == "input_autodetect_enable" && v == "true");
            reads = reads && profile;
            CHECK(reads == stadium);
            if (reads) {
                any_runtime = true;
                reads_xinput[(size_t)std::stoi(index)] = true;
            }
            g.runtime_slots.push_back(stadium ? s.controller_index : -1); // as pad_gate builds it
        }
        if (stadium)
            for (int key : app::stadium_ports(taken[0]))
                if (key >= 0) g.game_pads.push_back(key);
        g.game_has_pad = !stadium && games > 0 && rng() % 2; // the focused game has the keys
        std::vector<std::pair<ControllerKind, int>> connected;
        for (int i = 0; i < 4; i++)
            if (rng() % 3) connected.push_back({ControllerKind::XInput, i});
        for (int i = 0; i < 2; i++)
            if (rng() % 4 == 0) connected.push_back({ControllerKind::Generic, i}), g.generic_connected = true;
        for (const auto& [kind, index] : connected) {
            const bool may_read = g.game_has_pad || (any_runtime && (kind == ControllerKind::Generic || g.generic_connected ||
                                                                     (kind == ControllerKind::XInput && reads_xinput[(size_t)index])));
            const Use use = app::nav::pad_use(g, kind, index, app::pad_key(kind, index));
            CHECK(use == (may_read ? Use::Game : Use::Host));
            (may_read ? read_by_games : host)++;
        }
    }
    CHECK(read_by_games > 500 && host > 500);
}

// Which controllers may move the host UI. The game runtime reads XInput slots in the background,
// so a slot a running game holds is never the host's; a generic controller, whose order among the
// runtime's controllers is not known, is not the host's while any game runs there. An app dialog
// takes them all.
inline void test_nav_gate() {
    using app::nav::Use;
    const int x0 = app::pad_key(ControllerKind::XInput, 0), x1 = app::pad_key(ControllerKind::XInput, 1);
    const int g0 = app::pad_key(ControllerKind::Generic, 0);
    app::nav::Gate g;
    g.window_active = true;
    // No game: every controller moves the host UI.
    CHECK(app::nav::pad_use(g, ControllerKind::XInput, 0, x0) == Use::Host);
    CHECK(app::nav::pad_use(g, ControllerKind::Generic, 0, g0) == Use::Host);
    // In the background or while Settings waits for a button: none.
    g.window_active = false;
    CHECK(app::nav::pad_use(g, ControllerKind::XInput, 0, x0) == Use::Off);
    g.window_active = true;
    g.capturing = true;
    CHECK(app::nav::pad_use(g, ControllerKind::XInput, 0, x0) == Use::Off);
    g.capturing = false;
    // One game in the runtime on slot 0: controller 1 is the game's, controller 2 the host's.
    g.runtime_slots = {0};
    CHECK(app::nav::pad_use(g, ControllerKind::XInput, 0, x0) == Use::Game);
    CHECK(app::nav::pad_use(g, ControllerKind::XInput, 1, x1) == Use::Host);
    CHECK(app::nav::pad_use(g, ControllerKind::Generic, 0, g0) == Use::Game);
    // A generic controller plugged in may shift the runtime's order: no controller is the host's.
    g.generic_connected = true;
    CHECK(app::nav::pad_use(g, ControllerKind::XInput, 1, x1) == Use::Game);
    g.generic_connected = false;
    // Two games on slots 0 and 1.
    g.runtime_slots = {0, 1};
    CHECK(app::nav::pad_use(g, ControllerKind::XInput, 1, x1) == Use::Game);
    CHECK(app::nav::pad_use(g, ControllerKind::XInput, 2, app::pad_key(ControllerKind::XInput, 2)) == Use::Host);
    // Stadium on slot 0: only port 1's controller is the game's; the others move the host UI.
    g.runtime_slots = {0};
    for (int key : app::stadium_ports(0))
        if (key >= 0) g.game_pads.push_back(key);
    CHECK(app::nav::pad_use(g, ControllerKind::XInput, 0, x0) == Use::Game);
    CHECK(app::nav::pad_use(g, ControllerKind::XInput, 1, x1) == Use::Host);
    CHECK(app::nav::pad_use(g, ControllerKind::XInput, 2, app::pad_key(ControllerKind::XInput, 2)) == Use::Host);
    g.game_pads.clear();
    // Games on a shared stage: the controller is the focused game's while it has the keys, else the host's.
    g.runtime_slots = {-1, -1};
    g.game_has_pad = true;
    CHECK(app::nav::pad_use(g, ControllerKind::XInput, 0, x0) == Use::Game);
    CHECK(app::nav::pad_use(g, ControllerKind::Generic, 0, g0) == Use::Game);
    g.game_has_pad = false;
    CHECK(app::nav::pad_use(g, ControllerKind::XInput, 0, x0) == Use::Host);
    CHECK(app::nav::pad_use(g, ControllerKind::Generic, 0, g0) == Use::Host);
    // A controller on a port of Stadium's console, and a controller driving a handheld menu.
    g.runtime_slots.clear();
    g.game_pads = {x1};
    CHECK(app::nav::pad_use(g, ControllerKind::XInput, 1, x1) == Use::Game);
    CHECK(app::nav::pad_use(g, ControllerKind::XInput, 0, x0) == Use::Host);
    g.game_pads.clear();
    g.menu_pad = x0;
    CHECK(app::nav::pad_use(g, ControllerKind::XInput, 0, x0) == Use::Game);
    // An app dialog open over the games: every controller answers it, the games' own included
    // (the runtime still reads its slot, so the game sees the press too); not in the background.
    g.runtime_slots = {0};
    g.game_pads = {x1};
    g.generic_connected = true;
    g.dialog = true;
    CHECK(app::nav::pad_use(g, ControllerKind::XInput, 0, x0) == Use::Host);
    CHECK(app::nav::pad_use(g, ControllerKind::XInput, 1, x1) == Use::Host);
    CHECK(app::nav::pad_use(g, ControllerKind::Generic, 0, g0) == Use::Host);
    g.window_active = false;
    CHECK(app::nav::pad_use(g, ControllerKind::XInput, 0, x0) == Use::Off);
    g.window_active = true;
    g.capturing = true;
    CHECK(app::nav::pad_use(g, ControllerKind::XInput, 0, x0) == Use::Off);
    g.capturing = false;
    // A button the game had held when the dialog opened does nothing in it until let go.
    app::nav::PadState p;
    const uint32_t b = app::nav::bit(app::nav::Button::Back);
    CHECK(app::nav::presses(p, 0, false, 0.0) == 0);
    CHECK(app::nav::presses(p, b, false, 0.1) == 0);
    CHECK(app::nav::presses(p, b, true, 0.2) == 0);
    CHECK(app::nav::presses(p, 0, true, 0.3) == 0);
    CHECK(app::nav::presses(p, b, true, 0.4) == b);
}

inline void test_tab_stops() {
    using app::nav::kTabStopMark;
    using app::nav::kTabStopProfile;
    using app::nav::tab_stop;
    // Without the mark: the tabs, the profile badge, then the dock.
    CHECK(tab_stop(0, 1, false) == 1 && tab_stop(2, 1, false) == kTabStopProfile && tab_stop(kTabStopProfile, 1, false) == 3);
    CHECK(tab_stop(3, 1, false) == 3 && tab_stop(0, -1, false) == 0);
    CHECK(tab_stop(3, -1, false) == kTabStopProfile && tab_stop(kTabStopProfile, -1, false) == 2);
    // With it: right of Settings, then the profile, then the dock.
    CHECK(tab_stop(2, 1, true) == kTabStopMark && tab_stop(kTabStopMark, 1, true) == kTabStopProfile);
    CHECK(tab_stop(kTabStopProfile, -1, true) == kTabStopMark && tab_stop(kTabStopMark, -1, true) == 2);
    // The mark gone while focused: Left goes to Settings, Right to the profile.
    CHECK(tab_stop(kTabStopMark, -1, false) == 2 && tab_stop(kTabStopMark, 1, false) == kTabStopProfile);
    // The Game Boy Advance's restart button on the stage: the last stop while it shows.
    using app::nav::kTabStopGba;
    CHECK(tab_stop(3, 1, false, true, true) == kTabStopGba && tab_stop(kTabStopGba, 1, false, true, true) == kTabStopGba);
    CHECK(tab_stop(kTabStopGba, -1, false, true, true) == 3 && tab_stop(kTabStopProfile, 1, true, false, true) == kTabStopGba);
    CHECK(tab_stop(kTabStopGba, -1, true, false, true) == kTabStopProfile && tab_stop(3, 1, false, true, false) == 3);
    // It went while focused: the last stop left, either way.
    CHECK(tab_stop(kTabStopGba, -1, false, true, false) == 3 && tab_stop(kTabStopGba, 1, false, false, false) == kTabStopProfile);
}

// Ctrl+Tab and Ctrl+Shift+Tab go round the running games.
inline void test_next_game() {
    using app::nav::next_game;
    CHECK(next_game({true, true, true}, 0, 1) == 1);
    CHECK(next_game({true, true, true}, 2, 1) == 0);
    CHECK(next_game({true, true, true}, 0, -1) == 2);
    CHECK(next_game({true, false, true}, 0, 1) == 2); // one powering off is skipped
    CHECK(next_game({true}, 0, 1) == -1);              // no other game
    CHECK(next_game({}, -1, 1) == -1);
    CHECK(next_game({true, true}, -1, 1) == 0);
    CHECK(next_game({true, true}, -1, -1) == 1);
    CHECK(next_game({false, true}, 1, 1) == -1);
}

// A key pressed over the app's window (Enter answering a dialog) stays the app's until released: a
// game window that comes to the front meanwhile gets none of its repeats; its release passes.
inline void test_host_held_keys() {
    using namespace app;
    HostHeldKeys held;
    // Enter answers a dialog over the app; the game comes to the front while it is held.
    CHECK(!take_host_held_key(vk::Enter, true, false, true, false, held) && held.has(vk::Enter));
    CHECK(take_host_held_key(vk::Enter, true, true, false, true, held));  // a repeat: kept from the game
    CHECK(take_host_held_key(vk::Enter, true, true, false, true, held));
    CHECK(!take_host_held_key(vk::Enter, false, true, false, true, held) && !held.has(vk::Enter)); // released: passes
    // The next press over the game is the game's.
    CHECK(!take_host_held_key(vk::Enter, true, false, false, true, held) && !held.has(vk::Enter));
    CHECK(!take_host_held_key(vk::Enter, false, true, false, true, held));
    // Repeats over the app's own window are the app's: never taken there.
    CHECK(!take_host_held_key('X', true, false, true, false, held) && !take_host_held_key('X', true, true, true, false, held) && held.has('X'));
    // A release the hook missed: Windows has the key up, so its next press over the game is a new one.
    CHECK(!take_host_held_key('X', true, false, false, true, held) && !held.has('X'));
    CHECK(!take_host_held_key('X', false, true, false, true, held));
    // A release the hook saw but another part of it swallowed (Alt+Enter, Ctrl+Tab): Windows still
    // has the key down, yet the next press is a new one, and the game's.
    CHECK(!take_host_held_key('Q', true, false, true, false, held) && held.has('Q'));
    CHECK(!take_host_held_key('Q', false, true, true, false, held) && !held.has('Q'));
    CHECK(!take_host_held_key('Q', true, true, false, true, held) && !held.has('Q'));
    CHECK(!take_host_held_key('Q', true, true, false, true, held)); // its own repeats: the game's too
    CHECK(!take_host_held_key('Q', false, true, false, true, held));
    // Shift, Ctrl, Alt and Win are left alone.
    for (int m : {0x10, 0x11, 0x12, 0x5B, 0xA0, 0xA3}) {
        CHECK(!take_host_held_key(m, true, false, true, false, held) && !held.has(m));
        CHECK(!take_host_held_key(m, true, true, false, true, held));
    }
    // Held from the game into the app's window (a dialog opened over it): not the app's press.
    CHECK(!take_host_held_key(vk::Down, true, false, false, true, held));
    CHECK(!take_host_held_key(vk::Down, true, true, true, false, held) && !held.has(vk::Down));
    CHECK(!take_host_held_key(vk::Down, false, true, true, false, held));
    // Pressed with no window of ours in front (another program): nothing is kept.
    CHECK(!take_host_held_key(vk::Space, true, false, false, false, held) && !held.has(vk::Space));
    CHECK(!take_host_held_key(vk::Space, true, true, false, true, held));
    // Cleared (the hook starts, or no game window is left): nothing is held any more.
    CHECK(!take_host_held_key('Z', true, false, true, false, held) && held.has('Z'));
    held.clear();
    CHECK(!held.has('Z') && !take_host_held_key('Z', true, true, false, true, held));
}

// Who has the keys: the page, the focused game, a menu opened with a controller, the controllers.
// Each thing of the app that uses the keys takes them from the game on its own.
inline void test_key_scene() {
    using namespace app;
    KeyScene stage; // a live game on the stage, nothing open
    stage.library = stage.content = stage.focus_live = true;
    CHECK(page_has_keys(stage) && game_has_keyboard(stage) && keyboard_to_focus(stage) && pads_to_games(stage));
    auto with = [&](auto change) {
        KeyScene s = stage;
        change(s);
        return s;
    };
    // The page loses the keys to a dialog, the Pokédex, or the achievements panel with the keys or over the page.
    for (const KeyScene& s : {with([](KeyScene& k) { k.dialog = true; }), with([](KeyScene& k) { k.dex_open = true; }),
                              with([](KeyScene& k) { k.bc_open = k.bc_keys = true; }),
                              with([](KeyScene& k) { k.bc_open = k.bc_overlay = true; })})
        CHECK(!page_has_keys(s) && !game_has_keyboard(s) && !keyboard_to_focus(s) && !pads_to_games(s));
    // The panel open beside the games, without the keys, leaves them to the game.
    CHECK(page_has_keys(with([](KeyScene& k) { k.bc_open = true; })));
    CHECK(game_has_keyboard(with([](KeyScene& k) { k.bc_open = true; })));
    // The keys or the overlay alone, with the panel closed, change nothing.
    CHECK(page_has_keys(with([](KeyScene& k) { k.bc_keys = k.bc_overlay = true; })));
    // The game: not while it is not live, off the Library, with the keys on the tabs, or under a slider or a menu.
    for (const KeyScene& s : {with([](KeyScene& k) { k.focus_live = false; }), with([](KeyScene& k) { k.library = false; }),
                              with([](KeyScene& k) { k.content = false; }), with([](KeyScene& k) { k.volume_open = true; }),
                              with([](KeyScene& k) { k.menu_open = true; }), with([](KeyScene& k) { k.cart_menu = true; }),
                              with([](KeyScene& k) { k.cable_menu = true; })})
        CHECK(page_has_keys(s) && !game_has_keyboard(s));
    // A menu opened with a controller still sends the keyboard to the focused handheld; one opened by
    // mouse or keyboard does not. Only on the stage with the keys on it.
    CHECK(!keyboard_to_focus(with([](KeyScene& k) { k.menu_open = true; })));
    CHECK(keyboard_to_focus(with([](KeyScene& k) { k.menu_open = k.menu_by_pad = true; })));
    CHECK(!keyboard_to_focus(with([](KeyScene& k) { k.menu_by_pad = true, k.menu_open = false, k.cart_menu = true; })));
    CHECK(!keyboard_to_focus(with([](KeyScene& k) { k.menu_open = k.menu_by_pad = true, k.library = false; })));
    CHECK(!keyboard_to_focus(with([](KeyScene& k) { k.menu_open = k.menu_by_pad = true, k.content = false; })));
    CHECK(!keyboard_to_focus(with([](KeyScene& k) { k.menu_open = k.menu_by_pad = true, k.dex_open = true; })));
    // Controllers play on the Library while the page has the keys, wherever the keyboard is and
    // whatever menu is open; not on another tab.
    CHECK(pads_to_games(with([](KeyScene& k) { k.content = false, k.menu_open = true, k.focus_live = false; })));
    CHECK(!pads_to_games(with([](KeyScene& k) { k.library = false; })));
}

// The keyboard hook's rules in their order (app::hook_key).
inline void test_hook_key() {
    using namespace app;
    auto ev = [](int code, bool down) {
        HookKeyEvent e;
        e.vk = code;
        e.down = down;
        e.any_game_window = true;
        e.game_in_front = true;
        return e;
    };
    auto over_app = [&](int code, bool down) {
        HookKeyEvent e = ev(code, down);
        e.game_in_front = false;
        e.host_in_front = true;
        return e;
    };
    {
        // A key pressed over the app, then held into a game window: its repeats are taken, its release goes on.
        HookKeyState s;
        CHECK(!hook_key(over_app('X', true), s).take && s.host_held.has('X'));
        HookKeyEvent rep = ev('X', true);
        rep.os_down = true;
        CHECK(hook_key(rep, s).take);
        CHECK(!hook_key(ev('X', false), s).take && !s.host_held.has('X'));
        // Injected keys (the host's own) skip it: never kept, and a held key's injected repeat goes on.
        HookKeyEvent inj = over_app('Y', true);
        inj.injected = true;
        CHECK(!hook_key(inj, s).take && !s.host_held.has('Y'));
        CHECK(!hook_key(over_app('Y', true), s).take && s.host_held.has('Y'));
        HookKeyEvent inj_rep = ev('Y', true);
        inj_rep.os_down = true;
        inj_rep.injected = true;
        CHECK(!hook_key(inj_rep, s).take && s.host_held.has('Y'));
        // With no game window nothing stays held from the app.
        HookKeyEvent none = over_app('Q', true);
        none.any_game_window = false;
        CHECK(!hook_key(none, s).take && !s.host_held.has('Y'));
        // ...but the event itself still counts once cleared: a key pressed over the app with no game
        // window is the app's, and stays so when a game window comes up while it is held.
        CHECK(s.host_held.has('Q'));
        HookKeyEvent q_rep = ev('Q', true);
        q_rep.os_down = true;
        CHECK(hook_key(q_rep, s).take);
        CHECK(!hook_key(ev('Q', false), s).take && !s.host_held.has('Q'));
    }
    {
        // A GameCube game: a key of the Game Boy Advance's pad pressed with the TV in front is taken
        // and counted as a pad's key; a menu key with the Game Boy Advance in front as a menu key.
        HookKeyState s;
        HookKeyEvent e = ev('K', true);
        e.gc_running = true;
        e.gc_code = dinput_key('K');
        e.gc_front = GcFront::Tv;
        set_key_bit(e.gc_gba_keys, e.gc_code);
        HookKeyResult r = hook_key(e, s);
        CHECK(r.take && r.gc == HookGcTake::Pad);
        // The key-held rule saw it first all the same: it knows the key is down.
        CHECK((s.host_held.down[(size_t)'K' / 64] >> ('K' % 64)) & 1);
        e.down = false;
        r = hook_key(e, s);
        CHECK(!r.take && r.gc == HookGcTake::None); // releases go on
        HookKeyEvent menu = ev(0, true);
        menu.gc_running = true;
        menu.gc_code = kDikApps;
        menu.gc_front = GcFront::Gba;
        r = hook_key(menu, s);
        CHECK(r.take && r.gc == HookGcTake::Menu);
        menu.down = false;
        r = hook_key(menu, s);
        CHECK(r.take && r.gc == HookGcTake::None); // taken, not counted again
        // Not without a GameCube game, nor for injected keys (the host's own reset key).
        HookKeyEvent off = ev('K', true);
        off.gc_code = e.gc_code;
        off.gc_front = GcFront::Tv;
        off.gc_gba_keys = e.gc_gba_keys;
        CHECK(!hook_key(off, s).take);
        HookKeyEvent inj = off;
        inj.gc_running = true;
        inj.injected = true;
        CHECK(!hook_key(inj, s).take);
        // A key held from the app goes through the key-held rule, before the GameCube one: its repeat
        // is taken there, not counted as a pad's key.
        HookKeyState t;
        HookKeyEvent app_press = e;
        app_press.down = true;
        app_press.game_in_front = false;
        app_press.host_in_front = true;
        app_press.gc_front = GcFront::None;
        CHECK(!hook_key(app_press, t).take && t.host_held.has('K'));
        HookKeyEvent rep = e;
        rep.down = true;
        rep.os_down = true;
        r = hook_key(rep, t);
        CHECK(r.take && r.gc == HookGcTake::None);
    }
    {
        // F1-F4, Esc and the shortcuts over a game window: taken, their bit handed over.
        HookKeyState s;
        HookKeyResult r = hook_key(ev(vk::Escape, true), s);
        CHECK(r.take && r.pressed == (1u << kHostKeyEsc) && !r.close);
        CHECK(hook_key(ev(vk::Escape, false), s).take && s.held == 0);
        HookKeyEvent f2 = ev(vk::F2, true);
        r = hook_key(f2, s);
        CHECK(r.take && r.pressed == (1u << 1));
        // A key the host does not watch goes on.
        r = hook_key(ev('X', true), s);
        CHECK(!r.take && r.pressed == 0);
        // Alt+F4 closes the app.
        HookKeyEvent close = ev(vk::F4, true);
        close.alt = true;
        r = hook_key(close, s);
        CHECK(r.take && r.close);
        // With no game window every key goes on and nothing stays held for a later one.
        CHECK(s.held != 0);
        HookKeyEvent none = ev(vk::Escape, true);
        none.any_game_window = false;
        none.game_in_front = false;
        r = hook_key(none, s);
        CHECK(!r.take && r.pressed == 0 && s.held == 0);
    }
}

// The Pokédex closed by a key over the app (Enter on its card, Backspace) over a game that had the
// keys: the game gets the keyboard back, but that key stays hidden from it (no repeats, its button
// unlit) until released; its next press is the game's.
inline void test_dex_close_keys() {
    using namespace app;
    KeyScene s;
    s.library = s.content = s.focus_live = true;
    s.dex_open = true;
    CHECK(!game_has_keyboard(s) && !keyboard_to_focus(s));
    HookKeyState st;
    HookKeyEvent press;
    press.vk = vk::Backspace;
    press.down = true;
    press.any_game_window = true;
    press.host_in_front = true; // the Pokédex is drawn in the app's window
    CHECK(!hook_key(press, st).take); // the app reads it: the Pokédex closes
    s.dex_open = false;
    CHECK(game_has_keyboard(s) && keyboard_to_focus(s)); // the keys go back to the game
    HookKeyEvent rep = press;
    rep.host_in_front = false;
    rep.game_in_front = true; // its window back in front, the key still down
    rep.os_down = true;
    CHECK(hook_key(rep, st).take && hook_key(rep, st).take);
    CHECK(!game_sees_key(vk::Backspace, true, st.host_held));
    CHECK(game_sees_key(vk::Enter, true, st.host_held) && !game_sees_key(vk::Enter, false, st.host_held));
    HookKeyEvent up = rep;
    up.down = false;
    CHECK(!hook_key(up, st).take);
    CHECK(!game_sees_key(vk::Backspace, false, st.host_held));
    HookKeyEvent again = rep;
    again.os_down = false;
    CHECK(!hook_key(again, st).take && game_sees_key(vk::Backspace, true, st.host_held));
}

// Ctrl+Tab, Ctrl+Shift+Tab, F11, Alt+Enter and Ctrl+M are taken from a game window in front
// (with their release); plain Tab, Enter and M reach the game.
inline void test_host_shortcuts() {
    using namespace app;
    CHECK(host_watches_key(vk::Tab) && host_watches_key(vk::F11) && host_watches_key(vk::Enter) && host_watches_key(vk::M));
    CHECK(host_watches_key(vk::F1) && !host_watches_key('X'));
    unsigned held = 0, pressed = 0;
    auto ev = [](int code, bool down, bool ctrl = false, bool alt = false, bool shift = false) {
        HostKeyEvent e;
        e.vk = code;
        e.down = down;
        e.ctrl = ctrl;
        e.alt = alt;
        e.shift = shift;
        e.game_in_front = true;
        return e;
    };
    CHECK(route_host_key(ev(vk::Tab, true), held, pressed) == HostKeyRoute::Pass);
    CHECK(route_host_key(ev(vk::Enter, true), held, pressed) == HostKeyRoute::Pass);
    CHECK(route_host_key(ev(vk::M, true), held, pressed) == HostKeyRoute::Pass);
    CHECK(pressed == 0 && held == 0);
    CHECK(route_host_key(ev(vk::Tab, true, true), held, pressed) == HostKeyRoute::Take);
    CHECK(pressed == (1u << kHostKeyNextGame));
    CHECK(route_host_key(ev(vk::Tab, false), held, pressed) == HostKeyRoute::Take); // its release, Ctrl let go first
    CHECK(held == 0);
    pressed = 0;
    CHECK(route_host_key(ev(vk::Tab, true, true, false, true), held, pressed) == HostKeyRoute::Take);
    CHECK(pressed == (1u << kHostKeyPrevGame));
    route_host_key(ev(vk::Tab, false), held, pressed);
    pressed = 0;
    CHECK(route_host_key(ev(vk::Enter, true, false, true), held, pressed) == HostKeyRoute::Take);
    CHECK(route_host_key(ev(vk::F11, true), held, pressed) == HostKeyRoute::Take);
    CHECK(pressed == (1u << kHostKeyFullscreen));
    route_host_key(ev(vk::Enter, false), held, pressed);
    route_host_key(ev(vk::F11, false), held, pressed);
    CHECK(held == 0);
    pressed = 0;
    CHECK(route_host_key(ev(vk::M, true, true), held, pressed) == HostKeyRoute::Take);
    CHECK(pressed == (1u << kHostKeyMute));
    route_host_key(ev(vk::M, false), held, pressed);
    // Over the app's own window the shortcuts pass: the app reads them itself.
    HostKeyEvent own = ev(vk::Tab, true, true);
    own.game_in_front = false;
    own.host_in_front = true;
    pressed = 0;
    CHECK(route_host_key(own, held, pressed) == HostKeyRoute::Pass && pressed == 0);
    // Ctrl+Alt+Enter, Win+M and Ctrl+F11 are not the host's.
    CHECK(route_host_key(ev(vk::Enter, true, true, true), held, pressed) == HostKeyRoute::Pass);
    CHECK(route_host_key(ev(vk::F11, true, true), held, pressed) == HostKeyRoute::Pass);
    HostKeyEvent win = ev(vk::M, true, true);
    win.win = true;
    CHECK(route_host_key(win, held, pressed) == HostKeyRoute::Pass);
    CHECK(pressed == 0 && held == 0);
    // Shift+F11 is no shortcut on either path.
    CHECK(route_host_key(ev(vk::F11, true, false, false, true), held, pressed) == HostKeyRoute::Pass);
    CHECK(host_shortcut(vk::F11, KeyMods{false, false, true, false}) == -1);
    CHECK(host_shortcut(vk::F11, KeyMods{}) == kHostKeyFullscreen);
    // A missed release: Ctrl+Tab taken, its key-up never seen. A repeat of Ctrl+Tab is still taken
    // (no second press), but the next plain Tab is the game's, and nothing stays held.
    pressed = 0;
    CHECK(route_host_key(ev(vk::Tab, true, true), held, pressed) == HostKeyRoute::Take && held != 0);
    pressed = 0;
    CHECK(route_host_key(ev(vk::Tab, true, true), held, pressed) == HostKeyRoute::Take && pressed == 0);
    CHECK(route_host_key(ev(vk::Tab, true), held, pressed) == HostKeyRoute::Pass && held == 0);
    CHECK(route_host_key(ev(vk::Enter, true, false, true), held, pressed) == HostKeyRoute::Take);
    CHECK(route_host_key(ev(vk::Enter, true), held, pressed) == HostKeyRoute::Pass && held == 0);
    // With no game window, nothing is taken or held.
    HostKeyEvent none = ev(vk::Tab, true, true);
    none.game_in_front = false;
    pressed = 0;
    CHECK(route_host_key(none, held, pressed) == HostKeyRoute::Pass && pressed == 0 && held == 0);
    // Ctrl+F: fast-forward, taken from a game window in front with its release; F alone is the game's.
    CHECK(host_watches_key(vk::F));
    CHECK(host_shortcut(vk::F, KeyMods{true, false, false, false}) == kHostKeyFastForward);
    CHECK(host_shortcut(vk::F, KeyMods{}) == -1 && host_shortcut(vk::F, KeyMods{true, true, false, false}) == -1);
    CHECK(host_shortcut(vk::F, KeyMods{true, false, true, false}) == -1);
    CHECK(route_host_key(ev(vk::F, true), held, pressed) == HostKeyRoute::Pass && pressed == 0);
    CHECK(route_host_key(ev(vk::F, true, true), held, pressed) == HostKeyRoute::Take);
    CHECK(pressed == (1u << kHostKeyFastForward));
    pressed = 0;
    CHECK(route_host_key(ev(vk::F, true, true), held, pressed) == HostKeyRoute::Take && pressed == 0); // a repeat
    CHECK(route_host_key(ev(vk::F, false), held, pressed) == HostKeyRoute::Take && held == 0);
    // Over the app's own window it passes: the app reads it itself.
    HostKeyEvent own_f = ev(vk::F, true, true);
    own_f.game_in_front = false;
    own_f.host_in_front = true;
    CHECK(route_host_key(own_f, held, pressed) == HostKeyRoute::Pass && pressed == 0);
    // Its pressed bit is apart from every other shortcut's.
    for (int b : {kHostKeyEsc, kHostKeyNextGame, kHostKeyPrevGame, kHostKeyFullscreen, kHostKeyMute, kHostKeyAchievements})
        CHECK(b != kHostKeyFastForward);
}

// Enter, Space and Tab with Ctrl, Alt or Win are not themselves in the host UI: Alt+Enter (full
// screen) never also confirms, Ctrl+Tab (next game) never also moves the focus. Every shortcut on
// those keys is no plain press; F1-F4, Esc and F11 cannot be bound to a Game Boy button.
inline void test_plain_keys() {
    using namespace app;
    for (int code : {vk::Enter, vk::Tab, vk::Space, vk::M, vk::F11})
        for (int m = 0; m < 16; m++) {
            const KeyMods mods{(m & 1) != 0, (m & 2) != 0, (m & 4) != 0, (m & 8) != 0};
            if (code != vk::M && code != vk::F11 && host_shortcut(code, mods) >= 0) CHECK(!plain_key(code, mods));
        }
    CHECK(!plain_key(vk::Enter, KeyMods{false, true, false, false}));
    CHECK(!plain_key(vk::Enter, KeyMods{true, false, false, false}));
    CHECK(plain_key(vk::Enter, KeyMods{}) && plain_key(vk::Enter, KeyMods{false, false, true, false}));
    CHECK(plain_key(vk::Tab, KeyMods{false, false, true, false})); // Shift+Tab moves back
    CHECK(!plain_key(vk::Tab, KeyMods{true, false, false, false}));
    CHECK(is_reserved_key(vk::F11) && is_reserved_key(vk::F1) && is_reserved_key(vk::Escape) && !is_reserved_key(vk::Tab));
    Bindings b = default_bindings();
    CHECK(try_bind_key(b, GbButton::Select, vk::F11) == BindResult::Reserved);
    b.key[(int)GbButton::Select] = vk::F11; // from an older config
    sanitize(b);
    CHECK(b.key[(int)GbButton::Select] == kNoBinding);
}

// How often the tip beside a handheld has shown is kept: 2 stays 2, more than 3 is 3.
inline void test_shell_tips_config() {
    const fs::path d = fresh_dir("cfg-tips");
    std::string err;
    app::Config c;
    c.profile_name = "Tester";
    c.shell_tips = 2;
    CHECK(app::save_config(d / "config.json", c, &err));
    app::Config back;
    CHECK(app::load_config(d / "config.json", &back, &err) && back.shell_tips == 2);
    c.shell_tips = 99;
    CHECK(app::save_config(d / "config.json", c, &err));
    CHECK(app::load_config(d / "config.json", &back, &err) && back.shell_tips == 3);
    c.shell_tips = -4;
    CHECK(app::save_config(d / "config.json", c, &err));
    CHECK(app::load_config(d / "config.json", &back, &err) && back.shell_tips == 0);
}

// A tip shows after 500 ms of hover, or at once on focus; it goes when its control does, and it is
// never placed over a game screen (no room: no tip).
inline void test_tooltips() {
    using pv::ui::ix::Box;
    pv::ui::ix::TooltipClock c;
    CHECK(!c.step(7, false, 0.0));
    CHECK(!c.step(7, false, 0.3));
    CHECK(c.step(7, false, 0.2));
    CHECK(!c.step(8, false, 0.6)); // another control starts again
    CHECK(c.step(8, false, 0.5));
    CHECK(!c.step(0, false, 1.0));
    CHECK(c.step(9, true, 0.0)); // focus: at once
    CHECK(!c.step(4, false, 0.0, 0.6) && !c.step(4, false, 0.5, 0.6) && c.step(4, false, 0.1, 0.6)); // the handheld tip waits 600 ms
    // Placement: above, else below, beside; inside the window; clear of the screens.
    const Box anchor{100, 100, 40, 40};
    auto p = pv::ui::ix::place_tooltip(anchor, 120, 30, 8, 1280, 720, {});
    CHECK(p.ok && p.at.y + p.at.h <= anchor.y && p.at.x >= 0);
    const Box screen_above{0, 0, 400, 95};
    p = pv::ui::ix::place_tooltip(anchor, 120, 30, 8, 1280, 720, {screen_above});
    CHECK(p.ok && p.at.y >= anchor.y + anchor.h && !p.at.intersects(screen_above));
    const Box edge{0, 0, 20, 20};
    p = pv::ui::ix::place_tooltip(edge, 120, 30, 8, 1280, 720, {});
    CHECK(p.ok && p.at.x >= 0 && p.at.y >= 0); // clamped into the window
    CHECK(!p.at.intersects(edge) && p.at.y >= edge.y + edge.h); // not pushed back over its control: below it
    const Box tall{600, 0, 40, 720}; // no room above or below: beside it
    p = pv::ui::ix::place_tooltip(tall, 120, 30, 8, 1280, 720, {});
    CHECK(p.ok && !p.at.intersects(tall) && p.at.x >= tall.x + tall.w);
    const Box everywhere{0, 0, 1280, 720};
    p = pv::ui::ix::place_tooltip(anchor, 120, 30, 8, 1280, 720, {everywhere});
    CHECK(!p.ok);
}

// Undo of "Put in cartridge" (swap back, only while the cartridge holds what was put in and the
// save before is still there) and of a deletion (the save returns under its own id with exactly
// the bytes the deletion kept, in no cartridge; one without data comes back without data).
inline void test_undo_saves() {
    app::DataPaths paths{fresh_dir("lib-undo")};
    app::SaveLibrary lib(paths);
    std::string err, b;
    lib.load(&err);
    lib.set_installed({fake_game("pokered")});
    const std::vector<uint8_t> a_bytes = make_sram(kRed, 0, 3, 0, 0);
    write_bytes(lib.canonical_path("pokered"), a_bytes);
    CHECK(lib.create_save("pokered", &b, &err) == app::SaveEdit::Ok); // b in the cartridge
    // Swap and its Undo.
    const std::string previous = lib.cartridge_save("pokered");
    CHECK(previous == b);
    CHECK(lib.swap("pokered", "pokered") == app::SaveEdit::Ok);
    CHECK(lib.swap_undoable("pokered", "pokered", previous));
    CHECK(!lib.swap_undoable("pokered", b, previous)); // the toast named another save
    CHECK(lib.swap("pokered", previous) == app::SaveEdit::Ok && lib.cartridge_save("pokered") == b);
    CHECK(!lib.swap_undoable("pokered", "pokered", previous)); // the cartridge changed since
    // Undo while the save is in use: refused, nothing changes.
    CHECK(lib.swap("pokered", "pokered") == app::SaveEdit::Ok);
    CHECK(lib.acquire("pokered", "pokered-1", paths.sessions() / "w.sav"));
    CHECK(lib.swap("pokered", b) == app::SaveEdit::Locked && lib.cartridge_save("pokered") == "pokered");
    lib.release("pokered");
    // The save before was deleted since: no Undo.
    CHECK(lib.delete_save(b, &err) == app::SaveEdit::Ok);
    CHECK(!lib.swap_undoable("pokered", "pokered", b));
    CHECK(lib.undelete(b, {}, &err) == app::SaveEdit::Ok);
    CHECK(lib.swap("pokered", b) == app::SaveEdit::Ok);
    // Delete and its Undo: older backups with other bytes stay where they are; the bytes it had come back.
    const std::vector<uint8_t> old1 = make_sram(kRed, 1, 1, 0, 0), old2 = make_sram(kRed, 2, 2, 0, 0);
    write_bytes(lib.canonical_path("pokered"), old1);
    CHECK(lib.backup_before_session("pokered", &err));
    write_bytes(lib.canonical_path("pokered"), old2);
    CHECK(lib.backup_before_session("pokered", &err));
    write_bytes(lib.canonical_path("pokered"), a_bytes);
    CHECK(lib.undelete("pokered", {}, &err) == app::SaveEdit::NoSuchSave); // not deleted
    fs::path kept;
    CHECK(lib.delete_save("pokered", &err, &kept) == app::SaveEdit::Ok);
    CHECK(!kept.empty() && platform::read_bytes(kept) == a_bytes);
    CHECK(!fs::exists(lib.canonical_path("pokered")));
    CHECK(lib.list_backups("pokered").size() == 3);
    CHECK(lib.undelete("pokered", kept, &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path("pokered")) == a_bytes);
    const auto rec = lib.record("pokered");
    CHECK(rec && !rec->deleted && rec->deleted_at.empty());
    CHECK(lib.deleted_saves("pokered").empty() && lib.saves_for_game("pokered").size() == 2);
    CHECK(lib.cartridge_save("pokered") == b);
    {
        app::SaveLibrary again(paths); // stored
        again.load(&err);
        CHECK(again.record("pokered") && !again.record("pokered")->deleted);
    }
    // Its bytes equal its newest backup already: that backup is the one named, and it comes back.
    CHECK(lib.backup_before_session("pokered", &err));
    CHECK(lib.delete_save("pokered", &err, &kept) == app::SaveEdit::Ok && platform::read_bytes(kept) == a_bytes);
    CHECK(lib.undelete("pokered", kept, &err) == app::SaveEdit::Ok && platform::read_bytes(lib.canonical_path("pokered")) == a_bytes);
    // A backup that is gone: refused, the save stays deleted and no file appears.
    CHECK(lib.delete_save("pokered", &err, &kept) == app::SaveEdit::Ok);
    CHECK(lib.undelete("pokered", paths.root / "no-such.sav", &err) == app::SaveEdit::Unreadable);
    CHECK(lib.record("pokered")->deleted && !fs::exists(lib.canonical_path("pokered")));
    CHECK(lib.undelete("pokered", kept, &err) == app::SaveEdit::Ok);
    // An empty save comes back empty.
    std::string e;
    CHECK(lib.create_save("pokered", &e, &err) == app::SaveEdit::Ok);
    CHECK(lib.swap("pokered", b) == app::SaveEdit::Ok);
    CHECK(lib.delete_save(e, &err, &kept) == app::SaveEdit::Ok && kept.empty());
    CHECK(lib.undelete(e, kept, &err) == app::SaveEdit::Ok);
    CHECK(!lib.has_save_data(e) && lib.record(e) && !lib.record(e)->deleted);
}

// A top-row cart dragged down: on the empty stage it starts alone, on a running handheld it
// starts joined to it, elsewhere (or at the cap, or when it cannot be joined) it flies back.
inline void test_cart_drop() {
    using app::CartDrop;
    CHECK(app::cart_drop(true, -1, true, false) == CartDrop::StartAlone);
    CHECK(app::cart_drop(true, 0, true, true) == CartDrop::StartConnected);
    CHECK(app::cart_drop(true, 1, true, false) == CartDrop::FlyBack);
    CHECK(app::cart_drop(false, -1, true, true) == CartDrop::FlyBack);
    CHECK(app::cart_drop(true, -1, false, false) == CartDrop::FlyBack); // the cap
    CHECK(app::cart_drop(true, 0, false, true) == CartDrop::FlyBack);
}

} // namespace nav_tests
