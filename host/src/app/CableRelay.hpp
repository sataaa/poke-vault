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
//   - a game that waits 250 ms for its partner gets 0xFF on the partner's behalf (on a cable, a
//     byte clocked out while the other game does not listen comes back as 0xFF);
//   - while the partner has not yet taken that request (it is silent), further requests to it
//     are answered 0xFF at once and not queued behind it, so stale bytes never pile up;
//   - when the partner does take that request later (it started listening only then), its answer
//     still goes to the game, in order with whatever the partner sends after it. The game's next
//     request, if it carries the same byte, reads that answer and is not delivered: the partner
//     already holds that byte. So the late byte and the answer make one exchange, as on a cable
//     where the two bytes always cross together. Dropping the answer instead let the partner count
//     an exchange the game never saw: the Cable Club's "please wait" handshake, which repeats one
//     byte, then left one game connected and the other waiting for ever. Only a game still asking
//     (a stand-in or an at-once answer within kStillAsking) gets it; one that went quiet has moved
//     on, and the answer is dropped (the late answer goes with the request's own flag, so a game
//     that listens before it asks again reads it as an exchange, not as a transfer speed);
//   - a request a game sends within kSameExchange of its own answer belongs to that exchange (it
//     listened for a moment and drives the clock in the same instant, as "please wait" does each
//     frame): it gets back the byte the game just took and is not sent on, since the emulator
//     would otherwise overwrite that byte with the new transfer's;
//   - a frame nobody takes within kStandIn + kForget is lost, as on a cable: the holder's
//     connection is reset (an abortive close drops what it has not read) and its emulator
//     connects again when it next sends. Left there, the old byte took the next listen, seconds
//     later in another part of the game (the 0x00 of leaving the Cable Club ate the listen of the
//     next visit's handshake);
//   - plug = the two games' connections are joined; unplug = both connections are closed
//     abortively, which throws away anything still in their sockets;
//   - a device (an event box) can be at the other end instead of a game: it answers every request at
//     once, so none of the waiting rules above apply to its cable.
//
// Time is passed in (seconds). Nothing here waits or touches a socket.
#pragma once

#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "EventBox.hpp"
#include "LinkRules.hpp"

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
    uint64_t dropped_late = 0;    // answers to a request whose sender no longer waits for one
    uint64_t carried = 0;         // answers to a request that had a stand-in, still given to its sender
    uint64_t forgotten = 0;       // connections reset to take back a byte never taken (kForget)
    uint64_t one_exchange = 0;    // requests that came with the answer before them (kSameExchange)
    double longest_wait = 0;      // seconds a game waited for its answer, longest
};

class CableRelay {
public:
    static constexpr double kStillAsking = 0.1; // a late answer goes only to a sender asked this recently
    static constexpr double kStandIn = 0.25;   // seconds
    static constexpr double kForget = 1.5;     // a byte nobody took kStandIn + kForget after it was sent is lost
    static constexpr double kSameExchange = 0.003; // a request this soon after the game's answer is that exchange
    static constexpr double kWaitNotice = 5.0; // a cable that waits this long names the silent game
    static constexpr uint8_t kAnswer = 0x80, kEmpty = 0xFF;
    // The first cable id (ids are never 0, which means no cable).
    static constexpr uint64_t kFirstCable = 1ull << 40;

    // Off only to compare with a relay that stacks requests behind a silent game (checks).
    bool withhold = true;
    // Checks: one line per frame and per decision, for take_trace.
    bool trace = false;
    // Checks that run the games faster than real time: the waits above (stand-in, forget, still
    // asking, wait notice) are divided by it. Always 1 in the app.
    double time_scale = 1.0;

    // --- games and their connections

    // The game has a link port (its session runs). Returns false when it already has one.
    bool add_game(uint64_t game);
    // The game is gone: its cable comes out and its connection is closed.
    void remove_game(uint64_t game);
    bool has_game(uint64_t game) const { return m_games.count(game) != 0; }
    // A device with a number of its own, to connect() to a game. False when the number is taken.
    // remove_game takes it away again (its cable comes out).
    bool add_device(uint64_t id, std::shared_ptr<events::CableDevice> device);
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
    std::vector<std::string> take_trace();

private:
    struct Delivered {
        uint64_t seq = 0;
        uint8_t data = 0;       // the request's byte
        uint8_t flag = 0;       // the request's clock flag
        bool live = false;      // its sender still waits for the answer
        bool timed_out = false; // its sender was answered by a stand-in
        bool late_answer = false; // not a request: the answer to this game's request `data` that had a stand-in
        uint8_t byte = 0;         // the byte in the frame (the answer, for a late answer)
        double at = 0;            // when it was written to the game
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
        double took_at = -1;            // when it last answered a frame it took (following the clock)
        uint8_t took_byte = 0;          // the byte that frame brought
    };
    struct Line {
        Cable cable;
        CableCounters count;
    };

    Line* line_of(uint64_t game);
    const Line* line_of(uint64_t game) const;
    Side* peer_of(uint64_t game, Line* line);
    events::CableDevice* device_of(uint64_t game, const Line* line) const;
    bool present(uint64_t id) const { return m_games.count(id) || m_devices.count(id); }
    void reset_side(Side& s);
    void end_pairing(Line& line);
    void answer(Side& s, uint8_t data, Line* line, double now, std::vector<RelayWrite>* out);
    void on_frame(uint64_t game, Side& s, uint8_t data, uint8_t flag, double now, std::vector<RelayWrite>* out);
    bool silent(const Side& s) const;
    void log(std::string line) { m_log.push_back(std::move(line)); }
    void note(double now, uint64_t game, const char* what, int data = -1, int flag = -1, uint64_t seq = 0);

    std::map<uint64_t, Side> m_games;
    std::map<uint64_t, uint64_t> m_conn_game;
    std::map<uint64_t, std::shared_ptr<events::CableDevice>> m_devices;
    std::vector<Line> m_lines;
    std::vector<uint64_t> m_closes;
    std::vector<std::string> m_log, m_trace;
    uint64_t m_next_cable = kFirstCable, m_next_seq = 1;
};

// Whether a game takes the Game Boy cable in the game runtime: its catalogue entry says so (Red,
// Blue, Yellow, Gold, Silver and Crystal, joined in any pair of their group: a first-generation
// game with a second-generation one meets in its Time Capsule).
bool runtime_link_game(const std::string& game_id);

} // namespace pv::app
