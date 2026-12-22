#include "Session.hpp"

#include "Achievements.hpp"
#include "DsGiftServer.hpp"

#include "CableRelay.hpp"
#include "../platform/Sha256.hpp"
#include "../platform/ProcessMemory.hpp"
#include "../platform/LinkRelay.hpp"

#include <map>
#include <cassert>
#include <chrono>
#include <fstream>
#include <optional>
#include <set>

#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "../platform/RetroArchCommands.hpp"
#include "../platform/DolphinProcess.hpp"
#include "../platform/RetroArchProcess.hpp"
#include "../platform/Win32Util.hpp"
#include "FirewallSetup.hpp"
#include "Gen3Link.hpp"
#include "LoopbackPort.hpp"
#include "DolphinSession.hpp"
#include "N64Stage.hpp"
#include "Placeholder.hpp"
#include "RomScan.hpp"
#include "RetroArchConfig.hpp"
#include "TransferPak.hpp"

namespace pv::app {

using platform::path_utf8;

namespace {

int64_t steady_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

// Instance ids of the game runtime sessions that run now: each has its own session folder.
std::mutex g_ids_mutex;
std::set<std::string> g_ids;

std::string claim_instance_id(const std::string& game_id) {
    std::lock_guard<std::mutex> lock(g_ids_mutex);
    for (int n = 1;; n++) {
        std::string id = game_id + "-" + std::to_string(n);
        if (g_ids.insert(id).second) return id;
    }
}

void release_instance_id(const std::string& id) {
    std::lock_guard<std::mutex> lock(g_ids_mutex);
    g_ids.erase(id);
}

bool write_text(const fs::path& p, const std::string& text, std::string* err) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << text;
    f.close();
    if (!f) {
        *err = "cannot write " + path_utf8(p);
        return false;
    }
    return true;
}

// RetroArch's config, replaced whole: a reader finds the old text or the new one, never a part.
// While something else has the file open (a sharing violation or access denied) the replace is
// tried again, every 25 ms for at most 0.5 s; a turn off ends the wait.
bool write_config_file(const fs::path& p, const std::string& text, HANDLE turn_off, std::string* err) {
    if (!platform::write_temporary(p, text.data(), text.size(), err)) return false;
    for (int attempt = 0;; ++attempt) {
        bool held = false;
        if (platform::replace_with_temporary_once(p, &held, err)) return true;
        if (!held || attempt >= 20 || WaitForSingleObject(turn_off, 25) == WAIT_OBJECT_0) break;
    }
    platform::remove_temporary(p);
    return false;
}

// What RetroArch wrote to its log from `from` on (at most the last `max` bytes of it).
std::string log_since(const fs::path& p, uint64_t from, uint64_t max) {
    std::error_code ec;
    const uintmax_t size = fs::file_size(p, ec);
    if (ec || size <= from) return {};
    std::vector<uint8_t> bytes;
    if (!platform::read_tail(p, std::min<uint64_t>(size - from, max), &bytes)) return {};
    return std::string(bytes.begin(), bytes.end());
}

} // namespace

struct Session::Impl {
    HANDLE turn_off_event = NULL; // manual reset: cancels boot waits
    HANDLE kill_event = NULL;     // manual reset: cancels the save wait too
    HANDLE wake_event = NULL;     // auto reset: volume changed
    std::mutex proc_mutex;        // guards commands and ra
    std::shared_ptr<platform::RetroArchCommands> commands;
    std::unique_ptr<platform::RetroArchProcess> ra;
    std::unique_ptr<platform::DolphinProcess> dolphin; // a GameCube game instead of `ra`
};

Session::Session(SaveLibrary& library, SessionSettings settings)
    : m_library(library), m_settings(std::move(settings)), m_impl(std::make_unique<Impl>()) {
    // The link port and the cable after a restart come from a launch plan only.
    assert(m_settings.planned || (!m_settings.link_port && !m_settings.cable_after_restart));
    if (!m_settings.planned && (m_settings.link_port || m_settings.cable_after_restart)) {
        PV_LOG("session settings with a link port or a cable but no launch plan: both off");
        m_settings.link_port = m_settings.cable_after_restart = false;
    }
    m_volume = m_settings.volume;
    m_muted = m_settings.muted;
    if (m_settings.runtime) m_keys = m_settings.runtime->keys;
    else if (m_settings.placeholder) m_keys = m_settings.placeholder_keys;
    m_impl->turn_off_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    m_impl->kill_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    m_impl->wake_event = CreateEventW(NULL, FALSE, FALSE, NULL);
}

Session::~Session() {
    if (m_thread.joinable()) {
        request_kill();
        m_thread.join();
    }
    for (HANDLE h : {m_impl->turn_off_event, m_impl->kill_event, m_impl->wake_event})
        if (h) CloseHandle(h);
}

void Session::start() {
    m_start_ms = steady_ms();
    m_thread = std::thread([this] { worker(); });
}

void Session::request_turn_off(bool closing_app) {
    if (closing_app) m_closing = true;
    m_turn_off = true;
    SetEvent(m_impl->turn_off_event);
    SetEvent(m_impl->wake_event);
}

void Session::hurry() {
    m_hurry = true;
    SetEvent(m_impl->wake_event);
}

void Session::request_kill() {
    m_kill = true;
    m_turn_off = true;
    SetEvent(m_impl->kill_event);
    SetEvent(m_impl->turn_off_event);
    SetEvent(m_impl->wake_event);
}

void Session::set_volume(int percent, bool muted) {
    bool changed = m_volume.exchange(percent) != percent;
    changed = (m_muted.exchange(muted) != muted) || changed;
    if (!changed) return;
    {
        std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
        if (m_impl->ra) m_impl->ra->set_audio(percent, muted);
        if (m_impl->dolphin) m_impl->dolphin->set_audio(percent, muted);
    }
    SetEvent(m_impl->wake_event);
}

double Session::seconds_since_start() const { return (double)(steady_ms() - m_start_ms.load()) / 1000.0; }

void Session::place_window(int x, int y, int width, int height, int layout_width, int layout_height, bool visible, bool live) {
    std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
    platform::GamePlacement p;
    p.client = RECT{x, y, x + width, y + height};
    p.layout_size = SIZE{layout_width, layout_height};
    p.visible = visible;
    p.live = live && !visible;
    if (m_impl->ra) m_impl->ra->place(p);
    if (m_impl->dolphin) m_impl->dolphin->place(p);
}

void Session::place_gba_window(int x, int y, int width, int height, int layout_width, int layout_height, bool visible) {
    std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
    if (!m_impl->dolphin) return;
    platform::GamePlacement p;
    p.client = RECT{x, y, x + width, y + height};
    p.layout_size = SIZE{layout_width, layout_height};
    p.visible = visible;
    m_impl->dolphin->place_gba(p);
}

bool Session::gba_window_shown() const {
    std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
    return m_impl->dolphin && m_impl->dolphin->gba_shown();
}

void* Session::gba_window() const {
    std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
    return m_impl->dolphin ? m_impl->dolphin->gba_window() : nullptr;
}

bool Session::owns_window(void* window) const {
    std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
    if (!window) return false;
    if (m_impl->ra) return m_impl->ra->window() == (HWND)window;
    return m_impl->dolphin && m_impl->dolphin->owns((HWND)window);
}

int Session::gba_menus_blocked() const {
    std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
    return m_impl->dolphin ? m_impl->dolphin->menus_blocked() : 0;
}

int Session::gba_clicks() const {
    std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
    return m_impl->dolphin ? m_impl->dolphin->gba_clicks() : 0;
}

void Session::reset_gba() {
    std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
    if (m_impl->dolphin) m_impl->dolphin->reset_gba();
}

int Session::gba_resets_sent() const {
    std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
    return m_impl->dolphin ? m_impl->dolphin->gba_resets() : 0;
}

int Session::gba_resets_failed() const {
    std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
    return m_impl->dolphin ? m_impl->dolphin->gba_reset_fails() : 0;
}

void* Session::game_window() const {
    std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
    if (m_impl->dolphin) return m_impl->dolphin->window();
    return m_impl->ra ? m_impl->ra->window() : nullptr;
}

bool Session::window_shown() const {
    std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
    if (m_impl->dolphin) return m_impl->dolphin->window_shown();
    return m_impl->ra && m_impl->ra->window_shown();
}

bool Session::take_frame(Frame& out, uint64_t after_sequence) {
    if (m_settings.placeholder) { // one still, the pattern, once it runs
        if (after_sequence != 0 || !m_has_frame.load()) return false;
        const placeholder::Size size = placeholder::size_for(m_settings.game.game.platform, m_settings.super_game_boy, m_settings.ds_side);
        out.width = (uint32_t)size.width;
        out.height = (uint32_t)size.height;
        out.sequence = 1;
        out.rgba = placeholder::picture(size);
        return true;
    }
    // Stills of the game window: drawn under it, and in its place while it is hidden.
    std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
    platform::GameStill st;
    if (m_impl->dolphin) {
        if (!m_impl->dolphin->take_still(st, after_sequence)) return false;
    } else if (!m_impl->ra || !m_impl->ra->take_still(st, after_sequence)) {
        return false;
    }
    out.width = st.width;
    out.height = st.height;
    out.sequence = st.sequence;
    out.rgba = std::move(st.rgba);
    return true;
}

