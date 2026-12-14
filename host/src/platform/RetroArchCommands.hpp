// Typed requests to a single RetroArch instance. No arbitrary command strings
// cross the public API. Only test runs without achievements get a gamepad.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace pv::platform {

namespace retroarch {

std::string read_request(uint32_t address, uint32_t length);
bool memory_reply(std::string_view text, uint32_t address, uint32_t length, std::vector<uint8_t>* out);
bool status_reply(std::string_view text);

struct Heartbeat {
    int64_t last_answer;
    int64_t next_poll = 0;
    bool due(int64_t now) const { return now >= next_poll; }
    bool record(int64_t now, bool answered, int limit_ms) {
        if (silent(now, limit_ms)) return false;
        if (answered) last_answer = now;
        next_poll = now + 500;
        return true;
    }
    bool silent(int64_t now, int limit_ms) const { return now - last_answer > limit_ms; }
};

} // namespace retroarch

class RetroArchCommands {
public:
    RetroArchCommands();
    ~RetroArchCommands();
    RetroArchCommands(const RetroArchCommands&) = delete;
    RetroArchCommands& operator=(const RetroArchCommands&) = delete;

    bool open(bool test_mode = false, bool achievements = false);
    // Test tools only: talk to a game another program started with these ports (pad_port 0: none).
    bool attach(uint16_t command_port, uint16_t pad_port);
    uint16_t port() const;
    uint16_t pad_port() const;
    // Check after startup, before trusting responses on this port.
    bool owned_by(uint32_t process_id) const;
    bool status(int timeout_ms = 250) const;
    bool request_save_and_status() const; // true when status answered, not a save acknowledgement
    // Each request has its own socket, and the reply must name the same command, address and
    // length, so a late reply can never answer a later request.
    bool read(uint32_t address, uint32_t length, std::vector<uint8_t>* out, int timeout_ms = 500) const;

    // Test tools only. The pad sender may run alongside memory reads.
    bool button(int id, bool down) const;
    bool write(uint32_t address, const std::vector<uint8_t>& bytes) const;
    bool screenshot() const;
    // Checks only: toggles fast-forward (its speed is the config's fastforward_ratio).
    bool fast_forward() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace pv::platform
