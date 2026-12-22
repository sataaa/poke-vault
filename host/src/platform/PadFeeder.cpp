#include "PadFeeder.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

#define NOMINMAX
#include <windows.h>
#include <Xinput.h>

#include "Log.hpp"

namespace pv::platform {

namespace {

std::atomic<uint32_t> g_test_held{0};

double now_s() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

INPUT key_input(int vk, bool down) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = (WORD)vk;
    const UINT scan = MapVirtualKeyW((UINT)vk, MAPVK_VK_TO_VSC_EX);
    in.ki.wScan = (WORD)(scan & 0xFF);
    in.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
    // The arrows and their block share scan codes with the number pad: the flag tells them apart.
    if ((scan & 0xFF00) == 0xE000 || (vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_INSERT || vk == VK_DELETE || vk == VK_DIVIDE)
        in.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    return in;
}

std::vector<int> held_codes(const XINPUT_GAMEPAD& g) {
    static const std::pair<WORD, int> map[] = {
        {XINPUT_GAMEPAD_DPAD_UP, app::xi::DpadUp},       {XINPUT_GAMEPAD_DPAD_DOWN, app::xi::DpadDown},
        {XINPUT_GAMEPAD_DPAD_LEFT, app::xi::DpadLeft},   {XINPUT_GAMEPAD_DPAD_RIGHT, app::xi::DpadRight},
        {XINPUT_GAMEPAD_START, app::xi::Start},          {XINPUT_GAMEPAD_BACK, app::xi::Back},
        {XINPUT_GAMEPAD_LEFT_THUMB, app::xi::LThumb},    {XINPUT_GAMEPAD_RIGHT_THUMB, app::xi::RThumb},
        {XINPUT_GAMEPAD_LEFT_SHOULDER, app::xi::LShoulder}, {XINPUT_GAMEPAD_RIGHT_SHOULDER, app::xi::RShoulder},
        {XINPUT_GAMEPAD_A, app::xi::A},                  {XINPUT_GAMEPAD_B, app::xi::B},
        {XINPUT_GAMEPAD_X, app::xi::X},                  {XINPUT_GAMEPAD_Y, app::xi::Y}};
    std::vector<int> out;
    for (const auto& [bit, code] : map)
        if (g.wButtons & bit) out.push_back(code);
    return out;
}

} // namespace

struct PadFeeder::Impl {
    using GetState = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
    HMODULE dll = nullptr;
    GetState get_state = nullptr;
    std::mutex mutex;
    std::condition_variable wake;
    FeedPlan plan;
    bool stop = false;
    std::array<std::atomic<double>, 256> last{}; // when each key was last held by the controller
    std::atomic<uint32_t> presses{0};
    std::thread thread;

    void send(const std::vector<app::feed::Sender::Key>& keys, double now) {
        std::vector<INPUT> in;
        for (const auto& k : keys) {
            in.push_back(key_input(k.vk, k.down));
            if (k.vk > 0 && k.vk < 256) last[(size_t)k.vk].store(now);
            if (k.down) presses++;
        }
        if (!in.empty()) SendInput((UINT)in.size(), in.data(), sizeof(INPUT));
    }

    void run() {
        HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        app::feed::Sender sender;
        for (;;) {
            FeedPlan p;
            {
                std::unique_lock<std::mutex> lock(mutex);
                // Nothing to play and nothing held down: asleep until the app has a game for it.
                if (!plan.window && sender.down().empty()) wake.wait(lock, [&] { return stop || plan.window; });
                if (stop) break;
                p = plan;
            }
            const bool front = p.window && GetForegroundWindow() == (HWND)p.window;
            uint32_t held = p.generic;
            if (front) {
                for (int slot : p.xinput) {
                    XINPUT_STATE st{};
                    if (!get_state || get_state((DWORD)slot, &st) != ERROR_SUCCESS) continue;
                    held |= app::feed::buttons(p.bindings, app::ControllerKind::XInput, held_codes(st.Gamepad),
                                               st.Gamepad.sThumbLX / 32767.0, -st.Gamepad.sThumbLY / 32767.0);
                }
                held |= app::feed::buttons(p.bindings, app::ControllerKind::XInput, test_held(), 0, 0);
            }
            const double now = now_s();
            send(sender.step(front ? p.game : 0, p.keys, held, now), now);
            for (int vk : sender.down())
                if (vk > 0 && vk < 256) last[(size_t)vk].store(now);
            LARGE_INTEGER due;
            due.QuadPart = -40000; // 4 ms
            if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer, 50);
            else Sleep(4);
        }
        send(sender.step(0, {}, 0, now_s()), now_s());
        if (timer) CloseHandle(timer);
    }
};

PadFeeder::PadFeeder() : m(std::make_unique<Impl>()) {
    for (const wchar_t* name : {L"xinput1_4.dll", L"xinput9_1_0.dll"})
        if ((m->dll = LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32))) break;
    if (m->dll) m->get_state = reinterpret_cast<Impl::GetState>(reinterpret_cast<void*>(GetProcAddress(m->dll, "XInputGetState")));
    if (!m->get_state) PV_LOG("controller: no XInput on this PC");
    m->thread = std::thread([this] { m->run(); });
}

PadFeeder::~PadFeeder() {
    {
        std::lock_guard<std::mutex> lock(m->mutex);
        m->stop = true;
    }
    m->wake.notify_all();
    m->thread.join();
    if (m->dll) FreeLibrary(m->dll);
}

void PadFeeder::set(const FeedPlan& plan) {
    {
        std::lock_guard<std::mutex> lock(m->mutex);
        m->plan = plan;
    }
    if (plan.window) m->wake.notify_all();
}

bool PadFeeder::sent(int vk) const {
    if (vk <= 0 || vk >= 256) return false;
    const double t = m->last[(size_t)vk].load();
    return t > 0 && now_s() - t < 0.15;
}

uint32_t PadFeeder::keys_sent() const { return m->presses.load(); }

void PadFeeder::test_hold(const std::vector<int>& codes) {
    uint32_t bits = 0;
    for (int c : codes)
        if (c >= 0 && c < 32) bits |= 1u << c;
    g_test_held.store(bits);
}

std::vector<int> PadFeeder::test_held() {
    std::vector<int> out;
    const uint32_t bits = g_test_held.load();
    for (int c = 0; c < 32; c++)
        if (bits & (1u << c)) out.push_back(c);
    return out;
}

} // namespace pv::platform