std::optional<SessionOutcome> Session::outcome() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_outcome;
}

std::string Session::instance_id() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_instance_id;
}

fs::path Session::working_copy() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_working;
}

bool Session::read_ram(uint32_t address, uint32_t length, std::vector<uint8_t>* out) {
    std::shared_ptr<platform::RetroArchCommands> commands;
    {
        std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
        commands = m_impl->commands;
    }
    return commands && commands->read(address, length, out);
}

bool Session::set_fast(bool on) {
    if (m_fast.load() == on) return true;
    if (on && (m_phase.load() != SessionPhase::Running || m_turn_off.load() || m_fast_ratio.load() <= 1)) return false;
    std::shared_ptr<platform::RetroArchCommands> commands;
    {
        std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
        commands = m_impl->commands;
    }
    if (!commands || !commands->fast_forward()) {
        PV_LOG("[%s] fast-forward could not be turned %s: the command was not sent", instance_id().c_str(), on ? "on" : "off");
        return false;
    }
    m_fast = on;
    PV_LOG("[%s] fast-forward %s (%dx)", instance_id().c_str(), on ? "on" : "off", m_fast_ratio.load());
    return true;
}

void Session::request_read(uint32_t address, uint32_t length) {
    std::lock_guard<std::mutex> lock(m_read_mutex);
    m_read_wanted = std::make_pair(address, length);
}

std::vector<cheevos::Unlock> Session::take_unlocks() {
    std::lock_guard<std::mutex> lock(m_unlock_mutex);
    return std::exchange(m_unlocks, {});
}

bool Session::take_live(std::vector<charms::Live>& out, uint64_t& seq) const {
    std::lock_guard<std::mutex> lock(m_live_mutex);
    if (m_live_seq == seq) return false;
    out = m_live;
    seq = m_live_seq;
    return true;
}

struct Session::LiveReader {
    bool looked = false;
    const charms::Build* build = nullptr;
    uint64_t base = 0;
    int64_t next = 0;
    int misses = 0;
    bool had = false;
    std::vector<charms::Live> seen;
};

void Session::look_at_live(LiveReader& r, void* process, const fs::path& program, bool unlocks_too, bool hardcore) {
    constexpr int64_t kEveryMs = 100, kEveryIdleMs = 1000;
    const int64_t now = steady_ms();
    if (now < r.next) return;
    r.next = now + kEveryMs;
    const uint32_t game = m_live_game.load();
    if (!game && !r.had) return;
    if (!r.looked) {
        r.looked = true;
        // One exact build at a time: any other program is never read. Hashed once a run.
        static std::mutex mutex;
        static std::map<fs::path, std::string> known;
        std::string sum;
        {
            std::lock_guard<std::mutex> lock(mutex);
            std::string& kept = known[program];
            if (kept.empty()) kept = platform::sha256_file(program);
            sum = kept;
        }
        r.build = charms::known_build(sum);
        if (r.build) r.base = platform::program_base(process);
        PV_LOG("[%s] achievements in play: %s", instance_id().c_str(), r.build && r.base ? "read from the emulator" : "not for this build of the emulator");
    }
    if (!r.build || !r.base) return;
    std::vector<charms::Live> live;
    const bool ok = game && charms::read_live([&](uint64_t at, void* out, size_t size) { return platform::read_process(process, at, out, size); },
                                              r.base, *r.build, game, &live);
    if (!ok) {
        // Its lists may be changing as they are read: only a few misses in a row mean there is none.
        if (game && ++r.misses < 5) return;
        r.next = now + kEveryIdleMs;
        if (!r.had) return;
        live.clear();
    }
    if (ok) r.misses = 0;
    if (ok && !r.had) PV_LOG("[%s] achievements in play: %zu followed", instance_id().c_str(), live.size());
    r.had = ok;
    if (ok && unlocks_too) {
        if (m_ra_loaded_id.load() == 0) {
            PV_LOG("[%s] RetroAchievements session started (game %u, %s)", instance_id().c_str(), (unsigned)game, hardcore ? "hardcore" : "softcore");
            m_ra_loaded_hc = hardcore;
            m_ra_loaded_id = game;
        }
        for (const charms::Gained& g : charms::gained(r.seen, live)) {
            PV_LOG("[%s] achievement unlocked: %u (%s)", instance_id().c_str(), (unsigned)g.id, g.hardcore ? "hardcore" : "casual");
            std::lock_guard<std::mutex> lock(m_unlock_mutex);
            m_unlocks.push_back({g.id, "", g.hardcore});
        }
        r.seen = live;
    }
    std::lock_guard<std::mutex> lock(m_live_mutex);
    m_live = std::move(live);
    m_live_seq++;
}

Session::MemoryRead Session::last_read() const {
    std::lock_guard<std::mutex> lock(m_read_mutex);
    return m_last_read;
}

int Session::closing_budget_ms(bool hurry) const {
    if (m_settings.game.game.gamecube()) return kDolphinCloseMs + platform::DolphinProcess::kStartCloseWaitMs + 500;
    return app::closing_budget_ms(has_own_save(game_id()), (int)m_settings.paks.size(), hurry);
}

bool Session::shutdown(int budget_ms) {
    if (!m_thread.joinable()) return true;
    request_turn_off(true);
    int64_t deadline = steady_ms() + budget_ms;
    while (!finished() && steady_ms() < deadline) Sleep(5);
    const bool done = finished();
    if (!done) request_kill();
    m_thread.join();
    return done;
}

void Session::worker() {
    if (m_settings.placeholder) return placeholder_worker();
    if (m_settings.runtime && m_settings.game.game.gamecube()) return dolphin_worker();
    if (m_settings.runtime) return runtime_worker();
    // Every game runs in the game runtime: a session without one cannot start.
    SessionOutcome out;
    out.end = SessionEnd::BootFailed;
    out.problem = SessionProblem::SpawnFailed;
    out.technical = "no game runtime";
    PV_LOG("session of %s not started: no game runtime", m_settings.game.game.id.c_str());
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_outcome = out;
    }
    m_phase = SessionPhase::Ended;
}

// A check's stand-in for a game (--placeholder-games): nothing starts and no save is read or
// written; it runs until it is turned off and then ends clean.
void Session::placeholder_worker() {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_instance_id = m_settings.game.game.id + "-placeholder";
    }
    // Its link port, so a cable can be drawn plugged in (nothing ever talks on it).
    if (m_settings.link_port && m_settings.relay) m_settings.relay->open_port(m_settings.link_id);
    m_has_frame = true;
    m_phase = SessionPhase::Running;
    PV_LOG("[%s] placeholder running (no game)", m_settings.game.game.id.c_str());
    WaitForSingleObject(m_impl->turn_off_event, INFINITE);
    if (m_settings.relay) {
        m_settings.relay->unplug_game(m_settings.link_id);
        m_settings.relay->close_port(m_settings.link_id);
    }
    SessionOutcome out;
    out.end = SessionEnd::TurnedOff;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_outcome = out;
    }
    m_phase = SessionPhase::Ended;
}

