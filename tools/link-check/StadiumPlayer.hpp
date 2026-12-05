// Plays the battles of Pokémon Stadium (US 1.0) without a person. It reads the
// game's state from console memory and only presses buttons, so every battle is a
// real one at the normal speed. The numbers it plays by (moves, type chart) come
// from the player's own Game Boy ROM, which uses the same ones.
//
// Addresses and layouts: the pret/pokestadium decompilation.
#pragma once

#include <algorithm>
#include <array>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "pvproto.h"

namespace stadium {

constexpr uint32_t kFragments = 0x800A58F0; // address and size of each loaded part of the game
constexpr uint32_t kFragmentEntry = 0x32, kFragmentBattle = 0x33, kFragmentPick = 0x38, kFragmentBetween = 0x3B, kFragmentCount = 0x40;
constexpr uint32_t kGame = 0x800AE540;      // what is played, the teams, the result
constexpr uint32_t kControllers = 0x800A7320;

// Bits of Progress::flags, set when a series of battles is over.
enum : uint16_t { kOver = 1, kCupWon = 2, kChangeTeam = 0x20, kQuit = 0x40, kGymWon = 0x100, kCastleWon = 0x200, kOpenedNext = 0x400, kOther = 0x800 };

struct Progress {
    uint8_t mode = 0, round = 0, battle = 0, continues = 0; // mode: 1-6 cups, 7 Gym Leader Castle, 0 and 9 single battles
    uint16_t flags = 0;
    bool won = false; // the last battle
};

struct Mon {
    uint8_t dex = 0, status = 0, level = 0;
    uint16_t hp = 0, max_hp = 0, attack = 0, defense = 0, speed = 0, special = 0;
    std::array<uint8_t, 2> types{};
    std::array<uint8_t, 4> moves{}, pp{};
};

struct Rules { // from a Game Boy ROM
    struct Move { uint8_t effect = 0, power = 0, type = 0, accuracy = 0; };
    std::array<Move, 166> moves{};
    struct Match { uint8_t attacker, defender, tenths; };
    std::vector<Match> chart;

