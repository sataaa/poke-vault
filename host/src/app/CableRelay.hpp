// The link cable between two games that run Gambatte as a network client: the rules of
// the relay, without sockets. Gambatte speaks in 2-byte frames, [data, flag]:
//   - flag 0x80 is an answer: the game read one frame and answered it (the side that
//     follows the other's clock);
//   - any other flag is a request: the game wrote it and now waits, inside its emulation
//     thread, until it can read one frame (the side that drives the clock).
// So every frame a game sends tells exactly which frame it took from its own socket. The
// relay keeps, for each side, the requests it has delivered and not yet seen taken, in order.
//
// The rules:
//   - frames are forwarded unchanged and in order between the two games of a cable;
//   - a game with no cable is answered at once as an empty port (0xFF);
//   - a game that waits 250 ms for its partner gets 0xFF on the partner's behalf, and the
//     partner's late answer to that request is dropped;
//   - while the partner has not yet taken that request (it is silent), further requests to it
//     are answered 0xFF at once and not queued behind it, so stale bytes never pile up;
//   - plug = the two games' connections are joined; unplug = both connections are closed,
//     which also throws away anything still in their sockets.
//
// Time is passed in (seconds). Nothing here waits or touches a socket.
#pragma once

#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <vector>

#include "LinkBroker.hpp"

namespace pv::app {

struct RelayWrite {
    uint64_t conn = 0;
    uint8_t data = 0, flag = 0;
};

struct CableCounters {
    uint64_t frames[2] = {0, 0};  // frames received from side a, b
    uint64_t answered = 0;        // answers forwarded
    uint64_t stand_ins = 0;       // 0xFF after 250 ms
    uint64_t withheld = 0;        // 0xFF at once to a game whose partner is silent
    uint64_t dropped_late = 0;    // answers that came after the stand-in
    double longest_wait = 0;      // seconds a game waited for its answer, longest
};

class CableRelay {
public:
    static constexpr double kStandIn = 0.25;   // seconds
    static constexpr double kWaitNotice = 5.0; // a cable that waits this long names the silent game
    static constexpr uint8_t kAnswer = 0x80, kEmpty = 0xFF;
    // Its cable ids never meet the recompiled broker's.
    static constexpr uint64_t kFirstCable = 1ull << 40;

    // Off only to compare with a relay that stacks requests behind a silent game (checks).
    bool withhold = true;

    // --- games and their connections

    // The game has a link port (its session runs). Returns false when it already has one.
    bool add_game(uint64_t game);
    // The game is gone: its cable comes out and its connection is closed.
    void remove_game(uint64_t game);
    bool has_game(uint64_t game) const { return m_games.count(game) != 0; }
    // A connection to the game's port was accepted. An older connection of the game is closed.
    // False: no such game (the caller closes `conn`).
    bool connected(uint64_t game, uint64_t conn);
    // The connection ended (read 0 or an error).
    void disconnected(uint64_t conn);

    // --- cables (the UI's actions)

    // A cable from `a` to `b`; 0 when either has a cable, is unknown, or a == b.
    uint64_t connect(uint64_t a, uint64_t b);
    void unplug(uint64_t cable);
    // plugged: both games have their port; talking: an answer went between them since plug;
    // waiting_for: the game its partner has waited for longer than kWaitNotice.
    std::vector<Cable> cables(double now) const;
    bool counters(uint64_t cable, CableCounters* out) const;

    // --- bytes

    // Bytes read from a connection. Frames to write come out in `out`, in order.
    void received(uint64_t conn, const uint8_t* bytes, size_t n, double now, std::vector<RelayWrite>* out);
    // Stand-ins that are due.
    void tick(double now, std::vector<RelayWrite>* out);
    // Connections the socket layer must close now (unplug, replaced, removed game).
    std::vector<uint64_t> take_closes();
    // A line for the log per event worth one, then cleared.
    std::vector<std::string> take_log();

private:
    struct Delivered {
        uint64_t seq = 0;
        bool live = false;      // its sender still waits for the answer
        bool timed_out = false; // its sender was answered by a stand-in
    };
    struct Side {
        uint64_t conn = 0;
        std::string part;               // an incomplete frame
        std::deque<Delivered> queue;    // requests delivered to this game and not yet taken
        bool waiting = false;           // blocked for an answer
        double since = 0;
        uint64_t request = 0;           // seq of its own request it waits on, 0: none delivered
        double silent_since = -1;       // a stand-in was given for a request this game still holds
        double asked = -1;              // the last time it got a stand-in or a withheld answer
    };
    struct Line {
        Cable cable;
        CableCounters count;
    };

    Line* line_of(uint64_t game);
    const Line* line_of(uint64_t game) const;
    Side* peer_of(uint64_t game, Line* line);
    void reset_side(Side& s);
    void end_pairing(Line& line);
    void answer(Side& s, uint8_t data, Line* line, double now, std::vector<RelayWrite>* out);
    void on_frame(uint64_t game, Side& s, uint8_t data, uint8_t flag, double now, std::vector<RelayWrite>* out);
    bool silent(const Side& s) const;
    void log(std::string line) { m_log.push_back(std::move(line)); }

    std::map<uint64_t, Side> m_games;
    std::map<uint64_t, uint64_t> m_conn_game;
    std::vector<Line> m_lines;
    std::vector<uint64_t> m_closes;
    std::vector<std::string> m_log;
    uint64_t m_next_cable = kFirstCable, m_next_seq = 1;
};

// Which games may be joined in the game runtime: Red, Blue, Yellow, Gold, Silver and Crystal,
// in any pair (a first-generation game with a second-generation one meets in its Time Capsule).
bool runtime_link_game(const std::string& game_id);

} // namespace pv::app
