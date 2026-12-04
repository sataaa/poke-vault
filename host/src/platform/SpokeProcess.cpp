#include "SpokeProcess.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>

#include "Fs.hpp"
#include "GameEnvironment.hpp"
#include "Log.hpp"
#include "PixelConvert.hpp"
#include "Win32Util.hpp"
#include "pvproto.h"

namespace pv::platform {

namespace {

constexpr DWORD kWriteTimeoutMs = 2000;

int64_t steady_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

// Waits on `primary` plus the optional extra handles. Returns the index of the
// signalled handle, or -1 on timeout.
int wait_any(HANDLE primary, HANDLE a, HANDLE b, DWORD timeout_ms) {
    HANDLE hs[3];
    int n = 0;
    hs[n++] = primary;
    if (a) hs[n++] = a;
    if (b) hs[n++] = b;
    DWORD w = WaitForMultipleObjects((DWORD)n, hs, FALSE, timeout_ms);
    if (w >= WAIT_OBJECT_0 && w < WAIT_OBJECT_0 + (DWORD)n) {
        HANDLE got = hs[w - WAIT_OBJECT_0];
        if (got == primary) return 0;
        if (got == a) return 1;
        return 2;
    }
    return -1;
}

} // namespace

SpokeProcess::SpokeProcess(SpokeLaunch launch) : m_launch(std::move(launch)) {}

SpokeProcess::~SpokeProcess() { close(); }

bool SpokeProcess::create_ipc(std::string* err) {
    char pipe_name[PV_IPC_NAME_MAX], shm_name[PV_IPC_NAME_MAX], ev_name[PV_IPC_NAME_MAX];
    if (!pv_pipe_name(pipe_name, sizeof pipe_name, id()) || !pv_frame_shm_name(shm_name, sizeof shm_name, id()) ||
        !pv_frame_event_name(ev_name, sizeof ev_name, id())) {
        *err = std::string("bad instance id ") + id();
        return false;
    }
    m_pipe = CreateNamedPipeA(pipe_name, PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                              PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, 1 << 16,
                              1 << 16, 0, NULL);
    if (m_pipe == INVALID_HANDLE_VALUE) {
        *err = std::string("CreateNamedPipe ") + pipe_name + ": " + win_error(GetLastError());
        return false;
    }
    m_mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, PV_FRAME_SHM_BYTES, shm_name);
    if (!m_mapping || GetLastError() == ERROR_ALREADY_EXISTS) {
        *err = std::string("CreateFileMapping ") + shm_name + ": " +
               (m_mapping ? std::string("already exists") : win_error(GetLastError()));
        return false;
    }
    m_view = MapViewOfFile(m_mapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, PV_FRAME_SHM_BYTES);
    m_frame_event = CreateEventA(NULL, FALSE, FALSE, ev_name);
    m_read_event = CreateEventA(NULL, TRUE, FALSE, NULL);
    m_write_event = CreateEventA(NULL, TRUE, FALSE, NULL);
    m_stop_event = CreateEventA(NULL, TRUE, FALSE, NULL);
    if (!m_view || !m_frame_event || !m_read_event || !m_write_event || !m_stop_event) {
        *err = "frame buffer or event creation failed: " + win_error(GetLastError());
        return false;
    }
    return true;
}