    bool load(const std::vector<uint8_t>& rom) {
        constexpr size_t table = 0x38000; // Pound: animation 1, no effect, power 40, Normal, 100%, 35 PP
        const std::array<uint8_t, 6> pound = {1, 0, 40, 0, 255, 35};
        if (rom.size() < 0x40000 || !std::equal(pound.begin(), pound.end(), rom.begin() + table)) return false;
        for (size_t i = 1; i < moves.size(); i++) {
            const uint8_t* m = &rom[table + (i - 1) * 6];
            moves[i] = {m[1], m[2], m[3], m[4]};
        }
        const std::array<uint8_t, 6> first = {0x15, 0x14, 20, 0x14, 0x16, 20}; // Water on Fire, Fire on Grass
        auto at = std::search(rom.begin(), rom.end(), first.begin(), first.end());
        for (; rom.end() - at >= 3 && *at != 0xFF; at += 3) chart.push_back({at[0], at[1], at[2]});
        return chart.size() > 50;
    }
    double against(uint8_t type, const Mon& m) const {
        double f = 1.0;
        for (const Match& c : chart)
            if (c.attacker == type && (c.defender == m.types[0] || (c.defender == m.types[1] && m.types[1] != m.types[0]))) f *= c.tenths / 10.0;
        return f;
    }
};

// What a move does to the enemy's HP on average, 0 when it is of no use now.
inline double expected_damage(const Rules& rules, const Mon& me, const Mon& foe, uint8_t move) {
    if (move == 0 || move >= rules.moves.size()) return 0;
    const Rules::Move& m = rules.moves[move];
    const double hit = m.accuracy / 255.0, type = rules.against(m.type, foe);
    const auto hp = [&](double d) { return std::min(d, (double)foe.hp); };
    if (m.effect == 0x29) { // a fixed number
        if (type == 0) return 0;
        const double d = move == 49 ? 20 : move == 82 ? 40 : move == 149 ? me.level * 0.75 : me.level;
        return hp(d) * hit;
    }
    if (m.effect == 0x28) return type == 0 ? 0 : foe.hp / 2.0 * hit; // Super Fang
    if (m.effect == 0x26) return type == 0 || me.speed < foe.speed ? 0 : foe.hp * 0.25; // one hit
    if (m.power < 2) return 0; // Counter and Bide too
    const bool special = m.type >= 0x14;
    const double attack = special ? me.special : me.attack, defense = std::max<double>(1, special ? foe.special : foe.defense);
    double d = ((2.0 * me.level / 5 + 2) * m.power * attack / defense / 50 + 2) * type * 0.925;
    if (m.type == me.types[0] || m.type == me.types[1]) d *= 1.5;
    if (type == 0) return 0;
    switch (m.effect) {
    case 0x07: return hp(d * 2) * hit * 0.4;                                    // Explosion: the last thing to do
    case 0x08: return (foe.status & 7) ? hp(d) * hit : 0;                       // Dream Eater
    case 0x1D: d *= 3; break;                                                   // 2 to 5 times
    case 0x27: case 0x2B: d *= 0.55; break;                                     // a turn to get ready
    case 0x2C: case 0x4D: d *= 2; break;                                        // twice
    case 0x2A: d *= 2; break;                                                   // holds the enemy
    case 0x50: if (d < foe.hp) d *= 0.6; break;                                 // Hyper Beam: a turn to rest
    case 0x30: d *= 0.9; break;                                                 // hurts the user
    }
    return hp(d) * hit;
}

inline double best_damage(const Rules& rules, const Mon& me, const Mon& foe) {
    double best = 0;
    for (int i = 0; i < 4; i++)
        if (me.pp[i] & 0x3F) best = std::max(best, expected_damage(rules, me, foe, me.moves[i]));
    return best;
}

// Above 0: `me` is likely to win against `foe`, below 0: to lose. -1 to 1.
inline double matchup(const Rules& rules, const Mon& me, const Mon& foe, double first_hit = 0) {
    const double mine = best_damage(rules, me, foe) / std::max(1, (int)foe.hp);
    const double theirs = best_damage(rules, foe, me) / std::max(1, (int)me.hp);
    const double turns_i_need = 1.0 / std::max(0.02, mine), turns_i_have = (1.0 - first_hit * theirs) / std::max(0.02, theirs);
    const double margin = turns_i_have - turns_i_need + (me.speed > foe.speed ? 0.5 : 0);
    return std::max(-1.0, std::min(1.0, margin / (turns_i_have + turns_i_need)));
}

class Player {
public:
    // read: console memory; press: hold buttons for some seconds; wait: false when the game has ended
    struct Console {
        std::function<bool(uint32_t address, uint32_t length, std::vector<uint8_t>*)> read;
        std::function<bool(uint32_t buttons, double seconds)> press;
        std::function<bool(double seconds)> wait;
        std::function<double()> seconds;
        std::function<void(const std::string&)> log;
        std::function<void(const std::string&)> picture;
    };
    Player(Console console, Rules rules) : c(std::move(console)), r(std::move(rules)) {}

    bool progress(Progress* p) {
        std::vector<uint8_t> a, b, won;
        if (!c.read(kGame, 4, &a) || !c.read(kGame + 0x11F0, 8, &b) || !c.read(kGame + 0x1194 + 0x1C, 1, &won)) return false;
        *p = {a[0], a[2], a[3], b[3], (uint16_t)(b[6] << 8 | b[7]), won[0] == 1};
        return true;
    }
    // Address of a loaded part of the game, 0 when it is not loaded.
    uint32_t fragment(uint32_t id) {
        std::vector<uint8_t> v;
        if (!c.read(kFragments + id * 8, 4, &v)) return 0;
        return be32(v, 0);
    }
    std::string loaded() {
        std::vector<uint8_t> v;
        std::string out;
        if (!c.read(kFragments, kFragmentCount * 8, &v)) return "?";
        for (uint32_t id = 0; id < kFragmentCount; id++) {
            char buf[8];
            snprintf(buf, sizeof buf, " %02X", id);
            if (be32(v, id * 8)) out += buf;
        }
        return out;
    }

