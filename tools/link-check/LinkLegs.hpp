// What the checks that join two games by the cable share: one side's way through the Cable Club
// (counter, room, trade or battle, and a second visit), and the parties a trade must leave.
// Used by link-check cable (the relay of its own) and the journey (the app's relay).
#pragma once

#include <atomic>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

#include "Gen2Player.hpp"
#include "app/Gen1Save.hpp"
#include "app/Gen2Save.hpp"

namespace linklegs {

using Clock = linkplay::Clock;

inline void check(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}

inline bool gen2(const std::string& id) { return id == "pokegold" || id == "pokesilver" || id == "pokecrystal"; }

// The first party Pokémon: species and OT name, as the save holds it.
struct Mon {
    uint8_t species = 0;
    std::vector<uint8_t> ot;
};

struct Party {
    uint8_t count = 0;
    std::vector<uint8_t> species;
    std::vector<std::vector<uint8_t>> mons; // what a trade never changes, of each (mon_record)
};

// Where the party is in a save: the count, the first Pokémon's data, its size, and the OT names.
struct PartyAt {
    size_t at, mons, size, ots;
};
inline PartyAt party_at(const std::string& id) {
    if (!gen2(id)) return {0x2F2C, 0x2F2C + 8, 44, 0x2F2C + 8 + 6 * 44};
    const size_t at = id == "pokecrystal" ? 0x2865 : 0x288A;
    return {at, at + 8, 48, at + 8 + 6 * 48};
}
inline size_t ot_id_offset(const std::string& id) { return gen2(id) ? 6 : 12; }

// The second game's copy of the start save gets another OT ID on its first Pokémon (checksum
// fixed), so a trade between two copies of one save can be seen in both.
inline void mark_second_copy(const std::string& id, std::vector<uint8_t>& sav) {
    const PartyAt p = party_at(id);
    sav[p.mons + ot_id_offset(id)] ^= 0x5A;
    sav[p.mons + ot_id_offset(id) + 1] ^= 0xA5;
    if (!gen2(id)) {
        sav[pv::app::gen1::kChecksum] = pv::app::gen1::checksum(sav.data());
        return;
    }
    const pv::app::gen2::Layout l = id == "pokecrystal" ? pv::app::gen2::Layout::Crystal : pv::app::gen2::Layout::GoldSilver;
    const uint16_t sum = pv::app::gen2::checksum(sav.data(), l);
    const size_t at = id == "pokecrystal" ? 0x2D0D : 0x2D69;
    sav[at] = (uint8_t)sum;
    sav[at + 1] = (uint8_t)(sum >> 8);
}

// What a trade carries unchanged: species, moves, OT ID, experience, stat experience, DVs, level,
// OT name and nickname. HP, status and PP may change (and in the second generation the held item,
// happiness and the caught data are not compared). Offsets in the party Pokemon's data.
struct Field {
    const char* name;
    size_t from, length;
};
inline const std::vector<Field>& fields_of(const std::string& id) {
    static const std::vector<Field> first = {{"species", 0, 1},     {"moves", 8, 4}, {"OT ID", 12, 2}, {"experience", 14, 3},
                                            {"stat exp", 17, 10}, {"DVs", 27, 2},  {"level", 33, 1}};
    static const std::vector<Field> second = {{"species", 0, 1},     {"moves", 2, 4}, {"OT ID", 6, 2}, {"experience", 8, 3},
                                            {"stat exp", 11, 10}, {"DVs", 21, 2},  {"level", 31, 1}};
    return gen2(id) ? second : first;
}
// One Pokemon's record: those fields, then its OT name and nickname (11 bytes each).
inline std::vector<uint8_t> mon_record(const std::string& id, const std::vector<uint8_t>& sav, int slot) {
    const PartyAt a = party_at(id);
    check(slot >= 0 && slot < 6 && sav.size() >= a.ots + 12 * 11, id + ": a save too short for its party");
    std::vector<uint8_t> r;
    const size_t mon = a.mons + (size_t)slot * a.size;
    for (const Field& f : fields_of(id)) r.insert(r.end(), sav.begin() + mon + f.from, sav.begin() + mon + f.from + f.length);
    const size_t ot = a.ots + (size_t)slot * 11, nick = a.ots + 6 * 11 + (size_t)slot * 11;
    r.insert(r.end(), sav.begin() + ot, sav.begin() + ot + 11);
    r.insert(r.end(), sav.begin() + nick, sav.begin() + nick + 11);
    return r;
}
// The names of the fields in which two records differ.
inline std::string record_differences(const std::string& id, const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
    std::string out;
    size_t at = 0;
    auto part = [&](const char* name, size_t n) {
        if (a.size() >= at + n && b.size() >= at + n && !std::equal(a.begin() + at, a.begin() + at + n, b.begin() + at))
            out += std::string(out.empty() ? "" : ", ") + name;
        at += n;
    };
    for (const Field& f : fields_of(id)) part(f.name, f.length);
    part("OT name", 11);
    part("nickname", 11);
    return out.empty() ? "none" : out;
}

inline Party party_in_save(const std::string& id, const std::vector<uint8_t>& sav) {
    Party p;
    const PartyAt a = party_at(id);
    check(sav.size() >= 0x8000, id + ": a save of " + std::to_string(sav.size()) + " bytes, not 32 KiB");
    p.count = sav[a.at];
    check(p.count <= 6, id + ": a party of " + std::to_string(p.count) + " Pokemon");
    for (int i = 0; i < p.count && i < 6; i++) {
        p.species.push_back(sav[a.at + 1 + i]);
        p.mons.push_back(mon_record(id, sav, i));
    }
    return p;
}

// One trade of the first Pokemon of each: the one received goes to the end.
inline void trade_first(Party& a, Party& b) {
    check(!a.mons.empty() && !b.mons.empty() && a.species.size() == a.mons.size() && b.species.size() == b.mons.size(),
          "a trade needs a Pokemon on each side");
    const uint8_t sa = a.species[0], sb = b.species[0];
    const auto ma = a.mons[0], mb = b.mons[0];
    a.species.erase(a.species.begin()), a.mons.erase(a.mons.begin());
    b.species.erase(b.species.begin()), b.mons.erase(b.mons.begin());
    a.species.push_back(sb), a.mons.push_back(mb);
    b.species.push_back(sa), b.mons.push_back(ma);
}
// Where a party differs from the one expected: the first slot that does, and its fields.
inline std::string party_differences(const std::string& id, const Party& want, const Party& now) {
    if (want.species.size() != now.species.size())
        return std::to_string(now.species.size()) + " Pokemon instead of " + std::to_string(want.species.size());
    for (size_t i = 0; i < want.mons.size(); i++)
        if (want.species[i] != now.species[i] || want.mons[i] != now.mons[i])
            return "slot " + std::to_string(i + 1) + ": " + record_differences(id, want.mons[i], now.mons[i]) +
                   (want.species[i] != now.species[i] ? " (species list)" : "");
    return "";
}

inline bool valid_save(const std::string& id, const std::vector<uint8_t>& sav) {
    if (sav.size() != 0x8000) return false;
    if (!gen2(id)) return pv::app::gen1::check(sav) == pv::app::gen1::Check::Ok;
    return pv::app::gen2::detect(sav) != pv::app::gen2::Layout::None;
}

// Marks in the relay trace: what a side is about to do.
inline std::function<void(int, const std::string&)> g_mark;
inline void mark(int side, const std::string& what) {
    if (g_mark) g_mark(side, what);
}

// Checks: each side, once both are seated, waits this many seconds before it uses its console.
inline std::atomic<int> g_console_delay_s[2] = {0, 0};
// The meetings at which both press A at the console again (counted apart from the others).
inline const std::string kConsoleAgain = "the console again";
// The steps of one side, the same for both generations.
template <class P>
inline void play_side(P& p, int i, const std::string& mode, linkplay::Meeting& meeting, std::atomic<int>& in_room,
               std::atomic<int>& at_center, const std::atomic<bool>& plugged, bool battle, int* result) {
    p.set_room(battle);
    p.note = [i](const std::string& what) { mark(i, what); };
    // The hooks hold this call's meeting: gone with it, whichever way the call ends.
    struct Unhook {
        P& p;
        ~Unhook() {
            p.note = nullptr;
            if constexpr (requires { p.console_again; }) p.console_again = nullptr;
        }
    } unhook{p};
    if constexpr (requires { p.use_console(); })
        p.console_again = [&p, &meeting, i] {
            meeting.meet_keyed(i, kConsoleAgain, 90, "the console again");
            p.use_console();
        };
    auto connect = [&](bool again) {
        p.walk_to_counter();
        meeting.meet(i, {}, 180, "the counter");
        if (i == 1) p.wait_frames(mode == "stagger" ? 60 * 8 : p.random(30)); // stagger: 8 s late
        std::string said;
        for (int tries = 1;; tries++) {
            mark(i, "talks to the receptionist, try " + std::to_string(tries));
            const bool ok = p.talk_at_counter(&said);
            mark(i, std::string("the receptionist ") + (ok ? "connected" : "did not connect") + " (" + said + ")");
            const auto theirs = meeting.meet(i, {(uint8_t)ok}, 180, "the receptionist's answer");
            check(ok == (theirs[0] != 0), "the receptionist connected only one of the games (" + said + ")");
            if (ok) break;
            // On the way back the games must find each other at the first talk, as on a cable.
            check(!again, "the receptionist did not connect the games on the second visit (" + said + ")");
            check(tries < 4, "the receptionist did not connect the games (" + said + ")");
            if (i == 1) p.wait_frames(30);
        }
        p.choose_room(battle);
        mark(i, "chose the room");
        in_room++;
        if constexpr (requires { p.use_console(); }) {
            // Both seated before either uses the console: the game that drives the clock waits
            // for the other only about 13 s, and walking to the seats can differ by more.
            p.go_to_seat();
            mark(i, "at its seat");
            meeting.meet(i, {}, 90, "the seats");
            if (const int late = g_console_delay_s[i]; late > 0) p.wait_frames(late * 60); // checks: pressed that late
            p.use_console();
        } else {
            p.sit_down();
        }
        mark(i, "at the console, the link started");
        meeting.meet(i, {}, 90, "the table");
    };
    p.boot();
    at_center++;
    // The cable goes in once both stand in the Pokémon Center; the other may still be booting.
    const auto limit = Clock::now() + std::chrono::seconds(180);
    while (!plugged) {
        check(Clock::now() < limit, "the other game did not reach the Pokemon Center within 180 s of this one");
        p.wait_frames(2);
    }
    connect(false);
    if (battle) {
        *result = p.battle([&] { p.wait_frames(p.random(60)); });
        return;
    }
    p.wait_for_trade_screen();
    mark(i, "at the trade screen");
    meeting.meet(i, {}, 60, "the trade screen");
    p.trade();
    mark(i, "traded");
    meeting.meet(i, {}, 60, "the end of the trade");
    const bool then_battle = mode == "trade-battle"; // the trade, then a battle on a second visit
    if (mode != "soak" && !then_battle) return;
    if (!then_battle) {
        // One more here and one after the way out: three in all, an odd number, so each game ends
        // with the other's Pokémon and the trade check can see it.
        p.trade();
        mark(i, "traded again");
        meeting.meet(i, {}, 60, "the end of another trade");
    }
    // Out of the room as the cartridge wants it, and in again: the emulator is never restarted.
    mark(i, "leaves the room");
    p.leave_room();
    mark(i, "out of the room");
    meeting.meet(i, {}, 120, "the way out");
    in_room--;
    p.boot_after_leaving();
    mark(i, "back in the Pokemon Center");
    meeting.meet(i, {}, 120, "the Pokemon Center again");
    mark(i, "second visit");
    if (then_battle) {
        battle = true;
        p.set_room(true);
        connect(true);
        *result = p.battle([&] { p.wait_frames(p.random(60)); });
        mark(i, "battled on the second visit");
        return;
    }
    connect(true);
    p.wait_for_trade_screen();
    mark(i, "at the trade screen again");
    meeting.meet(i, {}, 60, "the trade screen again");
    p.trade();
    mark(i, "traded on the second visit");
    meeting.meet(i, {}, 60, "the end of the last trade");
}

} // namespace linklegs