bool SpokeProcess::spawn(std::string* err) {
    m_job = CreateJobObjectW(NULL, NULL);
    if (m_job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION lim = {};
        lim.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(m_job, JobObjectExtendedLimitInformation, &lim, sizeof(lim));
    }
    std::wstring cmd = L"\"" + m_launch.exe.wstring() + L"\" --pv-instance " + widen(m_launch.instance_id) +
                       L" --rom \"" + m_launch.rom.wstring() + L"\" --save \"" + m_launch.save.wstring() + L"\"";
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    std::vector<wchar_t> cmdbuf(cmd.begin(), cmd.end());
    cmdbuf.push_back(0);
    std::wstring cwd = m_launch.install_dir.wstring();
    std::vector<wchar_t> env;
    if (wchar_t* own = GetEnvironmentStringsW()) {
        env = game_environment(own);
        FreeEnvironmentStringsW(own);
    }
    if (!CreateProcessW(NULL, cmdbuf.data(), NULL, NULL, FALSE,
                        CREATE_SUSPENDED | CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, env.empty() ? NULL : env.data(),
                        cwd.c_str(), &si, &m_pi)) {
        *err = "CreateProcess " + path_utf8(m_launch.exe) + ": " + win_error(GetLastError());
        m_pi = {};
        return false;
    }
    if (!m_job || !AssignProcessToJobObject(m_job, m_pi.hProcess)) {
        // A game outside the job could outlive the host: refuse to run it.
        *err = "AssignProcessToJobObject: " + win_error(GetLastError());
        TerminateProcess(m_pi.hProcess, 97);
        return false;
    }
    ResumeThread(m_pi.hThread);
    PV_LOG("[%s] spawned pid %lu: %s", id(), (unsigned long)m_pi.dwProcessId, narrow(cmd).c_str());
    return true;
}

SpokeResult SpokeProcess::connect(DWORD timeout_ms, HANDLE cancel, std::string* err) {
    OVERLAPPED ov = {};
    ov.hEvent = m_read_event;
    ResetEvent(m_read_event);
    if (ConnectNamedPipe(m_pipe, &ov)) return SpokeResult::Ok;
    DWORD e = GetLastError();
    if (e == ERROR_PIPE_CONNECTED) return SpokeResult::Ok;
    if (e != ERROR_IO_PENDING) {
        *err = "ConnectNamedPipe: " + win_error(e);
        return SpokeResult::Failed;
    }
    int w = wait_any(m_read_event, m_pi.hProcess, cancel, timeout_ms);
    if (w != 0) {
        CancelIoEx(m_pipe, &ov);
        DWORD x = 0;
        GetOverlappedResult(m_pipe, &ov, &x, TRUE); // ov lives on this stack: wait out the cancel
        if (w == 1) {
            DWORD code = exit_code();
            char buf[160];
            snprintf(buf, sizeof buf, "the game exited before connecting, code 0x%08lX%s", (unsigned long)code,
                     code == 0xC0000135u ? " (a DLL is missing next to the exe)" : "");
            *err = buf;
            return SpokeResult::ExitedEarly;
        }
        if (w == 2) return SpokeResult::Cancelled;
        *err = "the game did not connect in time";
        return SpokeResult::Timeout;
    }
    DWORD dummy;
    if (!GetOverlappedResult(m_pipe, &ov, &dummy, FALSE)) {
        *err = "ConnectNamedPipe: " + win_error(GetLastError());
        return SpokeResult::Failed;
    }
    return SpokeResult::Ok;
}

bool SpokeProcess::read_all(uint8_t* d, size_t n, DWORD timeout_ms, HANDLE cancel, bool* cancelled) {
    size_t done = 0;
    while (done < n) {
        OVERLAPPED ov = {};
        ov.hEvent = m_read_event;
        ResetEvent(m_read_event);
        DWORD got = 0;
        if (!ReadFile(m_pipe, d + done, (DWORD)(n - done), NULL, &ov)) {
            if (GetLastError() != ERROR_IO_PENDING) return false;
            int w = wait_any(m_read_event, m_stop_event, cancel, timeout_ms);
            if (w != 0) {
                CancelIoEx(m_pipe, &ov);
                GetOverlappedResult(m_pipe, &ov, &got, TRUE);
                if (w == 2 && cancelled) *cancelled = true;
                return false;
            }
        }
        if (!GetOverlappedResult(m_pipe, &ov, &got, TRUE) || got == 0) return false;
        done += got;
    }
    return true;
}

bool SpokeProcess::read_msg(uint16_t* type, uint16_t* flags, std::vector<uint8_t>* payload, DWORD timeout_ms,
                            HANDLE cancel, bool* cancelled) {
    uint8_t hdr[PV_MSG_HEADER_SIZE];
    if (!read_all(hdr, sizeof hdr, timeout_ms, cancel, cancelled)) return false;
    PvMsgHeader h = pv_decode_header(hdr);
    if (h.length > PV_MSG_MAX_PAYLOAD) return false;
    *type = h.type;
    *flags = h.flags;
    payload->assign(h.length, 0);
    return h.length == 0 || read_all(payload->data(), h.length, timeout_ms, cancel, cancelled);
}

