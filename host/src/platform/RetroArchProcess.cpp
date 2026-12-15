#include "RetroArchProcess.hpp"

#include <shobjidl.h>
#include <audiopolicy.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <algorithm>

#pragma comment(lib, "ole32.lib")

#include <chrono>
#include <cstring>

#include "Fs.hpp"
#include "Log.hpp"
#include "Win32Util.hpp"

namespace pv::platform {

namespace {

int64_t now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

std::wstring in_quotes(const std::wstring& s) { return L"\"" + s + L"\""; }

thread_local RetroArchProcess* t_self = nullptr;
using Microsoft::WRL::ComPtr;

// Inspect the render sessions for this game's PID, including endpoints chosen
// in Windows' per-app audio settings. Refresh as streams or devices change.
class GameAudio {
public:
    void update(DWORD pid, int gain, int64_t now) {
        if (now >= m_refresh) {
            m_refresh = now + (m_sessions.empty() ? 32 : 500);
            refresh(pid);
            m_applied = -2;
        }
        if (gain == m_applied) return;
        bool applied = !m_sessions.empty();
        for (auto& volume : m_sessions) {
            if (gain < 0) {
                if (FAILED(volume->SetMute(TRUE, nullptr))) applied = false;
            } else if (FAILED(volume->SetMasterVolume(gain / 100.0f, nullptr)) ||
                       FAILED(volume->SetMute(FALSE, nullptr))) {
                applied = false;
            }
        }
        if (!applied) return;
        if (m_previous != gain) {
            PV_LOG("game audio pid %lu: %s, level %d", pid, gain < 0 ? "muted" : "audible", std::max(0, gain));
            m_previous = gain;
        }
        m_applied = gain;
    }

private:
    void refresh(DWORD pid) {
        m_sessions.clear();
        if (!m_devices && FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                                IID_PPV_ARGS(m_devices.GetAddressOf())))) return;
        ComPtr<IMMDeviceCollection> devices;
        if (FAILED(m_devices->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, devices.GetAddressOf()))) return;
        UINT count = 0;
        if (FAILED(devices->GetCount(&count))) return;
        for (UINT i = 0; i < count; ++i) {
            ComPtr<IMMDevice> device;
            ComPtr<IAudioSessionManager2> manager;
            ComPtr<IAudioSessionEnumerator> sessions;
            int n = 0;
            if (FAILED(devices->Item(i, device.GetAddressOf())) ||
                FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_INPROC_SERVER, nullptr,
                                        reinterpret_cast<void**>(manager.GetAddressOf()))) ||
                FAILED(manager->GetSessionEnumerator(sessions.GetAddressOf())) || FAILED(sessions->GetCount(&n))) continue;
            for (int j = 0; j < n; ++j) {
                ComPtr<IAudioSessionControl> control;
                ComPtr<IAudioSessionControl2> process;
                ComPtr<ISimpleAudioVolume> volume;
                DWORD owner = 0;
                if (SUCCEEDED(sessions->GetSession(j, control.GetAddressOf())) &&
                    SUCCEEDED(control.As(&process)) && process->GetProcessId(&owner) == S_OK && owner == pid &&
                    SUCCEEDED(control.As(&volume))) m_sessions.push_back(std::move(volume));
            }
        }
    }
    ComPtr<IMMDeviceEnumerator> m_devices;
    std::vector<ComPtr<ISimpleAudioVolume>> m_sessions;
    int64_t m_refresh = 0;
    int m_applied = -2, m_previous = -2;
};

bool is_top_level(HWND w) { return GetAncestor(w, GA_PARENT) == GetDesktopWindow(); }

bool has_class(HWND w, const wchar_t* name) {
    wchar_t cls[64] = {};
    GetClassNameW(w, cls, 64);
    return wcscmp(cls, name) == 0;
}

} // namespace

