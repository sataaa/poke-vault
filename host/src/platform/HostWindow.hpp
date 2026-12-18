// The app window's own frame on Win32: one procedure in front of the engine's (installed once)
// that removes the system's title bar, tells the system what each point of the window is (title
// strip, edges, the three buttons), keeps a maximised window on its monitor's work area, opens the
// system menu, and counts the left-button messages.
//
// Every message goes on to the engine's procedure (CallWindowProcW), except these, which it
// answers itself:
//   WM_NCCALCSIZE in fullscreen          the inside is the whole window
//   WM_NCMOUSEMOVE over minimise, close  the app draws their hover (maximise goes on: snap layouts)
//   WM_NCLBUTTONDOWN/DBLCLK/UP on a button  the app presses them; the system would track and draw its own
//   WM_NCRBUTTONUP on the strip, WM_SYSCHAR Alt+Space, SC_KEYMENU  the system menu at the strip (a
//                                        key menu without Alt+Space does nothing: there is no menu to show)
// WM_NCCALCSIZE, WM_NCHITTEST and WM_GETMINMAXINFO go on to it first and the answer is changed
// after; WM_NCACTIVATE goes on with lParam -1 (no frame of the system's to paint).
#pragma once

#include <functional>
#include <string>

#include "../app/WindowFrame.hpp"

namespace pv::platform::frame {

// Installs the procedure on the app window (once) and applies the frame.
void install(void* window);

// Borderless fullscreen: no strip and no frame. Told before the engine changes the window, both
// ways, and again with the engine's state after it. Going on, it notes whether the window was
// maximised.
void set_fullscreen(void* window, bool on);
bool fullscreen();
bool maximized_before_fullscreen();

// The frame as it is now: the window's inside, its display scale, maximised or not.
app::frame::Geometry geometry(void* window);
// The same for an inside of this size (the engine's picture, which follows the window a moment late).
app::frame::Geometry geometry(void* window, int width, int height);
unsigned dpi(void* window);
unsigned long style(void* window); // GWL_STYLE, for host.log

// The button under the pointer (Count: none), only while the pointer is over this window and
// nothing covers it there.
app::frame::Button pointed_button(void* window, const app::frame::Geometry& g);
// The button held down by the left button now (Count: none).
app::frame::Button held_button();
// The next button pressed and released over itself (Count: none left). The procedure only
// queues them; the app acts on each in its frame.
app::frame::Button take_click();

// Minimise (not while minimised or fullscreen), maximise or restore, as the system menu does.
void minimize(void* window);
void toggle_maximize(void* window); // at once (a second toggle in the same frame undoes it)
void maximize(void* window); // at once, not through the message queue
bool maximized(void* window);
bool minimized(void* window);


// How many times the system menu was opened, and where (screen), for host.log.
struct MenuNote {
    int count = 0;
    int x = 0, y = 0;
    bool by_key = false;
};
MenuNote menu_note();

// The process that owns the foreground window (0: none), and the window itself.
unsigned long foreground_process(void** window);
unsigned long own_process();

// Thread of the window procedure (for host.log).
unsigned long window_thread(void* window);

// Windows ending the session (log off, restart, shut down). On WM_QUERYENDSESSION, while
// `games_running` says so, the window gives Windows `reason` (Windows then waits and shows it).
// On WM_ENDSESSION, when the session really ends, `end` runs on the window's thread before the
// message returns (after it the process may be ended at any time): it turns the games off and
// stores their saves.
void on_end_session(std::function<bool()> games_running, std::function<void()> end, std::wstring reason);
// The reason Windows shows if it ends the session while the app stores the saves at its close.
void block_end_session(void* window);
void unblock_end_session(void* window);
// Handles the window's messages for up to `ms` milliseconds (the app waiting at its close stays a
// window that answers, and still sees Windows ending the session).
void pump_messages(int ms);

} // namespace pv::platform::frame