bool SpokeProcess::send(uint16_t type, const void* payload, size_t len, uint16_t flags) {
    if (m_pipe == INVALID_HANDLE_VALUE || m_closed) return false;
    std::vector<uint8_t> buf(PV_MSG_HEADER_SIZE + len);
    pv_encode_header(buf.data(), (uint32_t)len, type, flags);
    if (len) memcpy(buf.data() + PV_MSG_HEADER_SIZE, payload, len);
    std::lock_guard<std::mutex> lock(m_write_mutex);
    size_t done = 0;
    while (done < buf.size()) {
        OVERLAPPED ov = {};
        ov.hEvent = m_write_event;
        ResetEvent(m_write_event);
        DWORD w = 0;
        if (!WriteFile(m_pipe, buf.data() + done, (DWORD)(buf.size() - done), NULL, &ov)) {
            if (GetLastError() != ERROR_IO_PENDING) return false;
            // A game that stops reading must not hang the caller.
            if (wait_any(m_write_event, m_stop_event, NULL, kWriteTimeoutMs) != 0) {
                CancelIoEx(m_pipe, &ov);
                GetOverlappedResult(m_pipe, &ov, &w, TRUE);
                PV_LOG("[%s] pipe write timed out (game not reading)", id());
                return false;
            }
        }
        if (!GetOverlappedResult(m_pipe, &ov, &w, TRUE) || w == 0) return false;
        done += w;
    }
    return true;
}

SpokeResult SpokeProcess::handshake(DWORD timeout_ms, HANDLE cancel, std::string* err) {
    uint16_t type = 0, flags = 0;
    std::vector<uint8_t> p;
    bool cancelled = false;
    if (!read_msg(&type, &flags, &p, timeout_ms, cancel, &cancelled)) {
        if (cancelled) return SpokeResult::Cancelled;
        *err = "no HELLO from the game";
        return SpokeResult::Failed;
    }
    if (type == PV_MSG_ERROR) {
        PvError e = {};
        if (p.size() >= sizeof e) memcpy(&e, p.data(), sizeof e);
        std::string text(p.begin() + std::min(p.size(), sizeof e), p.end());
        *err = "game error " + std::to_string(e.code) + " before HELLO: " + text;
        PV_LOG("[%s] %s", id(), err->c_str());
        GameError ge;
        ge.code = e.code;
        ge.fatal = (flags & PV_FLAG_FATAL) != 0;
        ge.rom_problem = e.code == PV_ERR_ROM;
        ge.text = text;
        std::lock_guard<std::mutex> lock(m_state_mutex);
        m_last = ge;
        m_has_error = true;
        if (ge.fatal && !m_has_fatal) {
            m_fatal = ge;
            m_has_fatal = true;
        }
        return SpokeResult::Failed;
    }
    if (type != PV_MSG_HELLO || p.size() < sizeof(PvHello)) {
        *err = "unexpected first message 0x" + std::to_string(type) + " from the game";
        return SpokeResult::Failed;
    }
    PvHello gh;
    memcpy(&gh, p.data(), sizeof gh);
    gh.game_id[sizeof gh.game_id - 1] = '\0';
    gh.instance_id[sizeof gh.instance_id - 1] = '\0';
    PV_LOG("[%s] HELLO from game: protocol %u, pid %u, game '%s', instance '%s'", id(), gh.protocol_version, gh.pid,
           gh.game_id, gh.instance_id);
    if (gh.protocol_version != PV_PROTOCOL_VERSION) {
        const char* text = "protocol version mismatch";
        std::vector<uint8_t> e(sizeof(PvError) + strlen(text));
        PvError pe = {PV_ERR_VERSION};
        memcpy(e.data(), &pe, sizeof pe);
        memcpy(e.data() + sizeof pe, text, strlen(text));
        send(PV_MSG_ERROR, e.data(), e.size(), PV_FLAG_FATAL);
        *err = "the game speaks protocol " + std::to_string(gh.protocol_version) + ", the host " +
               std::to_string(PV_PROTOCOL_VERSION);
        return SpokeResult::VersionMismatch;
    }
    if (m_launch.instance_id != gh.instance_id || m_launch.game_id != gh.game_id) {
        *err = std::string("the game introduced itself as '") + gh.game_id + "' / '" + gh.instance_id +
               "', expected '" + m_launch.game_id + "' / '" + m_launch.instance_id + "'";
        return SpokeResult::Failed;
    }
    PvHello mine = {};
    mine.protocol_version = PV_PROTOCOL_VERSION;
    mine.pid = GetCurrentProcessId();
    snprintf(mine.instance_id, sizeof mine.instance_id, "%s", id());
    if (!send(PV_MSG_HELLO, &mine, sizeof mine)) {
        *err = "could not answer the game's HELLO";
        return SpokeResult::Failed;
    }
    m_last_beat_ms = steady_ms();
    return SpokeResult::Ok;
}

