// Plays Gold, Silver and Crystal through the Cable Club without a person, the same way the
// first-generation player does: it reads the screen and a few RAM values (pret symbols) before
// each button press. Starts from a save that stands on the second floor of a Pokémon Center
// with a party, the trade room open (see make_cable_save in cable.cpp).
#pragma once

#include <cctype>

#include "Gen1Player.hpp"

namespace linkplay {

struct Gen2Ram {
    uint32_t tiles, map_group, map_number, y, x, direction, party, battle_mode, walking, map_status, entry_method,
        next_warp, next_group, next_number, events, player_name, joypad_disable, serial_status;
    static Gen2Ram of(const std::string& game) {
        if (game == "pokecrystal")
            return {0xC4A0, 0xDCB5, 0xDCB6, 0xDCB7, 0xDCB8, 0xD4DE, 0xDCD7, 0xD22D, 0xD043, 0xD432, 0xFF9F,
                    0xD146, 0xD147, 0xD148, 0xDA72, 0xD47D, 0xCFBE, 0xFFCB};
        return {0xC3A0, 0xDA00, 0xDA01, 0xDA02, 0xDA03, 0xD205, 0xDA22, 0xD116, 0xCF2E, 0xD159, 0xFFA1,
                0xD043, 0xD044, 0xD045, 0xD7B7, 0xD1A3, 0xD8BA, 0xFFCD};
    }
};

// Maps of the Cable Club group (the same in all three).
enum : uint8_t { kCableClub = 20, kPokecenter2F = 1, kTradeCenter2 = 2, kColosseum2 = 3 };
enum : uint8_t { kFaceDown = 0x00, kFaceUp = 0x04, kFaceLeft = 0x08, kFaceRight = 0x0C };

class Gen2Player : public Player {
public:
    Gen2Player(Game& game, const std::string& game_id, uint32_t seed)
        : Player(game, game_id, seed, Gen2Ram::of(game_id).tiles), r2(Gen2Ram::of(game_id)), m_game2(game) {}

    const Gen2Ram r2;

    void set_room(bool battle) { m_battle = battle; }

    // At its console with no link (the game gave up waiting for the other one): checked not to be
    // linking (buttons back with the player, and no transfer of its own clock under way on the
    // serial port; a game on the other one's clock keeps its port armed while it stands), read
    // twice a few frames apart; noted with the screen and the link state, then pressed again (with
    // the other side when the check meets them).
    void press_console_again(const std::array<std::string, 18>& s) {
        uint8_t lock = 0, sc = 0;
        for (int k = 0; k < 2; k++) {
            if (k) wait_frames(5);
            lock = byte(r2.joypad_disable);
            sc = byte(0xFF02);
            check2(lock == 0 && (sc & 0x81) != 0x81, "a press again at the console while the game is still linking");
        }
        represses++;
        if (note) {
            char st[96];
            snprintf(st, sizeof st, "stands at the console with no link (joypad lock %02X, SC %02X)", lock, sc);
            std::string text = st + where();
            for (const auto& row : s) text += "\n    |" + row + "|";
            note(text);
        }
        if (console_again) console_again(); // both press again together
        else use_console();
        if (note) note("pressed A at the console again");
    }
    // What the player does when it stands at the console with no link: the check meets the other
    // side there and both press A again. Empty: press again alone.
    std::function<void()> console_again;
    int represses = 0; // presses again at the console
    bool map_is(uint8_t number) {
        const auto m = bytes(r2.map_group, 2);
        return m[0] == kCableClub && m[1] == number;
    }
    bool still() { return byte(r2.walking) == 0xFF && byte(r2.joypad_disable) == 0; }

    // From power on to standing on the second floor, after CONTINUE and the save's information.
    void boot() {
        to_continue();
        int calm = 0;
        wait2(90, "the Pokemon Center after CONTINUE", [&] {
            const auto s = screen();
            if (has(s, "BADGES") || has(s, "CONTINUE") || has(s, "PLAYER")) {
                calm = 0;
                tap(kA);
                wait_frames(30);
            } else {
                calm = map_is(kPokecenter2F) && still() ? calm + 1 : 0;
                wait_frames(20);
            }
            return calm >= 4;
        });
        check2(byte(r2.party) > 0, "no Pokemon in the party");
    }
    void boot_after_leaving() {}

