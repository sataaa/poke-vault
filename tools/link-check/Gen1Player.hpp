// Plays Red, Blue and Yellow through the Cable Club without a person. It looks
// at the game before each button press (the text on the screen and a few RAM
// values), so it does not depend on frame timing. Every wait has a time limit;
// a failure carries the screen it happened on.
//
// Starts from a save that stands in the Viridian Pokémon Center with at least
// one Pokémon and the Pokédex. C++17, used by tools/link-check and tools/pvprobe.
#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace linkplay {

using Clock = std::chrono::steady_clock;

// One running game. Buttons are the protocol's pad bits.
struct Game {
    virtual ~Game() = default;
    virtual bool read(uint32_t address, uint32_t length, std::vector<uint8_t>* out) = 0; // WRAM and HRAM
    virtual void hold(uint32_t buttons) = 0;
    virtual uint64_t frame() = 0; // number of the last picture
};

enum : uint32_t { kA = 1, kB = 2, kSelect = 4, kStart = 8, kRight = 16, kLeft = 32, kUp = 64, kDown = 128 };

// Addresses (pret symbols). Yellow's wD... ones are one lower than Red's and Blue's.
struct Ram {
    uint32_t walk_counter, enemy_hp, battle_hp, in_battle, link_state, name, party, map, y, x, enemy_name, enemy_party, random;
    static Ram of(const std::string& game) {
        const uint32_t d = game == "pokeyellow" ? 1 : 0;
        return {0xCFC5 - d, 0xCFE6 - d, 0xD015 - d, 0xD057 - d, 0xD12B - d, 0xD158 - d,
                0xD163 - d, 0xD35E - d, 0xD361 - d, 0xD362 - d, 0xD887 - d, 0xD89C - d, 0xD148 - d};
    }
};
constexpr uint32_t kTileMap = 0xC3A0, kFacing = 0xC109;
constexpr uint32_t kSerialStatus = 0xFFAA;  // 1: follows the other game's clock, 2: drives it, 0xFF: no link
constexpr uint32_t kSerialReceived = 0xFFAD;
constexpr uint32_t kPartyBytes = 404; // count, species, 6 x 44 bytes, 6 OT names, 6 nicknames
constexpr uint32_t kNameBytes = 11;
enum : uint8_t { kMapPokecenter = 0x29, kMapTradeCenter = 0xEF, kMapColosseum = 0xF0 };

// Both players of a pair meet here and swap what they know.
class Meeting {
public:
    // Returns what the other player brought. Throws when it does not come.
    std::vector<uint8_t> meet(int side, std::vector<uint8_t> mine, int seconds, const char* what) {
        std::unique_lock<std::mutex> lock(m_mutex);
        const uint64_t round = m_round[side]++;
        m_brought[side][round % 2] = std::move(mine);
        m_cv.notify_all();
        const auto end = Clock::now() + std::chrono::seconds(seconds);
        while (m_round[1 - side] <= round) {
            if (m_cancelled) throw std::runtime_error("the other player stopped");
            if (m_cv.wait_until(lock, end) == std::cv_status::timeout && m_round[1 - side] <= round)
                throw std::runtime_error(std::string("the other game never came to: ") + what);
        }
        return m_brought[1 - side][round % 2];
    }
    // A meeting of its own kind (`key`), counted apart from the others: a side that never comes
    // to one cannot shift the meetings after it. Throws when the other one does not come.
    void meet_keyed(int side, const std::string& key, int seconds, const char* what) {
        std::unique_lock<std::mutex> lock(m_mutex);
        auto& rounds = m_keyed[key];
        const uint64_t round = rounds[side]++;
        m_cv.notify_all();
        const auto end = Clock::now() + std::chrono::seconds(seconds);
        while (rounds[1 - side] <= round) {
            if (m_cancelled) throw std::runtime_error("the other player stopped");
            if (m_cv.wait_until(lock, end) == std::cv_status::timeout && rounds[1 - side] <= round)
                throw std::runtime_error(std::string("the other game never came to: ") + what);
        }
    }
    // How often each side came to the meetings of that kind.
    std::array<uint64_t, 2> keyed_count(const std::string& key) {
        std::lock_guard<std::mutex> lock(m_mutex);
        const auto it = m_keyed.find(key);
        return it == m_keyed.end() ? std::array<uint64_t, 2>{0, 0} : it->second;
    }
    void cancel() {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_cancelled = true;
        m_cv.notify_all();
    }

private:
    std::mutex m_mutex;
    std::condition_variable m_cv;
    std::map<std::string, std::array<uint64_t, 2>> m_keyed;
    uint64_t m_round[2] = {0, 0};
    std::vector<uint8_t> m_brought[2][2];
    bool m_cancelled = false;
};

