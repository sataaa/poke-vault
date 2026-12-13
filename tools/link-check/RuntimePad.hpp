// One game in RetroArch seen through the test command channel: memory reads, and the
// buttons sent to its network pad one change per frame. Used by the runtime checks.
#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>

#include "Gen1Player.hpp"
#include "platform/RetroArchCommands.hpp"

namespace linkplay {

class RuntimePad : public Game {
    pv::platform::RetroArchCommands& channel;
    const linkplay::Clock::time_point start = linkplay::Clock::now();
    std::atomic<uint32_t> buttons{0};
    std::jthread sender;

    // The remote consumes one button per frame. Send changes before repeats.
    void send_pad(std::stop_token stop) {
        const int ids[] = {8, 0, 2, 3, 7, 6, 4, 5};
        uint32_t sent = 0;
        unsigned next = 0;
        auto tick = start;
        while (!stop.stop_requested()) {
            const uint32_t wanted = buttons.load(), changed = sent ^ wanted;
            const uint32_t mask = changed ? changed : wanted;
            if (mask) {
                while (!(mask & (1u << next))) next = (next + 1) % 8;
                const uint32_t bit = 1u << next;
                if (channel.button(ids[next], (wanted & bit) != 0)) sent = (sent & ~bit) | (wanted & bit);
                next = (next + 1) % 8;
            }
            tick = std::max(tick + std::chrono::microseconds(16530), linkplay::Clock::now());
            std::this_thread::sleep_until(tick);
        }
    }

public:
    explicit RuntimePad(pv::platform::RetroArchCommands& c) : channel(c), sender([this](std::stop_token s) { send_pad(s); }) {}
    void hold(uint32_t b) override { buttons = b; }
    bool read(uint32_t address, uint32_t length, std::vector<uint8_t>* out) override {
        return channel.read(address, length, out);
    }
    uint64_t frame() override {
        return uint64_t(std::chrono::duration<double>(linkplay::Clock::now() - start).count() * 59.7275);
    }
};

} // namespace linkplay
