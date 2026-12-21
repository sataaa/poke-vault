// One of Nintendo's event cartridges (the player's own dump), run beside a Game Boy Advance game that
// receives its gift by MYSTERY GIFT over the Wireless Adapter. The cartridge runs unchanged on the
// official link core, unseen and without sound: it hosts the link on a port of this PC and sends by
// itself, no button is ever pressed on it. It runs only under a verified block rule, as any link
// host. All its work is on its own thread.
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

#include "Catalogue.hpp"
#include "Gen3Link.hpp"

namespace pv::app {

struct DistributionCartSettings {
    RomSource source;           // the dump in the ROMs folder, its SHA-1 checked again before the start
    std::filesystem::path install, exe, core; // the game runtime and its link core
    std::filesystem::path dir;  // its session folder: made afresh, removed at the end
    void* owner = nullptr;      // the host window (HWND)
};

class DistributionCart {
public:
    explicit DistributionCart(DistributionCartSettings settings); // starts at once
    ~DistributionCart(); // ends the cartridge and joins its thread
    DistributionCart(const DistributionCart&) = delete;
    DistributionCart& operator=(const DistributionCart&) = delete;

    void stop(); // ends it soon, without waiting
    bool running() const { return m_running.load(); } // its window is up
    bool ended() const { return m_ended.load(); }     // stopped, or it could not start
    NetplayState state() const { return m_state.load(); }
    uint16_t port() const { return m_port.load(); } // 0 until it runs
    // The game may connect now.
    bool ready() const { return running() && !ended() && port() != 0 && host_listening(state()); }

private:
    void run();
    std::string play(); // why it ended ("" when it was stopped)

    const DistributionCartSettings m_settings;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    std::atomic<bool> m_stop{false}, m_running{false}, m_ended{false};
    std::atomic<NetplayState> m_state{NetplayState::Waiting};
    std::atomic<uint16_t> m_port{0};
    std::thread m_thread; // the last member: it uses the others
};

} // namespace pv::app