    // On the list of the team entry: puts the cursor on the Pokémon at this place (1 is the first) and
    // takes it. The list has three columns and shows four rows.
    bool enter(int place) {
        const int row = (place - 1) / 3, column = (place - 1) % 3;
        for (int i = 0; i < 120; i++) {
            const uint32_t base = fragment(kFragmentEntry);
            std::vector<uint8_t> v;
            if (base == 0 || !c.read(base + 0x168A6, 10, &v)) return false;
            const int at_row = v[0] + be16(v, 8), at_column = be16(v, 6);
            if (at_row == row && at_column == column)
                return c.press(PV_PAD_A, 0.15) && c.wait(1.5) && c.press(PV_PAD_A, 0.15) && c.wait(1.5); // Enter: Yes
            const uint32_t key = at_row != row ? (at_row < row ? PV_PAD_DOWN : PV_PAD_UP) : at_column < column ? PV_PAD_RIGHT : PV_PAD_LEFT;
            if (!c.press(key, 0.08) || !c.wait(0.25)) return false;
        }
        return false;
    }

    // This Pokémon of the team is always picked, and fights first.
    void lead(int dex, int level) {
        m_lead_dex = dex;
        m_lead_level = level;
    }
    // The own Pokémon that fought first in the last battle.
    const Mon& first_out() const { return m_first_out; }

    // Plays battles until the series is over (a cup, a gym, a single battle), or only `one`, or the
    // time is up. Screens between the battles are left with A, which goes on or tries again. Returns
    // false when the game ended or the time was up.
    bool play(double limit_seconds, Progress* end, bool one = false) {
        const double until = c.seconds() + limit_seconds;
        bool fighting = false, fought = false;
        Progress p;
        std::string parts;
        while (c.seconds() < until) {
            if (!progress(&p)) return false;
            if (const std::string now = loaded(); now != parts) {
                parts = now;
                say("loaded:%s", parts.c_str()); // shows where a run stands
            }
            if (const uint32_t base = fragment(kFragmentBattle)) {
                if (!fighting) {
                    fighting = fought = true;
                    m_first_out = {};
                    m_first_menu = false;
                    m_battles++;
                    m_turn = 0;
                    say("battle %d: mode %d, round %d, number %d, %d continues", m_battles, p.mode, p.round, p.battle, p.continues);
                }
                if (!battle(base)) return false;
                continue;
            }
            if (fighting) {
                fighting = false;
                (p.won ? m_won : m_lost)++;
                say("battle %d: %s after %d turns; %d won, %d lost so far", m_battles, p.won ? "WON" : "LOST", m_turn, m_won, m_lost);
                if (!c.wait(3)) return false;
                c.picture("battle-" + std::to_string(m_battles) + (p.won ? "-won" : "-lost"));
                if (one || p.mode == 0 || p.mode >= 9) {
                    *end = p;
                    return true;
                }
            }
            if (fought && (p.flags & kOver)) {
                say("over, flags %04X", p.flags);
                *end = p;
                return true;
            }
            if (const uint32_t base = fragment(kFragmentPick)) {
                if (!pick(base)) return false;
                continue;
            }
            if (!c.press(PV_PAD_A, 0.1) || !c.wait(1.2)) return false;
        }
        say("time is up, %s loaded", loaded().c_str());
        *end = p;
        return false;
    }
    int battles() const { return m_battles; }
    int won() const { return m_won; }
    int lost() const { return m_lost; }

private:
    Console c;
    Rules r;
    int m_lead_dex = 0, m_lead_level = 0;
    Mon m_first_out;
    bool m_first_menu = false;
    int m_battles = 0, m_won = 0, m_lost = 0, m_turn = 0, m_last_switch = -10;

    int m_status_tries = 0, m_status_foe = -1;
    int status_tries(int foe_slot) { // how often sleep or paralysis was tried on this enemy
        const int id = m_battles * 100 + foe_slot;
        if (id != m_status_foe) m_status_foe = id, m_status_tries = 0;
        return m_status_tries;
    }

