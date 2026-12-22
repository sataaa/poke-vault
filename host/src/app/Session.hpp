// One running game in the game runtime, from boot to power off. All process and command work
// runs on the session's own worker thread; the UI only flips flags and reads state, so it never
// waits on a game.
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

#include "PlayCharms.hpp"
#include "AchievementProgress.hpp"
#include "Catalogue.hpp"
#include "Gen3Link.hpp"
#include "LaunchPlan.hpp"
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
    Exited,              // the process ended unexpectedly; see exit_code
    NoHeartbeat,
    NoPicture,
    ExitFailed,          // turned off, but the game did not exit cleanly
    NoBios,              // a Game Boy Advance in port 2 without the player's BIOS; technical: why
    SaveNotRecorded,     // library.json could not be written, so the save was not locked; technical: error
    SaveWaiting,         // an earlier session left the save half stored; the next app start finishes it. technical: save id
};

struct SessionOutcome {
    SessionEnd end = SessionEnd::None;
    SessionProblem problem = SessionProblem::None;
    std::string technical;          // raw technical text (paths, OS messages), may be empty
    bool has_exit_code = false;
    uint32_t exit_code = 0;
    int paks = 0;                   // how many cartridges its Transfer Pak had
    bool rom_problem = false;       // the ROM was missing or could not be read
    std::string commit_error;       // set when storing the saves failed
    std::string failed_save;        // the save that was in the way of storing or starting
    std::vector<std::string> not_restored; // saves that kept new bytes although storing failed
    bool store_waiting = false;     // half stored: the saves finish storing at the next start of the app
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
    // A GameCube game: Dolphin.exe in the runtime (`exe` and `core` are not used), and where its TV
    // picture and its Game Boy Advance screen are on the screen when it starts (its windows open there).
    fs::path dolphin;
    int tv_x = 0, tv_y = 0;
    int gba_x = 0, gba_y = 0, gba_width = 0, gba_height = 0;
};

// What a session with the account has to tell the player.
enum class AchievementsNote {
    None,
    OffForSetting, // a setting would break hardcore: this game started without achievements
    SignedOut,     // signed out while it started: it started without achievements
    Refused,       // RetroArch's log says the service refused the token: sign in again
    Ended,         // the account could not be taken out of its config: the game was turned off
    OffForDisc,    // a GameCube disc RetroAchievements does not accept: it plays without achievements
    OffNoHash,     // a GameCube disc whose hash could not be computed: it plays without achievements
};

// A Game Boy cartridge in the Transfer Pak of one controller.
struct PakCart {
    int port = 1; // 1-4
    std::string save_id, game_id;
    RomSource source; // the game's ROM in the ROMs folder
};

struct SessionSettings {
    InstalledGame game; // game.core: the core it starts on (its launch plan's)
    std::string save_id;
    std::vector<PakCart> paks; // their saves are stored together with save_id, all or none
    // A GameCube game: paks holds at most the cartridge in its Game Boy Advance (port 2), and this
    // is the player's Game Boy Advance BIOS (checked by its SHA-1, copied into the session).
    RomSource gba_bios;
    // A Nintendo DS game: the player's own BIOS and firmware from the ROMs folder, copied into the
    // session's system folder (checked by their hashes); without all three, the built-in ones.
    DsSystemFiles ds_files;
    int volume = 80;
    bool muted = false;
    // Fast-forward's speed from Settings (2..8; 1: none), written into the game's config at its
    // start. A change in Settings reaches the next start only.
    int fast_ratio = 1;
    uint64_t link_id = 0;           // this game's number in `relay`
    platform::LinkRelay* relay = nullptr; // the link cable relay; must outlive the session
    std::optional<RuntimeGame> runtime; // the game runtime: a session without it does not start
    // Red or Blue on mGBA as a Super Game Boy: no link port (mGBA has no cable); a cable plugged
    // in starts it again on Gambatte.
    bool super_game_boy = false;
    bool sgb_border = true; // as a Super Game Boy: with its border (Settings)
    bool ds_wifi = false;   // a Nintendo DS game with an event gift waiting at the local gift service
    bool ds_side = false;   // a Nintendo DS game: its two screens side by side, else stacked (chosen at its start)
    // From its launch plan only, through use_plan (never set by hand): it opens a port on `relay`
    // (the Game Boy cable on Gambatte, under a verified block rule), and it can take a cable after
    // a restart onto the cable's core. A session whose settings did not come from a plan has
    // neither (checked when it is made).
    bool link_port = false;
    bool cable_after_restart = false;
    bool planned = false; // use_plan was called
    // Checks only (--placeholder-games): no game starts. The session runs at once with the neutral
    // picture of app/Placeholder as its still and ends clean when turned off; no save is touched.
    bool placeholder = false;
    // The player's keys (A, B, Select, Start, Right, Left, Up, Down; 0: none) a placeholder shows in
    // its legend, as a real game would; a game with a runtime takes them from it.
    std::array<int, 8> placeholder_keys{};
    // The plan's choices: the core, the Super Game Boy, the link port, the cable after a restart and
    // its part in a Game Boy Advance link (the caller adds the host's port for a client).
    void use_plan(const LaunchPlan& p) {
        game.game.core = p.core;
        super_game_boy = p.super_game_boy;
        link_port = p.link_port;
        cable_after_restart = p.cable_after_restart;
        netplay = p.netplay;
        planned = true;
    }
    // A Game Boy Advance game on the link core (game.core is gpSP): the netplay host listens on a
    // free port of its own choosing (only under a verified block rule), the client connects to
    // 127.0.0.1 on `netplay_port`, the host's. Achievements are always off.
    NetplayRole netplay = NetplayRole::None;
    uint16_t netplay_port = 0;
    bool wireless = false; // the link is the Wireless Adapter's: the host is an event cartridge
};

