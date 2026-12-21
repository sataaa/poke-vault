#include "CableRelay.hpp"

#include <algorithm>
#include <cstdio>

#include "Catalogue.hpp"

namespace pv::app {

namespace {

std::string text(const char* format, unsigned long long a, unsigned long long b = 0, unsigned long long c = 0) {
    char buffer[160];
    std::snprintf(buffer, sizeof buffer, format, a, b, c);
    return buffer;
}

} // namespace

bool runtime_link_game(const std::string& id) { return link_cable_of(id) == LinkCable::GameBoy; }

CableRelay::Line* CableRelay::line_of(uint64_t game) {
    for (Line& l : m_lines)
        if (l.cable.joins(game)) return &l;
    return nullptr;
}

const CableRelay::Line* CableRelay::line_of(uint64_t game) const {
    for (const Line& l : m_lines)
        if (l.cable.joins(game)) return &l;
    return nullptr;
}

// The partner's side when both games of the cable are connected.
CableRelay::Side* CableRelay::peer_of(uint64_t game, Line* line) {
    if (!line) return nullptr;
    const auto self = m_games.find(game), other = m_games.find(line->cable.other(game));
    if (self == m_games.end() || other == m_games.end() || !self->second.conn || !other->second.conn) return nullptr;
    return &other->second;
}

// The device at the other end of the game's cable, if that is what is there.
events::CableDevice* CableRelay::device_of(uint64_t game, const Line* line) const {
    if (!line) return nullptr;
    const auto it = m_devices.find(line->cable.other(game));
    return it == m_devices.end() ? nullptr : it->second.get();
}

bool CableRelay::add_device(uint64_t id, std::shared_ptr<events::CableDevice> device) {
    if (!device || present(id)) return false;
    m_devices[id] = std::move(device);
    return true;
}

void CableRelay::reset_side(Side& s) {
    if (s.conn) m_conn_game.erase(s.conn);
    s = Side{};
}

bool CableRelay::silent(const Side& s) const {
    return std::any_of(s.queue.begin(), s.queue.end(), [](const Delivered& d) { return d.timed_out; });
}

bool CableRelay::add_game(uint64_t game) {
    if (present(game)) return false;
    m_games[game] = Side{};
    if (Line* l = line_of(game); l && present(l->cable.other(game))) {
        l->cable.plugged = true;
        log(text("link cable %llu plugged in (connecting)", l->cable.id));
    }
    return true;
}

// The cable's two connections are closed: whatever is still in their sockets goes with them.
void CableRelay::end_pairing(Line& line) {
    for (uint64_t g : {line.cable.a, line.cable.b}) {
        if (const auto d = m_devices.find(g); d != m_devices.end()) d->second->cut();
        auto it = m_games.find(g);
        if (it == m_games.end()) continue;
        if (it->second.conn) m_closes.push_back(it->second.conn);
        reset_side(it->second);
    }
}

void CableRelay::remove_game(uint64_t game) {
    // unplug() erases from m_lines: collect first.
    std::vector<uint64_t> ids;
    for (const Line& l : m_lines)
        if (l.cable.joins(game)) ids.push_back(l.cable.id);
    for (uint64_t id : ids) unplug(id);
    m_devices.erase(game);
    if (auto it = m_games.find(game); it != m_games.end()) {
        if (it->second.conn) m_closes.push_back(it->second.conn);
        reset_side(it->second);
        m_games.erase(it);
    }
}

bool CableRelay::connected(uint64_t game, uint64_t conn) {
    auto it = m_games.find(game);
    if (it == m_games.end()) return false;
    Side& s = it->second;
    if (s.conn) {
        m_closes.push_back(s.conn);
        log(text("link port of game %llu: a new connection replaces the old one", game));
    }
    reset_side(s);
    s.conn = conn;
    m_conn_game[conn] = game;
    // What this game's old connection was waiting for is gone with it.
    if (Line* l = line_of(game)) {
        if (events::CableDevice* device = device_of(game, l)) device->cut();
        if (auto p = m_games.find(l->cable.other(game)); p != m_games.end())
            for (Delivered& d : p->second.queue) d.live = false;
    }
    log(text("link port of game %llu: connected", game));
    return true;
}

void CableRelay::disconnected(uint64_t conn) {
    const auto it = m_conn_game.find(conn);
    if (it == m_conn_game.end()) return;
    const uint64_t game = it->second;
    Side& s = m_games[game];
    reset_side(s);
    if (Line* l = line_of(game)) {
        if (events::CableDevice* device = device_of(game, l)) device->cut();
        if (auto p = m_games.find(l->cable.other(game)); p != m_games.end())
            for (Delivered& d : p->second.queue) d.live = false;
    }
    log(text("link port of game %llu: the game closed its connection", game));
}

uint64_t CableRelay::connect(uint64_t a, uint64_t b) {
    if (a == b || line_of(a) || line_of(b)) return 0;
    Line l;
    l.cable.id = m_next_cable++;
    l.cable.a = a;
    l.cable.b = b;
    if (m_devices.count(a) && m_devices.count(b)) return 0; // a game has to ask
    l.cable.plugged = present(a) && present(b);
    // Nothing waits in their sockets: without a cable every request was answered at once.
    m_lines.push_back(l);
    log(text("link cable %llu between games %llu and %llu", l.cable.id, a, b));
    if (l.cable.plugged) log(text("link cable %llu plugged in (connecting)", l.cable.id));
    return l.cable.id;
}

void CableRelay::unplug(uint64_t cable) {
    const auto it = std::find_if(m_lines.begin(), m_lines.end(), [&](const Line& l) { return l.cable.id == cable; });
    if (it == m_lines.end()) return;
    end_pairing(*it);
    const CableCounters& c = it->count;
    char buffer[420];
    std::snprintf(buffer, sizeof buffer,
                  "link cable %llu taken out: %llu+%llu frames, %llu answered, %llu stand-ins, %llu answered at once "
                  "for a silent game, %llu late answers given, %llu dropped, %llu bytes nobody took reset, %llu requests "
                  "kept with their answer, longest wait %.0f ms",
                  (unsigned long long)cable, (unsigned long long)c.frames[0], (unsigned long long)c.frames[1],
                  (unsigned long long)c.answered, (unsigned long long)c.stand_ins, (unsigned long long)c.withheld,
                  (unsigned long long)c.carried, (unsigned long long)c.dropped_late, (unsigned long long)c.forgotten,
                  (unsigned long long)c.one_exchange, c.longest_wait * 1000);
    log(buffer);
    m_lines.erase(it);
}

std::vector<Cable> CableRelay::cables(double now) const {
    std::vector<Cable> out;
    for (const Line& l : m_lines) {
        Cable c = l.cable;
        c.waiting_for = 0;
        for (uint64_t g : {c.a, c.b}) {
            const auto self = m_games.find(g), other = m_games.find(c.other(g));
            if (self == m_games.end() || other == m_games.end()) continue;
            const Side& s = self->second;
            if (s.silent_since >= 0 && now - s.silent_since >= kWaitNotice / time_scale && other->second.asked >= 0 &&
                now - other->second.asked < 1.0)
                c.waiting_for = g;
        }
        out.push_back(c);
    }
    return out;
}

bool CableRelay::counters(uint64_t cable, CableCounters* out) const {
    for (const Line& l : m_lines)
        if (l.cable.id == cable) {
            *out = l.count;
            return true;
        }
    return false;
}

std::vector<uint64_t> CableRelay::take_closes() {
    std::vector<uint64_t> out;
    out.swap(m_closes);
    return out;
}

std::vector<std::string> CableRelay::take_trace() {
    std::vector<std::string> out;
    out.swap(m_trace);
    return out;
}

void CableRelay::note(double now, uint64_t game, const char* what, int data, int flag, uint64_t seq) {
    if (!trace) return;
    char buffer[160];
    int n = std::snprintf(buffer, sizeof buffer, "%10.4f g%llu %-10s", now, (unsigned long long)game, what);
    if (data >= 0 && n > 0) n += std::snprintf(buffer + n, sizeof buffer - n, " %02X", data);
    if (flag >= 0 && n > 0) n += std::snprintf(buffer + n, sizeof buffer - n, "/%02X", flag);
    if (seq && n > 0) std::snprintf(buffer + n, sizeof buffer - n, " #%llu", (unsigned long long)seq);
    m_trace.push_back(buffer);
}

std::vector<std::string> CableRelay::take_log() {
    std::vector<std::string> out;
    out.swap(m_log);
    return out;
}

void CableRelay::received(uint64_t conn, const uint8_t* bytes, size_t n, double now, std::vector<RelayWrite>* out) {
    const auto it = m_conn_game.find(conn);
    if (it == m_conn_game.end()) return;
    const uint64_t game = it->second;
    Side& s = m_games[game];
    s.part.append((const char*)bytes, n);
    size_t k = 0;
    for (; k + 1 < s.part.size(); k += 2) {
        on_frame(game, s, (uint8_t)s.part[k], (uint8_t)s.part[k + 1], now, out);
        if (s.conn != conn) return; // closed while handling it
    }
    s.part.erase(0, k);
}

// `s` gets its answer: from the partner, a stand-in or the empty port.
void CableRelay::answer(Side& s, uint8_t data, Line* line, double now, std::vector<RelayWrite>* out) {
    out->push_back({s.conn, data, kAnswer});
    note(now, m_conn_game.count(s.conn) ? m_conn_game[s.conn] : 0, "<- answer", data, kAnswer);
    if (line) line->count.longest_wait = std::max(line->count.longest_wait, now - s.since);
    s.waiting = false;
    s.request = 0;
}

void CableRelay::on_frame(uint64_t game, Side& s, uint8_t data, uint8_t flag, double now, std::vector<RelayWrite>* out) {
    Line* line = line_of(game);
    if (line && line->cable.plugged) line->count.frames[line->cable.a == game ? 0 : 1]++;
    Side* peer = line && line->cable.plugged ? peer_of(game, line) : nullptr;
    note(now, game, flag == kAnswer ? "-> answer" : "-> request", data, flag);
    if (events::CableDevice* device = device_of(game, line)) {
        if (flag == kAnswer) { // it is never sent a request, so this answers nothing
            line->count.dropped_late++;
            return;
        }
        s.since = now;
        line->cable.talking = true;
        line->count.answered++;
        answer(s, device->exchange(data, now), line, now, out);
        return;
    }
    auto took = [&](const Delivered& d) {
        note(now, game, d.late_answer ? "took late" : d.timed_out ? "took stale" : d.live ? "took live" : "took dead", -1, -1, d.seq);
        if (d.timed_out && !silent(s)) s.silent_since = -1;
    };

    if (flag == kAnswer) {
        // It took the oldest request delivered to it, and answered it.
        if (s.queue.empty()) {
            if (line) line->count.dropped_late++;
            note(now, game, "drop(none)");
            return;
        }
        const Delivered d = s.queue.front();
        s.queue.pop_front();
        took(d);
        s.took_at = now;
        s.took_byte = d.byte;
        if (d.late_answer) { // it read the late answer while listening: its reply answers nothing
            if (line) line->count.dropped_late++;
            note(now, game, "drop reply", data);
            return;
        }
        if (peer && d.live && peer->waiting && peer->request == d.seq) {
            answer(*peer, data, line, now, out);
            line->count.answered++;
            line->cable.talking = true;
        } else if (peer && d.timed_out && !peer->waiting && peer->asked >= 0 && now - peer->asked <= kStillAsking / time_scale) {
            // It listens only now, while the sender still asks: the answer still goes to the sender,
            // in order with what follows. A sender that stopped asking has moved on, and gets nothing.
            // It goes with the request's own clock flag, not the answer flag: if the sender listens
            // before it asks again, the emulator takes the frame as an exchange the partner clocked
            // (which it is), and reads no transfer-speed flag from it.
            line->count.carried++;
            out->push_back({peer->conn, data, d.flag});
            peer->queue.push_back({0, d.data, d.flag, false, false, true, data, now});
            note(now, line->cable.other(game), "<- late", data, d.flag, d.seq);
            line->cable.talking = true;
        } else if (line) {
            line->count.dropped_late++;
            note(now, game, "drop late", data, -1, d.seq);
        }
        return;
    }

    // A request right with its answer: the game took a byte while listening and, in the same
    // instant, drives the clock itself (the Cable Club's "please wait" listens for a moment, then
    // sends, every frame). On a cable the transfer it was in has to end before it can clock out,
    // so the two are one exchange and its register keeps the byte it took. The emulator instead
    // reads a new frame for the second and overwrites that byte, so the game that took the
    // partner's handshake byte forgets it while the partner, which got the answer, goes on alone.
    // It gets the byte it took back, and nothing is sent to the partner.
    const bool same_exchange = s.took_at >= 0 && now - s.took_at <= kSameExchange;
    s.took_at = -1;
    if (same_exchange) {
        if (line) line->count.one_exchange++;
        note(now, game, "one exch.", s.took_byte);
        s.since = now;
        out->push_back({s.conn, s.took_byte, kAnswer});
        note(now, game, "<- answer", s.took_byte, kAnswer);
        s.waiting = false;
        s.request = 0;
        return;
    }
    // A request: the game now reads one frame as its answer, the oldest one waiting for it.
    if (!s.queue.empty()) {
        const Delivered d = s.queue.front();
        s.queue.pop_front();
        took(d);
        if (d.late_answer && d.data == data) {
            // The same byte again: the partner already holds it, and this is the exchange it was in.
            s.waiting = false;
            s.request = 0;
            note(now, game, "same byte");
            return;
        }
        s.waiting = false;
        s.request = 0;
        if (d.live && line) line->cable.talking = true; // both drove the clock at once: each read the other's byte
    } else {
        s.waiting = true;
        s.since = now;
        s.request = 0;
    }
    if (!peer) {
        if (!s.waiting) return;
        note(now, game, "no peer");
        answer(s, kEmpty, nullptr, now, out); // nothing at the other end
        // Still asking a partner that was reset for a byte it never took (see tick): the toast
        // keeps naming it.
        if (line && line->cable.plugged) {
            const auto other = m_games.find(line->cable.other(game));
            if (other != m_games.end() && other->second.silent_since >= 0) s.asked = now;
        }
        return;
    }
    if (withhold && silent(*peer)) {
        // The partner has not taken the last request yet: do not stack another one behind it.
        line->count.withheld++;
        note(now, game, "at-once");
        s.asked = now;
        if (s.waiting) answer(s, kEmpty, line, now, out);
        return;
    }
    if (peer->waiting) {
        // The partner drives the clock too and waits: this request is its answer.
        const uint64_t its = peer->request;
        out->push_back({peer->conn, data, flag});
        note(now, line->cable.other(game), "<- crossed", data, flag, its);
        line->count.longest_wait = std::max(line->count.longest_wait, now - peer->since);
        peer->waiting = false;
        peer->request = 0;
        for (Delivered& d : s.queue)
            if (d.seq == its) d.live = false;
        line->cable.talking = true;
        // This side waits too only when the partner's request to it is gone (its old connection was
        // replaced): nothing will come for it, so it gets the empty cable now, not after 250 ms.
        if (s.waiting) answer(s, kEmpty, line, now, out);
        return;
    }
    const uint64_t seq = m_next_seq++;
    peer->queue.push_back({seq, data, flag, s.waiting, false, false, data, now});
    out->push_back({peer->conn, data, flag});
    note(now, line->cable.other(game), "<- request", data, flag, seq);
    if (s.waiting) s.request = seq;
}

void CableRelay::tick(double now, std::vector<RelayWrite>* out) {
    // A byte sent while the partner did not listen is lost on a cable. Here it waits in the
    // partner's socket, and the partner would read it whenever it next listens, seconds later in
    // another part of the game (leaving the Cable Club, then talking to the receptionist again: the
    // old byte took the listen meant for the new handshake). Sockets cannot take a byte back, so
    // the partner's connection is reset, which drops what it has not read; its emulator connects
    // again by itself when it next uses the cable. It stays the game the other one waits for.
    for (auto& [game, s] : m_games) {
        // Any frame: also one whose sender had already read its answer elsewhere (no stand-in).
        if (!s.conn || s.waiting || s.queue.empty() || now - s.queue.front().at < (kStandIn + kForget) / time_scale)
            continue;
        Line* line = line_of(game);
        if (!line) continue;
        const double since = s.silent_since;
        const double sent = s.queue.front().at;
        m_closes.push_back(s.conn);
        reset_side(s);
        s.silent_since = since;
        line->count.forgotten++;
        note(now, game, "forget");
        char buffer[200];
        std::snprintf(buffer, sizeof buffer,
                      "link port of game %llu: a byte sent to it %.1f s ago was never taken; its connection is "
                      "reset so the byte is lost, as on a cable",
                      (unsigned long long)game, now - sent);
        log(buffer);
    }
    for (auto& [game, s] : m_games) {
        if (!s.waiting || !s.conn) continue;
        Line* line = line_of(game);
        Side* peer = line && line->cable.plugged ? peer_of(game, line) : nullptr;
        if (peer && now - s.since < kStandIn / time_scale) continue;
        const uint64_t request = s.request;
        answer(s, kEmpty, peer ? line : nullptr, now, out);
        if (!peer) continue;
        line->count.stand_ins++;
        note(now, game, "stand-in", -1, -1, request);
        s.asked = now;
        for (Delivered& d : peer->queue)
            if (d.seq == request && d.live) {
                d.live = false;
                d.timed_out = true;
                if (peer->silent_since < 0) peer->silent_since = now;
            }
    }
}

} // namespace pv::app