enum class Stage { Boot, Walk, Counter, Menu, Room, Block, Select, Animation, Battle, Done };

struct Interrupted : std::runtime_error { // stop() was called
    Interrupted() : std::runtime_error("interrupted") {}
};

class Player {
public:
    // battle() returns 3 as soon as the first FIGHT menu shows (the battle started), without fighting.
    bool battle_start_only = false;
    // Says what the player did of its own accord (for the marks of a check); may be empty.
    std::function<void(const std::string&)> note;
    Player(Game& game, const std::string& game_id, uint32_t seed, uint32_t tiles = kTileMap)
        : m_game(game), ram(Ram::of(game_id)), m_tiles(tiles), m_rng(seed) {}

    // --- reading the game

    uint8_t byte(uint32_t address) { return bytes(address, 1)[0]; }
    std::vector<uint8_t> bytes(uint32_t address, uint32_t length) {
        check_stop();
        // A read may go unanswered while the emulator waits a moment on the link (a reconnect after
        // a new cable); one that stays unanswered for 2 s is a stall, which the checks never allow.
        std::vector<uint8_t> v;
        const auto until = Clock::now() + std::chrono::seconds(2);
        while (!m_game.read(address, length, &v) || v.size() != length) {
            check_stop();
            if (Clock::now() > until) throw std::runtime_error("the game's memory cannot be read (no answer for 2 s)");
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        return v;
    }
    // The screen as 18 rows of 20 characters. '>' is the menu cursor, 'v' the "press A" arrow.
    std::array<std::string, 18> screen() {
        const std::vector<uint8_t> t = bytes(m_tiles, 360);
        std::array<std::string, 18> rows;
        for (int y = 0; y < 18; y++)
            for (int x = 0; x < 20; x++) rows[y] += letter(t[y * 20 + x]);
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_last = rows;
        }
        if (rows != m_seen) {
            m_seen = rows;
            m_seen_at = Clock::now();
        }
        return rows;
    }
    // A wait fails early once the screen has not changed for this long: the game is stuck, and
    // the wait's own limit would only add minutes to the run.
    static constexpr int kStuckSeconds = 45;
    void start_wait() { m_seen_at = Clock::now(); }
    void check_stuck(const char* what) {
        if (Clock::now() - m_seen_at > std::chrono::seconds(kStuckSeconds))
            throw std::runtime_error(std::string("nothing changed on the screen for ") + std::to_string(kStuckSeconds) +
                                     " s: " + what);
    }
    std::string last_screen() {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::string s;
        for (const auto& r : m_last) s += "    |" + r + "|\n";
        return s;
    }
    static bool has(const std::array<std::string, 18>& s, const char* text) {
        for (const auto& r : s)
            if (r.find(text) != std::string::npos) return true;
        return false;
    }
    Stage stage() const { return m_stage; }
    int turns() const { return m_turns; }
    // Makes the player give up at its next look at the game.
    void stop() { m_stop = true; }

    // --- time and buttons

