#include "HostWindow.hpp"

#include <algorithm>
#include <atomic>
#include <mutex>
#include <vector>

#include "Win32Util.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <shellapi.h>

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "shell32.lib")

namespace pv::platform {

namespace {

using app::frame::Button;
using app::frame::Hit;

WNDPROC g_before = nullptr; // the engine's procedure: the messages this one does not answer go on to it
HWND g_window = nullptr;
std::atomic<bool> g_fullscreen{false}, g_was_maximized{false};
std::atomic<int> g_held{(int)Button::Count};
std::mutex g_clicks_mutex;
app::frame::ClickQueue g_clicks; // released over the button pressed, in order
std::atomic<int> g_button_downs{0}, g_button_ups{0};
std::atomic<int> g_menu_count{0}, g_menu_x{0}, g_menu_y{0};
std::atomic<bool> g_menu_by_key{false};
std::function<bool()> g_games_running;
std::function<void()> g_end_session;
std::wstring g_end_reason;
bool g_blocked = false, g_ending = false; // the window's thread only

constexpr DWORD kBorderColor = 34;          // DWMWA_BORDER_COLOR (Windows 11)
constexpr COLORREF kColorNone = 0xFFFFFFFE; // DWMWA_COLOR_NONE

unsigned dpi_of(HWND w) {
    const UINT dpi = GetDpiForWindow(w);
    return dpi ? dpi : 96;
}

bool framed(HWND w) {
    return !g_fullscreen.load() && (GetWindowLongPtrW(w, GWL_STYLE) & WS_CAPTION) == WS_CAPTION;
}

app::frame::Geometry geometry_of(HWND w) {
    RECT c{};
    GetClientRect(w, &c);
    return app::frame::geometry(c.right, c.bottom, dpi_of(w), IsZoomed(w) != FALSE, !framed(w));
}

Button button_of(WPARAM hit) {
    switch (hit) {
    case HTMINBUTTON: return Button::Minimize;
    case HTMAXBUTTON: return Button::Maximize;
    case HTCLOSE: return Button::Close;
    default: return Button::Count;
    }
}

LRESULT hit_code(Hit h) {
    switch (h) {
    case Hit::Caption: return HTCAPTION;
    case Hit::Top: return HTTOP;
    case Hit::TopLeft: return HTTOPLEFT;
    case Hit::TopRight: return HTTOPRIGHT;
    case Hit::Minimize: return HTMINBUTTON;
    case Hit::Maximize: return HTMAXBUTTON;
    case Hit::Close: return HTCLOSE;
    case Hit::Client: break;
    }
    return HTCLIENT;
}

// The monitor's edges that hold a taskbar set to hide itself.
unsigned ask_autohide_edges(const RECT& monitor) {
    APPBARDATA abd = {sizeof abd};
    if (!(SHAppBarMessage(ABM_GETSTATE, &abd) & ABS_AUTOHIDE)) return 0;
    unsigned edges = 0;
    const struct {
        UINT edge;
        unsigned bit;
    } all[] = {{ABE_LEFT, app::frame::kLeft}, {ABE_TOP, app::frame::kTop}, {ABE_RIGHT, app::frame::kRight}, {ABE_BOTTOM, app::frame::kBottom}};
    for (const auto& e : all) {
        APPBARDATA q = {sizeof q};
        q.uEdge = e.edge;
        q.rc = monitor;
        if (SHAppBarMessage(ABM_GETAUTOHIDEBAREX, &q)) edges |= e.bit;
    }
    return edges;
}

// The same, asked once per monitor and kept until the system says a setting changed (a taskbar
// set to hide or show itself, moved, a display added): not asked on every size calculation.
struct AutoHide {
    HMONITOR monitor;
    unsigned edges;
};
std::vector<AutoHide> g_autohide; // only the window's thread uses it

unsigned autohide_edges(HMONITOR monitor, const RECT& area) {
    for (const AutoHide& a : g_autohide)
        if (a.monitor == monitor) return a.edges;
    const unsigned edges = ask_autohide_edges(area);
    g_autohide.push_back({monitor, edges});
    return edges;
}

void open_menu(HWND w, int x, int y, bool by_key) {
    HMENU menu = GetSystemMenu(w, FALSE);
    if (!menu) return;
    const bool zoomed = IsZoomed(w) != FALSE, iconic = IsIconic(w) != FALSE, full = g_fullscreen.load();
    auto enable = [&](UINT item, bool on) { EnableMenuItem(menu, item, MF_BYCOMMAND | (on ? MF_ENABLED : MF_GRAYED)); };
    enable(SC_RESTORE, (zoomed || iconic) && !full);
    enable(SC_MOVE, !zoomed && !iconic && !full);
    enable(SC_SIZE, !zoomed && !iconic && !full);
    enable(SC_MINIMIZE, !iconic && !full);
    enable(SC_MAXIMIZE, !zoomed && !full);
    enable(SC_CLOSE, true);
    SetMenuDefaultItem(menu, SC_CLOSE, FALSE);
    g_menu_x = x, g_menu_y = y, g_menu_by_key = by_key;
    g_menu_count++;
    const UINT align = GetSystemMetrics(SM_MENUDROPALIGNMENT) ? TPM_RIGHTALIGN : TPM_LEFTALIGN;
    // The menu's window must be in front, or a click elsewhere would not close the menu. The menu
    // runs its own message loop on the window's thread; the app's frames go on meanwhile (they run
    // on another thread).
    SetForegroundWindow(w);
    const int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | align, x, y, 0, w, nullptr);
    PostMessageW(w, WM_NULL, 0, 0); // as the system's own menu does: the next click is the window's again
    if (cmd) PostMessageW(w, WM_SYSCOMMAND, (WPARAM)cmd, 0); // Close goes the way of the close box
}

// The system menu from the keyboard: under the left end of the strip.
void open_menu_by_key(HWND w) {
    const app::frame::Geometry g = geometry_of(w);
    POINT p{0, g.strip};
    ClientToScreen(w, &p);
    open_menu(w, p.x, p.y, true);
}

LRESULT CALLBACK host_proc(HWND w, UINT message, WPARAM wp, LPARAM lp) {
    switch (message) {
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        g_button_downs++;
        break;
    case WM_LBUTTONUP:
        g_button_ups++;
        g_held = (int)Button::Count;
        break;

    case WM_NCCALCSIZE: {
        if (!wp || !framed(w)) {
            if (wp && g_fullscreen.load()) return 0; // fullscreen: the inside is the whole window
            break;
        }
        auto* p = reinterpret_cast<NCCALCSIZE_PARAMS*>(lp);
        const RECT window = p->rgrc[0];
        // The system's frame on the left, right and bottom (invisible, it resizes and casts the
        // shadow); no title bar and no top edge: the strip is drawn in the window.
        const LRESULT r = CallWindowProcW(g_before, w, message, wp, lp);
        const int side = p->rgrc[0].left - window.left; // the system's frame on one side
        p->rgrc[0].top = window.top;
        if (IsZoomed(w)) {
            // A maximised window reaches past its monitor by its frame on every side: the inside
            // is the work area (a thin line left free on the edge of a hidden taskbar).
            const HMONITOR monitor = MonitorFromRect(&window, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi = {sizeof mi};
            if (monitor && GetMonitorInfoW(monitor, &mi)) {
                const app::frame::Rect in = app::frame::maximized_inside(
                    {mi.rcWork.left, mi.rcWork.top, mi.rcWork.right, mi.rcWork.bottom}, autohide_edges(monitor, mi.rcMonitor));
                p->rgrc[0] = RECT{in.left, in.top, in.right, in.bottom};
            } else {
                p->rgrc[0].top = window.top + side; // no monitor known: the frame off the top too, as off the sides
            }
        }
        return r;
    }

    case WM_NCHITTEST: {
        if (!framed(w)) break;
        // The system's own frame first: the left, right and bottom edges and their corners.
        const LRESULT sys = CallWindowProcW(g_before, w, message, wp, lp);
        if (sys != HTCLIENT) return sys;
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(w, &pt);
        return hit_code(app::frame::hit_test(geometry_of(w), pt.x, pt.y));
    }

    case WM_NCACTIVATE:
        // The system paints no frame of its own (there is none to see).
        if (framed(w)) return CallWindowProcW(g_before, w, message, wp, -1);
        break;

    case WM_NCMOUSEMOVE:
        // Minimise and close are drawn and answered by the app; maximise goes on to the system,
        // which shows its snap layouts over it.
        if (wp == HTMINBUTTON || wp == HTCLOSE) return 0;
        break;

    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        if (const Button b = button_of(wp); b != Button::Count) {
            g_held = (int)b;
            return 0; // the system never tracks (or draws) a button of its own
        }
        break;

    case WM_NCLBUTTONUP:
        if (const Button b = button_of(wp); b != Button::Count) {
            if (g_held.exchange((int)Button::Count) == (int)b) { // released over the one pressed
                std::lock_guard<std::mutex> lock(g_clicks_mutex);
                g_clicks.push(b);
            }
            return 0;
        }
        g_held = (int)Button::Count;
        break;

    case WM_NCRBUTTONUP:
        if (wp == HTCAPTION && framed(w)) {
            open_menu(w, GET_X_LPARAM(lp), GET_Y_LPARAM(lp), false);
            return 0;
        }
        break;

    case WM_SYSCHAR:
        if (wp == ' ') { // Alt+Space
            open_menu_by_key(w);
            return 0;
        }
        break;

    case WM_SYSCOMMAND:
        if ((wp & 0xFFF0) == SC_KEYMENU) {
            // Alt+Space: the system menu. Alt or F10 alone (and Alt with a letter) would put the
            // window in a menu mode with nothing to show (no menu bar, no title bar icon), where the
            // keys seem dead until Alt or Esc: they do nothing.
            if (lp == ' ') open_menu_by_key(w);
            return 0;
        }
        break;

    case WM_QUERYENDSESSION:
        // Windows asks before it ends the session: with games running it is told why to wait.
        if (!g_blocked && g_games_running && g_games_running() && !g_end_reason.empty())
            g_blocked = ShutdownBlockReasonCreate(w, g_end_reason.c_str()) != FALSE;
        break;

    case WM_ENDSESSION:
        if (wp && !g_ending && g_end_session) {
            g_ending = true;
            g_end_session(); // the saves are stored before this message returns
        }
        if (g_blocked) {
            ShutdownBlockReasonDestroy(w);
            g_blocked = false;
        }
        break;

    case WM_SETTINGCHANGE:
    case WM_DISPLAYCHANGE:
        g_autohide.clear(); // a taskbar may hide itself now, or a monitor have come or gone
        break;

    case WM_GETMINMAXINFO: {
        const LRESULT r = CallWindowProcW(g_before, w, message, wp, lp);
        if (framed(w)) {
            // The smallest window keeps a page of 1280 x 720 below the strip; the system's frame
            // is only on the sides and the bottom.
            auto* mm = reinterpret_cast<MINMAXINFO*>(lp);
            const unsigned dpi = dpi_of(w);
            const int pad = GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
            const int bx = GetSystemMetricsForDpi(SM_CXSIZEFRAME, dpi) + pad, by = GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + pad;
            const app::frame::Size in = app::frame::min_inside(dpi);
            mm->ptMinTrackSize.x = in.w + 2 * bx;
            mm->ptMinTrackSize.y = in.h + by;
        }
        return r;
    }
    default: break;
    }
    return CallWindowProcW(g_before, w, message, wp, lp);
}

void apply(HWND w) {
    SetWindowPos(w, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
}

} // namespace

namespace frame {

void install(void* window) {
    const HWND w = static_cast<HWND>(window);
    if (g_before || !w) return;
    g_window = w;
    g_before = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(w, GWLP_WNDPROC, (LONG_PTR)host_proc));
    // Windows 11 draws a thin border that changes colour with the focus: none.
    const COLORREF none = kColorNone;
    DwmSetWindowAttribute(w, kBorderColor, &none, sizeof none);
    apply(w);
}

void set_fullscreen(void* window, bool on) {
    const HWND w = static_cast<HWND>(window);
    if (on && !g_fullscreen.load()) g_was_maximized = w && IsZoomed(w); // however fullscreen comes
    g_fullscreen = on;
    if (w) apply(w);
}

bool fullscreen() { return g_fullscreen.load(); }

bool maximized_before_fullscreen() { return g_was_maximized.load(); }

app::frame::Geometry geometry(void* window) { return geometry_of(static_cast<HWND>(window)); }

app::frame::Geometry geometry(void* window, int width, int height) {
    const HWND w = static_cast<HWND>(window);
    return app::frame::geometry(width, height, dpi_of(w), IsZoomed(w) != FALSE, !framed(w));
}

unsigned dpi(void* window) { return dpi_of(static_cast<HWND>(window)); }

unsigned long style(void* window) { return (unsigned long)GetWindowLongPtrW(static_cast<HWND>(window), GWL_STYLE); }

Button pointed_button(void* window, const app::frame::Geometry& g) {
    const HWND w = static_cast<HWND>(window);
    POINT p;
    if (!w || !GetCursorPos(&p)) return Button::Count;
    // Which window is under the pointer: asked again when the pointer moves, and every tenth of a
    // second for a window that comes or goes over a pointer standing still.
    static POINT last{-99999, -99999};
    static ULONGLONG asked = 0;
    static bool ours = false;
    const ULONGLONG now = GetTickCount64();
    if (p.x != last.x || p.y != last.y || now - asked >= 100) {
        last = p, asked = now;
        ours = WindowFromPoint(p) == w;
    }
    if (!ours) return Button::Count;
    ScreenToClient(w, &p);
    for (Button b : {Button::Minimize, Button::Maximize, Button::Close})
        if (g.button(b).contains(p.x, p.y) && app::frame::hit_test(g, p.x, p.y) != Hit::Top &&
            app::frame::hit_test(g, p.x, p.y) != Hit::TopRight)
            return b;
    return Button::Count;
}

Button held_button() {
    // Released where the window hears nothing (over another program): nothing is held any more once
    // the button has been up for a moment. Not at once: the release over the button itself may
    // still be on its way in the message queue.
    static ULONGLONG up_since = 0;
    if (g_held.load() == (int)Button::Count || left_button_down_now()) {
        up_since = 0;
    } else {
        const ULONGLONG now = GetTickCount64();
        if (!up_since) up_since = now;
        else if (now - up_since > 150) g_held = (int)Button::Count, up_since = 0;
    }
    return (Button)g_held.load();
}

Button take_click() {
    std::lock_guard<std::mutex> lock(g_clicks_mutex);
    return g_clicks.pop();
}

void minimize(void* window) {
    const HWND w = static_cast<HWND>(window);
    if (IsIconic(w) || g_fullscreen.load()) return; // as the system menu: not while minimised or fullscreen
    PostMessageW(w, WM_SYSCOMMAND, SC_MINIMIZE, 0);
}

void maximize(void* window) { ShowWindow(static_cast<HWND>(window), SW_MAXIMIZE); }

bool minimized(void* window) { return IsIconic(static_cast<HWND>(window)) != FALSE; }

void toggle_maximize(void* window) {
    // Sent, not posted: done when this returns (the frame waits for the window's thread), so a
    // second click in the same frame undoes it.
    const HWND w = static_cast<HWND>(window);
    SendMessageW(w, WM_SYSCOMMAND, IsZoomed(w) ? SC_RESTORE : SC_MAXIMIZE, 0);
}

bool maximized(void* window) { return IsZoomed(static_cast<HWND>(window)) != FALSE; }

MenuNote menu_note() { return MenuNote{g_menu_count.load(), g_menu_x.load(), g_menu_y.load(), g_menu_by_key.load()}; }

unsigned long foreground_process(void** window) {
    const HWND f = GetForegroundWindow();
    if (window) *window = f;
    DWORD pid = 0;
    if (f) GetWindowThreadProcessId(f, &pid);
    return pid;
}

unsigned long own_process() { return GetCurrentProcessId(); }

unsigned long window_thread(void* window) { return GetWindowThreadProcessId(static_cast<HWND>(window), nullptr); }

void on_end_session(std::function<bool()> games_running, std::function<void()> end, std::wstring reason) {
    g_games_running = std::move(games_running);
    g_end_session = std::move(end);
    g_end_reason = std::move(reason);
}

void block_end_session(void* window) {
    if (g_blocked || g_end_reason.empty()) return;
    g_blocked = ShutdownBlockReasonCreate(static_cast<HWND>(window), g_end_reason.c_str()) != FALSE;
}

void unblock_end_session(void* window) {
    if (!g_blocked) return;
    ShutdownBlockReasonDestroy(static_cast<HWND>(window));
    g_blocked = false;
}

void pump_messages(int ms) {
    MsgWaitForMultipleObjects(0, nullptr, FALSE, (DWORD)std::max(0, ms), QS_ALLINPUT);
    MSG m;
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
        if (m.message == WM_QUIT) { // kept for the engine
            PostQuitMessage((int)m.wParam);
            break;
        }
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
}

} // namespace frame

// The left-button count goes through the same procedure.
void watch_left_button(void* window) { frame::install(window); }

void take_left_button_messages(int* downs, int* ups) {
    *downs = g_button_downs.exchange(0);
    *ups = g_button_ups.exchange(0);
}

} // namespace pv::platform
