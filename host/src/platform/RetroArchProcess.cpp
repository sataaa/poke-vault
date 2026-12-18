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
#include "GameAudio.hpp"
#include "Log.hpp"
#include "Win32Util.hpp"

namespace pv::platform {

namespace {

int64_t now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

int64_t now_us() {
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}

std::wstring in_quotes(const std::wstring& s) { return L"\"" + s + L"\""; }

thread_local RetroArchProcess* t_self = nullptr;
constexpr wchar_t kTouchCoverClass[] = L"PokeVaultTouchCover";
using Microsoft::WRL::ComPtr;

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
    if (m_launch.touch_cover) {
        WNDCLASSEXW wc = {sizeof wc};
        wc.lpfnWndProc = cover_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.lpszClassName = kTouchCoverClass;
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        RegisterClassExW(&wc); // fails harmlessly when another game registered it already
    }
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
    if (m_cover) DestroyWindow(m_cover), m_cover = NULL;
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

WindowGrabber::~WindowGrabber() {
    if (m_dc && m_old) SelectObject(m_dc, m_old);
    if (m_bmp) DeleteObject(m_bmp);
    if (m_dc) DeleteDC(m_dc);
}

bool WindowGrabber::grab(HWND w, GameStill* out, bool* first_frame) {
    RECT rc;
    if (!w || !GetClientRect(w, &rc) || rc.right <= 0 || rc.bottom <= 0) return false;
    if (IsHungAppWindow(w)) return false; // PrintWindow would wait on its message loop
    const int width = rc.right, height = rc.bottom;
    if (!m_dc) m_dc = CreateCompatibleDC(NULL);
    if (!m_dc) return false;
    if (width != m_w || height != m_h || !m_bmp) {
        if (m_old) SelectObject(m_dc, m_old), m_old = NULL;
        if (m_bmp) DeleteObject(m_bmp), m_bmp = NULL;
        m_bits = nullptr;
        BITMAPINFO bi = {};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB};
        m_bmp = CreateDIBSection(m_dc, &bi, DIB_RGB_COLORS, &m_bits, NULL, 0);
        if (!m_bmp || !m_bits) {
            if (m_bmp) DeleteObject(m_bmp), m_bmp = NULL;
            m_w = m_h = 0;
            return false;
        }
        m_old = SelectObject(m_dc, m_bmp);
        m_w = width, m_h = height;
    }
    const bool ok = PrintWindow(w, m_dc, PW_CLIENTONLY | 2 /* PW_RENDERFULLCONTENT */) != FALSE;
    GdiFlush();
    if (!ok) return false;
    const size_t n = (size_t)width * height;
    const uint32_t* px = (const uint32_t*)m_bits;
    if (first_frame) *first_frame = is_first_frame(px, n);
    if (out) {
        out->width = (uint32_t)width;
        out->height = (uint32_t)height;
        out->rgba.resize(n * 4);
        uint8_t* d = out->rgba.data();
        for (size_t i = 0; i < n; i++) {
            const uint32_t c = px[i];
            d[i * 4 + 0] = (uint8_t)(c >> 16);
            d[i * 4 + 1] = (uint8_t)(c >> 8);
            d[i * 4 + 2] = (uint8_t)c;
            d[i * 4 + 3] = 255;
        }
    }
    return true;
}

// A picture of the window as RetroArch last presented it (it works while the window is transparent).
bool RetroArchProcess::capture(GameStill* out, bool* first_frame) { return m_grabber.grab(m_hwnd.load(), out, first_frame); }

void RetroArchProcess::store_still(GameStill& s) {
    std::lock_guard<std::mutex> lock(m_mutex);
    s.sequence = m_still.sequence + 1;
    std::swap(m_still, s);
    m_spare = std::move(s.rgba); // the old picture's buffer, for the next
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
            store_still(s);
            m_still_ms = now;
            m_ready = true;
            PV_LOG("[%s] first frame of the game window after %.2f s%s", id(), (now - m_spawn_ms) / 1000.0,
                   first ? "" : " (it shows one colour only)");
        }
    } else if (m_alpha_on.load() && now - m_still_ms >= 1000) {
        GameStill s;
        s.rgba = std::move(m_spare);
        if (capture(&s, nullptr)) store_still(s);
        else m_spare = std::move(s.rgba);
        m_still_ms = now;
    }
    // Hidden under the host's layer while its screen is drawn: the still follows the game.
    bool live = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        live = m_want.live;
    }
    live = live && m_ready.load() && !m_alpha_on.load() && !m_close_requested.load() && !IsIconic(m_launch.owner);
    if (live && now - m_still_ms >= kLiveStillMs) {
        GameStill s;
        s.rgba = std::move(m_spare);
        const int64_t t0 = now_us();
        if (capture(&s, nullptr)) {
            store_still(s);
            m_live.count++;
            m_live.grab_ms += (now_us() - t0) / 1000.0;
        } else {
            m_spare = std::move(s.rgba);
        }
        m_still_ms = now;
    }
    if (live != m_live.on) {
        if (live) {
            m_live = LiveStills{true, now, 0, 0};
            PV_LOG("[%s] live picture under the host's layer: on", id());
        } else {
            const double secs = (now - m_live.since_ms) / 1000.0;
            PV_LOG("[%s] live picture under the host's layer: off after %.1f s, %d stills (%.1f a second, %.2f ms each)", id(), secs,
                   m_live.count, secs > 0 ? m_live.count / secs : 0.0, m_live.count ? m_live.grab_ms / m_live.count : 0.0);
            m_live.on = false;
        }
    }
    apply(false);
    update_cover();
}