// A game in the game runtime: the session folder with its config and the save's working
// copy, RetroArch with the ROM read in place from the ROMs folder, its window over the drawn
// screen once its first frame is there, and at the end WM_CLOSE (RetroArch writes the save as
// it quits) and the commit. A game that ends without being asked to is a crash: its working
// copy is set aside.
void Session::runtime_worker() {
    const InstalledGame& g = m_settings.game;
    const RuntimeGame& rt = *m_settings.runtime;
    // The account only for a game with sound: an unattended (muted) run never has achievements
    // (it may have an inert account, which keeps them off).
    std::optional<SessionAccount> account = rt.account;
    if (account && rt.force_mute && !account->inert) account.reset();
    // What may have been written into this session's files: scrubbed and replaced at the end.
    const std::string token = account ? account->token : std::string();
    auto still_signed_in = [&] { return !rt.account_live || rt.account_live->load(); };
    const std::string& save_id = m_settings.save_id;
    SessionOutcome out;
    fs::path session_dir;
    std::unique_ptr<SessionSaves> saves;
    std::string err;
    const std::string instance = claim_instance_id(g.game.id);
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_instance_id = instance;
    }
    // The link core is not accepted by RetroAchievements: a linked game never has achievements,
    // and its config never holds the account.
    const NetplayRole netplay = is_link_core(g.game.core) ? m_settings.netplay : NetplayRole::None;
    if (is_link_core(g.game.core) && account) {
        PV_LOG("[%s] achievements off: linked on %s", instance.c_str(), g.game.core.c_str());
        account.reset();
    }

    // RetroArch's log, read as it grows (RetroArch flushes it after every line): a refused
    // sign-in in the first 90 s, and every unlock, for the whole session. A game with an inert
    // account (the checks) reads it too, though RetroArch never signs in there.
    // (A game that starts without the account after all does not read it.)
    // A linked game reads it too, for the link coming up and going away.
    auto watch_log = [&] { return account.has_value() || netplay != NetplayRole::None; };
    cheevos::LogTail tail;
    std::set<uint32_t> told; // each unlock once
    bool log_hardcore = false; // what the log said last about hardcore (RetroArch may pause it)
    int64_t watch_until = 0;
    auto look_at_log = [&](bool last) {
        const std::string lines = tail.read_new(session_log_file(session_dir), last);
        if (lines.empty()) return false;
        if (netplay != NetplayRole::None) {
            const NetplayState was = m_netplay_state.load(), now = netplay_state_in_log(netplay, lines, was);
            if (now != was) {
                PV_LOG("[%s] link: %s", instance.c_str(), now == NetplayState::Joined ? "the other game joined" : "the other game left");
                m_netplay_state = now;
            }
        }
        const bool watch_sign_in = account && account->achievements();
        if (watch_sign_in && m_ra_note.load() == AchievementsNote::None && steady_ms() < watch_until &&
            cheevos::login_refused_in_log(lines)) {
            PV_LOG("[%s] RetroAchievements refused the saved sign-in", instance.c_str());
            m_ra_note = AchievementsNote::Refused;
        }
        if (watch_sign_in) {
            const cheevos::GameLoaded loaded = cheevos::game_loaded_in_log(lines);
            if (loaded.ra_id != 0 && m_ra_loaded_id.load() == 0) {
                PV_LOG("[%s] RetroAchievements session started (game %u, %s)", instance.c_str(), (unsigned)loaded.ra_id,
                       loaded.hardcore ? "hardcore" : "softcore");
                m_ra_loaded_hc = loaded.hardcore;
                m_ra_loaded_id = loaded.ra_id;
            }
        }
        for (cheevos::Unlock u : cheevos::unlocks_in_log(lines, &log_hardcore)) {
            if (!told.insert(u.id).second) continue;
            PV_LOG("[%s] achievement unlocked: %u (%s)", instance.c_str(), (unsigned)u.id, u.hardcore ? "hardcore" : "casual");
            std::lock_guard<std::mutex> lock(m_unlock_mutex);
            m_unlocks.push_back(std::move(u));
        }
        return true;
    };

    std::optional<bool> ds_own; // a DS session: whether it got the player's own BIOS and firmware
    auto finish = [&](SessionEnd end, SessionProblem problem, const std::string& technical) {
        out.end = end;
        out.problem = problem;
        out.technical = technical;
        std::unique_ptr<platform::RetroArchProcess> dead;
        {
            std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
            m_impl->commands.reset();
            dead = std::move(m_impl->ra);
        }
        if (m_settings.relay) m_settings.relay->close_port(m_settings.link_id);
        if (dead) {
            // The game must not write a copy that is being moved.
            if (!dead->process_exited()) dead->kill();
            if (!out.has_exit_code && dead->process_exited()) {
                out.has_exit_code = true;
                out.exit_code = dead->exit_code();
            }
            dead->close();
            dead.reset();
        }
        if (saves && saves->is_open() && should_quarantine(end, end == SessionEnd::BootFailed && saves->changed())) {
            out.set_aside = saves->set_aside();
            out.quarantine_error = saves->error();
        }
        // Left half stored: the folder and its copies stay as they are for the next start.
        out.store_waiting = saves && saves->waiting();
        if (saves) saves->close();
        std::error_code ec;
        if (!session_dir.empty()) {
            // An unlock just before the end is told too (RetroArch has ended: its log is complete).
            if (watch_log())
                for (int i = 0; i < 64 && look_at_log(true); i++) {
                }
            // RetroArch's own log outlives the session folder, for Details.
            const fs::path log = session_log_file(session_dir);
            if (fs::exists(log, ec)) {
                out.game_log = m_library.paths().logs() / platform::path_from_utf8(instance + "-retroarch.log");
                fs::create_directories(out.game_log.parent_path(), ec);
                if (!token.empty()) {
                    std::string copy_err;
                    if (!cheevos::keep_session_log(log, out.game_log, token, &copy_err))
                        PV_LOG("[%s] RetroArch's log not kept: %s", instance.c_str(), copy_err.c_str());
                } else {
                    fs::copy_file(log, out.game_log, fs::copy_options::overwrite_existing, ec);
                }
            }
            // The core options as RetroArch wrote them back at its end (a value the core does not
            // offer comes back as its default), beside the log.
            const fs::path options = session_core_options_file(session_dir);
            if (fs::exists(options, ec))
                fs::copy_file(options, m_library.paths().logs() / platform::path_from_utf8(instance + "-core-options.cfg"),
                              fs::copy_options::overwrite_existing, ec);
            // The DS BIOS and firmware copies go now, whatever becomes of the folder (the firmware
            // holds the player's name and Wi-Fi settings); and the options the core kept say whether
            // it really took them.
            remove_ds_files(session_system_dir(session_dir));
            if (ds_own && fs::exists(options, ec))
                for (const std::string& m : ds_option_mismatches(platform::read_text(options), *ds_own))
                    PV_LOG("[%s] warning: the DS core did not keep %s", instance.c_str(), m.c_str());
            // The account leaves every config and log before the folder goes or is kept (RetroArch
            // has ended: a file that cannot be rewritten is removed).
            std::string scrub_err;
            if (!cheevos::scrub_session_dir(session_dir, token, true, &scrub_err))
                PV_LOG("[%s] session folder not scrubbed: %s", instance.c_str(), scrub_err.c_str());
            if (out.store_waiting) {
                PV_LOG("[%s] session folder kept in place: its saves finish storing at the next start", instance.c_str());
            } else if (out.quarantine_error.empty()) {
                fs::remove_all(session_dir, ec);
            } else {
                fs::path kept = session_dir;
                kept += "-" + platform::timestamp_compact();
                fs::rename(session_dir, kept, ec);
                if (!ec) out.quarantine_error += "; kept in " + path_utf8(kept);
            }
        }
        for (const SetAside& s : out.set_aside)
            PV_LOG("[%s] save '%s' set aside at %s", instance.c_str(), s.save_id.c_str(), path_utf8(s.file).c_str());
        PV_LOG("[%s] session ended (%d, problem %d), committed=%d%s%s%s", instance.c_str(), (int)end, (int)problem,
               out.committed ? 1 : 0, technical.empty() ? "" : (": " + technical).c_str(),
               out.commit_error.empty() ? "" : ("; commit: " + out.commit_error).c_str(),
               out.quarantine_error.empty() ? "" : ("; " + out.quarantine_error).c_str());
        if (!out.store_waiting) release_instance_id(instance); // its folder is kept: the next start takes another
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_outcome = out;
        }
        m_phase = SessionPhase::Ended;
    };

    // 1. The ROM, read in place: a file in the ROMs folder, or a file inside a .zip there.
    const RomSource& rom = g.source;
    std::error_code ec;
    if (rom.file.empty() || !fs::exists(rom.file, ec)) {
        out.rom_problem = true;
        return finish(SessionEnd::BootFailed, SessionProblem::RomMissing, path_utf8(rom.file));
    }
    if (rt.exe.empty() || !fs::exists(rt.exe, ec) || rt.core.empty() || !fs::exists(rt.core, ec))
        return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed,
                      "the game runtime is incomplete: " + path_utf8(rt.exe) + ", core '" + path_utf8(rt.core) + "'");
    std::wstring content = rom.file.wstring();
    if (!rom.inner.empty()) content += L"#" + platform::path_from_utf8(rom.inner).wstring();
    fs::path content_name = save_content_name(rom.file, platform::path_from_utf8(rom.inner));
    // A Nintendo 64 game: its loose ROM from the cache, and at most one Transfer Pak cartridge.
    const bool n64 = is_n64_core(g.game.core);
    out.paks = (int)m_settings.paks.size();
    fs::path n64_rom, cart_rom;
    n64::Stage stage;
    if (n64) {
        if (m_settings.paks.size() > 1 || (!m_settings.paks.empty() && m_settings.paks[0].port != 1))
            return finish(SessionEnd::BootFailed, SessionProblem::SavePrepareFailed,
                          "the game runtime takes one Transfer Pak cartridge, in controller 1's pak");
        bool made = false;
        if (!n64::cache_rom(m_library.paths(), rom, &n64_rom, &made, &err)) {
            out.rom_problem = true;
            return finish(SessionEnd::BootFailed, SessionProblem::RomMissing, err);
        }
        PV_LOG("[%s] ROM cache: %s%s", instance.c_str(), path_utf8(n64_rom.filename()).c_str(), made ? " (unpacked now)" : "");
        if (!m_settings.paks.empty()) {
            if (!n64::cache_rom(m_library.paths(), m_settings.paks[0].source, &cart_rom, &made, &err)) {
                out.rom_problem = true;
                return finish(SessionEnd::BootFailed, SessionProblem::RomMissing, err);
            }
            PV_LOG("[%s] ROM cache: %s%s", instance.c_str(), path_utf8(cart_rom.filename()).c_str(), made ? " (unpacked now)" : "");
        }
    }

    // 2. The session folder, its config and the save's working copy.
    if (!clear_session_slot(m_library, g.game.id, instance, &err))
        return finish(SessionEnd::BootFailed, SessionProblem::SavePrepareFailed, err);
    session_dir = m_library.paths().sessions() / platform::path_from_utf8(instance);
    for (const std::string& sub : session_subfolders()) {
        fs::create_directories(session_dir / sub, ec);
        if (ec) return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed, path_utf8(session_dir / sub) + ": " + ec.message());
    }
    std::vector<SaveUse> uses;
    if (n64) {
        // The stage: the ROMs as hard links into the cache, the cartridge's save as a copy.
        stage = n64::stage_plan(session_dir, g.game.id);
        fs::create_directories(stage.dir, ec);
        bool linked = false;
        if (!n64::link_or_copy(n64_rom, stage.content, &linked, &err))
            return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed, err);
        PV_LOG("[%s] stage: %s %s", instance.c_str(), path_utf8(stage.content.filename()).c_str(), linked ? "linked" : "copied");
        if (!cart_rom.empty()) {
            if (!n64::link_or_copy(cart_rom, stage.cart_rom, &linked, &err))
                return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed, err);
            if (!platform::write_text_atomic(stage.cart_note, m_settings.paks[0].save_id + "\n", &err))
                return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed, err);
            PV_LOG("[%s] stage: Transfer Pak cartridge %s (save %s) %s", instance.c_str(), m_settings.paks[0].game_id.c_str(),
                   m_settings.paks[0].save_id.c_str(), linked ? "linked" : "copied");
        }
        content = stage.content.wstring();
        content_name = stage.content;
    }
    const fs::path working = session_save_file(session_dir, content_name, g.game.core);
    PV_LOG("[%s] working copy %s", instance.c_str(), path_utf8(working).c_str());
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_working = working;
    }
    // Gold, Silver and Crystal keep their clock in Gambatte's own .rtc beside the working copy.
    uses.push_back(SaveUse{save_id, working, 0});
    if (n64 && !m_settings.paks.empty()) uses.push_back(SaveUse{m_settings.paks[0].save_id, stage.cart_save, 1});
    saves = std::make_unique<SessionSaves>(m_library, instance, uses);
    if (n64) saves->take_carts_of(g.game.transfer_pak_games);
    const SessionSaves::Open opened = saves->open();
    out.backup_error = saves->backup_error();
    out.failed_save = saves->problem_save();
    if (opened == SessionSaves::Open::InUse)
        return finish(SessionEnd::BootFailed, SessionProblem::SaveInUse, saves->problem_save());
    if (opened == SessionSaves::Open::Failed && saves->locks_not_recorded())
        return finish(SessionEnd::BootFailed, SessionProblem::SaveNotRecorded, saves->error());
    if (opened == SessionSaves::Open::Failed && saves->save_waiting())
        return finish(SessionEnd::BootFailed, SessionProblem::SaveWaiting, saves->problem_save());
    if (opened != SessionSaves::Open::Ok)
        return finish(SessionEnd::BootFailed, SessionProblem::SavePrepareFailed, saves->error());
    // The core writes the cartridge only into a file that is there: never start without one. A
    // cartridge in a Transfer Pak always has a save, so its copy must be there now.
    if (n64 && !m_settings.paks.empty() && !fs::is_regular_file(stage.cart_save, ec))
        return finish(SessionEnd::BootFailed, SessionProblem::SavePrepareFailed,
                      "the copy of save '" + m_settings.paks[0].save_id + "' is not in " + path_utf8(stage.dir));

    RetroArchSession cfg;
    cfg.runtime = rt.install;
    cfg.dir = session_dir;
    cfg.core = g.game.core;
    cfg.super_game_boy = m_settings.super_game_boy;
    cfg.sgb_border = m_settings.sgb_border;
    cfg.ds_side = m_settings.ds_side;
    cfg.ds_wifi = m_settings.ds_wifi;
    cfg.wireless = m_settings.wireless;
    PV_LOG("[%s] core %s%s%s", instance.c_str(), g.game.core.c_str(),
           !cfg.super_game_boy ? "" : cfg.sgb_border ? " (Super Game Boy)" : " (Super Game Boy, border hidden)",
           !ds_session(cfg) ? "" : cfg.ds_side ? " (DS screens side by side)" : " (DS screens stacked)");
    if (ds_session(cfg) && cfg.ds_wifi) {
        const std::vector<uint8_t> wifi = wfc::wifi_settings();
        const fs::path dir = session_system_dir(session_dir) / "melonDS DS";
        std::error_code wec;
        fs::create_directories(dir, wec);
        std::string werr;
        if (!platform::write_file_atomic(dir / "wfcsettings.bin", wifi.data(), wifi.size(), &werr)) {
            // Without it the DS would look for the real service: its Wi-Fi stays off.
            PV_LOG("[%s] DS Wi-Fi settings not written: %s", instance.c_str(), werr.c_str());
            return finish(SessionEnd::BootFailed, SessionProblem::SavePrepareFailed, werr);
        }
        PV_LOG("[%s] DS Wi-Fi: to the gift service on this PC", instance.c_str());
    }
    if (ds_session(cfg)) {
        // The player's own DS BIOS and firmware, into the system folder melonDS DS reads them from.
        const DsSystemFiles& own = m_settings.ds_files;
        const DsPlaced placed = place_ds_files(own, session_system_dir(session_dir));
        cfg.ds_own_system = placed.placed;
        ds_own = placed.placed;
        if (placed.placed) {
            PV_LOG("[%s] DS BIOS and firmware: the player's own (%s, %s, %s)", instance.c_str(), own.bios7_path.c_str(),
                   own.bios9_path.c_str(), own.firmware_path.c_str());
        } else if (own.native()) {
            PV_LOG("[%s] DS BIOS and firmware: built-in (the player's could not be copied: %s)", instance.c_str(), placed.why.c_str());
        } else {
            std::string missing;
            if (!own.bios7) missing += "ARM7 BIOS";
            if (!own.bios9) missing += std::string(missing.empty() ? "" : ", ") + "ARM9 BIOS";
            if (!own.firmware) missing += std::string(missing.empty() ? "" : ", ") + "firmware";
            PV_LOG("[%s] DS BIOS and firmware: built-in (the ROMs folder has no %s)", instance.c_str(), missing.c_str());
        }
    }
    cfg.transfer_pak = n64 && !m_settings.paks.empty();
    cfg.width = rt.width;
    cfg.height = rt.height;
    // Created beyond the right edge of every screen (and fully transparent).
    cfg.spawn_x = GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN) + 64;
    cfg.spawn_y = 0;
    // Start with unity gain so the Windows session mixer can adjust the full range.
    cfg.volume = 100; // Windows applies the live level to this process's audio session.
    cfg.muted = rt.force_mute;
    cfg.controller_index = rt.controller_index;
    cfg.fast_ratio = m_settings.fast_ratio;
    PV_LOG("[%s] audio: volume %d%%, muted %s", instance.c_str(), m_settings.volume, cfg.muted ? "yes" : "no");
    for (size_t i = 0; i < cfg.keys.size(); i++) cfg.keys[i] = rt.keys[i];
    if (account) {
        cfg.account = account;
        PV_LOG("[%s] %s", instance.c_str(),
               account->inert ? "inert test account (achievements off)" : account->hardcore ? "achievements on (hardcore)" : "achievements on (casual)");
    }
    const fs::path config = session_config_file(session_dir);
    auto drop_account = [&](const char* why, AchievementsNote note) {
        PV_LOG("[%s] achievements off for this game: %s", instance.c_str(), why);
        account.reset();
        cfg.account.reset();
        if (note != AchievementsNote::None) m_ra_note = note;
    };
    // The config as it goes to RetroArch, checked: a muted run never has achievements on, and an
    // account is either all there (the four settings) or not at all.
    auto write_config = [&]() -> bool {
        if (account && !still_signed_in()) drop_account("signed out while it started", AchievementsNote::SignedOut);
        if (account && account->achievements()) {
            Settings all = retroarch_settings(cfg);
            const Settings core = core_option_settings(cfg);
            all.insert(all.end(), core.begin(), core.end());
            const std::vector<std::string> bad = hardcore_conflicts(all);
            if (!bad.empty()) {
                std::string keys;
                for (const std::string& k : bad) keys += (keys.empty() ? "" : ", ") + k;
                PV_LOG("[%s] settings that would break hardcore: %s", instance.c_str(), keys.c_str());
                drop_account("a setting would break hardcore", AchievementsNote::OffForSetting);
            }
        }
        const std::string text = retroarch_cfg(cfg);
        if (rt.force_mute && cheevos::config_achievements_on(text)) {
            err = "a muted run with achievements on";
            return false;
        }
        if (account && account->achievements() && !cheevos::config_carries_account(text, account->user, account->token)) {
            err = "the achievements settings are not all in the config";
            return false;
        }
        if (account && account->inert && !cheevos::config_holds_account(text)) {
            err = "the inert account is not in the config";
            return false;
        }
        return write_config_file(config, text, m_impl->turn_off_event, &err);
    };
    // A config is there before the link port opens, with achievements off and no account. Nothing
    // in the app reads it and RetroArch never starts on it (the full config replaces it just before
    // RetroArch starts); it is there so that whatever looks at the session folder in between (a
    // check reading it once the cable plugs in, the player) never finds a folder without a config
    // or one with achievements on.
    if (!write_config_file(config, retroarch_cfg_before_start(cfg), m_impl->turn_off_event, &err))
        return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed, err);
    const std::string program = path_utf8(rt.exe.lexically_normal());
    // The link cable needs Winsock in RetroArch, which only its command interface starts: a game
    // without a verified block rule has no link port.
    // A Super Game Boy game has none: mGBA has no cable (it starts again on Gambatte for one).
    if (m_settings.link_port && m_settings.relay) {
        if (commands_protected(program)) {
            cfg.link_port = m_settings.relay->open_port(m_settings.link_id);
            PV_LOG("[%s] link port %u", instance.c_str(), (unsigned)cfg.link_port);
        } else {
            PV_LOG("[%s] no link port: no verified block rule", instance.c_str());
        }
    }
    if (!write_text(session_core_options_file(session_dir), core_options_cfg(cfg), &err))
        return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed, err);
    // The link: the host listens on a free port (only under a verified block rule: it listens on
    // every address), the client connects to the host on 127.0.0.1. The port stays reserved in
    // this app while the game runs.
    LoopbackPort netplay_port;
    std::vector<std::string> netplay_args;
    if (netplay == NetplayRole::Host) {
        if (!commands_protected(program))
            return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed, "no verified block rule: the link host is not started");
        if (!netplay_port.claim(platform::free_tcp_port))
            return finish(SessionEnd::BootFailed, SessionProblem::NoConnectionObjects, "no free port for the link");
        netplay_args = netplay_arguments(netplay, netplay_port.get());
        PV_LOG("[%s] link host on port %u", instance.c_str(), (unsigned)netplay_port.get());
    } else if (netplay == NetplayRole::Client) {
        netplay_args = netplay_arguments(netplay, m_settings.netplay_port);
        if (netplay_args.empty())
            return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed, "the link host has no port");
        PV_LOG("[%s] link client of %s port %u", instance.c_str(), kNetplayAddress, (unsigned)m_settings.netplay_port);
    }

    // 3. Never rely on a cached or simulated rule. Players who skipped the rule
    // can still play and save on exit without opening a listener.
    platform::RetroArchLaunch launch;
    launch.instance_id = instance;
    launch.exe = rt.exe;
    launch.config = config;
    launch.core = rt.core;
    launch.content = content;
    launch.session_dir = session_dir;
    launch.owner = (HWND)rt.owner;
    launch.arguments = netplay_args;
    launch.touch_cover = ds_session(cfg); // the first click on a DS game not in front only brings it there
    std::shared_ptr<platform::RetroArchCommands> commands;
    platform::RetroArchProcess* ra = nullptr;
    for (int attempt = 0;; ++attempt) {
        if (m_turn_off) return finish(SessionEnd::TurnedOff, SessionProblem::None, "");
        if (commands_protected(program)) {
            auto next = std::make_shared<platform::RetroArchCommands>();
            const bool achievements = account && account->achievements();
            const bool test = rt.test_channel && rt.force_mute && !achievements; // never with sound, never with achievements
            if (!next->open(test, achievements))
                return finish(SessionEnd::BootFailed, SessionProblem::NoConnectionObjects, "cannot reserve a command port");
            commands = std::move(next);
            cfg.command_port = commands->port();
            if (test) {
                cfg.test_pad_port = commands->pad_port();
                PV_LOG("[%s] test channel: command port %u, pad port %u", instance.c_str(), (unsigned)cfg.command_port,
                       (unsigned)cfg.test_pad_port);
            }
        } else {
            // Checked again on every attempt: a link host never starts without the rule.
            if (netplay == NetplayRole::Host)
                return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed, "no verified block rule: the link host is not started");
            commands.reset();
            cfg.command_port = 0;
            PV_LOG("[%s] no verified block rule; starting without commands", instance.c_str());
            // The rule went away since the link port was opened: no cable for this game.
            if (cfg.link_port) {
                m_settings.relay->close_port(m_settings.link_id);
                cfg.link_port = 0;
                PV_LOG("[%s] link port closed: no verified block rule", instance.c_str());
                if (!write_text(session_core_options_file(session_dir), core_options_cfg(cfg), &err))
                    return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed, err);
            }
        }
        if (m_turn_off) return finish(SessionEnd::TurnedOff, SessionProblem::None, "");
        if (!write_config()) return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed, err);
        // Signed out while the config was written: written again without the account.
        if (account && !still_signed_in() && !write_config())
            return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed, err);
        auto proc = std::make_unique<platform::RetroArchProcess>(launch);
        ra = proc.get();
        {
            std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
            m_impl->ra = std::move(proc);
        }
        ra->set_audio(m_volume.load(), rt.force_mute || m_muted.load());
        if (!ra->spawn(&err)) return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed, err);

        // 4. Booting until the first frame. The game must own the port before we talk to it.
        for (;;) {
            HANDLE hs[2] = {m_impl->turn_off_event, ra->process()};
            const DWORD r = WaitForMultipleObjects(2, hs, FALSE, 20);
            if (r == WAIT_OBJECT_0 || m_turn_off) {
                PV_LOG("[%s] turned off while starting", instance.c_str());
                return finish(SessionEnd::TurnedOff, SessionProblem::None, "");
            }
            if (r == WAIT_OBJECT_0 + 1 || ra->process_exited())
                return finish(SessionEnd::BootFailed, SessionProblem::Exited, "");
            if (ra->window_ready()) break;
            if (seconds_since_start() * 1000.0 > kBootTimeoutMs)
                return finish(SessionEnd::BootFailed, SessionProblem::NoPicture, "");
        }
        if (!commands) break;
        if (commands->owned_by(ra->pid())) {
            const int64_t deadline = m_start_ms.load() + kBootTimeoutMs;
            for (;;) {
                if (m_turn_off) return finish(SessionEnd::TurnedOff, SessionProblem::None, "");
                if (ra->process_exited()) return finish(SessionEnd::BootFailed, SessionProblem::Exited, "");
                const int64_t left = deadline - steady_ms();
                if (left <= 0) return finish(SessionEnd::BootFailed, SessionProblem::NoConnect, "GET_STATUS timed out");
                if (commands->status(left < 250 ? (int)left : 250) && steady_ms() <= deadline) break;
                WaitForSingleObject(m_impl->turn_off_event, 20);
            }
            break;
        }
        if (attempt >= 2 || seconds_since_start() * 1000.0 > kBootTimeoutMs)
            return finish(SessionEnd::BootFailed, SessionProblem::NoConnect, "cannot secure the command port");
        PV_LOG("[%s] command port %u unavailable; retrying", instance.c_str(), (unsigned)cfg.command_port);
        {
            std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
            proc = std::move(m_impl->ra);
        }
        proc->close();
    }
    {
        std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
        m_impl->commands = commands;
    }
    m_has_frame = true;
    m_no_rule = !commands;
    m_cable_possible = commands && m_settings.cable_after_restart;
    // Fast-forward needs the command interface; the config's ratio is its speed.
    m_fast = false;
    m_fast_ratio = commands ? session_fast_ratio(cfg) : 1;
    if (m_fast_ratio.load() > 1) PV_LOG("[%s] fast-forward possible at %dx", instance.c_str(), m_fast_ratio.load());
    m_netplay_port = netplay_port.get();
    m_phase = SessionPhase::Running;
    PV_LOG("[%s] running after %.2f s", instance.c_str(), seconds_since_start());
    // RetroArch read its config at start and never reads it again: the account leaves it now
    // (configs only; its log is still open). A config that cannot be scrubbed is never removed
    // under a running game: tried again, then the game is turned off (its save is kept).
    if (!token.empty()) {
        std::string scrub_err;
        bool scrubbed = false;
        for (int i = 0; i < 5 && !scrubbed; i++) {
            scrubbed = cheevos::scrub_session_dir(session_dir, "", false, &scrub_err);
            if (!scrubbed) WaitForSingleObject(m_impl->turn_off_event, 100);
        }
        if (scrubbed) {
            PV_LOG("[%s] session config scrubbed", instance.c_str());
        } else {
            PV_LOG("[%s] session config not scrubbed (%s): turning the game off", instance.c_str(), scrub_err.c_str());
            m_ra_note = AchievementsNote::Ended;
            m_turn_off = true;
        }
    }
    // RetroArch signs in on its own a moment after the start; a refused token shows in its log.
    watch_until = steady_ms() + 90000;
    int64_t next_look = steady_ms() + 1000;

    // 5. Running: an unexpected exit or a game that stops answering is a crash.
    platform::retroarch::Heartbeat heartbeat{steady_ms()};
    LiveReader live;
    for (;;) {
        HANDLE hs[2] = {m_impl->turn_off_event, ra->process()};
        const DWORD r = WaitForMultipleObjects(2, hs, FALSE, 50);
        if (r == WAIT_OBJECT_0 || m_turn_off) break;
        if (r == WAIT_OBJECT_0 + 1 || ra->process_exited()) {
            PV_LOG("[%s] RetroArch ended by itself (exit code %lu)", instance.c_str(), ra->exit_code());
            return finish(SessionEnd::Crashed, SessionProblem::Exited, "");
        }
        if (watch_log() && steady_ms() >= next_look) {
            next_look = steady_ms() + 1000;
            look_at_log(false);
        }
        if (account && account->achievements()) look_at_live(live, ra->process(), rt.exe, false, account->hardcore);
        if (commands && heartbeat.due(steady_ms())) {
            const bool answered = commands->status();
            if (!m_turn_off && !heartbeat.record(steady_ms(), answered, kHeartbeatSilenceMs))
                return finish(SessionEnd::Crashed, SessionProblem::NoHeartbeat, "GET_STATUS timed out");
        }
        if (commands && !m_turn_off) {
            std::optional<std::pair<uint32_t, uint32_t>> span;
            {
                std::lock_guard<std::mutex> lock(m_read_mutex);
                span = std::exchange(m_read_wanted, std::nullopt);
            }
            if (span) {
                std::vector<uint8_t> bytes;
                if (!commands->read(span->first, span->second, &bytes, kReadTimeoutMs)) bytes.clear();
                std::lock_guard<std::mutex> lock(m_read_mutex);
                m_last_read.address = span->first;
                m_last_read.bytes = std::move(bytes);
                m_last_read.sequence = ++m_read_sequence;
            }
        }
    }

    // 6. Turn off: RetroArch quits (writing the save), then the save is stored. Killed only after the limit.
    m_phase = SessionPhase::Saving;
    m_fast = false; // it quits; the next start is at 1x
    m_fast_ratio = 1;
    // The partner is an empty port from now on; this game's port stays open until it has quit,
    // so its connect never meets a closed port while it saves.
    if (m_settings.relay) m_settings.relay->unplug_game(m_settings.link_id);
    const OffTimes times = off_times(false, m_closing);
    const int64_t t0 = steady_ms();
    bool exited = false;
    DWORD code = 0;
    {
        std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
        m_impl->commands.reset();
    }
    // Only what RetroArch logs from the turn off on counts as its quit (never an older line).
    const fs::path ra_log = session_log_file(session_dir);
    uintmax_t quit_from = 0;
    {
        std::error_code ec;
        quit_from = fs::file_size(ra_log, ec);
        if (ec) quit_from = 0;
    }
    auto quit_log = [&] { return log_since(ra_log, quit_from, 64 * 1024); };
    if (commands && !m_kill && !ra->process_exited()) {
        const bool answered = commands->request_save_and_status();
        PV_LOG("[%s] SAVE_FILES before WM_CLOSE: %s", instance.c_str(), answered ? "status received" : "no status");
    }
    if (!m_kill && ra->request_close()) {
        // Past the usual limit a game is waited for while it still works (its log or its save file
        // changing, or its log showing the save written and the game unloading), up to the extra
        // time; one that shows nothing is given up on (killed, its working copy set aside).
        struct Stamp {
            uintmax_t log_size = 0, save_size = 0;
            fs::file_time_type save_time{};
            bool operator!=(const Stamp& o) const { return log_size != o.log_size || save_size != o.save_size || save_time != o.save_time; }
        };
        auto stamp_now = [&] {
            Stamp st;
            std::error_code ec;
            st.log_size = fs::file_size(ra_log, ec);
            if (ec) st.log_size = 0;
            st.save_size = fs::file_size(working, ec);
            if (ec) st.save_size = 0;
            st.save_time = fs::last_write_time(working, ec);
            if (ec) st.save_time = {};
            return st;
        };
        Stamp last = stamp_now();
        uintmax_t logged_size = last.log_size;
        int64_t last_work = -1, next_look = t0 + 100;
        bool past_save = false, told = false;
        for (;;) {
            if (ra->wait_exit(10, &code, m_impl->kill_event)) {
                exited = ra->process_exited();
                break;
            }
            const int64_t now = steady_ms();
            if (now >= next_look) {
                next_look = now + 100;
                const Stamp st = stamp_now();
                if (st != last) {
                    last_work = now;
                    last = st;
                }
                // Its log is read on every look past the usual limit (its size may not show a write
                // while RetroArch holds it open), and at each change before.
                if (st.log_size != logged_size || now - t0 >= (int64_t)times.flush + times.exit) {
                    logged_size = st.log_size;
                    past_save = quit_log_past_save(quit_log());
                }
            }
            QuitSigns signs;
            signs.elapsed_ms = now - t0;
            signs.since_work_ms = last_work < 0 ? -1 : now - last_work;
            signs.past_save = past_save;
            signs.kill_asked = m_kill;
            signs.hurry = m_hurry;
            if (quit_wait(times, signs) == QuitWait::GiveUp) break;
            if (!told && signs.elapsed_ms >= (int64_t)times.flush + times.exit) {
                told = true;
                PV_LOG("[%s] still quitting after %lld ms (%s): waited for", instance.c_str(), (long long)signs.elapsed_ms,
                       past_save ? "its save is written, it is unloading" : "its log or its save is still changing");
            }
        }
        // One last look: a game that ended right as the wait gave up is not killed.
        if (!exited && !m_kill && ra->wait_exit(0, &code, nullptr)) exited = ra->process_exited();
        past_save = quit_log_past_save(quit_log());
        PV_LOG("[%s] %s after %lld ms: work seen while quitting %s, its log past its save %s", instance.c_str(),
               exited ? "ended" : m_kill ? "ended without waiting" : "given up on", (long long)(steady_ms() - t0),
               last_work >= 0 ? "yes" : "no", past_save ? "yes" : "no");
    }
    if (exited && exit_allows_commit(true, code) && netplay != NetplayRole::None) {
        // A linked game: the save is in the file RetroArch's log names last (a netplay client may
        // have been kept in saves\.netplay\). Copied over the working copy before the commit.
        const std::string named = save_file_in_log(platform::read_text(session_log_file(session_dir)));
        const fs::path real = named.empty() ? fs::path() : platform::path_from_utf8(named);
        std::error_code ec;
        if (!real.empty() && real.lexically_normal() != working.lexically_normal() && fs::is_regular_file(real, ec)) {
            fs::copy_file(real, working, fs::copy_options::overwrite_existing, ec);
            PV_LOG("[%s] save taken from %s%s", instance.c_str(), named.c_str(), ec ? (": " + ec.message()).c_str() : "");
        } else {
            PV_LOG("[%s] save in the working copy (RetroArch's log names %s)", instance.c_str(), named.empty() ? "none" : "it");
        }
    }
    if (exited && exit_allows_commit(true, code)) {
        const CommitResult c = saves->commit();
        out.committed = c.ok;
        out.commit_error = c.error;
        out.failed_save = c.failed_save;
        out.not_restored = c.not_restored;
        PV_LOG("[%s] quit cleanly %lld ms after turn off", instance.c_str(), (long long)(steady_ms() - t0));
        return finish(turn_off_end(true, !c.ok), SessionProblem::None, "");
    }
    PV_LOG("[%s] %s", instance.c_str(),
           exited ? "RetroArch quit with an error" : m_kill ? "ended without waiting" : "RetroArch did not quit in time");
    // RetroArch is killed now: an unlock it had not sent yet is lost (the player asks for it by hand).
    if (!exited && account && account->achievements())
        PV_LOG("[%s] RetroArch killed with achievements on: an unlock not yet sent may need a manual unlock request",
               instance.c_str());
    if (exited) {
        out.has_exit_code = true;
        out.exit_code = code;
    }
    return finish(turn_off_end(false, false), SessionProblem::ExitFailed, "");
}

