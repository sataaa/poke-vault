#include "LinkBroker.hpp"

#include <algorithm>

#include "../platform/Log.hpp"
#include "CableRelay.hpp"

namespace pv::app {

uint64_t LinkBroker::connect(uint64_t a, uint64_t b) {
    std::shared_ptr<LinkPort> pa, pb;
    uint64_t id = 0;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (a == b || m_gone.count(a) || m_gone.count(b)) return 0;
        for (const LinePtr& l : m_lines)
            if (l->wanted && (l->cable.joins(a) || l->cable.joins(b))) return 0;
        auto line = std::make_shared<Line>();
        line->cable.id = id = m_next_id++;
        line->cable.a = a;
        line->cable.b = b;
        m_lines.push_back(line);
        if (auto it = m_ports.find(a); it != m_ports.end()) pa = it->second;
        if (auto it = m_ports.find(b); it != m_ports.end()) pb = it->second;
    }
    if (pa) pa->wake();
    if (pb) pb->wake();
    return id;
}

void LinkBroker::unplug(uint64_t cable) {
    std::shared_ptr<LinkPort> pa, pb;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (const LinePtr& l : m_lines) {
            if (l->cable.id != cable || !l->wanted) continue;
            l->wanted = false;
            if (auto it = m_ports.find(l->cable.a); it != m_ports.end()) pa = it->second;
            if (auto it = m_ports.find(l->cable.b); it != m_ports.end()) pb = it->second;
        }
    }
    if (pa) pa->wake();
    if (pb) pb->wake();
}

std::vector<Cable> LinkBroker::cables() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<Cable> out;
    for (const LinePtr& l : m_lines)
        if (l->wanted) out.push_back(l->cable);
    return out;
}

void LinkBroker::ready(uint64_t game, std::shared_ptr<LinkPort> port) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_ports[game] = std::move(port);
    }
    service(game);
}

void LinkBroker::service(uint64_t game) {
    for (;;) {
        // One piece of work at a time, oldest cable first: a cable that was pulled
        // is out on both sides before the next one of the same game goes in.
        LinePtr work;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            for (const LinePtr& l : m_lines) {
                if (!l->cable.joins(game)) continue;
                const bool older_cable = std::any_of(m_lines.begin(), m_lines.end(), [&](const LinePtr& o) {
                    return o != l && o->cable.id < l->cable.id && (o->cable.joins(l->cable.a) || o->cable.joins(l->cable.b));
                });
                const bool plug = l->wanted && !l->cable.plugged && !older_cable && m_ports.count(l->cable.a) &&
                                  m_ports.count(l->cable.b);
                if (!l->wanted || plug) {
                    work = l;
                    break;
                }
            }
        }
        if (!work) return;
        std::unique_lock<std::mutex> io(work->io, std::try_to_lock);
        if (!io.owns_lock()) return; // the other game's worker is at it, or a packet is on its way; next round
        bool wanted;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            wanted = work->wanted;
        }
        if (!wanted) take_out(work);
        else if (!work->attached) plug_in(work);
    }
}

// Caller holds line->io.
void LinkBroker::plug_in(const LinePtr& line) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto a = m_ports.find(line->cable.a), b = m_ports.find(line->cable.b);
        if (a == m_ports.end() || b == m_ports.end() || !line->wanted) return;
        line->port_a = a->second;
        line->port_b = b->second;
    }
    // Both games are attached before any packet is forwarded: packet() needs line->io too.
    const bool ok_a = line->port_a->attach(0);
    const bool ok_b = ok_a && line->port_b->attach(1);
    line->attached = true;
    if (!ok_a || !ok_b) {
        PV_LOG("link cable %llu: a game cannot be reached, cable taken out", (unsigned long long)line->cable.id);
        take_out(line);
        return;
    }
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        line->cable.plugged = true;
    }
    PV_LOG("link cable %llu plugged in", (unsigned long long)line->cable.id);
}

// Caller holds line->io.
void LinkBroker::take_out(const LinePtr& line) {
    if (line->attached) {
        line->attached = false;
        const bool ok_a = line->port_a->detach();
        const bool ok_b = line->port_b->detach();
        PV_LOG("link cable %llu taken out%s", (unsigned long long)line->cable.id,
               ok_a && ok_b ? "" : " (one game is gone)");
    }
    line->port_a.reset();
    line->port_b.reset();
    forget(line);
}

void LinkBroker::forget(const LinePtr& line) {
    std::lock_guard<std::mutex> lock(m_mutex);
    line->wanted = false;
    std::erase(m_lines, line);
}

void LinkBroker::gone(uint64_t game) {
    std::vector<LinePtr> lines;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_gone.insert(game);
        m_ports.erase(game); // no cable plugs into it any more
        for (const LinePtr& l : m_lines) {
            if (!l->cable.joins(game)) continue;
            l->wanted = false;
            lines.push_back(l);
        }
    }
    for (const LinePtr& l : lines) {
        std::lock_guard<std::mutex> io(l->io);
        take_out(l);
    }
}

void LinkBroker::packet(uint64_t game, const LinkPacket& packet) {
    LinePtr line;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        // At most one cable of a game is attached, and it is the oldest one.
        for (const LinePtr& l : m_lines) {
            if (l->cable.joins(game)) {
                line = l;
                break;
            }
        }
    }
    if (!line) return; // sent before the game knew that its cable is out
    std::lock_guard<std::mutex> io(line->io);
    if (!line->attached) return;
    const bool from_a = line->cable.a == game;
    const std::shared_ptr<LinkPort>& to = from_a ? line->port_b : line->port_a;
    if (to->send(packet)) {
        if (m_observer) m_observer(game, line->cable.other(game), packet);
        return;
    }
    PV_LOG("link cable %llu: a packet could not be delivered", (unsigned long long)line->cable.id);
    take_out(line);
}

// ---------------------------------------------------------------------------

bool has_link_cable(const std::string& id) { return id == "pokered" || id == "pokeblue" || id == "pokeyellow"; }

const Cable* cable_of(const std::vector<Cable>& cables, uint64_t game) {
    for (const Cable& c : cables)
        if (c.joins(game)) return &c;
    return nullptr;
}

bool linkable(const LinkGame& g) { return g.runtime ? runtime_link_game(g.id) : has_link_cable(g.id); }

LinkRefusal start_connected_refusal(const std::string& new_id, const LinkGame* focused,
                                    const std::vector<Cable>& cables, bool at_cap, bool new_runtime) {
    if (!(new_runtime ? runtime_link_game(new_id) : has_link_cable(new_id))) return LinkRefusal::NotLinkable;
    if (at_cap) return LinkRefusal::Cap;
    if (!focused || !focused->live || !linkable(*focused) || focused->runtime != new_runtime)
        return LinkRefusal::FocusNotLinkable;
    if (cable_of(cables, focused->game)) return LinkRefusal::FocusHasCable;
    return LinkRefusal::None;
}

std::vector<uint64_t> link_partners(const std::vector<LinkGame>& games, const std::vector<Cable>& cables,
                                    uint64_t game) {
    const auto self = std::find_if(games.begin(), games.end(), [&](const LinkGame& g) { return g.game == game; });
    std::vector<uint64_t> out;
    if (self == games.end() || !self->live || !linkable(*self) || cable_of(cables, game)) return out;
    for (const LinkGame& g : games)
        if (g.game != game && g.live && g.runtime == self->runtime && linkable(g) && !cable_of(cables, g.game))
            out.push_back(g.game);
    return out;
}

} // namespace pv::app
