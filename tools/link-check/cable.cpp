// link-check cable: two games in the game runtime joined by the host's link cable relay.
//
//   link-check cable trade|battle|soak|stagger|unplug|off <gameA>,<gameB> --mute --runtime-dir DIR --roms DIR
//                    --saves DIR --work DIR [--at menu|block|animation|battle] [--runs N] [--seed N] [--speed N]
//
// Every game runs muted, without achievements, in RetroArch from the installed game runtime with the
// test command channel (memory reads and a network pad), as Gambatte's "Network Client" of the
// app's own relay (platform::LinkRelay) on 127.0.0.1. Saves are copies in the run's folder.
//
//   --saves  Red, Blue, Yellow: <game>_viridian_pc_pokedex.sav (in the Viridian Pokémon Center with a
//            party); Gold, Silver, Crystal: <game>_cable.sav (on the second floor of a Pokémon Center
//            with a party; `link-check cable-saves` makes them from a new game)
//
//   trade    both talk to the receptionist, enter the trade room and trade their first Pokémon
//   battle   the same into the battle room, one battle with the first move each turn
//   stagger  a trade where the second game talks to the receptionist 8 s after the first: the first
//            must keep running (at least 20 sampled frames per second from the plug to the room; about
//            29.5 when nothing stalls); with --no-withhold the relay stacks requests as the earlier relay did
//   soak     two trades in a row, then (first generation) both soft reset as the cartridge asks and
//            trade again, or (second generation) both walk out, come back in and trade again: never a
//            restart of the emulator (three trades in all; each party is checked against the three
//            trades played through from the start saves). The second visit must connect at the first
//            talk to the receptionist, as on a cable.
//
//   unplug   with --at: the cable comes out in that phase (menu: both at the receptionist's menu;
//            block: both exchanging their parties; animation: both in the trade animation; battle:
//            after the first or second turn of a battle), at a random moment up to 1.5, 6, 20 or 9 s
//            into it. Both games must then run on for 5 s: RetroArch answers memory reads between
//            frames, at least 20 a second and never none for over 2 s (the games' own frame counter
//            is not used here, as the party block masks VBlank). In the first generation the game
//            that drove the clock is also asked whether it saw the cable go. Then each game is reset
//            as the cartridge asks (A+B+SELECT+START, until its memory shows it, at most 20 s), or,
//            when it does not take the reset, turned off as the app turns it off and started again
//            from its save; a new cable goes in, and they trade (or battle) again.
//   off      one game, chosen at random, is turned off as the app turns it off while both exchange
//            their parties (its cable out, SAVE_FILES and WM_CLOSE, its port closed): its save must
//            be valid and the other must run on for 5 s as above; then it starts again from that
//            save on a new port, the other is reset (or restarted) as above, and a new cable and one
//            trade follow.
//            unplug and off run at --speed 1 only. Because a pull may come before or after a game
//            stored the first trade (on a real cable, too), the parties must match one of: neither,
//            either one or both stored it, then the trade after the pull (in the menu: neither).
//
//   --speed N  both games fast-forward at N times real speed (RetroArch's fastforward_ratio and its
//            FAST_FORWARD command) and the relay's waits are divided by N. For quick rounds only: the
//            2 s connect pause and the stall sampler are wall-clock, so acceptance runs use speed 1.
//
// The second game's copy of its start save gets another OT ID on its first Pokémon, so a trade
// between two copies of one save shows in both.
//
// The cable is plugged in once both games stand in the Pokémon Center. From then until both are in
// the room, a sampler reads a counter the game moves every frame (every 15 ms): the longest time it
// did not move is the connect pause, which must stay at most 2 s. The relay's own counters (stand-ins,
// late answers, longest wait) are printed per run. After the run both games are closed as the app does
// (SAVE_FILES, then WM_CLOSE) and both saves must be valid; after a trade each must hold the other's
// Pokémon with everything a trade carries unchanged (species, moves, OT ID and name, experience, stat
// experience, DVs, level and nickname; HP, status and PP may change), and a battle must leave those
// as they were. One line per run, then a summary. Exit code 0 only when every run passed.
#include <algorithm>
#include <cstdio>
#include <ctime>
#include <functional>
#include <random>

#include "Gen2Player.hpp"
#include "RuntimePad.hpp"
#include "app/FirewallSetup.hpp"
#include "app/Gen1Save.hpp"
#include "app/Gen2Save.hpp"
#include "app/RetroArchConfig.hpp"
#include "app/RomScan.hpp"
#include "platform/Fs.hpp"
#include "platform/LinkRelay.hpp"
#include "platform/RetroArchCommands.hpp"
#include "platform/RetroArchProcess.hpp"

namespace {
namespace fs = std::filesystem;
using namespace pv;
using Clock = linkplay::Clock;

void check(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}
double since(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }

bool gen2(const std::string& id) { return id == "pokegold" || id == "pokesilver" || id == "pokecrystal"; }

struct Options {
    std::string mode, game[2], at; // at: unplug's phase
    bool no_withhold = false; // --no-withhold: the earlier relay's rule, for comparison
    fs::path runtime, roms, saves, work;
    int runs = 1;
    uint32_t seed = 1;
    double speed = 1; // --speed N: fast-forward both games, relay waits divided by N
    bool muted = false;
};

struct Rom {
    fs::path file, inner;
    std::wstring content;
};

// One game: its folder, its relay port, RetroArch and the test channel.
struct Game {
    std::string id;
    fs::path dir, working;
    std::vector<uint8_t> start_save;
    platform::RetroArchCommands channel;
    bool channel_open = false;
    std::unique_ptr<platform::RetroArchProcess> process;
    std::unique_ptr<linkplay::RuntimePad> pad;
    // the frame sampler
    std::atomic<bool> sampling{false}, stop_sampler{false};
    std::thread sampler;
    std::mutex m;
    double longest_still = 0, still_from = -1;
    uint64_t moves = 0; // counter changes while sampling
    // RetroArch answers memory reads between frames, so answers that keep coming show that the
    // emulator runs even where the game leaves the counter alone (the party block masks VBlank).
    uint64_t answers = 0;
    double longest_quiet = 0;
    uint32_t counter_address = 0;
    std::string error;

