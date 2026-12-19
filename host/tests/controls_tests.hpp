// The key caps on the stage: what each cap reads for the player's keys and for a controller, on every
// system (always the key the emulator's config gets, also when a key is another button's), where the
// controller beside the TV and a card beside a handheld go, and the "Show controls on screen" setting.
// Included by test_main.cpp after retroarch_tests.hpp.
#pragma once

#include <tuple>

#include "app/Config.hpp"
#include "app/ControlLabels.hpp"
#include "app/PageLayout.hpp"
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
    using app::ControlsShown;
    const fs::path d = g_tmp_root / "show-controls";
    fs::create_directories(d);
    std::string err;
    app::Config c;
    c.profile_name = "Ash";
    CHECK(c.show_controls == ControlsShown::Legend); // the default: the legend line
    for (ControlsShown v : {ControlsShown::Legend, ControlsShown::Off, ControlsShown::Full}) {
        c.show_controls = v;
        CHECK(app::save_config(d / "config.json", c, &err));
        app::Config back;
        back.show_controls = v == ControlsShown::Off ? ControlsShown::Full : ControlsShown::Off;
        CHECK(app::load_config(d / "config.json", &back, &err) && back.show_controls == v);
    }
    {
        const std::string text = platform::read_text(d / "config.json");
        CHECK(text.find("controlsOnScreen") != std::string::npos && text.find("\"full\"") != std::string::npos);
        CHECK(text.find("showControls") == std::string::npos);
    }
    // A config written before the setting existed: the legend.
    app::Config back;
    write_file(d / "old.json", "{\"version\":1,\"profileName\":\"Ash\"}");
    back.show_controls = ControlsShown::Off;
    CHECK(app::load_config(d / "old.json", &back, &err) && back.show_controls == ControlsShown::Legend);
    // A config from the on/off switch: on is the legend, off stays off.
    write_file(d / "on.json", "{\"version\":1,\"profileName\":\"Ash\",\"showControls\":true}");
    back.show_controls = ControlsShown::Off;
    CHECK(app::load_config(d / "on.json", &back, &err) && back.show_controls == ControlsShown::Legend);
    write_file(d / "off.json", "{\"version\":1,\"profileName\":\"Ash\",\"showControls\":false}");
    back.show_controls = ControlsShown::Legend;
    CHECK(app::load_config(d / "off.json", &back, &err) && back.show_controls == ControlsShown::Off);
    // The new value wins over an old switch beside it; an unknown value is the legend.
    CHECK(app::controls_shown_from("full", true, false) == ControlsShown::Full);
    CHECK(app::controls_shown_from("bright", false, false) == ControlsShown::Legend);
    // An unknown value (a later build's) is the legend, and the old switch beside it is not read.
    CHECK(app::controls_shown_from("bright", true, false) == ControlsShown::Legend);
    write_file(d / "unknown.json", "{\"version\":1,\"profileName\":\"Ash\",\"controlsOnScreen\":\"bright\",\"showControls\":false}");
    back.show_controls = ControlsShown::Off;
    CHECK(app::load_config(d / "unknown.json", &back, &err) && back.show_controls == ControlsShown::Legend);
    CHECK(app::controls_shown_from("", true, false) == ControlsShown::Off);
    // Fast-forward's speed: 4x by default (also in a config from before it); 2, 3, 4, 6 and 8 are kept,
    // anything else reads as 4.
    {
        app::Config f;
        f.profile_name = "Ash";
        CHECK(f.fast_speed == 4);
        for (int v : app::kFastSpeeds) {
            f.fast_speed = v;
            CHECK(app::save_config(d / "fast.json", f, &err));
            app::Config fb;
            CHECK(app::load_config(d / "fast.json", &fb, &err) && fb.fast_speed == v);
        }
        app::Config old_fast;
        old_fast.fast_speed = 8;
        CHECK(app::load_config(d / "old.json", &old_fast, &err) && old_fast.fast_speed == 4);
        for (const char* bad : {"5", "1", "0", "-4", "16", "\"8\"", "null"}) {
            write_file(d / "badfast.json", std::string("{\"version\":1,\"profileName\":\"Ash\",\"fastForwardSpeed\":") + bad + "}");
            app::Config fb;
            fb.fast_speed = 2;
            CHECK_MSG(app::load_config(d / "badfast.json", &fb, &err) && fb.fast_speed == 4, bad);
        }
        CHECK(app::fast_speed_from(6) == 6 && app::fast_speed_from(7) == 4);
    }
    // Light buttons when pressed: its own setting, on by default (also in a config from before it),
    // kept apart from the legend's (Off with the lights on, and the other way round).
    {
        app::Config l;
        l.profile_name = "Ash";
        CHECK(l.light_buttons);
        for (const auto& [shown, light] : {std::pair{ControlsShown::Off, true}, std::pair{ControlsShown::Full, false},
                                           std::pair{ControlsShown::Legend, false}, std::pair{ControlsShown::Off, false}}) {
            l.show_controls = shown;
            l.light_buttons = light;
            CHECK(app::save_config(d / "lights.json", l, &err));
            app::Config r;
            r.light_buttons = !light;
            CHECK(app::load_config(d / "lights.json", &r, &err) && r.light_buttons == light && r.show_controls == shown);
        }
        app::Config r;
        r.light_buttons = false;
        CHECK(app::load_config(d / "off.json", &r, &err) && r.light_buttons && r.show_controls == ControlsShown::Off);
    }
    CHECK(std::string(app::controls_shown_id(ControlsShown::Full)) == "full" && std::string(app::controls_shown_id(ControlsShown::Off)) == "off" &&
          std::string(app::controls_shown_id(ControlsShown::Legend)) == "legend");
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

