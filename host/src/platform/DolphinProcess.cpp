#include "DolphinProcess.hpp"

#include <shobjidl.h>

#include <algorithm>
#include <chrono>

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

constexpr wchar_t kCoverClass[] = L"PokeVaultGbaCover";

std::wstring title_of(HWND w) {
    wchar_t buf[256] = {};
    GetWindowTextW(w, buf, 256);
    return buf;
}

struct Found {
    DWORD pid = 0;
    int port = 2;
    HWND render = NULL, gba = NULL;
};

BOOL CALLBACK find_proc(HWND w, LPARAM lp) {
    Found* f = (Found*)lp;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (pid != f->pid || !IsWindowVisible(w)) return TRUE;
    const std::wstring t = title_of(w);
    if (!f->render && dolphin_render_title(t)) f->render = w;
    else if (!f->gba && dolphin_gba_title(t, f->port)) f->gba = w;
    return TRUE;
}

struct Closer {
    DWORD pid = 0;
    int posted = 0;
};

BOOL CALLBACK close_proc(HWND w, LPARAM lp) {
    Closer* c = (Closer*)lp;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (pid == c->pid && IsWindowVisible(w) && PostMessageW(w, WM_CLOSE, 0, 0)) c->posted++;
    return TRUE;
}

void drop_taskbar_button(HWND w) {
    ITaskbarList* tb = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TaskbarList, NULL, CLSCTX_INPROC_SERVER, IID_ITaskbarList, (void**)&tb)) && tb) {
        if (SUCCEEDED(tb->HrInit())) tb->DeleteTab(w);
        tb->Release();
    }
}

} // namespace

bool dolphin_title_running(const std::wstring& title) { return title.rfind(L"Dolphin", 0) == 0 && title.find(L'|') != std::wstring::npos; }

bool dolphin_render_title(const std::wstring& title) { return title.rfind(L"Dolphin", 0) == 0; }

bool dolphin_gba_title(const std::wstring& title, int port) {
    const std::wstring head = L"GBA" + std::to_wstring(port);
    return title.rfind(head, 0) == 0 && (title.size() == head.size() || title[head.size()] == L' ');
}

DolphinProcess::DolphinProcess(DolphinLaunch launch) : m_launch(std::move(launch)) {
    m_stop = CreateEventW(NULL, TRUE, FALSE, NULL);
    m_started = CreateEventW(NULL, TRUE, FALSE, NULL);
}

DolphinProcess::~DolphinProcess() {
    close();
    if (m_stop) CloseHandle(m_stop);
    if (m_started) CloseHandle(m_started);
}

bool DolphinProcess::spawn(std::string* err) {
    m_job = CreateJobObjectW(NULL, NULL);
    if (!m_job) {
        *err = "CreateJobObject: " + win_error(GetLastError());
        return false;
    }
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li = {};
    li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION;
    SetInformationJobObject(m_job, JobObjectExtendedLimitInformation, &li, sizeof li);
    // Always its own user folder: the player's Dolphin settings stay untouched. Batch mode: no
    // main window, the game in its own render window. Everything else is in the folder's files.
    std::wstring cmd = in_quotes(m_launch.exe.wstring()) + L" -u " + in_quotes(m_launch.user.wstring()) + L" -b -e " +
                       in_quotes(m_launch.disc.wstring());
    std::vector<wchar_t> env;
    {
        wchar_t* block = GetEnvironmentStringsW();
        env = game_environment(block);
        FreeEnvironmentStringsW(block);
    }
    STARTUPINFOW si = {sizeof si};
    // Minimised from its first window: the render window is white until Direct3D presents.
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_SHOWMINNOACTIVE;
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
    m_thread = std::thread([this] { window_main(); });
    if (WaitForSingleObject(m_started, 5000) != WAIT_OBJECT_0) {
        *err = "the window watch did not start";
        TerminateProcess(m_pi.hProcess, 1);
        return false;
    }
    ResumeThread(m_pi.hThread);
    PV_LOG("[%s] Dolphin started (pid %lu): %s", id(), m_pi.dwProcessId, narrow(cmd).c_str());
    return true;
}