    static uint32_t be32(const std::vector<uint8_t>& v, size_t i) { return (uint32_t)v[i] << 24 | (uint32_t)v[i + 1] << 16 | (uint32_t)v[i + 2] << 8 | v[i + 3]; }
    static uint16_t be16(const std::vector<uint8_t>& v, size_t i) { return (uint16_t)(v[i] << 8 | v[i + 1]); }
    void say(const char* format, ...) {
        char buf[400];
        va_list args;
        va_start(args, format);
        vsnprintf(buf, sizeof buf, format, args);
        va_end(args);
        c.log(buf);
    }

    struct Team {
        uint32_t controller = 0;
        std::vector<Mon> mons;
    };
    bool team(uint32_t block, Team* t) {
        std::vector<uint8_t> v;
        if (block < 0x80000000 || !c.read(block, 0x1C + 6 * 0x54, &v)) return false;
        t->controller = be32(v, 4);
        t->mons.clear();
        for (size_t i = 0; i < v[2] && i < 6; i++) {
            const size_t s = 0x1C + i * 0x54;
            Mon m;
            m.dex = v[s];
            m.hp = be16(v, s + 2);
            m.status = v[s + 5];
            m.types = {v[s + 6], v[s + 7]};
            std::copy_n(v.begin() + (ptrdiff_t)s + 9, 4, m.moves.begin());
            std::copy_n(v.begin() + (ptrdiff_t)s + 0x20, 4, m.pp.begin());
            m.level = v[s + 0x24];
            m.max_hp = be16(v, s + 0x26);
            m.attack = be16(v, s + 0x28);
            m.defense = be16(v, s + 0x2A);
            m.speed = be16(v, s + 0x2C);
            m.special = be16(v, s + 0x2E);
            t->mons.push_back(m);
        }
        return true;
    }

    struct Side {
        uint32_t mode = 0, step = 0, controller = 0;
        int slot = 0, disabled = -1;
        Mon mon;
        Team team;
    };
    bool side(uint32_t state, Side* s) {
        std::vector<uint8_t> v, p;
        if (state < 0x80000000 || !c.read(state + 0x654, 0xD4, &v)) return false;
        s->mode = be32(v, 0x04);
        s->slot = (int)be32(v, 0x08);
        s->step = be32(v, 0x10);
        s->controller = be32(v, 0xC8);
        const size_t m = 0x38;
        s->mon.dex = v[m + 0x0B];
        s->mon.hp = be16(v, m + 0x0C);
        s->mon.status = v[m + 0x1B];
        s->mon.types = {v[m + 0x1C], v[m + 0x1D]};
        std::copy_n(v.begin() + m + 0x1F, 4, s->mon.moves.begin());
        std::copy_n(v.begin() + m + 0x32, 4, s->mon.pp.begin());
        s->mon.level = v[m + 0x26];
        s->mon.max_hp = be16(v, m + 0x28);
        s->mon.attack = be16(v, m + 0x2A);
        s->mon.defense = be16(v, m + 0x2C);
        s->mon.speed = be16(v, m + 0x2E);
        s->mon.special = be16(v, m + 0x30);
        if (v[m + 0x52] & 0x0F) s->disabled = v[m + 0x52] >> 4;
        const uint32_t sides = be32(v, 0x720 - 0x654);
        if (sides < 0x80000000 || !c.read(sides + 8, 4, &p)) return false;
        return team(be32(p, 0), &s->team);
    }

    static uint32_t slot_button(int slot, size_t count) {
        static const uint32_t three[] = {PV_PAD_C_UP, PV_PAD_C_RIGHT, PV_PAD_C_DOWN};
        static const uint32_t six[] = {PV_PAD_C_UP, PV_PAD_C_LEFT, PV_PAD_B, PV_PAD_C_RIGHT, PV_PAD_C_DOWN, PV_PAD_A};
        return count < 4 ? three[slot % 3] : six[slot % 6];
    }

    // The slot that does best against the enemy, -1 when nobody else can fight.
    int best_slot(const Side& me, const Mon& foe, bool free, double* value) {
        int best = -1;
        for (int i = 0; i < (int)me.team.mons.size(); i++) {
            if (i == me.slot || me.team.mons[(size_t)i].hp == 0) continue;
            const double v = matchup(r, me.team.mons[(size_t)i], foe, free ? 0 : 1);
            if (best < 0 || v > *value) {
                best = i;
                *value = v;
            }
        }
        return best;
    }

