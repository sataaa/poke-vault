#include "Session.hpp"

#include "Achievements.hpp"

#include "CableRelay.hpp"
#include "../platform/LinkRelay.hpp"

#include <chrono>
#include <fstream>
#include <set>
#include <shared_mutex>

#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "../platform/RetroArchCommands.hpp"
#include "../platform/RetroArchProcess.hpp"
#include "../platform/SpokeProcess.hpp"
#include "../platform/Win32Util.hpp"
#include "FirewallSetup.hpp"
#include "N64Stage.hpp"
#include "RetroArchConfig.hpp"
#include "TransferPak.hpp"

namespace pv::app {

using platform::path_utf8;
using platform::SpokeProcess;
using platform::SpokeResult;

namespace {

int64_t steady_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

// The game's link port as the broker sees it. Other sessions' threads write
// through it, so it outlives the process object: close() cuts the two apart.
class SessionPort : public LinkPort {
public:
    SessionPort(SpokeProcess* proc, HANDLE wake_event) : m_proc(proc) {
        // Its own handle: the broker may still hold the port when the session is gone.
        DuplicateHandle(GetCurrentProcess(), wake_event, GetCurrentProcess(), &m_wake, 0, FALSE, DUPLICATE_SAME_ACCESS);
    }
    ~SessionPort() override {
        if (m_wake) CloseHandle(m_wake);
    }
    bool attach(int role) override {
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        return m_proc && m_proc->send_link_attach(role);
    }
    bool detach() override {
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        return m_proc && m_proc->send_link_detach();
    }
    bool send(const LinkPacket& packet) override {
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        return m_proc && m_proc->send_link_packet(packet);
    }
    void wake() override {
        if (m_wake) SetEvent(m_wake);
    }
    bool read_ram(bool cart_ram, uint32_t address, uint32_t length, std::vector<uint8_t>* out) {
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        return m_proc && m_proc->read_ram(cart_ram, address, length, 3000, out);
    }
    // After this no thread uses the process object through the port.
    void close() {
        std::unique_lock<std::shared_mutex> lock(m_mutex);
        m_proc = nullptr;
    }

private:
    std::shared_mutex m_mutex;
    SpokeProcess* m_proc;
    HANDLE m_wake = NULL;
};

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

} // namespace

struct Session::Impl {
    HANDLE turn_off_event = NULL; // manual reset: cancels boot waits
    HANDLE kill_event = NULL;     // manual reset: cancels the save wait too
    HANDLE wake_event = NULL;     // auto reset: pad or volume changed
    std::mutex proc_mutex;        // guards proc for take_frame()
    std::unique_ptr<SpokeProcess> proc;
    std::shared_ptr<SessionPort> port; // guarded by proc_mutex
    std::shared_ptr<platform::RetroArchCommands> commands; // guarded by proc_mutex
    std::unique_ptr<platform::RetroArchProcess> ra; // a game in the game runtime
};

Session::Session(SaveLibrary& library, SessionSettings settings)
    : m_library(library), m_settings(std::move(settings)), m_impl(std::make_unique<Impl>()) {
    m_volume = m_settings.volume;
    m_muted = m_settings.muted;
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

void Session::request_kill() {
    m_kill = true;
    m_turn_off = true;
    SetEvent(m_impl->kill_event);
    SetEvent(m_impl->turn_off_event);
    SetEvent(m_impl->wake_event);
}

void Session::set_pad(uint32_t buttons) {
    platform::pad::Ports ports = platform::pad::initial_ports();
    ports[0].buttons = buttons;
    set_ports(ports);
}

void Session::set_ports(const platform::pad::Ports& ports) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_ports == ports) return;
        m_ports = ports;
    }
    SetEvent(m_impl->wake_event);
}

bool Session::rumble(int port) const {
    std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
    return m_impl->proc && m_phase.load() == SessionPhase::Running && m_impl->proc->rumble(port);
}