    void start_sampler(Clock::time_point t0) {
        end_sampler();
        stop_sampler = false;
        sampler = std::thread([this, t0] {
            std::vector<uint8_t> last, now;
            double changed = since(t0), answered = since(t0);
            while (!stop_sampler) {
                if (channel.read(counter_address, 2, &now)) {
                    const double t = since(t0);
                    if (sampling) {
                        std::lock_guard<std::mutex> lock(m);
                        answers++;
                        longest_quiet = std::max(longest_quiet, t - answered);
                    }
                    answered = t;
                    if (now != last) {
                        if (sampling) {
                            std::lock_guard<std::mutex> lock(m);
                            moves++;
                            if (t - changed > longest_still) {
                                longest_still = t - changed;
                                still_from = changed;
                            }
                        }
                        changed = t;
                        last = now;
                    }
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(15));
            }
        });
    }
    void end_sampler() {
        stop_sampler = true;
        if (sampler.joinable()) sampler.join();
    }
    ~Game() {
        end_sampler();
        pad.reset();
    }
};

std::map<std::string, Rom> find_roms(const fs::path& roms, const std::vector<app::CatalogGame>& catalog) {
    std::map<std::string, Rom> out;
    for (const auto& e : fs::directory_iterator(roms)) {
        if (!e.is_regular_file()) continue;
        const auto id = app::identify_rom(e.path(), platform::path_utf8(e.path().filename()), catalog);
        if (id.game_id.empty() || out.count(id.game_id)) continue;
        Rom r;
        r.file = e.path();
        r.inner = platform::path_from_utf8(id.inner);
        r.content = r.file.wstring();
        if (!r.inner.empty()) r.content += L"#" + r.inner.wstring();
        out[id.game_id] = r;
    }
    return out;
}

fs::path start_save_of(const Options& o, const std::string& id) {
    if (gen2(id)) return o.saves / (id.substr(4) + "_cable.sav");
    return o.saves / (id.substr(4) + "_viridian_pc_pokedex.sav");
}

bool valid_save(const std::string& id, const std::vector<uint8_t>& sav);
void mark_second_copy(const std::string& id, std::vector<uint8_t>& sav);

// `save`: start from this save instead of the start save (a game turned off and started again).
void launch(Game& g, const Options& o, const Rom& rom, uint16_t link_port, int slot, const std::vector<uint8_t>* save = nullptr) {
    std::string error;
    for (const auto& sub : app::session_subfolders()) fs::create_directories(g.dir / sub);
    g.working = app::session_save_file(g.dir, app::save_content_name(rom.file, rom.inner));
    if (!save) {
        g.start_save = platform::read_bytes(start_save_of(o, g.id));
        check(g.start_save.size() == 0x8000, "no 32 KiB start save for " + g.id + ": " +
                                                  platform::path_utf8(start_save_of(o, g.id)));
        if (slot == 1) {
            mark_second_copy(g.id, g.start_save);
            check(valid_save(g.id, g.start_save), g.id + ": the marked copy of the start save is not valid");
        }
    }
    const std::vector<uint8_t>& first = save ? *save : g.start_save;
    check(platform::write_file_atomic(g.working, first.data(), first.size(), &error), error);
    if (!g.channel_open) check(g.channel.open(true, false), "cannot open the test command channel");
    g.channel_open = true;
    app::RetroArchSession cfg;
    cfg.dir = g.dir;
    cfg.runtime = o.runtime;
    cfg.core = "gambatte";
    cfg.muted = true;
    cfg.volume = 0;
    cfg.controller_index = -1;
    cfg.command_port = g.channel.port();
    cfg.test_pad_port = g.channel.pad_port();
    cfg.link_port = link_port;
    cfg.spawn_x = GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN) + 64 + slot * 600;
    platform::RetroArchLaunch l;
    l.instance_id = g.id + "-" + std::to_string(slot);
    l.exe = o.runtime / "retroarch.exe";
    l.core = o.runtime / "cores" / "gambatte_libretro.dll";
    l.content = rom.content;
    l.session_dir = g.dir;
    l.config = app::session_config_file(g.dir);
    std::string config = app::retroarch_cfg(cfg);
    if (o.speed > 1) {
        const std::string key = "fastforward_ratio = \"1.000000\"";
        const size_t at = config.find(key);
        check(at != std::string::npos, "the session config has no fastforward_ratio");
        char b[64];
        snprintf(b, sizeof b, "fastforward_ratio = \"%.6f\"", o.speed);
        config.replace(at, key.size(), b);
    }
    check(platform::write_text_atomic(l.config, config, &error) &&
              platform::write_text_atomic(app::session_core_options_file(g.dir), app::core_options_cfg(cfg), &error),
          error);
    g.process = std::make_unique<platform::RetroArchProcess>(l);
    check(g.process->spawn(&error), error);
    const auto end = Clock::now() + std::chrono::seconds(20);
    while (!g.channel.owned_by(g.process->pid()) || !g.channel.status()) {
        check(!g.process->process_exited() && Clock::now() < end, g.id + ": no status from the game");
        Sleep(20);
    }
    if (o.speed > 1) check(g.channel.fast_forward(), g.id + ": fast-forward could not be turned on");
    g.pad = std::make_unique<linkplay::RuntimePad>(g.channel);
    g.counter_address = gen2(g.id) ? (g.id == "pokecrystal" ? 0xFF9B : 0xFF9D) : 0xFFD3;
}

// SAVE_FILES, then WM_CLOSE: as the app turns a game off.
std::vector<uint8_t> close_game(Game& g) {
    g.end_sampler();
    g.pad.reset();
    if (!g.process) return {};
    g.channel.request_save_and_status();
    DWORD code = 0;
    const bool ok = g.process->request_close() && g.process->wait_exit(10000, &code) && code == 0;
    if (!ok && !g.process->process_exited()) g.process->kill();
    g.process.reset();
    check(ok, g.id + ": the game did not exit cleanly");
    return platform::read_bytes(g.working);
}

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
PartyAt party_at(const std::string& id) {
    if (!gen2(id)) return {0x2F2C, 0x2F2C + 8, 44, 0x2F2C + 8 + 6 * 44};
    const size_t at = id == "pokecrystal" ? 0x2865 : 0x288A;
    return {at, at + 8, 48, at + 8 + 6 * 48};
}
size_t ot_id_offset(const std::string& id) { return gen2(id) ? 6 : 12; }

