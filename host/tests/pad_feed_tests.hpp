// The controller in the games: one at a time (PadFeed.hpp).
#pragma once

#include <algorithm>
#include <sstream>

#include "app/ControlLabels.hpp"
#include "app/DolphinSession.hpp"
#include "app/PadFeed.hpp"

inline void test_pad_feed() {
    using namespace app;
    using namespace app::feed;
    for (const char* c : {"gambatte", "mgba", "gpsp", "pokemini"}) CHECK(core_is_fed(c));
    for (const char* c : {"mupen64plus_next", "melondsds", "dolphin", ""}) CHECK(!core_is_fed(c));

    const Bindings b = default_bindings();
    const auto bit = [](GbButton x) { return gb_button_bit(x); };
    const auto xin = [&](std::vector<int> held, double x = 0, double y = 0) { return buttons(b, ControllerKind::XInput, held, x, y); };
    CHECK(xin({xi::B}) == bit(GbButton::A) && xin({xi::A}) == bit(GbButton::B));
    CHECK(xin({xi::Start, xi::Back}) == (bit(GbButton::Start) | bit(GbButton::Select)));
    CHECK(xin({}, 0.9, 0) == bit(GbButton::Right) && xin({}, 0, -0.9) == bit(GbButton::Up) && xin({}, 0.2, 0.2) == 0);
    CHECK(xin({xi::LShoulder}) == kL && xin({xi::RShoulder}) == kR && xin({xi::X}) == kTurboA && xin({xi::Y}) == kTurboB);
    CHECK(xin({xi::LThumb, xi::RThumb}) == 0); // the app's own
    // A shoulder the player gave to a Game Boy button is that button only; the D-pad still moves.
    Bindings mine = b;
    mine.xinput[(int)GbButton::A] = xi::LShoulder;
    mine.xinput[(int)GbButton::Up] = xi::Y;
    CHECK(buttons(mine, ControllerKind::XInput, {xi::LShoulder}, 0, 0) == bit(GbButton::A));
    CHECK(buttons(mine, ControllerKind::XInput, {xi::DpadUp}, 0, 0) == bit(GbButton::Up));
    CHECK(buttons(mine, ControllerKind::XInput, {xi::Y}, 0, 0) == bit(GbButton::Up));
    CHECK(buttons(b, ControllerKind::Generic, {1, 4}, 0, 0, bit(GbButton::Left)) == (bit(GbButton::A) | kL | bit(GbButton::Left)));

    const std::array<int, 8> keys{'X', 'Z', 8, 13, 0x27, 0x25, 0x26, 0x28};
    const Keys gb = keys_for(keys, false, true), gba = keys_for(keys, true, false);
    CHECK(gb.l == 0 && gb.r == 0 && gba.l == 'A' && gba.r == 'S');
    CHECK(keys_down(gba, kL | kR | bit(GbButton::A), 0) == (std::set<int>{'A', 'S', 'X'}));
    CHECK(keys_down(gb, kL | kR, 0).empty());
    CHECK(keys_down(gb, kTurboA, 0.01) == std::set<int>{'X'} && keys_down(gb, kTurboA, kTurboHalf + 0.01).empty());
    CHECK(keys_down(gba, kTurboA, 0.01).empty());

    // One game at a time. What is held as the focus moves is let go, and never starts in the next game.
    using K = Sender::Key;
    Sender s;
    const uint32_t a = bit(GbButton::A), up = bit(GbButton::Up);
    CHECK(s.step(1, gb, a, 0).empty()); // held before the game got the controller
    CHECK(s.step(1, gb, 0, 0).empty());
    CHECK((s.step(1, gb, a, 0) == std::vector<K>{{'X', true}}));
    CHECK(s.step(1, gb, a, 0).empty());
    CHECK((s.step(2, gba, a, 0) == std::vector<K>{{'X', false}}));
    CHECK((s.step(2, gba, a | up, 0) == std::vector<K>{{0x26, true}})); // a new press counts, the held one still waits
    CHECK((s.step(2, gba, up, 0) == std::vector<K>{}));
    CHECK((s.step(2, gba, a | up, 0) == std::vector<K>{{'X', true}}));
    CHECK(s.step(0, gba, a | up, 0).size() == 2 && s.down().empty()); // no game in front: every key up
    CHECK(s.step(0, gba, a, 0).empty());

    // A guard key is down for as long as the game has the controller, whatever is pressed.
    Keys guarded = gba;
    guarded.guard = 0x7D;
    Sender g;
    CHECK((g.step(3, guarded, 0, 0) == std::vector<K>{{0x7D, true}}) && g.step(3, guarded, 0, 0).empty());
    CHECK((g.step(0, guarded, 0, 0) == std::vector<K>{{0x7D, false}}));

    // A GameCube game's Game Boy Advance: its own keys, and the TV's controller cut off by the guard.
    CHECK((dolphin::gba_keys(keys) == std::array<int, 10>{'M', 'N', 'O', 'P', 0x66, 0x64, 0x68, 0x65, 'Y', 'U'}));
    dolphin::SessionConfig c;
    c.keys = keys;
    c.controller_index = 1;
    CHECK(dolphin::pad_guard_key(c) == 0x7D && dolphin::gba_reset_key(c) == 0x7C);
    CHECK(dolphin::gcpad_ini(c).find("F14") == std::string::npos); // no Game Boy Advance: nothing to cut off
    c.gba = dolphin::GbaSlot{};
    const std::string ini = dolphin::gcpad_ini(c);
    CHECK(ini.find("Buttons/A = (`Button A` & !`DInput/0/Keyboard Mouse:F14`) | `DInput/0/Keyboard Mouse:X`") != std::string::npos);
    int controls = 0, cut = 0;
    std::istringstream lines(ini.substr(0, ini.find("[GCPad2]")));
    for (std::string l; std::getline(lines, l);)
        if (l.find(" = ") != std::string::npos && l.rfind("Device", 0) != 0) controls++, cut += l.find("& !`") != std::string::npos;
    CHECK(controls == 20 && cut == controls);
    c.keys[0] = 0x7D; // the player's own F14
    CHECK(dolphin::pad_guard_key(c) == 0x7E);

    // R3: a menu with one game; with more, a short press the next game and a held one the menu.
    using Act = StickPress::Act;
    StickPress p;
    CHECK(p.step(true, true, 1, 0) == Act::Menu && p.step(true, true, 1, 1) == Act::None && p.step(false, true, 1, 2) == Act::None);
    CHECK(p.step(true, true, 2, 3) == Act::None && p.step(false, true, 2, 3.2) == Act::NextGame && p.step(false, true, 2, 3.3) == Act::None);
    CHECK(p.step(true, true, 2, 4) == Act::None && p.step(true, true, 2, 4.5) == Act::Menu);
    CHECK(p.step(true, true, 2, 5) == Act::None && p.step(false, true, 2, 5.1) == Act::None);
    // Begun in another program, or going there in the middle: nothing.
    CHECK(p.step(true, false, 2, 6) == Act::None && p.step(true, true, 2, 7) == Act::None && p.step(false, true, 2, 7.1) == Act::None);
    CHECK(p.step(true, true, 2, 8) == Act::None && p.step(true, false, 2, 8.1) == Act::None && p.step(false, true, 2, 8.2) == Act::None);
    CHECK(p.step(true, true, 2, 9) == Act::None);
    p.spend();
    CHECK(p.step(false, true, 2, 9.1) == Act::None);

    CHECK(alone_slot(-1, {}) == 0 && alone_slot(-1, {2, 1}) == 1 && alone_slot(2, {0, 2}) == 2 && alone_slot(3, {0, 2}) == 0);

    // The caps name the player's own buttons.
    auto caps = control_caps(ControlSet::GameBoyAdvance, keys);
    bind_pad_caps(caps, mine.xinput);
    const auto cap_of = [&](Control control) {
        return std::find_if(caps.begin(), caps.end(), [&](const auto& c) { return c.control == control; });
    };
    const struct { Control control; PadPart pad; const char* name; } expected[] = {
        {Control::A, PadPart::LB, "A"}, {Control::L, PadPart::None, "L"}, {Control::R, PadPart::RB, "R"}, {Control::Up, PadPart::Dpad, "Up"}};
    for (const auto& e : expected) {
        const auto cap = cap_of(e.control);
        CHECK_MSG(cap != caps.end(), std::string("no cap for ") + e.name);
        if (cap != caps.end()) CHECK_MSG(cap->pad == e.pad, e.name);
    }
    CHECK(!next_game_pair(true, true, 1) && !next_game_pair(false, true, 2) && !next_game_pair(true, false, 2));
    CHECK(next_game_pair(true, true, 2)->key == "R3");
}