// A layer of ours, nearly invisible, over a touch screen game's window while that window is not in
// front: the first click there only brings the game to the front (the click never reaches it, so
// it is never a touch). Once the game is in front the cover goes and clicks are touches.
void RetroArchProcess::update_cover() {
    if (!m_launch.touch_cover) return;
    const HWND w = m_hwnd.load();
    const bool alive = w && IsWindow(w);
    const bool in_front = alive && GetForegroundWindow() == w;
    if (in_front) m_cover_paused = false;
    const bool want = alive && m_alpha_on.load() && !m_close_requested.load() && !in_front && !m_cover_paused;
    if (want && !m_cover) {
        m_cover = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kTouchCoverClass, L"", WS_POPUP, 0, 0, 1, 1, w,
                                  NULL, GetModuleHandleW(NULL), NULL);
        if (!m_cover) {
            PV_LOG("[%s] touch cover not made: %s", id(), win_error(GetLastError()).c_str());
            m_launch.touch_cover = false;
            return;
        }
        SetWindowLongPtrW(m_cover, GWLP_USERDATA, (LONG_PTR)this);
        SetLayeredWindowAttributes(m_cover, 0, 1, LWA_ALPHA); // nearly invisible, still hit by the mouse
        m_cover_at = RECT{0, 0, 0, 0};
    }
    if (!m_cover) return;
    RECT r{};
    if (want) GetWindowRect(w, &r);
    if (want && (!m_cover_shown || !EqualRect(&r, &m_cover_at))) {
        SetWindowPos(m_cover, NULL, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
        ShowWindow(m_cover, SW_SHOWNOACTIVATE);
        if (!m_cover_shown) PV_LOG("[%s] touch cover on (the game is not in front)", id());
        m_cover_at = r;
        m_cover_shown = true;
    } else if (!want && m_cover_shown) {
        ShowWindow(m_cover, SW_HIDE);
        PV_LOG("[%s] touch cover off (the game is in front)", id());
        m_cover_shown = false;
    }
}

LRESULT CALLBACK RetroArchProcess::cover_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    RetroArchProcess* self = (RetroArchProcess*)GetWindowLongPtrW(w, GWLP_USERDATA);
    switch (msg) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        if (self) {
            const HWND game = self->m_hwnd.load();
            self->m_cover_clicks++;
            // Windows may refuse the focus change: the cover then goes (it never keeps eating
            // clicks) until the game has been in front once more.
            if (game && IsWindow(game) && SetForegroundWindow(game) && GetForegroundWindow() == game) {
                PV_LOG("[%s] click on the touch cover: the game comes to the front, no touch", self->id());
            } else {
                PV_LOG("[%s] click on the touch cover: the game could not come to the front; the cover steps aside", self->id());
                self->m_cover_paused = true;
                self->m_cover_shown = false;
                ShowWindow(w, SW_HIDE);
            }
        }
        return 0;
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
    case WM_LBUTTONUP:
    case WM_MBUTTONDOWN:
    case WM_MBUTTONUP:
    case WM_CONTEXTMENU: return 0;
    default: return DefWindowProcW(w, msg, wp, lp);
    }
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
        s.rgba = std::move(m_spare);
        if (capture(&s, nullptr)) store_still(s);
        else m_spare = std::move(s.rgba);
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