void Session::set_volume(int percent, bool muted) {
    bool changed = m_volume.exchange(percent) != percent;
    changed = (m_muted.exchange(muted) != muted) || changed;
    if (!changed) return;
    if (on_runtime()) {
        std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
        if (m_impl->ra) m_impl->ra->set_audio(percent, muted);
    }
    SetEvent(m_impl->wake_event);
}

double Session::seconds_since_start() const { return (double)(steady_ms() - m_start_ms.load()) / 1000.0; }

void Session::place_window(int x, int y, int width, int height, int layout_width, int layout_height, bool visible) {
    std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
    if (!m_impl->ra) return;
    platform::GamePlacement p;
    p.client = RECT{x, y, x + width, y + height};
    p.layout_size = SIZE{layout_width, layout_height};
    p.visible = visible;
    m_impl->ra->place(p);
}

void* Session::game_window() const {
    std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
    return m_impl->ra ? m_impl->ra->window() : nullptr;
}

bool Session::window_shown() const {
    std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
    return m_impl->ra && m_impl->ra->window_shown();
}

bool Session::take_frame(Frame& out, uint64_t after_sequence) {
    std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
    if (m_impl->ra) { // stills of the game window: drawn under it, and in its place while it is hidden
        platform::GameStill st;
        if (!m_impl->ra->take_still(st, after_sequence)) return false;
        out.width = st.width;
        out.height = st.height;
        out.sequence = st.sequence;
        out.rgba = std::move(st.rgba);
        return true;
    }
    if (!m_impl->proc) return false;
    platform::FrameCopy fc;
    if (!m_impl->proc->take_frame(fc, after_sequence)) return false;
    out.width = fc.width;
    out.height = fc.height;
    out.sequence = fc.sequence;
    out.rgba = std::move(fc.rgba);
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

bool Session::read_ram(bool cart_ram, uint32_t address, uint32_t length, std::vector<uint8_t>* out) {
    std::shared_ptr<SessionPort> port;
    std::shared_ptr<platform::RetroArchCommands> commands;
    {
        std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
        port = m_impl->port;
        commands = m_impl->commands;
    }
    if (commands) return !cart_ram && commands->read(address, length, out);
    return port && port->read_ram(cart_ram, address, length, out);
}

void Session::request_read(uint32_t address, uint32_t length) {
    std::lock_guard<std::mutex> lock(m_read_mutex);
    m_read_wanted = std::make_pair(address, length);
}

Session::MemoryRead Session::last_read() const {
    std::lock_guard<std::mutex> lock(m_read_mutex);
    return m_last_read;
}

int Session::closing_budget_ms() const {
    return app::closing_budget_ms(has_own_save(game_id()), (int)m_settings.paks.size());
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
    if (m_settings.runtime) return runtime_worker();
    const InstalledGame& g = m_settings.game;
    const std::string& save_id = m_settings.save_id;
    SessionOutcome out;
    out.paks = (int)m_settings.paks.size();
    fs::path session_dir;
    std::unique_ptr<SessionSaves> saves;
    std::string err;

    LinkBroker* const links = m_settings.links;
    const uint64_t link_id = m_settings.link_id;

    auto finish = [&](SessionEnd end, SessionProblem problem, const std::string& technical) {
        // The other game loses its cable first: it must not wait for this one.
        if (links) links->gone(link_id);
        out.end = end;
        out.problem = problem;
        out.technical = technical;
        // The game must not write a copy that is being moved.
        if (m_impl->proc) m_impl->proc->kill();
        if (saves && saves->is_open() && should_quarantine(end, end == SessionEnd::BootFailed && saves->changed())) {
            out.set_aside = saves->set_aside();
            out.quarantine_error = saves->error();
        }
        {
            std::unique_ptr<SpokeProcess> dead;
            if (m_impl->port) m_impl->port->close();
            std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
            m_impl->port.reset();
            dead = std::move(m_impl->proc);
            // dead closes here: threads joined, handles closed.
        }
        if (saves) saves->close();
        // If a copy had to be kept but could not be moved, the session folder still holds
        // the only one: it stays, under a name that no later session uses.
        std::error_code ec;
        if (!session_dir.empty() && out.quarantine_error.empty()) {
            fs::remove_all(session_dir, ec);
        } else if (!session_dir.empty()) {
            fs::path kept = session_dir;
            kept += "-" + platform::timestamp_compact();
            fs::rename(session_dir, kept, ec);
            if (!ec) out.quarantine_error += "; kept in " + path_utf8(kept);
        }
        for (const SetAside& s : out.set_aside)
            PV_LOG("[%s] save '%s' set aside at %s", m_instance_id.c_str(), s.save_id.c_str(), path_utf8(s.file).c_str());
        PV_LOG("[%s] session ended (%d, problem %d), committed=%d%s%s%s", m_instance_id.c_str(), (int)end,
               (int)problem, out.committed ? 1 : 0, technical.empty() ? "" : (": " + technical).c_str(),
               out.commit_error.empty() ? "" : ("; commit: " + out.commit_error).c_str(),
               out.quarantine_error.empty() ? "" : ("; " + out.quarantine_error).c_str());
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_outcome = out;
        }
        m_phase = SessionPhase::Ended;
    };

    // A Transfer Pak cartridge on a build is read from that build's own copy of its ROM.
    for (const PakCart& c : m_settings.paks)
        if (c.rom.empty()) {
            out.rom_problem = true;
            return finish(SessionEnd::BootFailed, SessionProblem::RomMissing, "no build of " + c.game_id + " to read its ROM from");
        }
    // 1. Pick a free instance id and create its IPC objects before spawning.
    platform::SpokeLaunch launch;
    launch.game_id = g.game.id;
    launch.exe = g.exe;
    launch.install_dir = g.install_dir;
    std::vector<SaveUse> uses;
    std::unique_ptr<SpokeProcess> proc;
    for (int n = 1; n <= 4 && !proc; n++) {
        launch.instance_id = g.game.id + "-" + std::to_string(n);
        fs::path dir = m_library.paths().sessions() / platform::path_from_utf8(launch.instance_id);
        launch.rom = dir / platform::path_from_utf8(g.game.rom_file);
        launch.save = dir / platform::path_from_utf8(g.game.id + ".sav");
        uses = {SaveUse{save_id, launch.save, 0}};
        launch.environment = pak::load(m_settings.paks, dir, &uses);
        auto p = std::make_unique<SpokeProcess>(launch);
        std::string e;
        if (p->create_ipc(&e)) {
            proc = std::move(p);
        } else {
            PV_LOG("[%s] IPC objects unavailable: %s", launch.instance_id.c_str(), e.c_str());
            err = e;
        }
    }
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_instance_id = launch.instance_id;
    }
    if (!proc) return finish(SessionEnd::BootFailed, SessionProblem::NoConnectionObjects, err);
    {
        std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
        m_impl->proc = std::move(proc);
    }

    // 2. Session folder: a copy of the ROM and the save working copy.
    if (!clear_session_slot(m_library, g.game.id, launch.instance_id, &err))
        return finish(SessionEnd::BootFailed, SessionProblem::SavePrepareFailed, err);
    session_dir = launch.save.parent_path();
    std::error_code ec;
    fs::create_directories(session_dir, ec);
    const fs::path& rom_src = g.rom;
    if (!fs::copy_file(rom_src, launch.rom, fs::copy_options::overwrite_existing, ec)) {
        out.rom_problem = true;
        return finish(SessionEnd::BootFailed, SessionProblem::RomMissing, path_utf8(rom_src) + " (" + ec.message() + ")");
    }
    saves = std::make_unique<SessionSaves>(m_library, m_instance_id, uses);
    const SessionSaves::Open opened = saves->open();
    out.backup_error = saves->backup_error(); // reported in Details, the game still starts
    out.failed_save = saves->problem_save();
    if (opened == SessionSaves::Open::InUse)
        return finish(SessionEnd::BootFailed, SessionProblem::SaveInUse, saves->problem_save());
    if (opened != SessionSaves::Open::Ok)
        return finish(SessionEnd::BootFailed, SessionProblem::SavePrepareFailed, saves->error());

    SpokeProcess& sp = *m_impl->proc;
    if (m_settings.log_frame_hash_at) sp.watch_frame_hash(m_settings.log_frame_hash_at);
    auto note_exit = [&]() {
        if (sp.process_exited()) {
            out.has_exit_code = true;
            out.exit_code = sp.exit_code();
        }
    };
    auto note_error = [&](const platform::GameError& ge) {
        out.game_error = ge.code;
        out.game_error_text = ge.text;
        out.rom_problem = ge.rom_problem;
    };

    // 3. Spawn, connect, handshake; each wait can be cancelled by Turn off.
    if (m_turn_off) return finish(SessionEnd::TurnedOff, SessionProblem::None, "");
    if (!sp.spawn(&err)) return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed, err);
    out.game_log = m_library.paths().logs() / platform::path_from_utf8(m_instance_id + ".log");
    auto remaining = [&]() -> DWORD {
        int64_t left = m_start_ms.load() + kBootTimeoutMs - steady_ms();
        return (DWORD)(left > 0 ? left : 0);
    };
    SpokeResult r = sp.connect(remaining(), m_impl->turn_off_event, &err);
    if (r == SpokeResult::Cancelled) return finish(SessionEnd::TurnedOff, SessionProblem::None, "");
    if (r != SpokeResult::Ok) {
        note_exit();
        return finish(SessionEnd::BootFailed, SessionProblem::NoConnect, err);
    }
    r = sp.handshake(remaining(), m_impl->turn_off_event, &err);
    if (r == SpokeResult::Cancelled) return finish(SessionEnd::TurnedOff, SessionProblem::None, "");
    if (r != SpokeResult::Ok) {
        sp.wait_exit(500, nullptr);
        note_exit();
        platform::GameError hge;
        if (sp.last_error(&hge)) note_error(hge);
        return finish(SessionEnd::BootFailed, SessionProblem::HandshakeFailed, err);
    }
    if (links) sp.on_link_packet([links, link_id](const LinkPacket& packet) { links->packet(link_id, packet); });
    {
        auto port = std::make_shared<SessionPort>(&sp, m_impl->wake_event);
        std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
        m_impl->port = std::move(port);
    }
    sp.start_threads();
    int sent_volume = m_volume;
    bool sent_muted = m_muted;
    sp.send_volume(sent_volume, sent_muted);
    platform::pad::Ports sent_ports = platform::pad::initial_ports();

    // 4. Running: forward pad/volume changes and watch the game's health.
    for (;;) {
        HANDLE hs[2] = {m_impl->wake_event, m_impl->turn_off_event};
        WaitForMultipleObjects(2, hs, FALSE, 20);
        if (m_turn_off) break;
        if (!m_has_frame && sp.latest_sequence() > 0) {
            m_has_frame = true;
            m_phase = SessionPhase::Running;
            PV_LOG("[%s] first frame after %.2f s", m_instance_id.c_str(), seconds_since_start());
            if (links) links->ready(link_id, m_impl->port);
        }
        if (links && m_has_frame) links->service(link_id);
        platform::pad::Ports ports;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            ports = m_ports;
        }
        for (int port = 0; port < platform::pad::kPorts; port++)
            if (ports[port] != sent_ports[port] && sp.send_pad(port, ports[port])) sent_ports[port] = ports[port];
        int vol = m_volume;
        bool mute = m_muted;
        if ((vol != sent_volume || mute != sent_muted) && sp.send_volume(vol, mute)) {
            sent_volume = vol;
            sent_muted = mute;
        }
        const SessionEnd bad = m_has_frame ? SessionEnd::Crashed : SessionEnd::BootFailed;
        platform::GameError ge;
        if (sp.fatal_error(&ge)) {
            sp.wait_exit(1000, nullptr);
            note_exit();
            note_error(ge);
            return finish(bad, SessionProblem::GameError, "");
        }
        if (sp.process_exited() || sp.pipe_closed()) {
            sp.wait_exit(300, nullptr);
            note_exit();
            if (sp.last_error(&ge)) note_error(ge);
            return finish(bad, sp.process_exited() ? SessionProblem::Exited : SessionProblem::PipeClosed, "");
        }
        if (sp.ms_since_heartbeat() > kHeartbeatSilenceMs)
            return finish(bad, SessionProblem::NoHeartbeat, "");
        if (!m_has_frame && seconds_since_start() * 1000.0 > kBootTimeoutMs)
            return finish(SessionEnd::BootFailed, SessionProblem::NoPicture, "");
    }

    // 5. Turn off: cable out, SAVE_FLUSH, commit, EXIT; kill only after a timeout.
    m_phase = SessionPhase::Saving;
    if (links) links->gone(link_id); // a game that waits for the other one could not save
    const OffTimes times = off_times(has_own_save(g.game.id), m_closing);
    bool commit_failed = false;
    auto commit = [&]() {
        const CommitResult r = saves->commit();
        if (r.ok) out.committed = true;
        commit_failed = !r.ok;
        out.commit_error = r.error;
        out.failed_save = r.failed_save;
        out.not_restored = r.not_restored;
    };
    if (!m_kill) {
        uint32_t status = 0xFFFFFFFFu;
        SpokeResult fr = sp.save_flush(1, (DWORD)times.flush, m_impl->kill_event, &status);
        const bool flushed = flush_allows_commit(fr == SpokeResult::Ok, status);
        if (commits_after_flush(flushed, out.paks)) commit();
        if (!flushed) {
            PV_LOG("[%s] SAVE_FLUSH %s (status %u)", m_instance_id.c_str(),
                   fr == SpokeResult::Ok ? "failed" : fr == SpokeResult::Cancelled ? "abandoned" : "timed out", status);
        }
    }
    if (!m_kill && !sp.process_exited()) {
        int64_t t0 = steady_ms();
        sp.send_exit();
        HANDLE hs[1] = {m_impl->kill_event};
        DWORD code = 0;
        bool exited = false;
        while (!(exited = sp.wait_exit(10, &code)) && steady_ms() - t0 < (int64_t)times.exit) {
            if (WaitForMultipleObjects(1, hs, FALSE, 0) == WAIT_OBJECT_0) break;
        }
        const bool clean = exit_allows_commit(exited, code);
        if (clean) {
            // The game wrote its save on EXIT; commit that final state. It supersedes the flush commit.
            commit();
            PV_LOG("[%s] exited cleanly %lld ms after EXIT", m_instance_id.c_str(), (long long)(steady_ms() - t0));
        } else {
            PV_LOG("[%s] %s after EXIT", m_instance_id.c_str(), exited ? "exited with an error" : "did not exit");
            if (exited) {
                out.has_exit_code = true;
                out.exit_code = code;
            }
            platform::GameError ge; // such as a save it could not write
            if (sp.last_error(&ge)) note_error(ge);
        }
        return finish(turn_off_end(clean, commit_failed), clean ? SessionProblem::None : SessionProblem::ExitFailed, "");
    }
    return finish(turn_off_end(false, commit_failed), SessionProblem::ExitFailed, "");
}

} // namespace pv::app

