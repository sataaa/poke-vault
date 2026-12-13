#include "Win32Util.hpp"

#include <atomic>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace pv::platform {

std::wstring widen(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), NULL, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

std::string narrow(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), NULL, 0, NULL, NULL);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, NULL, NULL);
    return s;
}

std::string win_error(unsigned long code) {
    char buf[256] = {0};
    DWORD n = FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, code, 0, buf,
                             (DWORD)sizeof(buf), NULL);
    while (n > 0 && (buf[n - 1] == '\r' || buf[n - 1] == '\n')) buf[--n] = '\0';
    return std::string(buf) + " (" + std::to_string(code) + ")";
}

SingleInstance::SingleInstance() {
    HANDLE h = CreateMutexW(NULL, TRUE, L"Local\\PokeVault.Host");
    m_handle = h;
    m_acquired = h && GetLastError() != ERROR_ALREADY_EXISTS;
}

SingleInstance::~SingleInstance() {
    if (m_handle) {
        if (m_acquired) ReleaseMutex((HANDLE)m_handle);
        CloseHandle((HANDLE)m_handle);
    }
}

void SingleInstance::activate_existing(const wchar_t* window_title) {
    HWND w = FindWindowW(NULL, window_title);
    if (w) {
        ShowWindow(w, SW_RESTORE);
        SetForegroundWindow(w);
    }
}

std::set<uint32_t> xinput_devices() {
    std::set<uint32_t> out;
    UINT count = 0;
    if (GetRawInputDeviceList(nullptr, &count, sizeof(RAWINPUTDEVICELIST)) != 0 || count == 0) return out;
    std::vector<RAWINPUTDEVICELIST> devices(count);
    const UINT got = GetRawInputDeviceList(devices.data(), &count, sizeof(RAWINPUTDEVICELIST));
    if (got == (UINT)-1) return out;
    for (UINT i = 0; i < got; i++) {
        if (devices[i].dwType != RIM_TYPEHID) continue;
        wchar_t name[512] = L"";
        UINT size = 512;
        if ((int)GetRawInputDeviceInfoW(devices[i].hDevice, RIDI_DEVICENAME, name, &size) <= 0) continue;
        if (!wcsstr(name, L"IG_") && !wcsstr(name, L"ig_")) continue; // Windows marks XInput devices this way
        RID_DEVICE_INFO info = {};
        info.cbSize = size = sizeof info;
        if ((int)GetRawInputDeviceInfoW(devices[i].hDevice, RIDI_DEVICEINFO, &info, &size) <= 0) continue;
        out.insert(info.hid.dwVendorId << 16 | info.hid.dwProductId);
    }
    return out;
}

void set_quiet_error_mode() { SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX); }

namespace {
WNDPROC g_button_proc_before = nullptr;
std::atomic<int> g_button_downs{0}, g_button_ups{0};

LRESULT CALLBACK button_proc(HWND w, UINT message, WPARAM wp, LPARAM lp) {
    if (message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK) g_button_downs++;
    else if (message == WM_LBUTTONUP) g_button_ups++;
    return CallWindowProcW(g_button_proc_before, w, message, wp, lp);
}
} // namespace

void watch_left_button(void* window) {
    if (g_button_proc_before || !window) return;
    g_button_proc_before =
        reinterpret_cast<WNDPROC>(SetWindowLongPtrW(static_cast<HWND>(window), GWLP_WNDPROC, (LONG_PTR)button_proc));
}

void take_left_button_messages(int* downs, int* ups) {
    *downs = g_button_downs.exchange(0);
    *ups = g_button_ups.exchange(0);
}

bool left_button_down_now() {
    // The device state is of the physical buttons; the primary one is the right when they are swapped.
    const int vk = GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

bool cursor_on_screen(long* x, long* y) {
    POINT p;
    if (!GetCursorPos(&p)) return false;
    *x = p.x;
    *y = p.y;
    return true;
}

} // namespace pv::platform
