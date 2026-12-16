// The key caps on the stage: what each cap reads for the player's keys and for a controller, on every
// system (always the key the emulator's config gets, also when a key is another button's), where the
// controller beside the TV and a card beside a handheld go, and the "Show controls on screen" setting.
// Included by test_main.cpp after retroarch_tests.hpp.
#pragma once

#include <tuple>

#include "app/Config.hpp"
#include "app/ControlLabels.hpp"
#include "app/DolphinSession.hpp"
#include "app/RetroArchConfig.hpp"
#include "app/Stage.hpp"

namespace controls_tests {

using namespace pv;
using app::Control;
using app::ControlCap;
using app::ControlSet;
using app::PadPart;

inline std::array<int, 8> keys_of(const app::Bindings& b) {
    std::array<int, 8> k{};
    for (int i = 0; i < 8; i++) k[(size_t)i] = b.key[(size_t)i] == app::kNoBinding ? 0 : b.key[(size_t)i];
    return k;
}

inline const ControlCap* cap(const std::vector<ControlCap>& caps, Control c) {
    for (const auto& x : caps)
        if (x.control == c) return &x;
    return nullptr;
}

inline std::string text(const std::vector<ControlCap>& caps, Control c, bool pad = false) {
    const ControlCap* x = cap(caps, c);
    return x ? app::cap_text(*x, pad) : "(none)";
}

inline std::string setting(const app::Settings& s, const std::string& key) {
    for (const auto& [k, v] : s)
        if (k == key) return v;
    return "(missing)";
}

// The cap's key as the RetroArch config writes it ("nul" for none).
inline std::string ra_key(const ControlCap* c) { return c && c->keys.size() == 1 && c->keys[0] ? app::retroarch_key_name(c->keys[0]) : "nul"; }

inline void test_control_caps_handhelds() {
    const app::Bindings b = app::default_bindings();
    auto gb = app::control_caps(ControlSet::GameBoy, keys_of(b));
    CHECK(gb.size() == 8);
    CHECK(text(gb, Control::A) == "X" && text(gb, Control::B) == "Z");
    CHECK(text(gb, Control::Start) == "Enter" && text(gb, Control::Select) == "Backspace");
    CHECK(text(gb, Control::Up) == "↑" && text(gb, Control::Down) == "↓" && text(gb, Control::Left) == "←" && text(gb, Control::Right) == "→");
    CHECK(!cap(gb, Control::L) && !cap(gb, Control::R));
    // A controller in the game runtime: the RetroPad's A is the right face button, B the bottom one.
    CHECK(text(gb, Control::A, true) == "B" && text(gb, Control::B, true) == "A");
    CHECK(text(gb, Control::Start, true) == "Menu" && text(gb, Control::Select, true) == "View");
    CHECK(text(gb, Control::Up, true) == "D-pad" && text(gb, Control::Right, true) == "D-pad");

    // A key remapped in Settings shows on the cap; a button without a key reads "—".
    app::Bindings r = b;
    CHECK(app::try_bind_key(r, app::GbButton::A, 'K') == app::BindResult::Ok);
    r.key[(size_t)app::GbButton::Select] = app::kNoBinding;
    gb = app::control_caps(ControlSet::GameBoy, keys_of(r));
    CHECK(text(gb, Control::A) == "K" && text(gb, Control::Select) == "—");
    CHECK(text(gb, Control::A, true) == "B"); // Settings' controller column never reaches the games

    // Game Boy Advance: L and R are the keys its config gets: A and S, or the next free ones.
    auto gba = app::control_caps(ControlSet::GameBoyAdvance, keys_of(b));
    CHECK(gba.size() == 10 && text(gba, Control::L) == "A" && text(gba, Control::R) == "S");
    CHECK(text(gba, Control::L, true) == "LB" && text(gba, Control::R, true) == "RB");
    for (const auto& [l_key, r_key, expect_l, expect_r] :
         {std::tuple<int, int, const char*, const char*>{'A', 'S', "Q", "E"}, {'A', 'Q', "W", "S"}, {'S', 0, "A", "E"}}) {
        app::Bindings m = b;
        CHECK(app::try_bind_key(m, app::GbButton::A, l_key) == app::BindResult::Ok);
        if (r_key) CHECK(app::try_bind_key(m, app::GbButton::B, r_key) == app::BindResult::Ok);
        gba = app::control_caps(ControlSet::GameBoyAdvance, keys_of(m));
        CHECK(text(gba, Control::L) == expect_l && text(gba, Control::R) == expect_r);
        app::RetroArchSession s;
        s.core = "mgba";
        s.keys = keys_of(m);
        const app::Settings cfg = app::retroarch_settings(s);
        CHECK(setting(cfg, "input_player1_l") == ra_key(cap(gba, Control::L)));
        CHECK(setting(cfg, "input_player1_r") == ra_key(cap(gba, Control::R)));
        CHECK(setting(cfg, "input_player1_a") == ra_key(cap(gba, Control::A)));
    }
}

inline void test_control_caps_n64() {
    const app::Bindings b = app::default_bindings();
    auto n = app::control_caps(ControlSet::N64, keys_of(b));
    CHECK(text(n, Control::A) == "X" && text(n, Control::B) == "Z" && text(n, Control::Z) == "Backspace" && text(n, Control::Start) == "Enter");
    CHECK(text(n, Control::L) == "Q" && text(n, Control::R) == "E");
    CHECK(text(n, Control::Stick) == "W A S D" && text(n, Control::Dpad) == "↑ ← ↓ →");
    CHECK(text(n, Control::CUp) == "I" && text(n, Control::CDown) == "K" && text(n, Control::CLeft) == "J" && text(n, Control::CRight) == "L");
    CHECK(text(n, Control::A, true) == "A" && text(n, Control::B, true) == "X" && text(n, Control::Z, true) == "LT");
    CHECK(text(n, Control::Stick, true) == "L stick" && text(n, Control::CLeft, true) == "R stick" && text(n, Control::L, true) == "LB");
    // A fixed key the player gave to a Game Boy button keeps that meaning: no cap names it twice.
    app::Bindings m = b;
    CHECK(app::try_bind_key(m, app::GbButton::B, 'Q') == app::BindResult::Ok);
    CHECK(app::try_bind_key(m, app::GbButton::Up, 'W') == app::BindResult::Ok);
    n = app::control_caps(ControlSet::N64, keys_of(m));
    CHECK(text(n, Control::B) == "Q" && text(n, Control::L) == "—" && text(n, Control::Stick) == "— A S D");
    app::RetroArchSession s;
    s.core = "mupen64plus_next";
    s.keys = keys_of(m);
    const app::Settings cfg = app::retroarch_settings(s);
    CHECK(setting(cfg, "input_player1_l") == "nul" && setting(cfg, "input_player1_y") == app::retroarch_key_name('Q'));
    CHECK(setting(cfg, "input_player1_r") == ra_key(cap(n, Control::R)));
    CHECK(setting(cfg, "input_player1_r_x_minus") == ra_key(cap(n, Control::CLeft)));
    CHECK(setting(cfg, "input_player1_l2") == ra_key(cap(n, Control::Z)));
    const ControlCap* stick = cap(n, Control::Stick);
    CHECK(stick && stick->keys.size() == 4 && stick->keys[0] == 0 && setting(cfg, "input_player1_l_y_minus") == "nul");
    CHECK(setting(cfg, "input_player1_l_x_minus") == app::retroarch_key_name(stick->keys[1]));
}

inline void test_control_caps_gamecube() {
    const app::Bindings b = app::default_bindings();
    auto g = app::control_caps(ControlSet::GameCube, keys_of(b));
    CHECK(text(g, Control::A) == "X" && text(g, Control::B) == "Z" && text(g, Control::X) == "C" && text(g, Control::Y) == "S");
    CHECK(text(g, Control::Z) == "Backspace" && text(g, Control::Start) == "Enter" && text(g, Control::L) == "Q" && text(g, Control::R) == "W");
    CHECK(text(g, Control::Stick) == "↑ ← ↓ →" && text(g, Control::CStick) == "I J K L" && text(g, Control::Dpad) == "T F G H");
    CHECK(text(g, Control::A, true) == "A" && text(g, Control::B, true) == "B" && text(g, Control::Z, true) == "RB");
    CHECK(text(g, Control::L, true) == "LT" && text(g, Control::R, true) == "RT" && text(g, Control::Start, true) == "Menu");
    CHECK(text(g, Control::Stick, true) == "L stick" && text(g, Control::CStick, true) == "R stick" && text(g, Control::Dpad, true) == "D-pad");
    // Every key on a cap is one the GameCube pad gets, and the Game Boy Advance's keys are its own.
    auto gba = app::control_caps(ControlSet::GameCubeGba, keys_of(b));
    CHECK(text(gba, Control::A) == "M" && text(gba, Control::B) == "N" && text(gba, Control::L) == "Y" && text(gba, Control::R) == "U");
    CHECK(text(gba, Control::Start) == "P" && text(gba, Control::Select) == "O" && text(gba, Control::Dpad) == "Num 8 Num 4 Num 5 Num 6");
    CHECK(text(gba, Control::A, true) == "M"); // its window reads the keyboard only
    for (int round = 0; round < 2; round++) {
        app::Bindings m = b;
        if (round == 1) { // keys of Dolphin's own layout and of the Game Boy Advance taken by the player
            CHECK(app::try_bind_key(m, app::GbButton::A, 'C') == app::BindResult::Ok);
            CHECK(app::try_bind_key(m, app::GbButton::Start, 'P') == app::BindResult::Ok);
            m.key[(size_t)app::GbButton::Select] = app::kNoBinding;
        }
        app::dolphin::SessionConfig c;
        c.keys = keys_of(m);
        const auto gc_keys = app::dolphin::gc_pad_keys(c), gba_keys = app::dolphin::gba_pad_keys(c);
        g = app::control_caps(ControlSet::GameCube, c.keys);
        gba = app::control_caps(ControlSet::GameCubeGba, c.keys);
        size_t named = 0;
        for (const auto& x : g)
            for (int vk : x.keys)
                if (vk) {
                    named++;
                    CHECK(std::find(gc_keys.begin(), gc_keys.end(), app::dolphin::key_name(vk)) != gc_keys.end());
                }
        CHECK(named == gc_keys.size());
        named = 0;
        for (const auto& x : gba)
            for (int vk : x.keys)
                if (vk) {
                    named++;
                    CHECK(std::find(gba_keys.begin(), gba_keys.end(), app::dolphin::key_name(vk)) != gba_keys.end());
                }
        CHECK(named == gba_keys.size());
        if (round == 1) {
            CHECK(text(g, Control::A) == "C" && text(g, Control::X) == "—" && text(g, Control::Z) == "D");
            CHECK(text(gba, Control::Start) == "—" && text(gba, Control::A) == "M");
        }
    }
}

inline void test_caps_fit_and_places() {
    using app::CapBox;
    const CapBox area{0, 0, 100, 50};
    CHECK(app::caps_fit({{0, 0, 20, 20}, {20, 0, 20, 20}}, area, {})); // edges touching
    CHECK(!app::caps_fit({{0, 0, 20, 20}, {19, 0, 20, 20}}, area, {}));
    CHECK(!app::caps_fit({{90, 0, 20, 20}}, area, {}));
    CHECK(!app::caps_fit({{10, 10, 20, 20}}, area, {{25, 25, 10, 10}}));
    CHECK(app::caps_fit({}, area, {}));
    // Another handheld's shell is kept off like a picture: a cap reaching over its edge does not fit.
    const CapBox other_shell{95, 0, 200, 50};
    CHECK(app::caps_fit({{70, 10, 20, 20}}, area, {other_shell}) && !app::caps_fit({{80, 10, 20, 20}}, area, {other_shell}));

    // The card's page ends above the hint bar's band: a card under a handheld at the bottom goes
    // beside it instead, and nothing reaches the band (1280x720 page: band 70 px, top bar 124).
    {
        const app::StageRect page = app::card_page(1280, 688, 124, 8, 70);
        CHECK(page.x == 8 && page.y == 124 && page.w == 1264 && page.y + page.h == 618);
        const app::StageRect shell{24, 440, 300, 230}; // a small handheld low on the left, over the hint bar's row
        for (bool under_first : {false, true}) {
            const app::StageRect r = app::card_beside(shell, 260, 120, page, 8, {}, {}, under_first);
            CHECK(r.w > 0 && r.y + r.h <= 618 && r.y >= 124);
        }
        // Only room under it: no card rather than one over the hint bar.
        CHECK(app::card_beside({8, 124, 1264, 380}, 260, 120, page, 8, {}).w == 0);
    }

    // The controller left of the TV: clear of the TV and the hint bar, larger in a larger window.
    for (const auto& [w, h, top] : {std::tuple<double, int, double>{1280, 688, 83}, {1920, 968, 112}, {1920, 1048, 124}, {3840, 2120, 248}}) {
        const app::TvLayout l = app::tv_layout(w, h, top);
        const double bottom = h - 70.0 * h / 1080;
        const app::StageRect r = app::pad_beside_tv(l, 320, 230, 24, bottom, 0.5, 2.7);
        CHECK(r.w > 0 && r.h > 0);
        CHECK(r.x >= 24 && r.x + r.w <= l.tv.x - 24 + 1);
        CHECK(r.y >= l.tv.y && r.y + r.h <= bottom + 1);
        CHECK(std::abs(r.w / 320 - r.h / 230) < 0.01);
    }
    {
        const app::TvLayout small = app::tv_layout(1280, 688, 83), big = app::tv_layout(1920, 1048, 124);
        CHECK(app::pad_beside_tv(small, 320, 230, 24, 640, 0.5, 9).w < app::pad_beside_tv(big, 320, 230, 24, 980, 0.5, 9).w);
        const app::TvLayout narrow = app::tv_layout(900, 700, 83); // the TV takes almost the whole width
        CHECK(app::pad_beside_tv(narrow, 320, 230, 24, 640, 0.5, 9).w == 0);
    }

    // A card beside a body: right, left, under, over; clear of pictures; another handheld only when it must.
    const app::StageRect page{0, 0, 1000, 600}, body{400, 200, 200, 150};
    app::StageRect r = app::card_beside(body, 100, 80, page, 8, {});
    CHECK(r.x == 608 && r.y == 235);
    r = app::card_beside(body, 100, 80, page, 8, {{600, 0, 400, 600}});
    CHECK(r.x == 292);
    r = app::card_beside(body, 100, 80, page, 8, {{600, 0, 400, 600}, {0, 0, 400, 600}});
    CHECK(r.x == 450 && r.y == 358);
    r = app::card_beside(body, 100, 80, page, 8, {}, {}, true);
    CHECK(r.y == 358);
    r = app::card_beside(body, 100, 80, page, 8, {}, {{600, 0, 400, 600}});
    CHECK(r.x == 292); // right is another handheld's: left first
    r = app::card_beside(body, 100, 80, page, 8, {{0, 0, 400, 600}}, {{600, 0, 400, 600}});
    CHECK(r.x == 450 && r.y == 358); // under it, before over another handheld
    r = app::card_beside(body, 100, 80, page, 8, {{0, 0, 1000, 600}});
    CHECK(r.w == 0);
    CHECK(app::card_beside(body, 1200, 80, page, 8, {}).w == 0);
}

inline void test_show_controls_config() {
    const fs::path d = g_tmp_root / "show-controls";
    fs::create_directories(d);
    std::string err;
    app::Config c;
    c.profile_name = "Ash";
    CHECK(c.show_controls);
    CHECK(app::save_config(d / "config.json", c, &err));
    app::Config back;
    back.show_controls = false;
    CHECK(app::load_config(d / "config.json", &back, &err) && back.show_controls);
    c.show_controls = false;
    CHECK(app::save_config(d / "config.json", c, &err));
    CHECK(app::load_config(d / "config.json", &back, &err) && !back.show_controls);
    // A config written before the setting existed: on.
    write_file(d / "old.json", "{\"version\":1,\"profileName\":\"Ash\"}");
    back.show_controls = false;
    CHECK(app::load_config(d / "old.json", &back, &err) && back.show_controls);
}

// The caps' short words, through the same rule the stage draws them with.
inline void test_cap_short_names() {
    const app::CapWords w;
    auto label = [&](Control c, std::vector<int> keys, PadPart p, bool pad) { return app::cap_label_text(ControlCap{c, keys, p}, pad, w); };
    CHECK(label(Control::Select, {0x08}, PadPart::View, false) == "Bksp");
    CHECK(label(Control::Start, {0x0D}, PadPart::Menu, false) == "Enter");
    CHECK(label(Control::A, {0x20}, PadPart::A, false) == "Space");
    CHECK(label(Control::A, {0x68}, PadPart::None, false) == "Num8");
    CHECK(label(Control::Dpad, {0x68, 0x64, 0x65, 0x66}, PadPart::None, false) == "Num 8 4 5 6");
    CHECK(label(Control::Dpad, {0x68, 0x64, 0x65, 0x66}, PadPart::None, true) == "Num 8 4 5 6"); // keyboard only
    CHECK(label(Control::Stick, {'W', 0, 'S', 'D'}, PadPart::LStick, false) == "W — S D");
    CHECK(label(Control::Up, {0x26}, PadPart::Dpad, false) == "↑" && label(Control::Up, {0x26}, PadPart::Dpad, true) == "D-pad");
    CHECK(label(Control::L, {'Q'}, PadPart::LT, true) == "LT" && label(Control::R, {'W'}, PadPart::RT, true) == "RT");
    CHECK(label(Control::Stick, {}, PadPart::LStick, true) == "L stick" && label(Control::CUp, {'I'}, PadPart::RStick, true) == "R stick");
    CHECK(label(Control::Start, {0x0D}, PadPart::Menu, true) == "Menu" && label(Control::Select, {0x08}, PadPart::View, true) == "View");
    CHECK(label(Control::A, {}, PadPart::A, false) == "—");
    // Every cap of every system reads something, also with every key gone.
    std::array<int, 8> none{};
    for (ControlSet set : {ControlSet::GameBoy, ControlSet::GameBoyAdvance, ControlSet::N64, ControlSet::GameCube, ControlSet::GameCubeGba})
        for (bool pad : {false, true})
            for (const ControlCap& c : app::control_caps(set, none)) CHECK(!app::cap_label_text(c, pad, w).empty());
    // The string table's words are used; other keys go to the caller's names.
    app::CapWords jp = w;
    jp.backspace = "BS";
    CHECK(app::cap_label_text(ControlCap{Control::B, {0x08, 'Z'}, PadPart::A}, false, jp, [](int vk) { return std::string("k") + (char)vk; }) == "BS kZ");
}

// A controller switches the caps from rest only; one held when first seen does not.
inline void test_pad_input_edges() {
    app::PadReading r;
    CHECK(!app::pad_reading_active(r, app::kXInputDeadZone));
    r.left_x = 0.6; // a generic pad resting off centre
    CHECK(app::pad_reading_active(r, app::kXInputDeadZone) && !app::pad_reading_active(r, app::kGenericDeadZone));
    r.left_x = -0.9;
    CHECK(app::pad_reading_active(r, app::kGenericDeadZone));
    r = {};
    r.right_trigger = 0.4;
    CHECK(!app::pad_reading_active(r, app::kXInputDeadZone));
    r.hat = true;
    CHECK(app::pad_reading_active(r, app::kGenericDeadZone));

    std::vector<std::pair<int, bool>> held;
    CHECK(!app::pad_pressed_now(held, {{1, true}}));   // first seen already held: nothing
    CHECK(!app::pad_pressed_now(held, {{1, true}}));   // still held: nothing
    CHECK(!app::pad_pressed_now(held, {{1, false}}));  // let go
    CHECK(app::pad_pressed_now(held, {{1, true}}));    // a press from rest
    CHECK(!app::pad_pressed_now(held, {{1, true}, {2, true}})); // a second one arrives held
    CHECK(!app::pad_pressed_now(held, {}));            // the window in the background: all forgotten
    CHECK(!app::pad_pressed_now(held, {{1, true}}));   // back in front with it held: nothing
    CHECK(!app::pad_pressed_now(held, {{1, false}, {2, false}}));
    CHECK(app::pad_pressed_now(held, {{1, false}, {2, true}}));
}

} // namespace controls_tests
