// Keep a port number reserved inside the host while a game or cable owns it.
// The OS probe alone cannot cover the gap between writing a config and the
// game's own bind. A failed launch retries with another reservation.
#pragma once

#include <cstdint>
#include <mutex>
#include <set>

namespace pv::app {

class LoopbackPort {
public:
    LoopbackPort() = default;
    LoopbackPort(const LoopbackPort&) = delete;
    LoopbackPort& operator=(const LoopbackPort&) = delete;
    ~LoopbackPort() {
        std::lock_guard lock(s_mutex);
        s_used.erase(m_port);
    }

    uint16_t get() const { return m_port; }

    // free_port returns a port assigned by the OS, or 0 on failure.
    template<class Probe>
    bool claim(Probe free_port) {
        if (m_port) return false;
        for (int i = 0; i < 32; ++i) {
            const uint16_t port = free_port();
            if (!port) return false;
            std::lock_guard lock(s_mutex);
            if (s_used.insert(port).second) {
                m_port = port;
                return true;
            }
        }
        return false;
    }

private:
    inline static std::mutex s_mutex;
    inline static std::set<uint16_t> s_used;
    uint16_t m_port = 0;
};

} // namespace pv::app
