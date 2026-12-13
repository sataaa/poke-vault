#include "CableRelay.hpp"

#include <algorithm>
#include <cstdio>

namespace pv::app {

namespace {

std::string text(const char* format, unsigned long long a, unsigned long long b = 0, unsigned long long c = 0) {
    char buffer[160];
    std::snprintf(buffer, sizeof buffer, format, a, b, c);
    return buffer;
}

} // namespace

bool runtime_link_game(const std::string& id) {
    return id == "pokered" || id == "pokeblue" || id == "pokeyellow" || id == "pokegold" || id == "pokesilver" ||
           id == "pokecrystal";
}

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

void CableRelay::reset_side(Side& s) {
    if (s.conn) m_conn_game.erase(s.conn);
    s = Side{};
}

bool CableRelay::silent(const Side& s) const {
    return std::any_of(s.queue.begin(), s.queue.end(), [](const Delivered& d) { return d.timed_out; });
}

bool CableRelay::add_game(uint64_t game) {
    if (m_games.count(game)) return false;
    m_games[game] = Side{};
    if (Line* l = line_of(game); l && m_games.count(l->cable.other(game))) {
        l->cable.plugged = true;
        log(text("link cable %llu plugged in (connecting)", l->cable.id));
    }
    return true;
}

// The cable's two connections are closed: whatever is still in their sockets goes with them.
void CableRelay::end_pairing(Line& line) {
    for (uint64_t g : {line.cable.a, line.cable.b}) {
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
    l.cable.plugged = m_games.count(a) && m_games.count(b);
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
    char buffer[240];
    std::snprintf(buffer, sizeof buffer,
                  "link cable %llu taken out: %llu+%llu frames, %llu answered, %llu stand-ins, %llu answered at once "
                  "for a silent game, %llu late answers dropped, longest wait %.0f ms",
                  (unsigned long long)cable, (unsigned long long)c.frames[0], (unsigned long long)c.frames[1],
                  (unsigned long long)c.answered, (unsigned long long)c.stand_ins, (unsigned long long)c.withheld,
                  (unsigned long long)c.dropped_late, c.longest_wait * 1000);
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
            if (s.silent_since >= 0 && now - s.silent_since >= kWaitNotice && other->second.asked >= 0 &&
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
    if (line) line->count.longest_wait = std::max(line->count.longest_wait, now - s.since);
    s.waiting = false;
    s.request = 0;
}

void CableRelay::on_frame(uint64_t game, Side& s, uint8_t data, uint8_t flag, double now, std::vector<RelayWrite>* out) {
    Line* line = line_of(game);
    if (line && line->cable.plugged) line->count.frames[line->cable.a == game ? 0 : 1]++;
    Side* peer = line && line->cable.plugged ? peer_of(game, line) : nullptr;
    auto took = [&](const Delivered& d) {
        if (d.timed_out && !silent(s)) s.silent_since = -1;
    };

    if (flag == kAnswer) {
        // It took the oldest request delivered to it, and answered it.
        if (s.queue.empty()) {
            if (line) line->count.dropped_late++;
            return;
        }
        const Delivered d = s.queue.front();
        s.queue.pop_front();
        took(d);
        if (peer && d.live && peer->waiting && peer->request == d.seq) {
            answer(*peer, data, line, now, out);
            line->count.answered++;
            line->cable.talking = true;
        } else if (line) {
            line->count.dropped_late++;
        }
        return;
    }

    // A request: the game now reads one frame as its answer, the oldest one waiting for it.
    if (!s.queue.empty()) {
        const Delivered d = s.queue.front();
        s.queue.pop_front();
        took(d);
        s.waiting = false;
        s.request = 0;
        if (d.live && line) line->cable.talking = true; // both drove the clock at once: each read the other's byte
    } else {
        s.waiting = true;
        s.since = now;
        s.request = 0;
    }
    if (!peer) {
        if (s.waiting) answer(s, kEmpty, nullptr, now, out); // nothing at the other end
        return;
    }
    if (withhold && silent(*peer)) {
        // The partner has not taken the last request yet: do not stack another one behind it.
        line->count.withheld++;
        s.asked = now;
        if (s.waiting) answer(s, kEmpty, line, now, out);
        return;
    }
    if (peer->waiting) {
        // The partner drives the clock too and waits: this request is its answer.
        const uint64_t its = peer->request;
        out->push_back({peer->conn, data, flag});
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
    peer->queue.push_back({seq, s.waiting, false});
    out->push_back({peer->conn, data, flag});
    if (s.waiting) s.request = seq;
}

void CableRelay::tick(double now, std::vector<RelayWrite>* out) {
    for (auto& [game, s] : m_games) {
        if (!s.waiting || !s.conn) continue;
        Line* line = line_of(game);
        Side* peer = line && line->cable.plugged ? peer_of(game, line) : nullptr;
        if (peer && now - s.since < kStandIn) continue;
        const uint64_t request = s.request;
        answer(s, kEmpty, peer ? line : nullptr, now, out);
        if (!peer) continue;
        line->count.stand_ins++;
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
