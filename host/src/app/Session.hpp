// One running game, from boot to power off. All process and pipe work runs
// on the session's own worker thread; the UI only flips flags and reads
// state, so it never waits on a game.
#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "Catalogue.hpp"
#include "../platform/PadBits.hpp"
#include "LinkBroker.hpp"
#include "SaveLibrary.hpp"
#include "SessionPolicy.hpp"

namespace pv::app {

enum class SessionPhase { Booting, Running, Saving, Ended };

// Why a session ended badly. The UI turns this into words.
enum class SessionProblem {
    None,
    NoConnectionObjects, // technical: OS error
    RomMissing,          // technical: ROM path and OS error
    SaveInUse,           // technical: save id
    SavePrepareFailed,   // technical: error
    SpawnFailed,         // technical: error
    NoConnect,           // technical: error
    HandshakeFailed,     // technical: error
    GameError,           // see game_error / game_error_text
    Exited,              // the process ended unexpectedly; see exit_code
    PipeClosed,
    NoHeartbeat,
    NoPicture,
    ExitFailed,          // turned off, but the game did not exit cleanly
};

struct SessionOutcome {
    SessionEnd end = SessionEnd::None;
    SessionProblem problem = SessionProblem::None;
    std::string technical;          // raw technical text (paths, OS messages), may be empty
    bool has_exit_code = false;
    uint32_t exit_code = 0;
    uint32_t game_error = 0;        // error code the game reported, 0 if none
    std::string game_error_text;    // the game's own text for it
    bool rom_problem = false;       // the ROM was missing or the game rejected it
    std::string commit_error;       // set when storing the save failed
    bool committed = false;         // the canonical save was updated
    fs::path quarantined;           // where the working copy was set aside, if it was
    std::string quarantine_error;   // why it could not be set aside
    std::string backup_error;       // the backup before the session failed (the session went on)
    fs::path game_log;              // the game's log file, if it started
};

struct Frame {
    uint32_t width = 0, height = 0;
    uint64_t sequence = 0;
    std::vector<uint8_t> rgba;
};

struct SessionSettings {
    InstalledGame game;
    std::string save_id;
    int volume = 80;
    bool muted = false;
    uint64_t log_frame_hash_at = 0; // verification aid: log the hash of this frame, 0 = off
    LinkBroker* links = nullptr;    // link cables; must outlive the session
    uint64_t link_id = 0;           // this game's number there
};

class Session {
public:
    // Timings (milliseconds).
    static constexpr int kBootTimeoutMs = 15000;
    static constexpr int kHeartbeatSilenceMs = 10000;

    Session(SaveLibrary& library, SessionSettings settings);
    ~Session(); // kills the game if still running and joins the worker
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    void start();
    // Save, commit, exit. `closing_app` uses shorter timeouts.
    void request_turn_off(bool closing_app = false);
    // Ends the game now, even mid-save. The working copy is set aside.
    void request_kill();
    void set_pad(uint32_t buttons); // a Game Boy's buttons
    void set_ports(const platform::pad::Ports& ports);
    // Whether the game runs the motor of the controller in `port`.
    bool rumble(int port) const;
    void set_volume(int percent, bool muted);

    SessionPhase phase() const { return m_phase.load(); }
    bool turn_off_requested() const { return m_turn_off.load(); }
    bool finished() const { return m_phase.load() == SessionPhase::Ended; }
    double seconds_since_start() const;
    bool has_frame() const { return m_has_frame.load(); }
    bool take_frame(Frame& out, uint64_t after_sequence);
    std::optional<SessionOutcome> outcome() const;
    const std::string& game_id() const { return m_settings.game.game.id; }
    std::string instance_id() const;
    // Reads game memory while the game runs, even when linked. For the checks in
    // tools/link-check; the app never calls it. Waits for the game.
    bool read_ram(bool cart_ram, uint32_t address, uint32_t length, std::vector<uint8_t>* out);

    // Turns the game off and waits for the worker, at most `budget_ms`.
    // Used when the app closes. Returns true if the worker finished.
    bool shutdown(int budget_ms);

private:
    struct Impl;
    void worker();

    SaveLibrary& m_library;
    SessionSettings m_settings;
    std::unique_ptr<Impl> m_impl;
    std::thread m_thread;
    std::atomic<SessionPhase> m_phase{SessionPhase::Booting};
    std::atomic<bool> m_turn_off{false}, m_closing{false}, m_kill{false}, m_has_frame{false};
    std::atomic<int> m_volume{80};
    std::atomic<bool> m_muted{false};
    std::atomic<int64_t> m_start_ms{0};
    mutable std::mutex m_mutex; // guards m_outcome, m_instance_id, m_ports
    platform::pad::Ports m_ports = platform::pad::initial_ports();
    std::optional<SessionOutcome> m_outcome;
    std::string m_instance_id;
};

} // namespace pv::app