// The second game's copy of the start save gets another OT ID on its first Pokémon (checksum
// fixed), so a trade between two copies of one save can be seen in both.
void mark_second_copy(const std::string& id, std::vector<uint8_t>& sav) {
    const PartyAt p = party_at(id);
    sav[p.mons + ot_id_offset(id)] ^= 0x5A;
    sav[p.mons + ot_id_offset(id) + 1] ^= 0xA5;
    if (!gen2(id)) {
        sav[app::gen1::kChecksum] = app::gen1::checksum(sav.data());
        return;
    }
    const app::gen2::Layout l = id == "pokecrystal" ? app::gen2::Layout::Crystal : app::gen2::Layout::GoldSilver;
    const uint16_t sum = app::gen2::checksum(sav.data(), l);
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
const std::vector<Field>& fields_of(const std::string& id) {
    static const std::vector<Field> first = {{"species", 0, 1},     {"moves", 8, 4}, {"OT ID", 12, 2}, {"experience", 14, 3},
                                            {"stat exp", 17, 10}, {"DVs", 27, 2},  {"level", 33, 1}};
    static const std::vector<Field> second = {{"species", 0, 1},     {"moves", 2, 4}, {"OT ID", 6, 2}, {"experience", 8, 3},
                                            {"stat exp", 11, 10}, {"DVs", 21, 2},  {"level", 31, 1}};
    return gen2(id) ? second : first;
}
// One Pokemon's record: those fields, then its OT name and nickname (11 bytes each).
std::vector<uint8_t> mon_record(const std::string& id, const std::vector<uint8_t>& sav, int slot) {
    const PartyAt a = party_at(id);
    std::vector<uint8_t> r;
    const size_t mon = a.mons + (size_t)slot * a.size;
    for (const Field& f : fields_of(id)) r.insert(r.end(), sav.begin() + mon + f.from, sav.begin() + mon + f.from + f.length);
    const size_t ot = a.ots + (size_t)slot * 11, nick = a.ots + 6 * 11 + (size_t)slot * 11;
    r.insert(r.end(), sav.begin() + ot, sav.begin() + ot + 11);
    r.insert(r.end(), sav.begin() + nick, sav.begin() + nick + 11);
    return r;
}
// The names of the fields in which two records differ.
std::string record_differences(const std::string& id, const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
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

Party party_in_save(const std::string& id, const std::vector<uint8_t>& sav) {
    Party p;
    const PartyAt a = party_at(id);
    p.count = sav[a.at];
    for (int i = 0; i < p.count && i < 6; i++) {
        p.species.push_back(sav[a.at + 1 + i]);
        p.mons.push_back(mon_record(id, sav, i));
    }
    return p;
}

// One trade of the first Pokemon of each: the one received goes to the end.
void trade_first(Party& a, Party& b) {
    const uint8_t sa = a.species[0], sb = b.species[0];
    const auto ma = a.mons[0], mb = b.mons[0];
    a.species.erase(a.species.begin()), a.mons.erase(a.mons.begin());
    b.species.erase(b.species.begin()), b.mons.erase(b.mons.begin());
    a.species.push_back(sb), a.mons.push_back(mb);
    b.species.push_back(sa), b.mons.push_back(ma);
}
// Where a party differs from the one expected: the first slot that does, and its fields.
std::string party_differences(const std::string& id, const Party& want, const Party& now) {
    if (want.species.size() != now.species.size())
        return std::to_string(now.species.size()) + " Pokemon instead of " + std::to_string(want.species.size());
    for (size_t i = 0; i < want.mons.size(); i++)
        if (want.species[i] != now.species[i] || want.mons[i] != now.mons[i])
            return "slot " + std::to_string(i + 1) + ": " + record_differences(id, want.mons[i], now.mons[i]) +
                   (want.species[i] != now.species[i] ? " (species list)" : "");
    return "";
}

bool valid_save(const std::string& id, const std::vector<uint8_t>& sav) {
    if (sav.size() != 0x8000) return false;
    if (!gen2(id)) return app::gen1::check(sav) == app::gen1::Check::Ok;
    return app::gen2::detect(sav) != app::gen2::Layout::None;
}

struct Result {
    bool ok = false;
    std::string line;
};

// Marks in the relay trace: what a side is about to do.
std::function<void(int, const std::string&)> g_mark;
void mark(int side, const std::string& what) {
    if (g_mark) g_mark(side, what);
}

// The steps of one side, the same for both generations.
template <class P>
void play_side(P& p, int i, const Options& o, linkplay::Meeting& meeting, std::atomic<int>& in_room,
               std::atomic<int>& at_center, const std::atomic<bool>& plugged, bool battle, int* result) {
    p.set_room(battle);
    auto connect = [&](bool again) {
        p.walk_to_counter();
        meeting.meet(i, {}, 180, "the counter");
        if (i == 1) p.wait_frames(o.mode == "stagger" ? 60 * 8 : p.random(30)); // stagger: 8 s late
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
        p.sit_down();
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
    if (o.mode != "soak") return;
    // One more here and one after the way out: three in all, an odd number, so each game ends with
    // the other's Pokémon and the trade check can see it.
    p.trade();
    mark(i, "traded again");
    meeting.meet(i, {}, 60, "the end of another trade");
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
    connect(true);
    p.wait_for_trade_screen();
    mark(i, "at the trade screen again");
    meeting.meet(i, {}, 60, "the trade screen again");
    p.trade();
    mark(i, "traded on the second visit");
    meeting.meet(i, {}, 60, "the end of the last trade");
}

// A+B+SELECT+START held until the game's memory shows the reset (its map cleared), at most
// `seconds`. False when it did not reset.
bool reset_by_buttons(Game& g, int seconds) {
    const uint32_t map = gen2(g.id) ? linkplay::Gen2Ram::of(g.id).map_group : linkplay::Ram::of(g.id).map;
    g.pad->hold(linkplay::kA | linkplay::kB | linkplay::kSelect | linkplay::kStart);
    const auto end = Clock::now() + std::chrono::seconds(seconds);
    bool done = false;
    while (!done && Clock::now() < end) {
        std::vector<uint8_t> v;
        done = g.channel.read(map, 1, &v) && v.size() == 1 && v[0] == 0;
        Sleep(50);
    }
    g.pad->hold(0);
    if (done) Sleep(1000); // into its start, the buttons released
    return done;
}

constexpr double kStaggerFloor = 20.0;
// unplug and off: the phases, and how long after a phase began the cable may come out (a random
// moment up to this, as the earlier checks did).
const char* const kPhases[] = {"menu", "block", "animation", "battle"};
const int kPhaseWindowMs[] = {1500, 6000, 20000, 9000};

Result run_one(const Options& o, int run, const std::map<std::string, Rom>& roms) {
    Result r;
    const auto t0 = Clock::now();
    const fs::path dir = o.work / ("run-" + std::to_string(run));
    fs::create_directories(dir);
    FILE* relay_log = _wfopen((dir / "relay.log").c_str(), L"w");
    std::mutex log_m;
    platform::LinkRelay relay;
    relay.set_withhold(!o.no_withhold);
    relay.set_time_scale(o.speed);
    FILE* trace = _wfopen((dir / "relay-trace.log").c_str(), L"w");
    relay.set_trace([&](const std::string& line) {
        std::lock_guard<std::mutex> lock(log_m);
        if (trace) fprintf(trace, "%s\n", line.c_str());
    });
    g_mark = [&](int side, const std::string& what) {
        std::lock_guard<std::mutex> lock(log_m);
        if (trace) fprintf(trace, "---- %8.3f side %d (g%d): %s\n", since(t0), side, side + 1, what.c_str()), fflush(trace);
    };
    relay.set_log([&](const std::string& line) {
        std::lock_guard<std::mutex> lock(log_m);
        if (relay_log) fprintf(relay_log, "%8.3f %s\n", since(t0), line.c_str()), fflush(relay_log);
    });
    const bool unplug = o.mode == "unplug", off = o.mode == "off", pulls = unplug || off;
    const int phase = off ? 1 : (int)(std::find(std::begin(kPhases), std::end(kPhases), o.at) - std::begin(kPhases));
    const bool battle = o.mode == "battle" || (unplug && o.at == "battle");
    std::mt19937 rng(o.seed * 31 + (uint32_t)run);
    Game g[2];
    std::unique_ptr<linkplay::Meeting> meeting;
    std::atomic<int> in_room{0}, at_center{0};
    std::atomic<bool> plugged{false}, pulled{false};
    std::thread players[2];
    std::string errors, extra;
    double pause = 0, pause_at = 0;
    int pause_side = -1;
    app::CableCounters counters;
    uint64_t cable = 0;
    int results[2] = {2, 2};
    std::mutex active_m;
    linkplay::Player* active[2] = {nullptr, nullptr};
    try {
        for (int i = 0; i < 2; i++) {
            g[i].id = o.game[i];
            g[i].dir = dir / (o.game[i] + "-" + std::to_string(i));
            const auto rom = roms.find(o.game[i]);
            check(rom != roms.end(), o.game[i] + " is not in the ROMs folder");
            const uint16_t port = relay.open_port((uint64_t)i + 1);
            check(port != 0, "no link port");
            launch(g[i], o, rom->second, port, i);
            g[i].start_sampler(t0);
        }
        // The pull: the cable comes out (unplug), or one game is turned off as the app turns it off
        // (its cable out, then SAVE_FILES and WM_CLOSE once its player stopped, then its port closed).
        int victim = -1;
        uint8_t drove[2] = {0, 0}; // the first generation's link state before the pull: 2 drives the clock
        auto pull = [&] {
            relay.counters(cable, &counters); // the cable's own, before it goes
            for (int i = 0; i < 2; i++)
                if (!gen2(g[i].id)) {
                    std::vector<uint8_t> v;
                    if (g[i].channel.read(linkplay::kSerialStatus, 1, &v) && v.size() == 1) drove[i] = v[0];
                }
            if (unplug) {
                relay.unplug(cable);
            } else {
                victim = (int)(rng() & 1);
                relay.unplug_game((uint64_t)victim + 1);
            }
        };
        // One round: both players from where their games stand to the end of the trade or battle.
        // In the first round of unplug and off the cable comes out in the chosen phase, and the round
        // ends there.
        auto play_round = [&](int round) {
            meeting = std::make_unique<linkplay::Meeting>();
            in_room = 0, at_center = 0, plugged = false;
            results[0] = results[1] = 2;
            std::atomic<int> done{0};
            // A side that fails stops the other at once, wherever it waits, instead of letting it run
            // into its own limit on a game that will not go on.
            auto side = [&](int i, auto& p) {
                {
                    std::lock_guard<std::mutex> lock(active_m);
                    active[i] = &p;
                }
                try {
                    play_side(p, i, o, *meeting, in_room, at_center, plugged, battle, &results[i]);
                } catch (const linkplay::Interrupted&) {
                    if (!pulled) g[i].error = "stopped: the other game failed";
                } catch (const std::exception& e) {
                    if (!pulled) g[i].error = std::string(e.what()) + "\n" + p.last_screen();
                }
                std::lock_guard<std::mutex> lock(active_m);
                active[i] = nullptr;
                if (!g[i].error.empty() && active[1 - i]) active[1 - i]->stop();
            };
            for (int i = 0; i < 2; i++)
                players[i] = std::thread([&, i] {
                    try {
                        const uint32_t seed = o.seed * 7 + run * 2 + i + round * 1000;
                        if (gen2(g[i].id)) {
                            linkplay::Gen2Player p(*g[i].pad, g[i].id, seed);
                            side(i, p);
                        } else {
                            linkplay::Player p(*g[i].pad, g[i].id, seed);
                            side(i, p);
                        }
                    } catch (const std::exception& e) {
                        if (!pulled) g[i].error = e.what();
                    }
                    if (!g[i].error.empty()) {
                        g[i].channel.screenshot(); // into the session's screenshots folder, for the person reading the failure
                        meeting->cancel();
                    }
                    done++;
                });
            auto stage_of = [&](int i) {
                std::lock_guard<std::mutex> lock(active_m);
                return active[i] ? active[i]->stage() : linkplay::Stage::Done;
            };
            auto turns_of = [&](int i) {
                std::lock_guard<std::mutex> lock(active_m);
                return active[i] ? active[i]->turns() : 0;
            };
            auto phase_now = [&] {
                using linkplay::Stage;
                switch (phase) {
                case 0: return stage_of(0) == Stage::Menu && stage_of(1) == Stage::Menu;
                case 1: return stage_of(0) == Stage::Block && stage_of(1) == Stage::Block;
                case 2: return stage_of(0) == Stage::Animation && stage_of(1) == Stage::Animation;
                default: // after turn 1 or 2: a battle can be over after two
                    return turns_of(0) > (int)(o.seed % 2) && turns_of(1) > (int)(o.seed % 2);
                }
            };
            // The cable goes in once both stand in the Pokémon Center ("the cable" meeting waits for it).
            double plugged_at = -1, pull_at = -1;
            bool measured = false;
            bool named = false; // the cable named the late game while the other waited
            double fps[2] = {0, 0};
            while (done < 2) {
                Sleep(5);
                check(since(t0) < 1500, "the run took too long");
                if (!cable && at_center >= 2) {
                    cable = relay.connect(1, 2);
                    check(cable != 0, "no cable");
                    plugged_at = since(t0);
                    for (Game& x : g) {
                        std::lock_guard<std::mutex> lock(x.m);
                        x.longest_still = 0;
                        x.moves = 0;
                        x.sampling = true;
                    }
                    plugged = true;
                }
                if (cable && !named)
                    for (const app::Cable& c : relay.cables()) named = named || c.waiting_for == 2;
                if (cable && !measured && in_room >= 2) {
                    measured = true;
                    for (int i = 0; i < 2; i++) fps[i] = g[i].moves / std::max(0.1, since(t0) - plugged_at);
                    for (int i = 0; i < 2; i++) {
                        g[i].sampling = false;
                        std::lock_guard<std::mutex> lock(g[i].m);
                        if (round == 0 && g[i].longest_still > pause) {
                            pause = g[i].longest_still;
                            pause_at = g[i].still_from - plugged_at;
                            pause_side = i;
                        }
                    }
                }
                if (pulls && round == 0 && cable) {
                    if (pull_at < 0 && phase_now()) pull_at = since(t0) + (rng() % (uint32_t)kPhaseWindowMs[phase]) / 1000.0;
                    if (pull_at >= 0 && since(t0) >= pull_at) break;
                }
            }
            if (pulls && round == 0) {
                const bool came = pull_at >= 0 && done == 0;
                pulled = true; // from here on the players' own complaints do not count
                if (came) {
                    char b[80];
                    snprintf(b, sizeof b, " pulled-at=%.1fs-after-plug", pull_at - plugged_at);
                    extra += b;
                    pull(); // while both players still stand where the phase found them
                }
                {
                    std::lock_guard<std::mutex> lock(active_m);
                    for (auto* a : active)
                        if (a) a->stop();
                }
                meeting->cancel();
                for (auto& t : players) t.join();
                for (int i = 0; i < 2; i++)
                    if (!g[i].error.empty()) errors += (errors.empty() ? "" : "\n  ") + g[i].id + ": " + g[i].error;
                check(errors.empty(), errors);
                check(came, std::string("the ") + (off ? "party block" : kPhases[phase]) + " never came");
                return true;
            }
            for (auto& t : players) t.join();
            if (cable) relay.counters(cable, &counters);
            for (int i = 0; i < 2; i++)
                if (!g[i].error.empty()) errors += (errors.empty() ? "" : "\n  ") + g[i].id + ": " + g[i].error;
            check(errors.empty(), errors);
            check(measured, "the rooms were never reached");
            if (o.mode == "stagger") {
                char b[120];
                snprintf(b, sizeof b, " fps-from-plug=%.1f/%.1f waiting-for-named=%s", fps[0], fps[1], named ? "yes" : "no");
                extra += b;
                // The first game kept running while the second came late (samples of its frame counter that
                // moved, per second; about 29.5 when nothing stalls, with the 15 ms sampling).
                check(fps[0] >= kStaggerFloor, "the first game ran at " + std::to_string(fps[0]) +
                                                   " sampled frames per second from plug to room, under " +
                                                   std::to_string(kStaggerFloor));
            }
            return false;
        };

        std::vector<uint8_t> victim_save;
        if (play_round(0)) {
            if (off) {
                victim_save = close_game(g[victim]);
                relay.close_port((uint64_t)victim + 1);
                check(valid_save(g[victim].id, victim_save), g[victim].id + ": its save after the turn off is not valid");
                extra += " off=" + g[victim].id;
            }
            check(relay.cables().empty(), "the cable is still there after the pull");
            // Whoever still runs must go on at speed for 5 s: its frame counter moving, no still over 2 s.
            for (int i = 0; i < 2; i++) {
                if (i == victim) continue;
                std::lock_guard<std::mutex> lock(g[i].m);
                g[i].longest_still = 0;
                g[i].moves = 0;
                g[i].answers = 0;
                g[i].longest_quiet = 0;
                g[i].sampling = true;
            }
            const auto from = Clock::now();
            std::string seen = "not-seen-in-5s";
            while (since(from) < 5) {
                Sleep(50);
                // The first generation: the game that drove the clock sees the cable gone once it next
                // sends (status no longer 2, or 0xFF received); where it does not send in these 5 s,
                // only the frame rate shows that no transfer hangs.
                for (int i = 0; i < 2 && seen == "not-seen-in-5s" && unplug; i++) {
                    if (drove[i] != 2) continue;
                    std::vector<uint8_t> st, rx;
                    if (g[i].channel.read(linkplay::kSerialStatus, 1, &st) && g[i].channel.read(linkplay::kSerialReceived, 1, &rx) &&
                        st.size() == 1 && rx.size() == 1) {
                        if (st[0] != 2) seen = "closed-the-link";
                        else if (rx[0] == 0xFF) seen = "0xFF";
                    }
                }
            }
            for (int i = 0; i < 2; i++) {
                if (i == victim) continue;
                g[i].sampling = false;
                std::lock_guard<std::mutex> lock(g[i].m);
                const double took = since(from), rate = g[i].answers / took;
                char b[160];
                snprintf(b, sizeof b, " after-pull[%d]=%.0f-answers/s,quiet=%.2fs,counter=%.1f/s", i, rate, g[i].longest_quiet,
                         g[i].moves / took);
                extra += b;
                // About 50 answers a second at the 15 ms sampling when the emulator runs freely.
                check(rate >= 20 && g[i].longest_quiet <= 2.0,
                      g[i].id + ": RetroArch did not go on after the pull (" + std::to_string(rate) +
                          " memory reads answered a second, none for " + std::to_string(g[i].longest_quiet) + " s)");
            }
            if (unplug) extra += std::string(" driver-saw=") + (drove[0] == 2 || drove[1] == 2 ? seen : "no-driver-yet");
            // Again. A game that still runs is reset as its cartridge asks (A+B+SELECT+START, held until
            // its memory shows the reset, at most 20 s: a game caught in the party block may not read
            // its buttons); one that does not reset is turned off as the app turns it off and started
            // again from its save, as a player would. The turned-off game starts from its save. Then a
            // new cable, and the trade or battle once more.
            pulled = false;
            cable = 0;
            auto restart = [&](int i, const std::vector<uint8_t>& save) {
                const auto rom = roms.find(o.game[i]);
                const uint16_t port = relay.open_port((uint64_t)i + 1);
                check(port != 0, "no link port for the game started again");
                launch(g[i], o, rom->second, port, i, &save);
                g[i].start_sampler(t0);
            };
            for (int i = 0; i < 2; i++) {
                if (i == victim) continue;
                const bool done = reset_by_buttons(g[i], 20);
                extra += " " + g[i].id + (done ? "=reset" : "=restarted");
                if (done) continue;
                relay.unplug_game((uint64_t)i + 1);
                const std::vector<uint8_t> save = close_game(g[i]);
                relay.close_port((uint64_t)i + 1);
                check(valid_save(g[i].id, save), g[i].id + ": its save after the turn off is not valid");
                restart(i, save);
            }
            if (off) restart(victim, victim_save);
            play_round(1);
            check(cable != 0, "no new cable after the pull");
        }

        std::vector<uint8_t> after[2];
        for (int i = 0; i < 2; i++) after[i] = close_game(g[i]);
        for (int i = 0; i < 2; i++) check(valid_save(g[i].id, after[i]), g[i].id + ": the save after quit is not valid");
        Party start[2] = {party_in_save(g[0].id, g[0].start_save), party_in_save(g[1].id, g[1].start_save)};
        for (int i = 0; i < 2; i++) check(!start[i].mons.empty(), g[i].id + ": a start save has no party");
        check(start[0].mons[0] != start[1].mons[0], "the two start saves cannot be told apart");
        const Party now[2] = {party_in_save(g[0].id, after[0]), party_in_save(g[1].id, after[1])};
        if (battle) {
            check(results[0] != 2 && results[1] != 2 && results[0] == -results[1], "the two games disagree about who won");
            for (int i = 0; i < 2; i++) {
                const std::string d = party_differences(g[i].id, start[i], now[i]);
                check(d.empty(), g[i].id + ": a battle changed what a trade carries in its party (" + d + ")");
            }
        } else if (!pulls) {
            // Each trade gives the first Pokémon of each party, and the one received goes to the end.
            // Play that through from the start saves (one trade, or three in a soak) and compare what a
            // trade carries unchanged; the second copy's first Pokémon has another OT ID.
            Party want[2] = {start[0], start[1]};
            const int trades = o.mode == "soak" ? 3 : 1;
            for (int t = 0; t < trades; t++) trade_first(want[0], want[1]);
            for (int i = 0; i < 2; i++) {
                const std::string d = party_differences(g[i].id, want[i], now[i]);
                check(d.empty(), g[i].id + ": the save does not hold the party the " + std::to_string(trades) +
                                     " trade(s) give (" + d + ")");
            }
        } else {
            // A pull may come before or after a game stored the first trade; on a real cable, too, the
            // two can then differ. Each side either stored it or not, and the trade after the pull
            // follows. In the receptionist's menu no trade has begun, so neither stored it.
            std::string matched;
            for (int k = 0; k < 4 && matched.empty(); k++) {
                const bool kept[2] = {(k & 1) != 0, (k & 2) != 0};
                if ((kept[0] || kept[1]) && phase == 0) continue;
                Party want[2] = {start[0], start[1]};
                Party first[2] = {start[0], start[1]};
                trade_first(first[0], first[1]);
                for (int i = 0; i < 2; i++)
                    if (kept[i]) want[i] = first[i];
                trade_first(want[0], want[1]);
                if (party_differences(g[0].id, want[0], now[0]).empty() && party_differences(g[1].id, want[1], now[1]).empty())
                    matched = kept[0] && kept[1] ? "both" : kept[0] ? g[0].id + "-only" : kept[1] ? g[1].id + "-only" : "neither";
            }
            if (matched.empty()) {
                Party want[2] = {start[0], start[1]};
                trade_first(want[0], want[1]);
                check(false, "the parties match no outcome of a pull and one more trade (from the start saves: " + g[0].id + " " +
                                 party_differences(g[0].id, want[0], now[0]) + "; " + g[1].id + " " +
                                 party_differences(g[1].id, want[1], now[1]) + ")");
            }
            extra += " first-trade-stored=" + matched;
        }
        check(pause <= 2.0, "the connect pause was longer than 2 s");
        r.ok = true;
    } catch (const std::exception& e) {
        if (meeting) meeting->cancel();
        {
            std::lock_guard<std::mutex> lock(active_m);
            for (auto* a : active)
                if (a) a->stop();
        }
        for (auto& t : players)
            if (t.joinable()) t.join();
        for (Game& x : g) {
            try {
                if (x.process) close_game(x);
            } catch (const std::exception&) {
            }
        }
        r.line = e.what();
        if (cable) relay.counters(cable, &counters);
    }
    char b[400];
    snprintf(b, sizeof b,
             "%s run %d %s%s%s %s,%s %.0fs connect-pause=%.2fs(side %d, %.1fs after plug) frames=%llu/%llu answered=%llu "
             "stand-ins=%llu at-once=%llu carried=%llu late=%llu forgotten=%llu one-exchange=%llu longest-wait=%.0fms",
             r.ok ? "PASS" : "FAIL", run, o.mode.c_str(), unplug ? "@" : "", unplug ? o.at.c_str() : "", o.game[0].c_str(),
             o.game[1].c_str(), since(t0), pause, pause_side, pause_at, (unsigned long long)counters.frames[0],
             (unsigned long long)counters.frames[1], (unsigned long long)counters.answered,
             (unsigned long long)counters.stand_ins, (unsigned long long)counters.withheld, (unsigned long long)counters.carried,
             (unsigned long long)counters.dropped_late, (unsigned long long)counters.forgotten,
             (unsigned long long)counters.one_exchange, counters.longest_wait * 1000);
    r.line = std::string(b) + extra + (r.line.empty() ? "" : "\n  " + r.line);
    relay.set_log([](const std::string&) {}); // nothing writes to the file after it is closed
    relay.set_trace(nullptr);
    g_mark = nullptr;
    if (relay_log) fclose(relay_log);
    if (trace) fclose(trace);
    if (r.ok) {
        std::error_code ec;
        for (Game& x : g) fs::remove_all(x.dir, ec);
    }
    return r;
}

// --- second-generation saves for the cable checks

struct Mon2 {
    uint8_t species, moves[4], pp[4];
    uint32_t exp;
    const char* name;
};

void put16(std::vector<uint8_t>& v, size_t at, int x) {
    v[at] = (uint8_t)(x >> 8);
    v[at + 1] = (uint8_t)x;
}

std::vector<uint8_t> text_bytes(const char* t, size_t n) {
    std::vector<uint8_t> out(n, 0x50);
    for (size_t i = 0; t[i] && i < n - 1; i++) out[i] = (uint8_t)(0x80 + (t[i] - 'A'));
    return out;
}

// A level 5 Pokémon as the party holds it (48 bytes), caught by the player.
std::vector<uint8_t> party_mon(const Mon2& m, const std::vector<uint8_t>& id) {
    std::vector<uint8_t> v(48, 0);
    v[0] = m.species;
    for (int i = 0; i < 4; i++) v[2 + i] = m.moves[i], v[23 + i] = m.pp[i];
    v[6] = id[0], v[7] = id[1];
    v[8] = (uint8_t)(m.exp >> 16), v[9] = (uint8_t)(m.exp >> 8), v[10] = (uint8_t)m.exp;
    v[21] = 0xAA, v[22] = 0xAA;
    v[27] = 70; // happiness
    v[31] = 5;  // level
    put16(v, 34, 20);
    put16(v, 36, 20);
    for (int k = 38; k < 48; k += 2) put16(v, k, 11);
    return v;
}

void until2(int seconds, const char* what, linkplay::Gen2Player& p, const std::function<bool()>& done) {
    const auto end = Clock::now() + std::chrono::seconds(seconds);
    while (!done())
        if (Clock::now() > end)
            throw std::runtime_error(std::string("not reached in ") + std::to_string(seconds) + " s: " + what + "\n" +
                                     p.last_screen());
}

// A new game to the bedroom, then: a party of two, the trade rooms opened (the Mystery Egg was
// given to Elm), a warp to the second floor of the Pokémon Center, in front of the trade
// receptionist, and saved there. Muted, achievements off; memory writes only in this test run.
void make_cable_save(const Options& o, const std::string& id, const Rom& rom, const fs::path& out) {
    Game g;
    g.id = id;
    g.dir = o.work / ("save-" + id);
    std::error_code ec;
    fs::remove_all(g.dir, ec);
    // A blank cartridge: the game starts a new game.
    const fs::path blank = o.work / "blank.sav";
    std::vector<uint8_t> zeros(0x8000, 0);
    std::string error;
    check(platform::write_file_atomic(blank, zeros.data(), zeros.size(), &error), error);
    Options with = o;
    with.saves = o.work;
    for (const auto& sub : app::session_subfolders()) fs::create_directories(g.dir / sub);
    fs::copy_file(blank, o.work / (id.substr(4) + "_cable.sav"), fs::copy_options::overwrite_existing, ec);
    launch(g, with, rom, 0, 0);
    {
        linkplay::Gen2Player p(*g.pad, id, 5);
        const auto& r = p.r2;
        const char* preset = id == "pokecrystal" ? ">CHRIS" : id == "pokesilver" ? ">SILVER" : ">GOLD";
        p.wait_frames(30);
        until2(300, "the bedroom", p, [&] {
            const auto m = p.bytes(r.map_group, 2);
            if (m[0] == 24 && m[1] == 7 && p.still()) return true;
            const auto s = p.screen();
            if (linkplay::Player::has(s, "NEW NAME")) p.tap(linkplay::Player::has(s, preset) ? linkplay::kA : linkplay::kDown);
            else p.tap(linkplay::kA);
            p.wait_frames(12); // the menu moves before the next look
            return false;
        });
        p.wait_frames(120);
        printf("  %s: in the bedroom%s\n", id.c_str(), p.where().c_str());
        fflush(stdout);
        // The party.
        const auto pid = p.bytes(id == "pokecrystal" ? 0xD47B : 0xD1A1, 2);
        const auto name = p.bytes(r.player_name, 11);
        Mon2 mons[2];
        if (id == "pokegold") mons[0] = {155, {33, 43, 0, 0}, {35, 30, 0, 0}, 135, "CYNDAQUIL"}, mons[1] = {16, {33, 0, 0, 0}, {35, 0, 0, 0}, 135, "PIDGEY"};
        else if (id == "pokesilver") mons[0] = {158, {10, 43, 0, 0}, {35, 30, 0, 0}, 135, "TOTODILE"}, mons[1] = {161, {33, 111, 0, 0}, {35, 40, 0, 0}, 125, "SENTRET"};
        else mons[0] = {152, {33, 45, 0, 0}, {35, 40, 0, 0}, 135, "CHIKORITA"}, mons[1] = {163, {33, 45, 0, 0}, {35, 40, 0, 0}, 125, "HOOTHOOT"};
        std::vector<uint8_t> head = {2, mons[0].species, mons[1].species, 0xFF, 0, 0, 0, 0};
        std::vector<uint8_t> structs;
        for (const Mon2& m : mons) {
            const auto v = party_mon(m, pid);
            structs.insert(structs.end(), v.begin(), v.end());
        }
        std::vector<uint8_t> ots, nicks;
        for (const Mon2& m : mons) {
            ots.insert(ots.end(), name.begin(), name.end());
            const auto n = text_bytes(m.name, 11);
            nicks.insert(nicks.end(), n.begin(), n.end());
        }
        const uint32_t party = r.party;
        check(g.channel.write(party, head) && g.channel.write(party + 8, structs) &&
                  g.channel.write(party + 8 + 6 * 48, ots) && g.channel.write(party + 8 + 6 * 48 + 6 * 11, nicks),
              "cannot write the party");
        // EVENT_GAVE_MYSTERY_EGG_TO_ELM (flag 31): the Cable Club is open.
        const uint8_t flags = p.byte(r.events + 3);
        check(g.channel.write(r.events + 3, {(uint8_t)(flags | 0x80)}), "cannot write the event flag");
        p.wait_frames(10);
        check(p.byte(r.party) == 2, "the party was not written");
        // A warp, as a door does: to warp 1 of the second floor (the stairs).
        check(g.channel.write(r.next_warp, {1, linkplay::kCableClub, linkplay::kPokecenter2F}) &&
                  g.channel.write(r.entry_method, {0xF5}) && g.channel.write(r.map_status, {1}),
              "cannot write the warp");
        until2(30, "the second floor", p, [&] {
            p.wait_frames(10);
            return p.map_is(linkplay::kPokecenter2F) && p.still();
        });
        p.wait_frames(60);
        printf("  %s: on the second floor%s\n", id.c_str(), p.where().c_str());
        fflush(stdout);
        p.set_room(false);
        p.walk_to_counter();
        p.save_game();
    }
    const auto sav = close_game(g);
    check(app::gen2::detect(sav) != app::gen2::Layout::None, id + ": the new save is not valid");
    check(platform::write_file_atomic(out, sav.data(), sav.size(), &error), error);
    printf("  %s: %s\n", id.c_str(), platform::path_utf8(out).c_str());
    fflush(stdout);
}

int run_saves(int argc, char** argv) {
    Options o;
    for (int i = 2; i < argc; ++i) {
        const std::string key = argv[i];
        if (key == "--mute") {
            o.muted = true;
            continue;
        }
        check(++i < argc, "missing value for " + key);
        const std::string v = argv[i];
        if (key == "--runtime-dir") o.runtime = fs::absolute(platform::path_from_utf8(v));
        else if (key == "--roms") o.roms = fs::absolute(platform::path_from_utf8(v));
        else if (key == "--work") o.work = fs::absolute(platform::path_from_utf8(v));
        else throw std::runtime_error("unknown option " + key);
    }
    check(o.muted && !o.runtime.empty() && !o.roms.empty() && !o.work.empty(),
          "expected --mute --runtime-dir DIR --roms DIR --work DIR");
    check(app::commands_protected(platform::path_utf8(o.runtime / "retroarch.exe")),
          "the runtime needs its inbound block rule");
    std::string error;
    const auto catalog = app::parse_games_json(platform::read_text(platform::exe_dir() / "games.json"), &error);
    check(!catalog.empty(), "games.json beside link-check: " + error);
    const auto roms = find_roms(o.roms, catalog);
    fs::create_directories(o.work);
    const auto env = o.work / "appdata";
    fs::create_directories(env);
    check(SetEnvironmentVariableW(L"APPDATA", env.c_str()) && SetEnvironmentVariableW(L"LOCALAPPDATA", env.c_str()),
          "cannot isolate the game environment");
    for (const char* id : {"pokegold", "pokesilver", "pokecrystal"}) {
        const auto rom = roms.find(id);
        check(rom != roms.end(), std::string(id) + " is not in the ROMs folder");
        make_cable_save(o, id, rom->second, o.work / (std::string(id).substr(4) + "_cable.sav"));
    }
    puts("PASS cable-saves");
    return 0;
}

int run(int argc, char** argv) {
    Options o;
    check(argc >= 4, "usage: link-check cable trade|battle|soak|stagger|unplug|off <gameA>,<gameB> --mute --runtime-dir DIR "
                     "--roms DIR --saves DIR --work DIR [--at menu|block|animation|battle] [--runs N] [--seed N] [--speed N]");
    o.mode = argv[2];
    check(o.mode == "trade" || o.mode == "battle" || o.mode == "soak" || o.mode == "stagger" || o.mode == "unplug" ||
              o.mode == "off",
          "unknown mode " + o.mode);
    const std::string pair = argv[3];
    const size_t comma = pair.find(',');
    check(comma != std::string::npos, "expected <gameA>,<gameB>");
    o.game[0] = pair.substr(0, comma);
    o.game[1] = pair.substr(comma + 1);
    for (int i = 4; i < argc; ++i) {
        const std::string key = argv[i];
        if (key == "--mute") {
            o.muted = true;
            continue;
        }
        if (key == "--no-withhold") {
            o.no_withhold = true;
            continue;
        }
        check(++i < argc, "missing value for " + key);
        const std::string v = argv[i];
        if (key == "--runtime-dir") o.runtime = fs::absolute(platform::path_from_utf8(v));
        else if (key == "--roms") o.roms = fs::absolute(platform::path_from_utf8(v));
        else if (key == "--saves") o.saves = fs::absolute(platform::path_from_utf8(v));
        else if (key == "--work") o.work = fs::absolute(platform::path_from_utf8(v));
        else if (key == "--runs") o.runs = std::max(1, atoi(v.c_str()));
        else if (key == "--speed") o.speed = std::min(8.0, std::max(1.0, atof(v.c_str())));
        else if (key == "--seed") o.seed = (uint32_t)strtoul(v.c_str(), nullptr, 10);
        else if (key == "--at") o.at = v;
        else throw std::runtime_error("unknown option " + key);
    }
    check(o.muted, "every game runs muted: --mute is required");
    if (o.mode == "unplug")
        check(std::find(std::begin(kPhases), std::end(kPhases), o.at) != std::end(kPhases),
              "unplug needs --at menu|block|animation|battle");
    else check(o.at.empty(), "--at is for unplug only");
    // The pull checks run at real speed: the frame rate after it is judged against the wall clock.
    if (o.mode == "unplug" || o.mode == "off") check(o.speed == 1, o.mode + " runs at --speed 1 only");
    check(!o.runtime.empty() && !o.roms.empty() && !o.saves.empty() && !o.work.empty(),
          "--runtime-dir, --roms, --saves and --work are required");
    check(app::commands_protected(platform::path_utf8(o.runtime / "retroarch.exe")),
          "the runtime needs its inbound block rule (the link needs the command interface)");
    std::string error;
    const auto catalog = app::parse_games_json(platform::read_text(platform::exe_dir() / "games.json"), &error);
    check(!catalog.empty(), error);
    const auto roms = find_roms(o.roms, catalog);
    fs::create_directories(o.work);
    const auto env = o.work / "appdata";
    fs::create_directories(env);
    check(SetEnvironmentVariableW(L"APPDATA", env.c_str()) && SetEnvironmentVariableW(L"LOCALAPPDATA", env.c_str()),
          "cannot isolate the game environment");
    int passed = 0;
    for (int run = 1; run <= o.runs; run++) {
        const Result r = run_one(o, run, roms);
        printf("%s\n", r.line.c_str());
        fflush(stdout);
        passed += r.ok;
    }
    const std::string mode = o.mode + (o.at.empty() ? "" : "@" + o.at);
    printf("%s cable %s %s,%s: %d of %d runs passed\n", passed == o.runs ? "PASS" : "FAIL", mode.c_str(), o.game[0].c_str(),
           o.game[1].c_str(), passed, o.runs);
    return passed == o.runs ? 0 : 1;
}

} // namespace

int cable_main(int argc, char** argv) {
    try {
        if (std::string(argv[1]) == "cable-saves") return run_saves(argc, argv);
        return run(argc, argv);
    } catch (const std::exception& e) {
        fprintf(stderr, "FAIL cable: %s\n", e.what());
        return 1;
    }
}
