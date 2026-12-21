// The link cable relay: one thread in the host with a port per linkable game on 127.0.0.1,
// in the range Gambatte's "Network Client" can be pointed at (56400-56420). The port is
// listened on for the whole session, so the game's connect never meets a closed port (a
// refused connect to 127.0.0.1 blocks for about 2 s on Windows, and Gambatte connects from
// its emulation thread). What goes over a cable is decided by app::CableRelay.
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../app/CableRelay.hpp"

namespace pv::platform {

class LinkRelay {
public:
    static constexpr uint16_t kFirstPort = 56400, kLastPort = 56420;

    LinkRelay();
    ~LinkRelay(); // closes every port and joins the thread
    LinkRelay(const LinkRelay&) = delete;
    LinkRelay& operator=(const LinkRelay&) = delete;

    // A port for the game, held until close_port. 0 when every port of the range is taken.
    uint16_t open_port(uint64_t game);
    // The game has ended: its cable comes out and its port is closed. Safe to call twice.
    void close_port(uint64_t game);
    bool has_port(uint64_t game) const;

    // A device (an event box) under a number no game has, to connect() to a game; until remove_device.
    // Its exchange() runs on the relay's thread.
    bool add_device(uint64_t id, std::shared_ptr<app::events::CableDevice> device);
    void remove_device(uint64_t id);
    uint64_t connect(uint64_t a, uint64_t b);
    void unplug(uint64_t cable);
    // Takes out the game's cable, if any (the game is turning off); its port stays open.
    void unplug_game(uint64_t game);
    std::vector<app::Cable> cables() const;
    bool counters(uint64_t cable, app::CableCounters* out) const;

    // Checks only: off makes the relay stack requests behind a silent game, as an earlier one did.
    void set_withhold(bool on);
    // Checks only: the games run this many times faster than real time (see CableRelay::time_scale).
    void set_time_scale(double scale);

    // Where its lines go (host.log by default). Set before the first port opens.
    void set_log(std::function<void(const std::string&)> log);
    // Checks: every frame and every decision of the relay, one line each, with the relay's clock
    // (seconds since it was made; never going back); its log lines, each read and each failed write
    // go there too. The lines are queued under the relay's lock and handed over by its thread after
    // it let go of the lock, so a slow writer never holds the cables. An empty line, about every
    // 0.25 s, says only that time passed (the writer may flush then).
    void set_trace(std::function<void(const std::string&)> trace);
    // The relay's clock, in seconds since it was made (the time of every trace line).
    double clock() const { return now(); }

private:
    struct Impl;
    void run();
    double now() const;
    // A line for the log, and for the trace when there is one (m_mutex held). `t`: the relay's
    // clock of the loop that says it (-1: now).
    void say(const std::string& line, double t = -1);
    void flush_rules_log(double t = -1);
    // A line of the trace at relay time `t` (-1: now), when there is a trace (m_mutex held).
    void trace_line(double t, const char* format, ...);
    // Hands the queued trace lines to the writer (m_mutex not held).
    void deliver_trace(std::vector<std::string>& lines);

    std::unique_ptr<Impl> m_impl;
    mutable std::mutex m_mutex; // guards m_rules, m_impl's sockets and m_ports, m_tracing, m_trace_queue
    app::CableRelay m_rules;
    std::function<void(const std::string&)> m_log;
    bool m_tracing = false;
    std::vector<std::string> m_trace_queue;
    std::mutex m_trace_mutex; // guards m_trace (the writer runs outside m_mutex)
    std::function<void(const std::string&)> m_trace;
    std::atomic<bool> m_stop{false};
    std::thread m_thread;
};

} // namespace pv::platform
