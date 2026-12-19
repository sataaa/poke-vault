// One official Dolphin process (a GameCube game) and its windows, shown inside the host's window.
//
// Dolphin runs in batch mode with its own user folder (-u): its main window is never shown, the
// game draws into a top-level render window, and the Game Boy Advance in port 2 gets a window
// of its own (frameless and without a taskbar button from its first frame, from the session's
// Qt.ini). Dolphin is started minimised, so its render window, white until Direct3D presents,
// is never seen: it is made the host's (owned, a tool window, no caption or frame) while it is
// still minimised, and restored over the TV's screen once its title says the game runs.
//
// Showing and hiding minimise and restore it (the game keeps running). Hidden under the host's own
// layer (a menu, a dialog) while the TV is drawn, it is put beyond every screen instead, where it
// keeps presenting, and its still follows the game. The Game Boy Advance
// window gets a cover of ours that eats right-clicks (its menu could load a state into the
// linked game) and gives it the focus on a left click.
//
// Threads: a window thread per process finds the windows, follows the host window, applies
// what the UI asks for and owns the cover. Nothing here waits on the UI thread.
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

#include "GameEnvironment.hpp"
#include "RetroArchProcess.hpp" // GamePlacement, GameStill

namespace pv::platform {

struct DolphinLaunch {
    std::string instance_id;
    std::filesystem::path exe, user, disc, session_dir;
    bool gba = false; // a Game Boy Advance in port 2: its window is looked for too
    int gba_reset_vk = 0; // the key Dolphin's Game Boy Advance reset hotkey is bound to (0: none)
    HWND owner = NULL;
};

// What the title of Dolphin's render window says: the game runs once it has Dolphin's "|" parts.
bool dolphin_title_running(const std::wstring& title);
// A Dolphin window's title: the render window ("Dolphin ...") or a Game Boy Advance ("GBA2 | ...").
bool dolphin_render_title(const std::wstring& title);
bool dolphin_gba_title(const std::wstring& title, int port);

class DolphinProcess {
public:
    // How long after its title says the game runs the render window is restored (Direct3D has
    // presented by then).
    static constexpr int kRestoreDelayMs = 300;
    static constexpr int kResizeSettleMs = 100;
    // Turned off before the render window is there: how long it is waited for.
    static constexpr int kStartCloseWaitMs = 5000;

    explicit DolphinProcess(DolphinLaunch launch);
    ~DolphinProcess();
    DolphinProcess(const DolphinProcess&) = delete;
    DolphinProcess& operator=(const DolphinProcess&) = delete;

    const DolphinLaunch& launch() const { return m_launch; }
    bool spawn(std::string* err);

    bool window_ready() const { return m_ready.load(); }
    bool window_shown() const { return m_shown.load(); }
    HWND window() const { return m_hwnd.load(); }
    HWND gba_window() const { return m_gba.load(); }
    bool gba_shown() const { return m_gba_shown.load(); }
    // Whether `w` is one of its windows (the TV, the Game Boy Advance or its cover).
    bool owns(HWND w) const;
    void set_audio(int percent, bool muted);
    void place(const GamePlacement& tv); // any thread
    void place_gba(const GamePlacement& gba);
    bool take_still(GameStill& out, uint64_t after_sequence);
    // Right-clicks the cover ate (the menu it keeps away), for the checks.
    int menus_blocked() const { return m_menus_blocked.load(); }
    // Left clicks on the cover (each put the Game Boy Advance window in front): the host gives that game the keys.
    int gba_clicks() const { return m_gba_clicks.load(); }
    // Restarts the Game Boy Advance as its power switch would: the window thread puts its window in
    // front and presses the key Dolphin's own "GBA Core/Reset" hotkey is bound to in the session.
    void reset_gba() { m_reset_gba = true; }
    int gba_resets() const { return m_gba_resets.load(); }
    int gba_reset_fails() const { return m_gba_reset_fails.load(); } // asked, but its reset key was not sent

    // Gives the windows back and asks Dolphin to stop (WM_CLOSE to the render window: the game
    // stops, the memory card and the Game Boy Advance save are written, Dolphin exits). While
    // Dolphin is still starting, its render window is waited for (kStartCloseWaitMs), then any
    // visible window of the process gets WM_CLOSE. False when nothing could be asked.
    bool request_close();
    bool wait_exit(DWORD timeout_ms, DWORD* code, HANDLE cancel = NULL);
    bool process_exited() const;
    DWORD exit_code() const;
    void kill();
    DWORD pid() const { return m_pi.dwProcessId; }
    HANDLE process() const { return m_pi.hProcess; }
    void close();

private:
    void window_main();
    void tick();
    void find_windows();
    void take_render(HWND w);
    void take_gba(HWND w);
    void apply();
    void apply_gba();
    bool capture(GameStill* out);
    void make_cover();
    void press_gba_reset();
    const char* id() const { return m_launch.instance_id.c_str(); }
    static LRESULT CALLBACK cover_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp);

    DolphinLaunch m_launch;
    PROCESS_INFORMATION m_pi = {};
    HANDLE m_job = NULL, m_stop = NULL, m_started = NULL;
    std::thread m_thread;
    std::atomic<HWND> m_hwnd{NULL}, m_gba{NULL}, m_cover{NULL};
    std::atomic<bool> m_ready{false}, m_shown{false}, m_gba_shown{false}, m_close_requested{false};
    std::atomic<int> m_audio{-1};
    std::atomic<int> m_menus_blocked{0}, m_gba_clicks{0}, m_gba_resets{0}, m_gba_reset_fails{0};
    std::atomic<bool> m_reset_gba{false};
    int64_t m_spawn_ms = 0, m_running_ms = 0, m_last_find_ms = 0;

    std::mutex m_mutex; // guards m_want, m_want_gba, m_still
    GamePlacement m_want, m_want_gba;
    GameStill m_still;

    // Window thread only.
    RECT m_applied{0, 0, 0, 0}, m_gba_applied{0, 0, 0, 0};
    SIZE m_owner_size{0, 0};
    int64_t m_owner_size_ms = 0, m_still_ms = 0;
    // Hidden under the host's layer with its screen drawn: the TV window is not minimised but put
    // beyond every screen, where it keeps drawing, and its still is taken at the game's frame rate.
    bool m_parked = false;
    WindowGrabber m_grabber;
    std::vector<uint8_t> m_spare;
    LiveStills m_live;
    void store_still(GameStill& s);
};

} // namespace pv::platform
