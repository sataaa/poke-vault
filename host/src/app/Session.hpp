// One running game, from boot to power off. All process and pipe work runs
// on the session's own worker thread; the UI only flips flags and reads
// state, so it never waits on a game.
#pragma once

#include <array>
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
#include "RetroArchConfig.hpp"
#include "SaveLibrary.hpp"
#include "SessionPolicy.hpp"
#include "SessionSaves.hpp"

namespace pv::platform {
class LinkRelay;
}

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
    int paks = 0;                   // how many cartridges its Transfer Pak had
    bool rom_problem = false;       // the ROM was missing or the game rejected it
    std::string commit_error;       // set when storing the saves failed
    std::string failed_save;        // the save that was in the way of storing or starting
    std::vector<std::string> not_restored; // saves that kept new bytes although storing failed
    bool committed = false;         // the canonical saves were updated
    std::vector<SetAside> set_aside; // the working copies that were set aside
    std::string quarantine_error;   // why one could not be set aside
    std::string backup_error;       // the backup before the session failed (the session went on)
    fs::path game_log;              // the game's log file, if it started
};

struct Frame {
    uint32_t width = 0, height = 0;
    uint64_t sequence = 0;
    std::vector<uint8_t> rgba;
};

// How a game runs in the game runtime: the installed RetroArch, its core and the window.
struct RuntimeGame {
    fs::path install;  // the game runtime folder (read only)
    fs::path exe;      // retroarch.exe
    fs::path core;     // the core's DLL
    int controller_index = -1; // an exclusive XInput slot, or no controller
    bool force_mute = false;    // for unattended runs
    bool test_channel = false;  // muted checks only: memory reads and a network pad on the command channel
    void* owner = nullptr; // the host window (HWND)
    int width = 480, height = 432; // the drawn screen's size when it starts (physical pixels)
    std::array<int, 8> keys{};     // the player's keys for A, B, Select, Start, Right, Left, Up, Down
    // The RetroAchievements account: achievements on. Never together with force_mute or the test
    // channel (an inert account aside, which keeps achievements off); with it the game gets no
    // input, memory write or state from the app.
    std::optional<SessionAccount> account;
    // Still signed in? Looked at again just before the config is written and before the start.
    std::shared_ptr<const std::atomic<bool>> account_live;
};

// What a session with the account has to tell the player.
enum class AchievementsNote {
    None,
    OffForSetting, // a setting would break hardcore: this game started without achievements
    SignedOut,     // signed out while it started: it started without achievements
    Refused,       // RetroArch's log says the service refused the token: sign in again
    Ended,         // the account could not be taken out of its config: the game was turned off
};

// A Game Boy cartridge in the Transfer Pak of one controller.
struct PakCart {
    int port = 1; // 1-4
    std::string save_id, game_id;
    fs::path rom; // the installed ROM of that game (its recompiled build's copy)
    RomSource source; // the game's ROM in the ROMs folder (the game runtime)
};

struct SessionSettings {
    InstalledGame game;
    std::string save_id;
    std::vector<PakCart> paks; // their saves are stored together with save_id, all or none
    int volume = 80;
    bool muted = false;
    uint64_t log_frame_hash_at = 0; // verification aid: log the hash of this frame, 0 = off
    LinkBroker* links = nullptr;    // link cables; must outlive the session
    uint64_t link_id = 0;           // this game's number there (and in `relay`)
    platform::LinkRelay* relay = nullptr; // game runtime: the link cable relay; must outlive the session
    std::optional<RuntimeGame> runtime; // set: the game runs in the game runtime, not on its build
};

class Session {
public:
    // Timings (milliseconds).
    static constexpr int kBootTimeoutMs = 15000;
    static constexpr int kHeartbeatSilenceMs = 10000;
    // A memory read the app asks for waits this long at most (a reply takes about 7 ms), so the
    // heartbeat (every 500 ms, a crash after 10 s of silence) is never held up for long.
    static constexpr int kReadTimeoutMs = 150;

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
    // A game in the game runtime: where its window goes (the drawn screen in the host window's
    // client area, physical pixels, for that client size) and whether it may be seen now.
    void place_window(int x, int y, int width, int height, int layout_width, int layout_height, bool visible);
    bool on_runtime() const { return m_settings.runtime.has_value(); }
    bool window_shown() const;
    void* game_window() const;

    SessionPhase phase() const { return m_phase.load(); }
    AchievementsNote achievements_note() const { return m_ra_note.load(); }
    bool turn_off_requested() const { return m_turn_off.load(); }
    bool finished() const { return m_phase.load() == SessionPhase::Ended; }
    double seconds_since_start() const;
    bool has_frame() const { return m_has_frame.load(); }
    bool take_frame(Frame& out, uint64_t after_sequence);
    std::optional<SessionOutcome> outcome() const;
    const std::string& game_id() const { return m_settings.game.game.id; }
    const std::string& save_id() const { return m_settings.save_id; }
    const std::vector<PakCart>& paks() const { return m_settings.paks; }
    std::string instance_id() const;
    // Reads game memory while the game runs, even when linked. For the checks in
    // tools/link-check; the app never calls it. Waits for the game.
    bool read_ram(bool cart_ram, uint32_t address, uint32_t length, std::vector<uint8_t>* out);

    // A game in the game runtime, running: its worker reads this span of memory soon, once,
    // beside the heartbeat, so the UI never waits on the game. No read once a turn off is asked. Only a memory read goes out,
    // which achievements allow. A newer request replaces one not yet read. Without a command
    // interface nothing is read.
    void request_read(uint32_t address, uint32_t length);
    struct MemoryRead {
        uint64_t sequence = 0; // counts answered requests; 0: none yet
        uint32_t address = 0;
        std::vector<uint8_t> bytes; // empty when the game did not answer
    };
    uint64_t read_sequence() const { return m_read_sequence.load(); }
    MemoryRead last_read() const;

    // How long shutdown() should wait at most for this game to save and exit.
    int closing_budget_ms() const;
    // Turns the game off and waits for the worker, at most `budget_ms`.
    // Used when the app closes. Returns true if the worker finished.
    bool shutdown(int budget_ms);

private:
    struct Impl;
    void worker();
    void runtime_worker();

    SaveLibrary& m_library;
    SessionSettings m_settings;
    std::unique_ptr<Impl> m_impl;
    std::thread m_thread;
    std::atomic<SessionPhase> m_phase{SessionPhase::Booting};
    std::atomic<bool> m_turn_off{false}, m_closing{false}, m_kill{false}, m_has_frame{false};
    std::atomic<int> m_volume{80};
    std::atomic<bool> m_muted{false};
    std::atomic<AchievementsNote> m_ra_note{AchievementsNote::None};
    std::atomic<int64_t> m_start_ms{0};
    mutable std::mutex m_read_mutex; // guards m_read_wanted, m_last_read
    std::optional<std::pair<uint32_t, uint32_t>> m_read_wanted;
    MemoryRead m_last_read;
    std::atomic<uint64_t> m_read_sequence{0};
    mutable std::mutex m_mutex; // guards m_outcome, m_instance_id, m_ports
    platform::pad::Ports m_ports = platform::pad::initial_ports();
    std::optional<SessionOutcome> m_outcome;
    std::string m_instance_id;
};

} // namespace pv::app