void DolphinProcess::window_main() {
    const HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    WNDCLASSEXW wc = {sizeof wc};
    wc.lpfnWndProc = cover_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = kCoverClass;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    RegisterClassExW(&wc); // fails harmlessly when another game registered it already
    SetEvent(m_started);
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
    if (HWND c = m_cover.exchange(NULL)) DestroyWindow(c);
    if (SUCCEEDED(com)) CoUninitialize();
}

bool DolphinProcess::owns(HWND w) const {
    return w && (w == m_hwnd.load() || w == m_gba.load() || w == m_cover.load());
}

void DolphinProcess::find_windows() {
    Found f;
    f.pid = m_pi.dwProcessId;
    EnumWindows(find_proc, (LPARAM)&f);
    if (f.render && f.render != m_hwnd.load()) take_render(f.render);
    if (m_launch.gba && f.gba && f.gba != m_gba.load()) take_gba(f.gba);
}

// Minimised far off every screen: a minimised window of ours has no taskbar button, and Windows would
// otherwise show its small title bar at the lower left of the desktop.
static void put_away(HWND w, bool async = false) {
    WINDOWPLACEMENT wp = {sizeof wp};
    if (!GetWindowPlacement(w, &wp)) { // minimised where Windows puts it, at least
        if (async) ShowWindowAsync(w, SW_SHOWMINNOACTIVE);
        else ShowWindow(w, SW_SHOWMINNOACTIVE);
        return;
    }
    wp.flags = WPF_SETMINPOSITION | (async ? WPF_ASYNCWINDOWPLACEMENT : 0);
    wp.ptMinPosition = POINT{-32000, -32000};
    wp.showCmd = SW_SHOWMINNOACTIVE;
    SetWindowPlacement(w, &wp);
}

// The render window becomes the host's while it is still minimised: owned by the host window (above
// it, minimised with it), a tool window (no taskbar button), no caption or frame.
void DolphinProcess::take_render(HWND w) {
    m_hwnd = w;
    const bool iconic = IsIconic(w) != FALSE;
    const LONG_PTR style = GetWindowLongPtrW(w, GWL_STYLE);
    SetWindowLongPtrW(w, GWL_STYLE, style & ~(LONG_PTR)(WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX));
    const LONG_PTR ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
    SetWindowLongPtrW(w, GWL_EXSTYLE, (ex & ~(LONG_PTR)WS_EX_APPWINDOW) | WS_EX_TOOLWINDOW);
    SetWindowLongPtrW(w, GWLP_HWNDPARENT, (LONG_PTR)m_launch.owner);
    SetWindowPos(w, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    drop_taskbar_button(w);
    if (iconic) put_away(w);
    PV_LOG("[%s] render window %p taken after %.2f s (%s)", id(), (void*)w, (now_ms() - m_spawn_ms) / 1000.0,
           iconic ? "still minimised" : "NOT minimised");
}

void DolphinProcess::take_gba(HWND w) {
    m_gba = w;
    const LONG_PTR style = GetWindowLongPtrW(w, GWL_STYLE);
    SetWindowLongPtrW(w, GWL_STYLE, style & ~(LONG_PTR)(WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX));
    const LONG_PTR ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
    SetWindowLongPtrW(w, GWL_EXSTYLE, (ex & ~(LONG_PTR)WS_EX_APPWINDOW) | WS_EX_TOOLWINDOW);
    SetWindowLongPtrW(w, GWLP_HWNDPARENT, (LONG_PTR)m_launch.owner);
    SetWindowPos(w, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    drop_taskbar_button(w);
    RECT r{};
    GetWindowRect(w, &r);
    PV_LOG("[%s] Game Boy Advance window %p taken after %.2f s at %ld,%ld %ldx%ld", id(), (void*)w, (now_ms() - m_spawn_ms) / 1000.0,
           r.left, r.top, r.right - r.left, r.bottom - r.top);
    make_cover();
}

// A layer of ours over the Game Boy Advance screen, owned by its window (so always above it): it
// never takes the focus, eats right-clicks, and gives the screen the focus on a left click.
void DolphinProcess::make_cover() {
    if (HWND old = m_cover.exchange(NULL)) DestroyWindow(old);
    const HWND gba = m_gba.load();
    if (!gba) return;
    RECT r{};
    GetWindowRect(gba, &r);
    HWND c = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kCoverClass, L"", WS_POPUP, r.left, r.top,
                             r.right - r.left, r.bottom - r.top, gba, NULL, GetModuleHandleW(NULL), NULL);
    if (!c) {
        PV_LOG("[%s] Game Boy Advance cover not made: %s", id(), win_error(GetLastError()).c_str());
        return;
    }
    SetWindowLongPtrW(c, GWLP_USERDATA, (LONG_PTR)this);
    SetLayeredWindowAttributes(c, 0, 1, LWA_ALPHA); // nearly invisible, still hit by the mouse
    m_cover = c;
}

LRESULT CALLBACK DolphinProcess::cover_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    DolphinProcess* self = (DolphinProcess*)GetWindowLongPtrW(w, GWLP_USERDATA);
    switch (msg) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
    case WM_RBUTTONDBLCLK:
    case WM_NCRBUTTONDOWN:
    case WM_NCRBUTTONUP:
    case WM_CONTEXTMENU:
        if (self && (msg == WM_RBUTTONDOWN || msg == WM_NCRBUTTONDOWN)) {
            self->m_menus_blocked++;
            PV_LOG("[%s] right-click on the Game Boy Advance screen kept from its menu", self->id());
        }
        return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        if (self)
            if (HWND gba = self->m_gba.load()) {
                self->m_gba_clicks++; // first: the host must see the click before it sees the foreground change
                SetForegroundWindow(gba); // Dolphin reads keys only with its window in front
            }
        return 0;
    case WM_LBUTTONUP:
    case WM_MBUTTONDOWN:
    case WM_MBUTTONUP: return 0;
    default: return DefWindowProcW(w, msg, wp, lp);
    }
}

