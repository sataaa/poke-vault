// What the modes of link-check share.
#pragma once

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

inline std::vector<uint8_t> read_file(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
inline double seconds_since(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }


constexpr int kVoidExit = 3;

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
inline void require(bool ok, const std::string& what) {
    if (!ok) throw Failure(what);
}

// Both games must use the ten random numbers of the one that drives the clock, or the battle
// drifts apart. The following game skips zeros in front of the list it received, because it
// takes them for filler. So when the first number is 0 (once in 253 battles) its list starts one
// number later: a bug of Red, Blue and Yellow (CableClub_DoBattleOrTrade), with a real cable too.
inline void same_random_numbers(const std::vector<uint8_t>& driver, const std::vector<uint8_t>& follower) {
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
inline std::map<std::string, long long> link_stats(const fs::path& log) {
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

inline void start(Side& s, app::SaveLibrary& library, app::LinkBroker* links, uint64_t number, uint32_t seed) {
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
inline void turn_off(Side& s) {
    const auto begin = Clock::now();
    s.session->request_turn_off();
    while (!s.session->finished() && seconds_since(begin) < 20) Sleep(5);
    const double took = seconds_since(begin);
    const auto out = s.session->outcome();
    require(out && out->end == app::SessionEnd::TurnedOff, s.save_id + ": turn off did not end cleanly");
    require(out->committed && out->commit_error.empty(), s.save_id + ": the save was not stored");
    require(took < 6, s.save_id + ": turn off took " + std::to_string(took) + " s");
}

inline void turn_off_both(Side* side) {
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

// Two players at the Cable Club of two games that run. Each function is called by both
// players, each on its own thread.
struct Table {
    Side* side;
    PacketWatch& watch;
    linkplay::Meeting& meeting;
    int late; // the one that talks to the receptionist a bit later
    std::atomic<int> talked_again{0};

    // Talks to the receptionist until both are connected.
    // The cartridge itself cannot connect when both receptionists call at the very
    // same moment: each game takes itself for the caller, then offers 0 instead of
    // its "I follow" byte. She sends both players away and they talk to her again.
    // That is the only reason for another try; any other refusal fails the run.
    void connect(int i) {
        Player& p = *side[i].player;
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
        side[i].clock = p.byte(linkplay::kSerialStatus);
    }

    // After an exchange of the parties: what this side sent must be what the other one got.
    std::vector<uint8_t> compare_parties(int i) {
        Player& p = *side[i].player;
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
                throw Failure("byte " + std::to_string(k) + " of the party block differs: sent " + std::to_string(theirs[k]) +
                              ", received " + std::to_string(got[k]));
        }
        return mine;
    }

    // From PLEASE WAIT! to the trade screen after the trade.
    void trade(int i) {
        Player& p = *side[i].player;
        watch.block(true);
        p.wait_for_trade_screen();
        watch.block(false);
        side[i].first_party = compare_parties(i);
        meeting.meet(i, {}, 60, "the trade screen");
        p.wait_frames(p.random(60));
        p.trade();
        compare_parties(i);
        meeting.meet(i, {}, 60, "the second trade screen");
    }

    // From PLEASE WAIT! until both stand in the Colosseum again.
    void battle(int i) {
        Side& s = side[i];
        Player& p = *s.player;
        watch.block(true);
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
};

// --- child processes

// Names of programs of the user's that must not run during a check.
// When they cannot be listed, that is said too: the check never passes by default.
inline std::string running_user_programs(const fs::path& install) {
    std::vector<std::wstring> names = {L"PokeVault.exe", L"retroarch.exe"};
    const auto text = read_file(install / "games.json");
    std::string err;
    const auto games = app::parse_games_json(std::string(text.begin(), text.end()), &err);
    if (games.empty()) return " (no list of games in " + (install / "games.json").string() + ")";
    for (const auto& g : games) names.push_back(fs::path(g.exe).filename().wstring());
    std::string found;
    const HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (list == INVALID_HANDLE_VALUE) return " (the running programs cannot be listed)";
    PROCESSENTRY32W e = {sizeof e};
    for (BOOL ok = Process32FirstW(list, &e); ok; ok = Process32NextW(list, &e))
        for (const auto& n : names)
            if (_wcsicmp(e.szExeFile, n.c_str()) == 0) found += " " + fs::path(n).string() + " (pid " + std::to_string(e.th32ProcessID) + ")";
    CloseHandle(list);
    return found;
}


inline std::wstring quoted(std::wstring s) {
    if (!s.empty() && s.back() == L'\\') s += L'\\'; // or it would escape the quote
    return L"\"" + s + L"\"";
}
inline std::wstring wide(const std::string& s) /* ASCII */ { return std::wstring(s.begin(), s.end()); }

// With `limit_seconds`, a child still running after that long is ended with everything in `job`,
// and the result is -2. With `echo`, its output is also shown while it runs.
inline int run_child(const std::wstring& command, const fs::path& data, std::string* output, HANDLE job, double limit_seconds = 0,
                     bool echo = false) {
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
    if (!job || !AssignProcessToJobObject(job, pi.hProcess)) { // it must end with this program, games included
        TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        CloseHandle(rd);
        return -1;
    }
    ResumeThread(pi.hThread);
    std::atomic<bool> too_long{false};
    std::thread limit;
    const HANDLE stop = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (limit_seconds > 0)
        limit = std::thread([&] {
            const HANDLE either[2] = {pi.hProcess, stop};
            if (WaitForMultipleObjects(2, either, FALSE, (DWORD)(limit_seconds * 1000)) == WAIT_TIMEOUT) {
                too_long = true;
                TerminateJobObject(job, 1);
            }
        });
    char buf[4096];
    DWORD n = 0;
    while (ReadFile(rd, buf, sizeof buf, &n, NULL) && n > 0) {
        output->append(buf, n);
        if (echo) fwrite(buf, 1, n, stdout), fflush(stdout);
    }
    CloseHandle(rd);
    WaitForSingleObject(pi.hProcess, INFINITE);
    SetEvent(stop);
    if (limit.joinable()) limit.join();
    CloseHandle(stop);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    if (too_long) code = (DWORD)-2;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return (int)code;
}
