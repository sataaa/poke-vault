// link-check -- plays pairs of real games over the host's link cable, without a
// person and without a window, and checks every byte that matters.
//
//   link-check trade|battle|unplug|fault <gameA>,<gameB> --games DIR --saves DIR --work DIR
//              [--catalog FILE] [--runs N] [--seed N] [--jobs N] [--load-every N]
//              [--phase counter|menu|block|animation|battle|alone|replug|off|kill|stall]
//
//   --games   folder of installed games (one folder per game id)
//   --saves   folder with the starting saves (<game>_viridian_pc_pokedex.sav with
//             <game> = red, blue, yellow); only read
//   --work    scratch folder: one data folder per run; runs that pass are removed
//   --runs    repetitions (default 1); run N uses seed + N
//   --jobs    pairs at the same time, at most 4 (the host's limit per game)
//   --load-every  every Nth run is made while all processor cores are busy; these
//             runs come last, and the frame rate is not checked in them
//   --phase   unplug: pull the cable only in this phase (counter, menu, block, animation, battle);
//             fault: only this one (default: all of them, --runs times each)
//
// `fault` joins two games that already run. alone: one player talks to the receptionist
// while the other game stands in its title menu. The others happen in the middle of the
// party block: replug takes the cable out and puts it back in at once, off turns one game
// off, kill ends one game's process, stall suspends the process of the game that follows the clock for 5 s.
//
// It uses the host's own Session, SaveLibrary, SpokeProcess and LinkBroker: all
// of the app but its window. Each run is a child process with LOCALAPPDATA set
// to its own data folder, because the games write their logs there. Games are muted.
//
// One line per run, then a summary. Exit code 0 only when every run passed. A battle that the
// cartridges themselves cannot play is VOID and made again with another seed.
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "Gen1Player.hpp"
#include "app/Catalogue.hpp"
#include "app/Gen1Save.hpp"
#include "app/LinkBroker.hpp"
#include "app/SaveLibrary.hpp"
#include "app/Session.hpp"
#include "platform/Log.hpp"

namespace fs = std::filesystem;
using namespace pv;
using linkplay::Clock;
using linkplay::Player;
using linkplay::Stage;

