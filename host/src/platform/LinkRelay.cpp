#include "LinkRelay.hpp"

#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstdio>

#include "Log.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace pv::platform {

namespace {

#ifdef _WIN32
using Socket = SOCKET;
constexpr Socket kNone = INVALID_SOCKET;
// Abortive: what the game has not read yet goes with the connection (a graceful close would leave
// it readable), so nothing sent before an unplug or a reset reaches the game later.
void close_socket(Socket s) {
    linger l{1, 0};
    setsockopt(s, SOL_SOCKET, SO_LINGER, (const char*)&l, sizeof l);
    closesocket(s);
}
void non_blocking(Socket s, bool on) {
    u_long v = on ? 1 : 0;
    ioctlsocket(s, FIONBIO, &v);
}
int send_flags() { return 0; }
bool would_block() { return WSAGetLastError() == WSAEWOULDBLOCK; }
#else
using Socket = int;
constexpr Socket kNone = -1;
void close_socket(Socket s) {
    linger l{1, 0};
    setsockopt(s, SOL_SOCKET, SO_LINGER, &l, sizeof l);
    ::close(s);
}
void non_blocking(Socket s, bool on) {
    const int f = fcntl(s, F_GETFL, 0);
    fcntl(s, F_SETFL, on ? (f | O_NONBLOCK) : (f & ~O_NONBLOCK));
}
int send_flags() { return MSG_NOSIGNAL; }
bool would_block() { return errno == EAGAIN || errno == EWOULDBLOCK; }
#endif

// Bound to 127.0.0.1 only, never shared with another program.
Socket listen_on(uint16_t port) {
    Socket s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == kNone) return kNone;
#ifdef _WIN32
    BOOL one = TRUE;
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char*)&one, sizeof one);
#endif
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, (const sockaddr*)&a, sizeof a) != 0 || listen(s, 4) != 0) {
        close_socket(s);
        return kNone;
    }
    non_blocking(s, true);
    return s;
}

} // namespace

struct LinkRelay::Impl {
    struct Port {
        Socket listener = kNone;
        uint16_t port = 0;
    };
    std::map<uint64_t, Port> ports;      // game -> its port
    std::map<uint64_t, Socket> conns;    // connection id -> socket
    std::map<uint64_t, uint64_t> owner;  // connection id -> game
    uint64_t next_conn = 1;
    unsigned next_port = 0;              // where the next search starts
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
#ifdef _WIN32
    bool wsa = false;
#endif

    void close_conn(uint64_t id) {
        if (auto it = conns.find(id); it != conns.end()) {
            close_socket(it->second);
            conns.erase(it);
        }
        owner.erase(id);
    }
};

LinkRelay::LinkRelay() : m_impl(std::make_unique<Impl>()) {
#ifdef _WIN32
    WSADATA data;
    m_impl->wsa = WSAStartup(MAKEWORD(2, 2), &data) == 0;
#endif
    m_log = [](const std::string& line) { PV_LOG("%s", line.c_str()); };
}

LinkRelay::~LinkRelay() {
    m_stop = true;
    if (m_thread.joinable()) m_thread.join();
    {
        std::vector<std::string> lines;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            for (const std::string& line : m_rules.take_trace()) m_trace_queue.push_back(line);
            lines.swap(m_trace_queue);
        }
        deliver_trace(lines);
    }
    for (auto& [id, s] : m_impl->conns) close_socket(s);
    for (auto& [game, p] : m_impl->ports) close_socket(p.listener);
#ifdef _WIN32
    if (m_impl->wsa) WSACleanup();
#endif
}

void LinkRelay::set_log(std::function<void(const std::string&)> log) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_log = std::move(log);
}

void LinkRelay::set_trace(std::function<void(const std::string&)> trace) {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::lock_guard<std::mutex> writer(m_trace_mutex);
    m_tracing = (bool)trace;
    m_trace = std::move(trace);
    m_rules.trace = m_tracing;
    if (!m_tracing) m_trace_queue.clear();
}

void LinkRelay::deliver_trace(std::vector<std::string>& lines) {
    if (lines.empty()) return;
    std::lock_guard<std::mutex> writer(m_trace_mutex);
    if (m_trace)
        for (const std::string& line : lines) m_trace(line);
    lines.clear();
}