    void wait_frames(int n) {
        const uint64_t until = m_game.frame() + (uint64_t)n;
        const auto limit = Clock::now() + std::chrono::milliseconds(5000 + n * 40);
        while (m_game.frame() < until) {
            check_stop();
            if (Clock::now() > limit) throw std::runtime_error("the game stopped showing frames");
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
    void tap(uint32_t buttons) {
        m_game.hold(buttons);
        wait_frames(5 + (int)(m_rng() % 4));
        m_game.hold(0);
        wait_frames(7 + (int)(m_rng() % 4));
    }
    int random(int below) { return below > 0 ? (int)(m_rng() % (uint32_t)below) : 0; }

    // --- what a person does

    // From power on to standing in the Pokémon Center.
    void boot() {
        m_stage = Stage::Boot;
        to_continue();
        bool info = false;
        until(60, "the saved game", [&] {
            const auto s = screen();
            if (has(s, "BADGES")) info = true;
            else if (info) return true;
            if (info || has(s, "CONTINUE")) tap(kA);
            return false;
        });
        until(20, "the Pokemon Center", [&] { return byte(ram.map) == kMapPokecenter && byte(ram.party) > 0; });
        wait_frames(90);
    }
    void to_continue() {
        until(30, "the first pictures", [&] {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            return m_game.frame() > 30;
        });
        until(90, "the CONTINUE menu", [&] {
            const auto s = screen();
            if (has(s, "CONTINUE") && has(s, "NEW GAME")) return true;
            tap(kStart);
            return false;
        });
    }

    void walk_to_counter() {
        m_stage = Stage::Walk;
        while (byte(ram.y) < 4) step(kDown);
        while (byte(ram.x) < 11) step(kRight); // a man walks up and down at x = 10: step() waits for him
        while (byte(ram.y) > 3) step(kUp);
        face(kUp, 4);
    }

    // Talks to the receptionist until her menu is there. False: she closed the link.
    bool talk_at_counter(std::string* said = nullptr) {
        m_stage = Stage::Counter;
        until(20, "the receptionist", [&] {
            if (has(screen(), "Welcome to the")) return true;
            tap(kA);
            return false;
        });
        bool ok = false;
        until(120, "the Cable Club menu", [&] {
            const auto s = screen();
            for (const char* end : {"reserved for 2", "inactivity", "come again", "preparations"}) {
                if (!has(s, end)) continue;
                if (said) *said = end;
                return true;
            }
            if (cursor_at(s, "TRADE CENTER") || cursor_at(s, "COLOSSEUM")) {
                ok = true;
                return true;
            }
            if (has(s, "YES") && has(s, "NO")) tap(cursor_at(s, "NO") ? kUp : kA);
            else if (arrow(s)) tap(kA);
            else wait_frames(3);
            return false;
        });
        return ok;
    }

    void choose_room(bool battle) {
        m_stage = Stage::Menu;
        const char* label = battle ? "COLOSSEUM" : "TRADE CENTER";
        const uint8_t map = battle ? kMapColosseum : kMapTradeCenter;
        until(60, "the Cable Club room", [&] {
            if (byte(ram.map) == map) return true;
            const auto s = screen();
            int want = -1, at = -1;
            for (int y = 0; y < 18; y++) {
                // The label alone: Yellow also has a COLOSSEUM2.
                const size_t p = s[y].find(label);
                if (p != std::string::npos && want < 0) want = y;
                if (s[y][6] == '>') at = y;
            }
            if (want < 0 || at < 0) wait_frames(4);
            else if (at != want) tap(at < want ? kDown : kUp);
            else tap(kA);
            return false;
        });
        wait_frames(60);
    }

    // Uses the Game Boy on the table. Returns when the trade or battle data is being exchanged.
    void sit_down() {
        m_stage = Stage::Room;
        const bool left = byte(ram.x) < 5;
        face(left ? kRight : kLeft, left ? 0x0C : 0x08);
        until(30, "the Game Boy on the table", [&] {
            if (byte(ram.link_state) >= 2) return true;
            tap(kA);
            return false;
        });
        until(30, "PLEASE WAIT!", [&] {
            const auto s = screen();
            if (has(s, "PLEASE WAIT!")) return true;
            if (arrow(s)) tap(kA);
            else wait_frames(2);
            return false;
        });
        m_stage = Stage::Block;
    }

    // The trade screen with both parties.
    void wait_for_trade_screen() {
        until(90, "the trade screen", [&] {
            if (at_trade_screen(screen())) return true;
            wait_frames(3);
            return false;
        });
        m_stage = Stage::Select;
    }
    static bool at_trade_screen(const std::array<std::string, 18>& s) {
        return s[16].compare(2, 6, "CANCEL") == 0 && s[1][1] == '>' && s[9][2] != ' ';
    }

    // Trades the first Pokémon. Returns at the next trade screen.
    void trade() {
        bool completed = false;
        until(240, "the end of the trade", [&] {
            const auto s = screen();
            if (has(s, "Trade completed!")) {
                completed = true;
                m_stage = Stage::Block; // the parties are exchanged again
                wait_frames(4);
                return false;
            }
            if (has(s, "canceled")) throw std::runtime_error("the trade was cancelled");
            if (completed) {
                if (at_trade_screen(s)) return true;
                wait_frames(4);
            } else if ((has(s, "ATTACK") && has(s, "DEFENSE")) || has(s, "EXP POINTS")) {
                tap(kB); // a press that landed on STATS: through its two pages, back to the menu
            } else if (s[16].find("STATS     TRADE") != std::string::npos) {
                tap(s[16][11] == '>' ? kA : kRight);
            } else if (cursor_at(s, "TRADE")) {
                tap(kA);
                m_stage = Stage::Animation;
            } else if (cursor_at(s, "CANCEL") && has(s, "traded")) {
                tap(kUp);
            } else if (at_trade_screen(s)) {
                tap(kA);
            } else if (arrow(s)) {
                tap(kA);
            } else {
                wait_frames(4);
            }
            return false;
        });
        m_stage = Stage::Done;
    }

    // One battle, always the first move. `turn` runs once at each FIGHT menu.
    // Returns 1 won, -1 lost, 0 draw, back in the Colosseum.
    int battle(const std::function<void()>& turn) {
        until(120, "the start of the battle", [&] {
            if (byte(ram.in_battle) != 0) return true;
            wait_frames(4);
            return false;
        });
        m_stage = Stage::Battle;
        int result = 2;
        bool asked = false;
        until(900, "the end of the battle", [&] {
            const auto s = screen();
            if (has(s, "YOU WIN")) result = 1;
            else if (has(s, "YOU LOSE")) result = -1;
            else if (has(s, " DRAW ")) result = 0;
            if (result == 1 || result == -1 || result == 0) {
                if (byte(ram.in_battle) == 0 && byte(ram.map) == kMapColosseum && byte(ram.link_state) == 1) return true;
                wait_frames(6);
            } else if (has(s, "TYPE/")) { // the list of moves
                tap(kA);
                asked = false;
            } else if (has(s, "FIGHT")) {
                if (battle_start_only) {
                    result = 3;
                    return true;
                }
                if (!asked) {
                    asked = true;
                    m_turns++;
                    turn();
                }
                tap(cursor_at(s, "FIGHT") ? kA : kUp);
            } else if (arrow(s)) {
                tap(kA);
            } else {
                wait_frames(4);
            }
            return false;
        });
        wait_frames(120);
        m_stage = Stage::Done;
        return result;
    }

    // Leaves the trade screen by CANCEL, which needs both players. Returns in the Trade Center.
    void cancel_trade() {
        bool chosen = false;
        until(90, "the Trade Center after CANCEL", [&] {
            const auto s = screen();
            if (!at_trade_screen(s) && s[16].compare(2, 6, "CANCEL") != 0 && byte(ram.map) == kMapTradeCenter &&
                byte(ram.link_state) == 1)
                return true;
            if (s[16].compare(2, 6, "CANCEL") != 0) wait_frames(4);
            else if (s[16][1] == '>') {
                tap(kA);
                chosen = true;
            } else if (!chosen) tap(kDown);
            else wait_frames(4);
            return false;
        });
        wait_frames(60);
        m_stage = Stage::Done;
    }
    // Nobody walks out of a Cable Club room: the games expect A+B+START+SELECT, which starts
    // them again (the trade has saved the party). Returns at the title screen.
    void soft_reset() {
        m_game.hold(kA | kB | kSelect | kStart);
        until(20, "the soft reset", [&] { return byte(ram.link_state) == 0 && byte(ram.map) == 0; });
        m_game.hold(0);
        m_stage = Stage::Boot;
        wait_frames(30);
    }

    void set_room(bool) {} // the first generation chooses the room at the counter
    // Out of a Cable Club room as the cartridge wants it (A+B+START+SELECT: the rooms have no door),
    // and back to the Pokémon Center.
    void leave_room() { soft_reset(); }
    void boot_after_leaving() { boot(); }

    // Opens the START menu and one of its items. `at` is text that only its screen shows.
    void start_menu(const char* item, const char* at) {
        until(20, "the START menu", [&] {
            const auto s = screen();
            if (has(s, "SAVE") && has(s, "EXIT")) return true;
            tap(kStart);
            wait_frames(10);
            return false;
        });
        choose(item);
        until(20, item, [&] {
            if (has(screen(), at)) return true;
            wait_frames(4);
            return false;
        });
        wait_frames(40);
    }
    void leave_menus() {
        for (int i = 0; i < 6; i++) { // B does nothing once they are closed
            tap(kB);
            wait_frames(25);
        }
    }
    // SAVE in the START menu.
    void save_game() {
        start_menu("SAVE", "Would you like to");
        bool saved = false;
        until(60, "the end of saving", [&] {
            const auto s = screen();
            if (has(s, "saved") && has(s, "the game!")) saved = true;
            if (saved) return !has(s, "the game!");
            if (has(s, "YES") && has(s, "NO")) tap(kA);
            else wait_frames(4);
            return false;
        });
        wait_frames(60);
    }

    // In the Viridian Pokémon Center: the menu of the Pokémon PC.
    void open_box_pc() {
        while (byte(ram.y) < 4) step(kDown);
        while (byte(ram.x) < 13) step(kRight);
        face(kUp, 4);
        until(30, "the Pokemon PC", [&] {
            const auto s = screen();
            if (has(s, "CHANGE BOX")) return true;
            if (cursor_at(s, "BILL") || cursor_at(s, "SOMEONE") || arrow(s) || !cursor(s)) tap(kA);
            else wait_frames(4);
            wait_frames(10);
            return false;
        });
    }
    // Saves the game, as CHANGE BOX always does. 1 to 12.
    void change_box(int box) {
        choose("CHANGE BOX");
        until(30, "the list of boxes", [&] {
            const auto s = screen();
            if (has(s, "BOX 5")) return true;
            if ((has(s, "YES") && has(s, "NO")) || arrow(s)) tap(kA);
            else wait_frames(4);
            return false;
        });
        choose(("BOX " + std::to_string(box)).c_str());
        until(30, "the end of changing the box", [&] {
            const auto s = screen();
            if (has(s, "SEE YA!") && !has(s, "BOX 5")) return true;
            if (arrow(s)) tap(kA);
            else wait_frames(4);
            return false;
        });
        wait_frames(90);
    }
    // Takes a Pokémon out of the box.
    void withdraw(const char* name) {
        const uint8_t before = byte(ram.party);
        choose("WITHDRAW");
        until(20, "the Pokemon in the box", [&] {
            if (has(screen(), name)) return true;
            wait_frames(4);
            return false;
        });
        choose(name);
        until(40, "the withdrawn Pokemon", [&] {
            const auto s = screen();
            if (byte(ram.party) == before + 1 && has(s, "SEE YA!") && !has(s, "STATS")) return true;
            if (cursor_at(s, "WITHDRAW") && has(s, "STATS")) tap(kA);
            else if (arrow(s)) tap(kA);
            else if (cursor_at(s, name) && byte(ram.party) == before) tap(kA); // the list did not listen yet
            else wait_frames(4);
            return false;
        });
        wait_frames(60);
    }

    // Goes on as someone would whose partner is gone: presses A now and then, and
    // in the Cable Club rooms turns to the Game Boy on the table first.
    void keep_trying() {
        for (;;) {
            const auto s = screen();
            const bool in_room = byte(ram.map) >= kMapTradeCenter && byte(ram.in_battle) == 0;
            // On the trade screen: back to the own list, then TRADE. Anything else only reads stats.
            if (s[16].find("STATS     TRADE") != std::string::npos) tap(kRight);
            else if (s[16].compare(2, 6, "CANCEL") == 0) tap(s[9][1] == '>' || s[11][1] == '>' ? kLeft : kB);
            else if (in_room) tap(byte(ram.x) < 5 ? kRight : kLeft);
            tap(kA);
            wait_frames(20);
        }
    }

private:
    Game& m_game;

public:
    const Ram ram;

protected:
    const uint32_t m_tiles;
    std::atomic<Stage> m_stage{Stage::Boot};

private:
    std::mt19937 m_rng;
    std::atomic<bool> m_stop{false};
    std::atomic<int> m_turns{0};
    std::mutex m_mutex;
    std::array<std::string, 18> m_last;
    std::array<std::string, 18> m_seen;

protected:
    Clock::time_point m_seen_at = Clock::now();

    void check_stop() {
        if (m_stop) throw Interrupted{};
    }
    template <class F> void until(int seconds, const char* what, F&& done) {
        const auto end = Clock::now() + std::chrono::seconds(seconds);
        start_wait();
        while (!done()) {
            check_stop();
            check_stuck(what);
            if (Clock::now() > end)
                throw std::runtime_error(std::string("not reached in ") + std::to_string(seconds) + " s: " + what);
        }
    }
    static char letter(uint8_t t) {
        if (t >= 0x80 && t <= 0x99) return (char)('A' + t - 0x80);
        if (t >= 0xA0 && t <= 0xB9) return (char)('a' + t - 0xA0);
        if (t >= 0xF6) return (char)('0' + t - 0xF6);
        switch (t) {
        case 0x7F: return ' ';
        case 0xE6: return '?';
        case 0xE7: return '!';
        case 0xE8: case 0xF2: return '.';
        case 0xF3: return '/';
        case 0xF4: return ',';
        case 0xE3: return '-';
        case 0xE0: return '\'';
        case 0x9C: return ':';
        case 0xED: return '>';
        case 0xEC: return '}'; // the cursor of a choice that was made
        case 0xEE: return 'v';
        default: return '#';
        }
    }
    static bool cursor_at(const std::array<std::string, 18>& s, const char* label) {
        const std::string with = std::string(">") + label;
        return has(s, with.c_str());
    }
    static bool arrow(const std::array<std::string, 18>& s) { return s[16][18] == 'v'; }
    static bool cursor(const std::array<std::string, 18>& s) { return has(s, ">"); }
    // Moves the cursor of a menu to the line that starts with this label and presses A.
    void choose(const char* label) {
        until(30, label, [&] {
            const auto s = screen();
            int want = -1, at = -1;
            size_t column = std::string::npos;
            for (int y = 0; y < 18; y++) {
                const size_t c = s[y].find('>');
                if (c == std::string::npos) continue;
                at = y; // the menu on top is drawn last, its cursor is the only one
                column = c;
            }
            for (int y = 0; at >= 0 && y < 18; y++) {
                const size_t p = s[y].find(label, column + 1);
                const size_t end = p + std::char_traits<char>::length(label);
                if (p != std::string::npos && p <= column + 2 && (end >= 20 || s[y][end] < '0' || s[y][end] > '9')) want = y;
            }
            if (at < 0) {
                wait_frames(4);
            } else if (want == at) {
                tap(kA);
                return true;
            } else {
                tap(want >= 0 && want < at ? kUp : kDown);
                wait_frames(8);
            }
            return false;
        });
    }

    // One tile. Waits while someone stands there.
    void step(uint32_t direction) {
        const uint8_t x = byte(ram.x), y = byte(ram.y);
        m_game.hold(direction);
        until(60, "the next step", [&] { return byte(ram.walk_counter) != 0 || byte(ram.x) != x || byte(ram.y) != y; });
        m_game.hold(0);
        until(10, "the end of a step", [&] { return byte(ram.walk_counter) == 0; });
        wait_frames(3);
    }
    // Only towards something solid: the player would walk otherwise. Holds the button until
    // the game has seen it. It looks every second or third frame, so short presses in a
    // steady rhythm can miss it again and again.
    void face(uint32_t direction, uint8_t facing) {
        if (byte(kFacing) == facing) return;
        m_game.hold(direction);
        until(15, "turning round", [&] { return byte(kFacing) == facing; });
        m_game.hold(0);
        wait_frames(16);
    }
};

} // namespace linkplay