namespace {

struct Options {
    std::string mode, game[2], phase;
    fs::path games, saves, work, catalog = "games.json";
    int runs = 1, jobs = 1, load_every = 0;
    uint32_t seed = 1;
    bool one = false, load = false; // child process: a single run; the processor is kept busy meanwhile
};

const char* const kPhases[] = {"counter", "menu", "block", "animation", "battle"};
const char* const kFaults[] = {"alone", "replug", "off", "kill", "stall"};
// The phases of a mode that has any.
std::vector<std::string> phases_of(const std::string& mode) {
    if (mode == "unplug") return {std::begin(kPhases), std::end(kPhases)};
    if (mode == "fault") return {std::begin(kFaults), std::end(kFaults)};
    return {};
}
constexpr size_t kPartySram = 0x2F2C; // party block in the save, same layout as in RAM

std::vector<uint8_t> read_file(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
double seconds_since(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }

std::string save_file_name(const std::string& game) {
    return game.substr(4) + "_viridian_pc_pokedex.sav"; // pokered -> red_...
}

// A session as the automated player sees it.
struct SessionGame : linkplay::Game {
    app::Session& session;
    explicit SessionGame(app::Session& s) : session(s) {}
    bool read(uint32_t address, uint32_t length, std::vector<uint8_t>* out) override {
        return session.read_ram(false, address, length, out);
    }
    void hold(uint32_t buttons) override { session.set_pad(buttons); }
    uint64_t frame() override {
        std::lock_guard<std::mutex> lock(m);
        app::Frame f;
        if (session.take_frame(f, last)) last = f.sequence;
        return last;
    }

private:
    std::mutex m;
    uint64_t last = 0;
};

// What the link packets say, seen from the relay.
struct PacketWatch {
    std::mutex m;
    bool waiting[2] = {false, false};   // a byte of that game is unanswered
    uint8_t last_answer[2] = {0, 0};    // what that game got for its last byte
    uint64_t bytes[2] = {0, 0};         // bytes that game clocked out
    uint64_t overlaps = 0, unmatched = 0;
    uint64_t not_listening = 0, not_listening_in_block = 0;
    uint64_t taken = 0;                 // bytes a game took
    uint64_t crossed = 0;               // both games clocked out a byte at the same moment
    bool in_block = false;
    std::vector<std::string> trace; // everything relayed, written to packets.txt when a run fails
    const Clock::time_point begin = Clock::now();
    void packet(int from, const app::LinkPacket& p) {
        std::lock_guard<std::mutex> lock(m);
        uint32_t stamp;
        memcpy(&stamp, &p[4], 4);
        char line[96];
        snprintf(line, sizeof line, "%9.3f %c %3u %02X %02X %02X %08X", std::chrono::duration<double>(Clock::now() - begin).count(),
                 'A' + from, p[0], p[1], p[2], p[3], stamp);
        trace.push_back(line);
        if (p[0] == 104) { // a byte from the game that drives the clock
            bytes[from]++;
            if (waiting[from]) overlaps++;
            if (waiting[1 - from]) crossed++;
            waiting[from] = true;
        } else if (p[0] == 105) { // the answer
            if (!waiting[1 - from]) unmatched++;
            waiting[1 - from] = false;
            last_answer[1 - from] = p[1];
            if (p[2] != 0) taken++;
            if (p[2] == 0) {
                not_listening++;
                if (in_block) not_listening_in_block++;
            }
        }
    }
    void block(bool on) {
        std::lock_guard<std::mutex> lock(m);
        in_block = on;
    }
    uint8_t last(int game) {
        std::lock_guard<std::mutex> lock(m);
        return last_answer[game];
    }
    uint64_t answered() {
        std::lock_guard<std::mutex> lock(m);
        return taken;
    }
    uint64_t crossings() {
        std::lock_guard<std::mutex> lock(m);
        return crossed;
    }
    void unplugged() {
        std::lock_guard<std::mutex> lock(m);
        waiting[0] = waiting[1] = false;
    }
};

struct Failure : std::runtime_error {
    using std::runtime_error::runtime_error;
};
// The cartridges themselves cannot play this battle (see same_random_numbers).
struct Void : std::runtime_error {
    using std::runtime_error::runtime_error;
};
void require(bool ok, const std::string& what) {
    if (!ok) throw Failure(what);
}

// Both games must use the ten random numbers of the one that drives the clock, or the battle
// drifts apart. The following game skips zeros in front of the list it received, because it
// takes them for filler. So when the first number is 0 (once in 253 battles) its list starts one
// number later: a bug of Red, Blue and Yellow (CableClub_DoBattleOrTrade), with a real cable too.
void same_random_numbers(const std::vector<uint8_t>& driver, const std::vector<uint8_t>& follower) {
    if (driver == follower) return;
    const auto first = std::find_if(driver.begin(), driver.end(), [](uint8_t v) { return v != 0; });
    if (first != driver.begin() && std::equal(first, driver.end(), follower.begin()))
        throw Void("the first random number of the battle is 0, the cartridges cannot stay in step");
    throw Failure("the games have different random numbers");
}

struct Side {
    app::InstalledGame game;
    std::string save_id;
    std::unique_ptr<app::Session> session;
    std::unique_ptr<SessionGame> io;
    std::unique_ptr<Player> player;
    std::vector<uint8_t> first_party; // as sent
    std::string error;
    bool void_run = false;
    int result = 0;
    uint8_t clock = 0xFF; // serial status while linked: 2 = drives the clock
    // frame rate, from frame numbers
    std::vector<std::pair<double, uint64_t>> frames;
    double slowest_fps = 1e9, slowest_at = 0;
    int slowest_stage = 0;
};

// The engine's own counters, written to the game's log when the cable comes out.
std::map<std::string, long long> link_stats(const fs::path& log) {
    std::map<std::string, long long> out;
    std::ifstream f(log);
    std::string line;
    while (std::getline(f, line)) {
        const size_t at = line.find("[LINK] stats:");
        if (at == std::string::npos) continue;
        std::istringstream words(line.substr(at + 13));
        std::string w;
        while (words >> w)
            if (const size_t eq = w.find('='); eq != std::string::npos) out[w.substr(0, eq)] += atoll(w.c_str() + eq + 1);
    }
    return out;
}

void check_save(const Side& s, const app::SaveLibrary& library, std::vector<uint8_t>* data) {
    *data = read_file(library.canonical_path(s.save_id));
    require(app::gen1::check(*data) == app::gen1::Check::Ok, s.save_id + ": the stored save is not valid");
}

void start(Side& s, app::SaveLibrary& library, app::LinkBroker* links, uint64_t number, uint32_t seed) {
    app::SessionSettings set;
    set.game = s.game;
    set.save_id = s.save_id;
    set.volume = 0;
    set.muted = true;
    set.links = links;
    set.link_id = number;
    s.session = std::make_unique<app::Session>(library, set);
    s.io = std::make_unique<SessionGame>(*s.session);
    s.player = std::make_unique<Player>(*s.io, s.game.game.id, seed);
    s.session->start();
}

// Turns the game off as the app does. Fails when it had to be forced.
void turn_off(Side& s) {
    const auto begin = Clock::now();
    s.session->request_turn_off();
    while (!s.session->finished() && seconds_since(begin) < 20) Sleep(5);
    const double took = seconds_since(begin);
    const auto out = s.session->outcome();
    require(out && out->end == app::SessionEnd::TurnedOff, s.save_id + ": turn off did not end cleanly");
    require(out->committed && out->commit_error.empty(), s.save_id + ": the save was not stored");
    require(took < 6, s.save_id + ": turn off took " + std::to_string(took) + " s");
}

void turn_off_both(Side* side) {
    std::string errors[2];
    std::thread t[2];
    for (int i = 0; i < 2; i++)
        t[i] = std::thread([&, i] {
            try {
                turn_off(side[i]);
            } catch (const std::exception& e) {
                errors[i] = e.what();
            }
        });
    for (auto& x : t) x.join();
    for (const auto& e : errors) require(e.empty(), e);
}

// The game's process: a child of this one.
struct GameProcess {
    HANDLE h = NULL;
    explicit GameProcess(const std::string& game) {
        const std::wstring exe = std::wstring(game.begin(), game.end()) + L".exe";
        const HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        PROCESSENTRY32W e = {sizeof e};
        for (BOOL ok = Process32FirstW(list, &e); ok; ok = Process32NextW(list, &e))
            if (e.th32ParentProcessID == GetCurrentProcessId() && _wcsicmp(e.szExeFile, exe.c_str()) == 0)
                h = OpenProcess(PROCESS_TERMINATE | PROCESS_SUSPEND_RESUME, FALSE, e.th32ProcessID);
        CloseHandle(list);
        require(h != NULL, "no process of " + game);
    }
    ~GameProcess() { CloseHandle(h); }
    void kill() { require(TerminateProcess(h, 0xDEAD) != 0, "cannot end the process"); }
    void suspend(bool on) {
        using Call = LONG(NTAPI*)(HANDLE);
        const auto call = (Call)(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), on ? "NtSuspendProcess" : "NtResumeProcess");
        require(call && call(h) >= 0, "cannot suspend or resume the process");
    }
};

constexpr int kVoidExit = 3;

int run_one(const Options& o) {
    const auto begin = Clock::now();
    std::mt19937 rng(o.seed * 2654435761u + 17u);
    // Both cable directions and both orders at the counter.
    const bool swapped = rng() & 1;
    const int late = (int)(rng() & 1), offset = (int)(rng() % 17);
    const bool fault = o.mode == "fault", alone = o.phase == "alone";
    const int phase = fault ? 2 : (int)(std::find(std::begin(kPhases), std::end(kPhases), o.phase) - std::begin(kPhases));

    std::unique_ptr<app::SaveLibrary> library_ptr; // this and the broker outlive the sessions
    app::LinkBroker links;
    Side side[2];
    PacketWatch watch;
    linkplay::Meeting meeting;
    std::string error;
    std::string notes;
    double slowest_fps = 0;
    std::thread play[2];
    try {
        const app::DataPaths paths{o.work / "PokeVault", {}};
        fs::create_directories(paths.logs());
        fs::create_directories(paths.sessions());
        fs::create_directories(paths.saves());
        platform::log_open(paths.host_log());
        library_ptr = std::make_unique<app::SaveLibrary>(paths);
        app::SaveLibrary& library = *library_ptr;
        std::string err;
        library.load(&err);
        const auto text = read_file(o.catalog);
        const auto catalog = app::parse_games_json(std::string(text.begin(), text.end()), &err);
        const auto scan = app::scan_install_root(o.games, catalog);
        library.set_installed(scan.games);
        for (int i = 0; i < 2; i++) {
            for (const auto& g : scan.games)
                if (g.game.id == o.game[i]) side[i].game = g;
            require(!side[i].game.game.id.empty(), o.game[i] + " is not installed");
            const fs::path start_save = o.saves / save_file_name(o.game[i]);
            require(library.import_save(o.game[i], start_save, &side[i].save_id, &err) == app::SaveEdit::Ok,
                    "cannot import " + start_save.string() + " " + err);
        }
        links.observe([&](uint64_t from, uint64_t, const app::LinkPacket& p) { watch.packet((int)from - 1, p); });
        for (int i = 0; i < 2; i++) start(side[i], library, &links, (uint64_t)i + 1, o.seed * 4 + (uint32_t)i);
        if (fault) // two games that run already
            while (side[0].io->frame() < 60 || side[1].io->frame() < 60) {
                require(seconds_since(begin) < 30, "the games do not start");
                Sleep(10);
            }
        auto connect = [&] { return swapped ? links.connect(2, 1) : links.connect(1, 2); };
        const uint64_t cable = connect();
        require(cable != 0, "no cable");

        const bool battle = o.mode == "battle" || (o.mode == "unplug" && o.phase == "battle");
        std::atomic<bool> pulled{false};
        std::atomic<int> finished{0}, talked_again{0};
        int victim_gone = -1; // a game whose process was ended
        auto play_side = [&](int i) {
            Side& s = side[i];
            Player& p = *s.player;
            try {
                if (alone && i != late) {
                    p.to_continue();
                    finished++;
                    return;
                }
                p.boot();
                p.walk_to_counter();
                if (alone) {
                    std::string answer;
                    require(!p.talk_at_counter(&answer) && answer == "reserved for 2",
                            "the receptionist did not wait in vain (" + answer + ")");
                    finished++;
                    return;
                }
                meeting.meet(i, {}, 120, "the counter");
                if (i == late) p.wait_frames(offset);
                // The cartridge itself cannot connect when both receptionists call at the very
                // same moment: each game takes itself for the caller, then offers 0 instead of
                // its "I follow" byte. She sends both players away and they talk to her again.
                // That is the only reason for another try; any other refusal fails the run.
                std::string said;
                for (int tries = 1;; tries++) {
                    const uint64_t crossed = watch.crossings();
                    const bool ok = p.talk_at_counter(&said);
                    const auto theirs = meeting.meet(i, {(uint8_t)ok}, 120, "the receptionist's answer");
                    require(ok == (theirs[0] != 0), "the receptionist connected only one of the games (" + said + ")");
                    if (ok) break;
                    require(tries < 4 && watch.crossings() > crossed, "the receptionist did not connect the games (" + said + ")");
                    if (i == late) talked_again++;
                    if (i == late) p.wait_frames(30);
                }
                s.clock = p.byte(linkplay::kSerialStatus);
                p.wait_frames(p.random(o.mode == "unplug" && o.phase == "menu" ? 150 : 40));
                p.choose_room(battle);
                p.sit_down();
                meeting.meet(i, {}, 60, "PLEASE WAIT!");
                watch.block(true);
                // What this side sends, and after the exchange, what it got.
                auto exchange_done = [&] {
                    std::vector<uint8_t> mine = p.bytes(p.ram.party, linkplay::kPartyBytes);
                    const std::vector<uint8_t> name = p.bytes(p.ram.name, linkplay::kNameBytes);
                    mine.insert(mine.end(), name.begin(), name.end());
                    const auto theirs = meeting.meet(i, mine, 60, "the end of the exchange");
                    std::vector<uint8_t> got = p.bytes(p.ram.enemy_party, linkplay::kPartyBytes);
                    const auto got_name = p.bytes(p.ram.enemy_name, linkplay::kNameBytes);
                    got.insert(got.end(), got_name.begin(), got_name.end());
                    mine.resize(linkplay::kPartyBytes);
                    for (size_t k = 0; k < got.size(); k++) {
                        if (got[k] != theirs[k])
                            throw Failure("byte " + std::to_string(k) + " of the party block differs: sent " +
                                          std::to_string(theirs[k]) + ", received " + std::to_string(got[k]));
                    }
                    return mine;
                };
                if (!battle) {
                    p.wait_for_trade_screen();
                    watch.block(false);
                    s.first_party = exchange_done();
                    meeting.meet(i, {}, 60, "the trade screen");
                    p.wait_frames(p.random(60));
                    p.trade();
                    exchange_done();
                    meeting.meet(i, {}, 60, "the second trade screen");
                } else {
                    s.result = p.battle([&] {
                        if (p.turns() == 1) {
                            watch.block(false);
                            const auto mine = p.bytes(p.ram.random, 10);
                            const auto other = meeting.meet(i, mine, 90, "the first turn");
                            same_random_numbers(s.clock == 2 ? mine : other, s.clock == 2 ? other : mine);
                        }
                        // Both games must agree about both Pokémon before every turn.
                        const auto own = p.bytes(p.ram.battle_hp, 2), foe = p.bytes(p.ram.enemy_hp, 2);
                        const auto theirs = meeting.meet(i, {own[0], own[1], foe[0], foe[1]}, 90, "the next turn");
                        require(own[0] == theirs[2] && own[1] == theirs[3] && foe[0] == theirs[0] && foe[1] == theirs[1],
                                "the games disagree about the HP in turn " + std::to_string(p.turns()));
                        p.wait_frames(p.random(90));
                    });
                }
            } catch (const linkplay::Interrupted&) {
            } catch (const std::exception& e) {
                if (!pulled) {
                    meeting.cancel();
                    s.error = e.what();
                    s.void_run = dynamic_cast<const Void*>(&e) != nullptr;
                    // What the game looks like now, not when the player last read it.
                    std::ofstream ram(o.work / (s.game.game.id + ".ram"), std::ios::binary); // C000-DFFF, FF80-FFFE
                    for (const auto& [from, length] : {std::pair{0xC000u, 0x1000u}, {0xD000u, 0x1000u}, {0xFF80u, 0x7Fu}}) {
                        std::vector<uint8_t> part;
                        if (s.io->read(from, length, &part)) ram.write((const char*)part.data(), (std::streamsize)part.size());
                    }
                    try {
                        p.screen();
                    } catch (const std::exception&) {
                    }
                }
            }
            // After a pull: go on as someone would whose partner is gone.
            if (pulled) {
                try {
                    p.keep_trying();
                } catch (const std::exception&) {
                }
            }
            finished++;
        };
        // On every way out, the players end before anything they use goes away.
        struct EndPlayers {
            std::function<void()> end;
            ~EndPlayers() { end(); }
        } end_players{[&] {
            meeting.cancel();
            for (Side& s : side) s.player->stop();
            for (auto& t : play)
                if (t.joinable()) t.join();
        }};
        for (int i = 0; i < 2; i++) play[i] = std::thread(play_side, i);

        // Watches the frame rates; pulls the cable when it is time.
        auto sample = [&] {
            const double t = seconds_since(begin);
            for (Side& s : side) {
                const uint64_t f = s.io->frame();
                // Not while it starts: the game turns the screen off to load a map, so there are
                // fewer pictures at full speed (about 58 a second over the first 15 s, linked or not).
                if (f == 0 || s.player->stage() == Stage::Boot) {
                    s.frames.clear();
                    continue;
                }
                s.frames.emplace_back(t, f);
                // at least 10 s of pictures, the first second after the start left out
                while (s.frames.size() > 2 && t - s.frames[1].first >= 10) s.frames.erase(s.frames.begin());
                if (t - s.frames[0].first < 10) continue;
                const double fps = (double)(f - s.frames[0].second) / (t - s.frames[0].first);
                if (fps < s.slowest_fps) {
                    s.slowest_fps = fps;
                    s.slowest_at = t;
                    s.slowest_stage = (int)s.player->stage();
                }
            }
        };
        auto phase_now = [&] {
            const Stage a = side[0].player->stage(), b = side[1].player->stage();
            switch (phase) {
            case 0: return a == Stage::Counter && b == Stage::Counter;
            case 1: return a == Stage::Menu && b == Stage::Menu;
            case 2: return a == Stage::Block && b == Stage::Block;
            case 3: return a == Stage::Animation && b == Stage::Animation;
            default: // turn 1 or 2: a battle can be over after two
                return side[0].player->turns() > (int)(o.seed % 2) && side[1].player->turns() > (int)(o.seed % 2);
            }
        };
        const int longest_wait_ms[] = {9000, 1500, 6000, 45000, 9000};
        const bool unplug = o.mode == "unplug";
        double pull_at = -1, next_sample = 0;
        while (finished < 2) {
            Sleep(2);
            const double t = seconds_since(begin);
            if (t >= next_sample) {
                sample();
                next_sample = t + 0.1;
            }
            require(t < 1500, "the run took too long");
            if (!unplug && (!fault || alone)) continue;
            if (pull_at < 0 && phase_now()) pull_at = t + (rng() % (uint32_t)(fault ? 1000 : longest_wait_ms[phase])) / 1000.0;
            if (pull_at >= 0 && t >= pull_at) break;
        }
        std::string errors; // of both: one of them usually only says that the other stopped
        for (const Side& s : side)
            if (!s.error.empty()) errors += (errors.empty() ? "" : "\n  ") + s.game.game.id + ": " + s.error;
        require(errors.empty(), errors);
        if (unplug) {
            require(pull_at >= 0 && finished == 0, "the phase to pull the cable in never came");
            const uint8_t drove[2] = {side[0].player->byte(linkplay::kSerialStatus),
                                      side[1].player->byte(linkplay::kSerialStatus)};
            const uint64_t frame_before[2] = {side[0].io->frame(), side[1].io->frame()};
            const int stage_before = (int)side[0].player->stage();
            const auto pulled_at = Clock::now();
            pulled = true;
            links.unplug(cable);
            for (Side& s : side) s.player->stop();
            meeting.cancel();
            for (auto& t : play) t.join();
            watch.unplugged();
            // Both play on with fresh players.
            for (int i = 0; i < 2; i++) {
                side[i].player = std::make_unique<Player>(*side[i].io, o.game[i], o.seed + 99);
                play[i] = std::thread([&, i] {
                    try {
                        side[i].player->keep_trying();
                    } catch (const std::exception&) {
                    }
                });
            }
            // The game that drives the clock must see "no cable" (0xFF) in its next
            // transfer. It makes one only when the cartridge gets there, which in the
            // trade animation can take a minute. Where its last byte over the cable was 0xFF
            // already this proves nothing ("as_before"); then only the frame rate below shows
            // that no transfer is stuck, because a game waiting for one draws nothing.
            std::string seen = drove[0] == 2 || drove[1] == 2 ? "" : "no clock driver yet";
            double seen_after = 0;
            while (seconds_since(pulled_at) < 120 && (seen.empty() || seconds_since(pulled_at) < 4)) {
                Sleep(20);
                sample();
                for (int i = 0; i < 2 && seen.empty(); i++) {
                    if (drove[i] != 2) continue;
                    std::vector<uint8_t> status, received;
                    require(side[i].session->read_ram(false, linkplay::kSerialStatus, 1, &status) &&
                                side[i].session->read_ram(false, linkplay::kSerialReceived, 1, &received),
                            o.game[i] + ": no answer after the pull");
                    if (status[0] != 2) seen = "closed the link";
                    else if (received[0] == 0xFF) seen = watch.last(i) == 0xFF ? "0xFF_as_before" : "0xFF";
                    seen_after = seconds_since(pulled_at);
                }
            }
            require(!seen.empty(), "the game that drives the clock never saw that the cable is out");
            const double ran = seconds_since(pulled_at);
            for (int i = 0; i < 2; i++) {
                const double fps = (double)(side[i].io->frame() - frame_before[i]) / ran;
                require(fps > 50, o.game[i] + ": only " + std::to_string(fps) + " fps after the pull");
            }
            for (Side& s : side) s.player->stop();
            for (auto& t : play) t.join();
            char buf[160];
            snprintf(buf, sizeof buf, " pulled=%.1fs stage=%d/%s after=%.1fs", pull_at, stage_before, seen.c_str(), seen_after);
            notes += buf;
        } else if (fault && !alone) {
            require(pull_at >= 0 && finished == 0, "the party block never came");
            const int driver = side[0].player->byte(linkplay::kSerialStatus) == 2 ? 0 : 1;
            const int victim = o.phase == "stall" ? 1 - driver : (int)(rng() & 1), other = 1 - victim;
            pulled = true; // from here on the players' own complaints do not count
            // Fresh players for the games that still run; both must go on at speed.
            auto play_on = [&](bool both) {
                for (Side& s : side) s.player->stop();
                meeting.cancel();
                for (auto& t : play) t.join();
                uint64_t before[2];
                for (int i = 0; i < 2; i++) {
                    if (!both && i == victim) continue;
                    before[i] = side[i].io->frame();
                    side[i].player = std::make_unique<Player>(*side[i].io, o.game[i], o.seed + 99);
                    play[i] = std::thread([&, i] {
                        try {
                            side[i].player->keep_trying();
                        } catch (const std::exception&) {
                        }
                    });
                }
                const auto from = Clock::now();
                Sleep(5000);
                for (int i = 0; i < 2; i++) {
                    if (!both && i == victim) continue;
                    const double fps = (double)(side[i].io->frame() - before[i]) / seconds_since(from);
                    require(fps > 50, o.game[i] + ": only " + std::to_string(fps) + " fps after the fault");
                    side[i].player->stop();
                    play[i].join();
                }
            };
            if (o.phase == "off") {
                turn_off(side[victim]);
                require(links.cables().empty(), "the cable is still there");
                play_on(false);
                victim_gone = victim;
                notes += " off=" + o.game[victim];
            } else if (o.phase == "kill") {
                GameProcess(o.game[victim]).kill();
                const auto at = Clock::now();
                while (!links.cables().empty() || !side[victim].session->finished()) {
                    require(seconds_since(at) < 5, "the host did not notice that the game is gone");
                    Sleep(5);
                }
                const auto out = side[victim].session->outcome();
                require(out && out->end == app::SessionEnd::Crashed, "the end of the game does not count as a crash");
                play_on(false);
                victim_gone = victim;
                notes += " killed=" + o.game[victim];
            } else if (o.phase == "stall") {
                GameProcess process(o.game[victim]);
                process.suspend(true);
                const auto from = Clock::now();
                const uint64_t first = side[other].io->frame();
                uint64_t last = first;
                auto last_at = from;
                double longest = 0;
                while (seconds_since(from) < 5) {
                    Sleep(2);
                    const uint64_t f = side[other].io->frame();
                    longest = std::max(longest, seconds_since(last_at));
                    if (f != last) last_at = Clock::now();
                    last = f;
                }
                process.suspend(false);
                char buf[100];
                snprintf(buf, sizeof buf, " stalled=%s longest_still=%.0fms frames=%d", o.game[victim].c_str(), longest * 1000,
                         (int)(last - first));
                notes += buf;
                require(longest < 0.9 && last - first > 200, "the other game did not go on while its peer stood still");
                play_on(true);
                require(links.cables().size() == 1 && links.cables()[0].plugged, "the cable came out");
            } else {
                links.unplug(cable);
                require(connect() != 0, "cannot plug the cable in again at once");
                const auto at = Clock::now();
                while (links.cables().empty() || !links.cables()[0].plugged) {
                    require(seconds_since(at) < 5, "the cable did not go in again");
                    Sleep(1);
                }
                const uint64_t before = watch.answered();
                play_on(true);
                notes += " after_replug=" + std::to_string(watch.answered() - before);
                require(watch.answered() > before + 10, "no bytes over the new cable");
            }
        } else {
            for (auto& t : play) t.join();
            if (battle) {
                require(side[0].result == -side[1].result, "the results do not match");
                notes += " turns=" + std::to_string(side[0].player->turns()) + " result=" + std::to_string(side[0].result) +
                         "/" + std::to_string(side[1].result);
            }
        }
        {
            std::lock_guard<std::mutex> lock(watch.m);
            char buf[200];
            snprintf(buf, sizeof buf, " clock=%02X/%02X bytes=%llu/%llu nobody=%llu", side[0].clock, side[1].clock,
                     (unsigned long long)watch.bytes[0], (unsigned long long)watch.bytes[1],
                     (unsigned long long)watch.not_listening);
            notes += buf;
            if (talked_again) notes += " talked_again=" + std::to_string(talked_again);
            if (!fault || alone) require(watch.overlaps == 0 && watch.unmatched == 0, "the relay saw overlapping transfers");
            if (alone) require(watch.not_listening > 0 && watch.taken == 0, "the other game should not have listened");
            if (!unplug && !fault) require(watch.not_listening_in_block == 0, "a byte inside a block was not taken");
        }
        slowest_fps = std::min(side[0].slowest_fps, side[1].slowest_fps);
        long long stall_timeouts = 0, stall_stale = 0;
        const std::string instance[2] = {side[0].session->instance_id(), side[1].session->instance_id()};
        if (victim_gone >= 0) turn_off(side[1 - victim_gone]);
        else turn_off_both(side);
        for (const auto& id : instance) {
            if (victim_gone >= 0 && id == instance[victim_gone]) continue;
            const auto st = link_stats(paths.logs() / (id + ".log"));
            require(st.count("sent") && st.count("overlap") && st.count("dropped"), id + ": no link counters in its log");
            auto v = [&](const char* k) { return st.count(k) ? st.at(k) : 0; };
            notes += " " + id + ":wait=" + std::to_string(v("max_wait_us") / 1000) + "ms";
            require(v("overlap") == 0 && v("dropped") == 0, id + ": the engine counted overlapping or dropped packets");
            if (o.phase == "stall") {
                notes += "/timeouts=" + std::to_string(v("timeouts")) + "/stale=" + std::to_string(v("stale"));
                stall_timeouts += v("timeouts");
                stall_stale += v("stale");
            } else if (!unplug) {
                require(v("timeouts") == 0 && v("stale") == 0, id + ": the engine gave up waiting for a reply");
            }
        }
        if (o.phase == "stall")
            require(stall_timeouts == 1 && stall_stale == 1, "a stall must cost one wait, and its late reply must be discarded");
        if (!o.load && !fault)
            for (const Side& s : side)
                require(s.slowest_fps >= 58, s.game.game.id + ": slowest 10 s: " + std::to_string(s.slowest_fps) +
                                                 " fps, until " + std::to_string(s.slowest_at) + " s, stage " +
                                                 std::to_string(s.slowest_stage));

        std::vector<uint8_t> saved[2];
        for (int i = 0; i < 2; i++) check_save(side[i], library, &saved[i]);
        if (o.mode == "trade") {
            for (int i = 0; i < 2; i++) {
                // One Pokémon each: the traded one is the last of the party, with all its bytes.
                const auto& theirs = side[1 - i].first_party;
                const uint8_t* now = saved[i].data() + kPartySram;
                const int n = side[i].first_party[0], slot = n - 1;
                auto same = [&](size_t from, size_t to, size_t len) { return memcmp(now + to, theirs.data() + from, len) == 0; };
                require(now[0] == n && same(1, 1 + (size_t)slot, 1) && same(8, 8 + 44 * (size_t)slot, 44) &&
                            same(8 + 264, 8 + 264 + 11 * (size_t)slot, 11) && same(8 + 330, 8 + 330 + 11 * (size_t)slot, 11),
                        o.game[i] + ": its save does not hold the other game's Pokemon unchanged");
            }
        }
        // Both saves must start again.
        for (int i = 0; i < 2; i++) start(side[i], library, nullptr, 0, o.seed + 7 + (uint32_t)i);
        std::string boot_error[2];
        for (int i = 0; i < 2; i++)
            play[i] = std::thread([&, i] {
                try {
                    side[i].player->to_continue();
                } catch (const std::exception& e) {
                    boot_error[i] = std::string(e.what()) + "\n" + side[i].player->last_screen();
                }
            });
        for (auto& t : play) t.join();
        for (int i = 0; i < 2; i++) require(boot_error[i].empty(), o.game[i] + " does not start from its save: " + boot_error[i]);
        turn_off_both(side);
    } catch (const std::exception& e) {
        error = e.what();
    }
    if (!error.empty())
        for (Side& s : side)
            if (s.session && !s.session->finished() && s.player) error += "\n" + s.game.game.id + " shows:\n" + s.player->last_screen();
    for (Side& s : side) s.session.reset();
    if (!error.empty()) {
        std::ofstream f(o.work / "packets.txt");
        for (const auto& line : watch.trace) f << line << "\n";
    }
    platform::log_close();
    const bool void_run = side[0].void_run || side[1].void_run;
    printf("%s %s %s,%s%s%s seed=%u cable=%s offset=%d%s load=%d fps=%.1f%s %.0fs%s%s\n", error.empty() ? "PASS" : void_run ? "VOID" : "FAIL",
           o.mode.c_str(), o.game[0].c_str(), o.game[1].c_str(), o.phase.empty() ? "" : " ", o.phase.c_str(), o.seed,
           swapped ? "B-A" : "A-B", offset, late ? "B" : "A", o.load ? 1 : 0, slowest_fps > 1e6 ? 0.0 : slowest_fps,
           notes.c_str(), seconds_since(begin), error.empty() ? "" : "\n  ", error.c_str());
    fflush(stdout);
    return error.empty() ? 0 : void_run ? kVoidExit : 1;
}

// --- the parent: one child process per run

std::wstring quoted(std::wstring s) {
    if (!s.empty() && s.back() == L'\\') s += L'\\'; // or it would escape the quote
    return L"\"" + s + L"\"";
}
std::wstring wide(const std::string& s) /* ASCII */ { return std::wstring(s.begin(), s.end()); }

int run_child(const std::wstring& command, const fs::path& data, std::string* output, HANDLE job) {
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE rd = NULL, wr = NULL;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return -1;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    // The child's environment with LOCALAPPDATA replaced.
    std::wstring env;
    wchar_t* all = GetEnvironmentStringsW();
    for (const wchar_t* p = all; *p; p += wcslen(p) + 1)
        if (_wcsnicmp(p, L"LOCALAPPDATA=", 13) != 0) env += std::wstring(p) + L'\0';
    FreeEnvironmentStringsW(all);
    env += L"LOCALAPPDATA=" + data.wstring() + L'\0';
    env += L'\0';
    STARTUPINFOW si = {sizeof si};
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = si.hStdError = wr;
    PROCESS_INFORMATION pi = {};
    std::wstring cmd = command;
    // Only this pipe goes to this child: two children started at once must not hold each other's.
    static std::mutex spawn;
    BOOL ok;
    {
        std::lock_guard<std::mutex> lock(spawn);
        SetHandleInformation(wr, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
        ok = CreateProcessW(NULL, cmd.data(), NULL, NULL, TRUE, CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW | CREATE_SUSPENDED,
                            env.data(), NULL, &si, &pi);
        SetHandleInformation(wr, HANDLE_FLAG_INHERIT, 0);
    }
    CloseHandle(wr);
    if (!ok) {
        CloseHandle(rd);
        return -1;
    }
    AssignProcessToJobObject(job, pi.hProcess); // ends with this program, games included
    ResumeThread(pi.hThread);
    char buf[4096];
    DWORD n = 0;
    while (ReadFile(rd, buf, sizeof buf, &n, NULL) && n > 0) output->append(buf, n);
    CloseHandle(rd);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return (int)code;
}

int run_all(const Options& o) {
    struct Task {
        int number;
        std::string phase;
        bool load;
        int repeated = 0; // after a void run, with another seed
    };
    std::vector<Task> tasks;
    std::vector<std::string> phases = phases_of(o.mode);
    if (phases.empty() || !o.phase.empty()) phases = {o.phase};
    for (int r = 0; r < o.runs; r++)
        for (const auto& p : phases) {
            const int n = (int)tasks.size();
            tasks.push_back({n, p, o.load_every > 0 && n % o.load_every == o.load_every - 1, 0});
        }
    std::stable_partition(tasks.begin(), tasks.end(), [](const Task& t) { return !t.load; });
    HANDLE job = CreateJobObjectW(NULL, NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li = {};
    li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li);
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(NULL, self, MAX_PATH);
    std::mutex m;
    size_t next = 0;
    int passed = 0, failed = 0, voided = 0;
    auto worker = [&](bool loaded) {
        Task t;
        bool again = false;
        for (;;) {
            if (!again) {
                std::lock_guard<std::mutex> lock(m);
                if (next >= tasks.size() || tasks[next].load != loaded) return;
                t = tasks[next++];
            }
            const uint32_t seed = o.seed + (uint32_t)t.number + 1000000u * (uint32_t)t.repeated;
            const fs::path data = o.work / (o.mode + "-" + o.game[0] + "-" + o.game[1] + "-" + std::to_string(seed));
            std::error_code ec;
            fs::remove_all(data, ec);
            fs::create_directories(data, ec);
            std::wstring cmd = quoted(self) + L" " + wide(o.mode) + L" " + wide(o.game[0] + "," + o.game[1]) + L" --one --games " +
                               quoted(o.games.wstring()) + L" --saves " + quoted(o.saves.wstring()) + L" --work " +
                               quoted(data.wstring()) + L" --catalog " + quoted(o.catalog.wstring()) + L" --seed " +
                               std::to_wstring(seed);
            if (!t.phase.empty()) cmd += L" --phase " + wide(t.phase);
            if (t.load) cmd += L" --load";
            std::string out;
            const int code = run_child(cmd, data, &out, job);
            {
                std::lock_guard<std::mutex> lock(m);
                if (out.empty()) out = "FAIL run with seed " + std::to_string(seed) + " ended with code " + std::to_string(code) + "\n";
                again = code == kVoidExit && t.repeated < 3;
                if (again) t.repeated++;
                (code == 0 ? passed : again ? voided : failed)++;
                fputs(out.c_str(), stdout);
                fflush(stdout);
            }
            if (code == 0) fs::remove_all(data, ec);
            else printf("  kept: %s\n", data.string().c_str());
        }
    };
    for (const bool loaded : {false, true}) {
        std::atomic<bool> stop_load{false};
        std::vector<std::thread> load, threads;
        if (loaded && next < tasks.size())
            for (unsigned i = 0; i < std::thread::hardware_concurrency(); i++)
                load.emplace_back([&] {
                    volatile uint64_t x = 1;
                    while (!stop_load) x = x * 6364136223846793005ull + 1;
                });
        for (int i = 0; i < std::clamp(o.jobs, 1, 4); i++) threads.emplace_back(worker, loaded);
        for (auto& t : threads) t.join();
        stop_load = true;
        for (auto& t : load) t.join();
    }
    CloseHandle(job);
    printf("%s: %s %s,%s: %d passed, %d failed, %d void and repeated\n", failed ? "FAILED" : "ALL PASSED", o.mode.c_str(), o.game[0].c_str(),
           o.game[1].c_str(), passed, failed, voided);
    return failed || passed == 0 ? 1 : 0;
}

int usage(const char* why) {
    fprintf(stderr,
            "%s\nusage: link-check trade|battle|unplug|fault <gameA>,<gameB> --games DIR --saves DIR --work DIR\n"
            "                  [--catalog FILE] [--runs N] [--seed N] [--jobs N] [--load-every N]\n"
            "                  [--phase counter|menu|block|animation|battle|alone|replug|off|kill|stall]\n",
            why);
    return 2;
}

} // namespace

int main(int argc, char** argv) {
    // Inherited by the games: a crash is an exit code, not a dialog on the desktop.
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    Options o;
    if (argc < 3) return usage("missing arguments");
    o.mode = argv[1];
    const std::string pair = argv[2];
    const size_t comma = pair.find(',');
    if (o.mode != "trade" && o.mode != "battle" && o.mode != "unplug" && o.mode != "fault") return usage("unknown mode");
    if (comma == std::string::npos) return usage("two games, please");
    o.game[0] = pair.substr(0, comma);
    o.game[1] = pair.substr(comma + 1);
    for (const auto& g : o.game)
        if (!app::has_link_cable(g)) return usage("only pokered, pokeblue and pokeyellow");
    for (int i = 3; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--one") o.one = true;
        else if (a == "--load") o.load = true;
        else if (i + 1 >= argc) return usage(("missing value or unknown option: " + a).c_str());
        else if (a == "--games") o.games = argv[++i];
        else if (a == "--saves") o.saves = argv[++i];
        else if (a == "--work") o.work = argv[++i];
        else if (a == "--catalog") o.catalog = argv[++i];
        else if (a == "--phase") o.phase = argv[++i];
        else if (a == "--runs") o.runs = atoi(argv[++i]);
        else if (a == "--jobs") o.jobs = atoi(argv[++i]);
        else if (a == "--load-every") o.load_every = atoi(argv[++i]);
        else if (a == "--seed") o.seed = (uint32_t)strtoul(argv[++i], NULL, 10);
        else return usage(("unknown option: " + a).c_str());
    }
    if (o.runs < 1 || o.jobs < 1 || o.load_every < 0) return usage("--runs and --jobs must be at least 1");
    if (o.games.empty() || o.saves.empty() || o.work.empty()) return usage("--games, --saves and --work are needed");
    const auto phases = phases_of(o.mode);
    if (!o.phase.empty() && std::find(phases.begin(), phases.end(), o.phase) == phases.end()) return usage("unknown phase");
    if (o.one && !phases.empty() && o.phase.empty()) return usage("--one needs --phase");
    return o.one ? run_one(o) : run_all(o);
}