class Session {
public:
    // Timings (milliseconds).
    static constexpr int kBootTimeoutMs = 15000;
    static constexpr int kHeartbeatSilenceMs = 10000;
    // A memory read the app asks for waits this long at most (a reply takes about 7 ms), so the
    // heartbeat (every 500 ms, a crash after 10 s of silence) is never held up for long.
    static constexpr int kReadTimeoutMs = 150;
    // A GameCube game: Dolphin's title says the game runs within this long (about 4 s here), and it
    // stops, writes its memory card and the Game Boy Advance save and exits within this long.
    static constexpr int kDolphinBootTimeoutMs = 60000;
    static constexpr int kDolphinCloseMs = 10000;

    Session(SaveLibrary& library, SessionSettings settings);
    ~Session(); // kills the game if still running and joins the worker
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    void start();
    // Save, commit, exit. `closing_app` uses shorter timeouts.
    void request_turn_off(bool closing_app = false);
    // Windows is ending the session: a quitting game gets its usual time and not the extra time a
    // slow but working quit may have (quit_wait), so it is never cut off mid-write by Windows.
    void hurry();
    // Ends the game now, even mid-save. The working copy is set aside.
    void request_kill();
    void set_volume(int percent, bool muted);
    // Where the game's window goes (the drawn screen in the host window's client area, physical
    // pixels, for that client size) and whether it may be seen now.
    // `live`: hidden under the host's own layer while its screen is drawn: its still follows the game.
    void place_window(int x, int y, int width, int height, int layout_width, int layout_height, bool visible, bool live = false);
    bool window_shown() const;
    void* game_window() const;
    // A GameCube game's Game Boy Advance screen (port 2): where it goes, whether it shows, its window.
    void place_gba_window(int x, int y, int width, int height, int layout_width, int layout_height, bool visible);
    bool gba_window_shown() const;
    void* gba_window() const;
    // Whether `window` is one of this game's windows (a GameCube game has up to three).
    bool owns_window(void* window) const;
    // Right-clicks kept from the Game Boy Advance window's menu (for the checks).
    int gba_menus_blocked() const;
    // Clicks on the Game Boy Advance screen (each put its window in front).
    int gba_clicks() const;
    // Restarts the Game Boy Advance in port 2 (Dolphin's own reset, through its hotkey).
    void reset_gba();
    // The Game Boy Advance restarts done and those that could not send its reset key, so far.
    int gba_resets_sent() const;
    int gba_resets_failed() const;