void SpokeProcess::start_threads() {
    m_reader = std::thread([this] { reader_main(); });
    m_framer = std::thread([this] { frame_main(); });
}

void SpokeProcess::reader_main() {
    uint16_t type = 0, flags = 0;
    std::vector<uint8_t> p;
    while (read_msg(&type, &flags, &p, INFINITE, NULL, nullptr)) {
        switch (type) {
        case PV_MSG_HEARTBEAT:
            m_heartbeats++;
            m_last_beat_ms = steady_ms();
            break;
        case PV_MSG_ERROR: {
            PvError e = {};
            if (p.size() >= sizeof e) memcpy(&e, p.data(), sizeof e);
            GameError ge;
            ge.code = e.code;
            ge.fatal = (flags & PV_FLAG_FATAL) != 0;
            ge.rom_problem = e.code == PV_ERR_ROM;
            ge.text.assign(p.begin() + std::min(p.size(), sizeof e), p.end());
            PV_LOG("[%s] game error %u%s: %s", id(), ge.code, ge.fatal ? " (fatal)" : "", ge.text.c_str());
            std::lock_guard<std::mutex> lock(m_state_mutex);
            m_last = ge;
            m_has_error = true;
            if (ge.fatal && !m_has_fatal) {
                m_fatal = ge;
                m_has_fatal = true;
            }
            break;
        }
        case PV_MSG_SAVE_FLUSH_ACK:
            if (p.size() >= sizeof(PvSaveFlushAck)) {
                PvSaveFlushAck a;
                memcpy(&a, p.data(), sizeof a);
                std::lock_guard<std::mutex> lock(m_state_mutex);
                m_flush_acks[a.request_id] = a.status;
                m_ack_cv.notify_all();
            }
            break;
        case PV_MSG_RUMBLE:
            if (p.size() >= sizeof(PvRumble)) {
                PvRumble r;
                memcpy(&r, p.data(), sizeof r);
                if (r.port < pad::kPorts) m_rumble[r.port] = r.on != 0;
            }
            break;
        case PV_MSG_LINK_PACKET:
            if (p.size() == sizeof(PvLinkPacket) && m_link_callback) {
                std::array<uint8_t, 8> packet;
                static_assert(sizeof(packet) == sizeof(PvLinkPacket));
                memcpy(packet.data(), p.data(), packet.size());
                m_link_callback(packet);
            }
            break;
        case PV_MSG_DEBUG_RAM_DATA:
            if (p.size() >= sizeof(PvRamData)) {
                PvRamData d;
                memcpy(&d, p.data(), sizeof d);
                std::lock_guard<std::mutex> lock(m_state_mutex);
                const auto it = m_ram_data.find(d.request_id);
                if (it == m_ram_data.end()) break; // nobody waits for it any more
                auto& bytes = it->second.emplace();
                if (d.status == PV_ERR_NONE) bytes.assign(p.begin() + sizeof d, p.end());
                m_ack_cv.notify_all();
            }
            break;
        default:
            PV_LOG("[%s] ignored message 0x%04X (%zu bytes)", id(), type, p.size());
            break;
        }
    }
    m_closed = true;
    std::lock_guard<std::mutex> lock(m_state_mutex);
    m_ack_cv.notify_all();
}