void DolphinProcess::set_audio(int percent, bool muted) { m_audio = muted ? -1 : std::clamp(percent, 0, 100); }

void DolphinProcess::place(const GamePlacement& p) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_want = p;
}

void DolphinProcess::place_gba(const GamePlacement& p) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_want_gba = p;
}

bool DolphinProcess::take_still(GameStill& out, uint64_t after_sequence) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_still.sequence <= after_sequence || m_still.rgba.empty()) return false;
    out = m_still;
    return true;
}

bool DolphinProcess::capture(GameStill* out) {
    const HWND w = m_hwnd.load();
    if (!w || IsIconic(w)) return false;
    return m_grabber.grab(w, out, nullptr);
}

void DolphinProcess::store_still(GameStill& s) {
    std::lock_guard<std::mutex> lock(m_mutex);
    s.sequence = m_still.sequence + 1;
    std::swap(m_still, s);
    m_spare = std::move(s.rgba);
}

void DolphinProcess::tick() {
    if (m_close_requested.load()) return;
    const int64_t now = now_ms();
    const bool all = m_hwnd.load() && (!m_launch.gba || m_gba.load());
    if (now - m_last_find_ms >= (all ? 500 : 30)) {
        m_last_find_ms = now;
        if (HWND w = m_hwnd.load(); w && !IsWindow(w)) m_hwnd = NULL;
        if (HWND g = m_gba.load(); g && !IsWindow(g)) {
            m_gba = NULL;
            m_gba_shown = false;
            if (HWND c = m_cover.exchange(NULL)) DestroyWindow(c);
        }
        find_windows();
    }
    const HWND w = m_hwnd.load();
    if (w && !m_ready.load()) {
        if (!m_running_ms && dolphin_title_running(title_of(w))) {
            m_running_ms = now;
            PV_LOG("[%s] the game runs after %.2f s", id(), (now - m_spawn_ms) / 1000.0);
        }
        if (m_running_ms && now - m_running_ms >= kRestoreDelayMs) m_ready = true;
    }
    if (m_shown.load() && now - m_still_ms >= 1000) {
        GameStill s;
        s.rgba = std::move(m_spare);
        if (capture(&s)) store_still(s);
        else m_spare = std::move(s.rgba);
        m_still_ms = now;
    }
    // Put beyond every screen under the host's layer: the still follows the game.
    if (m_parked && now - m_still_ms >= kLiveStillMs) {
        GameStill s;
        s.rgba = std::move(m_spare);
        const int64_t t0 = now_us();
        if (capture(&s)) {
            store_still(s);
            m_live.count++;
            m_live.grab_ms += (now_us() - t0) / 1000.0;
        } else {
            m_spare = std::move(s.rgba);
        }
        m_still_ms = now;
    }
    if (m_parked != m_live.on) {
        if (m_parked) {
            m_live = LiveStills{true, now, 0, 0};
            PV_LOG("[%s] live picture under the host's layer: on (the TV window beyond every screen)", id());
        } else {
            const double secs = (now - m_live.since_ms) / 1000.0;
            PV_LOG("[%s] live picture under the host's layer: off after %.1f s, %d stills (%.1f a second, %.2f ms each)", id(), secs,
                   m_live.count, secs > 0 ? m_live.count / secs : 0.0, m_live.count ? m_live.grab_ms / m_live.count : 0.0);
            m_live.on = false;
        }
    }
    apply();
    apply_gba();
    if (m_reset_gba.exchange(false)) press_gba_reset();
}