RetroArchProcess::RetroArchProcess(RetroArchLaunch launch) : m_launch(std::move(launch)) {
    m_stop = CreateEventW(NULL, TRUE, FALSE, NULL);
    m_hooked = CreateEventW(NULL, TRUE, FALSE, NULL);
}

RetroArchProcess::~RetroArchProcess() {
    close();
    if (m_stop) CloseHandle(m_stop);
    if (m_hooked) CloseHandle(m_hooked);
}

bool RetroArchProcess::spawn(std::string* err) {
    m_job = CreateJobObjectW(NULL, NULL);
    if (!m_job) {
        *err = "CreateJobObject: " + win_error(GetLastError());
        return false;
    }
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li = {};
    li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION;
    SetInformationJobObject(m_job, JobObjectExtendedLimitInformation, &li, sizeof li);

    std::wstring cmd = in_quotes(m_launch.exe.wstring()) + L" --config " + in_quotes(m_launch.config.wstring()) + L" -L " +
                       in_quotes(m_launch.core.wstring());
    for (const std::string& a : m_launch.arguments) cmd += L" " + in_quotes(std::wstring(a.begin(), a.end()));
    cmd += L" " + in_quotes(m_launch.content);
    std::vector<wchar_t> env;
    {
        wchar_t* block = GetEnvironmentStringsW();
        env = game_environment(block, m_launch.environment);
        FreeEnvironmentStringsW(block);
    }
    STARTUPINFOW si = {sizeof si};
    if (!CreateProcessW(NULL, cmd.data(), NULL, NULL, FALSE, CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT, env.data(),
                        m_launch.session_dir.wstring().c_str(), &si, &m_pi)) {
        *err = "CreateProcess " + path_utf8(m_launch.exe) + ": " + win_error(GetLastError());
        m_pi = {};
        return false;
    }
    if (!AssignProcessToJobObject(m_job, m_pi.hProcess)) {
        *err = "AssignProcessToJobObject: " + win_error(GetLastError());
        TerminateProcess(m_pi.hProcess, 1);
        return false;
    }
    m_spawn_ms = now_ms();
    // Its windows are watched before it runs, so the first one is seen as it is created.
    m_thread = std::thread([this] { window_main(); });
    if (WaitForSingleObject(m_hooked, 5000) != WAIT_OBJECT_0) {
        *err = "the window watch did not start";
        TerminateProcess(m_pi.hProcess, 1);
        return false;
    }
    ResumeThread(m_pi.hThread);
    PV_LOG("[%s] RetroArch started (pid %lu): %s", id(), m_pi.dwProcessId, narrow(cmd).c_str());
    return true;
}

void CALLBACK RetroArchProcess::hook_proc(HWINEVENTHOOK, DWORD event, HWND hwnd, LONG obj, LONG child, DWORD, DWORD) {
    if (t_self && obj == OBJID_WINDOW && child == CHILDID_SELF && hwnd) t_self->on_event(event, hwnd);
}

void RetroArchProcess::window_main() {
    t_self = this;
    const HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    const HWINEVENTHOOK game_hook = SetWinEventHook(EVENT_OBJECT_CREATE, EVENT_OBJECT_SHOW, NULL, hook_proc,
                                                    m_pi.dwProcessId, 0, WINEVENT_OUTOFCONTEXT);
    DWORD host_pid = 0;
    const DWORD host_thread = m_launch.owner ? GetWindowThreadProcessId(m_launch.owner, &host_pid) : 0;
    const HWINEVENTHOOK host_hook =
        host_thread ? SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, NULL, hook_proc, host_pid,
                                      host_thread, WINEVENT_OUTOFCONTEXT)
                    : NULL;
    if (!game_hook) PV_LOG("[%s] window watch: SetWinEventHook failed (%s)", id(), win_error(GetLastError()).c_str());
    SetEvent(m_hooked);
    {
        GameAudio audio;
        for (;;) {
            const DWORD r = MsgWaitForMultipleObjects(1, &m_stop, FALSE, 8, QS_ALLINPUT);
            if (r == WAIT_OBJECT_0) break;
            MSG msg;
            while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            audio.update(m_pi.dwProcessId, m_audio.load(), now_ms());
            tick();
        }
    }
    if (game_hook) UnhookWinEvent(game_hook);
    if (host_hook) UnhookWinEvent(host_hook);
    if (SUCCEEDED(com)) CoUninitialize();
    t_self = nullptr;
}