// The legend line of every system the stage runs, for the keys and for a controller: each button by
// its name on the console with the key that works it, never a bare letter beside a letter.
inline void test_legend_per_system() {
    const app::Bindings b = app::default_bindings();
    const auto k = keys_of(b);
    auto legend = [&](ControlSet set, bool pad) { return app::legend_text(app::legend_pairs(set, app::control_caps(set, k), pad)); };
    // Game Boy and Game Boy Color, and the Super Game Boy (the same handheld, the same buttons).
    CHECK(app::handheld_controls(app::ScreenShape::GameBoy) == ControlSet::GameBoy);
    CHECK(app::handheld_controls(app::ScreenShape::SuperGameBoy) == ControlSet::GameBoy);
    CHECK(app::handheld_controls(app::ScreenShape::GameBoyAdvance) == ControlSet::GameBoyAdvance);
    CHECK(app::handheld_controls(app::ScreenShape::PokemonMini) == ControlSet::PokemonMini);
    CHECK(legend(ControlSet::GameBoy, false) == "(A) X · (B) Z · (START) Enter · (SELECT) Bksp · (✚) Arrows");
    CHECK(legend(ControlSet::GameBoy, true) == "(A) B · (B) A · (START) Menu · (SELECT) View · (✚) D-pad");
    // Game Boy Advance: L and R on the keys its config gets.
    CHECK(legend(ControlSet::GameBoyAdvance, false) == "(A) X · (B) Z · (L) A · (R) S · (START) Enter · (SELECT) Bksp · (✚) Arrows");
    CHECK(legend(ControlSet::GameBoyAdvance, true) == "(A) B · (B) A · (L) LB · (R) RB · (START) Menu · (SELECT) View · (✚) D-pad");
    // Pokémon mini: A, B, C, the power button and the shake.
    CHECK(legend(ControlSet::PokemonMini, false) == "(A) X · (B) Z · (C) S · (✚) Arrows · (POWER) Bksp · (Shake) A");
    CHECK(legend(ControlSet::PokemonMini, true) == "(A) B · (B) A · (C) RB · (✚) D-pad · (POWER) View · (Shake) LB");
    // Nintendo 64 (Stadium, Snap, Puzzle League): the stick and the four C buttons as one pair each.
    CHECK(legend(ControlSet::N64, false) == "(A) X · (B) Z · (Z) Bksp · (START) Enter · (L) Q · (R) E · (Stick) W A S D · (C) I J K L · (✚) Arrows");
    CHECK(legend(ControlSet::N64, true) == "(A) A · (B) X · (Z) LT · (START) Menu · (L) LB · (R) RB · (Stick) L stick · (C) R stick · (✚) D-pad");
    // GameCube, and the Game Boy Advance in its port 2 (the keyboard only, also with a controller).
    CHECK(legend(ControlSet::GameCube, false) ==
          "(A) X · (B) Z · (X) C · (Y) S · (Z) Bksp · (START) Enter · (L) Q · (R) W · (Stick) Arrows · (C) I J K L · (✚) T F G H");
    CHECK(legend(ControlSet::GameCube, true) ==
          "(A) A · (B) B · (X) X · (Y) Y · (Z) RB · (START) Menu · (L) LT · (R) RT · (Stick) L stick · (C) R stick · (✚) D-pad");
    CHECK(legend(ControlSet::GameCubeGba, false) == "(A) M · (B) N · (L) Y · (R) U · (START) P · (SELECT) O · (✚) Num 8 4 5 6");
    CHECK(legend(ControlSet::GameCubeGba, true) == legend(ControlSet::GameCubeGba, false));
    // Nintendo DS: the four face buttons, the shoulders, and the touch screen (the mouse, or a
    // controller's right stick and right trigger).
    CHECK(app::handheld_controls(app::ScreenShape::DsStacked) == ControlSet::NintendoDs);
    CHECK(app::handheld_controls(app::ScreenShape::DsSide) == ControlSet::NintendoDs);
    CHECK(legend(ControlSet::NintendoDs, false) ==
          "(A) X · (B) Z · (X) S · (Y) A · (L) Q · (R) W · (START) Enter · (SELECT) Bksp · (✚) Arrows · (Touch) Mouse");
    CHECK(legend(ControlSet::NintendoDs, true) ==
          "(A) B · (B) A · (X) Y · (Y) X · (L) LB · (R) RB · (START) Menu · (SELECT) View · (✚) D-pad · (Touch) R stick + RT");
    // A key remapped in Settings (A on K) is in the line; a key taken away reads "—"; arrows moved
    // off one direction read as the keys.
    app::Bindings remap = b;
    remap.key[(size_t)app::GbButton::A] = 'K';
    remap.key[(size_t)app::GbButton::Select] = app::kNoBinding;
    remap.key[(size_t)app::GbButton::Up] = 'W';
    const auto rk = keys_of(remap);
    CHECK(app::legend_text(app::legend_pairs(ControlSet::GameBoy, app::control_caps(ControlSet::GameBoy, rk), false)) ==
          "(A) K · (B) Z · (START) Enter · (SELECT) — · (✚) W ← ↓ →");
    // The words come from the caller (the string table).
    app::LegendWords jp;
    jp.start = "スタート";
    jp.arrows = "方向キー";
    CHECK(app::legend_text(app::legend_pairs(ControlSet::GameBoy, app::control_caps(ControlSet::GameBoy, k), false, jp)) ==
          "(A) X · (B) Z · (スタート) Enter · (SELECT) Bksp · (✚) 方向キー");
    // Two shapes: the console's names are round buttons, the words pills; tones follow the drawings.
    const auto gb = app::legend_pairs(ControlSet::GameBoy, app::control_caps(ControlSet::GameBoy, k), false);
    CHECK(gb.size() == 5 && !gb[0].word && gb[2].word && gb[0].tone == app::GlyphTone::Face && gb[4].tone == app::GlyphTone::Dpad);
    const auto n64 = app::legend_pairs(ControlSet::N64, app::control_caps(ControlSet::N64, k), false);
    CHECK(n64[0].tone == app::GlyphTone::Blue && n64[1].tone == app::GlyphTone::Green && n64[7].tone == app::GlyphTone::Yellow);
    const auto gc = app::legend_pairs(ControlSet::GameCube, app::control_caps(ControlSet::GameCube, k), false);
    CHECK(gc[0].tone == app::GlyphTone::Green && gc[1].tone == app::GlyphTone::Red && gc[4].tone == app::GlyphTone::Purple);
    // Every pair of every system reads something, also with every key gone.
    std::array<int, 8> none{};
    for (ControlSet set : {ControlSet::GameBoy, ControlSet::GameBoyAdvance, ControlSet::PokemonMini, ControlSet::N64, ControlSet::GameCube,
                           ControlSet::GameCubeGba, ControlSet::NintendoDs})
        for (bool pad : {false, true})
            for (const app::LegendPair& p : app::legend_pairs(set, app::control_caps(set, none), pad)) CHECK(!p.key.empty() && !p.button.empty());
    // Fast-forward's pair, after the console's: L3 on a controller, Ctrl+F on the keyboard; none on a
    // controller whose left stick press the player gave to a Game Boy button.
    {
        const auto kb = app::fast_forward_pair(false, true);
        CHECK(kb && kb->key == "Ctrl+F" && kb->button == "Fast" && kb->word && kb->control == app::Control::FastForward);
        CHECK(app::fast_forward_pair(false, false).has_value()); // the keyboard keeps Ctrl+F
        const auto pad = app::fast_forward_pair(true, true);
        CHECK(pad && pad->key == "L3");
        CHECK(!app::fast_forward_pair(true, false).has_value());
        app::LegendWords fw;
        fw.fast = "早送り";
        CHECK(app::fast_forward_pair(false, true, fw)->button == "早送り");
        std::vector<app::LegendPair> line = app::legend_pairs(ControlSet::GameBoy, app::control_caps(ControlSet::GameBoy, k), false);
        line.push_back(*kb);
        CHECK(app::legend_text(line) == "(A) X · (B) Z · (START) Enter · (SELECT) Bksp · (✚) Arrows · (Fast) Ctrl+F");
        CHECK(std::string(app::control_name(app::Control::FastForward)) == "Fast-forward");
    }
}

