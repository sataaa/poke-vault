// link-check cable: two games in the game runtime joined by the host's link cable relay.
//
//   link-check cable trade|battle|soak <gameA>,<gameB> --mute --runtime-dir DIR --roms DIR --saves DIR
//                    --work DIR [--runs N] [--seed N]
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
// Pokémon. One line per run, then a summary. Exit code 0 only when every run passed.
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
    std::string mode, game[2];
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
    std::unique_ptr<platform::RetroArchProcess> process;
    std::unique_ptr<linkplay::RuntimePad> pad;
    // the frame sampler
    std::atomic<bool> sampling{false}, stop_sampler{false};
    std::thread sampler;
    std::mutex m;
    double longest_still = 0, still_from = -1;
    uint64_t moves = 0; // counter changes while sampling
    uint32_t counter_address = 0;
    std::string error;

    void start_sampler(Clock::time_point t0) {
        sampler = std::thread([this, t0] {
            std::vector<uint8_t> last, now;
            double changed = since(t0);
            while (!stop_sampler) {
                if (channel.read(counter_address, 2, &now)) {
                    const double t = since(t0);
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

void launch(Game& g, const Options& o, const Rom& rom, uint16_t link_port, int slot) {
    std::string error;
    for (const auto& sub : app::session_subfolders()) fs::create_directories(g.dir / sub);
    g.working = app::session_save_file(g.dir, app::save_content_name(rom.file, rom.inner));
    g.start_save = platform::read_bytes(start_save_of(o, g.id));
    check(g.start_save.size() == 0x8000, "no 32 KiB start save for " + g.id + ": " +
                                              platform::path_utf8(start_save_of(o, g.id)));
    if (slot == 1) {
        mark_second_copy(g.id, g.start_save);
        check(valid_save(g.id, g.start_save), g.id + ": the marked copy of the start save is not valid");
    }
    check(platform::write_file_atomic(g.working, g.start_save.data(), g.start_save.size(), &error), error);
    check(g.channel.open(true, false), "cannot open the test command channel");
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
    std::vector<std::vector<uint8_t>> ots; // OT name and OT ID of each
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

Party party_in_save(const std::string& id, const std::vector<uint8_t>& sav) {
    Party p;
    const PartyAt a = party_at(id);
    p.count = sav[a.at];
    for (int i = 0; i < p.count && i < 6; i++) {
        p.species.push_back(sav[a.at + 1 + i]);
        std::vector<uint8_t> ot(sav.begin() + a.ots + i * 11, sav.begin() + a.ots + i * 11 + 11);
        const size_t idat = a.mons + i * a.size + ot_id_offset(id);
        ot.push_back(sav[idat]);
        ot.push_back(sav[idat + 1]);
        p.ots.push_back(ot);
    }
    return p;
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
    const auto limit = Clock::now() + std::chrono::seconds(60);
    while (!plugged) { // the cable goes in once both stand in the Pokémon Center
        check(Clock::now() < limit, "the cable was never plugged in");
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

constexpr double kStaggerFloor = 20.0;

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
    Game g[2];
    linkplay::Meeting meeting;
    std::atomic<int> in_room{0}, at_center{0};
    std::atomic<bool> plugged{false};
    std::thread players[2];
    std::string errors, extra;
    double pause = 0, pause_at = 0;
    int pause_side = -1;
    app::CableCounters counters;
    uint64_t cable = 0;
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
        int results[2] = {2, 2};
        const bool battle = o.mode == "battle";
        std::atomic<int> done{0};
        // A side that fails stops the other at once, wherever it waits, instead of letting it run
        // into its own limit on a game that will not go on.
        std::mutex active_m;
        linkplay::Player* active[2] = {nullptr, nullptr};
        auto side = [&](int i, auto& p) {
            {
                std::lock_guard<std::mutex> lock(active_m);
                active[i] = &p;
            }
            try {
                play_side(p, i, o, meeting, in_room, at_center, plugged, battle, &results[i]);
            } catch (const linkplay::Interrupted&) {
                g[i].error = "stopped: the other game failed";
            } catch (const std::exception& e) {
                g[i].error = std::string(e.what()) + "\n" + p.last_screen();
            }
            std::lock_guard<std::mutex> lock(active_m);
            active[i] = nullptr;
            if (!g[i].error.empty() && active[1 - i]) active[1 - i]->stop();
        };
        for (int i = 0; i < 2; i++)
            players[i] = std::thread([&, i] {
                try {
                    if (gen2(g[i].id)) {
                        linkplay::Gen2Player p(*g[i].pad, g[i].id, o.seed * 7 + run * 2 + i);
                        side(i, p);
                    } else {
                        linkplay::Player p(*g[i].pad, g[i].id, o.seed * 7 + run * 2 + i);
                        side(i, p);
                    }
                } catch (const std::exception& e) {
                    g[i].error = e.what();
                }
                if (!g[i].error.empty()) {
                    g[i].channel.screenshot(); // into the session's screenshots folder, for the person reading the failure
                    meeting.cancel();
                }
                done++;
            });
        // The cable goes in once both stand in the Pokémon Center ("the cable" meeting waits for it).
        double plugged_at = -1;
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
                    if (g[i].longest_still > pause) {
                        pause = g[i].longest_still;
                        pause_at = g[i].still_from - plugged_at;
                        pause_side = i;
                    }
                }
            }
        }
        for (auto& t : players) t.join();
        if (cable) relay.counters(cable, &counters);
        for (int i = 0; i < 2; i++)
            if (!g[i].error.empty()) errors += (errors.empty() ? "" : "\n  ") + g[i].id + ": " + g[i].error;
        check(errors.empty(), errors);
        check(measured, "the rooms were never reached");
        std::vector<uint8_t> after[2];
        for (int i = 0; i < 2; i++) after[i] = close_game(g[i]);
        for (int i = 0; i < 2; i++) check(valid_save(g[i].id, after[i]), g[i].id + ": the save after quit is not valid");
        if (battle) {
            check(results[0] != 2 && results[1] != 2 && results[0] == -results[1], "the two games disagree about who won");
        } else {
            // Each trade gives the first Pokémon of each party, and the one received goes to the end.
            // Play that through from the start saves (one trade, or three in a soak) and compare
            // species, OT names and IDs; the second copy's first Pokémon has another ID.
            Party want[2] = {party_in_save(g[0].id, g[0].start_save), party_in_save(g[1].id, g[1].start_save)};
            for (int i = 0; i < 2; i++) check(!want[i].ots.empty(), g[i].id + ": a start save has no party");
            check(want[0].ots[0] != want[1].ots[0], "the two start saves cannot be told apart");
            const int trades = o.mode == "soak" ? 3 : 1;
            for (int t = 0; t < trades; t++) {
                const uint8_t sp0 = want[0].species[0], sp1 = want[1].species[0];
                const auto ot0 = want[0].ots[0], ot1 = want[1].ots[0];
                for (int i = 0; i < 2; i++) {
                    want[i].species.erase(want[i].species.begin());
                    want[i].ots.erase(want[i].ots.begin());
                }
                want[0].species.push_back(sp1);
                want[0].ots.push_back(ot1);
                want[1].species.push_back(sp0);
                want[1].ots.push_back(ot0);
            }
            for (int i = 0; i < 2; i++) {
                const Party now = party_in_save(g[i].id, after[i]);
                check(now.species == want[i].species && now.ots == want[i].ots,
                      g[i].id + ": the save does not hold the party the " + std::to_string(trades) + " trade(s) give");
            }
        }
        if (o.mode == "stagger") {
            char b[120];
            snprintf(b, sizeof b, " fps-from-plug=%.1f/%.1f waiting-for-named=%s", fps[0], fps[1], named ? "yes" : "no");
            extra = b;
            // The first game kept running while the second came late (samples of its frame counter that
            // moved, per second; about 29.5 when nothing stalls, with the 15 ms sampling).
            check(fps[0] >= kStaggerFloor, "the first game ran at " + std::to_string(fps[0]) +
                                               " sampled frames per second from plug to room, under " +
                                               std::to_string(kStaggerFloor));
        }
        check(pause <= 2.0, "the connect pause was longer than 2 s");
        r.ok = true;
    } catch (const std::exception& e) {
        meeting.cancel();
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
             "%s run %d %s %s,%s %.0fs connect-pause=%.2fs(side %d, %.1fs after plug) frames=%llu/%llu answered=%llu "
             "stand-ins=%llu at-once=%llu carried=%llu late=%llu forgotten=%llu one-exchange=%llu longest-wait=%.0fms",
             r.ok ? "PASS" : "FAIL", run, o.mode.c_str(), o.game[0].c_str(), o.game[1].c_str(), since(t0), pause, pause_side,
             pause_at, (unsigned long long)counters.frames[0], (unsigned long long)counters.frames[1],
             (unsigned long long)counters.answered, (unsigned long long)counters.stand_ins,
             (unsigned long long)counters.withheld, (unsigned long long)counters.carried, (unsigned long long)counters.dropped_late,
             (unsigned long long)counters.forgotten, (unsigned long long)counters.one_exchange,
             counters.longest_wait * 1000);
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
    check(argc >= 4, "usage: link-check cable trade|battle|soak <gameA>,<gameB> --mute --runtime-dir DIR --roms DIR "
                     "--saves DIR --work DIR [--runs N] [--seed N] [--speed N]");
    o.mode = argv[2];
    check(o.mode == "trade" || o.mode == "battle" || o.mode == "soak" || o.mode == "stagger", "unknown mode " + o.mode);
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
        else throw std::runtime_error("unknown option " + key);
    }
    check(o.muted, "every game runs muted: --mute is required");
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
    printf("%s cable %s %s,%s: %d of %d runs passed\n", passed == o.runs ? "PASS" : "FAIL", o.mode.c_str(),
           o.game[0].c_str(), o.game[1].c_str(), passed, o.runs);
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