// A GameCube game in the official Dolphin: the session's user folder (-u) with every config,
// the game's memory card file and, in port 2, a Game Boy Advance with a copy of a Gen 3 save and
// the player's BIOS; Dolphin started minimised with the disc read in place; its windows over the TV
// and the Game Boy Advance screen once the game runs; at the end WM_CLOSE (Dolphin writes the memory
// card and the Game Boy Advance save as it stops), then both saves are stored together, or set
// aside. The account goes only into the session's RetroAchievements.ini. Dolphin reads it once, as
// it starts, so it leaves the file as soon as the game runs; Dolphin writes the file back with the
// account whenever it saves its settings, so it is taken out again after each such write, and once
// more after Dolphin has ended (with any log). A killed app takes Dolphin with it (its job), and the
// next start scrubs what was left.
void Session::dolphin_worker() {
    const InstalledGame& g = m_settings.game;
    const RuntimeGame& rt = *m_settings.runtime;
    std::optional<SessionAccount> account = rt.account;
    if (account && (rt.force_mute || account->inert)) account.reset(); // checks never sign in
    const std::string token = account ? account->token : std::string();
    auto still_signed_in = [&] { return !rt.account_live || rt.account_live->load(); };
    const std::string& save_id = m_settings.save_id;
    SessionOutcome out;
    out.paks = (int)m_settings.paks.size();
    fs::path session_dir;
    std::unique_ptr<SessionSaves> saves;
    std::string err;
    const std::string instance = claim_instance_id(g.game.id);
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_instance_id = instance;
    }
    std::string disc_id = g.disc_id;
    if (disc_id.size() != 6 && !g.game.discs.empty()) disc_id = g.game.discs[0].disc_id;
    fs::path memcard, working;
    std::vector<uint8_t> gci_before; // the working copy as the session began (empty: none)
    bool gci_taken = false, keep_dir = false, ran = false;

    // However Dolphin ended, the memory card file it wrote becomes the working copy before anything
    // is stored, set aside or removed. A copy that fails keeps the session folder (it holds the file).
    auto take_gci = [&](std::string* why) {
        if (gci_taken || !saves || !saves->is_open() || memcard.empty()) return true;
        gci_taken = true;
        const dolphin::GciAdoption a = dolphin::adopt_gci(memcard, disc_id, working, gci_before);
        using R = dolphin::GciAdoption::Result;
        if (a.result == R::Adopted) PV_LOG("[%s] memory card file %s taken", instance.c_str(), path_utf8(a.from.filename()).c_str());
        if (a.result != R::Failed) return true;
        PV_LOG("[%s] %s", instance.c_str(), a.error.c_str());
        keep_dir = true;
        if (why) *why = a.error;
        return false;
    };

    auto finish = [&](SessionEnd end, SessionProblem problem, const std::string& technical) {
        out.end = end;
        out.problem = problem;
        out.technical = technical;
        std::unique_ptr<platform::DolphinProcess> dead;
        {
            std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
            dead = std::move(m_impl->dolphin);
        }
        if (dead) {
            if (!dead->process_exited()) dead->kill();
            if (!out.has_exit_code && dead->process_exited()) {
                out.has_exit_code = true;
                out.exit_code = dead->exit_code();
            }
            dead->close();
            dead.reset();
        }
        std::string gci_err;
        if (!take_gci(&gci_err) && out.commit_error.empty()) out.commit_error = gci_err;
        if (saves && saves->is_open() && (keep_dir || dolphin_set_aside(end, ran, saves->changed()))) {
            out.set_aside = saves->set_aside();
            out.quarantine_error = saves->error();
        }
        // Left half stored: the folder and its copies stay as they are for the next start.
        out.store_waiting = saves && saves->waiting();
        if (saves) saves->close();
        std::error_code ec;
        if (!session_dir.empty()) {
            // Dolphin has ended: the account leaves its RetroAchievements.ini (and any log) now.
            std::string scrub_err;
            const bool scrubbed = cheevos::scrub_session_dir(session_dir, token, true, &scrub_err);
            if (!scrubbed) PV_LOG("[%s] session folder not scrubbed: %s", instance.c_str(), scrub_err.c_str());
            const bool keep = keep_dir || !out.quarantine_error.empty();
            bool removed = true;
            if (out.store_waiting) {
                removed = false;
                PV_LOG("[%s] session folder kept in place: its saves finish storing at the next start", instance.c_str());
            } else if (dolphin_remove_folder(scrubbed, keep)) {
                fs::remove_all(session_dir, ec);
                removed = !ec;
                if (ec) PV_LOG("[%s] session folder not removed: %s", instance.c_str(), ec.message().c_str());
            } else if (keep) {
                fs::path kept = session_dir;
                kept += "-" + platform::timestamp_compact();
                fs::rename(session_dir, kept, ec);
                if (!ec && !out.quarantine_error.empty()) out.quarantine_error += "; kept in " + path_utf8(kept);
                if (!ec) PV_LOG("[%s] session folder kept in %s", instance.c_str(), path_utf8(kept).c_str());
            } else {
                PV_LOG("[%s] session folder kept for the scrub at the next start", instance.c_str());
            }
            if (dolphin_achievements_ended(!token.empty(), scrubbed, removed)) m_ra_note = AchievementsNote::Ended;
        }
        for (const SetAside& s : out.set_aside)
            PV_LOG("[%s] save '%s' set aside at %s", instance.c_str(), s.save_id.c_str(), path_utf8(s.file).c_str());
        PV_LOG("[%s] session ended (%d, problem %d), committed=%d%s%s%s", instance.c_str(), (int)end, (int)problem,
               out.committed ? 1 : 0, technical.empty() ? "" : (": " + technical).c_str(),
               out.commit_error.empty() ? "" : ("; commit: " + out.commit_error).c_str(),
               out.quarantine_error.empty() ? "" : ("; " + out.quarantine_error).c_str());
        if (!out.store_waiting) release_instance_id(instance); // its folder is kept: the next start takes another
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_outcome = out;
        }
        m_phase = SessionPhase::Ended;
    };

    // 1. The disc, read in place, and Dolphin.
    std::error_code ec;
    if (g.source.file.empty() || !fs::is_regular_file(g.source.file, ec)) {
        out.rom_problem = true;
        return finish(SessionEnd::BootFailed, SessionProblem::RomMissing, path_utf8(g.source.file));
    }
    if (rt.dolphin.empty() || !fs::is_regular_file(rt.dolphin, ec))
        return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed, "the game runtime has no Dolphin: " + path_utf8(rt.dolphin));
    // Dolphin reads a disc only as a file of its own (a zipped Game Boy Advance ROM is fine: Dolphin
    // opens .zip ROMs through minizip).
    if (!g.source.inner.empty()) {
        out.rom_problem = true;
        return finish(SessionEnd::BootFailed, SessionProblem::RomMissing,
                      "a GameCube disc inside a .zip (" + path_utf8(g.source.file.filename()) + "): unzip it to play it");
    }
    if (m_settings.paks.size() > 1 || (!m_settings.paks.empty() && m_settings.paks[0].port != dolphin::kGbaPort))
        return finish(SessionEnd::BootFailed, SessionProblem::SavePrepareFailed, "a GameCube game takes one Game Boy Advance, in port 2");
    const PakCart* cart = m_settings.paks.empty() ? nullptr : &m_settings.paks[0];
    if (cart && (cart->source.file.empty() || !fs::is_regular_file(cart->source.file, ec))) {
        out.rom_problem = true;
        return finish(SessionEnd::BootFailed, SessionProblem::RomMissing, path_utf8(cart->source.file));
    }

    // 2. The session folder: Dolphin's user folder with its configs, the memory card file, the
    // Game Boy Advance save and BIOS.
    if (!clear_session_slot(m_library, g.game.id, instance, &err))
        return finish(SessionEnd::BootFailed, SessionProblem::SavePrepareFailed, err);
    session_dir = m_library.paths().sessions() / platform::path_from_utf8(instance);
    fs::create_directories(session_dir, ec);
    if (ec) return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed, path_utf8(session_dir) + ": " + ec.message());
    dolphin::SessionConfig cfg;
    cfg.user = session_dir / "User";
    // The memory card file keeps the name Dolphin gives it, so Dolphin writes the same file back.
    memcard = dolphin::memcard_dir(cfg.user);
    std::string card_name = g.game.id + ".gci";
    {
        bool read = false;
        const std::vector<uint8_t> have = platform::read_bytes(m_library.canonical_path(save_id), &read);
        if (read && !dolphin::gci_file_name(have).empty()) card_name = dolphin::gci_file_name(have);
    }
    working = memcard / platform::path_from_utf8(card_name);
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_working = working;
    }
    std::vector<SaveUse> uses{SaveUse{save_id, working, 0}};
    fs::path gba_working;
    if (cart) {
        gba_working = dolphin::gba_saves_dir(cfg.user) / platform::path_from_utf8(dolphin::gba_save_name(cart->source.file));
        uses.push_back(SaveUse{cart->save_id, gba_working, 0});
    }
    fs::create_directories(memcard, ec);
    fs::create_directories(dolphin::gba_saves_dir(cfg.user), ec);
    saves = std::make_unique<SessionSaves>(m_library, instance, uses);
    const SessionSaves::Open opened = saves->open();
    out.backup_error = saves->backup_error();
    out.failed_save = saves->problem_save();
    if (opened == SessionSaves::Open::InUse) return finish(SessionEnd::BootFailed, SessionProblem::SaveInUse, saves->problem_save());
    if (opened == SessionSaves::Open::Failed && saves->locks_not_recorded())
        return finish(SessionEnd::BootFailed, SessionProblem::SaveNotRecorded, saves->error());
    if (opened == SessionSaves::Open::Failed && saves->save_waiting())
        return finish(SessionEnd::BootFailed, SessionProblem::SaveWaiting, saves->problem_save());
    if (opened != SessionSaves::Open::Ok) return finish(SessionEnd::BootFailed, SessionProblem::SavePrepareFailed, saves->error());
    if (fs::exists(working, ec)) {
        bool read = false;
        gci_before = platform::read_bytes(working, &read);
        if (!read) return finish(SessionEnd::BootFailed, SessionProblem::SavePrepareFailed, "cannot read " + path_utf8(working));
    }
    if (cart && !fs::is_regular_file(gba_working, ec))
        return finish(SessionEnd::BootFailed, SessionProblem::SavePrepareFailed,
                      "the copy of save '" + cart->save_id + "' is not in " + path_utf8(gba_working.parent_path()));
    PV_LOG("[%s] memory card file %s%s", instance.c_str(), card_name.c_str(), fs::exists(working, ec) ? "" : " (none yet)");
    if (cart) {
        // The player's BIOS, checked by its hash, into the session (Dolphin reads it from there).
        std::vector<uint8_t> bios;
        if (m_settings.gba_bios.file.empty() || !read_rom(m_settings.gba_bios, &bios, &err))
            return finish(SessionEnd::BootFailed, SessionProblem::NoBios, m_settings.gba_bios.file.empty() ? "no Game Boy Advance BIOS" : err);
        if (!platform::write_file_atomic(dolphin::gba_bios_file(cfg.user), bios.data(), bios.size(), &err))
            return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed, err);
        cfg.gba = dolphin::GbaSlot{cart->source.file, dolphin::Rect{rt.gba_x, rt.gba_y, rt.gba_width, rt.gba_height}};
        PV_LOG("[%s] port 2: Game Boy Advance with %s (save %s as %s)", instance.c_str(), path_utf8(cart->source.file.filename()).c_str(),
               cart->save_id.c_str(), path_utf8(gba_working.filename()).c_str());
    }
    cfg.tv = dolphin::Rect{rt.tv_x, rt.tv_y, rt.width, rt.height};
    // Dolphin's own level stays full: Windows' mixer follows the app's volume for its process.
    cfg.volume = rt.force_mute ? 0 : 100;
    cfg.muted = rt.force_mute;
    for (size_t i = 0; i < cfg.keys.size(); i++) cfg.keys[i] = rt.keys[i];
    cfg.controller_index = rt.controller_index;
    if (account && !still_signed_in()) {
        account.reset();
        m_ra_note = AchievementsNote::SignedOut;
    }
    // Only a disc RetroAchievements accepts gets the account: any other plays with achievements off.
    if (account && g.ra_state() != DiscRa::Accepted) {
        const bool unknown = g.ra_state() == DiscRa::Unknown;
        PV_LOG("[%s] achievements off: %s", instance.c_str(),
               unknown ? "this disc's hash could not be computed" : ("RetroAchievements does not accept this disc (" + g.ra_hash + ")").c_str());
        account.reset();
        m_ra_note = unknown ? AchievementsNote::OffNoHash : AchievementsNote::OffForDisc;
    }
    cfg.account = account;
    PV_LOG("[%s] %s", instance.c_str(),
           account ? (account->hardcore ? "achievements on (hardcore)" : "achievements on (casual)") : "achievements off");
    if (!dolphin::write_session(cfg, &err)) return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed, err);
    if (rt.force_mute && cheevos::config_holds_account(platform::read_text(dolphin::achievements_file(cfg.user))))
        return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed, "a muted run with the account");

    // 3. Dolphin, started minimised; its windows are the host's once the game runs.
    platform::DolphinLaunch launch;
    launch.instance_id = instance;
    launch.exe = rt.dolphin;
    launch.user = cfg.user;
    launch.disc = g.source.file;
    launch.session_dir = session_dir;
    launch.gba = cart != nullptr;
    launch.gba_reset_vk = dolphin::gba_reset_key(cfg);
    launch.owner = (HWND)rt.owner;
    platform::DolphinProcess* dp = nullptr;
    {
        auto proc = std::make_unique<platform::DolphinProcess>(launch);
        dp = proc.get();
        std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
        m_impl->dolphin = std::move(proc);
    }
    if (m_turn_off) return finish(SessionEnd::TurnedOff, SessionProblem::None, "");
    dp->set_audio(m_volume.load(), rt.force_mute || m_muted.load());
    if (!dp->spawn(&err)) return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed, err);
    for (;;) {
        HANDLE hs[2] = {m_impl->turn_off_event, dp->process()};
        const DWORD r = WaitForMultipleObjects(2, hs, FALSE, 20);
        if (r == WAIT_OBJECT_0 || m_turn_off) {
            PV_LOG("[%s] turned off while starting", instance.c_str());
            break; // Dolphin is asked to stop below, like a running game: the memory card may be open
        }
        if (r == WAIT_OBJECT_0 + 1 || dp->process_exited()) return finish(SessionEnd::BootFailed, SessionProblem::Exited, "");
        if (dp->window_ready()) break;
        if (seconds_since_start() * 1000.0 > kDolphinBootTimeoutMs) return finish(SessionEnd::BootFailed, SessionProblem::NoPicture, "");
    }
    bool closed_by_player = false;
    DWORD code = 0;
    if (!m_turn_off) {
        m_has_frame = true;
        ran = true;
        m_phase = SessionPhase::Running;
        PV_LOG("[%s] running after %.2f s", instance.c_str(), seconds_since_start());
        // Dolphin has read its settings: the account leaves them, and again after each write of them.
        std::optional<dolphin::AccountWatch> account_watch;
        if (!token.empty()) account_watch.emplace(cfg.user);
        bool watch_failed = false, watch_told_still = false;
        auto watch_account = [&] {
            if (!account_watch) return;
            std::string watch_err;
            const int64_t now = steady_ms();
            const dolphin::AccountWatch::Look look = account_watch->look(now, &watch_err);
            if (look == dolphin::AccountWatch::Look::Scrubbed)
                PV_LOG("[%s] session config scrubbed%s", instance.c_str(), account_watch->scrubs() > 1 ? " again (Dolphin wrote it back)" : "");
            if (look == dolphin::AccountWatch::Look::Failed && !watch_failed)
                PV_LOG("[%s] session config not scrubbed yet (%s): tried again, more slowly", instance.c_str(), watch_err.c_str());
            if (look == dolphin::AccountWatch::Look::Failed && !watch_told_still && account_watch->failing_ms(now) >= 5000) {
                watch_told_still = true;
                PV_LOG("[%s] session config still not scrubbed after 5 s; tried again, and scrubbed when Dolphin ends", instance.c_str());
            }
            watch_failed = look == dolphin::AccountWatch::Look::Failed;
            if (!watch_failed) watch_told_still = false;
        };
        watch_account();
        LiveReader live;
        // 4. Running: Dolphin ending by itself is the player closing it (exit code 0) or a crash.
        for (;;) {
            HANDLE hs[2] = {m_impl->turn_off_event, dp->process()};
            const DWORD r = WaitForMultipleObjects(2, hs, FALSE, 100);
            watch_account();
            if (account && account->achievements()) look_at_live(live, dp->process(), rt.dolphin, true, account->hardcore);
            if (r == WAIT_OBJECT_0 || m_turn_off) break;
            if (r == WAIT_OBJECT_0 + 1 || dp->process_exited()) {
                code = dp->exit_code();
                PV_LOG("[%s] Dolphin ended by itself (exit code %lu)", instance.c_str(), code);
                if (!dolphin_closed_by_player(code)) {
                    out.has_exit_code = true;
                    out.exit_code = code;
                    return finish(SessionEnd::Crashed, SessionProblem::Exited, "");
                }
                closed_by_player = true;
                break;
            }
        }
    }

    // 5. Turn off: Dolphin stops (writing the memory card and the Game Boy Advance save) and exits;
    // then both saves are stored together. Killed only after the limit.
    m_phase = SessionPhase::Saving;
    const int64_t t0 = steady_ms();
    bool exited = closed_by_player;
    if (!closed_by_player && !m_kill && dp->request_close()) {
        const int64_t t1 = steady_ms(); // the wait for a render window that was not there yet is not counted
        for (;;) {
            if (dp->wait_exit(10, &code, m_impl->kill_event)) {
                exited = dp->process_exited();
                break;
            }
            if (m_kill || steady_ms() - t1 >= kDolphinCloseMs) break;
        }
    }
    if (exited && exit_allows_commit(true, code)) {
        // The game's memory card file, under the name Dolphin gave it, becomes the working copy;
        // it is stored only when it is a whole file of this disc.
        std::string why;
        bool ok = take_gci(&why);
        if (ok && saves->changed() && fs::exists(working, ec)) {
            bool read = false;
            const std::vector<uint8_t> data = platform::read_bytes(working, &read);
            if (!read || !dolphin::gci_fits_disc(data, disc_id)) {
                ok = false;
                why = path_utf8(working.filename()) + " is not a whole memory card file of " + disc_id;
            }
        }
        if (!ok) {
            out.commit_error = why;
            PV_LOG("[%s] saves not stored: %s", instance.c_str(), why.c_str());
            return finish(turn_off_end(true, true), SessionProblem::None, "");
        }
        const CommitResult c = saves->commit();
        out.committed = c.ok;
        out.commit_error = c.error;
        out.failed_save = c.failed_save;
        out.not_restored = c.not_restored;
        if (closed_by_player) PV_LOG("[%s] Dolphin closed by the player", instance.c_str());
        else PV_LOG("[%s] Dolphin quit cleanly %lld ms after turn off", instance.c_str(), (long long)(steady_ms() - t0));
        return finish(turn_off_end(true, !c.ok), SessionProblem::None, "");
    }
    PV_LOG("[%s] %s", instance.c_str(), exited ? "Dolphin quit with an error" : m_kill ? "ended without waiting" : "Dolphin did not quit in time");
    if (exited) {
        out.has_exit_code = true;
        out.exit_code = code;
    }
    return finish(turn_off_end(false, false), SessionProblem::ExitFailed, "");
}

} // namespace pv::app