namespace pv::app {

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
        if (saves) saves->close();
        std::error_code ec;
        if (!session_dir.empty()) {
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
            // The account leaves every config and log before the folder goes or is kept (RetroArch
            // has ended: a file that cannot be rewritten is removed).
            std::string scrub_err;
            if (!cheevos::scrub_session_dir(session_dir, token, true, &scrub_err))
                PV_LOG("[%s] session folder not scrubbed: %s", instance.c_str(), scrub_err.c_str());
            if (out.quarantine_error.empty()) {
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
        release_instance_id(instance);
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
    const fs::path working = session_save_file(session_dir, content_name);
    PV_LOG("[%s] working copy %s", instance.c_str(), path_utf8(working).c_str());
    // Gold, Silver and Crystal keep their clock in Gambatte's own .rtc beside the working copy.
    uses.push_back(SaveUse{save_id, working, 0, session_clock_file(true)});
    if (n64 && !m_settings.paks.empty()) uses.push_back(SaveUse{m_settings.paks[0].save_id, stage.cart_save, 1});
    saves = std::make_unique<SessionSaves>(m_library, instance, uses);
    if (n64) saves->take_carts_of(g.game.transfer_pak_games);
    const SessionSaves::Open opened = saves->open();
    out.backup_error = saves->backup_error();
    out.failed_save = saves->problem_save();
    if (opened == SessionSaves::Open::InUse)
        return finish(SessionEnd::BootFailed, SessionProblem::SaveInUse, saves->problem_save());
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
        return write_text(config, text, &err);
    };
    const std::string program = path_utf8(rt.exe.lexically_normal());
    // The link cable needs Winsock in RetroArch, which only its command interface starts: a game
    // without a verified block rule has no link port.
    if (m_settings.relay && runtime_link_game(g.game.id)) {
        if (commands_protected(program)) {
            cfg.link_port = m_settings.relay->open_port(m_settings.link_id);
            PV_LOG("[%s] link port %u", instance.c_str(), (unsigned)cfg.link_port);
        } else {
            PV_LOG("[%s] no link port: no verified block rule", instance.c_str());
        }
    }
    if (!write_text(session_core_options_file(session_dir), core_options_cfg(cfg), &err))
        return finish(SessionEnd::BootFailed, SessionProblem::SpawnFailed, err);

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
    const bool watch_sign_in = account && account->achievements();
    const int64_t watch_until = steady_ms() + 90000;
    int64_t next_look = steady_ms() + 1000;

    // 5. Running: an unexpected exit or a game that stops answering is a crash.
    platform::retroarch::Heartbeat heartbeat{steady_ms()};
    for (;;) {
        HANDLE hs[2] = {m_impl->turn_off_event, ra->process()};
        const DWORD r = WaitForMultipleObjects(2, hs, FALSE, 50);
        if (r == WAIT_OBJECT_0 || m_turn_off) break;
        if (r == WAIT_OBJECT_0 + 1 || ra->process_exited()) {
            PV_LOG("[%s] RetroArch ended by itself (exit code %lu)", instance.c_str(), ra->exit_code());
            return finish(SessionEnd::Crashed, SessionProblem::Exited, "");
        }
        if (watch_sign_in && m_ra_note.load() == AchievementsNote::None && steady_ms() >= next_look && steady_ms() < watch_until) {
            next_look = steady_ms() + 1000;
            if (cheevos::login_refused_in_log(platform::read_text(session_log_file(session_dir)))) {
                PV_LOG("[%s] RetroAchievements refused the saved sign-in", instance.c_str());
                m_ra_note = AchievementsNote::Refused;
            }
        }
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
    if (commands && !m_kill && !ra->process_exited()) {
        const bool answered = commands->request_save_and_status();
        PV_LOG("[%s] SAVE_FILES before WM_CLOSE: %s", instance.c_str(), answered ? "status received" : "no status");
    }
    if (!m_kill && ra->request_close()) {
        const int64_t limit = times.flush + times.exit;
        for (;;) {
            if (ra->wait_exit(10, &code, m_impl->kill_event)) {
                exited = ra->process_exited();
                break;
            }
            if (m_kill || steady_ms() - t0 >= limit) break;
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
    if (exited) {
        out.has_exit_code = true;
        out.exit_code = code;
    }
    return finish(turn_off_end(false, false), SessionProblem::ExitFailed, "");
}

} // namespace pv::app
