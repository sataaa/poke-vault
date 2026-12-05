// One game process (spoke) and its IPC objects: the named pipe, the shared
// frame buffer and its event, the job object. Only this layer speaks the
// wire protocol; callers see plain C++ types.
//
// Threads: a reader thread drains the pipe (heartbeats, errors, acks), and a
// frame thread copies every published frame. Every blocking call here has a
// timeout and can be cancelled, so none of it may run on the UI frame loop.
#pragma once

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "GameEnvironment.hpp"
#include "PadBits.hpp"

namespace pv::platform {

struct SpokeLaunch {
    std::string instance_id; // "<gameId>-<n>"
    std::string game_id;
    std::filesystem::path exe, install_dir, rom, save;
    GameVariables environment; // added to the host's own
};

enum class SpokeResult {
    Ok,
    Failed,          // see the error text
    Cancelled,       // the cancel event fired
    Timeout,
    ExitedEarly,     // the process ended before connecting
    VersionMismatch,
};

struct GameError {
    uint32_t code = 0;
    bool fatal = false;
    bool rom_problem = false; // the game rejected its ROM (missing, wrong size or wrong hash)
    std::string text;
};

// A copy of one frame, already converted to RGBA.
struct FrameCopy {
    uint32_t width = 0, height = 0;
    uint64_t sequence = 0;
    std::vector<uint8_t> rgba;
};

class SpokeProcess {
public:
    explicit SpokeProcess(SpokeLaunch launch);
    ~SpokeProcess();
    SpokeProcess(const SpokeProcess&) = delete;
    SpokeProcess& operator=(const SpokeProcess&) = delete;

    const SpokeLaunch& launch() const { return m_launch; }

    // Creates the pipe, frame mapping and frame event. Must precede spawn().
    bool create_ipc(std::string* err);
    // Starts the game suspended inside a kill-on-close job, CWD = install dir.
    bool spawn(std::string* err);
    // Waits for the game to connect to the pipe.
    SpokeResult connect(DWORD timeout_ms, HANDLE cancel, std::string* err);
    // Reads the game's HELLO, checks it and answers with ours.
    SpokeResult handshake(DWORD timeout_ms, HANDLE cancel, std::string* err);
    // Called on the reader thread for each link packet the game sends. Set it
    // before start_threads().
    using LinkCallback = std::function<void(const std::array<uint8_t, 8>&)>;
    void on_link_packet(LinkCallback callback) { m_link_callback = std::move(callback); }
    // Starts the pipe reader and the frame copier.
    void start_threads();

    bool send_pad(int port, const pad::Port& state);
    // Whether the game runs the motor of the controller in `port`.
    bool rumble(int port) const { return port >= 0 && port < pad::kPorts && m_rumble[port].load(); }
    bool send_volume(int percent, bool muted);
    // The link cable: plugged in (role 0 = A, 1 = B), pulled, one packet from the other game.
    bool send_link_attach(int role);
    bool send_link_detach();
    bool send_link_packet(const std::array<uint8_t, 8>& packet);
    // Reads game memory (checks only): `cart_ram` false = WRAM/HRAM address, true = save RAM offset.
    bool read_ram(bool cart_ram, uint32_t address, uint32_t length, DWORD timeout_ms, std::vector<uint8_t>* out);
    // Sends SAVE_FLUSH and waits for its ack. Returns Ok and sets *status.
    SpokeResult save_flush(uint32_t request_id, DWORD timeout_ms, HANDLE cancel, uint32_t* status);
    bool send_exit();
    // Waits for the process to end. True if it did, with its exit code.
    bool wait_exit(DWORD timeout_ms, DWORD* code);
    void kill();

    bool process_exited() const;
    DWORD exit_code() const;
    bool pipe_closed() const { return m_closed.load(); }
    DWORD pid() const { return m_pi.dwProcessId; }
    // Milliseconds since the last heartbeat (or since the handshake).
    double ms_since_heartbeat() const;
    uint64_t heartbeats() const { return m_heartbeats.load(); }
    // The first fatal error the game reported, if any.
    bool fatal_error(GameError* out) const;
    // The last error of any kind the game reported, if any.
    bool last_error(GameError* out) const;

    // Swaps in the newest frame if it is newer than `after_sequence`.
    bool take_frame(FrameCopy& out, uint64_t after_sequence);
    uint64_t latest_sequence() const { return m_latest_seq.load(); }

    // Logs the hash of the host's own copy of frame `sequence` (verification aid).
    void watch_frame_hash(uint64_t sequence) { m_hash_watch = sequence; }

    // Stops the threads and closes every handle; kills the game if alive.
    void close();

private:
    bool read_all(uint8_t* d, size_t n, DWORD timeout_ms, HANDLE cancel, bool* cancelled);
    bool read_msg(uint16_t* type, uint16_t* flags, std::vector<uint8_t>* payload, DWORD timeout_ms, HANDLE cancel,
                  bool* cancelled);
    bool send(uint16_t type, const void* payload, size_t len, uint16_t flags = 0);
    void reader_main();
    void frame_main();
    const char* id() const { return m_launch.instance_id.c_str(); }

    SpokeLaunch m_launch;
    HANDLE m_pipe = INVALID_HANDLE_VALUE, m_mapping = NULL, m_frame_event = NULL;
    HANDLE m_read_event = NULL, m_write_event = NULL, m_stop_event = NULL, m_job = NULL;
    void* m_view = nullptr;
    PROCESS_INFORMATION m_pi = {};
    std::thread m_reader, m_framer;
    std::mutex m_write_mutex;
    std::atomic<bool> m_closed{false};
    std::atomic<uint64_t> m_heartbeats{0};
    std::atomic<int64_t> m_last_beat_ms{0};
    std::array<std::atomic<bool>, pad::kPorts> m_rumble{};

    mutable std::mutex m_state_mutex;
    std::condition_variable m_ack_cv;
    std::map<uint32_t, uint32_t> m_flush_acks;
    std::map<uint32_t, std::optional<std::vector<uint8_t>>> m_ram_data; // open request -> its answer (empty bytes: refused)
    uint32_t m_next_ram_request = 1;
    LinkCallback m_link_callback;
    bool m_has_fatal = false, m_has_error = false;
    GameError m_fatal, m_last;

    std::mutex m_frame_mutex;
    FrameCopy m_front;
    std::atomic<uint64_t> m_latest_seq{0};
    std::atomic<uint64_t> m_hash_watch{0};
};

} // namespace pv::platform