void LinkRelay::set_withhold(bool on) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_rules.withhold = on;
}

void LinkRelay::set_time_scale(double scale) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_rules.time_scale = scale > 0 ? scale : 1.0;
}

void LinkRelay::say(const std::string& line, double t) {
    m_log(line);
    trace_line(t, "log      %s", line.c_str());
}

void LinkRelay::flush_rules_log(double t) {
    for (const std::string& line : m_rules.take_log()) say(line, t);
}

double LinkRelay::now() const {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - m_impl->start).count();
}

uint16_t LinkRelay::open_port(uint64_t game) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_impl->ports.count(game)) return m_impl->ports[game].port;
    const unsigned count = kLastPort - kFirstPort + 1;
    for (unsigned i = 0; i < count; i++) {
        const uint16_t port = (uint16_t)(kFirstPort + (m_impl->next_port + i) % count);
        const Socket s = listen_on(port);
        if (s == kNone) continue;
        m_impl->next_port = (m_impl->next_port + i + 1) % count;
        m_impl->ports[game] = {s, port};
        m_rules.add_game(game);
        flush_rules_log();
        say("link port of game " + std::to_string(game) + ": 127.0.0.1:" + std::to_string(port));
        if (!m_thread.joinable()) m_thread = std::thread([this] { run(); });
        return port;
    }
    say("link port of game " + std::to_string(game) + ": every port from 56400 to 56420 is taken");
    return 0;
}

void LinkRelay::close_port(uint64_t game) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_rules.remove_game(game);
    for (uint64_t id : m_rules.take_closes()) m_impl->close_conn(id);
    for (auto it = m_impl->owner.begin(); it != m_impl->owner.end();) {
        if (it->second != game) {
            ++it;
            continue;
        }
        const uint64_t id = it->first;
        ++it;
        m_impl->close_conn(id);
    }
    if (auto it = m_impl->ports.find(game); it != m_impl->ports.end()) {
        close_socket(it->second.listener);
        m_impl->ports.erase(it);
        say("link port of game " + std::to_string(game) + ": closed");
    }
    flush_rules_log();
}

bool LinkRelay::has_port(uint64_t game) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_impl->ports.count(game) != 0;
}

bool LinkRelay::add_device(uint64_t id, std::shared_ptr<app::events::CableDevice> device) {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_rules.add_device(id, std::move(device));
}

void LinkRelay::remove_device(uint64_t id) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_rules.remove_game(id);
    for (uint64_t c : m_rules.take_closes()) m_impl->close_conn(c);
    flush_rules_log();
}

uint64_t LinkRelay::connect(uint64_t a, uint64_t b) {
    std::lock_guard<std::mutex> lock(m_mutex);
    const uint64_t id = m_rules.connect(a, b);
    for (uint64_t c : m_rules.take_closes()) m_impl->close_conn(c);
    flush_rules_log();
    return id;
}

void LinkRelay::unplug(uint64_t cable) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_rules.unplug(cable);
    for (uint64_t c : m_rules.take_closes()) m_impl->close_conn(c);
    flush_rules_log();
}

void LinkRelay::unplug_game(uint64_t game) {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (const app::Cable& c : m_rules.cables(now()))
        if (c.joins(game)) m_rules.unplug(c.id);
    for (uint64_t c : m_rules.take_closes()) m_impl->close_conn(c);
    flush_rules_log();
}

std::vector<app::Cable> LinkRelay::cables() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_rules.cables(now());
}

bool LinkRelay::counters(uint64_t cable, app::CableCounters* out) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_rules.counters(cable, out);
}