    // In front of the trade (5,3) or battle (9,3) receptionist, facing her.
    void walk_to_counter() {
        m_stage = Stage::Walk;
        walk_to(m_battle ? 9 : 5, 3);
        face(kUp, kFaceUp);
    }

    // Talks to her until both enter the room. False: she sent the player away (said says why).
    bool talk_at_counter(std::string* said = nullptr) {
        m_stage = Stage::Counter;
        const uint8_t room = m_battle ? kColosseum2 : kTradeCenter2;
        bool asked = false;
        bool ok = false;
        wait2(240, "the Cable Club room", [&] {
            if (map_is(room)) {
                ok = true;
                return true;
            }
            const auto s = screen();
            for (const char* end : {"not ready", "inactivity", "come again", "past", "different"}) {
                if (!has(s, end)) continue;
                if (said) *said = end;
                // Close the text and stand again.
                wait2(30, "the end of her words", [&] {
                    const auto t = screen();
                    if (map_is(kPokecenter2F) && still() && !arrow2(t) && !has(t, end)) return true;
                    tap(kB);
                    wait_frames(10);
                    return false;
                });
                return true;
            }
            if (has(s, "YES") && has(s, "NO")) {
                tap(cursor_at2(s, "NO") ? kUp : kA);
                if (!asked) m_stage = Stage::Menu;
                asked = true;
            } else if (arrow2(s) || (asked && text_box(s))) { // the arrow blinks: a box after the question is pressed on too
                tap(kA);
                wait_frames(20);
            } else if (!asked && map_is(kPokecenter2F) && still()) {
                tap(kA); // talk to her
                wait_frames(10);
            } else {
                wait_frames(3);
            }
            return false;
        });
        wait_frames(40);
        return ok;
    }
    void choose_room(bool) {}

    // Walks to the own seat and uses the console. Returns once the link starts.
    void sit_down() {
        go_to_seat();
        use_console();
    }
    // To the own seat, facing the console.
    void go_to_seat() {
        m_stage = Stage::Room;
        wait2(30, "standing in the room", [&] { return still(); });
        // The partner's sprite stands on the left seat when this game follows the other's clock.
        const bool left_seat = byte(r2.serial_status) != 1;
        const uint8_t seat_x = left_seat ? 3 : 6;
        walk_to(seat_x, 4);
        face(left_seat ? kRight : kLeft, left_seat ? kFaceRight : kFaceLeft);
    }
    // A at the console, until the link starts ("PLEASE WAIT"). The game waits for the other one
    // only so long (about 13 s for the game that drives the clock): two players who sit down far
    // apart in time must press again together.
    void use_console() {
        wait2(60, "the console", [&] {
            const auto s = screen();
            if (has(s, "PLEASE WAIT") || at_trade_screen2(s) || byte(r2.battle_mode) != 0) return true;
            if (still() && !arrow2(s)) tap(kA);
            else if (arrow2(s)) tap(kA);
            else wait_frames(3);
            return false;
        });
        m_stage = Stage::Block;
    }

    static bool at_trade_screen2(const std::array<std::string, 18>& s) {
        // Both parties listed (own above, the friend's below) and CANCEL under them (Crystal: in the corner).
        return (s[16].compare(2, 6, "CANCEL") == 0 || s[17].compare(10, 6, "CANCEL") == 0) && s[1].find_first_not_of("# >") != std::string::npos &&
               s[9].find_first_not_of("# >") != std::string::npos;
    }
    static bool any_text(const std::array<std::string, 18>& s) {
        for (const auto& row : s) {
            int run = 0;
            for (char c : row) {
                run = std::isalpha((unsigned char)c) ? run + 1 : 0;
                if (run >= 3) return true;
            }
        }
        return false;
    }
    void wait_for_trade_screen() {
        int idle = 0;
        wait2(120, "the trade screen", [&] {
            const auto s = screen();
            if (at_trade_screen2(s)) return true;
            // Standing in the room with no text: the press at the console did not start the
            // session (or the other game gave up waiting for it). Press A at the console again.
            if (!any_text(s) && still()) {
                if (++idle >= 100) {
                    idle = 0;
                    press_console_again(s);
                    return false;
                }
            } else {
                idle = 0;
            }
            wait_frames(3);
            return false;
        });
        m_stage = Stage::Select;
    }

