// The link cable relay of the game runtime: its rules (app::CableRelay) with time passed in, and
// the socket layer (platform::LinkRelay) with two clients that behave like Gambatte's network client
// on real loopback connections (POSIX only; the Windows build runs the rules and the real games).
#pragma once

#include <algorithm>

#include "app/CableRelay.hpp"
#include "platform/LinkRelay.hpp"

#ifndef _WIN32
#include <arpa/inet.h>
#include <cerrno>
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
    // A silent partner: 0xFF after 250 ms, its late answer still reaches a game that keeps asking,
    // and no request is stacked behind the one it has not taken.
    {
        Rig g;
        check(is(g.frame(11, 0x01, 0x00, 0.0), {{12, 0x01, 0x00}}), __LINE__);
        check(g.tick(0.2).empty(), __LINE__);
        check(is(g.tick(0.26), {{11, 0xFF, 0x80}}), __LINE__);
        check(g.count().stand_ins == 1, __LINE__);
        check(is(g.frame(11, 0x02, 0x00, 0.30), {{11, 0xFF, 0x80}}), __LINE__); // withheld, answered at once
        check(is(g.frame(11, 0x03, 0x00, 0.40), {{11, 0xFF, 0x80}}), __LINE__);
        check(g.count().withheld == 2, __LINE__);
        // It answers the old one: the answer still goes to game 1, which has not asked again.
        check(is(g.frame(12, 0x55, 0x80, 0.45), {{11, 0x55, 0x00}}), __LINE__);
        check(g.count().carried == 1 && g.count().dropped_late == 0, __LINE__);
        // Game 1 sends another byte: it reads that answer; its byte still goes to game 2, whose
        // answer to it then has nobody waiting.
        check(is(g.frame(11, 0x04, 0x00, 0.60), {{12, 0x04, 0x00}}), __LINE__);
        check(g.frame(12, 0x66, 0x80, 0.61).empty(), __LINE__);
        check(g.count().dropped_late == 1, __LINE__);
        check(is(g.frame(11, 0x05, 0x00, 0.70), {{12, 0x05, 0x00}}), __LINE__); // in step again
        check(is(g.frame(12, 0x67, 0x80, 0.71), {{11, 0x67, 0x80}}), __LINE__);
        check(g.count().longest_wait >= 0.25 && g.count().longest_wait < 0.3, __LINE__);
    }
    // A game that went quiet after its stand-in has moved on: the partner's late answer is dropped.
    {
        Rig g;
        g.frame(11, 0x00, 0x00, 0.0);
        check(is(g.tick(0.26), {{11, 0xFF, 0x80}}), __LINE__);
        check(g.tick(1.0).empty(), __LINE__);
        check(g.frame(12, 0x02, 0x80, 1.2).empty(), __LINE__);
        check(g.count().carried == 0 && g.count().dropped_late == 1, __LINE__);
        check(is(g.frame(11, 0x01, 0x00, 1.3), {{12, 0x01, 0x00}}), __LINE__); // nothing stale to read
        check(is(g.frame(12, 0x02, 0x80, 1.31), {{11, 0x02, 0x80}}), __LINE__);
    }
    // A byte nobody takes is lost, as on a cable: kForget after its stand-in the connection that
    // holds it is reset (a socket cannot take it back). The other game gets the empty cable at once
    // and still sees whom it waits for; the reset game's emulator connects again by itself.
    {
        Rig g;
        g.frame(11, 0x00, 0x00, 0.0);
        g.tick(0.26);
        g.r.take_closes();
        check(g.tick(0.26 + CableRelay::kForget - 0.1).empty() && g.r.take_closes().empty(), __LINE__);
        check(g.tick(0.26 + CableRelay::kForget + 0.01).empty(), __LINE__);
        const auto closes = g.r.take_closes();
        check(closes.size() == 1 && closes[0] == 12 && g.count().forgotten == 1, __LINE__);
        check(g.tick(3.0).empty() && g.r.take_closes().empty(), __LINE__); // once
        check(is(g.frame(11, 0x01, 0x00, 6.9), {{11, 0xFF, 0x80}}), __LINE__);
        check(g.state(7.0).waiting_for == 2, __LINE__);
        check(g.r.connected(2, 22), __LINE__);
        check(g.state(7.1).waiting_for == 0, __LINE__);
        check(is(g.frame(11, 0x01, 0x00, 8.0), {{22, 0x01, 0x00}}), __LINE__); // only the new byte
        check(is(g.frame(22, 0x02, 0x80, 8.01), {{11, 0x02, 0x80}}), __LINE__);
    }
    // A byte whose sender never waited for it (it had read its answer elsewhere) is lost the same
    // way: game 1 reads game 2's old byte as its answer, and its own byte goes to game 2, which is
    // not listening. That was the old byte game 2 found on its way back to the receptionist.
    {
        Rig g;
        check(is(g.frame(12, 0x00, 0x00, 205.87), {{11, 0x00, 0x00}}), __LINE__);
        check(is(g.tick(206.13), {{12, 0xFF, 0x80}}), __LINE__);
        check(is(g.frame(11, 0x00, 0x00, 207.0), {{12, 0x00, 0x00}}), __LINE__); // reads 0x00; sends its own
        g.r.take_closes();
        check(g.tick(207.0 + CableRelay::kStandIn + CableRelay::kForget - 0.05).empty() && g.r.take_closes().empty(),
              __LINE__);
        g.tick(207.0 + CableRelay::kStandIn + CableRelay::kForget + 0.05);
        check(g.r.take_closes() == std::vector<uint64_t>{12} && g.count().forgotten == 1, __LINE__);
    }
    // Checks at four times real speed: every wait is a quarter.
    {
        Rig g;
        g.r.time_scale = 4;
        g.frame(11, 0x01, 0x00, 0.0);
        check(g.tick(CableRelay::kStandIn / 4 - 0.01).empty(), __LINE__);
        check(is(g.tick(CableRelay::kStandIn / 4 + 0.01), {{11, 0xFF, 0x80}}), __LINE__);
    }
    // A game that drives the clock reads the old byte as its answer, so its connection is not
    // reset; its own byte, which nobody waits for and game 1 never takes, is lost like any other.
    {
        Rig g;
        g.frame(11, 0x00, 0x00, 0.0);
        g.tick(0.26);
        g.r.take_closes();
        g.frame(12, 0x05, 0x00, 0.3); // crossing: game 2 reads the 0x00 as its answer at once
        check(g.tick(5.0).empty() && g.r.take_closes() == std::vector<uint64_t>{11} && g.count().forgotten == 1,
              __LINE__);
    }
    // The Cable Club's "please wait" on a second visit: game 1 repeats 0x01 each frame; game 2 starts
    // listening only after the stand-in, takes that 0x01 (it now follows game 1's clock) and answers
    // 0x02. On a cable the two bytes cross in one exchange: game 1's next 0x01 reads the 0x02 and is
    // not delivered, as game 2 already holds that byte. Both are connected, neither a byte ahead.
    {
        Rig g;
        check(is(g.frame(11, 0x01, 0x00, 0.00), {{12, 0x01, 0x00}}), __LINE__);
        check(is(g.tick(0.26), {{11, 0xFF, 0x80}}), __LINE__);                  // stand-in
        check(is(g.frame(11, 0x01, 0x00, 0.27), {{11, 0xFF, 0x80}}), __LINE__); // at once, not queued
        check(is(g.frame(11, 0x01, 0x00, 0.29), {{11, 0xFF, 0x80}}), __LINE__);
        check(is(g.frame(12, 0x02, 0x80, 0.30), {{11, 0x02, 0x00}}), __LINE__); // it listens now
        check(g.frame(11, 0x01, 0x00, 0.31).empty(), __LINE__);               // reads 0x02, not delivered
        check(g.count().carried == 1 && g.count().dropped_late == 0, __LINE__);
        check(g.tick(2.0).empty(), __LINE__); // nothing waits, nothing is left in either socket
        check(is(g.frame(11, 0x07, 0x00, 2.1), {{12, 0x07, 0x00}}), __LINE__); // and the link goes on
        check(is(g.frame(12, 0x08, 0x80, 2.11), {{11, 0x08, 0x80}}), __LINE__);
        check(g.state(2.2).waiting_for == 0, __LINE__);
    }
    // Leaving the Cable Club, then the second visit: game 2's 0x00 on the way out is never taken;
    // it is reset away long before game 1 talks to the receptionist again, so game 1's first listen
    // there gets game 2's handshake byte, not the old one.
    {
        Rig g;
        check(is(g.frame(12, 0x00, 0x00, 205.87), {{11, 0x00, 0x00}}), __LINE__);
        check(is(g.tick(206.13), {{12, 0xFF, 0x80}}), __LINE__);
        g.r.take_closes();
        g.tick(208.0);
        check(g.r.take_closes() == std::vector<uint64_t>{11}, __LINE__);
        check(is(g.frame(12, 0x00, 0x00, 209.0), {{12, 0xFF, 0x80}}), __LINE__); // empty cable, at once
        check(g.r.connected(1, 21), __LINE__); // game 1 uses the cable again
        check(is(g.frame(12, 0x01, 0x00, 232.17), {{21, 0x01, 0x00}}), __LINE__);
        check(is(g.frame(21, 0x02, 0x80, 232.20), {{12, 0x02, 0x80}}), __LINE__);
        check(g.count().forgotten == 1 && g.count().dropped_late == 0, __LINE__);
    }
    // The second visit as the games did it: game 2 leaves the room with 0x00 that game 1 never
    // takes (stand-in); 12 s on, game 1 listens, takes that old 0x00 and answers 0x02, which goes
    // nowhere (game 2 went quiet). Game 1 then repeats 0x01 with a stand-in; game 2 listens 0.3 s
    // later, takes it and answers 0x02, which reaches game 1: both are connected.
    {
        Rig g;
        check(is(g.frame(12, 0x00, 0x00, 212.72), {{11, 0x00, 0x00}}), __LINE__);
        check(is(g.tick(212.98), {{12, 0xFF, 0x80}}), __LINE__);
        check(g.frame(11, 0x02, 0x80, 225.40).empty(), __LINE__); // the old leave byte; answer dropped
        check(g.count().dropped_late == 1 && g.count().carried == 0, __LINE__);
        check(is(g.frame(11, 0x01, 0x00, 225.45), {{12, 0x01, 0x00}}), __LINE__);
        check(is(g.tick(225.71), {{11, 0xFF, 0x80}}), __LINE__);
        double t = 225.72;
        for (; t < 226.02; t += 0.0167) check(is(g.frame(11, 0x01, 0x00, t), {{11, 0xFF, 0x80}}), __LINE__);
        check(is(g.frame(12, 0x02, 0x80, 226.03), {{11, 0x02, 0x00}}), __LINE__);
        check(g.frame(11, 0x01, 0x00, 226.04).empty(), __LINE__); // reads 0x02: connected
        check(g.count().carried == 1, __LINE__);
        check(is(g.frame(11, 0x55, 0x00, 226.10), {{12, 0x55, 0x00}}), __LINE__); // in step
        check(is(g.frame(12, 0x66, 0x80, 226.11), {{11, 0x66, 0x80}}), __LINE__);
    }
    // The same, but game 2 at once drives the clock too (its request comes with its answer): that
    // is still the one exchange, so game 2 keeps the 0x01 it took and nothing more reaches game 1.
    {
        Rig g;
        g.frame(11, 0x01, 0x00, 0.00);
        g.tick(0.26);
        check(is(g.frame(12, 0x02, 0x80, 0.30), {{11, 0x02, 0x00}}), __LINE__);
        check(is(g.frame(12, 0x01, 0x00, 0.3005), {{12, 0x01, 0x80}}), __LINE__);
        check(g.frame(11, 0x01, 0x00, 0.31).empty(), __LINE__); // reads 0x02: the late exchange
        check(is(g.frame(11, 0x00, 0x00, 0.32), {{12, 0x00, 0x00}}), __LINE__); // in step
        check(is(g.frame(12, 0x00, 0x80, 0.33), {{11, 0x00, 0x80}}), __LINE__);
        check(g.tick(2.0).empty() && g.count().stand_ins == 1 && g.count().one_exchange == 1, __LINE__);
    }
    // The Cable Club's "please wait" with both games in it: game 2 listens for a moment each frame,
    // then sends 0x01 itself. It takes game 1's 0x01 in that moment and answers 0x02 (game 1 now
    // drives the clock), then sends its own 0x01 in the same instant. That is one exchange: game 2
    // gets back the 0x01 it took (it follows the clock now) and game 1 gets nothing more, so its
    // next byte is the first of the connected link.
    {
        Rig g;
        check(is(g.frame(11, 0x01, 0x00, 224.3350), {{12, 0x01, 0x00}}), __LINE__);
        check(is(g.frame(12, 0x02, 0x80, 224.3448), {{11, 0x02, 0x80}}), __LINE__);
        check(is(g.frame(12, 0x01, 0x00, 224.3449), {{12, 0x01, 0x80}}), __LINE__);
        check(is(g.frame(11, 0x00, 0x00, 224.3550), {{12, 0x00, 0x00}}), __LINE__); // not crossed
        check(is(g.frame(12, 0x00, 0x80, 224.3560), {{11, 0x00, 0x80}}), __LINE__);
        check(g.count().one_exchange == 1 && g.count().answered == 2, __LINE__);
        // A request well after its answer is a new exchange, sent on as always.
        check(is(g.frame(11, 0x05, 0x00, 224.40), {{12, 0x05, 0x00}}), __LINE__);
        check(is(g.frame(12, 0x06, 0x80, 224.41), {{11, 0x06, 0x80}}), __LINE__);
        check(is(g.frame(12, 0x07, 0x00, 224.42), {{11, 0x07, 0x00}}), __LINE__);
        check(g.count().one_exchange == 1, __LINE__);
    }
    // Game 1 listens instead of sending: it takes the late answer as a byte the partner clocked (so
    // it comes with a request's flag, never the answer flag a listener would read as a speed), and
    // its reply answers nothing.
    {
        Rig g;
        g.frame(11, 0x01, 0x00, 0.0);
        g.tick(0.26);
        check(is(g.frame(12, 0x02, 0x80, 0.3), {{11, 0x02, 0x00}}), __LINE__);
        check(g.frame(11, 0x0A, 0x80, 0.6).empty(), __LINE__);
        check(g.count().carried == 1 && g.count().dropped_late == 1, __LINE__);
        check(is(g.frame(12, 0x09, 0x00, 0.7), {{11, 0x09, 0x00}}), __LINE__); // in step again
        check(is(g.frame(11, 0x0B, 0x80, 0.71), {{12, 0x0B, 0x80}}), __LINE__);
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
    int why = 0; // errno, when it could not connect
    explicit Client(uint16_t port) {
        fd = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(port);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (::connect(fd, (sockaddr*)&a, sizeof a) != 0) {
            why = errno;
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
    // Reads past anything left: the relay resets, so the end is an error, not an end of stream.
    bool closed(int ms) {
        for (;;) {
            pollfd p{fd, POLLIN, 0};
            if (poll(&p, 1, ms) <= 0) return false;
            char c[64];
            if (recv(fd, c, sizeof c, 0) <= 0) return true;
        }
    }
};

// A socket listening on a port of 127.0.0.1; -1 when that cannot be had (errno says why).
inline int hold_port(uint16_t port) {
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (fd < 0 || (bind(fd, (const sockaddr*)&a, sizeof a) == 0 && listen(fd, 1) == 0)) return fd;
    const int why = errno;
    ::close(fd);
    errno = why;
    return -1;
}

// Why the relay's ports cannot be used here, for who reads the failure.
inline void say_port_trouble() {
    using pv::platform::LinkRelay;
    int free = 0, why = 0;
    for (int p = LinkRelay::kFirstPort; p <= LinkRelay::kLastPort; p++) {
        const int fd = hold_port((uint16_t)p);
        if (fd < 0) why = errno;
        else free++, ::close(fd);
    }
    printf("    the cable tests need two free ports from %d to %d on 127.0.0.1 and connections to them: %d can be listened on%s%s\n",
           LinkRelay::kFirstPort, LinkRelay::kLastPort, free, why ? ", the others not: " : "", why ? strerror(why) : "");
}

// Waits for something the relay does on its own thread; false when it has not happened in time.
template <class F>
bool eventually(F&& happened, std::chrono::milliseconds limit = std::chrono::seconds(3)) {
    for (const auto end = std::chrono::steady_clock::now() + limit; !happened();) {
        if (std::chrono::steady_clock::now() >= end) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return true;
}

// Every port of the range taken by others: no port, said in the log, and nothing kept. One given
// back is used.
inline void run_taken_ports(const std::function<void(bool, int)>& check) {
    using pv::platform::LinkRelay;
    std::vector<int> held;
    for (int p = LinkRelay::kFirstPort; p <= LinkRelay::kLastPort; p++) held.push_back(hold_port((uint16_t)p));
    {
        LinkRelay relay;
        std::string said;
        relay.set_log([&](const std::string& l) { said += l + "\n"; });
        check(relay.open_port(1) == 0 && !relay.has_port(1), __LINE__);
        check(said.find("every port from 56400 to 56420 is taken") != std::string::npos, __LINE__);
        const auto mine = std::find_if(held.rbegin(), held.rend(), [](int fd) { return fd >= 0; });
        if (mine == held.rend()) {
            check(false, __LINE__);
            say_port_trouble();
        } else {
            const int port = LinkRelay::kLastPort - (int)(mine - held.rbegin());
            ::close(*mine);
            *mine = -1;
            check(relay.open_port(1) == port && relay.has_port(1), __LINE__);
            Client c((uint16_t)port);
            check(relay.open_port(2) == 0 && !relay.has_port(2), __LINE__); // the only one
            if (c.fd >= 0) {
                check(c.send_byte(0x01) == 0xFF, __LINE__);
                relay.close_port(1);
                check(c.closed(1000), __LINE__);
            } else {
                check(false, __LINE__);
                printf("    could not connect to 127.0.0.1:%d: %s\n", port, strerror(c.why));
            }
        }
    }
    for (int fd : held)
        if (fd >= 0) ::close(fd);
}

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
    // Without its ports nothing below can work: one failure that says why, not one for each step.
    if (!pa || !pb) {
        check(false, __LINE__);
        relay.close_port(1); // before the ports are looked at
        relay.close_port(2);
        say_port_trouble();
        return;
    }
    check(pa >= 56400 && pa <= 56420 && pb >= 56400 && pb <= 56420 && pa != pb, __LINE__);
    check(relay.open_port(1) == pa && relay.has_port(1), __LINE__);
    Client a(pa), b(pb);
    if (a.fd < 0 || b.fd < 0) {
        check(false, __LINE__);
        printf("    could not connect to 127.0.0.1:%d and :%d: %s\n", pa, pb, strerror(a.fd < 0 ? a.why : b.why));
        return;
    }
    check(true, __LINE__);
    // No cable: the empty port at once.
    auto t0 = steady_clock::now();
    check(a.send_byte(0x01) == 0xFF, __LINE__);
    check(steady_clock::now() - t0 < milliseconds(150), __LINE__);
    check(b.send_byte(0x01) == 0xFF, __LINE__); // answered: the relay has both connections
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
    // It takes the old byte late; its answer goes to the first game, whose next request of that
    // byte reads it and is not delivered; then bytes go both ways again.
    pv::app::CableCounters c;
    check(relay.counters(cable, &c) && c.carried == 0, __LINE__);
    check(b.check_byte(0x77) == 0x02, __LINE__);
    check(eventually([&] { return relay.counters(cable, &c) && c.carried == 1; }), __LINE__);
    check(a.send_byte(0x02) == 0x77, __LINE__);
    std::thread follower2([&] {
        const auto end = steady_clock::now() + seconds(3);
        while (steady_clock::now() < end)
            if (b.check_byte(0xB1) == 0xA1) return;
    });
    check(a.send_byte(0xA1) == 0xB1, __LINE__);
    follower2.join();
    check(relay.counters(cable, &c) && c.stand_ins == 1 && c.withheld == 1 && c.carried == 1 && c.dropped_late == 0 &&
              c.answered == 2,
          __LINE__);
    // A byte nobody takes: kForget after its stand-in, its holder's connection is reset. On
    // Windows a reset drops what the game has not read (a graceful close would leave it readable);
    // Linux may still hand it over before the error, so here only the reset is checked.
    t0 = steady_clock::now();
    check(a.send_byte(0x09) == 0xFF, __LINE__);
    check(eventually([&] { return relay.counters(cable, &c) && c.forgotten == 1; }, seconds(5)), __LINE__);
    check(steady_clock::now() - t0 >= duration<double>(pv::app::CableRelay::kForget), __LINE__);
    check(b.closed(500), __LINE__);
    // Unplug closes both connections.
    relay.unplug(cable);
    check(a.closed(1000) && b.closed(1000), __LINE__);
    check(relay.cables().empty(), __LINE__);
    // A game that turns off: its cable comes out, its port stays, a new client is an empty port.
    {
        const uint64_t c2 = relay.connect(1, 2);
        check(c2 != 0, __LINE__);
        // An answer of any kind shows that the relay has taken the connection.
        Client a3(pa), b3(pb);
        check(a3.send_byte(0x10) >= 0 && b3.send_byte(0x20) >= 0, __LINE__);
        relay.unplug_game(2);
        check(a3.closed(1000) && b3.closed(1000), __LINE__);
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
    // The trace (checks): connections, reads, frames and decisions, the log's lines, each with the
    // relay's clock, in order; empty lines now and then while nothing happens.
    {
        std::vector<std::string> trace; // outlives the relay, whose thread writes to it
        std::mutex tm;
        pv::platform::LinkRelay traced;
        traced.set_log([](const std::string&) {});
        traced.set_trace([&](const std::string& l) {
            std::lock_guard<std::mutex> lock(tm);
            trace.push_back(l);
        });
        const uint16_t p1 = traced.open_port(1);
        Client c(p1);
        check(c.fd >= 0 && c.send_byte(0x42) == 0xFF, __LINE__);
        auto at = [&](const char* what) {
            for (size_t i = 0; i < trace.size(); i++)
                if (trace[i].find(what) != std::string::npos) return (int)i;
            return -1;
        };
        // Until the answer's line and an idle line are there (the writer runs after the relay's loop).
        std::unique_lock<std::mutex> tl(tm);
        for (const auto end = steady_clock::now() + seconds(3);
             (at("g1 <- answer  FF/80") < 0 || std::count(trace.begin(), trace.end(), std::string()) < 1) &&
             steady_clock::now() < end;) {
            tl.unlock();
            std::this_thread::sleep_for(milliseconds(10));
            tl.lock();
        }
        const int port = at("log      link port of game 1: 127.0.0.1:"), accept = at("g1 accept   connection"),
                  read = at("g1 read     2 bytes"), request = at("g1 -> request 42/00"), answer = at("g1 <- answer  FF/80");
        check(port >= 0 && port < accept && accept < read && read < request && request < answer, __LINE__);
        check(at("no peer") > request, __LINE__);
        double t = -1;
        check(read >= 0 && sscanf(trace[read].c_str(), "%lf", &t) == 1 && t > 0 && t < 10, __LINE__);
        check(std::count(trace.begin(), trace.end(), std::string()) >= 1, __LINE__);
        // Never going back in time.
        double last = -1;
        bool ordered = true;
        for (const std::string& l : trace) {
            double x = 0;
            if (l.empty() || sscanf(l.c_str(), "%lf", &x) != 1) continue;
            ordered = ordered && x >= last;
            last = x;
        }
        check(ordered, __LINE__);
        tl.unlock();
        traced.close_port(1);
    }
    // No trace asked for (or taken back before the first port): the writer is never called.
    {
        std::atomic<int> calls{0};
        pv::platform::LinkRelay quiet;
        quiet.set_log([](const std::string&) {});
        quiet.set_trace([&](const std::string&) { calls++; });
        quiet.set_trace(nullptr);
        const uint16_t p1 = quiet.open_port(1);
        Client c(p1);
        check(c.fd >= 0 && c.send_byte(0x42) == 0xFF, __LINE__);
        // Long enough for idle lines (every 0.25 s), which would have come by now.
        const auto end = steady_clock::now() + milliseconds(600);
        while (steady_clock::now() < end && calls == 0) std::this_thread::sleep_for(milliseconds(10));
        quiet.close_port(1);
        check(calls == 0, __LINE__);
    }
}
#endif

} // namespace relay_tests