void SpokeProcess::frame_main() {
    std::vector<uint8_t> bgra(PV_FRAME_SLOT_BYTES);
    FrameCopy back;
    uint64_t last = 0;
    for (;;) {
        HANDLE hs[2] = {m_stop_event, m_frame_event};
        DWORD w = WaitForMultipleObjects(2, hs, FALSE, 50);
        if (w == WAIT_OBJECT_0) break;
        uint64_t seq = pv_frame_read(m_view, bgra.data(), bgra.size());
        if (seq == 0 || seq == last) {
            // Torn or not ready: try again shortly rather than waiting a whole frame.
            if (seq == 0 && w == WAIT_OBJECT_0 + 1) {
                Sleep(1);
                seq = pv_frame_read(m_view, bgra.data(), bgra.size());
            }
            if (seq == 0 || seq == last) continue;
        }
        const PvFrameHeader* h = (const PvFrameHeader*)m_view;
        uint32_t width = h->width, height = h->height, stride = h->stride;
        if (width == 0 || height == 0 || width > PV_FRAME_MAX_WIDTH || height > PV_FRAME_MAX_HEIGHT ||
            stride < width * 4u || (size_t)stride * height > bgra.size())
            continue;
        uint64_t watch = m_hash_watch.load();
        if (watch != 0 && seq >= watch) {
            uint32_t hash = frame_hash_bgra(bgra.data(), width, height, stride);
            if (seq == watch)
                PV_LOG("[%s] host frame copy %llu: %ux%u hash %08X", id(), (unsigned long long)seq, width, height,
                       hash);
            else
                PV_LOG("[%s] host frame copy missed frame %llu (got %llu, hash %08X)", id(),
                       (unsigned long long)watch, (unsigned long long)seq, hash);
            m_hash_watch = 0;
        }
        back.width = width;
        back.height = height;
        back.sequence = seq;
        back.rgba.resize((size_t)width * height * 4u);
        bgra_to_rgba(bgra.data(), width, height, stride, back.rgba.data());
        {
            std::lock_guard<std::mutex> lock(m_frame_mutex);
            std::swap(back, m_front);
        }
        m_latest_seq = seq;
        last = seq;
    }
}

bool SpokeProcess::take_frame(FrameCopy& out, uint64_t after_sequence) {
    std::lock_guard<std::mutex> lock(m_frame_mutex);
    if (m_front.sequence == 0 || m_front.sequence <= after_sequence) return false;
    out.width = m_front.width;
    out.height = m_front.height;
    out.sequence = m_front.sequence;
    out.rgba = m_front.rgba;
    return true;
}

bool SpokeProcess::send_pad(int port, const pad::Port& state) {
    const PvPad pad = pad::message(port, state);
    return send(PV_MSG_PAD, &pad, sizeof pad);
}

bool SpokeProcess::send_volume(int percent, bool muted) {
    PvVolume v = {(uint8_t)std::max(0, std::min(100, percent)), (uint8_t)(muted ? 1 : 0), 0};
    return send(PV_MSG_VOLUME, &v, sizeof v);
}

SpokeResult SpokeProcess::save_flush(uint32_t request_id, DWORD timeout_ms, HANDLE cancel, uint32_t* status) {
    PvSaveFlush f = {request_id};
    if (!send(PV_MSG_SAVE_FLUSH, &f, sizeof f)) return SpokeResult::Failed;
    int64_t deadline = steady_ms() + timeout_ms;
    std::unique_lock<std::mutex> lock(m_state_mutex);
    for (;;) {
        auto it = m_flush_acks.find(request_id);
        if (it != m_flush_acks.end()) {
            *status = it->second;
            return SpokeResult::Ok;
        }
        if (m_closed) return SpokeResult::Failed;
        if (cancel && WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0) return SpokeResult::Cancelled;
        int64_t left = deadline - steady_ms();
        if (left <= 0) return SpokeResult::Timeout;
        // Short slices so the cancel event is noticed promptly.
        m_ack_cv.wait_for(lock, std::chrono::milliseconds(std::min<int64_t>(left, 20)));
    }
}

bool SpokeProcess::send_link_attach(int role) {
    PvLinkAttach a = {(uint8_t)(role == 0 ? PV_LINK_ROLE_A : PV_LINK_ROLE_B), {0, 0, 0}};
    return send(PV_MSG_LINK_ATTACH, &a, sizeof a);
}