    SessionPhase phase() const { return m_phase.load(); }
    AchievementsNote achievements_note() const { return m_ra_note.load(); }
    // The unlocks RetroArch wrote to its log since the last call (a game with the account: its
    // log is read about once a second while it runs, and once more when it has ended).
    std::vector<cheevos::Unlock> take_unlocks();
    // The achievements the emulator holds for the running game (app/PlayCharms), read from its memory about
    // ten times a second while `ra_id` (the game's id with the service) is set; 0: not read.
    void watch_live(uint32_t ra_id) { m_live_game = ra_id; }
    // What was read last, when it is newer than `seq` (which follows); empty: no game there any more.
    bool take_live(std::vector<charms::Live>& out, uint64_t& seq) const;
    // RetroArch's own session start with the service for this game, as its log says ("Game N loaded"):
    // only for a game that started with the account and achievements on; ra_id 0 until then.
    cheevos::GameLoaded ra_loaded() const { return {m_ra_loaded_id.load(), m_ra_loaded_hc.load()}; }
    // The account this session started with (achievements on), empty without one. Set once, at the start.
    std::string started_user() const {
        const auto& rt = m_settings.runtime;
        return rt && rt->account && rt->account->achievements() ? rt->account->user : std::string();
    }
    bool turn_off_requested() const { return m_turn_off.load(); }
    bool finished() const { return m_phase.load() == SessionPhase::Ended; }
    double seconds_since_start() const;
    bool has_frame() const { return m_has_frame.load(); }
    bool placeholder() const { return m_settings.placeholder; } // set at construction, never changed
    bool take_frame(Frame& out, uint64_t after_sequence);
    std::optional<SessionOutcome> outcome() const;
    const std::string& game_id() const { return m_settings.game.game.id; }
    const std::string& core() const { return m_settings.game.game.core; }
    bool super_game_boy() const { return m_settings.super_game_boy; }
    NetplayRole netplay_role() const { return m_settings.netplay; }
    // The host's port once it runs (0 before, and for a client).
    uint16_t netplay_port() const { return m_netplay_port.load(); }
    // What RetroArch's log says about the link (read about once a second while it runs).
    NetplayState netplay_state() const { return m_netplay_state.load(); }
    // A Super Game Boy game that could take a cable once started again on Gambatte, or a Game Boy
    // Advance game that could link once started again on the link core: it runs with the command
    // interface, so a port would be allowed (a verified block rule).
    bool cable_possible() const { return m_cable_possible.load(); }
    // It runs without a verified block rule (no command interface): no cable can work for it.
    bool runs_without_rule() const { return m_no_rule.load(); }
    // --- fast-forward (the app's own toggle, RetroArch's FAST_FORWARD on the command port)
    // The speed it can run at once running: its config's ratio when it runs with the command
    // interface, else 1 (none). Every game starts at 1x.
    int fast_ratio() const { return m_fast_ratio.load(); }
    bool fast() const { return m_fast.load(); }
    // Turns fast-forward on or off: one command, sent at once on the loopback command port (RetroArch
    // never answers it, so nothing waits). True when it is now as asked; false (unchanged, logged)
    // when the command could not be sent, or for `on` when the game is not running or has no speed.
    bool set_fast(bool on);
    const std::string& save_id() const { return m_settings.save_id; }
    const std::vector<PakCart>& paks() const { return m_settings.paks; }
    // The player's keys the game started with (A, B, Select, Start, Right, Left, Up, Down; 0: none):
    // a change in Settings reaches the next start.
    // The player's keys the game started with (copied at construction: the worker owns m_settings).
    const std::array<int, 8>& keys() const { return m_keys; }
    std::string instance_id() const;
    // The save's working copy in the session folder (empty before the session made it).
    fs::path working_copy() const;
    // Reads console memory while the game runs (a session with the command interface). For the
    // checks in tools/link-check; the app never calls it. Waits for the game.
    bool read_ram(uint32_t address, uint32_t length, std::vector<uint8_t>* out);

    // A running game: its worker reads this span of memory soon, once,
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
    int closing_budget_ms(bool hurry = false) const;
    // Turns the game off and waits for the worker, at most `budget_ms`.
    // Used when the app closes. Returns true if the worker finished.
    bool shutdown(int budget_ms);

private:
    struct Impl;
    void worker();
    void runtime_worker();
    void dolphin_worker();
    void placeholder_worker();

    SaveLibrary& m_library;
    SessionSettings m_settings;
    std::array<int, 8> m_keys{}; // runtime->keys at construction, never changed: read by the UI
    std::unique_ptr<Impl> m_impl;
    std::thread m_thread;
    std::atomic<SessionPhase> m_phase{SessionPhase::Booting};
    std::atomic<bool> m_turn_off{false}, m_closing{false}, m_kill{false}, m_hurry{false}, m_has_frame{false};
    std::atomic<int> m_volume{80};
    std::atomic<bool> m_muted{false};
    std::atomic<bool> m_cable_possible{false};
    std::atomic<bool> m_no_rule{false};
    std::atomic<int> m_fast_ratio{1};
    std::atomic<bool> m_fast{false};
    std::atomic<uint16_t> m_netplay_port{0};
    std::atomic<NetplayState> m_netplay_state{NetplayState::Waiting};
    std::atomic<AchievementsNote> m_ra_note{AchievementsNote::None};
    std::atomic<uint32_t> m_ra_loaded_id{0};
    std::atomic<bool> m_ra_loaded_hc{false};
    struct LiveReader; // worker thread: where this emulator keeps its achievements
    // `unlocks_too`: the emulator logs no unlocks (Dolphin), so they are told from its lists; `hardcore`: as it was started.
    void look_at_live(LiveReader& r, void* process, const std::filesystem::path& program, bool unlocks_too, bool hardcore);
    std::atomic<uint32_t> m_live_game{0};
    mutable std::mutex m_live_mutex; // guards m_live, m_live_seq
    std::vector<charms::Live> m_live;
    uint64_t m_live_seq = 0;
    mutable std::mutex m_unlock_mutex; // guards m_unlocks
    std::vector<cheevos::Unlock> m_unlocks;
    std::atomic<int64_t> m_start_ms{0};
    mutable std::mutex m_read_mutex; // guards m_read_wanted, m_last_read
    std::optional<std::pair<uint32_t, uint32_t>> m_read_wanted;
    MemoryRead m_last_read;
    std::atomic<uint64_t> m_read_sequence{0};
    mutable std::mutex m_mutex; // guards m_outcome, m_instance_id
    std::optional<SessionOutcome> m_outcome;
    std::string m_instance_id;
    fs::path m_working; // guarded by m_mutex
};

} // namespace pv::app
