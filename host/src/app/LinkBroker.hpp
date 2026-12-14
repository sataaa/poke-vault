// Link cables between running games: which two games a cable joins, whether it
// is plugged in, and the relay that carries the link packets from one game to
// the other. A packet is forwarded unchanged and in order, or the cable comes
// out: packets are never created, dropped, delayed or edited here.
//
// Threads. The UI calls connect(), unplug() and cables(); these only note what
// is wanted under a short lock and never wait for a game. Everything that
// writes to a game runs on the sessions' own threads: the worker calls ready(),
// service() and gone(), and the pipe reader calls packet().
//
// No Windows and no Siv3D code, so the rules can be tested without a game.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace pv::app {

using LinkPacket = std::array<uint8_t, 8>;

// The link port of one running game. The first three write to the game and may
// take as long as a pipe write; false: the game cannot be reached.
class LinkPort {
public:
    virtual ~LinkPort() = default;
    virtual bool attach(int role) = 0; // 0 = A, the side the cable was started from; 1 = B
    virtual bool detach() = 0;
    virtual bool send(const LinkPacket& packet) = 0;
    // Makes the game's worker call service() soon. Never waits.
    virtual void wake() = 0;
};

struct Cable {
    uint64_t id = 0;
    uint64_t a = 0, b = 0; // the games, as the host numbers them
    bool plugged = false;  // false: waits until both games run
    bool talking = false;  // the two games have exchanged bytes (game runtime; a plugged recompiled cable always is)
    uint64_t waiting_for = 0; // game runtime: one game has waited this long for this one (see CableRelay)
    bool joins(uint64_t game) const { return a == game || b == game; }
    uint64_t other(uint64_t game) const { return a == game ? b : a; }
};

class LinkBroker {
public:
    LinkBroker() = default;
    LinkBroker(const LinkBroker&) = delete;
    LinkBroker& operator=(const LinkBroker&) = delete;

    // --- any thread, never waits for a game

    // A cable from `a` to `b`. It plugs in as soon as both games run. Returns its
    // id, or 0 when either game already has a cable or has stopped.
    uint64_t connect(uint64_t a, uint64_t b);
    // Takes the cable out. It is gone from cables() at once.
    void unplug(uint64_t cable);
    std::vector<Cable> cables() const;

    // --- a session's threads

    // The game runs and can be attached.
    void ready(uint64_t game, std::shared_ptr<LinkPort> port);
    // Plugs in and pulls the cables of `game` that are due.
    void service(uint64_t game);
    // The game is about to stop, or has stopped: its cable comes out on both
    // sides before this returns, and its port is not used again.
    void gone(uint64_t game);
    // The game sent a packet.
    void packet(uint64_t game, const LinkPacket& packet);

    // Sees every forwarded packet (checks only). Set it before any game runs.
    using Observer = std::function<void(uint64_t from, uint64_t to, const LinkPacket& packet)>;
    void observe(Observer observer) { m_observer = std::move(observer); }

private:
    struct Line {
        Cable cable;
        bool wanted = true; // guarded by m_mutex; false: comes out
        std::mutex io;      // held while writing to the games; taken before m_mutex
        bool attached = false;                // guarded by io
        std::shared_ptr<LinkPort> port_a, port_b; // guarded by io
    };
    using LinePtr = std::shared_ptr<Line>;

    void plug_in(const LinePtr& line);
    void take_out(const LinePtr& line); // caller holds line->io
    void forget(const LinePtr& line);

    mutable std::mutex m_mutex; // never held while writing to a game
    uint64_t m_next_id = 1;
    std::vector<LinePtr> m_lines; // oldest first; a pulled one stays until both games know
    std::map<uint64_t, std::shared_ptr<LinkPort>> m_ports;
    std::set<uint64_t> m_gone; // games that have stopped: their numbers are never used again
    Observer m_observer;
};

// --- who may be joined to whom

struct LinkGame {
    uint64_t game = 0;       // as the host numbers it
    std::string id;          // catalogue id
    bool live = false;       // booting or running (game runtime: and its link port is open)
    bool runtime = false;    // plays in the game runtime: joined through the relay, only to another such game
};

// Whether this game can take a cable: Red, Blue and Yellow on their builds; in the game runtime
// also Gold, Silver and Crystal.
bool linkable(const LinkGame& g);

// Red, Blue and Yellow have a cable action; the other games offer none.
bool has_link_cable(const std::string& game_id);

enum class LinkRefusal { None, Cap, NotLinkable, FocusNotLinkable, FocusHasCable };
// Whether cart `new_id` may be started connected to the focused game
// (nullptr: no game has focus). `new_runtime`: the new game would play in the game runtime.
LinkRefusal start_connected_refusal(const std::string& new_id, const LinkGame* focused,
                                    const std::vector<Cable>& cables, bool at_cap, bool new_runtime = false);
// The running games that can be joined to `game`, in stage order.
std::vector<uint64_t> link_partners(const std::vector<LinkGame>& games, const std::vector<Cable>& cables,
                                    uint64_t game);
// The cable of `game`, or nullptr.
const Cable* cable_of(const std::vector<Cable>& cables, uint64_t game);

} // namespace pv::app
