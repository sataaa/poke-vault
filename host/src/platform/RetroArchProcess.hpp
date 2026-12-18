// One official RetroArch process and its window, shown inside the host's window.
//
// RetroArch's window stays a top-level window of its own (it must be the foreground window
// to read the keyboard). The host makes it its own: owned by the host window, a tool window
// (no taskbar button), layered. The generated config already creates it fully transparent and
// beyond every screen, so nothing is visible until the host has placed it exactly over the drawn
// screen and its first frame is there. Showing and hiding change its transparency only; the game
// keeps running. Its GWL_STYLE is never set (that raced RetroArch's own ShowWindow); only its
// extended style (tool window, layered) and its owner change.
//
// Threads: a window thread per process watches RetroArch's windows (WinEvent hooks), makes its
// window the host's, finds the first frame, follows the host window and applies what the UI asks
// for. Calls into RetroArch's window that wait for its message loop run there, never on the UI
// thread. The one exception is request_close() on the session worker at Turn off: it hides the
// window, gives it back (only after a WM_NULL probe with a time limit shows RetroArch answering)
// and posts WM_CLOSE.
#pragma once

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "FirstFrame.hpp"
#include "GameEnvironment.hpp"

namespace pv::platform {

struct RetroArchLaunch {
    std::string instance_id;
    std::filesystem::path exe, config, core, session_dir;
    std::wstring content; // a ROM file, or "<zip>#<file inside>"
    std::vector<std::string> arguments; // more of RetroArch's options (ASCII), before the content
    GameVariables environment;
    HWND owner = NULL; // the host window
    // A touch screen game (the Nintendo DS): while its window is not in front, a cover of ours lies
    // over it, so the click that brings it to the front never reaches the game as a touch.
    bool touch_cover = false;
};

// A picture of the game window, RGBA.
struct GameStill {
    uint32_t width = 0, height = 0;
    uint64_t sequence = 0;
    std::vector<uint8_t> rgba;
};

// Where the UI wants the game window: the drawn screen in the host window's client area, in
// physical pixels, for the client size it was laid out for.
struct GamePlacement {
    RECT client{0, 0, 0, 0};
    SIZE layout_size{0, 0};
    bool visible = false;
    // Hidden under the host's own layer (a menu, a dialog, the Pokédex) while its screen is drawn: the
    // still is taken again at the game's frame rate, so the picture under the layer stays live.
    bool live = false;
    bool operator==(const GamePlacement& o) const {
        return EqualRect(&client, &o.client) && layout_size.cx == o.layout_size.cx && layout_size.cy == o.layout_size.cy &&
               visible == o.visible && live == o.live;
    }
};

// How often a hidden game's still is taken again while the host's layer is over it: the games'
// frame rate (about 60 a second).
constexpr int kLiveStillMs = 16;

// A picture of a game window (PrintWindow, as the window last presented it; it works while the
// window is transparent or beyond every screen) into one bitmap kept between pictures.
class WindowGrabber {
public:
    WindowGrabber() = default;
    ~WindowGrabber();
    WindowGrabber(const WindowGrabber&) = delete;
    WindowGrabber& operator=(const WindowGrabber&) = delete;
    // RGBA into `out` (its buffer reused); `first_frame` (may be null): whether it is a real picture.
    bool grab(HWND w, GameStill* out, bool* first_frame);

private:
    HDC m_dc = NULL;
    HBITMAP m_bmp = NULL;
    HGDIOBJ m_old = NULL;
    void* m_bits = nullptr;
    int m_w = 0, m_h = 0;
};

// The live picture's account for host.log: how many stills were taken and how long they took.
struct LiveStills {
    bool on = false;
    int64_t since_ms = 0;
    int count = 0;
    double grab_ms = 0;
};

class RetroArchProcess {
public:
    // How long after its window appeared a game that shows only white or black counts as started.
    static constexpr int kReadyFallbackMs = 2000;
    // The window comes back after the host window's size has been still this long.
    static constexpr int kResizeSettleMs = 100;

    explicit RetroArchProcess(RetroArchLaunch launch);
    ~RetroArchProcess(); // kills the game if alive and stops the window thread
    RetroArchProcess(const RetroArchProcess&) = delete;
    RetroArchProcess& operator=(const RetroArchProcess&) = delete;

    const RetroArchLaunch& launch() const { return m_launch; }

    // Starts RetroArch in a kill-on-close job with the session folder as its working folder,
    // after the window thread watches for its windows.
    bool spawn(std::string* err);

    bool window_ready() const { return m_ready.load(); } // owned, and its first frame is there
    bool window_shown() const { return m_alpha_on.load(); }
    HWND window() const { return m_hwnd.load(); }
    void set_audio(int percent, bool muted);
    void place(const GamePlacement& p); // any thread
    bool take_still(GameStill& out, uint64_t after_sequence);

    // Hides the window over a still, gives it back its independence and asks RetroArch to
    // quit (WM_CLOSE: it writes the save). False when there is no window to close.
    bool request_close();
    bool wait_exit(DWORD timeout_ms, DWORD* code, HANDLE cancel = NULL);
    bool process_exited() const;
    DWORD exit_code() const;
    void kill();
    DWORD pid() const { return m_pi.dwProcessId; }
    HANDLE process() const { return m_pi.hProcess; }
    // Left clicks the touch cover took (each only brought the game's window to the front).
    int cover_clicks() const { return m_cover_clicks.load(); }

    // Stops the window thread and closes every handle; kills the game if alive.
    void close();

private:
    void window_main();
    void on_event(DWORD event, HWND hwnd);
    void take_window(HWND w);
    void tick();
    void apply(bool from_move);
    void update_cover(); // the touch cover over the window while it is not in front
    static LRESULT CALLBACK cover_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp);
    bool capture(GameStill* out, bool* first_frame);
    void store_still(GameStill& s); // the newest still for the UI (its old buffer kept for the next)
    void set_alpha(bool on);
    const char* id() const { return m_launch.instance_id.c_str(); }

    static void CALLBACK hook_proc(HWINEVENTHOOK, DWORD event, HWND hwnd, LONG obj, LONG child, DWORD, DWORD);

    RetroArchLaunch m_launch;
    PROCESS_INFORMATION m_pi = {};
    HANDLE m_job = NULL, m_stop = NULL, m_hooked = NULL;
    std::thread m_thread;
    std::atomic<HWND> m_hwnd{NULL};
    HWND m_cover = NULL; // the touch cover (window thread only)
    RECT m_cover_at{0, 0, 0, 0};
    bool m_cover_shown = false;
    bool m_cover_paused = false; // bringing the game to the front failed: no cover until it is in front again
    std::atomic<int> m_cover_clicks{0};
    std::atomic<bool> m_ready{false}, m_alpha_on{false}, m_close_requested{false}, m_closed_window{false};
    int64_t m_spawn_ms = 0, m_shown_ms = 0;

    std::mutex m_mutex; // guards m_want, m_still
    GamePlacement m_want;
    GameStill m_still;

    // Window thread only.
    RECT m_applied{0, 0, 0, 0};
    SIZE m_owner_size{0, 0};
    int64_t m_owner_size_ms = 0;
    int64_t m_still_ms = 0;
    WindowGrabber m_grabber;
    std::vector<uint8_t> m_spare; // the buffer of the still before, filled again by the next
    LiveStills m_live;
    std::atomic<int> m_audio{-1}; // gain percent, or -1 when muted
};

} // namespace pv::platform