// Two copies of the Trading Card Game: the same buttons and keys in both, the line naming the copy
// it is for (only when more than one game runs).
inline void test_legend_two_copies() {
    const auto k = keys_of(app::default_bindings());
    const auto one = app::legend_pairs(ControlSet::GameBoy, app::control_caps(ControlSet::GameBoy, k), false);
    const auto two = app::legend_pairs(ControlSet::GameBoy, app::control_caps(ControlSet::GameBoy, k), false);
    CHECK(app::legend_text(one) == app::legend_text(two));
    CHECK(app::legend_title("Trading Card Game", 1).empty());
    CHECK(app::legend_title("Trading Card Game (2)", 2) == "Trading Card Game (2)");
    CHECK(app::legend_title("Gold", 3) == "Gold");
}

// The legend wraps by whole pairs; a key held lights its button and the light fades in 120 ms.
inline void test_legend_rows_and_lights() {
    CHECK((app::legend_rows({50, 50, 50}, 10, 200) == std::vector<int>{3}));
    CHECK((app::legend_rows({50, 50, 50}, 10, 110) == std::vector<int>{2, 1}));
    CHECK((app::legend_rows({50, 50, 50}, 10, 109) == std::vector<int>{1, 1, 1}));
    CHECK(app::legend_rows({50, 120}, 10, 100).empty());
    CHECK(app::legend_rows({}, 10, 100).empty());

    const auto k = keys_of(app::default_bindings());
    const auto gb = app::control_caps(ControlSet::GameBoy, k);
    auto held = [](std::vector<int> down) { return [down](int vk) { return std::find(down.begin(), down.end(), vk) != down.end(); }; };
    CHECK((app::controls_held(gb, held({'X'})) == std::vector<Control>{Control::A}));
    CHECK((app::controls_held(gb, held({0x26, 0x0D})) == std::vector<Control>{Control::Start, Control::Up}));
    CHECK(app::controls_held(gb, held({'Q'})).empty());
    const auto n64 = app::control_caps(ControlSet::N64, k);
    CHECK((app::controls_held(n64, held({'D'})) == std::vector<Control>{Control::Stick}));
    CHECK((app::controls_held(n64, held({'K'})) == std::vector<Control>{Control::CDown}));
    // A key that works two buttons (one key bound twice) lights both.
    std::array<int, 8> twice = k;
    twice[(size_t)app::GbButton::B] = 'X';
    CHECK((app::controls_held(app::control_caps(ControlSet::GameBoy, twice), held({'X'})) == std::vector<Control>{Control::A, Control::B}));

    // A controller lights the buttons its parts work: the runtime's A is the pad's B on a handheld.
    app::PadHeld pad;
    pad.parts = {PadPart::B};
    pad.left = true;
    CHECK((app::controls_held_pad(gb, pad) == std::vector<Control>{Control::A, Control::Left}));
    app::PadHeld c;
    c.c_down = true;
    c.parts = {PadPart::LT, PadPart::LStick};
    CHECK((app::controls_held_pad(n64, c) == std::vector<Control>{Control::Z, Control::Stick, Control::CDown}));
    const auto gc = app::control_caps(ControlSet::GameCube, k);
    c = {};
    c.c_left = true;
    c.up = true;
    CHECK((app::controls_held_pad(gc, c) == std::vector<Control>{Control::CStick, Control::Dpad}));
    // The GameCube's Game Boy Advance is the keyboard's only: a controller lights nothing there.
    pad.parts = {PadPart::A, PadPart::B, PadPart::LB, PadPart::Menu};
    CHECK(app::controls_held_pad(app::control_caps(ControlSet::GameCubeGba, k), pad).empty());
    CHECK(app::controls_held_pad(gb, app::PadHeld{}).empty());

    CHECK(app::press_glow(0, true, 0.016, true) == 1.0);
    CHECK(std::abs(app::press_glow(1, false, 0.06, true) - 0.5) < 1e-9);
    CHECK(app::press_glow(0.1, false, 0.06, true) == 0.0);
    CHECK(app::press_glow(1, false, 0.001, false) == 0.0); // Animations off: out at once
    CHECK(app::press_glow(0, true, 0.016, false) == 1.0);  // and still lit while held
}