void DolphinProcess::press_gba_reset() {
    const HWND g = m_gba.load();
    if (!g || !m_gba_shown.load()) {
        PV_LOG("[%s] Game Boy Advance not restarted: its window is not shown", id());
        m_gba_reset_fails++;
        return;
    }
    // Dolphin's hotkeys act for the window in front: the Game Boy Advance's, then its reset key, then
    // the window that was in front gets it back. Never sent when another window stays in front.
    const HWND before = GetForegroundWindow();
    const BOOL front = SetForegroundWindow(g);
    for (int i = 0; i < 25 && GetForegroundWindow() != g; i++) Sleep(10);
    if (GetForegroundWindow() != g) {
        PV_LOG("[%s] Game Boy Advance not restarted: its window could not be brought to the front (asked: %s)", id(), front ? "yes" : "no");
        m_gba_reset_fails++;
        return;
    }
    const int vk = m_launch.gba_reset_vk;
    if (!vk) {
        PV_LOG("[%s] Game Boy Advance not restarted: no free key for its reset hotkey", id());
        m_gba_reset_fails++;
        return;
    }
    Sleep(60);
    INPUT in[2] = {};
    for (INPUT& k : in) {
        k.type = INPUT_KEYBOARD;
        k.ki.wVk = (WORD)vk;
        k.ki.wScan = (WORD)MapVirtualKeyW((UINT)vk, MAPVK_VK_TO_VSC);
    }
    // The press only while the Game Boy Advance window is still in front (the player may have
    // clicked elsewhere meanwhile); the release always, so no key is left down.
    UINT down = 0;
    const bool still_front = GetForegroundWindow() == g;
    if (still_front) down = SendInput(1, &in[0], sizeof(INPUT));
    Sleep(120); // held long enough for Dolphin's hotkey poll
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    const UINT up = SendInput(1, &in[1], sizeof(INPUT));
    if (!still_front) {
        PV_LOG("[%s] Game Boy Advance not restarted: another window came to the front", id());
        m_gba_reset_fails++;
        return;
    }
    m_gba_resets++;
    PV_LOG("[%s] Game Boy Advance restart: its reset key sent (window in front: %s, keys sent: %u)", id(),
           GetForegroundWindow() == g ? "yes" : "no", down + up);
    if (before && before != g) SetForegroundWindow(before);
}