void RetroArchProcess::on_event(DWORD event, HWND w) {
    if (w == m_launch.owner) {
        if (event == EVENT_OBJECT_LOCATIONCHANGE) apply(true); // the host window moved: follow it now
        return;
    }
    if (!is_top_level(w)) return;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (pid != m_pi.dwProcessId) return;
    if (event == EVENT_OBJECT_CREATE && !m_hwnd.load() && has_class(w, L"RetroArch")) take_window(w);
    if (event == EVENT_OBJECT_SHOW && w == m_hwnd.load() && !m_shown_ms) m_shown_ms = now_ms();
    if (event == EVENT_OBJECT_SHOW && w != m_hwnd.load() && IsWindowVisible(w)) {
        wchar_t cls[64] = {};
        GetClassNameW(w, cls, 64);
        PV_LOG("[%s] RetroArch showed another window (%s)", id(), narrow(cls).c_str());
    }
}

// The game window becomes the host's: owned (above it, minimised with it), a tool window (no
// taskbar button) and layered (shown and hidden by its transparency). Both calls wait until
// RetroArch handles them, which it does once it has set the window up.
void RetroArchProcess::take_window(HWND w) {
    m_hwnd = w;
    const int64_t t0 = now_ms();
    SetLastError(0);
    SetWindowLongPtrW(w, GWLP_HWNDPARENT, (LONG_PTR)m_launch.owner);
    const DWORD owner_err = GetLastError();
    const LONG_PTR ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
    SetWindowLongPtrW(w, GWL_EXSTYLE, (ex & ~(LONG_PTR)WS_EX_APPWINDOW) | WS_EX_TOOLWINDOW | WS_EX_LAYERED);
    BYTE alpha = 255;
    DWORD flags = 0;
    if (!GetLayeredWindowAttributes(w, NULL, &alpha, &flags) || !(flags & LWA_ALPHA) || alpha != 0) {
        PV_LOG("[%s] game window was not transparent (alpha %u, flags %lu): made transparent", id(), alpha, flags);
        SetLayeredWindowAttributes(w, 0, 0, LWA_ALPHA);
    }
    // Had the taskbar seen it before it was a tool window, its button goes.
    ITaskbarList* tb = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TaskbarList, NULL, CLSCTX_INPROC_SERVER, IID_ITaskbarList, (void**)&tb)) && tb) {
        if (SUCCEEDED(tb->HrInit())) tb->DeleteTab(w);
        tb->Release();
    }
    RECT r{};
    GetWindowRect(w, &r);
    PV_LOG("[%s] game window %p taken in %lld ms (owner %s), at %ld,%ld %ldx%ld, %s", id(), (void*)w,
           (long long)(now_ms() - t0), owner_err ? win_error(owner_err).c_str() : "set", r.left, r.top, r.right - r.left,
           r.bottom - r.top, IsWindowVisible(w) ? "shown, transparent" : "not shown yet");
    if (IsWindowVisible(w) && !m_shown_ms) m_shown_ms = now_ms();
}

void RetroArchProcess::set_audio(int percent, bool muted) {
    m_audio = muted ? -1 : std::clamp(percent, 0, 100);
}

void RetroArchProcess::place(const GamePlacement& p) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_want = p;
}

bool RetroArchProcess::take_still(GameStill& out, uint64_t after_sequence) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_still.sequence <= after_sequence || m_still.rgba.empty()) return false;
    out = m_still;
    return true;
}