void LinkRelay::run() {
    std::vector<app::RelayWrite> out;
    std::vector<std::string> lines; // trace lines taken under the lock, written after it
    double last_idle = 0;
    while (!m_stop) {
        deliver_trace(lines);
        fd_set reads;
        FD_ZERO(&reads);
        int top = 0, n = 0;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            for (auto& [game, p] : m_impl->ports) {
                FD_SET(p.listener, &reads);
                top = std::max(top, (int)p.listener);
                n++;
            }
            for (auto& [id, s] : m_impl->conns) {
                FD_SET(s, &reads);
                top = std::max(top, (int)s);
                n++;
            }
        }
        if (n == 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            continue;
        }
        // Bytes wake it at once; the timeout only paces the 250 ms stand-ins.
        timeval tv{0, 10000};
        const int ready = select(top + 1, &reads, nullptr, nullptr, &tv);
        std::unique_lock<std::mutex> lock(m_mutex);
        const double t = now();
        out.clear();
        if (ready > 0) {
            for (auto& [game, p] : m_impl->ports) {
                if (!FD_ISSET(p.listener, &reads)) continue;
                const Socket s = accept(p.listener, nullptr, nullptr);
                if (s == kNone) continue;
                // Never blocking: a stalled game must not hold the relay (and the UI that asks it).
                non_blocking(s, true);
                int one = 1;
                setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, sizeof one);
                const uint64_t id = m_impl->next_conn++;
                m_impl->conns[id] = s;
                m_impl->owner[id] = game;
                trace_line(t, "g%llu accept   connection %llu on port %u", (unsigned long long)game, (unsigned long long)id,
                           (unsigned)p.port);
                if (!m_rules.connected(game, id)) m_impl->close_conn(id);
            }
            std::vector<std::pair<uint64_t, Socket>> readable;
            for (auto& [id, s] : m_impl->conns)
                if (FD_ISSET(s, &reads)) readable.emplace_back(id, s);
            for (auto& [id, s] : readable) {
                if (!m_impl->conns.count(id)) continue;
                char buffer[4096];
                const int r = (int)recv(s, buffer, sizeof buffer, 0);
                if (r < 0 && would_block()) continue; // nothing to read after all
                if (m_tracing) {
                    const auto o = m_impl->owner.find(id);
                    trace_line(t, "g%llu read     %d bytes (connection %llu)", o == m_impl->owner.end() ? 0ull : (unsigned long long)o->second,
                               r, (unsigned long long)id);
                }
                if (r <= 0) {
                    m_rules.disconnected(id);
                    m_impl->close_conn(id);
                    continue;
                }
                m_rules.received(id, (const uint8_t*)buffer, (size_t)r, t, &out);
            }
        }
        m_rules.tick(t, &out);
        for (const app::RelayWrite& w : out) {
            const auto it = m_impl->conns.find(w.conn);
            if (it == m_impl->conns.end()) continue;
            const char frame[2] = {(char)w.data, (char)w.flag};
            // A game that does not read (would block) or takes only part of a frame is dropped:
            // it reconnects at its next retry.
            if (send(it->second, frame, 2, send_flags()) != 2) {
                trace_line(t, "c%llu send failed: the game does not read; dropped", (unsigned long long)w.conn);
                m_rules.disconnected(w.conn);
                m_impl->close_conn(w.conn);
            }
        }
        for (uint64_t c : m_rules.take_closes()) m_impl->close_conn(c);
        flush_rules_log(t);
        if (m_tracing) {
            for (const std::string& line : m_rules.take_trace()) m_trace_queue.push_back(line);
            // An empty line now and then: the writer may flush what it holds while the cable is quiet.
            if (t - last_idle >= 0.25) {
                last_idle = t;
                m_trace_queue.push_back(std::string());
            }
            lines.swap(m_trace_queue);
        }
        lock.unlock();
    }
    deliver_trace(lines);
}

// The rules' lines so far first, so the trace stays in order. Inside the relay's loop every line
// carries the loop's time, which the rules' own lines carry too: the times never go back.
void LinkRelay::trace_line(double t, const char* format, ...) {
    if (!m_tracing) return;
    for (const std::string& line : m_rules.take_trace()) m_trace_queue.push_back(line);
    char buffer[600];
    int n = std::snprintf(buffer, sizeof buffer, "%10.4f ", t >= 0 ? t : now());
    va_list args;
    va_start(args, format);
    if (n > 0) std::vsnprintf(buffer + n, sizeof buffer - n, format, args);
    va_end(args);
    m_trace_queue.push_back(buffer);
}

} // namespace pv::platform
