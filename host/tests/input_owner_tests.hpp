// Which game the keyboard and the controller play, situation by situation: one at most, whatever is open.
#pragma once

#include <map>
#include <random>

#include "app/HostNav.hpp"
#include "app/PadFeed.hpp"
#include "app/Stage.hpp"

namespace input_owner_tests {

using namespace app;

constexpr int kNobody = -1;

// One frame of the stage: the games open on it and what is over them.
struct Table {
    std::vector<bool> live;
    int focus = 0;
    KeyScene scene;
    bool window = true;                // a window of ours is in front
    int settings_pad = -1;
    std::optional<PortPads> tv_ports;  // an alone game: a Nintendo 64 or GameCube one
    bool gba = false, gba_keys = false; // the GameCube game's Game Boy Advance is there, and has the keys

    Table(int games) : live((size_t)games, true) {
        scene.library = scene.content = true;
        if (!games) focus = -1;
    }
    KeyScene keys() const {
        KeyScene s = scene;
        s.focus_live = focus >= 0 && focus < (int)live.size() && live[(size_t)focus];
        return s;
    }
    InputRouting routing() const {
        InputRouting r;
        r.window_active = window;
        r.keyboard_to_focus = keyboard_to_focus(keys());
        r.pads_to_games = pads_to_games(keys());
        r.focus = focus;
        r.settings_pad = settings_pad;
        r.live = live;
        r.tv_ports = tv_ports;
        return r;
    }
    // The game (its index) the app sends the controller to.
    int fed_game() const {
        const feed::Place at = feed::place(game_has_keyboard(keys()), false, !tv_ports, gba && gba_keys);
        return window && at != feed::Place::None ? focus : kNobody;
    }
    int keyboard_game() const { return window && game_has_keyboard(keys()) ? focus : kNobody; }
};

inline void test_owner_table() {
    const int pad = pad_key(ControllerKind::XInput, 0), other = pad_key(ControllerKind::XInput, 1);

    // No game: nobody. One, two and four: the focused one, and it alone.
    CHECK(Table(0).fed_game() == kNobody && Table(0).keyboard_game() == kNobody && pad_target(Table(0).routing(), pad) == -1);
    for (int games : {1, 2, 4})
        for (int focus = 0; focus < games; focus++) {
            Table t(games);
            t.focus = focus;
            CHECK(t.fed_game() == focus && t.keyboard_game() == focus);
            CHECK(pad_target(t.routing(), pad) == focus && pad_target(t.routing(), other) == focus);
            t.settings_pad = other; // the player's choice in Settings: the other controller plays nothing
            CHECK(pad_target(t.routing(), pad) == -1 && pad_target(t.routing(), other) == focus);
            CHECK(!pad_plays(t.routing(), pad) && pad_plays(t.routing(), other) && !pad_plays(t.routing(), -1));
            t.live[(size_t)focus] = false; // it is powering off: nobody, not its neighbour
            CHECK(t.fed_game() == kNobody && t.keyboard_game() == kNobody && pad_target(t.routing(), other) == -1);
        }

    // Whatever is over the stage takes the controller from every game.
    for (auto over : {&KeyScene::dialog, &KeyScene::dex_open, &KeyScene::menu_open, &KeyScene::volume_open, &KeyScene::cart_menu,
                      &KeyScene::cable_menu}) {
        Table t(2);
        t.scene.*over = true;
        CHECK(t.fed_game() == kNobody && t.keyboard_game() == kNobody);
    }
    Table settings(2);
    settings.scene.library = false;
    CHECK(settings.fed_game() == kNobody && settings.keyboard_game() == kNobody);
    Table away(2);
    away.window = false;
    CHECK(away.fed_game() == kNobody);

    // A game that runs alone reads the controllers in its ports itself: the app sends it none.
    Table tv(1);
    tv.tv_ports = PortPads{pad, -1, -1, -1};
    CHECK(tv.fed_game() == kNobody && tv.keyboard_game() == 0);
    CHECK(pad_target(tv.routing(), pad) == 0 && pad_target(tv.routing(), other) == -1 && pad_target(tv.routing(), -1) == -1);
    tv.live[0] = false;
    CHECK(pad_target(tv.routing(), pad) == -1);
    tv.live[0] = true;

    // The Game Boy Advance in a GameCube's port 2: the TV or the handheld, one of them.
    using feed::Place;
    CHECK(feed::place(true, false, false, false) == Place::None); // the TV reads its own
    CHECK(feed::place(true, false, false, true) == Place::Gba);
    CHECK(feed::place(true, false, true, false) == Place::Game);
    CHECK(feed::place(true, true, true, false) == Place::None && feed::place(true, true, false, true) == Place::None);
    CHECK(feed::place(false, false, true, true) == Place::None);
    tv.gba = tv.gba_keys = true;
    CHECK(tv.fed_game() == 0);
    tv.scene.menu_open = true;
    CHECK(tv.fed_game() == kNobody);
}

// The stick pressed in when the controller goes away: it was let go, and does nothing once it is back.
inline void test_stick_over_reconnect() {
    using Act = feed::StickPress::Act;
    for (int games : {1, 2, 4}) {
        std::map<int, feed::StickPress> press;
        const int pad = pad_key(ControllerKind::XInput, 0);
        CHECK(press[pad].step(false, true, games, 0) == Act::None);
        CHECK(press[pad].step(true, true, games, 1) == (games == 1 ? Act::Menu : Act::None));
        nav::keep_connected(press, {}); // unplugged 0.1 s later, found again after 5 s
        CHECK(press.empty());
        CHECK(press[pad].step(false, true, games, 6) == Act::None);
        CHECK(press[pad].step(true, true, games, 7) == (games == 1 ? Act::Menu : Act::None));
        CHECK(press[pad].step(false, true, games, 7.2) == (games == 1 ? Act::None : Act::NextGame));
    }
}

// Any order of presses, focus changes, menus, restarts and unplugging: a key is only ever down for the
// game in front, every key of the last game is up before one of the next goes down, and what was held
// over the change starts nothing.
inline void test_one_owner_at_a_time() {
    const std::array<int, 8> all{'X', 'Z', 8, 13, 0x27, 0x25, 0x26, 0x28};
    std::mt19937 rng(7);
    const auto roll = [&](int n) { return (int)(rng() % (unsigned)n); };
    int changes = 0, wrong_order = 0, stale = 0, left_down = 0, presses = 0;
    for (int games : {1, 2, 4}) {
        feed::Sender sender;
        Table t(games);
        std::vector<uint64_t> serial; // two copies of one game are two serials
        uint64_t next = 1;
        for (int i = 0; i < games; i++) serial.push_back(next++);
        uint32_t held = 0, since_change = 0; // the buttons held, those held since the owner changed
        uint64_t owner = 0;
        bool plugged = true;
        for (int step = 0; step < 4000; step++) {
            switch (roll(9)) {
                case 0: t.focus = roll(games); break;
                case 1: t.scene.menu_open = !t.scene.menu_open; break;
                case 2: t.window = !t.window; break;
                case 3: t.scene.dialog = roll(4) == 0; break;
                case 4: serial[(size_t)roll(games)] = next++; break; // restarted: a new window
                case 5: plugged = !plugged; break;
                default: held ^= 1u << roll(8);
            }
            const uint32_t buttons = plugged ? held : 0;
            const int game = t.fed_game();
            const uint64_t now = game == kNobody ? 0 : serial[(size_t)game];
            const std::set<int> before = sender.down();
            const auto keys = sender.step(now, feed::keys_for(all, false, false), buttons, 0);
            if (now != owner) {
                changes++;
                since_change = buttons;
                // Every key that was down goes up in this step, and up comes before down.
                size_t ups = 0;
                for (const auto& k : keys) ups += !k.down;
                if (ups != before.size()) left_down++;
            }
            since_change &= buttons;
            bool seen_down = false;
            for (const auto& k : keys) {
                if (k.down) seen_down = true, presses++;
                else if (seen_down) wrong_order++;
            }
            for (int b = 0; b < 8; b++)
                if ((since_change >> b & 1) && sender.down().count(all[(size_t)b])) stale++;
            if (!now && !sender.down().empty()) left_down++;
            owner = now;
        }
    }
    CHECK(changes > 500 && presses > 500);
    CHECK(wrong_order == 0);
    CHECK(stale == 0);
    CHECK(left_down == 0);
}

inline void test_input_owner() {
    test_owner_table();
    test_stick_over_reconnect();
    test_one_owner_at_a_time();
}

} // namespace input_owner_tests
