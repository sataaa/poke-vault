// The link cable relay of the game runtime: its rules (app::CableRelay) with time passed in, and
// the socket layer (platform::LinkRelay) with two clients that behave like Gambatte's network client
// on real loopback connections (POSIX only; the Windows build runs the rules and the real games).
#pragma once

#include "app/CableRelay.hpp"
#include "platform/LinkRelay.hpp"

#ifndef _WIN32
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace relay_tests {

using pv::app::CableRelay;
using pv::app::RelayWrite;

struct Rig {
    CableRelay r;
    uint64_t cable = 0;
    // Games 1 and 2 on connections 11 and 12, joined by a cable.
    explicit Rig(bool join = true) {
        r.add_game(1);
        r.add_game(2);
        r.connected(1, 11);
        r.connected(2, 12);
        if (join) cable = r.connect(1, 2);
    }
    std::vector<RelayWrite> frame(uint64_t conn, uint8_t d, uint8_t f, double t) {
        std::vector<RelayWrite> out;
        const uint8_t b[2] = {d, f};
        r.received(conn, b, 2, t, &out);
        return out;
    }
    std::vector<RelayWrite> tick(double t) {
        std::vector<RelayWrite> out;
        r.tick(t, &out);
        return out;
    }
    pv::app::CableCounters count() {
        pv::app::CableCounters c;
        r.counters(cable, &c);
        return c;
    }
    pv::app::Cable state(double t) {
        for (const auto& c : r.cables(t))
            if (c.id == cable) return c;
        return {};
    }
};

bool is(const std::vector<RelayWrite>& w, std::initializer_list<RelayWrite> want) {
    if (w.size() != want.size()) return false;
    size_t i = 0;
    for (const RelayWrite& x : want) {
        if (w[i].conn != x.conn || w[i].data != x.data || w[i].flag != x.flag) return false;
        i++;
    }
    return true;
}

inline void run_rules(const std::function<void(bool, int)>& check) {
    // No cable: a request is answered at once as an empty port.
    {
        Rig g(false);
        check(is(g.frame(11, 0x01, 0x00, 0), {{11, 0xFF, 0x80}}), __LINE__);
        check(g.tick(5).empty(), __LINE__);
    }
    // Plugged only once both games have their port; a game cannot have two cables.
    {
        CableRelay r;
        r.add_game(1);
        const uint64_t id = r.connect(1, 2);
        check(id != 0 && !r.cables(0)[0].plugged, __LINE__);
        r.add_game(2);
        check(r.cables(0)[0].plugged && !r.cables(0)[0].talking, __LINE__);
        check(r.connect(1, 3) == 0 && r.connect(2, 3) == 0 && r.connect(3, 3) == 0, __LINE__);
    }
    // Forwarded unchanged and in order; an answer goes back to the one waiting.
    {
        Rig g;
        check(is(g.frame(11, 0x60, 0x00, 0.00), {{12, 0x60, 0x00}}), __LINE__);
        check(!g.state(0).talking, __LINE__);
        check(is(g.frame(12, 0xD0, 0x80, 0.01), {{11, 0xD0, 0x80}}), __LINE__);
        check(g.state(0.01).talking, __LINE__);
        check(is(g.frame(11, 0x61, 0x01, 0.02), {{12, 0x61, 0x01}}), __LINE__);
        check(is(g.frame(12, 0xD1, 0x80, 0.03), {{11, 0xD1, 0x80}}), __LINE__);
        check(is(g.frame(12, 0x07, 0x00, 0.04), {{11, 0x07, 0x00}}), __LINE__); // the other one drives now
        check(is(g.frame(11, 0x08, 0x80, 0.05), {{12, 0x08, 0x80}}), __LINE__);
        check(g.tick(2).empty(), __LINE__);
        check(g.count().answered == 3 && g.count().stand_ins == 0 && g.count().frames[0] == 3, __LINE__);
    }
    // Two bytes in two reads make one frame.
    {
        Rig g;
        std::vector<RelayWrite> out;
        const uint8_t a = 0x33, b = 0x00;
        g.r.received(11, &a, 1, 0, &out);
        check(out.empty(), __LINE__);
        g.r.received(11, &b, 1, 0, &out);
        check(is(out, {{12, 0x33, 0x00}}), __LINE__);
    }
    // A silent partner: 0xFF after 250 ms, its late answer is dropped, and no request is stacked
    // behind the one it has not taken.
    {
        Rig g;
        check(is(g.frame(11, 0x01, 0x00, 0.0), {{12, 0x01, 0x00}}), __LINE__);
        check(g.tick(0.2).empty(), __LINE__);
        check(is(g.tick(0.26), {{11, 0xFF, 0x80}}), __LINE__);
        check(g.count().stand_ins == 1, __LINE__);
        check(is(g.frame(11, 0x02, 0x00, 0.30), {{11, 0xFF, 0x80}}), __LINE__); // withheld, answered at once
        check(is(g.frame(11, 0x03, 0x00, 0.40), {{11, 0xFF, 0x80}}), __LINE__);
        check(g.count().withheld == 2, __LINE__);
        check(g.frame(12, 0x55, 0x80, 0.50).empty(), __LINE__); // it answers the old one: dropped
        check(g.count().dropped_late == 1, __LINE__);
        check(is(g.frame(11, 0x04, 0x00, 0.60), {{12, 0x04, 0x00}}), __LINE__); // listening again
        check(is(g.frame(12, 0x66, 0x80, 0.61), {{11, 0x66, 0x80}}), __LINE__);
        check(g.count().longest_wait >= 0.25 && g.count().longest_wait < 0.3, __LINE__);
    }
    // The silent game drives the clock itself: it takes the stale byte as its answer, and is no
    // longer silent.
    {
        Rig g;
        g.frame(11, 0x01, 0x00, 0.0);
        g.tick(0.3);
        check(is(g.frame(12, 0x09, 0x00, 0.4), {{11, 0x09, 0x00}}), __LINE__); // 2 reads 0x01 from its socket
        check(g.tick(1.0).empty(), __LINE__); // nobody waits
        check(g.frame(11, 0x0A, 0x80, 1.1).empty(), __LINE__); // 2 does not wait for an answer
        check(g.count().dropped_late == 1, __LINE__);
    }
    // Both drive the clock at once: each reads the other's byte, nothing waits, nothing stands in.
    {
        Rig g;
        check(is(g.frame(11, 0x01, 0x00, 0.0), {{12, 0x01, 0x00}}), __LINE__);
        check(is(g.frame(12, 0x02, 0x00, 0.001), {{11, 0x02, 0x00}}), __LINE__);
        check(g.tick(1.0).empty(), __LINE__);
        check(g.state(1).talking && g.count().stand_ins == 0, __LINE__);
        // A later answer from 2 would answer nothing that is waiting.
        check(is(g.frame(11, 0x03, 0x00, 1.1), {{12, 0x03, 0x00}}), __LINE__);
        check(is(g.frame(12, 0x04, 0x80, 1.2), {{11, 0x04, 0x80}}), __LINE__);
    }
    // A partner that waits is answered by the request: 1 drives, then 2 drives before answering.
    {
        Rig g;
        g.frame(12, 0x10, 0x00, 0.0); // 2 waits; delivered to 1
        check(is(g.frame(11, 0x20, 0x00, 0.01), {{12, 0x20, 0x00}}), __LINE__); // 1 takes 0x10, 2 gets 0x20
        check(g.tick(1).empty(), __LINE__);
    }
    // Waiting for a game: named after 5 s of stand-ins while the other keeps asking, cleared once it listens.
    {
        Rig g;
        g.frame(11, 0x01, 0x00, 0.0);
        g.tick(0.3);
        double t = 0.3;
        for (; t < 6.0; t += 0.1) g.frame(11, 0x01, 0x00, t);
        check(g.state(t).waiting_for == 2, __LINE__);
        check(g.state(t + 3).waiting_for == 0, __LINE__); // nobody asks any more
        g.frame(12, 0x00, 0x80, t);
        check(g.state(t).waiting_for == 0, __LINE__);
    }
    // Unplug: both connections are closed, nothing goes across any more.
    {
        Rig g;
        g.frame(11, 0x01, 0x00, 0.0);
        g.r.unplug(g.cable);
        auto closes = g.r.take_closes();
        std::sort(closes.begin(), closes.end());
        check(closes == std::vector<uint64_t>({11, 12}), __LINE__);
        check(g.r.cables(0).empty(), __LINE__);
        check(g.frame(11, 0x01, 0x00, 0.1).empty(), __LINE__); // closed: unknown connection
        g.r.connected(1, 21);
        check(is(g.frame(21, 0x01, 0x00, 0.3), {{21, 0xFF, 0x80}}), __LINE__);
    }
    // A new connection of a game replaces its old one; the partner's request to the old one is dropped.
    {
        Rig g;
        g.frame(11, 0x01, 0x00, 0.0); // delivered to 12
        g.r.connected(2, 22);
        check(g.r.take_closes() == std::vector<uint64_t>({12}), __LINE__);
        check(is(g.tick(0.3), {{11, 0xFF, 0x80}}), __LINE__);
        check(is(g.frame(11, 0x02, 0x00, 0.4), {{22, 0x02, 0x00}}), __LINE__);
        check(is(g.frame(22, 0x03, 0x80, 0.5), {{11, 0x03, 0x80}}), __LINE__);
    }
    // A game that goes away takes its cable out; the partner is an empty port at once.
    {
        Rig g;
        g.frame(11, 0x01, 0x00, 0.0);
        g.r.remove_game(2);
        check(g.r.cables(0).empty() && !g.r.has_game(2), __LINE__);
        auto closes = g.r.take_closes();
        std::sort(closes.begin(), closes.end());
        check(closes == std::vector<uint64_t>({11, 12}), __LINE__);
        g.r.connected(1, 31);
        check(is(g.frame(31, 0x01, 0x00, 0.2), {{31, 0xFF, 0x80}}), __LINE__);
    }
    // A game in two cables' worth of lines: removing it takes every one out, with no stale entry left.
    {
        CableRelay r;
        for (uint64_t g : {1, 2, 3, 4}) r.add_game(g);
        const uint64_t c1 = r.connect(1, 2), c2 = r.connect(3, 4);
        check(c1 && c2 && r.cables(0).size() == 2, __LINE__);
        r.remove_game(1);
        r.remove_game(3);
        check(r.cables(0).empty(), __LINE__);
        r.remove_game(2);
        r.remove_game(4);
        check(r.cables(0).empty() && !r.has_game(2) && !r.has_game(4), __LINE__);
    }
    // One game's connection ends on a joined pair: the partner gets the empty cable at once, the
    // cable stays, and after a reconnect a request reaches the new connection.
    {
        Rig g;
        check(is(g.frame(11, 0x01, 0x00, 0.0), {{12, 0x01, 0x00}}), __LINE__);
        check(is(g.frame(12, 0x02, 0x80, 0.01), {{11, 0x02, 0x80}}), __LINE__);
        g.r.disconnected(12);
        check(g.r.cables(0).size() == 1 && g.r.cables(0)[0].id == g.cable, __LINE__);
        check(is(g.frame(11, 0x03, 0x00, 0.05), {{11, 0xFF, 0x80}}), __LINE__);
        g.r.connected(2, 22);
        check(g.r.cables(0).size() == 1, __LINE__);
        check(is(g.frame(11, 0x05, 0x00, 0.4), {{22, 0x05, 0x00}}), __LINE__);
        check(is(g.frame(22, 0x06, 0x80, 0.45), {{11, 0x06, 0x80}}), __LINE__);
    }
    // Both drive the clock, but the partner's request to this side was lost with its old connection:
    // this side gets the empty cable at once instead of after 250 ms.
    {
        Rig g;
        g.frame(12, 0x09, 0x00, 0.0);      // to 11, 12 waits
        g.r.connected(1, 21);              // 11 replaced: that request is gone
        g.r.take_closes();
        auto w = g.frame(21, 0x0A, 0x00, 0.01); // crossing: 12 reads 0x0A, 21 has nothing coming
        check(is(w, {{12, 0x0A, 0x00}, {21, 0xFF, 0x80}}), __LINE__);
    }
    // The games the runtime links.
    for (const char* id : {"pokered", "pokeblue", "pokeyellow", "pokegold", "pokesilver", "pokecrystal"})
        check(pv::app::runtime_link_game(id), __LINE__);
    check(!pv::app::runtime_link_game("pokestadium") && !pv::app::runtime_link_game(""), __LINE__);
}

#ifndef _WIN32
// Gambatte's network client, as it uses its socket.
struct Client {
    int fd = -1;
    explicit Client(uint16_t port) {
        fd = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(port);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (::connect(fd, (sockaddr*)&a, sizeof a) != 0) {
            ::close(fd);
            fd = -1;
        }
        int one = 1;
        if (fd >= 0) setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    }
    ~Client() {
        if (fd >= 0) ::close(fd);
    }
    bool read2(uint8_t* b, int ms) {
        int got = 0;
        while (got < 2) {
            pollfd p{fd, POLLIN, 0};
            if (poll(&p, 1, ms) <= 0) return false;
            const ssize_t r = recv(fd, b + got, 2 - got, 0);
            if (r <= 0) return false;
            got += (int)r;
        }
        return true;
    }
    // Drives the clock: writes, then waits for one frame.
    int send_byte(uint8_t d, int ms = 3000) {
        const uint8_t b[2] = {d, 0};
        if (::send(fd, b, 2, MSG_NOSIGNAL) != 2) return -1;
        uint8_t in[2];
        return read2(in, ms) ? in[0] : -1;
    }
    // Follows the clock: answers a frame if one is there.
    int check_byte(uint8_t out) {
        int avail = 0;
        ioctl(fd, FIONREAD, &avail);
        if (avail < 2) return -1;
        uint8_t in[2];
        if (!read2(in, 100)) return -1;
        const uint8_t b[2] = {out, 0x80};
        ::send(fd, b, 2, MSG_NOSIGNAL);
        return in[0];
    }
    bool closed(int ms) {
        pollfd p{fd, POLLIN, 0};
        if (poll(&p, 1, ms) <= 0) return false;
        char c;
        return recv(fd, &c, 1, MSG_PEEK) == 0;
    }
};

inline void run_sockets(const std::function<void(bool, int)>& check) {
    using namespace std::chrono;
    pv::platform::LinkRelay relay;
    std::vector<std::string> lines;
    std::mutex m;
    relay.set_log([&](const std::string& l) {
        std::lock_guard<std::mutex> lock(m);
        lines.push_back(l);
    });
    const uint16_t pa = relay.open_port(1), pb = relay.open_port(2);
    check(pa >= 56400 && pa <= 56420 && pb >= 56400 && pb <= 56420 && pa != pb, __LINE__);
    check(relay.open_port(1) == pa && relay.has_port(1), __LINE__);
    Client a(pa), b(pb);
    check(a.fd >= 0 && b.fd >= 0, __LINE__);
    // No cable: the empty port at once.
    auto t0 = steady_clock::now();
    check(a.send_byte(0x01) == 0xFF, __LINE__);
    check(steady_clock::now() - t0 < milliseconds(150), __LINE__);
    const uint64_t cable = relay.connect(1, 2);
    check(cable != 0 && relay.cables().size() == 1 && relay.cables()[0].plugged, __LINE__);
    // A byte each way, answered by the partner.
    std::thread follower([&] {
        const auto end = steady_clock::now() + seconds(3);
        while (steady_clock::now() < end)
            if (b.check_byte(0xB0) == 0xA0) return;
    });
    check(a.send_byte(0xA0) == 0xB0, __LINE__);
    follower.join();
    check(relay.cables()[0].talking, __LINE__);
    // A partner that does not listen: 0xFF after about 250 ms, then at once.
    t0 = steady_clock::now();
    check(a.send_byte(0x02) == 0xFF, __LINE__);
    const auto waited = steady_clock::now() - t0;
    check(waited >= milliseconds(240) && waited < milliseconds(1000), __LINE__);
    t0 = steady_clock::now();
    check(a.send_byte(0x03) == 0xFF && steady_clock::now() - t0 < milliseconds(150), __LINE__);
    // It takes the old byte late; its answer is dropped, and the next request goes through.
    check(b.check_byte(0x77) == 0x02, __LINE__);
    std::this_thread::sleep_for(milliseconds(20));
    std::thread follower2([&] {
        const auto end = steady_clock::now() + seconds(3);
        while (steady_clock::now() < end)
            if (b.check_byte(0xB1) == 0xA1) return;
    });
    check(a.send_byte(0xA1) == 0xB1, __LINE__);
    follower2.join();
    pv::app::CableCounters c;
    check(relay.counters(cable, &c) && c.stand_ins == 1 && c.withheld == 1 && c.dropped_late == 1 && c.answered == 2,
          __LINE__);
    // Unplug closes both connections.
    relay.unplug(cable);
    check(a.closed(1000) && b.closed(1000), __LINE__);
    check(relay.cables().empty(), __LINE__);
    // A game that turns off: its cable comes out, its port stays, a new client is an empty port.
    {
        const uint64_t c2 = relay.connect(1, 2);
        check(c2 != 0, __LINE__);
        Client a3(pa), b3(pb);
        std::this_thread::sleep_for(milliseconds(50));
        relay.unplug_game(2);
        check(relay.cables().empty() && relay.has_port(2), __LINE__);
        Client b4(pb);
        check(b4.fd >= 0 && b4.send_byte(0x11) == 0xFF, __LINE__);
    }
    // A game reconnects: an empty port again.
    Client a2(pa);
    check(a2.send_byte(0x01) == 0xFF, __LINE__);
    relay.close_port(1);
    check(!relay.has_port(1) && a2.closed(1000), __LINE__);
    relay.close_port(1); // twice is fine
    std::lock_guard<std::mutex> lock(m);
    bool logged = false;
    for (const auto& l : lines) logged = logged || l.find("taken out") != std::string::npos;
    check(logged, __LINE__);
}
#endif

} // namespace relay_tests