bool SpokeProcess::send_link_detach() { return send(PV_MSG_LINK_DETACH, NULL, 0); }

bool SpokeProcess::send_link_packet(const std::array<uint8_t, 8>& packet) {
    return send(PV_MSG_LINK_PACKET, packet.data(), packet.size());
}

bool SpokeProcess::read_ram(bool cart_ram, uint32_t address, uint32_t length, DWORD timeout_ms,
                            std::vector<uint8_t>* out) {
    PvRamRead r = {0, cart_ram ? PV_MEM_CART_RAM : PV_MEM_BUS, address, length};
    {
        std::lock_guard<std::mutex> lock(m_state_mutex);
        r.request_id = m_next_ram_request++;
        m_ram_data[r.request_id].reset();
    }
    const bool sent = send(PV_MSG_DEBUG_RAM_READ, &r, sizeof r);
    std::unique_lock<std::mutex> lock(m_state_mutex);
    std::optional<std::vector<uint8_t>>& reply = m_ram_data[r.request_id];
    if (sent) m_ack_cv.wait_for(lock, std::chrono::milliseconds(timeout_ms), [&] { return m_closed || reply.has_value(); });
    const bool ok = reply && reply->size() == length;
    if (ok) *out = std::move(*reply);
    m_ram_data.erase(r.request_id);
    return ok;
}

bool SpokeProcess::send_exit() { return send(PV_MSG_EXIT, NULL, 0); }

bool SpokeProcess::wait_exit(DWORD timeout_ms, DWORD* code) {
    if (!m_pi.hProcess) return true;
    if (WaitForSingleObject(m_pi.hProcess, timeout_ms) != WAIT_OBJECT_0) return false;
    if (code) GetExitCodeProcess(m_pi.hProcess, code);
    return true;
}

void SpokeProcess::kill() {
    if (m_pi.hProcess && !process_exited()) {
        PV_LOG("[%s] killing pid %lu", id(), (unsigned long)m_pi.dwProcessId);
        TerminateProcess(m_pi.hProcess, 98);
        WaitForSingleObject(m_pi.hProcess, 2000);
    }
}

bool SpokeProcess::process_exited() const {
    return m_pi.hProcess && WaitForSingleObject(m_pi.hProcess, 0) == WAIT_OBJECT_0;
}

DWORD SpokeProcess::exit_code() const {
    DWORD code = 0;
    if (m_pi.hProcess) GetExitCodeProcess(m_pi.hProcess, &code);
    return code;
}

double SpokeProcess::ms_since_heartbeat() const { return (double)(steady_ms() - m_last_beat_ms.load()); }

bool SpokeProcess::fatal_error(GameError* out) const {
    std::lock_guard<std::mutex> lock(m_state_mutex);
    if (!m_has_fatal) return false;
    *out = m_fatal;
    return true;
}

bool SpokeProcess::last_error(GameError* out) const {
    std::lock_guard<std::mutex> lock(m_state_mutex);
    if (!m_has_error) return false;
    *out = m_last;
    return true;
}

void SpokeProcess::close() {
    if (m_stop_event) SetEvent(m_stop_event);
    kill();
    if (m_pipe != INVALID_HANDLE_VALUE) CancelIoEx(m_pipe, NULL);
    if (m_reader.joinable()) m_reader.join();
    if (m_framer.joinable()) m_framer.join();
    if (m_pipe != INVALID_HANDLE_VALUE) CloseHandle(m_pipe);
    m_pipe = INVALID_HANDLE_VALUE;
    if (m_view) UnmapViewOfFile(m_view);
    m_view = nullptr;
    for (HANDLE* hp : {&m_mapping, &m_frame_event, &m_read_event, &m_write_event, &m_stop_event, &m_job}) {
        if (*hp) CloseHandle(*hp);
        *hp = NULL;
    }
    if (m_pi.hProcess) CloseHandle(m_pi.hProcess);
    if (m_pi.hThread) CloseHandle(m_pi.hThread);
    m_pi = {};
}

} // namespace pv::platform