// A picture of the window as RetroArch last presented it (it works while the window is transparent).
bool RetroArchProcess::capture(GameStill* out, bool* first_frame) {
    const HWND w = m_hwnd.load();
    RECT rc;
    if (!w || !GetClientRect(w, &rc) || rc.right <= 0 || rc.bottom <= 0) return false;
    if (IsHungAppWindow(w)) return false; // PrintWindow would wait on its message loop
    const int width = rc.right, height = rc.bottom;
    HDC wdc = GetDC(w);
    HDC mem = CreateCompatibleDC(wdc);
    BITMAPINFO bi = {};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB};
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    bool ok = false;
    if (bmp && bits) {
        HGDIOBJ old = SelectObject(mem, bmp);
        ok = PrintWindow(w, mem, PW_CLIENTONLY | 2 /* PW_RENDERFULLCONTENT */) != FALSE;
        GdiFlush();
        if (ok) {
            const size_t n = (size_t)width * height;
            const uint32_t* px = (const uint32_t*)bits;
            if (first_frame) *first_frame = is_first_frame(px, n);
            if (out) {
                out->width = (uint32_t)width;
                out->height = (uint32_t)height;
                out->rgba.resize(n * 4);
                for (size_t i = 0; i < n; i++) {
                    const uint32_t c = px[i];
                    out->rgba[i * 4 + 0] = (uint8_t)(c >> 16);
                    out->rgba[i * 4 + 1] = (uint8_t)(c >> 8);
                    out->rgba[i * 4 + 2] = (uint8_t)c;
                    out->rgba[i * 4 + 3] = 255;
                }
            }
        }
        SelectObject(mem, old);
    }
    if (bmp) DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(w, wdc);
    return ok;
}

void RetroArchProcess::set_alpha(bool on) {
    const HWND w = m_hwnd.load();
    if (!w) return;
    SetLayeredWindowAttributes(w, 0, on ? 255 : 0, LWA_ALPHA);
    m_alpha_on = on;
}

void RetroArchProcess::tick() {
    const HWND w = m_hwnd.load();
    if (!w || m_closed_window.load()) return;
    if (!IsWindow(w)) {
        m_closed_window = true;
        return;
    }
    const int64_t now = now_ms();
    if (!m_ready.load()) {
        GameStill s;
        bool first = false;
        if (capture(&s, &first) && (first || (m_shown_ms && now - m_shown_ms >= kReadyFallbackMs))) {
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                s.sequence = m_still.sequence + 1;
                m_still = std::move(s);
            }
            m_still_ms = now;
            m_ready = true;
            PV_LOG("[%s] first frame of the game window after %.2f s%s", id(), (now - m_spawn_ms) / 1000.0,
                   first ? "" : " (it shows one colour only)");
        }
    } else if (m_alpha_on.load() && now - m_still_ms >= 1000) {
        GameStill s;
        if (capture(&s, nullptr)) {
            std::lock_guard<std::mutex> lock(m_mutex);
            s.sequence = m_still.sequence + 1;
            m_still = std::move(s);
        }
        m_still_ms = now;
    }
    apply(false);
}