    // Trades the first Pokémon. Returns at the next trade screen.
    void trade() {
        bool completed = false;
        wait2(300, "the end of the trade", [&] {
            const auto s = screen();
            if (has(s, "Trade completed!")) {
                completed = true;
                m_stage = Stage::Block;
                wait_frames(4);
                return false;
            }
            if (has(s, "canceled")) throw std::runtime_error("the trade was cancelled");
            int menu = -1;
            for (int y = 0; y < 18; y++)
                if (s[y].find("STATS     TRADE") != std::string::npos) menu = y;
            if (completed) {
                if (at_trade_screen2(s)) return true;
                if (arrow2(s)) tap(kA);
                else wait_frames(4);
            } else if (has(s, "EXP POINTS") || (has(s, "ITEM") && has(s, "MOVE"))) {
                tap(kB); // a press that landed on STATS: back to the menu
            } else if (menu >= 0) {
                const size_t p = s[menu].find("TRADE", s[menu].find("STATS") + 5);
                tap(p != std::string::npos && p > 0 && s[menu][p - 1] == '>' ? kA : kRight);
            } else if (cursor_at2(s, "TRADE")) {
                tap(kA);
                m_stage = Stage::Animation;
            } else if (cursor_at2(s, "CANCEL") && has(s, "for")) {
                tap(kUp);
            } else if (at_trade_screen2(s)) {
                tap(kA);
            } else if (arrow2(s)) {
                tap(kA);
            } else {
                wait_frames(4);
            }
            return false;
        });
        m_stage = Stage::Done;
    }

    // One battle with the first move each turn. 1 won, -1 lost, 0 draw, back in the room.
    int battle(const std::function<void()>& turn) {
        int idle = 0;
        wait2(120, "the start of the battle", [&] {
            if (byte(r2.battle_mode) != 0) return true;
            const auto s = screen();
            // Standing at the console with no text: the game gave up waiting for the other one
            // (it waits about as long as a person would; the other was still walking to its
            // seat). A person presses A at the console again, and so does the player.
            if (!any_text(s) && !arrow2(s) && map_is(kColosseum2) && still()) {
                if (++idle >= 100) {
                    idle = 0;
                    press_console_again(s);
                    return false;
                }
            } else {
                idle = 0;
            }
            if (arrow2(s)) tap(kA);
            else wait_frames(4);
            return false;
        });
        m_stage = Stage::Battle;
        int result = 2;
        bool asked = false;
        wait2(900, "the end of the battle", [&] {
            const auto s = screen();
            if (has(s, "YOU WIN")) result = 1;
            else if (has(s, "YOU LOSE")) result = -1;
            else if (has(s, "  DRAW")) result = 0;
            else if (has(s, "RECORD") && has(s, "TOTAL")) {
                // The link record after the battle: the totals of a save with no earlier link battles.
                unsigned w = 0, l = 0, d = 0;
                if (sscanf(s[4].c_str(), "%u %u %u", &w, &l, &d) == 3) result = w ? 1 : l ? -1 : 0;
            }
            if (result == 1 || result == -1 || result == 0) {
                // The game takes the players back to the second floor after the link.
                // Back in the room (the console ends the link), or downstairs.
                if (byte(r2.battle_mode) == 0 && (map_is(kColosseum2) || map_is(kPokecenter2F)) && still() && !text_box(s) &&
                    !has(s, "RECORD"))
                    return true;
                tap(kB); // past the record and the receptionist's goodbye (B never starts a talk)
                wait_frames(20);
            } else if (has(s, "Which") && has(s, "CANCEL")) {
                // A Pokémon fainted: the next one that can still fight.
                int cursor = -1, want = -1;
                for (int y = 0; y + 1 < 12; y += 2) {
                    if (s[y + 1][1] == '>' || s[y + 1][0] == '>') cursor = y + 1;
                    const bool mon = s[y + 1].find_first_not_of(" >") != std::string::npos && s[y + 1].find("CANCEL") == std::string::npos;
                    if (want < 0 && mon && s[y + 2].find("FNT") == std::string::npos) want = y + 1;
                }
                if (want < 0 || cursor < 0) wait_frames(4);
                else if (cursor != want) tap(cursor < want ? kDown : kUp);
                else tap(kA);
                wait_frames(10);
            } else if (has(s, "SWITCH") && has(s, "STATS")) {
                tap(kA);
                wait_frames(10);
            } else if (has(s, "TYPE/")) {
                tap(kA);
                asked = false;
            } else if (has(s, "FIGHT")) {
                if (battle_start_only) {
                    result = 3;
                    return true;
                }
                if (!asked) {
                    asked = true;
                    m_turns2++;
                    turn();
                }
                tap(cursor_at2(s, "FIGHT") ? kA : kUp);
            } else if (arrow2(s) || (has(s, "YES") && has(s, "NO"))) {
                tap(kA);
            } else {
                wait_frames(4);
            }
            return false;
        });
        wait_frames(60);
        m_stage = Stage::Done;
        return result;
    }