namespace {

// The rectangle on the screen for a placement, and whether it may be shown now.
struct Target {
    RECT rect{0, 0, 0, 0};
    bool laid_out = false;
};

Target target_of(HWND owner, const GamePlacement& want, SIZE owner_size) {
    Target t;
    const int width = want.client.right - want.client.left, height = want.client.bottom - want.client.top;
    POINT p{want.client.left, want.client.top};
    ClientToScreen(owner, &p);
    t.rect = RECT{p.x, p.y, p.x + width, p.y + height};
    t.laid_out = width > 0 && height > 0 && want.layout_size.cx == owner_size.cx && want.layout_size.cy == owner_size.cy;
    return t;
}

// Restores a minimised window exactly at `r` without activating it, or moves a shown one there.
void show_at(HWND w, const RECT& r) {
    if (IsIconic(w) || !IsWindowVisible(w)) {
        WINDOWPLACEMENT wp = {sizeof wp};
        GetWindowPlacement(w, &wp);
        wp.flags = 0;
        wp.showCmd = SW_SHOWNOACTIVATE;
        wp.rcNormalPosition = r;
        SetWindowPlacement(w, &wp);
    }
    SetWindowPos(w, NULL, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
}

} // namespace

void DolphinProcess::apply() {
    const HWND w = m_hwnd.load();
    const HWND owner = m_launch.owner;
    if (!w || !owner) return;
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
    const Target t = target_of(owner, want, m_owner_size);
    const bool show = want.visible && m_ready.load() && t.laid_out && now - m_owner_size_ms >= kResizeSettleMs && !IsIconic(owner);
    if (!show) {
        if (m_shown.load()) {
            GameStill s;
            s.rgba = std::move(m_spare);
            if (capture(&s)) store_still(s);
            else m_spare = std::move(s.rgba);
            m_still_ms = now;
            m_shown = false;
            m_applied = RECT{0, 0, 0, 0};
            if (!want.live) put_away(w);
        }
        // Under the host's layer with the TV drawn: beyond every screen, at the TV's size, still drawing.
        const bool park = want.live && m_ready.load() && !IsIconic(owner);
        if (park) {
            const int width = t.laid_out ? t.rect.right - t.rect.left : 0, height = t.laid_out ? t.rect.bottom - t.rect.top : 0;
            RECT now_at{};
            GetWindowRect(w, &now_at);
            const int pw = width > 0 ? width : now_at.right - now_at.left, ph = height > 0 ? height : now_at.bottom - now_at.top;
            const int x = GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN) + 64;
            const int y = GetSystemMetrics(SM_YVIRTUALSCREEN);
            const RECT beyond{x, y, x + pw, y + ph};
            if (pw > 0 && ph > 0 && (!m_parked || IsIconic(w) || !EqualRect(&now_at, &beyond))) show_at(w, beyond);
            m_parked = pw > 0 && ph > 0;
        } else if (m_parked) {
            put_away(w);
            m_parked = false;
        }
        return;
    }
    if (!m_shown.load() || !EqualRect(&t.rect, &m_applied)) {
        const bool first = !m_shown.load();
        show_at(w, t.rect);
        m_applied = t.rect;
        m_shown = true;
        m_parked = false;
        if (first)
            PV_LOG("[%s] TV picture shown at %ld,%ld %ldx%ld after %.2f s", id(), t.rect.left, t.rect.top, t.rect.right - t.rect.left,
                   t.rect.bottom - t.rect.top, (now - m_spawn_ms) / 1000.0);
    }
}

void DolphinProcess::apply_gba() {
    const HWND g = m_gba.load();
    const HWND owner = m_launch.owner;
    if (!g || !owner) return;
    GamePlacement want;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        want = m_want_gba;
    }
    const Target t = target_of(owner, want, m_owner_size);
    const bool show = want.visible && m_ready.load() && t.laid_out && now_ms() - m_owner_size_ms >= kResizeSettleMs && !IsIconic(owner);
    const HWND cover = m_cover.load();
    if (!show) {
        if (m_gba_shown.load() || (IsWindowVisible(g) && !IsIconic(g))) {
            if (cover) ShowWindow(cover, SW_HIDE);
            put_away(g);
            m_gba_shown = false;
            m_gba_applied = RECT{0, 0, 0, 0};
        }
        return;
    }
    if (!m_gba_shown.load() || !EqualRect(&t.rect, &m_gba_applied)) {
        show_at(g, t.rect);
        if (cover) {
            SetWindowPos(cover, NULL, t.rect.left, t.rect.top, t.rect.right - t.rect.left, t.rect.bottom - t.rect.top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            ShowWindow(cover, SW_SHOWNOACTIVATE);
        }
        if (!m_gba_shown.load())
            PV_LOG("[%s] Game Boy Advance screen shown at %ld,%ld %ldx%ld", id(), t.rect.left, t.rect.top, t.rect.right - t.rect.left,
                   t.rect.bottom - t.rect.top);
        m_gba_applied = t.rect;
        m_gba_shown = true;
    }
}