// Places the window over the drawn screen and shows or hides it, as the UI last asked.
void RetroArchProcess::apply(bool from_move) {
    const HWND w = m_hwnd.load();
    const HWND owner = m_launch.owner;
    if (!w || !owner || m_closed_window.load()) return;
    GamePlacement want;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        want = m_want;
    }
    const int64_t now = now_ms();
    RECT oc{};
    GetClientRect(owner, &oc);
    if (oc.right != m_owner_size.cx || oc.bottom != m_owner_size.cy) {
        m_owner_size = {oc.right, oc.bottom};
        m_owner_size_ms = now;
    }
    const int width = want.client.right - want.client.left, height = want.client.bottom - want.client.top;
    POINT p{want.client.left, want.client.top};
    ClientToScreen(owner, &p);
    const RECT target{p.x, p.y, p.x + width, p.y + height};
    const bool laid_out = want.layout_size.cx == m_owner_size.cx && want.layout_size.cy == m_owner_size.cy;
    const bool settled = now - m_owner_size_ms >= kResizeSettleMs;
    const bool show = want.visible && m_ready.load() && !m_close_requested.load() && width > 0 && height > 0 &&
                      laid_out && settled && !IsIconic(owner);
    // A resize, a layout that does not fit the window, or the UI's wish: a still takes its place.
    if ((!show || !EqualRect(&target, &m_applied)) && m_alpha_on.load()) {
        set_alpha(false);
        GameStill s;
        if (capture(&s, nullptr)) {
            std::lock_guard<std::mutex> lock(m_mutex);
            s.sequence = m_still.sequence + 1;
            m_still = std::move(s);
        }
        m_still_ms = now;
    }
    if (width > 0 && height > 0 && laid_out && !EqualRect(&target, &m_applied)) {
        SetWindowPos(w, NULL, target.left, target.top, width, height,
                     SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
        m_applied = target;
    }
    if (show && !m_alpha_on.load() && !from_move) {
        // Shown only where it belongs: RetroArch moves it on its own thread, so wait until it has.
        RECT now_at{};
        GetWindowRect(w, &now_at);
        if (!EqualRect(&now_at, &target) || m_close_requested.load()) return;
        set_alpha(true);
        PV_LOG("[%s] game window shown at %ld,%ld %dx%d (client %ld,%ld)", id(), target.left, target.top, width, height,
               want.client.left, want.client.top);
    }
}

bool RetroArchProcess::request_close() {
    m_close_requested = true;
    const HWND w = m_hwnd.load();
    if (!w || !IsWindow(w)) return false;
    // The window thread hides it over a still; then the window is RetroArch's own again, so
    // closing it never waits for the host's UI thread, and RetroArch is asked to quit.
    for (int i = 0; i < 50 && m_alpha_on.load(); i++) Sleep(5);
    if (m_alpha_on.load()) set_alpha(false);
    // Only a game that answers is asked to let go of the host window: a hanging one would hold this thread.
    DWORD_PTR result = 0;
    if (SendMessageTimeoutW(w, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 500, &result)) SetWindowLongPtrW(w, GWLP_HWNDPARENT, 0);
    else PV_LOG("[%s] the game window does not answer", id());
    return PostMessageW(w, WM_CLOSE, 0, 0) != FALSE;
}

bool RetroArchProcess::wait_exit(DWORD timeout_ms, DWORD* code, HANDLE cancel) {
    if (!m_pi.hProcess) return true;
    HANDLE hs[2] = {m_pi.hProcess, cancel};
    const DWORD r = WaitForMultipleObjects(cancel ? 2 : 1, hs, FALSE, timeout_ms);
    if (r != WAIT_OBJECT_0) return false;
    if (code) GetExitCodeProcess(m_pi.hProcess, code);
    return true;
}

bool RetroArchProcess::process_exited() const {
    return m_pi.hProcess && WaitForSingleObject(m_pi.hProcess, 0) == WAIT_OBJECT_0;
}

DWORD RetroArchProcess::exit_code() const {
    DWORD c = 0;
    if (m_pi.hProcess) GetExitCodeProcess(m_pi.hProcess, &c);
    return c;
}

void RetroArchProcess::kill() {
    if (m_pi.hProcess && !process_exited()) {
        TerminateProcess(m_pi.hProcess, 0xDEAD);
        WaitForSingleObject(m_pi.hProcess, 2000);
    }
}

void RetroArchProcess::close() {
    kill();
    if (m_thread.joinable()) {
        SetEvent(m_stop);
        m_thread.join();
    }
    if (m_pi.hThread) CloseHandle(m_pi.hThread);
    if (m_pi.hProcess) CloseHandle(m_pi.hProcess);
    m_pi = {};
    if (m_job) CloseHandle(m_job);
    m_job = NULL;
    m_hwnd = NULL;
}

} // namespace pv::platform
