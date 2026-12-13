// Small Win32 helpers: UTF-8/UTF-16 conversion, error text, the
// single-instance lock and process-wide error-mode setup.
#pragma once

#include <cstdint>
#include <set>
#include <string>

namespace pv::platform {

std::wstring widen(const std::string& utf8);
std::string narrow(const std::wstring& wide);
std::string win_error(unsigned long code);

// Only one host may run: it alone owns the instance names, the job objects
// and the save locks. Holds a named mutex for the life of the object.
class SingleInstance {
public:
    SingleInstance();
    ~SingleInstance();
    bool acquired() const { return m_acquired; }
    // Brings the window of the already running host to the front.
    static void activate_existing(const wchar_t* window_title);

private:
    void* m_handle = nullptr;
    bool m_acquired = false;
};

// Games inherit this: a missing DLL or a crash becomes an exit code instead
// of a loader or error-report dialog on the desktop.
void set_quiet_error_mode();

// Where the mouse pointer is on the screen, whatever the windows do (false when unknown).
bool cursor_on_screen(long* x, long* y);

// Counts the left-button messages `window` gets (it must belong to this thread); take them once
// a frame. The engine drops a click that activates the window, the messages keep it.
void watch_left_button(void* window);
void take_left_button_messages(int* downs, int* ups);
// The left (primary) button is down on the device now, whichever window has the focus.
bool left_button_down_now();

// Vendor (high 16 bits) and product of every connected controller that XInput handles.
// Other interfaces list these controllers too.
std::set<uint32_t> xinput_devices();

} // namespace pv::platform