// The legend band at the page's bottom: kept only when no picture loses its multiple; the line
// centred under the focused game, else slid along the band clear of shells, pictures, the hint bar
// and the Pokédex dock.
inline void test_legend_band() {
    using app::ScreenShape;
    const double band = 46 * 1280.0 / 1920.0;
    struct Size {
        double w, h;
    };
    for (const Size sz : {Size{1280, 720 - 32}, Size{1366, 768 - 32}, Size{1920, 1080 - 32}}) {
        const double top = 124 * sz.h / 1048.0;
        for (int n = 1; n <= 4; n++) {
            std::vector<ScreenShape> shapes;
            for (int i = 0; i < n; i++) shapes.push_back(i % 2 ? ScreenShape::GameBoyAdvance : ScreenShape::GameBoy);
            const bool fits = app::legend_band_fits(shapes, n - 1, sz.w, sz.h, top, band);
            const auto free = app::stage_layout(shapes, n - 1, sz.w, sz.h, top);
            const auto kept = app::stage_layout(shapes, n - 1, sz.w, sz.h - band, top);
            bool same = free.size() == kept.size();
            for (size_t i = 0; same && i < free.size(); i++) same = kept[i].picture >= free[i].picture;
            CHECK(fits == same);
            if (fits)
                for (const auto& s : kept) CHECK(s.y + s.h <= sz.h - band + 0.5);
        }
    }
    // The legend's rows fit the band they stand in, at 100 % and 150 % displays, at 1280x720 and
    // 1080p, with the hint band's real height (and a font with a tall line).
    for (const double display : {1.0, 1.5})
        for (const double u : {2.0 / 3.0, 1.0})
            for (const double ratio : {1.2, 1.45, 3.0}) {
                const double bh = app::page::hint_band(u, display);
                const double row = app::legend_row_height(u, display, ratio, bh, 4 * u);
                CHECK(row <= bh - 4 * u + 1e-9 && row > 0);
                if (ratio < 2) CHECK(row >= 24 * u - 1e-9); // the usual font: never clamped below its 24 px row
            }
    CHECK(std::abs(app::legend_row_height(1, 1, 1.45, 0, 0) - std::max(24.0, app::page::text_px(13, 1, 1) * 1.45 + 6)) < 1e-9);
    // One Game Boy maximised on a 1080p screen keeps its size with the band.
    CHECK(app::legend_band_fits({ScreenShape::GameBoy}, 0, 1920, 1048, 124, 46));
    CHECK(!app::legend_band_fits({}, 0, 1920, 1048, 124, 46));
    CHECK(!app::legend_band_fits({ScreenShape::GameBoy}, 0, 1920, 1048, 124, 0));

    const app::StageRect b{0, 650, 1280, 38};
    // Clear: centred under the game.
    app::StageRect r = app::legend_spot(400, 26, 640, b, {}, 8);
    CHECK(r.w == 400 && r.x == 440 && r.y == 656);
    // Near the edge: kept on the band.
    r = app::legend_spot(400, 26, 100, b, {}, 8);
    CHECK(r.x == 0);
    // The game's shell reaching into the band: beside it, the nearer side.
    const app::StageRect shell{500, 200, 300, 480};
    r = app::legend_spot(400, 26, 600, b, {shell}, 8);
    CHECK(r.w > 0 && (r.x + r.w <= shell.x - 8 || r.x >= shell.x + shell.w + 8));
    // With the hint bar on the left and the dock on the right, the room between them.
    const app::StageRect hint{24, 655, 300, 30}, dock{1230, 400, 50, 300};
    r = app::legend_spot(400, 26, 640, b, {hint, dock}, 8);
    CHECK(r.x == 440);
    r = app::legend_spot(400, 26, 200, b, {hint, dock}, 8);
    CHECK(r.x == 332);
    // No room anywhere: nothing.
    CHECK(app::legend_spot(400, 26, 640, b, {app::StageRect{100, 600, 1100, 100}}, 8).w == 0);
    CHECK(app::legend_spot(1300, 26, 640, b, {}, 8).w == 0);
    CHECK(app::legend_spot(100, 40, 640, b, {}, 8).w == 0);
}

} // namespace controls_tests