    // CANCEL on the trade screen (both players): the game ends the link and walks the player out
    // to the second floor, where the receptionist says goodbye.
    void leave_room() {
        bool chosen = false;
        wait2(180, "the second floor after CANCEL", [&] {
            const auto s = screen();
            const bool left = s[16].compare(2, 6, "CANCEL") == 0, corner = s[17].compare(10, 6, "CANCEL") == 0; // (corner: Crystal)
            if ((map_is(kPokecenter2F) || (chosen && map_is(kTradeCenter2))) && still() && !text_box(s) && !left && !corner) return true;
            if (left || corner) {
                if ((left ? s[16][1] : s[17][9]) == '>') {
                    tap(kA);
                    chosen = true;
                } else if (!chosen) {
                    tap(kDown);
                } else {
                    wait_frames(4);
                }
            } else if (arrow2(s) || (has(s, "YES") && has(s, "NO"))) {
                tap(kA);
            } else {
                wait_frames(4);
            }
            return false;
        });
        // The link ends at the console; the door is below the seats.
        if (map_is(kTradeCenter2)) {
            walk_to(byte(r2.x) < 5 ? 4 : 5, 6);
            m_game2.hold(kDown);
            wait2(15, "the door", [&] { return map_is(kPokecenter2F); });
            m_game2.hold(0);
        }
        wait2(60, "the second floor", [&] {
            if (map_is(kPokecenter2F) && still() && !text_box(screen())) return true;
            tap(kB);
            wait_frames(20);
            return false;
        });
        wait_frames(60);
    }

    void save_game() {
        wait2(30, "the START menu", [&] {
            const auto s = screen();
            if (has(s, "SAVE") && has(s, "EXIT")) return true;
            tap(kStart);
            wait_frames(20);
            return false;
        });
        wait2(30, "SAVE in the START menu", [&] {
            const auto s = screen();
            if (has(s, "save the game?") || (has(s, "YES") && has(s, "NO"))) return true;
            int want = -1, at = -1;
            for (int y = 0; y < 18; y++) {
                if (s[y].find("SAVE") != std::string::npos) want = y;
                if (s[y].find('>') != std::string::npos) at = y;
            }
            if (want < 0 || at < 0) wait_frames(4);
            else if (at != want) tap(at < want ? kDown : kUp);
            else tap(kA);
            return false;
        });
        bool saved = false;
        wait2(60, "the end of saving", [&] {
            const auto s = screen();
            if (has(s, "saved") && has(s, "the game.")) saved = true;
            if (saved) return true;
            if ((has(s, "YES") && has(s, "NO")) || arrow2(s)) tap(kA);
            else wait_frames(4);
            return false;
        });
        wait_frames(90);
        for (int i = 0; i < 4; i++) {
            tap(kB);
            wait_frames(10);
        }
    }