bool DolphinProcess::request_close() {
    // Turned off while Dolphin is still starting: its render window is waited for (the window
    // thread takes it as usual), then closed like a running game's. Never killed at once: the
    // memory card may be open.
    const int64_t t0 = now_ms();
    while ((!m_hwnd.load() || !IsWindow(m_hwnd.load())) && !process_exited() && now_ms() - t0 < kStartCloseWaitMs) Sleep(20);
    m_close_requested = true; // the window thread no longer places them
    const HWND w = m_hwnd.load();
    if (!w || !IsWindow(w)) {
        if (process_exited()) return true;
        // Still no render window: each visible top-level window of the process is asked to close.
        Closer c{m_pi.dwProcessId};
        EnumWindows(close_proc, (LPARAM)&c);
        PV_LOG("[%s] no render window after %lld ms: WM_CLOSE to %d window(s)", id(), (long long)(now_ms() - t0), c.posted);
        return c.posted > 0;
    }
    // Out of sight first (the host draws the still in their place), never waiting on Dolphin's
    // threads: then they can be given back without showing anywhere.
    if (HWND c = m_cover.load()) ShowWindowAsync(c, SW_HIDE);
    if (HWND g = m_gba.load(); g && IsWindow(g)) put_away(g, true);
    put_away(w, true); // from the TV's place or from beyond every screen (the window thread no longer places it)
    for (int i = 0; i < 40 && (!IsIconic(w) || (m_gba.load() && !IsIconic(m_gba.load()))); i++) Sleep(5);
    m_shown = false;
    m_gba_shown = false;
    // The windows are Dolphin's own again (closing never waits on the host's UI thread), then it is
    // asked to stop: WM_CLOSE on the render window stops the game and ends Dolphin in batch mode.
    DWORD_PTR result = 0;
    for (HWND x : {m_gba.load(), w})
        if (x && IsWindow(x)) {
            if (SendMessageTimeoutW(x, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 500, &result)) SetWindowLongPtrW(x, GWLP_HWNDPARENT, 0);
            else PV_LOG("[%s] a Dolphin window does not answer", id());
        }
    return PostMessageW(w, WM_CLOSE, 0, 0) != FALSE;
}

bool DolphinProcess::wait_exit(DWORD timeout_ms, DWORD* code, HANDLE cancel) {
    if (!m_pi.hProcess) return true;
    HANDLE hs[2] = {m_pi.hProcess, cancel};
    const DWORD r = WaitForMultipleObjects(cancel ? 2 : 1, hs, FALSE, timeout_ms);
    if (r != WAIT_OBJECT_0) return false;
    if (code) GetExitCodeProcess(m_pi.hProcess, code);
    return true;
}

bool DolphinProcess::process_exited() const { return m_pi.hProcess && WaitForSingleObject(m_pi.hProcess, 0) == WAIT_OBJECT_0; }

DWORD DolphinProcess::exit_code() const {
    DWORD c = 0;
    if (m_pi.hProcess) GetExitCodeProcess(m_pi.hProcess, &c);
    return c;
}

void DolphinProcess::kill() {
    if (m_pi.hProcess && !process_exited()) {
        if (m_job) TerminateJobObject(m_job, 0xDEAD);
        TerminateProcess(m_pi.hProcess, 0xDEAD);
        WaitForSingleObject(m_pi.hProcess, 2000);
    }
}

void DolphinProcess::close() {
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
    m_gba = NULL;
}

} // namespace pv::platform