    int best_move(const Side& me, const Side& foe, double* best) {
        int at = -1;
        const double threat = best_damage(r, foe.mon, me.mon);
        for (int i = 0; i < 4; i++) {
            if (me.mon.moves[(size_t)i] == 0 || !(me.mon.pp[(size_t)i] & 0x3F) || i == me.disabled) continue;
            const uint8_t move = me.mon.moves[(size_t)i];
            double v = expected_damage(r, me.mon, foe.mon, move);
            const uint8_t effect = move < r.moves.size() ? r.moves[move].effect : 0;
            const double hit = move < r.moves.size() ? r.moves[move].accuracy / 255.0 : 0;
            const bool tried = status_tries(foe.slot) >= 2; // it does not work on this one
            if (!tried && effect == 0x20 && foe.mon.status == 0) v = std::max(v, std::min(foe.mon.max_hp * 0.6, foe.mon.hp * 0.95) * hit);                         // sleep
            if (!tried && effect == 0x43 && foe.mon.status == 0 && me.mon.speed < foe.mon.speed) v = std::max(v, foe.mon.max_hp * 0.25 * hit); // paralysis
            if (effect == 0x38 && me.mon.hp * 2 < me.mon.max_hp && threat < me.mon.max_hp * 0.45) v = std::max(v, foe.mon.max_hp * 0.5); // heal
            if (at < 0 || v > *best) {
                at = i;
                *best = v;
            }
        }
        return at;
    }

    // Looks at the battle once and presses what is asked for. False when the game has ended.
    bool battle(uint32_t base) {
        std::vector<uint8_t> v;
        Side a, b;
        if (!c.read(base + 0x90010, 8, &v) || !side(be32(v, 0), &a) || !side(be32(v, 4), &b)) return c.wait(0.2);
        const bool first = a.controller == kControllers && a.team.controller == kControllers;
        const Side &me = first ? a : b, &foe = first ? b : a;
        if (me.mon.max_hp == 0 || foe.mon.max_hp == 0) return c.wait(0.2);
        if (m_first_out.dex == 0) {
            m_first_out = me.mon;
            say("  first out: #%d L%d", me.mon.dex, me.mon.level);
        }
        static const uint32_t move_buttons[] = {PV_PAD_C_UP, PV_PAD_C_RIGHT, PV_PAD_C_DOWN, PV_PAD_C_LEFT};
        if (me.mode == 2 && me.step == 2) {
            double value = -2;
            int slot = best_slot(me, foe.mon, me.mon.hp == 0, &value);
            if (slot < 0) return c.wait(0.2);
            say("  sends out %d (value %.2f)", slot + 1, value);
            m_last_switch = m_turn;
            return c.press(slot_button(slot, me.team.mons.size()), 0.1) && c.wait(0.6);
        }
        if (me.mode == 1 && me.step == 1) {
            double best = 0;
            const int move = best_move(me, foe, &best);
            m_turn++;
            const uint8_t used = move < 0 ? 0 : me.mon.moves[(size_t)move];
            if (used < r.moves.size() && (r.moves[used].effect == 0x20 || r.moves[used].effect == 0x43)) m_status_tries++;
            say("  turn %d: #%d L%d %d/%d st %02X against #%d L%d %d/%d st %02X: move %d (about %.0f)", m_turn, me.mon.dex, me.mon.level,
                me.mon.hp, me.mon.max_hp, me.mon.status, foe.mon.dex, foe.mon.level, foe.mon.hp, foe.mon.max_hp, foe.mon.status,
                move < 0 ? 0 : me.mon.moves[(size_t)move], best);
            return c.press(move_buttons[move < 0 ? 0 : move], 0.1) && c.wait(0.8);
        }
        if (me.mode == 0 && me.step == 0) {
            if (!m_first_menu) { // the first choice of the battle: the first Pokémon is on the field
                m_first_menu = true;
                if (!c.wait(6)) return false; // the camera's tour of the stadium ends first
                c.picture("battle-" + std::to_string(m_battles) + "-first-out");
                return true;
            }
            const double now = matchup(r, me.mon, foe.mon);
            double other = -2;
            const int slot = best_slot(me, foe.mon, false, &other);
            const bool change = slot >= 0 && m_turn - m_last_switch > 2 && now < -0.3 && other > now + 0.45;
            return c.press(change ? PV_PAD_B : PV_PAD_A, 0.1) && c.wait(0.4);
        }
        return c.wait(0.15);
    }