    // Walks there around what stands in the way (tables, people): along x first, else along y.
    void walk_to(uint8_t want_x, uint8_t want_y) {
        for (int moves = 0; moves < 60; moves++) {
            const uint8_t x = byte(r2.x), y = byte(r2.y);
            if (x == want_x && y == want_y) return;
            const uint32_t along_x = x < want_x ? kRight : kLeft, along_y = y < want_y ? kDown : kUp;
            if (x != want_x && try_step(along_x)) continue;
            if (y != want_y && try_step(along_y)) continue;
            // Blocked both ways: side-step.
            if (x == want_x) {
                if (!try_step(kRight)) try_step(kLeft);
            } else if (!try_step(along_y == kUp ? kDown : kUp)) {
                try_step(along_y);
            }
        }
        throw std::runtime_error("cannot walk to " + std::to_string(want_x) + "," + std::to_string(want_y) + where());
    }
    // One tile; false when something stands in the way for a second and a half.
    bool try_step(uint32_t direction) {
        const uint8_t x = byte(r2.x), y = byte(r2.y);
        m_game2.hold(direction);
        const auto end = Clock::now() + std::chrono::milliseconds(1500);
        bool moved = false;
        while (!(moved = byte(r2.x) != x || byte(r2.y) != y) && Clock::now() < end) {
        }
        m_game2.hold(0);
        wait2(10, "the end of a step", [&] { return byte(r2.walking) == 0xFF; });
        wait_frames(3);
        return moved;
    }
    // One tile; waits while someone stands in the way.
    void step(uint32_t direction) {
        for (int i = 0; i < 20; i++)
            if (try_step(direction)) return;
        throw std::runtime_error("blocked" + where());
    }
    void face(uint32_t direction, uint8_t facing) {
        if ((byte(r2.direction) & 0x0C) == facing) return;
        m_game2.hold(direction);
        wait2(15, "turning round", [&] { return (byte(r2.direction) & 0x0C) == facing; });
        m_game2.hold(0);
        wait_frames(16);
    }

    int turns2() const { return m_turns2; }
    std::string where() {
        const auto m = bytes(r2.map_group, 4);
        char b[96];
        snprintf(b, sizeof b, " (map %u.%u at %u,%u, walking %02X, joypad %02X, battle %02X, link %02X)", m[0], m[1], m[3],
                 m[2], byte(r2.walking), byte(r2.joypad_disable), byte(r2.battle_mode), byte(r2.serial_status));
        return b;
    }

    template <class F> void wait2(int seconds, const char* what, F&& done) {
        const auto end = Clock::now() + std::chrono::seconds(seconds);
        start_wait();
        while (!done()) {
            check_stop();
            if (Clock::now() - m_seen_at > std::chrono::seconds(kStuckSeconds))
                throw std::runtime_error(std::string("nothing changed on the screen for ") + std::to_string(kStuckSeconds) +
                                         " s: " + what + where() + "\n" + last_screen());
            if (Clock::now() > end)
                throw std::runtime_error(std::string("not reached in ") + std::to_string(seconds) + " s: " + what + where() +
                                         "\n" + last_screen());
        }
    }
    static void check2(bool ok, const char* what) {
        if (!ok) throw std::runtime_error(what);
    }
    static bool text_box(const std::array<std::string, 18>& s) {
        return s[12].find_first_not_of('#') == std::string::npos && s[17].find_first_not_of('#') == std::string::npos &&
               s[14][0] == '#' && s[14][19] == '#' && s[14].find_first_not_of("# ") != std::string::npos;
    }
    static bool arrow2(const std::array<std::string, 18>& s) { return s[16][18] == 'v' || s[17][18] == 'v'; }
    static bool cursor_at2(const std::array<std::string, 18>& s, const char* label) {
        return has(s, (std::string(">") + label).c_str());
    }

private:
    bool m_battle = false;
    int m_turns2 = 0;
    Game& m_game2;
};

} // namespace linkplay
