#include "Session.hpp"

#include <chrono>
#include <shared_mutex>

#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "../platform/SpokeProcess.hpp"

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

} // namespace

struct Session::Impl {
    HANDLE turn_off_event = NULL; // manual reset: cancels boot waits
    HANDLE kill_event = NULL;     // manual reset: cancels the save wait too
    HANDLE wake_event = NULL;     // auto reset: pad or volume changed
    std::mutex proc_mutex;        // guards proc for take_frame()
    std::unique_ptr<SpokeProcess> proc;
    std::shared_ptr<SessionPort> port; // guarded by proc_mutex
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
    if (changed) SetEvent(m_impl->wake_event);
}

double Session::seconds_since_start() const { return (double)(steady_ms() - m_start_ms.load()) / 1000.0; }

bool Session::take_frame(Frame& out, uint64_t after_sequence) {
    std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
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
    {
        std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
        port = m_impl->port;
    }
    return port && port->read_ram(cart_ram, address, length, out);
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
    const InstalledGame& g = m_settings.game;
    const std::string& save_id = m_settings.save_id;
    SessionOutcome out;
    fs::path session_dir, working;
    bool locked = false;
    std::string err;

    LinkBroker* const links = m_settings.links;
    const uint64_t link_id = m_settings.link_id;

    auto finish = [&](SessionEnd end, SessionProblem problem, const std::string& technical) {
        // The other game loses its cable first: it must not wait for this one.
        if (links) links->gone(link_id);
        out.end = end;
        out.problem = problem;
        out.technical = technical;
        const bool keep =
            locked && should_quarantine(end, end == SessionEnd::BootFailed &&
                                                 m_library.differs_from_canonical(save_id, working));
        if (keep) out.quarantined = m_library.quarantine(save_id, m_instance_id, working, &out.quarantine_error);
        {
            std::unique_ptr<SpokeProcess> dead;
            if (m_impl->proc) m_impl->proc->kill();
            if (m_impl->port) m_impl->port->close();
            std::lock_guard<std::mutex> lock(m_impl->proc_mutex);
            m_impl->port.reset();
            dead = std::move(m_impl->proc);
            // dead closes here: threads joined, handles closed.
        }
        if (locked) m_library.release(save_id);
        // If the copy had to be kept but could not be moved, the session folder
        // still holds the only copy: leave it in place.
        std::error_code ec;
        if (!session_dir.empty() && !(keep && out.quarantined.empty())) fs::remove_all(session_dir, ec);
        PV_LOG("[%s] session ended (%d, problem %d), committed=%d%s%s%s%s", m_instance_id.c_str(), (int)end,
               (int)problem, out.committed ? 1 : 0, technical.empty() ? "" : (": " + technical).c_str(),
               out.commit_error.empty() ? "" : ("; commit: " + out.commit_error).c_str(),
               out.quarantined.empty() ? "" : ("; set aside at " + path_utf8(out.quarantined)).c_str(),
               out.quarantine_error.empty() ? "" : ("; " + out.quarantine_error).c_str());
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_outcome = out;
        }
        m_phase = SessionPhase::Ended;
    };

    // 1. Pick a free instance id and create its IPC objects before spawning.
    platform::SpokeLaunch launch;
    launch.game_id = g.game.id;
    launch.exe = g.exe;
    launch.install_dir = g.install_dir;
    std::unique_ptr<SpokeProcess> proc;
    for (int n = 1; n <= 4 && !proc; n++) {
        launch.instance_id = g.game.id + "-" + std::to_string(n);
        fs::path dir = m_library.paths().sessions() / platform::path_from_utf8(launch.instance_id);
        launch.rom = dir / platform::path_from_utf8(g.game.rom_file);
        launch.save = dir / platform::path_from_utf8(g.game.id + ".sav");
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
    session_dir = launch.save.parent_path();
    working = launch.save;
    std::error_code ec;
    fs::remove_all(session_dir, ec);
    fs::create_directories(session_dir, ec);
    const fs::path& rom_src = g.rom;
    if (!fs::copy_file(rom_src, launch.rom, fs::copy_options::overwrite_existing, ec)) {
        out.rom_problem = true;
        return finish(SessionEnd::BootFailed, SessionProblem::RomMissing, path_utf8(rom_src) + " (" + ec.message() + ")");
    }
    if (!m_library.acquire(save_id, m_instance_id, working))
        return finish(SessionEnd::BootFailed, SessionProblem::SaveInUse, save_id);
    locked = true;
    // A backup failure never blocks the game: it is logged and reported in Details.
    if (!m_library.backup_before_session(save_id, &out.backup_error)) {
        if (out.backup_error.empty()) out.backup_error = "unknown error";
        PV_LOG("[%s] backup of save '%s' failed: %s", m_instance_id.c_str(), save_id.c_str(), out.backup_error.c_str());
    } else {
        out.backup_error.clear();
    }
    if (!m_library.prepare_working_copy(save_id, working, &err))
        return finish(SessionEnd::BootFailed, SessionProblem::SavePrepareFailed, err);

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
    bool closing = m_closing;
    DWORD flush_ms = closing ? 900 : 3000, exit_ms = closing ? 900 : 2000;
    bool commit_failed = false;
    auto commit = [&]() {
        std::string cerr;
        if (m_library.commit(save_id, working, &cerr)) {
            out.committed = true;
            commit_failed = false;
            out.commit_error.clear();
        } else {
            commit_failed = true;
            out.commit_error = cerr;
        }
    };
    if (!m_kill) {
        uint32_t status = 0xFFFFFFFFu;
        SpokeResult fr = sp.save_flush(1, flush_ms, m_impl->kill_event, &status);
        if (flush_allows_commit(fr == SpokeResult::Ok, status)) {
            commit();
        } else {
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
        while (!(exited = sp.wait_exit(10, &code)) && steady_ms() - t0 < (int64_t)exit_ms) {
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
        }
        return finish(turn_off_end(clean, commit_failed), clean ? SessionProblem::None : SessionProblem::ExitFailed, "");
    }
    return finish(turn_off_end(false, commit_failed), SessionProblem::ExitFailed, "");
}

} // namespace pv::app