    // Chooses who fights, and who goes first.
    bool pick(uint32_t base) {
        static const uint32_t buttons[] = {PV_PAD_B, PV_PAD_C_LEFT, PV_PAD_C_UP, PV_PAD_A, PV_PAD_C_DOWN, PV_PAD_C_RIGHT};
        std::vector<uint8_t> v;
        Team me, foe;
        if (!c.read(base + 0x37A0, 0x20, &v) || !team(be32(v, 0x1C), &me)) return c.wait(0.3);
        const int state = v[5], picked = v[0x0B];
        if (me.controller != kControllers || state == 3 || me.mons.empty()) return c.wait(0.3);
        if (state == 1) return c.press(PV_PAD_A, 0.1) && c.wait(0.7);
        if (state != 0) return c.press(PV_PAD_B, 0.1) && c.wait(0.7);
        // The computer's team is in the other half.
        if (!team(kGame + 4 + 0x21C, &foe)) return c.wait(0.3);
        const std::vector<int> order = with_lead(me, best_three(me, foe));
        if (picked >= (int)order.size()) return c.wait(0.3);
        if (picked == 0) {
            std::string text;
            for (int i : order) text += " #" + std::to_string(me.mons[(size_t)i].dex);
            text += " against";
            for (const Mon& m : foe.mons) text += " #" + std::to_string(m.dex);
            say("picks%s", text.c_str());
            c.picture("pick-" + std::to_string(m_battles + 1));
        }
        return c.press(buttons[order[(size_t)picked]], 0.1) && c.wait(0.5);
    }

    std::vector<int> with_lead(const Team& me, std::vector<int> order) {
        for (int i = 0; m_lead_dex && i < (int)me.mons.size(); i++) {
            if (me.mons[(size_t)i].dex != m_lead_dex || me.mons[(size_t)i].level != m_lead_level) continue;
            const auto at = std::find(order.begin(), order.end(), i);
            if (at != order.end()) order.erase(at);
            else if (!order.empty()) order.pop_back();
            order.insert(order.begin(), i);
            return order;
        }
        if (m_lead_dex) say("no #%d L%d in the team to lead with", m_lead_dex, m_lead_level);
        return order;
    }

    std::vector<int> best_three(const Team& me, const Team& foe) {
        const int n = (int)me.mons.size();
        std::vector<int> all;
        for (int i = 0; i < n; i++) all.push_back(i);
        if (n <= 3 || foe.mons.empty()) return all;
        std::vector<std::vector<double>> value((size_t)n);
        for (int i = 0; i < n; i++)
            for (const Mon& f : foe.mons) value[(size_t)i].push_back(matchup(r, me.mons[(size_t)i], f));
        std::vector<int> best;
        double best_sum = -1e9;
        for (int a = 0; a < n; a++)
            for (int b = a + 1; b < n; b++)
                for (int d = b + 1; d < n; d++) {
                    double sum = 0;
                    for (size_t f = 0; f < foe.mons.size(); f++) {
                        const double x = value[(size_t)a][f], y = value[(size_t)b][f], z = value[(size_t)d][f];
                        sum += std::max({x, y, z}) + 0.25 * (x + y + z);
                    }
                    if (sum > best_sum) {
                        best_sum = sum;
                        best = {a, b, d};
                    }
                }
        std::sort(best.begin(), best.end(), [&](int x, int y) {
            double sx = 0, sy = 0;
            for (size_t f = 0; f < foe.mons.size(); f++) {
                sx += value[(size_t)x][f];
                sy += value[(size_t)y][f];
            }
            return sx > sy;
        });
        return best;
    }
};

} // namespace stadium
