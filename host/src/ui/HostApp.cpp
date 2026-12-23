#include <ctime>

#include "HostApp.hpp"

#include <chrono>

#include "../app/Onboarding.hpp"
#include "../app/PageLayout.hpp"

#include "../app/Catalogue.hpp"
#include "../app/InputMap.hpp"
#include "../app/Stage.hpp"
#include "../app/SessionSaves.hpp"
#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "../platform/Win32Util.hpp"
#include "../platform/HostWindow.hpp"
#include "Strings.hpp"
#include "TipKeys.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <future>

namespace pv::ui {

using platform::path_from_utf8;
using platform::path_utf8;

namespace {

constexpr double kToast = 2.6;
constexpr double kPlayingDrop = 12; // how much lower a playing cart sits in the top row (design px)
constexpr uint64_t kRelayTraceCap = 64ull << 20; // --relay-trace: the most it writes

// The keyboard hook runs on a thread of its own, so a slow frame never makes Windows drop
// it. The frame loop gives it the game windows; it hands back the keys it took.
std::array<std::atomic<HWND>, app::kMaxHandhelds> game_windows{};
std::array<std::atomic<HWND>, app::kMaxHandhelds> gba_windows{}; // a GameCube game's Game Boy Advance screen
std::atomic<HWND> host_window{nullptr};
std::atomic<unsigned> host_key_presses{0};
std::atomic<bool> host_close_key{false};
app::HookKeyState hook_keys; // what the hook keeps between key events: only the hook thread uses it
std::array<std::atomic<uint64_t>, 4> host_held_seen{}; // a copy of its keys held from the app, for the frame (the buttons they work stay unlit)

// The running GameCube game's windows and each pad's keys (one GameCube game runs at a time, alone).
std::atomic<HWND> gc_tv_window{nullptr}, gc_gba_window{nullptr};
std::array<std::atomic<uint64_t>, 4> gc_tv_keys{}, gc_gba_keys{};
std::atomic<int> gc_menu_keys_taken{0}, gc_pad_keys_taken{0}; // counted for the log and the checks

app::KeyBits load_bits(const std::array<std::atomic<uint64_t>, 4>& a) { return {a[0].load(), a[1].load(), a[2].load(), a[3].load()}; }

bool is_game_window(HWND w) {
    return w && (std::any_of(game_windows.begin(), game_windows.end(), [w](const auto& g) { return g.load() == w; }) ||
                 std::any_of(gba_windows.begin(), gba_windows.end(), [w](const auto& g) { return g.load() == w; }));
}

bool any_game_window() {
    return std::any_of(game_windows.begin(), game_windows.end(), [](const auto& g) { return g.load() != nullptr; });
}

LRESULT CALLBACK host_keyboard_hook(int code, WPARAM message, LPARAM data) {
    if (code == HC_ACTION) {
        // The facts of this event; app::hook_key decides (its rules and their order in InputMap.hpp).
        // Each fact is read only where a rule uses it, so a key the hook has no use for costs little:
        // the key's own state for a typed key (the held-key rule), the modifiers and the GameCube
        // pads' keys only for a key that rule could take.
        const auto* key = reinterpret_cast<const KBDLLHOOKSTRUCT*>(data);
        const HWND foreground = GetForegroundWindow();
        const HWND tv = gc_tv_window.load();
        auto down = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
        app::HookKeyEvent e;
        e.vk = (int)key->vkCode;
        e.down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
        e.injected = (key->flags & LLKHF_INJECTED) != 0;
        e.alt = (key->flags & LLKHF_ALTDOWN) != 0;
        e.host_in_front = foreground && foreground == host_window.load();
        e.game_in_front = is_game_window(foreground);
        e.any_game_window = any_game_window();
        e.gc_running = tv != nullptr;
        if (!e.injected) e.os_down = down(e.vk);
        const bool gc_rule = e.gc_running && !e.injected;                       // take_gc_window_key reads Shift
        const bool host_rule = e.any_game_window && app::host_watches_key(e.vk); // route_host_key reads them all
        if (gc_rule || host_rule) e.shift = down(VK_SHIFT);
        if (host_rule) {
            e.ctrl = down(VK_CONTROL);
            e.win = down(VK_LWIN) || down(VK_RWIN);
        }
        if (gc_rule) {
            const HWND gba = gc_gba_window.load();
            e.gc_code = app::dinput_key_of_scan(key->scanCode, (key->flags & LLKHF_EXTENDED) != 0);
            e.gc_front = foreground && foreground == gba ? app::GcFront::Gba
                         : foreground && foreground == tv ? app::GcFront::Tv
                                                          : app::GcFront::None;
            e.gc_tv_keys = load_bits(gc_tv_keys);
            e.gc_gba_keys = load_bits(gc_gba_keys);
        }
        const app::HookKeyResult r = app::hook_key(e, hook_keys);
        for (size_t i = 0; i < host_held_seen.size(); i++) host_held_seen[i].store(hook_keys.host_held.bits[i]);
        if (r.gc == app::HookGcTake::Menu) gc_menu_keys_taken++;
        if (r.gc == app::HookGcTake::Pad) gc_pad_keys_taken++;
        if (r.pressed) host_key_presses.fetch_or(r.pressed);
        if (r.close) host_close_key = true;
        if (r.take) return 1;
    }
    return CallNextHookEx(nullptr, code, message, data);
}

// Press keys of the carts, by their place in the row (they move while pressed).
constexpr uint64 kShelfCartKey = 0x9B01ull << 48, kRowCartKey = 0x9B02ull << 48;
// The library shelf's boards: the games start this far in from the left end, and fill this width.
// The library shelf's boards: the games start this far in from the left end of the content.
constexpr double kShelfBoardLead = 12;

String u8(const std::string& s) { return Unicode::FromUTF8(s); }

// Fills the single "{}" of a string-table pattern.
String fill(const String& pattern, const String& arg) { return pattern.replaced(U"{}", arg); }

} // namespace

HostApp::HostApp(StartupOptions opts) : m_opts(std::move(opts)) {
    m_paths = m_opts.data_dir ? app::DataPaths{*m_opts.data_dir} : app::DataPaths::standard();
    if (m_opts.relay_trace) start_relay_trace();
}

// Checks only (muted, own data): every frame of the cables in logs\relay-trace.log, written by the
// relay's thread after it let go of its lock, at most kRelayTraceCap bytes; the file closes with the relay.
void HostApp::start_relay_trace() {
    std::error_code ec;
    std::filesystem::create_directories(m_paths.logs(), ec);
    FILE* f = nullptr;
    if (_wfopen_s(&f, (m_paths.logs() / "relay-trace.log").c_str(), L"w") != 0 || !f) {
        PV_LOG("relay trace: cannot write %s", platform::path_utf8(m_paths.logs() / "relay-trace.log").c_str());
        return;
    }
    setvbuf(f, nullptr, _IOFBF, 1 << 16);
    SYSTEMTIME st;
    GetLocalTime(&st);
    fprintf(f, "relay clock %.4f s at %02u:%02u:%02u.%03u local time\n", m_relay.clock(), st.wHour, st.wMinute, st.wSecond,
            st.wMilliseconds);
    fflush(f);
    std::shared_ptr<FILE> file(f, [](FILE* p) { fclose(p); });
    struct State {
        double flushed = 0;
        uint64_t bytes = 0;
        bool full = false;
    };
    auto state = std::make_shared<State>();
    // Called by the relay's thread outside the relay's lock, one line at a time.
    m_relay.set_trace([this, file, state](const std::string& line) {
        if (state->full) return;
        if (!line.empty()) {
            if (state->bytes + line.size() + 1 > kRelayTraceCap) {
                fputs("relay trace truncated: it reached its size limit\n", file.get());
                fflush(file.get());
                state->full = true;
                return;
            }
            fputs(line.c_str(), file.get());
            fputc('\n', file.get());
            state->bytes += line.size() + 1;
        }
        // At most a quarter second behind, so a check that ends the app still finds the last lines.
        const double t = m_relay.clock();
        if (t - state->flushed >= 0.25) {
            fflush(file.get());
            state->flushed = t;
        }
    });
    PV_LOG("relay trace: %s", platform::path_utf8(m_paths.logs() / "relay-trace.log").c_str());
}

HostApp::~HostApp() { stop_key_hook(); }

void HostApp::start_key_hook() {
    host_window = static_cast<HWND>(s3d::Platform::Windows::Window::GetHWND());
    platform::watch_left_button(host_window.load());
    std::promise<bool> ready;
    std::future<bool> installed = ready.get_future();
    m_key_thread = std::thread([this](std::promise<bool> ready) {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
        MSG msg;
        PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE); // its queue exists before anyone posts to it
        m_key_thread_id = GetCurrentThreadId();
        hook_keys.held = 0;
        hook_keys.host_held.clear();
        for (auto& w : host_held_seen) w.store(0);
        const HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, host_keyboard_hook, GetModuleHandleW(nullptr), 0);
        ready.set_value(hook != nullptr);
        if (!hook) return;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        }
        UnhookWindowsHookEx(hook);
    }, std::move(ready));
    if (!installed.get()) PV_LOG("could not reserve host keys while a game has focus");
}

Point HostApp::client_on_screen(Point client) const {
    POINT p{client.x, client.y};
    ClientToScreen(static_cast<HWND>(s3d::Platform::Windows::Window::GetHWND()), &p);
    return Point{p.x, p.y};
}

void HostApp::stop_key_hook() {
    if (!m_key_thread.joinable()) return;
    PostThreadMessageW(m_key_thread_id, WM_QUIT, 0, 0);
    m_key_thread.join();
    for (auto& w : game_windows) w = nullptr;
    for (auto& w : gba_windows) w = nullptr;
    host_window = nullptr;
    host_key_presses = 0;
    host_close_key = false;
}

void HostApp::follow_game_foreground() {
    publish_gamecube_keys();
    const HWND foreground = GetForegroundWindow();
    if (m_pending_game_focus && !handheld_by_serial(m_pending_game_focus)) m_pending_game_focus = 0;
    for (size_t i = 0; i < game_windows.size(); ++i) {
        const HWND window = i < m_hh.size() && m_hh[i]->session ? static_cast<HWND>(m_hh[i]->session->game_window()) : nullptr;
        const HWND gba = window ? static_cast<HWND>(m_hh[i]->session->gba_window()) : nullptr;
        game_windows[i] = window;
        gba_windows[i] = gba;
        if (!window) continue;
        auto& handheld = *m_hh[i];
        // A click on the Game Boy Advance screen (on the app's layer over it) picks that game and gives
        // the screen the keys, as a click on a handheld does; the layer has put it in front already.
        if (const int clicks = handheld.session->gba_clicks(); clicks != handheld.gba_clicks_seen) {
            handheld.gba_clicks_seen = clicks;
            if (gba && handheld.live() && !handheld.restarting) {
                close_handheld_menu();
                m_cart_menu = -1;
                m_cable_menu = 0;
                m_zone = Zone::Content;
                set_focus((int)i);
                handheld.keys_on_gba = true;
                m_pending_game_focus = handheld.serial;
                PV_LOG("%s: Game Boy Advance screen clicked: the keys go to it", handheld.session->instance_id().c_str());
            }
        }
        // Which of a GameCube game's two windows had the keys last.
        if (foreground == window) handheld.keys_on_gba = false;
        else if (gba && foreground == gba) handheld.keys_on_gba = true;
        // A game started again in the background never takes the focus by showing its window.
        if (!foreground || (window != foreground && gba != foreground) || !handheld.live() || handheld.restarting) continue;
        if (m_pending_game_focus == handheld.serial) m_pending_game_focus = 0;
        // Beside the games with the panel's keys: a click on this game's own window gives it the
        // keys (and the app does not take the front back).
        if (!m_pending_game_focus && m_bc_open) {
            app::panelkeys::State s = bc_keys_state();
            if (app::panelkeys::game_front(s)) {
                bc_keys_apply(s);
                m_focus = (int)i;
                PV_LOG("achievements panel: %s's window in front: the keys go to it", handheld.session->instance_id().c_str());
            }
        }
        if (!m_pending_game_focus && game_has_keyboard()) m_focus = (int)i;
    }
}

// The running GameCube game's two windows and each pad's keys, for the keyboard hook.
void HostApp::publish_gamecube_keys() {
    const Handheld* gc = nullptr;
    for (const auto& h : m_hh)
        if (h->session && h->game >= 0 && h->game < (int)m_games.size() && m_games[h->game].game.gamecube() && h->session->game_window())
            gc = h.get();
    if (!gc) {
        gc_tv_window = nullptr;
        gc_gba_window = nullptr;
        return;
    }
    if (gc->serial != m_gc_keys_serial) {
        m_gc_keys_serial = gc->serial;
        app::KeyBits tv{}, gba{};
        for (const app::ControlCap& c : controls_of(*gc, app::ControlSet::GameCube))
            for (int k : c.keys) app::set_pad_key(tv, k);
        // The Game Boy Advance's keys only with one in port 2 (else nothing is kept from the TV).
        if (!gc->session->paks().empty())
            for (const app::ControlCap& c : controls_of(*gc, app::ControlSet::GameCubeGba))
                for (int k : c.keys) app::set_pad_key(gba, k);
        for (size_t i = 0; i < 4; i++) {
            gc_tv_keys[i] = tv[i];
            gc_gba_keys[i] = gba[i];
        }
    }
    gc_tv_window = static_cast<HWND>(gc->session->game_window());
    gc_gba_window = static_cast<HWND>(gc->session->gba_window());
    const int menus = gc_menu_keys_taken.load(), pads = gc_pad_keys_taken.load();
    if (menus != m_gc_menu_keys_logged) {
        m_gc_menu_keys_logged = menus;
        PV_LOG("%s: Shift+F10 or the Menu key kept from the Game Boy Advance window's menu (%d so far)",
               gc->session->instance_id().c_str(), menus);
    }
    if (pads / 20 != m_gc_pad_keys_logged / 20 || (pads && !m_gc_pad_keys_logged)) {
        m_gc_pad_keys_logged = pads;
        PV_LOG("%s: a key of one pad kept from the other window (%d so far)", gc->session->instance_id().c_str(), pads);
    }
}

// The foreground goes to a game only on an event: it started, F1-F4 or a click on its handheld
// picked it, or an overlay opened over it closed. A click elsewhere on the host keeps the host
// in front (keys drive the host UI, and the handheld loses its glow) until a game is picked.
void HostApp::focus_game_or_host() {
    const HWND foreground = GetForegroundWindow();
    const HWND owner = static_cast<HWND>(s3d::Platform::Windows::Window::GetHWND());
    const bool keyboard = game_has_keyboard();
    const Handheld* h = keyboard ? m_hh[m_focus].get() : nullptr;
    const HWND window = h && h->session ? static_cast<HWND>(h->session->game_window()) : nullptr;
    // An overlay over the game that had the keys closed: the keys go back to it.
    if (keyboard && !m_keyboard_last && m_keys_were_with_game && h) m_pending_game_focus = h->serial;
    app::ForegroundState st;
    st.host_foreground = foreground == owner;
    st.game_foreground = is_game_window(foreground);
    // A GameCube game's Game Boy Advance screen in front is that game in front (a click gave it the keys).
    const HWND gba = window ? static_cast<HWND>(h->session->gba_window()) : nullptr;
    st.focused_foreground = window && (window == foreground || (gba && gba == foreground));
    st.keyboard = keyboard;
    st.covered = game_windows_covered();
    st.window_shown = window && h->session->window_shown();
    // After a menu or a dialog the TV can be back a moment before the Game Boy Advance that had the keys: wait for it.
    if (gba && h->keys_on_gba && h->last_gba_screen.w > 0 && IsWindow(gba) && !h->session->gba_window_shown()) st.window_shown = false;
    st.pending = h && m_pending_game_focus == h->serial;
    if (st.focused_foreground && st.pending) m_pending_game_focus = 0, st.pending = false;
    // Not while a button is held over the host (a press or a drag of its own).
    if (st.host_foreground && (mouse_held() || MouseR.pressed())) st.pending = false;
    switch (app::foreground_action(st)) {
    case app::ForegroundAction::ToHost: SetForegroundWindow(owner); break;
    case app::ForegroundAction::ToGame:
        // The keys go back to the window that had them: the TV or the Game Boy Advance.
        if (SetForegroundWindow(h->keys_on_gba && gba && IsWindow(gba) && h->session->gba_window_shown() ? gba : window)) {
            m_pending_game_focus = 0;
            st.focused_foreground = true;
        }
        break;
    case app::ForegroundAction::None: break;
    }
    st.pending = h && m_pending_game_focus == h->serial;
    m_keys_were_with_game = app::keys_were_with_game(m_keys_were_with_game, st, m_host_pick);
    m_host_pick = false;
    m_keyboard_last = keyboard;
    // The host kept the keys of a focused game: its handheld shows no glow.
    m_host_has_game_keys = keyboard && h && st.host_foreground && !st.focused_foreground &&
                           m_pending_game_focus != h->serial;
}

// R3 with a GameCube game: its TV or its Game Boy Advance gets the keys and the controller.
void HostApp::switch_tv_gba(Handheld& h) {
    const bool to_gba = !h.keys_on_gba;
    const HWND to = static_cast<HWND>(to_gba ? h.session->gba_window() : h.session->game_window());
    const bool done = to && SetForegroundWindow(to);
    if (done) h.keys_on_gba = to_gba, g_ui.play(Sfx::Tick);
    PV_LOG("R3: %s, %s%s", h.session->instance_id().c_str(), to_gba ? "the Game Boy Advance" : "the TV", done ? "" : ": Windows did not bring it to the front");
}

bool HostApp::app_or_game_in_front(const Handheld& h) const {
    const HWND front = GetForegroundWindow();
    if (!front) return false;
    if (front == static_cast<HWND>(s3d::Platform::Windows::Window::GetHWND())) return true;
    return h.session && (front == static_cast<HWND>(h.session->game_window()) || front == static_cast<HWND>(h.session->gba_window()));
}

app::frame::Front HostApp::front_now() const {
    void* front = nullptr;
    const unsigned long pid = platform::frame::foreground_process(&front);
    return app::frame::classify_front(front, s3d::Platform::Windows::Window::GetHWND(), is_game_window(static_cast<HWND>(front)), pid,
                                      platform::frame::own_process());
}

void HostApp::init() {
    start_key_hook();
    m_feeder = std::make_unique<platform::PadFeeder>();
    // Windows ending the session (log off, restart, shut down) while games run: it is told why to
    // wait, and the games are turned off and their saves stored before the window lets it go on.
    platform::frame::on_end_session(
        [this] { return std::any_of(m_hh.begin(), m_hh.end(), [](const auto& h) { return h->session && !h->session->finished(); }); },
        [this] {
            PV_LOG("Windows is ending the session: the games are turned off now");
            m_end_session = true;
            shutdown();
        },
        tr(Str::SavingYourGames).toWstr());
    std::string err;
    const bool have_profile = app::load_config(m_paths.config(), &m_cfg, &err);
    if (!err.empty()) PV_LOG("%s (defaults used)", err.c_str());
    // A profile that has not been through the setup steps yet starts at the game runtime step.
    m_onboarding = !have_profile || !m_cfg.setup_done || (have_profile && app::onboard::opens_setup(m_opts.open));
    m_onboard_step = app::onboard::start_step(have_profile, m_opts.open);
    m_fw_press_continue = m_opts.open == "setup-firewall-continue";
    if (have_profile) m_name_input = u8(m_cfg.profile_name);
    init_runtime();
    init_firewall();
    init_achievements();
    if (!m_cfg.saves_dir.empty()) m_paths.saves_dir = path_from_utf8(m_cfg.saves_dir);
    load_catalogue();
    m_library = std::make_unique<app::SaveLibrary>(m_paths);
    err.clear();
    auto quarantined = m_library->load(&err);
    if (!err.empty()) PV_LOG("%s", err.c_str());
    {
        // No game runs yet: what a killed run left goes now (seldom anything; a Dolphin folder may be big).
        const auto t0 = std::chrono::steady_clock::now();
        const int n = app::clear_leftover_sessions(*m_library);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (n > 0 || ms >= 50) PV_LOG("leftover session folders: %d cleared in %.0f ms", n, ms);
    }
    load_games();
    load_dex_pictures();
    // The themes: the app's folders, then the player's (a theme there is data only, checked before use).
    for (const std::string& line : load_themes(platform::exe_dir() / "themes", m_paths.themes())) PV_LOG("themes: %s", line.c_str());
    apply_theme_and_sound_prefs();
    if (g_ui.t->id.toUTF8() != m_cfg.theme)
        PV_LOG("theme %s: not found, %s shown (the setting is kept)", m_cfg.theme.c_str(), g_ui.t->id.toUTF8().c_str());
    m_controllers = detect_controllers();
    stop_leftover_rumble();
    record_clickables(m_opts.log_clickables);
    if (!quarantined.empty())
        show_toast(fill(tr(Str::StartupSetAside), Format(quarantined.size())));
    if (m_onboarding) {
        m_onboard_t = 0;
        g_ui.play(Sfx::Chime);
    } else {
        if (m_opts.open == "game-runtime") open_runtime_page();
        else if (m_opts.open.rfind("settings-", 0) == 0 && app::settings::category_from_id(m_opts.open.substr(9)))
            open_settings(*app::settings::category_from_id(m_opts.open.substr(9)), "--open");
        else if (m_opts.open == "achievements" || m_opts.open == "sign-in" || m_opts.open == "achievement-list") {
            open_settings(app::settings::Category::Achievements, "--open", true);
            if (m_opts.open == "sign-in") open_sign_in();
            if (m_opts.open == "achievement-list") open_trainer_card("--open achievement-list", RectF{});
        }
        else if (m_opts.open == "settings") switch_tab(Tab::Settings);
        else if (m_opts.open == "saves") switch_tab(Tab::Saves);
        autostart();
    }
}

// --play and --link.
void HostApp::autostart() {
    // --play waits for the first look through the ROMs folder when a cart it names is not on the shelf yet.
    if (m_roms && !m_autostart_scanned && Scene::Time() < 60) {
        for (const std::string& id : m_opts.autoplay)
            if (game_index(id) < 0) {
                if (!m_autostart_waiting) PV_LOG("--play: waiting for the ROMs folder scan");
                m_autostart_waiting = true;
                return;
            }
    }
    m_autostart_waiting = false;
    if (!m_opts.pak.empty() && (m_opts.autoplay.empty() || !is_n64(game_index(m_opts.autoplay[0]))) &&
        m_opts.then_open.find("port2-") == std::string::npos)
        PV_LOG("--pak needs --play pokestadium or pokestadium2");
    // A --link pair is two games both in --play: only then do they start for the cable.
    const bool link_pair = m_opts.autolink.size() == 2 && m_opts.autolink[0] != m_opts.autolink[1] &&
                           std::all_of(m_opts.autolink.begin(), m_opts.autolink.end(), [&](const std::string& l) {
                               return std::find(m_opts.autoplay.begin(), m_opts.autoplay.end(), l) != m_opts.autoplay.end();
                           });
    // Two Game Boy Advance games: the first starts on its own, the second starts connected to it
    // once it runs (as its cart's Start connected does).
    const bool gen3_pair = link_pair && app::gen3_link_game(m_opts.autolink[0]) && app::gen3_link_game(m_opts.autolink[1]);
    for (const std::string& id : m_opts.autoplay) {
        int i = game_index(id);
        if (gen3_pair && id == m_opts.autolink[1]) continue;
        if (i < 0) {
            PV_LOG("--play %s: no such cartridge on the shelf", id.c_str());
        } else if (route(i) == app::PlayRoute::None || m_games[i].folder_missing) {
            PV_LOG("--play %s: this cartridge cannot be played now", id.c_str());
        } else if (is_n64(i) && m_hh.empty()) { // without the picker
            std::vector<app::PakCart> paks;
            std::string why;
            // A GameCube game's Game Boy Advance (port 2) is given as --pak too.
            const std::vector<std::string>& takes =
                m_games[i].game.gamecube() ? m_games[i].game.gba_port_games : m_games[i].game.transfer_pak_games;
            if (takes.empty() && !m_opts.pak.empty()) PV_LOG("--pak: %s takes no Game Boy game in games.json", id.c_str());
            if (!runtime_ready()) PV_LOG("--play %s: the game runtime is not ready", id.c_str());
            else if (app::pak::carts_for(m_opts.pak, *m_library, m_games, &paks, &why, takes)) start_session(i, std::move(paks));
            else PV_LOG("--pak: %s", why.c_str());
        } else {
            // Joined by --link: started for the cable, as a cart started connected (Red and Blue on Gambatte).
            start_game(i, link_pair && std::find(m_opts.autolink.begin(), m_opts.autolink.end(), id) != m_opts.autolink.end());
        }
    }
    if (m_opts.autolink.empty()) return;
    if (m_opts.autolink.size() != 2) {
        PV_LOG("--link needs two games");
        return;
    }
    const int a = handheld_of_game(game_index(m_opts.autolink[0]));
    const int b = handheld_of_game(game_index(m_opts.autolink[1]));
    if (gen3_pair) {
        if (a >= 0 && game_index(m_opts.autolink[1]) >= 0) {
            m_autolink_gen3 = {m_hh[a]->serial, app::HeldGame{m_opts.autolink[1]}};
            PV_LOG("--link: %s starts connected once %s runs", m_opts.autolink[1].c_str(), m_opts.autolink[0].c_str());
        } else {
            PV_LOG("--link: these two games cannot be joined");
        }
        return;
    }
    const auto partners = a >= 0 ? app::link_partners(link_games(), all_cables(), m_hh[a]->serial)
                                 : std::vector<uint64_t>{};
    // Games in the game runtime open their link ports while they start: the cable waits for them.
    const bool runtime_pair = a >= 0 && b >= 0 && a != b && m_hh[a]->live() && m_hh[b]->live() &&
                              app::runtime_link_game(m_opts.autolink[0]) && app::runtime_link_game(m_opts.autolink[1]) &&
                              app::same_link_family(m_opts.autolink[0], m_opts.autolink[1]);
    if (runtime_pair || (b >= 0 && m_hh[b]->live() && std::find(partners.begin(), partners.end(), m_hh[b]->serial) != partners.end()))
        connect_cable(m_hh[a]->serial, m_hh[b]->serial);
    else PV_LOG("--link: these two games cannot be joined");
}

// The catalogue: every entry checked, the games that pass it and their save layouts. An entry
// that fails is named in host.log with its reason and never reaches the shelf or the library.
void HostApp::load_catalogue() {
    std::filesystem::path catalog_path = platform::exe_dir() / app::collection::current().catalogue;
    if (m_opts.catalogue && m_opts.data_dir) catalog_path = *m_opts.catalogue; // a made-up shelf for the checks
    std::string err;
    const std::string catalog_text = platform::read_text(catalog_path);
    app::CatalogueRead read = app::read_catalogue(catalog_text, &err);
    for (const app::LeftOutGame& g : read.left_out) PV_LOG("catalogue: %s is left out: %s", g.id.c_str(), g.reason.c_str());
    for (const app::LeftOutGame& g : read.notes) PV_LOG("catalogue: %s: %s", g.id.c_str(), g.reason.c_str());
    m_catalog = std::move(read.games);
    if (m_dex_parts.save_reads) m_dex_data.set_roster(app::dex::roster(m_catalog)); // the games whose saves the Pokédex reads
    app::use_game_definitions(m_catalog);
    m_consoles = app::parse_consoles(catalog_text);
    {
        std::vector<std::pair<std::string, std::string>> bands; // the label colours, by game
        for (const auto& [id, look] : app::parse_looks(catalog_text)) bands.emplace_back(id, look.band);
        set_game_colours(bands);
    }
    m_gba_bios = app::parse_gba_bios(catalog_text);
    m_ds_bios = app::parse_ds_bios(catalog_text);
    m_not_games = app::parse_not_games(catalog_text);
    m_gifts = app::events::parse_event_gifts(catalog_text);
    if (!err.empty()) PV_LOG("catalogue %s: %s", path_utf8(catalog_path).c_str(), err.c_str());
}

// The ROMs folder the catalogue's games are found in.
void HostApp::load_games() {
    // Older versions played games built into <games folder>\<game id>, each with a BUILD-INFO.txt.
    // Said once per start; never deleted.
    const std::filesystem::path old_games =
        m_cfg.old_games_folder.empty() ? platform::exe_dir() / "games" : path_from_utf8(m_cfg.old_games_folder);
    for (const app::CatalogGame& c : m_catalog) {
        std::error_code ec;
        const std::filesystem::path dir = old_games / path_from_utf8(c.id);
        if (std::filesystem::is_regular_file(dir / "BUILD-INFO.txt", ec))
            PV_LOG("%s (a game built by an older version) is no longer used; you may delete it", path_utf8(dir).c_str());
    }
    init_roms();
}

int HostApp::game_index(const std::string& id) const {
    for (size_t i = 0; i < m_games.size(); i++)
        if (m_games[i].game.id == id) return (int)i;
    return -1;
}

int HostApp::held_game_now(const app::HeldGame& held, const char* what) {
    const app::Held h = app::answer_for(m_games, held);
    if (h.answer != app::HeldAnswer::Gone) return h.index;
    PV_LOG("%s: %s is no longer on the shelf, nothing happens", what, held.id.c_str());
    show_toast(tr(Str::GameLeftShelf));
    g_ui.play(Sfx::Error);
    return -1;
}

void HostApp::apply_theme_and_sound_prefs() {
    std::vector<std::string> ids;
    for (const auto& t : themes()) ids.push_back(t->id.toUTF8());
    g_ui.t = &theme_by_id(u8(app::themes::theme_for(ids, m_cfg.theme)));
    g_ui.animations = m_cfg.animations;
    g_ui.sounds = m_cfg.ui_sounds && !m_opts.mute;
    g_ui.ui_volume = m_cfg.app_volume / 100.0;
}

void HostApp::set_app_volume(int value) {
    m_cfg.app_volume = std::clamp(value, 0, 100);
    if (m_cfg.app_volume > 0) m_cfg.last_app_volume = m_cfg.app_volume;
    apply_theme_and_sound_prefs();
}

void HostApp::save_config() {
    std::string err;
    if (!app::save_config(m_paths.config(), m_cfg, &err)) PV_LOG("cannot save config.json: %s", err.c_str());
}

void HostApp::show_toast(const String& s, bool quiet) {
    app::toast::Toast t{0, app::toast::Kind::Plain, s.toUTF8(), {}, kToast};
    t.quiet = quiet;
    m_toasts.show(std::move(t));
}

void HostApp::show_link_toast(const String& message, const String& games) {
    m_toasts.show({0, app::toast::Kind::Link, message.toUTF8(), games.toUTF8(), kToast});
}

void HostApp::switch_tab(Tab t) {
    close_volume();
    if (m_tab != t) {
        begin_page_change((int)t > (int)m_tab ? 1 : -1);
        m_tab = t;
        m_tab_t = 0;
        g_ui.play(Sfx::Tick);
    }
    m_edit = Edit::None;
    m_capture_row = -1;
    close_handheld_menu();
    m_cable_menu = 0;
    m_cart_menu = -1;
    m_zone = Zone::Content;
}

RectF HostApp::content_area() const {
    const double top = running() ? px(124) : px(72);
    return RectF{0, top, (double)page_w(), content_bottom() - top};
}

app::nav::TabAxis HostApp::tab_axis() const {
    using A = app::nav::TabAxis;
    // Pages that take Tab themselves (the setup steps, the Game runtime page, the achievements view),
    // typing and binding, and a game with the keyboard: Tab is theirs.
    if (m_onboarding || m_edit != Edit::None || m_capture_row >= 0 || game_has_keyboard()) return A::None;
    if (m_modal == Modal::TrainerCard || m_modal == Modal::SignIn || m_modal == Modal::TransferPak) return A::None;
    if (m_modal == Modal::Backups || m_modal == Modal::NotRecognised || m_modal == Modal::SecondCopy || m_modal == Modal::EventGift) return A::Down; // a list: down its rows to the button
    if (m_modal != Modal::None) return A::Across; // a dialog's buttons
    if (m_menu_open || m_cart_menu >= 0 || m_cable_menu != 0) return A::Down;
    if (m_dex_open) return A::None;
    if (m_zone != Zone::Content) return A::Across; // the tabs, the top row, the title strip's buttons
    // Settings: down its column or its rows; the Game runtime and RetroAchievements categories walk their buttons.
    if (m_tab == Tab::Settings) return m_set_nav.in_pane && app::settings::rows(m_set_nav.category).empty() ? A::None : A::Down;
    if (m_tab == Tab::Saves) return A::Down;
    return running() ? A::None : A::Across; // along the shelf
}

bool HostApp::hint_band_reserved() const {
    // Every page but the setup steps and the stage (whose screens keep their size; its short bar
    // shows only where it is clear of every screen).
    return !m_onboarding && !(running() && m_tab == Tab::Library);
}

double HostApp::content_bottom() const {
    return app::page::content_bottom(page_h(), g_ui.u, g_ui.display, hint_band_reserved());
}

app::KeyScene HostApp::key_scene() const {
    app::KeyScene s;
    s.dialog = m_modal != Modal::None;
    s.dex_open = m_dex_open;
    s.bc_open = m_bc_open;
    s.bc_keys = m_bc_keys;
    s.bc_overlay = m_bc_open && bc_overlay();
    s.library = m_tab == Tab::Library;
    s.content = m_zone == Zone::Content;
    s.focus_live = m_focus >= 0 && m_focus < (int)m_hh.size() && m_hh[m_focus]->live();
    s.volume_open = m_volume_serial != 0;
    s.menu_open = m_menu_open;
    s.menu_by_pad = m_menu_pad >= 0;
    s.cart_menu = m_cart_menu >= 0;
    s.cable_menu = m_cable_menu != 0;
    return s;
}

// ---------------------------------------------------------------------------
// frame
// ---------------------------------------------------------------------------

void HostApp::update_layout() {
    const double w = page_w(), h = page_h();
    g_ui.u = std::clamp(std::min(w / 1920.0, h / 1080.0), 2.0 / 3.0, 3.0);
    g_ui.display = app::page::display_scale(m_test_dpi ? m_test_dpi : m_frame_dpi);
}

void HostApp::frame() {
    // The slowest frame goes into the frame-rate log line: start to start, and the work alone.
    const double start = (double)Time::GetMicrosec() / 1e6;
    if (m_frame_stamp >= 0) m_slow_frame = std::max(m_slow_frame, start - m_frame_stamp);
    if (m_frames_kept && m_frame_stamp >= 0) m_frame_gaps.push_back(start - m_frame_stamp);
    m_frame_stamp = start;
    update_window_frame();
    if (frame_shown()) {
        // The whole UI is drawn into the page picture, in page coordinates (the pointer too), and
        // the picture goes below the title strip.
        // The picture grows in steps through a drag (not a new one on every frame); only the page's
        // part of it is drawn.
        const Size have = m_ui_rt.size();
        const app::frame::Size want = app::frame::texture_size(g_ui.page.x, g_ui.page.y, have.x, have.y, m_frame_settled);
        if (want.w != have.x || want.h != have.y) m_ui_rt = MSRenderTexture{Size{want.w, want.h}};
        {
            const ScopedRenderTarget2D target{m_ui_rt.clear(T().bg)};
            const Transformer2D page{Mat3x2::Identity(), Mat3x2::Translate(0, g_ui.page_top)};
            run_frame();
        }
        Graphics2D::Flush();
        m_ui_rt.resolve();
        m_ui_rt(0, 0, g_ui.page).draw(0, g_ui.page_top);
        draw_window_frame();
    } else {
        run_frame();
    }
    const double work = (double)Time::GetMicrosec() / 1e6 - start;
    m_slow_work = std::max(m_slow_work, work);
    if (m_frames_kept) m_frame_works.push_back(work);
}

void HostApp::run_frame() {
    double dt = Scene::DeltaTime();
    if (m_opts.ui_step > 0) dt = m_opts.ui_freeze >= 0 && g_ui.clock + 1e-6 >= m_opts.ui_freeze ? 0.0 : m_opts.ui_step;
    g_ui.dt = dt;
    g_ui.clock += dt;
    g_ui.mouse_consumed = false;
    update_pad_nav();
    {
        // Tab and Shift+Tab: the next and the previous stop, as the arrows go on this page.
        const app::nav::Button b = key_tab() ? app::nav::tab_arrow(tab_axis(), KeyShift.pressed()) : app::nav::Button::Count;
        g_ui.tab_nav = b == app::nav::Button::Count ? 0 : app::nav::bit(b);
    }
    update_controls_device();
    update_control_lights(dt);
    // --then-open click-undo: a press and a release of the left button over the Undo pill.
    m_click_undo_now = m_click_undo > 0;
    if (m_click_undo > 0) g_ui.test_pointer = m_click_undo-- == 2 ? ix::Pointer{true, true, false} : ix::Pointer{false, false, true};
    begin_frame_input();
    offer_frame_tip();
    update_layout();
    m_tab_t += dt;
    m_modal_t += dt;
    m_menu_t += dt;
    for (const uint64 id : m_toasts.step(m_toast_hold >= 0 ? 0.0 : dt, m_toast_placed))
        if (id == m_undo_toast) m_undo = UndoKind::None, m_undo_toast = 0; // its Undo goes with it
    play_unlock_cues();
    if (m_copied_t >= 0) m_copied_t += dt;
    if (m_rt_copied_t >= 0) m_rt_copied_t += dt;
    poll_runtime();
    poll_firewall();
    poll_achievements();
    poll_gba_restart();
    poll_badge_case();
    if (m_set_message_t >= 0) m_set_message_t += dt;
    m_cart_menu_t += dt;
    m_cable_menu_t += dt;
    m_controllers_t += dt;
    if (m_controllers_t < 0 || m_controllers_t > 1.0) {
        m_controllers = detect_controllers();
        m_controllers_t = 0;
    }

    draw_background(page_rect());

    poll_roms();
    handle_dropped_files();
    if (m_onboarding) {
        g_ui.hint_left = -1;
        run_then_open(true); // a check's presses on the setup steps
        draw_onboarding();
        lay_out_toasts();
        draw_toast();
        if (m_modal == Modal::SignIn) draw_modal(); // the achievements step's sign-in card
        draw_tooltips();
        return;
    }

    follow_game_foreground();
    update_handhelds();
    update_cables();
    update_gifts();
    update_charms();
    update_relink();
    update_gen3_links();
    if (m_opts.turn_off_at >= 0 && Scene::Time() >= m_opts.turn_off_at) {
        m_opts.turn_off_at = -1;
        PV_LOG("--turn-off-at: turning off %zu game(s)", m_hh.size());
        for (auto& h : m_hh) request_turn_off(*h);
    }
    if (m_opts.unplug_at >= 0 && Scene::Time() >= m_opts.unplug_at) {
        m_opts.unplug_at = -1;
        const auto cables = all_cables();
        PV_LOG("--unplug-at: taking out %zu cable(s)", cables.size());
        for (const app::Cable& c : cables) unplug_cable(c.id);
    }
    refresh_shelves();
    handle_global_keys();
    run_then_open();
    handle_pad_menu();
    handle_pad_fast();
    update_solo();
    update_bc_beside();

    refresh_dex();
    const bool modal = m_modal != Modal::None;
    m_undo_feel = Feel{};
    m_summary_feel = Feel{};
    lay_out_toasts();
    const RectF undo_pill = undo_button_rect();
    if (!modal && !m_dex_open && m_dex_k <= 0 && undo_acts() && toast_alpha() >= 1.0 && undo_pill.w > 0) note_clickable(undo_pill);
    if (modal || m_dex_open || m_dex_k > 0) { // the device covers the page until it is back in the dock
        g_ui.mouse_consumed = true;
    } else if (const RectF ar = undo_pill;
               undo_acts() && toast_alpha() >= 1.0 && ar.w > 0 && (ar.mouseOver() || m_click_undo_now)) {
        // The toast's Undo lies above the page, so it takes the click first (asked once a frame),
        // only while it is fully shown (not as it fades in or out).
        m_undo_feel = feel(key_of(ar), true);
        g_ui.mouse_consumed = true;
    } else if (const RectF sr = summary_toast_rect(); sr.w > 0 && sr.mouseOver() && !modal && !m_dex_open) {
        // The fullscreen summary toast lies above the page: a press on it opens the panel.
        m_summary_feel = feel(tipkey::kSummaryToast, true);
        note_clickable(sr);
        g_ui.mouse_consumed = true;
    } else if (badge_case_takes_pointer()) {
        // The achievements tab and panel lie above the page.
        g_ui.mouse_consumed = true;
    } else if (m_dex_parts.dock && !solo() && pokedex_dock_rect().mouseOver()) {
        // The dock lies above the page, so it takes the click first.
        Cursor::RequestStyle(CursorStyle::Hand);
        tooltip_offer(tipkey::kDock, pokedex_dock_rect(), tr(Str::TipDock), false);
        if (clicked(pokedex_dock_rect())) open_dex();
        g_ui.mouse_consumed = true;
    }

    const bool stage = running();
    draw_page_layer(stage);
    if (stage && solo()) {
        // One game fullscreen: no top row and no Pokédex dock around it.
    } else if (stage) {
        // The top row slides in while the shelf collapses, and back out when the last game is off.
        const double reveal = m_tab != Tab::Library ? 1.0 : stage_reveal();
        if (reveal < 1.0) draw_top_bar();
        draw_top_row(reveal);
        draw_cart_menu();
        update_cart_drag();
    } else {
        m_drag_cart = m_drag_back = -1; // the last game ended: the top row and its drag are gone
        draw_top_bar();
    }
    if (!solo()) draw_dock();

    g_ui.mouse_consumed = modal || m_dex_open || m_dex_k > 0;
    draw_badge_case();
    g_ui.mouse_consumed = modal || m_dex_open || m_dex_k > 0;
    draw_badge_case_tab();
    draw_solo_fly(); // the fullscreen view's picture going back onto its handheld, over the stage and its tabs
    // The hint bar starts right of the achievements tab while it shows.
    g_ui.hint_left = bc_tab_shown() && m_bc_k <= 0 ? bc_tab_rect().x + bc_tab_rect().w + px(16) : -1;

    g_ui.mouse_consumed = modal;
    draw_dex();
    if (m_modal != Modal::TransferPak) draw_toast();
    g_ui.mouse_consumed = false;
    draw_modal();
    if (m_modal == Modal::TransferPak) draw_toast(); // its answers to a press
    draw_hint_bar();
    // Dialogs never stack: the next game's ending waits until this dialog is closed.
    if (m_modal == Modal::None && !m_endings.empty()) {
        auto [game, outcome] = std::move(m_endings.front());
        m_endings.pop_front();
        open_error(game, outcome);
    }
    draw_tooltips(); // before the screens are handed to the game windows: tips stay clear of them
    place_game_windows();
    // Controls drawn after the stage (the top row, the dock) take their presses first.
    m_host_pick = m_stage_empty_press && g_ui.press.owner() == 0;
    m_stage_empty_press = false;
    focus_game_or_host();
    update_pad_feed();
    if (std::exchange(m_pad_state_log, false)) log_pad_state();
    if (std::exchange(m_save_config_later, false)) save_config();
}

bool HostApp::test_folder_answer(const char* purpose, std::filesystem::path& dir) {
    dir.clear();
    if (!test_offline()) return false;
    for (auto it = m_opts.pick_folder.begin(); it != m_opts.pick_folder.end(); ++it) {
        if (it->first != purpose) continue;
        dir = it->second;
        m_opts.pick_folder.erase(it);
        PV_LOG("--pick-folder: the %s folder dialog answered with %s", purpose, platform::path_utf8(dir).c_str());
        return true;
    }
    PV_LOG("--pick-folder: no %s answer left; the folder dialog is cancelled", purpose);
    return true;
}

void HostApp::run_then_open(bool setup) {
    if (m_opts.then_open.empty() || g_ui.clock + 1e-6 < m_opts.then_open_at) return;
    if (setup) {
        // On the setup steps only presses, waits and the game runtime's steps; the rest waits for the shelf.
        const std::string next = m_opts.then_open.substr(0, m_opts.then_open.find(','));
        if (next.rfind("pad-", 0) != 0 && next.rfind("wait-", 0) != 0 && next != "runtime-folder") return;
    }
    std::string tab = std::exchange(m_opts.then_open, {});
    // A comma list: the next one 3 s later.
    if (const size_t comma = tab.find(','); comma != std::string::npos) {
        m_opts.then_open = tab.substr(comma + 1);
        m_opts.then_open_at = g_ui.clock + 3.0;
        tab.resize(comma);
    }
    const bool test = m_opts.mute && m_opts.data_dir.has_value();
    if (test && tab.rfind("menu-", 0) == 0) {
        // A handheld's menu (1-based), as a click on the focused handheld opens it.
        const int n = std::atoi(tab.c_str() + 5) - 1;
        if (n >= 0 && n < (int)m_hh.size()) {
            set_focus(n);
            open_handheld_menu(*m_hh[n], -1);
            PV_LOG("--then-open %s: menu of handheld %d open", tab.c_str(), n + 1);
        } else {
            PV_LOG("--then-open %s: no such handheld", tab.c_str());
        }
    } else if (test && tab.rfind("second-copy-", 0) == 0) {
        // Handheld N's (1-based) Play a second copy, as its menu item does (only when the menu offers it).
        const int n = std::atoi(tab.c_str() + 12) - 1;
        if (n >= 0 && n < (int)m_hh.size()) open_second_copy(*m_hh[n], "--then-open");
        else PV_LOG("--then-open %s: no such handheld", tab.c_str());
    } else if (test && tab == "steps-from-file") {
        // A check that decides its next steps by what it sees: more.steps in the data folder holds them, as the
        // list of --then-open; looked for every quarter second until one says "end".
        const std::filesystem::path more = m_paths.root / "more.steps";
        std::string next = platform::read_text(more);
        while (!next.empty() && (unsigned char)next.back() <= ' ') next.pop_back();
        std::error_code gone;
        if (!next.empty()) std::filesystem::remove(more, gone);
        if (next != "end") {
            m_opts.then_open = (next.empty() ? "" : next + ",") + tab;
            m_opts.then_open_at = g_ui.clock + 0.25;
        }
    } else if (test && (tab == "wait-gift-trade" || tab == "wait-gift-run" || tab == "wait-gift-given")) {
        // The rest of the list waits until an event box's trade is agreed, a DS game runs with its Wi-Fi on, or
        // it has its gift: looked at every half second, for 240 s.
        if (tab != m_shelf_wait_token) m_shelf_wait_token = tab, m_shelf_wait_tries = 0;
        const bool agreed = std::any_of(m_gift_boxes.begin(), m_gift_boxes.end(), [&](const GiftBox& b) { return tab == "wait-gift-trade" ? b.agreed() : tab == "wait-gift-run" ? b.joined : b.told; });
        if (!agreed && ++m_shelf_wait_tries < 480) {
            m_opts.then_open = tab + (m_opts.then_open.empty() ? "" : "," + m_opts.then_open);
            m_opts.then_open_at = g_ui.clock + 0.5;
        } else {
            m_shelf_wait_token.clear();
            PV_LOG("--then-open %s: %s", tab.c_str(), agreed ? "agreed" : "never agreed");
        }
    } else if (test && tab.rfind("event-gift-", 0) == 0) {
        // Handheld N's (1-based) event Pokémon, as its menu item does.
        const int n = std::atoi(tab.c_str() + 11) - 1;
        if (n >= 0 && n < (int)m_hh.size()) open_event_gifts(*m_hh[n], "--then-open");
        else PV_LOG("--then-open %s: no such handheld", tab.c_str());
    } else if (test && (tab == "gift-go" || tab == "gift-let-go" || tab.rfind("gift-pick-", 0) == 0)) {
        if (m_modal != Modal::EventGift && m_modal != Modal::GiftStop) PV_LOG("--then-open %s: no event dialog open", tab.c_str());
        else if (tab == "gift-go") m_gift_test_go = true;
        else if (tab == "gift-let-go") m_gift_test_leave = true;
        else m_gift_test_row = std::atoi(tab.c_str() + 10);
    } else if (test && tab.rfind("copy-pick-", 0) == 0) {
        // The second copy's picker: row R (0 the new empty save), as a click on it picks it.
        const int r = std::atoi(tab.c_str() + 10);
        if (m_modal == Modal::SecondCopy && app::copies::can_pick(m_copy_rows, r)) {
            m_copy_row = r;
            PV_LOG("--then-open %s: row %d picked (%s)", tab.c_str(), r, r == 0 ? "a new empty save" : m_copy_rows[(size_t)r].save_id.c_str());
        } else {
            PV_LOG("--then-open %s: no picker open, or that row cannot be picked", tab.c_str());
        }
    } else if (test && (tab == "copy-start" || tab == "copy-start-connected")) {
        if (m_modal == Modal::SecondCopy) m_copy_test = tab == "copy-start" ? 1 : 2;
        else PV_LOG("--then-open %s: no picker open", tab.c_str());
    } else if (test && tab.rfind("plug-", 0) == 0) {
        // A cable between handhelds N and M (1-based), as their menu's Connect does.
        const size_t dash = tab.find('-', 5);
        const int a = std::atoi(tab.c_str() + 5), b = dash == std::string::npos ? 0 : std::atoi(tab.c_str() + dash + 1);
        if (a >= 1 && b >= 1 && a != b && a <= (int)m_hh.size() &&
            b <= (int)m_hh.size()) {
            PV_LOG("--then-open %s: connecting handhelds %d and %d", tab.c_str(), a, b);
            connect_cable(m_hh[a - 1]->serial, m_hh[b - 1]->serial);
        } else {
            PV_LOG("--then-open %s: no such handhelds", tab.c_str());
        }
    } else if (test && tab.rfind("cart-menu-", 0) == 0) {
        // A top-row cart's menu, as a click on it opens it.
        if (const int gi = game_index(tab.substr(10)); gi >= 0 && running() && handheld_of_game(gi) < 0) {
            open_cart_menu(gi);
            PV_LOG("--then-open %s: open", tab.c_str());
        } else {
            PV_LOG("--then-open %s: no such cart in the top row", tab.c_str());
        }
    } else if (test && tab == "cart-connect") {
        // Start connected in the open cart menu, pressed on its next frame (only when it is enabled).
        if (m_cart_menu >= 0) m_cart_test_connect = true;
        else PV_LOG("--then-open cart-connect: no cart menu open");
    } else if (test && tab.rfind("drop-", 0) == 0) {
        // A top-row cart dropped on handheld N (1-based), as a drag there ends: drop-<game>-<N>.
        const size_t dash = tab.rfind('-');
        const int gi = game_index(tab.substr(5, dash - 5));
        const int n = std::atoi(tab.c_str() + dash + 1) - 1;
        if (gi < 0 || n < 0 || n >= (int)m_hh.size() || handheld_of_game(gi) >= 0 || !m_hh[n]->live()) {
            PV_LOG("--then-open %s: no such cart or handheld", tab.c_str());
        } else if (const String why = drop_refusal(gi, n); !why.isEmpty()) {
            PV_LOG("--then-open %s: it cannot start connected there (%s); flies back", tab.c_str(), why.toUTF8().c_str());
        } else {
            PV_LOG("top-row cart %s dropped: starts connected (--then-open %s)", m_games[gi].game.id.c_str(), tab.c_str());
            set_focus(n);
            start_connected(gi);
        }
    } else if (test && tab.rfind("port2-", 0) == 0) {
        // A GameCube game started from the Game Boy Advance picker with the --pak save in port 2, as its
        // Start does (the Pokémon Center reminder, then the Box warning, then the start).
        const int gi = game_index(tab.substr(6));
        std::vector<app::PakCart> carts;
        std::string why;
        if (tab != m_select_token) m_select_token = tab, m_select_tries = 0;
        if (gi < 0 && ++m_select_tries < 120) {
            // Until the disc was told apart it is not on the shelf: asked again every half second, for a minute.
            m_opts.then_open = tab + (m_opts.then_open.empty() ? "" : "," + m_opts.then_open);
            m_opts.then_open_at = g_ui.clock + 0.5;
        } else if (gi < 0 || !m_games[gi].game.gamecube() || running() || m_modal != Modal::None) {
            PV_LOG("--then-open %s: no such GameCube game, or a game runs or a dialog is open", tab.c_str());
        } else if (!app::pak::carts_for(m_opts.pak, *m_library, m_games, &carts, &why, m_games[gi].game.gba_port_games)) {
            PV_LOG("--then-open %s: %s", tab.c_str(), why.c_str());
        } else {
            PV_LOG("--then-open %s: started from the picker with %zu cart(s) in port 2", tab.c_str(), carts.size());
            start_gamecube_from_picker(gi, std::move(carts));
        }
    } else if (test && tab == "gba-restart-ask") {
        // The menu's Restart the Game Boy Advance, as a player picks it: its dialog first.
        Handheld* gc = stadium();
        if (gc && gba_restart_offered(*gc)) ask_gba_restart(*gc);
        else PV_LOG("--then-open gba-restart-ask: no Game Boy Advance on the stage");
    } else if (test && tab == "gba-restart-button") {
        // The restart button on the Game Boy Advance's label, as a click on it presses it.
        press_gba_restart_button("--then-open gba-restart-button");
    } else if (test && tab == "gba-restart") {
        Handheld* gc = stadium();
        if (gc && gc->session && gc->session->gba_window_shown()) restart_gba(*gc);
        else PV_LOG("--then-open gba-restart: no Game Boy Advance on the stage");
    } else if (test && tab.rfind("saves-", 0) == 0) {
        // The Saves tab opened on a game, as its cart's Manage save does (a disc waits until it was told apart).
        if (tab != m_select_token) m_select_token = tab, m_select_tries = 0;
        if (const int gi = game_index(tab.substr(6)); gi < 0 && ++m_select_tries < 120) {
            m_opts.then_open = tab + (m_opts.then_open.empty() ? "" : "," + m_opts.then_open);
            m_opts.then_open_at = g_ui.clock + 0.5;
        } else if (gi >= 0) {
            open_saves_on(gi);
            PV_LOG("--then-open %s: open", tab.c_str());
        } else {
            PV_LOG("--then-open %s: no such cartridge", tab.c_str());
        }
    } else if (test && tab == "unplug") {
        const auto cables = all_cables();
        PV_LOG("--then-open unplug: taking out %zu cable(s)", cables.size());
        for (const app::Cable& c : cables) unplug_cable(c.id);
    } else if (test && (tab == "controls-pad" || tab == "controls-keys")) {
        // The on-screen controls show a controller's buttons, or the keys, as after a press of one.
        m_controls_pad = tab == "controls-pad";
        PV_LOG("--then-open %s: the on-screen controls show the %s", tab.c_str(), m_controls_pad ? "controller's buttons" : "keys");
    } else if (test && (tab == "controls-off" || tab == "controls-legend" || tab == "controls-full")) {
        // Settings' "Show controls on screen", as its choice sets it.
        const app::ControlsShown v = tab == "controls-off"    ? app::ControlsShown::Off
                                     : tab == "controls-full" ? app::ControlsShown::Full
                                                              : app::ControlsShown::Legend;
        set_controls_shown(v, "--then-open");
        save_config();
        PV_LOG("show controls on screen: %s (--then-open %s)", app::controls_shown_id(m_cfg.show_controls), tab.c_str());
    } else if (test && (tab == "lights-on" || tab == "lights-off")) {
        // Settings' "Light buttons when pressed", as its switch sets it.
        m_cfg.light_buttons = tab == "lights-on";
        save_config();
        PV_LOG("light buttons when pressed: %s (--then-open %s)", m_cfg.light_buttons ? "on" : "off", tab.c_str());
    } else if (test && tab == "controls-light") {
        // The focused game's A lit for 2 s, as a key held on it lights it (for pictures).
        m_light_test = 2.0;
        PV_LOG("--then-open controls-light: the focused game's A lit for 2 s");
    } else if (test && tab.rfind("shelf-", 0) == 0) {
        // A shelf tab picked, as a click on it does (shelf-all, shelf-gb, shelf-gbc, shelf-gba, shelf-n64, shelf-gc).
        set_shelf(app::clean_shelf_id(tab.substr(6)), "--then-open");
        PV_LOG("--then-open %s: shelf %s shown", tab.c_str(), m_shelf_shown.c_str());
    } else if (test && tab == "wait-scan") {
        // The rest of the list waits until the first ROMs folder scan has ended (and the shelf and the
        // Pokédex pictures followed it): looked at again every half second, for 180 s.
        if (tab != m_shelf_wait_token) m_shelf_wait_token = tab, m_shelf_wait_tries = 0;
        if (m_roms && (m_rv.scanning || !m_rv.looked) && ++m_shelf_wait_tries < 360) {
            m_opts.then_open = tab + (m_opts.then_open.empty() ? "" : "," + m_opts.then_open);
            m_opts.then_open_at = g_ui.clock + 0.5;
        } else {
            m_shelf_wait_tries = 0;
            m_shelf_wait_token.clear();
            PV_LOG("--then-open wait-scan: the ROMs folder scan has ended, %zu cartridge(s) on the shelf", m_games.size());
        }
    } else if (test && tab.rfind("wait-shelf-", 0) == 0) {
        // The rest of the list waits until the shelf holds that many cartridges (the checks change the
        // ROMs folder meanwhile): looked at again every half second, for 60 s.
        if (tab != m_shelf_wait_token) m_shelf_wait_token = tab, m_shelf_wait_tries = 0;
        const int want = std::atoi(tab.c_str() + 11);
        if ((int)m_games.size() != want && ++m_shelf_wait_tries < 120) {
            m_opts.then_open = tab + (m_opts.then_open.empty() ? "" : "," + m_opts.then_open);
            m_opts.then_open_at = g_ui.clock + 0.5;
        } else {
            m_shelf_wait_tries = 0;
            m_shelf_wait_token.clear();
            PV_LOG("--then-open %s: the shelf holds %zu cartridge(s)", tab.c_str(), m_games.size());
        }
    } else if (test && tab.rfind("theme-", 0) == 0 && app::themes::valid_id(tab.substr(6))) {
        // Settings' Theme, as its chips set it (a theme that was not found shows the default).
        m_cfg.theme = tab.substr(6);
        apply_theme_and_sound_prefs();
        save_config();
        PV_LOG("--then-open %s: theme %s (%s shown)", tab.c_str(), m_cfg.theme.c_str(), g_ui.t->id.toUTF8().c_str());
    } else if (test && (tab == "picture-fit" || tab == "picture-whole")) {
        // Settings' Fullscreen picture, as its chips set it.
        set_fullscreen_whole(tab == "picture-whole", "--then-open");
    } else if (test && (tab == "sgb-border-hide" || tab == "sgb-border-show")) {
        set_sgb_border(tab == "sgb-border-show", "--then-open"); // as Settings' Super Game Boy border does
    } else if (test && (tab == "ra-mark-signed" || tab == "ra-mark-refused")) {
        // The top row's RetroAchievements mark with a made-up account held in memory only (never stored,
        // never given to a game: muted runs play without the account), signed in or refused.
        if (!m_ra) m_ra = app::cheevos::Account{"Tester", "made-up"};
        m_ra_live = std::make_shared<std::atomic<bool>>(true);
        m_ra_refused = tab == "ra-mark-refused";
        PV_LOG("--then-open %s: a made-up account in memory, %s", tab.c_str(), m_ra_refused ? "its sign-in refused" : "signed in");
    } else if (test && (tab == "marks-on" || tab == "marks-off")) {
        // Settings' "Show progress on the shelf", as its switch sets it.
        m_cfg.achievements_on_shelf = tab == "marks-on";
        save_config();
        PV_LOG("--then-open %s: progress on the shelf %s", tab.c_str(), m_cfg.achievements_on_shelf ? "shown" : "hidden");
    } else if (test && tab == "achievements-settings") {
        // Settings at RetroAchievements, as --open achievements opens it.
        open_settings(app::settings::Category::Achievements, "--then-open", true);
        PV_LOG("--then-open achievements-settings: open");
    } else if (test && tab.rfind("card-", 0) == 0) {
        // The Trainer Card, as its door, chips, keys and rows work it.
        namespace cdn = app::card;
        const std::string w = tab.substr(5);
        if (w == "fake") {
            // Made-up lists for the games on the shelf, made in memory (nothing is asked; the check's own data
            // folder may keep them): in turn mastered, beaten in hardcore, under way in both modes, completed in
            // softcore, beaten in softcore, mastered before a set update, untouched, no set, just started, most of
            // the way with missables still locked. Made-up last plays order Recent; the first game under way gets
            // made-up unlock times for this run (as its session start would give), two of them from this session.
            using namespace app::cheevos;
            const std::string today = platform::timestamp_human().substr(0, 10);
            static const char* kSteps[] = {"Boulder Badge", "Cascade Badge", "Thunder Badge", "Rainbow Badge"};
            static const char* kMiss[] = {"Catch Mew", "Trade for Farfetch'd", "The Old Amber"};
            m_rp.clear();
            m_rp_dates.clear();
            m_tc_fake_played.clear();
            std::string timed_game;
            int k = 0;
            for (const GameAsk& a : progress_asks()) {
                GameProgress g;
                g.game = a.game;
                g.md5 = a.md5;
                g.ra_id = 7000 + (uint32_t)k;
                g.title = a.game;
                g.unlocks_known = true;
                g.set_fetched = today;
                const int state = k++ % 10;
                if (state == 7) {
                    g.ra_id = 0;
                    m_rp.push_back(std::move(g));
                    continue;
                }
                for (int n = 0; n < 20; n++) {
                    Achievement x;
                    x.id = g.ra_id * 100 + (uint32_t)n;
                    x.title = n < 4 ? kSteps[n] : n == 4 ? "Champion" : n < 8 ? kMiss[n - 5] : "Extra " + std::to_string(n);
                    x.description = n < 4 ? "Earn this badge on your journey" : n == 4 ? "Beat the Elite Four" : n < 8 ? "Can be missed for good"
                                                                                                                    : "A made-up achievement";
                    x.points = n == 4 ? 25 : n < 8 && n > 4 ? 10 : 5;
                    x.type = n < 4 ? AchType::Progression : n == 4 ? AchType::Win : n < 8 ? AchType::Missable : AchType::Standard;
                    const bool all = state == 0 || state == 3 || state == 5;
                    const bool beat = state == 1 || state == 4;
                    x.unlocked = all || (beat && (n <= 4 || n >= 12)) || (state == 2 && (n % 4 != 3)) || (state == 8 && (n == 0 || n == 9)) ||
                                 (state == 9 && n != 3 && n != 5 && n != 6 && n != 4);
                    x.hardcore = x.unlocked && (state == 0 || state == 5 || state == 1 || (state == 2 && n % 2 == 0));
                    g.achievements.push_back(std::move(x));
                }
                if (state == 5) { // mastered, then the set gained two: open again
                    g.best = Ribbon::Mastered;
                    for (int n = 20; n < 22; n++) {
                        Achievement x;
                        x.id = g.ra_id * 100 + (uint32_t)n;
                        x.title = "New " + std::to_string(n);
                        x.description = "Added by a set update";
                        x.points = 5;
                        x.is_new = true;
                        g.achievements.push_back(std::move(x));
                    }
                    g.set_added = 2;
                }
                g.best = std::max(g.best, ribbon_of(g));
                if (state != 6 && state != 8) { // played on this PC, one game a day further back
                    char hm[8];
                    snprintf(hm, sizeof hm, " %02d:%02d", 9 + k % 12, (k * 7) % 60);
                    m_tc_fake_played[g.game] = cdn::days_before(today, k) + hm;
                }
                if (state == 2 && timed_game.empty()) {
                    // The service's times for it (as its session start would give them), the last two made now.
                    timed_game = g.game;
                    app::cheevos::SessionTimes st;
                    st.dated = true;
                    const int64_t now_s = (int64_t)std::time(nullptr);
                    int unlocked = 0;
                    for (const auto& x : g.achievements) unlocked += x.unlocked ? 1 : 0;
                    int seen = 0;
                    for (const auto& x : g.achievements) {
                        if (!x.unlocked) continue;
                        const int left = unlocked - ++seen;
                        const int64_t when = left < 2 ? now_s - 60 * (left + 1) : now_s - 86400 * (3 + left);
                        st.softcore.push_back({x.id, when});
                        if (x.hardcore) st.hardcore.push_back({x.id, when});
                    }
                    m_rp_dates.set_service(g.game, st);
                }
                m_rp.push_back(std::move(g));
            }
            // As if this run began ten minutes ago: the two newest times are this session's.
            m_run_since = app::dates::local_time((int64_t)std::time(nullptr) - 600);
            if (!m_ra) m_ra = app::cheevos::Account{"RedAce99", "made-up"};
            m_ra->score = 4880;
            m_ra->softcore_score = 310;
            m_ra_live = std::make_shared<std::atomic<bool>>(true);
            m_ra_refused = false;
            m_rp_updated = platform::timestamp_human();
            PV_LOG("--then-open card-fake: %zu made-up list(s) in memory, a made-up account (never stored)", m_rp.size());
        } else if (w == "open") {
            open_trainer_card("--then-open", m_profile_rect);
        } else if (w == "close") {
            close_trainer_card("--then-open");
        } else if (w.rfind("section-", 0) == 0) {
            m_tc_section = cdn::section_from_id(w.substr(8));
            m_tc_row = 0;
            m_tc_sc.s.jump(0);
        } else if (w.rfind("search-", 0) == 0) {
            m_tc_section = cdn::Section::Search;
            m_tc_query = Unicode::FromUTF8(w.substr(7));
            m_tc_row = 0;
            m_tc_sc.s.jump(0);
        } else if (w == "enter") {
            m_tc_test_enter = true; // the focused row, as Enter opens it
        } else if (w == "hold-queue") {
            // Refresh all held at its 12th game of the shelf (nothing is asked), for a picture of its pill.
            std::vector<std::string> ids;
            for (const auto& a : progress_asks()) ids.push_back(a.game);
            m_tc_hold = true;
            m_tc_queue.start(ids, true);
            for (int i = 0; i < 11 && m_tc_queue.active(); i++) m_tc_queue.answered(app::cheevos::FetchResult::Ok);
        } else if (w == "release-queue") {
            m_tc_hold = false;
            m_tc_queue.cancel();
        } else if (w.rfind("dpi-", 0) == 0) {
            // The display taken as this many dpi (144: 150 %), for the text floors of a high-dpi screen.
            m_test_dpi = (unsigned)std::clamp(std::atoi(w.c_str() + 4), 0, 480);
        } else if (w == "offline") {
            m_bc_offline = true; // as when the service cannot be reached: the lists as seen last
        } else if (w == "empty") {
            // Signed in with nothing kept yet (a first use): no lists, never asked.
            m_bc_offline = false;
            m_rp.clear();
            m_rp_updated.clear();
            m_tc_row = 0;
            m_tc_sc.s.jump(0);
        } else if (w.rfind("pick-", 0) == 0) {
            // card-pick-<game>-<achievement id>: that row pressed.
            const size_t dash = w.rfind('-');
            tc_open_game(game_index(w.substr(5, dash - 5)), (uint32_t)std::strtoul(w.c_str() + dash + 1, nullptr, 10));
        }
        PV_LOG("--then-open %s", tab.c_str());
    } else if (test && tab == "marks-fake") {
        // Made-up lists for the games on the shelf, made in memory (the service is never asked; the
        // check's own data folder may keep them): in turn mastered, beaten in hardcore, under way in
        // both modes, completed, beaten in softcore, mastered before a set update, untouched, no set,
        // under way in softcore.
        using namespace app::cheevos;
        static const char* kSteps[] = {"Boulder Badge", "Cascade Badge", "Thunder Badge", "Rainbow Badge"};
        m_rp.clear();
        int k = 0;
        for (const GameAsk& a : progress_asks()) {
            GameProgress g;
            g.game = a.game;
            g.md5 = a.md5;
            g.ra_id = 7000 + (uint32_t)k;
            g.title = a.game;
            g.unlocks_known = true;
            const int state = k++ % 9;
            if (state == 7) { // no set for this ROM
                g.ra_id = 0;
                m_rp.push_back(std::move(g));
                continue;
            }
            for (int n = 0; n < 20; n++) {
                Achievement x;
                x.id = g.ra_id * 100 + (uint32_t)n;
                x.title = n < 4 ? kSteps[n] : n == 4 ? "Champion" : "Extra " + std::to_string(n);
                x.points = n == 4 ? 25 : 5;
                x.type = n < 4 ? AchType::Progression : n == 4 ? AchType::Win : AchType::Standard;
                const bool all = state == 0 || state == 3 || state == 5;
                const bool beat = state == 1 || state == 4;
                x.unlocked = all || (beat && n <= 6) || (state == 2 && n % 2 == 1) || (state == 8 && n % 3 == 0);
                x.hardcore = x.unlocked && (state == 0 || state == 5 || state == 1 || (state == 3 && n % 4 != 0) || (state == 2 && n % 4 == 1));
                g.achievements.push_back(std::move(x));
            }
            if (state == 5) { // mastered, then the set gained two: open again
                g.best = Ribbon::Mastered;
                for (int n = 20; n < 22; n++) {
                    Achievement x;
                    x.id = g.ra_id * 100 + (uint32_t)n;
                    x.title = "New " + std::to_string(n);
                    x.points = 5;
                    x.is_new = true;
                    g.achievements.push_back(std::move(x));
                }
                g.set_added = 2;
            }
            g.best = std::max(g.best, ribbon_of(g));
            m_rp.push_back(std::move(g));
        }
        if (!m_ra) m_ra = app::cheevos::Account{"Tester", "made-up"};
        m_ra_live = std::make_shared<std::atomic<bool>>(true);
        m_ra_refused = false;
        PV_LOG("--then-open marks-fake: %zu made-up list(s) in memory, a made-up account (never stored)", m_rp.size());
    } else if (test && tab.rfind("marks-reach-", 0) == 0) {
        // That game's last achievement unlocked in hardcore as a game's log reports it, every other one
        // already unlocked in hardcore: the mastery moment (toast, and the mark waiting for the Library).
        const std::string id = tab.substr(12);
        const int gi = game_index(id);
        app::cheevos::Unlock u;
        for (auto& g : m_rp)
            if (g.game == id && !g.achievements.empty()) {
                for (auto& a : g.achievements) a.unlocked = a.hardcore = true, a.pending = false, a.is_new = false;
                auto& last = g.achievements.back();
                last.unlocked = last.hardcore = false;
                g.set_added = 0;
                g.best = app::cheevos::ribbon_of(g);
                u.id = last.id;
                u.title = last.title;
                u.hardcore = true;
            }
        if (gi >= 0 && u.id != 0) note_unlock(id, gi, u);
        PV_LOG("--then-open %s: %s", tab.c_str(), gi >= 0 && u.id != 0 ? "mastered" : "no list for that game");
    } else if (test && tab == "marks-signed-out") {
        // Back to no account, as after Sign out (the made-up lists go with it).
        m_ra.reset();
        m_rp.clear();
        m_marks_waiting.clear();
        m_mark_land.clear();
        PV_LOG("--then-open marks-signed-out");
    } else if (test && charm_hook(tab)) {
    } else if (test && tab.rfind("badges-", 0) == 0) {
        // The achievements panel, as its tab, controls and keys work it.
        const std::string w = tab.substr(7);
        if (w == "open") open_badge_case("--then-open");
        else if (w == "close") close_badge_case("--then-open");
        else if (w == "show-all") m_bc_show = app::badges::Show::All;
        else if (w == "show-missing") m_bc_show = app::badges::Show::Missing;
        else if (w == "show-unlocked") m_bc_show = app::badges::Show::Unlocked;
        else if (w == "type-missable") m_bc_types ^= app::badges::kMissable;
        else if (w == "type-progression") m_bc_types ^= app::badges::kProgression;
        else if (w == "type-win") m_bc_types ^= app::badges::kWin;
        else if (w == "types-off") m_bc_types = 0;
        else if (w == "sort-menu") m_bc_sort_open = true;
        else if (w.rfind("sort-", 0) == 0) {
            m_cfg.achievements_sort = app::badges::sort_id(app::badges::sort_from_id(w.substr(5)));
            m_bc_sort_open = false;
        }
        else if (w == "refresh") bc_ask(bc_target(), true);
        else if (w.rfind("expand-", 0) == 0) m_bc_expanded = (uint32_t)std::strtoul(w.c_str() + 7, nullptr, 10);
        else if (w == "shelf-keys") m_bc_keys = false;
        else if (w == "fill-progression" || w.rfind("fill-hard-but-", 0) == 0) {
            // The shown game's list as a check needs it for a moment: every progression achievement
            // unlocked in softcore, or every achievement but one unlocked in hardcore (that one locked).
            const int gi = bc_target();
            const uint32_t keep = w == "fill-progression" ? 0 : (uint32_t)std::strtoul(w.c_str() + 14, nullptr, 10);
            for (auto& g : m_rp)
                if (gi >= 0 && g.game == m_games[gi].game.id)
                    for (auto& a : g.achievements) {
                        if (keep == 0 && a.type == app::cheevos::AchType::Progression && !a.unlocked) a.unlocked = true;
                        if (keep != 0) a.unlocked = a.hardcore = a.id != keep, a.pending = false;
                    }
        }
        else if (w.rfind("lock-", 0) == 0) {
            // badges-lock-<id>[-for-<game>]: that achievement of the shown game (or that one) locked again, for a moment a check needs.
            const uint32_t id = (uint32_t)std::strtoul(w.c_str() + 5, nullptr, 10);
            int gi = bc_target();
            if (const size_t f = w.find("-for-"); f != std::string::npos)
                for (int i = 0; i < (int)m_games.size(); i++)
                    if (m_games[i].game.id == w.substr(f + 5)) gi = i;
            for (auto& g : m_rp)
                if (gi >= 0 && g.game == m_games[gi].game.id)
                    if (app::cheevos::Achievement* a = app::cheevos::find_achievement(g, id)) a->unlocked = a->hardcore = a->pending = false;
        }
        else if (w.rfind("unlock-", 0) == 0) {
            // badges-unlock-<id>-soft|hard[-for-<game>]: an unlock as a game's log reports it, for the
            // shown game (or that one).
            std::string v = w;
            int gi = bc_target();
            if (const size_t f = v.find("-for-"); f != std::string::npos) {
                const std::string id = v.substr(f + 5);
                v = v.substr(0, f);
                gi = -1;
                for (int i = 0; i < (int)m_games.size(); i++)
                    if (m_games[i].game.id == id) gi = i;
            }
            const size_t dash = v.rfind('-');
            app::cheevos::Unlock u;
            u.id = (uint32_t)std::strtoul(v.c_str() + 7, nullptr, 10);
            u.hardcore = v.substr(dash + 1) == "hard";
            if (gi >= 0)
                for (const auto& g : m_rp)
                    if (g.game == m_games[gi].game.id)
                        if (const app::cheevos::Achievement* a = app::cheevos::find_achievement(g, u.id)) u.title = a->title;
            if (gi >= 0) note_unlock(m_games[gi].game.id, gi, u);
        }
        else if (w == "scroll-subsets") m_bc_scroll_subsets = true; // the list from its first subset's header
        else if (w.rfind("sub-show-", 0) == 0) {
            // badges-sub-show-all|missing|unlocked: the shown game's first subset's own Show.
            const int gi = bc_target();
            for (const auto& g : m_rp)
                if (gi >= 0 && g.game == m_games[gi].game.id && !g.subsets.empty())
                    m_bc_sub_show[g.subsets[0].set_id] = w == "sub-show-missing" ? app::badges::Show::Missing
                                                         : w == "sub-show-unlocked" ? app::badges::Show::Unlocked : app::badges::Show::All;
        }
        else if (w.rfind("session-", 0) == 0) {
            // badges-session-<game>-<service id>: as if that running game's RetroArch said it started its
            // session with the service ("Game N loaded"); the app's own session start follows (pretend service only).
            const std::string v = w.substr(8);
            const size_t dash = v.rfind('-');
            const std::string id = dash == std::string::npos ? v : v.substr(0, dash);
            const uint32_t ra = dash == std::string::npos ? 0 : (uint32_t)std::strtoul(v.c_str() + dash + 1, nullptr, 10);
            bool found = false;
            for (auto& h : m_hh)
                if (h->session && h->session->game_id() == id && !h->session->finished()) {
                    h->ra_test_loaded = ra;
                    h->ra_test_user = m_ra ? m_ra->user : std::string();
                    found = true;
                }
            PV_LOG("--then-open %s: %s", tab.c_str(), found ? "its session started" : "that game is not running: nothing to ask");
        }
        PV_LOG("--then-open %s", tab.c_str());
    } else if (test && tab.rfind("toast-hold-", 0) == 0) {
        // The unlock toasts shown stop at that moment of their motion (ms), for pictures of it.
        m_toast_hold = std::max(0.0, std::atof(tab.c_str() + 11) / 1000.0);
        PV_LOG("--then-open %s: unlock toasts held at %.0f ms", tab.c_str(), m_toast_hold * 1000);
    } else if (test && tab.rfind("toast-margin-", 0) == 0) {
        // The fullscreen margin taken as this many px a side (-1: as the screen leaves it), for pictures
        // of the forms a thinner screen gets.
        m_toast_margin_px = tab == "toast-margin-off" ? -1 : std::atof(tab.c_str() + 13);
        PV_LOG("--then-open %s: the fullscreen margin taken as %.0f px a side", tab.c_str(), m_toast_margin_px);
    } else if (test && tab == "toast-run") {
        m_toast_hold = -1;
        m_toast_hold_logged = -2;
        PV_LOG("--then-open toast-run");
    } else if (test && tab == "toasts-clear") {
        m_toasts.clear_unlocks();
        m_toast_hold_logged = -2;
        PV_LOG("--then-open toasts-clear: the unlock toasts gone");
    } else if (test && tab == "pick-fullscreen") {
        // The open handheld menu's Fullscreen (or Back to the stage) item, moved to and picked as Down and Enter do.
        Handheld* mh = m_menu_open ? handheld_by_serial(m_menu_serial) : nullptr;
        if (mh) {
            const std::vector<MenuEntry> items = handheld_menu_entries(*mh);
            for (int i = 0; i < (int)items.size(); i++)
                if (items[i].kind == MenuItem::Fullscreen) m_menu_item = i;
            m_menu_pick = true;
        }
        PV_LOG("--then-open pick-fullscreen: %s", mh ? "its Fullscreen item" : "no menu open");
    } else if (test && tab == "key-esc") {
        PV_LOG("--then-open key-esc: Esc, as the keyboard hook hands it over from a game window");
        host_key_presses.fetch_or(1u << app::kHostKeyEsc);
    } else if (test && tab == "close-menu") {
        close_handheld_menu();
        m_cable_menu = 0;
    } else if (test && tab == "cable-menu") {
        // The menu of the first cable, at the middle of its line, as a click there opens it.
        const DrawnCable* c = nullptr;
        for (const DrawnCable& d : m_cables)
            if (d.out_t < 0 && !d.points.empty()) c = &d;
        if (c) {
            close_handheld_menu();
            m_cable_menu = c->id;
            m_cable_menu_at = c->points[c->points.size() / 2];
            m_cable_menu_t = 0;
            PV_LOG("--then-open cable-menu: open at %.0f,%.0f", m_cable_menu_at.x, m_cable_menu_at.y);
        } else {
            PV_LOG("--then-open cable-menu: no cable");
        }
    } else if (!app::collection::token_allowed(app::collection::current(), tab)) {
        PV_LOG("--then-open %s: the %s collection has no Pokédex; nothing happens", tab.c_str(), app::collection::current().id.c_str());
    } else if (tab == "pokedex" && m_opts.mute && m_opts.data_dir) {
        // Open for 3 s, then the rest of the list.
        open_dex();
        m_opts.then_open = "pokedex-close" + (m_opts.then_open.empty() ? "" : "," + m_opts.then_open);
        m_opts.then_open_at = g_ui.clock + 3.0;
    } else if (tab == "pokedex-open" && m_opts.mute && m_opts.data_dir) open_dex(); // stays open
    else if (tab == "pokedex-close" && m_opts.mute && m_opts.data_dir) close_dex();
    else if (tab == "pokedex-end" && m_opts.mute && m_opts.data_dir && m_dex_open) {
        // As End in the list: the last species focused and in view.
        m_dex_focus = DexFocus::List;
        move_dex_cursor((int)m_dex_data.list().size() - 1);
        PV_LOG("--then-open pokedex-end: the list's last species focused");
    }
    else if (tab.rfind("wait-", 0) == 0 && tab != "wait-runtime") {
        char* end = nullptr;
        const double s = std::strtod(tab.c_str() + 5, &end);
        if (end == tab.c_str() + 5 || *end || !(s >= 0) || s > 3600)
            PV_LOG("--then-open %s: not a number of seconds from 0 to 3600; not waiting", tab.c_str());
        else m_opts.then_open_at = g_ui.clock + s;
    } else if (tab.rfind("turn-off-", 0) == 0 && m_opts.mute && m_opts.data_dir) {
        // Handheld N (1-based) turned off, as Turn off in its menu does.
        const int n = std::atoi(tab.c_str() + 9) - 1;
        if (n >= 0 && n < (int)m_hh.size()) {
            PV_LOG("--then-open %s: turning off handheld %d", tab.c_str(), n + 1);
            request_turn_off(*m_hh[n]);
        } else {
            PV_LOG("--then-open %s: no such handheld", tab.c_str());
        }
    }
    else if (tab == "volume" && m_opts.mute && m_opts.data_dir && !m_hh.empty()) m_volume_serial = m_hh.back()->serial;
    else if (tab.rfind("select-", 0) == 0 && m_opts.mute && m_opts.data_dir) {
        // A cart picked on the shelf, as a click on it does: the shelf glides to it.
        // Until the ROMs folder was read the cart is not there yet: asked again every half second, for 30 s.
        if (tab != m_select_token) m_select_token = tab, m_select_tries = 0; // a new select counts its own tries
        if (const int gi = game_index(tab.substr(7)); gi >= 0) {
            m_selected = gi;
            m_detail_focus = -1;
            m_select_tries = 0;
            PV_LOG("--then-open %s: selected", tab.c_str());
        } else if (++m_select_tries < 60) {
            m_opts.then_open = tab + (m_opts.then_open.empty() ? "" : "," + m_opts.then_open);
            m_opts.then_open_at = g_ui.clock + 0.5;
        } else {
            m_select_tries = 0;
            PV_LOG("--then-open %s: no such cartridge on the shelf after 30 s; gave up", tab.c_str());
        }
    }
    else if (tab.rfind("play-", 0) == 0 && m_opts.mute && m_opts.data_dir) {
        if (const int gi = game_index(tab.substr(5)); gi >= 0) start_game(gi);
        else PV_LOG("--then-open %s: no such cartridge on the shelf", tab.c_str());
    }
    else if ((tab == "key-ctrl-tab" || tab == "key-ctrl-shift-tab") && m_opts.mute && m_opts.data_dir) {
        // As the keyboard hook hands the shortcut over from a game window in front.
        PV_LOG("--then-open %s", tab.c_str());
        host_key_presses.fetch_or(1u << (tab == "key-ctrl-tab" ? app::kHostKeyNextGame : app::kHostKeyPrevGame));
    }
    else if (tab.rfind("confirm-", 0) == 0 && m_opts.mute && m_opts.data_dir) {
        // Stadium's confirm, as Play opens it while games run (also without a Stadium build).
        if (const int gi = game_index(tab.substr(8)); gi >= 0 && running()) ask_turn_off_for(gi);
        else PV_LOG("--then-open %s: no such cartridge, or no game running", tab.c_str());
    }
    else if (tab == "click-undo" && m_opts.mute && m_opts.data_dir) {
        PV_LOG("--then-open click-undo: %s", undo_acts() && toast_alpha() >= 1.0 ? "the pill is shown" : "no Undo pill shown");
        m_click_undo = 2;
    }
    else if (tab.rfind("pad-", 0) == 0 && m_opts.mute && m_opts.data_dir) {
        if (!inject_pad(tab) && m_onboarding) {
            // A press the setup step did not take would leave the rest landing on the wrong buttons.
            PV_LOG("--then-open %s: not taken on the setup step; the rest of the list is dropped", tab.c_str());
            m_opts.then_open.clear();
        }
        if (!m_opts.then_open.empty()) m_opts.then_open_at = g_ui.clock + 0.4; // presses come quicker than tabs
    }
    else if (tab.rfind("hold-", 0) == 0 && m_opts.mute && m_opts.data_dir) test_play(tab);
    else if (tab == "undo" && m_opts.mute && m_opts.data_dir) {
        PV_LOG("--then-open undo: %s", undo_offered() ? "Undo pressed" : "no Undo offered");
        undo_last();
    }
    else if (tab == "fullscreen" && m_opts.mute && m_opts.data_dir) toggle_fullscreen();
    else if (tab.rfind("front-", 0) == 0 && m_opts.mute && m_opts.data_dir) {
        // Who is in front, as if so (a desktop nobody sees has no foreground window): the strip's look.
        const std::string who = tab.substr(6);
        if (who == "app") m_front_test = (int)app::frame::Front::Host;
        else if (who == "game") m_front_test = (int)app::frame::Front::Game;
        else if (who == "other") m_front_test = (int)app::frame::Front::Other;
        else if (who == "real") m_front_test = -1;
        else PV_LOG("--then-open %s: not front-app, front-game, front-other or front-real (nothing changed)", tab.c_str());
    }
    else if (tab == "runtime-folder" && test) {
        // The game runtime step's "Use a folder", as its button does (the folder comes from --pick-folder).
        if (m_onboarding && m_onboard_step == kOnboardRuntimeStep && m_runtime && !m_runtime->busy()) {
            PV_LOG("--then-open runtime-folder: Use a folder");
            runtime_pick_folder();
        } else {
            PV_LOG("--then-open runtime-folder: not on the game runtime step, or a job runs; the rest of the list is dropped");
            m_opts.then_open.clear();
        }
    }
    else if (tab == "wait-runtime" && test) {
        // The list waits while the game runtime is being installed (or its job has not begun yet), at most
        // 10 minutes; when the install ends anything but ready, the rest is dropped (no press may land on
        // Try again or Download). The state is read afresh, not from the last frame's copy.
        if (m_wait_runtime_until < 0) m_wait_runtime_until = g_ui.clock + 600.0;
        const app::RuntimeStatus now = m_runtime ? m_runtime->status() : app::RuntimeStatus{};
        const bool ready = m_runtime && now.installed_set > 0 && now.bad_files.empty() &&
                           (now.state == app::RuntimeState::Ready || now.state == app::RuntimeState::UpdateAvailable);
        const bool ended_badly = now.state == app::RuntimeState::Failed || now.state == app::RuntimeState::Damaged;
        if (ready) {
            m_wait_runtime_until = -1;
            PV_LOG("--then-open wait-runtime: the game runtime is ready");
            if (!m_opts.then_open.empty()) m_opts.then_open_at = g_ui.clock + 1.0;
        } else if (!m_runtime || ended_badly || g_ui.clock >= m_wait_runtime_until) {
            PV_LOG("--then-open wait-runtime: the game runtime is not ready (state %d, error %d%s); the rest of the list is dropped",
                   (int)now.state, (int)now.error, ended_badly || !m_runtime ? "" : ", 10 minutes passed");
            m_wait_runtime_until = -1;
            m_opts.then_open.clear();
        } else { // busy, paused, or the job not begun yet
            m_opts.then_open = "wait-runtime" + (m_opts.then_open.empty() ? "" : "," + m_opts.then_open);
            m_opts.then_open_at = g_ui.clock + 0.5;
        }
    }
    else if (tab.rfind("import-n64-", 0) == 0 && test) {
        // A file chosen in a Nintendo 64 game's Import .srm dialog ("import-n64-pokestadium=D:\in\a.srm"):
        // what the dialog's Open does, on that game's saves.
        const size_t eq = tab.find('=');
        const int gi = eq == std::string::npos ? -1 : game_index(tab.substr(11, eq - 11));
        if (gi >= 0 && m_games[gi].game.n64()) {
            open_saves_on(gi);
            PV_LOG("--then-open %s: importing", tab.c_str());
            import_n64(gi, platform::path_from_utf8(tab.substr(eq + 1)));
        } else {
            PV_LOG("--then-open %s: no such Nintendo 64 game", tab.c_str());
        }
    }
    else if (tab.rfind("manage-", 0) == 0 && test) {
        // A cart's saves, as its Manage save does: the Saves tab on that cart, its row brought into view.
        if (const int gi = game_index(tab.substr(7)); gi >= 0) {
            open_saves_on(gi);
            PV_LOG("--then-open %s: its saves open", tab.c_str());
        } else {
            PV_LOG("--then-open %s: no such cartridge on the shelf", tab.c_str());
        }
    }
    else if (tab.rfind("mark-", 0) == 0 && test) PV_LOG("--then-open %s", tab.c_str()); // a point the checks wait for
    else if (tab.rfind("frames-", 0) == 0 && test) {
        // frames-start, then frames-<name>: how long the frames between the two took, from one's start to
        // the next's and the work alone, in ms.
        if (tab == "frames-start") {
            PV_LOG("--then-open %s", tab.c_str());
        } else {
            auto said = [](std::vector<double>& v) {
                std::sort(v.begin(), v.end());
                auto at = [&](double share) { return v.empty() ? 0.0 : 1000 * v[std::min(v.size() - 1, (size_t)(share * (double)v.size()))]; };
                char s[96];
                std::snprintf(s, sizeof s, "p50 %.2f p95 %.2f p99 %.2f longest %.2f", at(0.5), at(0.95), at(0.99), at(1));
                return std::string(s);
            };
            PV_LOG("--then-open %s: %zu frames, frame %s, work %s", tab.c_str(), m_frame_works.size(), said(m_frame_gaps).c_str(),
                   said(m_frame_works).c_str());
        }
        m_frames_kept = tab == "frames-start";
        m_frame_gaps.clear();
        m_frame_works.clear();
    }
    else if (tab.rfind("move-saves-", 0) == 0 && test) {
        // The saves folder moved to the folder of this name in the data folder, as Settings does it.
        const double t0 = (double)Time::GetMicrosec() / 1e6;
        move_saves_to(m_paths.root / platform::path_from_utf8(tab.substr(11)));
        PV_LOG("--then-open %s: took %.0f ms", tab.c_str(), 1000 * ((double)Time::GetMicrosec() / 1e6 - t0));
    }
    else if (tab == "toast-pair" && test) {
        // Two toasts at once, long enough for pictures at several window sizes: a note and a link toast.
        m_toasts.show({0, app::toast::Kind::Plain, tr(Str::SvLockedToast).toUTF8(), {}, 40});
        m_toasts.show({0, app::toast::Kind::Link, tr(Str::CableConnected).toUTF8(), "Red ⇄ Blue", 40});
        PV_LOG("--then-open toast-pair: two toasts shown");
    }
    else if (tab == "toast-link" && test) {
        // One link toast, long enough for a picture (in a fullscreen game's margin, say).
        m_toasts.show({0, app::toast::Kind::Link, tr(Str::CableUnplugged).toUTF8(), "Red ⇄ Blue", 14});
        PV_LOG("--then-open toast-link: a link toast shown");
    }
    else if (tab == "ask-close" && test) {
        // The close confirmation as the close box asks it while games run (the checks' runs close without it).
        if (running() && m_modal == Modal::None) {
            close_volume();
            m_modal = Modal::ConfirmClose;
            m_modal_focus = app::nav::footer_first_focus(true);
            m_modal_t = 0;
            PV_LOG("--then-open ask-close: close confirmation opened with Cancel focused");
        } else {
            PV_LOG("--then-open ask-close: no game running or a dialog open; nothing asked");
        }
    }
    else if (test && tab.rfind("settings-", 0) == 0) {
        // Settings at one category, as a click on it in the column shows it (the keys on its settings).
        if (const auto c = app::settings::category_from_id(tab.substr(9))) {
            open_settings(*c, "--then-open");
            PV_LOG("--then-open %s: shown", tab.c_str());
        } else {
            PV_LOG("--then-open %s: no such category", tab.c_str());
        }
    } else if (test && tab.rfind("savechip-", 0) == 0) {
        // The Saves page's console chip, as a click on it shows it.
        if (m_tab != Tab::Saves) switch_tab(Tab::Saves);
        set_saves_chip(tab.substr(9), "--then-open");
    } else if (test && tab.rfind("savejump-", 0) == 0) {
        // Letters typed on the Saves page, as the keyboard types them.
        if (m_tab != Tab::Saves) switch_tab(Tab::Saves);
        m_zone = Zone::Content;
        m_sv_jump.clear();
        for (char ch : tab.substr(9)) saves_type((char32)ch, "--then-open");
    }
    else if (tab == "library") switch_tab(Tab::Library);
    else if (tab == "saves") switch_tab(Tab::Saves);
    else if (tab == "settings") switch_tab(Tab::Settings);
    else PV_LOG("--then-open %s: no such tab", tab.c_str());
}

void HostApp::draw_current_page(bool stage) {
    if (stage && m_tab == Tab::Library) {
        if (Handheld* h = solo()) {
            draw_solo(*h);
            std::vector<RectF> anchors(m_hh.size(), RectF{0, 0, 0, 0});
            for (size_t i = 0; i < m_hh.size(); i++)
                if (m_hh[i].get() == h) anchors[i] = h->screen;
            if (!m_solo_mo.active()) draw_charms(anchors, true);
            return;
        }
        return draw_stage();
    }
    switch (m_tab) {
    case Tab::Library: draw_library(); break;
    case Tab::Saves: draw_saves(); break;
    case Tab::Settings: draw_settings(); break;
    }
}

void HostApp::draw_page_layer(bool stage) {
    if (!g_ui.animations) { // instant cuts: no layer
        m_page_t = -1;
        m_page_last = m_page_snap = -1;
        draw_current_page(stage);
        return;
    }
    // As the picture of the whole UI: it grows in steps through a drag; only the page's part is drawn.
    const Size size = page_size(), have = m_page_rt[0].size();
    const app::frame::Size want = app::frame::texture_size(size.x, size.y, have.x, have.y, m_frame_settled);
    if (want.w != have.x || want.h != have.y) {
        for (auto& rt : m_page_rt) rt = MSRenderTexture{Size{want.w, want.h}};
        m_page_last = m_page_snap = -1;
        m_page_t = -1;
    }
    if (m_page_t >= 0) m_page_t += g_ui.dt;
    const motion::PageBlend b = motion::page_blend(m_page_snap >= 0 ? m_page_t : -1, m_page_dir, true);
    const int into = b.active ? 1 - m_page_snap : std::max(0, m_page_last);
    {
        // The page with the background under it: an opaque picture, drawn as the window would be.
        const ScopedRenderTarget2D target{m_page_rt[into].clear(T().bg)};
        draw_background(page_rect());
        draw_current_page(stage);
    }
    Graphics2D::Flush();
    m_page_rt[into].resolve();
    m_page_last = into;
    if (b.active) {
        m_page_rt[m_page_snap](0, 0, size).draw(0, 0);
        m_page_rt[into](0, 0, size).draw(px(b.new_dx), 0, ColorF{1, b.new_alpha});
    } else {
        m_page_t = -1;
        m_page_snap = -1;
        m_page_rt[into](0, 0, size).draw(0, 0);
    }
}

void HostApp::begin_page_change(int dir) {
    if (!g_ui.animations || m_page_last < 0) return; // nothing drawn yet: no old page
    m_page_snap = m_page_last;
    m_page_t = 0;
    m_page_dir = dir;
}

void HostApp::request_close() {
    if (m_opts.confirm_close || std::none_of(m_hh.begin(), m_hh.end(), [](const auto& h) {
            // A game between its two sessions of a restart counts as running.
            return (h->session && !h->session->finished()) || h->restart != Handheld::Restart::None;
        })) {
        System::Exit();
        return;
    }
    // Another dialog is answered first; the close box works again once it is gone.
    if (m_modal != Modal::None) return;
    close_volume();
    m_modal = Modal::ConfirmClose;
    m_modal_focus = app::nav::footer_first_focus(true); // Cancel: closing turns the games off
    m_modal_t = 0;
    g_ui.play(Sfx::Prompt);
    PV_LOG("close confirmation opened with Cancel focused");
}

void HostApp::shutdown() {
    m_feeder.reset(); // every key it holds is let go
    // Once: Windows ending the session runs it from a message the close's own wait may handle.
    if (m_shutting_down) {
        if (!m_end_session) return;
        // Windows ends the session during the close's wait: the games get no extra time, and this
        // message returns only once they have ended (Windows may end the process right after).
        int budget_ms = 1800;
        for (auto& h : m_hh)
            if (h->session) {
                h->session->hurry();
                budget_ms = std::max(budget_ms, h->session->closing_budget_ms(true));
            }
        const uint64 t0 = Time::GetMillisec();
        while ((int)(Time::GetMillisec() - t0) < budget_ms &&
               !std::all_of(m_hh.begin(), m_hh.end(), [](const auto& h) { return !h->session || h->session->finished(); }))
            Sleep(10);
        return;
    }
    m_shutting_down = true;
    stop_key_hook();
    clear_sign_in_card(); // a sign-in on its way is closed at once
    close_volume();
    if (m_drag_app_volume) save_config();
    m_closing = true;
    m_dexv.cancel_read->store(true); // a picture read on its worker ends at its next piece
    m_runtime.reset(); // stops a download; its partial file waits for the next start
    m_fw.reset();      // waits for a status read (or for Windows' prompt, if one is up)
    // Every game saves and exits at the same time, within one shared budget: the usual time, the
    // extra time a slow but working quit may take, and the store. Windows ending the session gets
    // the usual time only: a game is never cut off by Windows in the middle of a write.
    const bool hurry = m_end_session;
    int budget_ms = 1800;
    for (auto& h : m_hh)
        if (h->session) budget_ms = std::max(budget_ms, h->session->closing_budget_ms(hurry));
    const uint64 t0 = Time::GetMillisec();
    bool any = false;
    for (auto& h : m_hh) {
        if (!h->session) continue;
        PV_LOG("window closing: turning %s off", h->session->instance_id().c_str());
        if (hurry) h->session->hurry();
        h->session->request_turn_off(true);
        any = true;
    }
    void* const window = s3d::Platform::Windows::Window::GetHWND();
    if (any) {
        // The window keeps answering while the games save (and Windows, ending the session, is told why to wait).
        platform::frame::block_end_session(window);
        auto all_done = [&] {
            return std::all_of(m_hh.begin(), m_hh.end(), [](const auto& h) { return !h->session || h->session->finished(); });
        };
        while (!all_done() && (int)(Time::GetMillisec() - t0) < budget_ms) {
            if (hurry) Sleep(10); // inside Windows' WM_ENDSESSION: no other message is handled now
            else platform::frame::pump_messages(10);
        }
    }
    for (auto& h : m_hh) {
        if (!h->session) continue;
        const int left = std::max<int>(0, budget_ms - (int)(Time::GetMillisec() - t0));
        h->session->shutdown(left);
        auto o = h->session->outcome();
        if (o) settle_gifts(*h, *o);
        PV_LOG("window closing: %s off (%s)", h->session->instance_id().c_str(),
               o && o->committed ? "save committed" : "no commit");
        h->session.reset();
    }
    if (any) platform::frame::unblock_end_session(window);
    stop_leftover_rumble();
    m_hh.clear();
}

// A motor left running by an older version, or by a game that was stopped mid-rumble, stops here:
// on every XInput slot no game runtime holds now.
void HostApp::stop_leftover_rumble() {
    for (int slot = 0; slot < 4; slot++) {
        const bool owned = std::any_of(m_hh.begin(), m_hh.end(), [&](const auto& h) {
            return h->controller_index == slot && h->session && h->session->phase() != app::SessionPhase::Ended;
        });
        if (!owned) XInput(slot).stopVibration();
    }
}


namespace {

String exit_code_label(uint32 code) {
    switch (code) {
    case 0: return U"0 (" + tr(Str::ExitClean) + U")";
    case 1: return U"1 (" + tr(Str::ExitFatal) + U")";
    case 2: return U"2 (" + tr(Str::ExitArgs) + U")";
    case 3: return U"3 (" + tr(Str::ExitHostLost) + U")";
    case 0xC0000135u: return U"0xC0000135 (" + tr(Str::ExitDllMissing) + U")";
    case 0xC0000005u: return U"0xC0000005 (" + tr(Str::ExitAccessViolation) + U")";
    default: return U"0x{:08X}"_fmt(code);
    }
}

} // namespace

// The Details box: the session reports codes and raw technical text; the words come from the table.
String HostApp::outcome_details(const app::SessionOutcome& o) const {
    using P = app::SessionProblem;
    const String tech = u8(o.technical);
    Array<String> lines;
    switch (o.problem) {
    case P::None: break;
    case P::NoConnectionObjects: lines << fill(tr(Str::ProbNoConnectionObjects), tech); break;
    case P::RomMissing: lines << fill(tr(Str::ProbRomMissing), tech); break;
    case P::SaveInUse: lines << fill(tr(Str::ProbSaveInUse), tech); break;
    case P::SavePrepareFailed: lines << fill(tr(Str::ProbSavePrepare), tech); break;
    case P::SaveNotRecorded: lines << fill(tr(Str::ProbSaveNotRecorded), tech); break;
    case P::SaveWaiting: lines << fill(tr(Str::ProbSaveWaiting), tech); break;
    case P::SpawnFailed: lines << fill(tr(Str::ProbSpawn), tech); break;
    case P::NoConnect: lines << fill(tr(Str::ProbNoConnect), tech); break;
    case P::Exited: lines << tr(Str::ProbExited); break;
    case P::NoHeartbeat: lines << tr(Str::ProbNoHeartbeat); break;
    case P::NoPicture: lines << tr(Str::ProbNoPicture); break;
    case P::ExitFailed: lines << tr(Str::ProbExitFailed); break;
    }
    if (o.has_exit_code) lines << fill(tr(Str::DetExitCode), exit_code_label(o.exit_code));
    if (!o.commit_error.empty()) lines << fill(tr(Str::DetCommit), u8(o.commit_error));
    if (!o.backup_error.empty()) lines << fill(tr(Str::DetBackup), u8(o.backup_error));
    if (o.store_waiting) lines << tr(Str::DetStoreWaiting);
    for (const std::string& id : o.not_restored)
        lines << tr(Str::DetNotRestored).replaced(U"{0}", u8(id)).replaced(U"{1}", u8(path_utf8(m_library->backups_dir(id))));
    if (o.set_aside.size() == 1) lines << fill(tr(Str::DetSetAside), u8(path_utf8(o.set_aside[0].file)));
    else
        for (const auto& s : o.set_aside)
            lines << tr(Str::DetSetAsideSave).replaced(U"{0}", u8(s.save_id)).replaced(U"{1}", u8(path_utf8(s.file)));
    if (!o.quarantine_error.empty()) lines << fill(tr(Str::DetSetAsideFailed), u8(o.quarantine_error));
    if (!o.game_log.empty()) lines << fill(tr(Str::DetGameLog), u8(path_utf8(o.game_log)));
    return lines.join(U"\n", U"", U"");
}

String HostApp::save_names(const std::vector<std::string>& save_ids) const {
    Array<String> names;
    for (const std::string& id : save_ids) {
        const auto rec = m_library->record(id);
        const int game = rec ? game_index(rec->game_id) : -1;
        if (rec && app::has_own_save(rec->game_id) && game >= 0) names << u8(app::cart_label(m_games[game].game.title).name);
        else names << save_name(summary(id));
    }
    String out;
    for (size_t i = 0; i < names.size(); i++)
        out = i == 0 ? names[0] : tr(i + 1 == names.size() ? Str::ListTwo : Str::ListMore).replaced(U"{0}", out).replaced(U"{1}", names[i]);
    return out;
}

void HostApp::open_error(const std::string& game_id, const app::SessionOutcome& o) {
    // The saves of a Transfer Pak session were kept together.
    std::vector<std::string> kept;
    for (const auto& s : o.set_aside) {
        const auto rec = m_library->record(s.save_id);
        if (!rec || !app::has_own_save(rec->game_id)) kept.push_back(s.save_id); // Stadium's own is not in the Saves tab
    }
    const bool together = o.paks > 0 && !kept.empty();
    // The game that ended, by its session id: still named after it left the shelf; a second copy as such.
    const std::string id = app::copies::game_of_session(game_id);
    String game = tr(Str::TheGame);
    for (const app::CatalogGame& c : m_catalog)
        if (c.id == id) game = u8(c.title);
    if (const int gi = game_index(id); gi >= 0) game = u8(m_games[gi].game.title);
    game = copy_name(game, app::copies::copy_of_session(game_id));
    switch (o.end) {
    case app::SessionEnd::BootFailed:
        m_err_title = fill(tr(Str::BootFailedTitle), game);
        m_err_body = o.rom_problem
                         ? tr(o.paks <= 0 ? Str::RomMissingBody : Str::PakRomBody)
                         : tr(Str::BootFailedBody);
        break;
    case app::SessionEnd::Crashed:
        m_err_title = fill(tr(Str::CrashedTitle), game);
        m_err_body = together ? fill(tr(Str::PakCrashedBody), save_names(kept)) : tr(Str::CrashedBody);
        break;
    default:
        m_err_title = fill(tr(Str::ForcedOffTitle), game);
        if (!together) m_err_body = tr(o.commit_error.empty() ? Str::ForcedOffBody : Str::CommitFailedBody);
        else if (o.commit_error.empty()) m_err_body = fill(tr(Str::PakForcedOffBody), save_names(kept));
        else if (o.not_restored.empty())
            m_err_body = tr(Str::PakCommitFailedBody).replaced(U"{0}", save_names({o.failed_save})).replaced(U"{1}", save_names(kept));
        else
            m_err_body = tr(Str::PakNotRestoredBody).replaced(U"{0}", save_names({o.failed_save}))
                             .replaced(U"{1}", save_names(o.not_restored)).replaced(U"{2}", save_names(kept));
        break;
    }
    m_err_long = together;
    m_err_details = outcome_details(o);
    m_err_expanded = false;
    m_modal = Modal::Error;
    m_modal_t = 0;
    m_modal_focus = 0;
    m_copied_t = -1;
    g_ui.play(Sfx::Prompt); // every dialog opens with the soft prompt tone
}

void HostApp::open_ra_page(const std::string& url, const char* why) {
    g_ui.play(Sfx::Tick);
    // Subsets chosen there change the set lists: the next panel or Trainer Card ask reads them again.
    if (const auto ra_id = app::cheevos::sets_changed_by(url)) {
        const int n = app::cheevos::forget_set_day(m_rp, *ra_id);
        for (const app::cheevos::GameProgress& g : m_rp)
            if (*ra_id == 0 || g.ra_id == *ra_id) m_rp_asked_at.erase(g.game);
        PV_LOG("set lists to read again at the next ask: %d (%s)", n, *ra_id == 0 ? "every game" : "that game");
    }
    if (m_opts.mute) { // a check never opens a browser
        PV_LOG("RetroAchievements page not opened (a muted run): %s, from %s", url.c_str(), why);
        return;
    }
    PV_LOG("RetroAchievements page opened in the browser: %s, from %s", url.c_str(), why);
    System::LaunchBrowser(u8(url));
}

void HostApp::open_notice(const String& kicker, const String& title, const String& body) {
    m_note_kicker = kicker;
    m_note_title = title;
    m_note_body = body;
    m_note_link.clear();
    m_modal = Modal::Notice;
    m_modal_t = 0;
    m_modal_focus = 0;
    g_ui.play(Sfx::Prompt);
}

// ---------------------------------------------------------------------------
// input
// ---------------------------------------------------------------------------

void HostApp::handle_global_keys() {
    // Alt+F4 over a game window closes the app as it does over the app's own window.
    if (host_close_key.exchange(false)) request_close();
    if (m_modal == Modal::ConfirmClose && !m_opts.answer_close.empty() && m_modal_t >= 1.0) {
        const std::string answer = m_opts.answer_close.front();
        m_opts.answer_close.pop_front();
        PV_LOG("--answer-close: %s", answer.c_str());
        if (answer == "esc") host_key_presses.fetch_or(1u << app::kHostKeyEsc); // as the hook hands Esc over
        else if (answer == "close") m_modal_focus = 1, m_close_enter = true;    // Right, then Enter
    }
    const unsigned game_keys = host_key_presses.exchange(0u);
    const bool editing = m_edit != Edit::None || m_capture_row >= 0 || m_modal == Modal::SignIn; // typing: no shortcuts
    // While a Settings capture or text edit is active, F1-F4 belong to it (the capture
    // answers with the reserved-key message).
    const Input fkeys[app::kMaxHandhelds] = {KeyF1, KeyF2, KeyF3, KeyF4};
    // Ctrl+Tab / Ctrl+Shift+Tab: the next or previous running game, as its F key does.
    // The shortcuts pressed over the app's own window, by the rule the hook uses for a game window.
    unsigned shortcuts = game_keys;
    {
        const app::KeyMods mods = key_mods();
        const std::pair<Input, int> keys[] = {{KeyTab, app::vk::Tab}, {KeyF11, app::vk::F11}, {KeyEnter, app::vk::Enter}, {KeyM, app::vk::M}, {KeyA, app::vk::A}, {KeyF, app::vk::F}};
        for (const auto& [k, code] : keys)
            if (k.down())
                if (const int b = app::host_shortcut(code, mods); b >= 0) shortcuts |= 1u << b;
    }
    int cycle_to = -1;
    {
        const int dir = (shortcuts & (1u << app::kHostKeyNextGame)) ? 1 : (shortcuts & (1u << app::kHostKeyPrevGame)) ? -1 : 0;
        if (dir && running() && m_modal == Modal::None && !editing) {
            cycle_to = next_open_game(dir);
            if (cycle_to >= 0) PV_LOG("Ctrl+%sTab: focus handheld %d", dir < 0 ? "Shift+" : "", cycle_to + 1);
        }
    }
    // F11 and Alt+Enter: borderless fullscreen on and off; Ctrl+M: the UI sounds.
    if (!editing && (shortcuts & (1u << app::kHostKeyFullscreen))) {
        // One game fullscreen: F11 goes back to the stage, and out of fullscreen.
        if (!m_solo_serial) {
            toggle_fullscreen();
        } else {
            leave_solo("F11");
            if (Window::GetState().fullscreen) toggle_fullscreen();
        }
    }
    if (!editing && (shortcuts & (1u << app::kHostKeyMute))) toggle_ui_sounds();
    // Ctrl+F: the focused game's fast-forward on or off (on the stage, nothing over it).
    if (!editing && (shortcuts & (1u << app::kHostKeyFastForward)) && running() && m_modal == Modal::None && m_tab == Tab::Library &&
        !m_dex_open && m_focus >= 0 && m_focus < (int)m_hh.size() && m_hh[m_focus]->live())
        toggle_fast(*m_hh[m_focus], "Ctrl+F");
    // Ctrl+A, and View on a controller that moves the host UI: the achievements panel opens or closes
    // (from one game's fullscreen view, back to the stage first).
    // Not while a Settings capture listens: the key (or button) is the binding being made.
    if ((app::badges::toggle_key(shortcuts, editing) || (pad_pressed(app::nav::Button::View) && !editing)) && m_modal == Modal::None) {
        close_dex();
        toggle_badge_case(pad_pressed(app::nav::Button::View) ? "View" : "Ctrl+A");
        m_keys_used_frame = Scene::FrameCount();
        return;
    }
    for (int key = 0; key < app::kMaxHandhelds; key++)
        if ((fkeys[key].down() || (game_keys & (1u << key)) || key == cycle_to) && running() && m_modal == Modal::None && !editing)
            pick_handheld(key);
    // Esc, and B on a controller that moves the host UI: cancel or close what is open. With
    // nothing open, Esc opens the tabs (the host menu); B only leaves them (Menu opens them).
    const bool esc = KeyEscape.down() || (game_keys & (1u << app::kHostKeyEsc));
    const bool pad_back = pad_pressed(app::nav::Button::Back);
    if (esc && m_drag_cart >= 0) { // a top-row cart being dragged flies back
        cancel_cart_drag();
        return;
    }
    if ((esc || pad_back) && (!editing || m_modal == Modal::ConfirmClose)) {
        if (m_modal == Modal::ConfirmClose) {
            m_modal = Modal::None;
            PV_LOG("close confirmation answered: Cancel");
        } else if (m_modal == Modal::TrainerCard) {
            // Esc clears the search's words first, then closes the card.
            if (esc && m_tc_section == app::card::Section::Search && !m_tc_query.isEmpty()) {
                m_tc_query.clear();
                m_keys_used_frame = Scene::FrameCount();
            } else {
                close_trainer_card(esc ? "Esc" : "B");
            }
        } else if (m_volume_serial) {
            close_volume();
        } else if (m_bc_open && m_modal == Modal::None && !m_dex_open && (m_bc_keys || bc_overlay())) {
            if (m_bc_sort_open) m_bc_sort_open = false;
            else if (app::panelkeys::State s = bc_keys_state(); app::panelkeys::esc(s)) {
                // Beside the games: Esc gives the keys back to the game; the panel stays.
                bc_keys_apply(s);
                bc_keys_to_game();
                g_ui.play(Sfx::Tick);
                PV_LOG("achievements panel: %s gives the keys back to the game", esc ? "Esc" : "B");
            } else close_badge_case(esc ? "Esc" : "B");
            m_keys_used_frame = Scene::FrameCount();
        } else if (m_modal == Modal::Error || m_modal == Modal::Notice || m_modal == Modal::Backups ||
            m_modal == Modal::ConfirmDelete || m_modal == Modal::ConfirmStadium || m_modal == Modal::NotRecognised ||
            m_modal == Modal::ConfirmRoms || m_modal == Modal::Relink || m_modal == Modal::SgbOffer ||
            m_modal == Modal::Gen3Link || m_modal == Modal::Gen3Unplug || m_modal == Modal::CatchWarn || m_modal == Modal::BoxWarn ||
            m_modal == Modal::CenterNote || m_modal == Modal::SecondCopy || m_modal == Modal::GbaRestart ||
            m_modal == Modal::EventGift || m_modal == Modal::GiftStop) { // Esc = Cancel
            if (m_modal == Modal::Relink) PV_LOG("restart dialog answered: Cancel (Esc)");
            if (m_modal == Modal::Gen3Link) PV_LOG("link dialog answered: Cancel (Esc)");
            if (m_modal == Modal::Gen3Unplug) PV_LOG("unplug dialog answered: Keep linked (Esc)");
            if (m_modal == Modal::CatchWarn) PV_LOG("catch warning answered: Cancel (Esc)");
            if (m_modal == Modal::BoxWarn) PV_LOG("Pokémon Box warning answered: Cancel (Esc)");
            if (m_modal == Modal::CenterNote) PV_LOG("Pokémon Center reminder answered: Cancel (Esc)");
            if (m_modal == Modal::SecondCopy) PV_LOG("second copy: Cancel (Esc)");
            if (m_modal == Modal::EventGift) PV_LOG("event gifts: Cancel (Esc)");
            if (m_modal == Modal::GiftStop) PV_LOG("event box: the trade goes on (Esc)");
            if (m_modal == Modal::GbaRestart) PV_LOG("Game Boy Advance restart dialog answered: Cancel (Esc)");
            clear_box_warning();
            clear_center_reminder();
            if (m_modal == Modal::SgbOffer) decline_sgb_offer(" (Esc)");
            m_modal = Modal::None;
        } else if (m_modal == Modal::TransferPak) {
            // Esc: back to the shelf. The controller's B is the picker's own (dialog_input), once.
            if (esc && m_pak_phase == PakPhase::Choose) leave_transfer_pak(false, false);
        } else if (m_modal == Modal::MidSave) {
            m_modal = Modal::None; // Esc = Keep waiting
        } else if (m_dex_open) {
            if (m_dexv.card) close_dex_card("Esc or B"); // the species card first, then the Pokédex
            else close_dex();
        } else if (m_menu_open) {
            close_handheld_menu();
        } else if (m_cable_menu != 0) {
            m_cable_menu = 0;
        } else if (m_cart_menu >= 0) {
            m_cart_menu = -1;
        } else if (m_solo_serial) {
            // One game fullscreen: Esc (from the game window too) or B goes back to the stage.
            leave_solo(esc ? "Esc" : "the controller's Back");
            g_ui.play(Sfx::Tick);
        } else if (m_zone == Zone::Row) {
            m_zone = Zone::Content;
            g_ui.play(Sfx::Tick);
        } else if (m_tab == Tab::Settings && m_zone == Zone::Content && m_set_nav.in_pane) {
            m_set_nav.in_pane = false; // back to the column of categories, on the one shown
            m_keys_used_frame = Scene::FrameCount();
            g_ui.play(Sfx::Tick);
        } else if (m_zone == Zone::Frame) {
            m_zone = Zone::Tabs; // back from the title strip's buttons to the tabs
            m_keys_used_frame = Scene::FrameCount();
            g_ui.play(Sfx::Tick);
        } else if (!esc && m_zone != Zone::Tabs) {
            // B with nothing to close: nothing.
        } else {
            // Esc opens the host menu: keyboard focus moves to the tabs.
            m_zone = m_zone == Zone::Tabs ? Zone::Content : Zone::Tabs;
            m_keys_used_frame = Scene::FrameCount();
            m_tab_focus = (int)m_tab;
            g_ui.play(Sfx::Tick);
        }
        return;
    }
    if (m_modal == Modal::None && !editing) {
        // Undo the last reversible change while its toast shows: Ctrl+Z, or Y on a controller.
        if ((KeyZ.down() && KeyControl.pressed() && !KeyAlt.pressed()) || pad_pressed(app::nav::Button::Undo)) undo_last();
    }
    if (m_modal != Modal::None || editing || m_volume_serial) return;
    // LB / RB: the tabs (in the Pokédex, its generations); Menu: the tabs, as Esc on a page.
    const int tab_step = pad_pressed(app::nav::Button::TabNext) - pad_pressed(app::nav::Button::TabPrev);
    if (m_dex_open) {
        if (tab_step && !m_dexv.card) {
            // Between the generations; with one, between the filters as before. Nothing at an end.
            const auto key = app::dex::generation_key(m_dexv.sections, m_dexv.lit, m_dex_data.filter(), tab_step);
            if (key.section >= 0) jump_dex_section(key.section, tab_step > 0 ? "RB" : "LB");
            else if (key.filter >= 0) set_dex_filter((app::dex::Filter)key.filter);
        }
        if (pad_pressed(app::nav::Button::Menu)) close_dex();
        handle_dex_keys();
        return;
    }
    // LB / RB on the cartridge row (the top row, or the library page's shelf tabs and boards): the shelves.
    const bool on_shelves = !m_shelf_tabs.empty() && m_cart_menu < 0 && !m_menu_open && m_cable_menu == 0 &&
                            ((m_zone == Zone::Row && running()) ||
                             (m_zone == Zone::Content && m_tab == Tab::Library && !running() && m_detail_focus < 0 &&
                              page_has_keys()));
    if (tab_step && on_shelves) {
        step_shelf(tab_step, tab_step > 0 ? "RB" : "LB");
        m_keys_used_frame = Scene::FrameCount();
        return;
    }
    // On Settings: its categories (the ends stay); the keys stay in the column or the settings.
    if (tab_step && m_tab == Tab::Settings && m_zone == Zone::Content && m_cart_menu < 0 && !m_menu_open && m_cable_menu == 0) {
        const app::settings::Step st = app::settings::key(m_set_nav, tab_step > 0 ? app::settings::Key::Next : app::settings::Key::Prev);
        if (st.category_changed) {
            const bool in_pane = m_set_nav.in_pane;
            set_settings_category(st.focus.category, tab_step > 0 ? "RB" : "LB");
            m_set_nav.in_pane = in_pane;
            g_ui.play(Sfx::Tick);
        }
        m_keys_used_frame = Scene::FrameCount();
        return;
    }
    // On Saves with games of two consoles or more: its chips, as the library's shelves.
    if (tab_step && m_tab == Tab::Saves && m_zone == Zone::Content && m_sv_chips.size() > 1 && m_cart_menu < 0 && !m_menu_open &&
        m_cable_menu == 0) {
        set_saves_chip(app::savespage::step_chip(m_sv_chip, m_sv_chips, tab_step), tab_step > 0 ? "RB" : "LB");
        m_keys_used_frame = Scene::FrameCount();
        return;
    }
    if (tab_step && m_cart_menu < 0 && !m_menu_open && m_cable_menu == 0) {
        const int to = std::clamp((int)m_tab + tab_step, 0, 2);
        if (to != (int)m_tab) {
            switch_tab((Tab)to);
            m_tab_focus = to;
        }
        m_keys_used_frame = Scene::FrameCount();
        return;
    }
    if (pad_pressed(app::nav::Button::Menu) && m_solo_serial) {
        leave_solo("the controller's Menu"); // the tabs are not drawn over one game fullscreen
        m_keys_used_frame = Scene::FrameCount();
        g_ui.play(Sfx::Tick);
        return;
    }
    if (pad_pressed(app::nav::Button::Menu)) {
        m_cart_menu = -1;
        m_cable_menu = 0;
        close_handheld_menu();
        m_zone = m_zone == Zone::Tabs ? Zone::Content : Zone::Tabs;
        m_tab_focus = (int)m_tab;
        m_keys_used_frame = Scene::FrameCount();
        g_ui.play(Sfx::Tick);
        return;
    }
    if (m_zone == Zone::Frame) {
        handle_frame_keys();
    } else if (m_zone == Zone::Tabs) {
        if (nav_left() || nav_right() || nav_enter() || key_space() || nav_down() || nav_up())
            m_keys_used_frame = Scene::FrameCount(); // the page below must not act on the same press
        if (nav_up() && frame_shown() && !frame_blocked()) {
            // The title strip's buttons sit above the tabs.
            m_zone = Zone::Frame;
            m_frame_focus = 0;
            g_ui.play(Sfx::Tick);
            return;
        }
        if (nav_left() && m_tab_focus == 0 && running() && !m_games.empty()) {
            // The top-row cartridges sit left of the tabs (the shelf switcher left of them).
            m_zone = Zone::Row;
            m_row_focus = m_on_shelf.empty() ? -1 : m_on_shelf.back();
            g_ui.play(Sfx::Tick);
            return;
        }
        const bool mark = sign_in_mark() != app::cheevos::SignInMark::None;
        const bool gba = m_tab == Tab::Library && gba_restart_button_shown();
        if (nav_left()) m_tab_focus = app::nav::tab_stop(m_tab_focus, -1, mark, m_dex_parts.tab_stop, gba);
        if (nav_right()) m_tab_focus = app::nav::tab_stop(m_tab_focus, 1, mark, m_dex_parts.tab_stop, gba);
        if (nav_enter() || key_space()) {
            if (m_tab_focus == app::nav::kTabStopGba) press_gba_restart_button(pad_pressed(app::nav::Button::Confirm) ? "controller" : "keys");
            else if (m_tab_focus == 3) open_dex();
            else if (m_tab_focus == app::nav::kTabStopMark) open_sign_in_mark();
            else if (m_tab_focus == app::nav::kTabStopProfile) open_trainer_card("the profile badge (keys)", m_profile_rect);
            else switch_tab((Tab)m_tab_focus);
        }
        if (nav_down()) m_zone = Zone::Content;
    } else if (m_zone == Zone::Row && m_cart_menu < 0) {
        if (!running() || m_games.empty()) {
            m_zone = Zone::Content;
            return;
        }
        if (nav_left() || nav_right() || nav_enter() || key_space() || nav_down() || nav_up())
            m_keys_used_frame = Scene::FrameCount();
        if (nav_up() && frame_shown() && !frame_blocked()) { // above the top-row carts too
            m_zone = Zone::Frame;
            m_frame_focus = 0;
            g_ui.play(Sfx::Tick);
            return;
        }
        // The keys go along the shown carts; the shelf switcher (-1) stands left of them.
        const bool switcher = !m_shelf_tabs.empty();
        if (m_row_focus >= 0 && shelf_pos(m_row_focus) < 0) m_row_focus = m_on_shelf.empty() ? -1 : m_on_shelf.front();
        if (m_row_focus < 0 && !switcher) m_row_focus = m_on_shelf.empty() ? 0 : m_on_shelf.front();
        const int at = m_row_focus < 0 ? -1 : shelf_pos(m_row_focus);
        if (nav_left() && (at > 0 || (at == 0 && switcher))) {
            m_row_focus = at > 0 ? m_on_shelf[at - 1] : -1;
            g_ui.play(Sfx::Tick);
        }
        if (nav_right()) {
            if (at + 1 < (int)m_on_shelf.size()) {
                m_row_focus = m_on_shelf[at + 1];
            } else {
                m_zone = Zone::Tabs;
                m_tab_focus = 0;
            }
            g_ui.play(Sfx::Tick);
        }
        if (nav_enter() || key_space()) {
            if (m_row_focus < 0) step_shelf(+1, "Enter on the shelf switcher");
            else open_cart_menu(m_row_focus);
        }
        if (nav_down()) m_zone = Zone::Content;
    }
}

std::vector<DetectedController> HostApp::detect_controllers() const {
    std::vector<DetectedController> out;
    for (size_t i = 0; i < 4; i++) {
        if (XInput(i).isConnected() || (i == 0 && m_test_pad_until > 0))
            out.push_back({app::ControllerKind::XInput, (int)i, fill(tr(Str::ControllerXInput), Format(i + 1))});
    }
    const std::set<uint32_t> xinput = platform::xinput_devices();
    for (size_t i = 0; i < 8; i++) {
        const auto& gp = Gamepad(i);
        if (!gp.isConnected()) continue;
        const auto& info = gp.getInfo();
        // These are already listed through XInput: a second entry would be a second player in Stadium.
        if (info.vendorID == 0x045E || xinput.contains(info.vendorID << 16 | info.productID)) continue;
        out.push_back({app::ControllerKind::Generic, (int)i, info.name.isEmpty() ? fill(tr(Str::ControllerGeneric), Format(i + 1)) : info.name});
    }
    return out;
}

namespace {

void xinput_held(size_t index, std::vector<int>& held, double& ax, double& ay) {
    if (index == 0) held = platform::PadFeeder::test_held(); // checks only
    const auto& x = XInput(index);
    if (!x.isConnected()) return;
    const std::pair<int, Input> map[] = {
        {app::xi::DpadUp, x.buttonUp},       {app::xi::DpadDown, x.buttonDown}, {app::xi::DpadLeft, x.buttonLeft},
        {app::xi::DpadRight, x.buttonRight}, {app::xi::Start, x.buttonStart},  {app::xi::Back, x.buttonBack},
        {app::xi::LThumb, x.buttonLThumb},   {app::xi::RThumb, x.buttonRThumb}, {app::xi::LShoulder, x.buttonLB},
        {app::xi::RShoulder, x.buttonRB},    {app::xi::A, x.buttonA},          {app::xi::B, x.buttonB},
        {app::xi::X, x.buttonX},             {app::xi::Y, x.buttonY},
    };
    for (const auto& [code, in] : map)
        if (in.pressed()) held.push_back(code);
    ax = x.leftThumbX;
    ay = -x.leftThumbY; // XInput: up is positive
}

void generic_held(size_t index, std::vector<int>& held, double& ax, double& ay, uint32& hat) {
    const auto& gp = Gamepad(index);
    if (!gp.isConnected()) return;
    for (size_t b = 0; b < gp.buttons.size(); b++)
        if (gp.buttons[b].pressed()) held.push_back((int)b);
    if (gp.axes.size() >= 2) {
        ax = gp.axes[0];
        ay = gp.axes[1];
    }
    if (gp.povUp.pressed()) hat |= app::gb_button_bit(app::GbButton::Up);
    if (gp.povDown.pressed()) hat |= app::gb_button_bit(app::GbButton::Down);
    if (gp.povLeft.pressed()) hat |= app::gb_button_bit(app::GbButton::Left);
    if (gp.povRight.pressed()) hat |= app::gb_button_bit(app::GbButton::Right);
}

} // namespace

// Whose names the on-screen controls show: a key pressed (over the app or a game in front) shows
// the keys, a controller's button, stick or trigger the controller's buttons, as the hint bar
// follows the device used last. Only read while the app or one of its games is in front.
void HostApp::update_controls_device() {
    const HWND foreground = GetForegroundWindow();
    const HWND owner = static_cast<HWND>(s3d::Platform::Windows::Window::GetHWND());
    const bool ours = foreground && (foreground == owner || is_game_window(foreground));
    bool key = false;
    std::vector<std::pair<int, bool>> pads;
    if (ours) {
        for (int vk = 0x08; vk <= 0xFE && !key; vk++) // not the keys the controller presses in a game
            key = (GetAsyncKeyState(vk) & 0x8000) != 0 && !(m_feeder && m_feeder->sent(vk));
        for (const auto& c : m_controllers) {
            const app::ControllerState st = controller_state(c.kind, c.index);
            const app::PadReading r{!st.held.empty(), st.hat != 0, st.left_x, st.left_y, st.right_x, st.right_y, st.left_trigger, st.right_trigger};
            const double dead = c.kind == app::ControllerKind::XInput ? app::kXInputDeadZone : app::kGenericDeadZone;
            pads.push_back({app::pad_key(c.kind, c.index), app::pad_reading_active(r, dead)});
        }
    }
    const bool was = m_controls_pad;
    if (key && !m_controls_key_held) m_controls_pad = false;
    // A controller's press counts from rest only: one held when it is first seen (a resting stick
    // off centre, a stuck button) never switches the caps.
    if (app::pad_pressed_now(m_controls_pads, pads)) m_controls_pad = true;
    m_controls_key_held = key;
    if (was != m_controls_pad && m_opts.data_dir && !m_hh.empty())
        PV_LOG("on-screen controls: the %s", m_controls_pad ? "controller's buttons" : "keys");
}

// Settings' "Light buttons when pressed" (apart from "Show controls on screen"): the game that has
// the keys lights the drawn buttons its held keys work (a GameCube game: its TV controller's, or its
// Game Boy Advance's while that window has the keys), and a game lights the buttons its controller
// holds (an XInput controller, the one that plays it). Every other light goes out. Only read while
// the app or one of its games is in front.
void HostApp::update_control_lights(double dt) {
    const HWND foreground = GetForegroundWindow();
    const HWND owner = static_cast<HWND>(s3d::Platform::Windows::Window::GetHWND());
    const bool ours = foreground && (foreground == owner || is_game_window(foreground));
    const bool lights = m_cfg.light_buttons;
    const bool keys = lights && ours && game_has_keyboard();
    // A key pressed over the app's window (Enter that answered a dialog) keeps its light off for that
    // whole press, even once a game window is in front; it lights from its next press.
    app::HostHeldKeys from_host;
    for (size_t i = 0; i < host_held_seen.size(); i++) from_host.bits[i] = host_held_seen[i].load();
    auto held = [&from_host](int vk) { return app::game_sees_key(vk, (GetAsyncKeyState(vk) & 0x8000) != 0, from_host); };
    if (m_light_test > 0) m_light_test = std::max(0.0, m_light_test - dt);
    // What each XInput controller holds, and the game it plays.
    std::vector<std::pair<int, app::PadHeld>> pads; // (handheld index, held)
    if (lights && ours && m_tab == Tab::Library && !m_dex_open && m_modal == Modal::None && !m_menu_open) {
        const app::InputRouting r = routing();
        const app::PortPads ports = stadium_ports();
        for (const auto& c : m_controllers) {
            if (c.kind != app::ControllerKind::XInput) continue;
            const int key = app::pad_key(c.kind, c.index);
            const bool in_port = std::find(ports.begin(), ports.end(), key) != ports.end();
            const int target = !stadium() ? app::pad_target(r, key) : in_port && stadium()->live() ? 0 : -1;
            if (target < 0 || (fed(*m_hh[target]) && !game_has_pad()) || gba_has_pad(*m_hh[target])) continue;
            const app::ControllerState st = controller_state(c.kind, c.index);
            app::PadHeld p;
            auto is = [&](int code) { return std::find(st.held.begin(), st.held.end(), code) != st.held.end(); };
            const std::pair<int, app::PadPart> parts[] = {{app::xi::A, app::PadPart::A},       {app::xi::B, app::PadPart::B},
                                                          {app::xi::X, app::PadPart::X},       {app::xi::Y, app::PadPart::Y},
                                                          {app::xi::LShoulder, app::PadPart::LB}, {app::xi::RShoulder, app::PadPart::RB},
                                                          {app::xi::Start, app::PadPart::Menu}, {app::xi::Back, app::PadPart::View}};
            for (const auto& [code, part] : parts)
                if (is(code)) p.parts.push_back(part);
            if (st.left_trigger > 0.5) p.parts.push_back(app::PadPart::LT);
            if (st.right_trigger > 0.5) p.parts.push_back(app::PadPart::RT);
            if (std::abs(st.left_x) > app::kXInputDeadZone || std::abs(st.left_y) > app::kXInputDeadZone) p.parts.push_back(app::PadPart::LStick);
            p.up = is(app::xi::DpadUp), p.down = is(app::xi::DpadDown), p.left = is(app::xi::DpadLeft), p.right = is(app::xi::DpadRight);
            p.c_up = st.right_y < -app::kXInputDeadZone, p.c_down = st.right_y > app::kXInputDeadZone;
            p.c_left = st.right_x < -app::kXInputDeadZone, p.c_right = st.right_x > app::kXInputDeadZone;
            pads.push_back({target, p});
        }
    }
    std::string lit_now;
    for (int i = 0; i < (int)m_hh.size(); i++) {
        Handheld& h = *m_hh[i];
        const bool target = keys && i == m_focus && h.session && h.game >= 0;
        std::vector<app::Control> down, gba_down;
        if (target) {
            const auto& g = m_games[h.game].game;
            const bool tv = is_n64(h.game) || g.gamecube();
            const app::ControlSet set = g.gamecube() ? app::ControlSet::GameCube : tv ? app::ControlSet::N64 : app::handheld_controls(shape_of(h));
            const bool gba_front = g.gamecube() && h.keys_on_gba;
            if (!gba_front) down = app::controls_held(controls_of(h, set), held);
            else if (!h.session->paks().empty()) gba_down = app::controls_held(controls_of(h, app::ControlSet::GameCubeGba), held);
        }
        for (const auto& [plays, p] : pads) {
            if (plays != i || !h.session || h.game < 0) continue;
            const auto& g = m_games[h.game].game;
            const app::ControlSet set =
                g.gamecube() ? app::ControlSet::GameCube : is_n64(h.game) ? app::ControlSet::N64 : app::handheld_controls(shape_of(h));
            for (app::Control c : app::controls_held_pad(controls_of(h, set), p)) down.push_back(c);
        }
        if (lights && i == m_focus && m_light_test > 0) down.push_back(app::Control::A); // --then-open controls-light
        for (size_t c = 0; c < h.lit.size(); c++) {
            const bool on = std::find(down.begin(), down.end(), (app::Control)c) != down.end();
            const bool gba_on = std::find(gba_down.begin(), gba_down.end(), (app::Control)c) != gba_down.end();
            h.lit[c] = app::press_glow(h.lit[c], on, dt, g_ui.animations);
            h.gba_lit[c] = app::press_glow(h.gba_lit[c], gba_on, dt, g_ui.animations);
        }
        if (m_opts.data_dir && h.session) {
            for (app::Control c : down) lit_now += h.session->instance_id() + " " + app::control_name(c) + "; ";
            for (app::Control c : gba_down) lit_now += h.session->instance_id() + " Game Boy Advance " + app::control_name(c) + "; ";
        }
    }
    if (m_opts.data_dir && lit_now != m_lit_logged) {
        m_lit_logged = lit_now;
        if (!lit_now.empty()) PV_LOG("controls lit: %s", lit_now.c_str());
    }
}

app::ControllerState HostApp::controller_state(app::ControllerKind kind, int index) const {
    app::ControllerState s;
    if (kind == app::ControllerKind::XInput) {
        xinput_held((size_t)index, s.held, s.left_x, s.left_y);
        if (const auto& x = XInput(index); x.isConnected()) {
            s.right_x = x.rightThumbX;
            s.right_y = -x.rightThumbY;
            s.left_trigger = x.leftTrigger;
            s.right_trigger = x.rightTrigger;
        }
    } else {
        generic_held((size_t)index, s.held, s.left_x, s.left_y, s.hat);
    }
    return s;
}

bool HostApp::controller_button(app::ControllerKind kind, int index, int code) const {
    if (code < 0) return false;
    std::vector<int> held;
    double ax = 0, ay = 0;
    uint32 hat = 0;
    if (kind == app::ControllerKind::XInput) xinput_held((size_t)index, held, ax, ay);
    else generic_held((size_t)index, held, ax, ay, hat);
    return std::find(held.begin(), held.end(), code) != held.end();
}

app::InputRouting HostApp::routing() const {
    app::InputRouting r;
    // Neither the keyboard nor a controller drives a game while the window is in the background.
    r.window_active = Window::GetState().focused;
    // A menu opened with a controller takes the keyboard and that controller only.
    const app::KeyScene keys = key_scene();
    r.keyboard_to_focus = app::keyboard_to_focus(keys);
    // The same rule decides which controllers move the host UI (pad_gate): never both. An open
    // dialog takes every controller there and none plays here.
    r.pads_to_games = app::pads_to_games(keys);
    r.focus = m_focus;
    // Settings' controller while it is connected, else any.
    for (const auto& c : m_controllers)
        if (c.kind == m_cfg.controller.kind && c.index == m_cfg.controller.index) r.settings_pad = app::pad_key(c.kind, c.index);
    r.menu_pad = m_menu_open ? m_menu_pad : -1;
    for (const auto& h : m_hh) r.live.push_back(h->live());
    return r;
}

// The right stick, pressed in, opens the focused game's menu; with two games or more a short press
// goes to the next game and a held one opens the menu (StickPress). The controller then drives the
// menu instead of the game.
void HostApp::handle_pad_menu() {
    m_menu_nav = 0;
    m_menu_confirm = false;
    if (m_hh.empty()) {
        m_pad_stick.clear();
        m_pad_press.clear();
        return;
    }
    const app::InputRouting r = routing();
    // A game's own window in front counts as the app: that is where the player plays.
    const bool ours_in_front = r.window_active || front_now() == app::frame::Front::Game;
    const int games = places_to_play();
    for (const auto& c : m_controllers) {
        const int key = app::pad_key(c.kind, c.index);
        // Followed in the background too: a press made in another program opens nothing here.
        const bool down = controller_button(c.kind, c.index, app::menu_button(m_cfg.bindings, c.kind));
        const bool pressed = ours_in_front && down && !m_pad_stick[key];
        m_pad_stick[key] = down;
        const bool over = m_tab != Tab::Library || m_dex_open || m_modal != Modal::None || !r.pads_to_games;
        app::feed::StickPress& press = m_pad_press[key];
        const auto act = press.step(down, ours_in_front && !over && !m_menu_open, games, Scene::Time());
        if (!ours_in_front) continue;
        if (m_menu_open && m_menu_pad == key) {
            const uint32 held = menu_buttons(c.kind, c.index);
            const uint32 now = held & ~m_menu_pad_held;
            m_menu_pad_held = held;
            if (m_modal != Modal::None) continue; // a dialog covers the menu
            if (pressed || (now & app::gb_button_bit(app::GbButton::B))) {
                close_handheld_menu();
                g_ui.play(Sfx::Tick);
                continue;
            }
            if (now & app::gb_button_bit(app::GbButton::Up)) m_menu_nav = -1;
            if (now & app::gb_button_bit(app::GbButton::Down)) m_menu_nav = 1;
            m_menu_confirm = (now & app::gb_button_bit(app::GbButton::A)) != 0;
            if (m_menu_nav != 0 || m_menu_confirm) g_ui.focus_visible = true; // pad steps show the ring as keys do
            continue;
        }
        if (act == app::feed::StickPress::Act::None || over) continue;
        if (act == app::feed::StickPress::Act::NextGame) {
            if (Handheld* tv = stadium()) { // it runs alone: the TV, or its Game Boy Advance
                const app::PortPads ports = stadium_ports();
                if (std::find(ports.begin(), ports.end(), key) != ports.end()) switch_tv_gba(*tv);
            } else if (const int to = next_open_game(1); to >= 0 && app::pad_target(r, key) >= 0) {
                PV_LOG("R3: focus handheld %d", to + 1);
                pick_handheld(to);
            }
            continue;
        }
        // In Stadium the controller in port 1 (the one the game runtime reads) opens the menu.
        const app::PortPads ports = stadium_ports();
        const bool in_port = std::find(ports.begin(), ports.end(), key) != ports.end();
        const int target = !stadium() ? app::pad_target(r, key) : in_port && stadium()->live() ? 0 : -1;
        if (target < 0) continue;
        if (m_solo_serial && target != solo_index()) continue; // one game shown alone: only its menu
        Handheld& h = *m_hh[target];
        if (h.session && h.session->turn_off_requested()) continue; // it is saving
        m_zone = Zone::Content;
        m_cart_menu = -1;
        m_cable_menu = 0;
        open_handheld_menu(h, key);
        m_menu_pad_held = menu_buttons(c.kind, c.index);
        g_ui.play(Sfx::Tick);
    }
}

// ---------------------------------------------------------------------------
// top bar and top row
// ---------------------------------------------------------------------------

void HostApp::draw_tabs(const Vec2& lc, bool in_pill) {
    const Theme& t = T();
    const Str names[3] = {Str::TabLibrary, Str::TabSaves, Str::TabSettings};
    double x = lc.x;
    const double padx = in_pill ? 22 : 26, h = px(20 * 1.35 + (in_pill ? 16 : 20));
    for (int i = 0; i < 3; i++) {
        const String& label = tr(names[i]);
        const double w = pill_width(label, 20, padx);
        const RectF r{x, lc.y - h / 2, w, h};
        const bool on = (int)m_tab == i;
        s3d::RoundRect rr = r.rounded(h / 2);
        const Feel f = feel(r);
        const Transformer2D squeeze{press_squeeze(f, r.center())};
        if (on) {
            rr.draw(t.accent); // the one selected look: the accent, as the chips and choices
        } else if (f.hover > 0) {
            rr.draw(ColorF{1, 0.06 * f.hover});
        }
        draw_pressed(rr, f);
        text_center(label, 20, r.center(), on ? t.accent_ink : t.band_muted);
        if (m_zone == Zone::Tabs && m_tab_focus == i && page_has_keys()) focus_ring(rr, on ? t.accent : t.band);
        if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
        if (f.fired) {
            switch_tab((Tab)i);
            if (running() && (Tab)i == Tab::Library) m_zone = Zone::Content;
        }
        x += w + px(8);
    }
}

// Below 1600 px of page width the profile shows its avatar alone (its name in a tooltip): the
// top bar keeps its room for the tabs, the marks and the top row's carts.
bool HostApp::profile_name_shown() const { return page_w() >= 1600; }

double HostApp::profile_width() const {
    return profile_name_shown() ? px(6 + 40 + 12 + 20) + text_width(u8(m_cfg.profile_name), 20) : px(52);
}

RectF HostApp::draw_profile(const Vec2& rc) {
    const Theme& t = T();
    const String name = u8(m_cfg.profile_name);
    const double h = px(52);
    const double w = profile_width();
    const RectF r{rc.x - w, rc.y - h / 2, w, h};
    m_profile_rect = r;
    // A button: "Your Trainer Card" (every game's achievements).
    note_clickable(r);
    const Feel f = feel(tipkey::kProfile, r.mouseOver() && !g_ui.mouse_consumed);
    r.rounded(h / 2).draw(ColorF{1, 0.08});
    draw_feel(r.rounded(h / 2), f, true);
    const Vec2 ac = profile_name_shown() ? Vec2{r.x + px(6 + 20), rc.y} : r.center();
    Circle{ac, px(20)}.draw(t.accent);
    text_center(name.isEmpty() ? U"?" : name.substr(0, 1).uppercased(), 20, ac, t.accent_ink);
    if (profile_name_shown()) text_left_center(name, 20, Vec2{ac.x + px(20 + 12), rc.y}, t.band_ink);
    const bool focused = m_zone == Zone::Tabs && m_tab_focus == app::nav::kTabStopProfile && page_has_keys();
    if (focused) focus_ring(r.rounded(h / 2));
    if (f.over || focused) {
        if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
        const String tip = profile_name_shown() || name.isEmpty() ? tr(Str::TcProfileTip) : name + U" · " + tr(Str::TcProfileTip);
        tooltip_offer(tipkey::kProfile, r, tip, focused && !f.over);
    }
    if (f.fired) open_trainer_card("the profile badge", r);
    return r;
}

void HostApp::draw_top_bar() {
    const Theme& t = T();
    const RectF bar{0, 0, (double)page_w(), px(72)};
    bar.draw(t.band);
    draw_texture_pattern(bar, t.band_texture);
    double x = px(24);
    brand_mark(Vec2{x + px(15), bar.center().y}, px(15), t.accent);
    const RectF brand = text_left_center(tr(Str::AppName), 24, Vec2{x + px(30 + 12), bar.center().y}, t.band_ink);
    x = brand.x + brand.w + px(24 + 8);
    draw_tabs(Vec2{x, bar.center().y}, false);
    const RectF profile = draw_profile(Vec2{bar.w - px(24), bar.center().y});
    const RectF mute = draw_quick_mute(profile.x - px(12), bar.center().y);
    // Wide pages have room for the mark's word (the profile keeps its name there too).
    const double mark = draw_sign_in_mark(mute.x - px(10), bar.center().y, page_w() >= 1600);
    draw_runtime_top_pill(mark < mute.x - px(10) ? mark - px(16) : mute.x - px(16));
}

void HostApp::draw_top_row(double reveal) {
    const Theme& t = T();
    const double h = px(124);
    const double y0 = -h * (1.0 - reveal);
    const RectF row{0, y0, (double)page_w(), h};
    m_row_band = row;
    const s3d::RoundRect shape{row.x, row.y - px(28), row.w, row.h + px(28), px(28)};
    shape.drawShadow(Vec2{0, px(6)}, px(18), 0, t.shadow);
    // Opaque base under the translucent surface so the stage never shows through text.
    shape.draw(t.bg);
    shape.draw(with_alpha(t.surface, 0.72));
    // Left of the carts: the shelf switcher with carts of two consoles or more, else the row's name.
    if (!m_shelf_tabs.empty()) draw_row_shelves(RectF{px(24), y0, px(210 - 14 - 24 - 8), h}, reveal >= 1);
    else text_left_center(tr(Str::RowCartridges), 20, Vec2{px(40), y0 + px(44 + 13)}, t.ink_muted);

    // Running band pill: tabs + profile, on the right.
    const double pill_h = px(72);
    double tabs_w = 0;
    for (Str s : {Str::TabLibrary, Str::TabSaves, Str::TabSettings}) tabs_w += pill_width(tr(s), 20, 22) + px(8);
    const double prof_w = profile_width();
    // The RetroAchievements mark beside the sound button while an account is signed in.
    const double mark_w = sign_in_mark() != app::cheevos::SignInMark::None ? px(44 + 10) : 0.0;
    const double pill_w = px(8) + tabs_w + px(10) + px(44 + 10) + mark_w + prof_w + px(10);
    const RectF pill{row.w - px(24) - pill_w, y0 + px(26), pill_w, pill_h};

    // The carts of the shown shelf between the label and the pill: the shared scroller when they do not fit.
    const int n = (int)m_games.size();
    const std::vector<int>& shown = m_on_shelf;
    constexpr double kLead = 14, kGap = 22;
    auto cart_w = [&](int i) { return cart_ref_w(cart_art(m_games[i].game), true); };
    // A wider gap where the next console's games start (All).
    auto gap_before = [&](size_t k) {
        return k > 0 && app::shelf_of(m_games[shown[k]].game) != app::shelf_of(m_games[shown[k - 1]].game) ? kGap * 2 : kGap;
    };
    const RectF view{px(210 - kLead), y0, std::max(0.0, pill.x - px(16) - px(210 - kLead)), h};
    double row_w = 0;
    for (size_t k = 0; k < shown.size(); k++) row_w += (k ? gap_before(k) : 0) + cart_w(shown[k]);
    const double view_w = view.w / px(1);
    m_row_sc.update(view, std::max(0.0, kLead + row_w + kLead - view_w), Axis::X, 92 + kGap, reveal >= 1);
    if (m_zone == Zone::Row && m_row_focus != m_row_seen && m_row_focus >= 0 && m_row_focus < n && shelf_pos(m_row_focus) >= 0) {
        double at = kLead;
        for (int k = 0; k < shelf_pos(m_row_focus); k++) at += cart_w(shown[k]) + gap_before((size_t)k + 1);
        m_row_sc.s.bring_into_view(at, at + cart_w(m_row_focus), view_w, kLead, g_ui.animations);
    }
    m_row_seen = m_zone == Zone::Row ? m_row_focus : -1;
    const Rect old_clip = Graphics2D::GetScissorRect();
    {
        const ScopedRenderStates2D clip_state{RasterizerState::SolidCullNoneScissor};
        Graphics2D::SetScissorRect(RectF{view.x, 0, view.w, y0 + h + px(28)}.asRect());
        double x = px(210) - px(m_row_sc.offset());
        m_row_carts.assign(m_games.size(), RectF{0, 0, 0, 0});
        if (m_row_lift.size() != m_games.size()) m_row_lift.assign(m_games.size(), motion::Spring{});
        for (size_t k = 0; k < shown.size(); k++) {
            const size_t i = (size_t)shown[k];
            const auto& g = m_games[i];
            if (k > 0) x += px(gap_before(k));
            // Every cart stands on the same line: 108 px below the row's top.
            const CartArt art = cart_art(g.game);
            const RectF base{x, y0 + px(108 - cart_ref_h(art, true)), px(cart_ref_w(art, true)), px(cart_ref_h(art, true))};
            if (const double l = Max(base.x, view.x), r = Min(base.x + base.w, view.x + view.w); r > l)
                note_clickable(RectF{l, base.y, r - l, base.h}); // the part of it that the row shows
            const Feel f = feel(kRowCartKey + (uint64)i, base.mouseOver() && view.mouseOver());
            m_row_lift[i].step((f.over ? motion::kCartHoverLift : 0.0) - (f.held ? motion::kCartPressDip : 0.0), g_ui.dt,
                               g_ui.animations);
            const bool playing = handheld_of_game((int)i) >= 0;
            const int port = pak_port((int)i); // in Stadium's Transfer Pak
            // A playing cart sits lower, seated as in a console, with a lit power LED above it.
            const RectF cr = base.movedBy(0, -px(m_row_lift[i].x) + (playing ? px(kPlayingDrop) : 0.0));
            m_row_carts[i] = cr;
            {
                const ScopedColorMul2D dim{ColorF{1, playing ? 0.7 : port > 0 ? 0.42 : 1.0}};
                draw_cartridge(cr, art, true);
            }
            // A mastered game keeps a thin gold line under its cart (the row has no other marks).
            if (const app::marks::Mark& mk = shelf_mark((int)i); mk.level == app::cheevos::Ribbon::Mastered && !mk.gap && !mark_settling(g.game.id))
                RectF{cr.x + px(8), y0 + px(108 + 3), cr.w - px(16), std::max(2.0, px(2))}.rounded(1).draw(T().medal_gold);
            if (playing) {
                const Circle led{cr.center().x, cr.y - px(9), std::max(px(5), 3.5 * g_ui.display)};
                led.drawShadow(Vec2{0, 0}, led.r * 1.6, 0, t.power_led);
                led.draw(t.power_led);
                // Two copies of it run: the second's number on the cart's corner.
                if (const int copies = copies_running((int)i); copies > 1) draw_copy_mark(Vec2{cr.x + cr.w - px(4), cr.y + px(4)}, px(10), copies);
            } else if (port > 0) {
                text_center(fill(tr(Str::PakTag), Format(port)), 13, Vec2{cr.center().x, y0 + px(108 + 9)}, t.accent_text);
            }
            const bool kb = m_zone == Zone::Row && m_row_focus == (int)i && page_has_keys();
            // The tip says why it sits lower: under the mouse, or on the keys' focus.
            if (playing && ((base.mouseOver() && view.mouseOver()) || kb))
                tooltip_offer(kRowCartKey + (uint64)i, cr, tr(Str::RowPlayingTip), kb && !(base.mouseOver() && view.mouseOver()));
            if (m_cart_menu == (int)i) selection_ring(s3d::RoundRect{cr, px(6)});
            else if (kb) focus_ring(s3d::RoundRect{cr, px(6)});
            // A playing cart focuses its handheld; any other opens its menu, or is dragged down onto the stage.
            if (f.fired) open_cart_menu((int)i);
            if (!playing && port == 0 && reveal >= 1 && m_drag_cart < 0 && g_ui.press.owner() == kRowCartKey + (uint64)i &&
                mouse_held() && Cursor::PosF().y > row.bottomY() + px(6))
                begin_cart_drag((int)i, cr);
            if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
            x += cr.w;
        }
        Graphics2D::SetScissorRect(old_clip);
    }
    edge_fades(view, Axis::X, m_row_sc.offset(), m_row_sc.s.max(), t.bg.lerp(t.surface, 0.72));

    pill.rounded(pill_h / 2).draw(t.band);
    draw_tabs(Vec2{pill.x + px(8), pill.center().y}, true);
    const RectF prof = draw_profile(Vec2{pill.x + pill.w - px(10), pill.center().y});
    const RectF mute = draw_quick_mute(prof.x - px(10), pill.center().y);
    draw_sign_in_mark(mute.x - px(10), pill.center().y);
}

// ---------------------------------------------------------------------------
// library
// ---------------------------------------------------------------------------

void HostApp::draw_library() {
    if (m_games.empty()) {
        draw_empty_state();
        return;
    }
    // The docked achievements panel takes the left of the page: the shelf lays out in what is left.
    m_lib_x = bc_docked() && m_bc_k > 0 ? std::round(bc_width() * ease_out(m_bc_k)) : 0;
    if (m_lib_x <= 0) return draw_shelf(1.0, 0.0);
    const int full = g_ui.page.x;
    g_ui.page.x = full - (int)m_lib_x;
    {
        const Transformer2D shift{Mat3x2::Translate(m_lib_x, 0), TransformCursor::Yes};
        draw_shelf(1.0, 0.0);
    }
    g_ui.page.x = full;
}

// ---------------------------------------------------------------------------
// shelves
// ---------------------------------------------------------------------------

String HostApp::shelf_name(const app::Shelf& s, bool short_name) const {
    if (s == app::kShelfAll) return tr(short_name ? Str::ShelfShortAll : Str::ShelfAll);
    const app::ConsoleInfo c = app::console_info(m_consoles, s);
    return u8(short_name ? c.short_name : c.name);
}

void HostApp::refresh_shelves(bool rebuilt) {
    const app::Shelf before = m_shelf_shown;
    const std::vector<int> before_on = m_on_shelf;
    m_shelf_tabs = app::shelf_tabs(m_games, m_consoles);
    // The choice stays in config.json while its console has no cartridges: it shows again with them.
    m_shelf_shown = app::shown_shelf(app::clean_shelf_id(m_cfg.shelf), m_shelf_tabs);
    m_on_shelf = app::shelf_games(m_games, m_shelf_shown, m_consoles);
    const bool changed = rebuilt || m_shelf_shown != before || m_on_shelf != before_on;
    if (changed) m_shelf_snap_places = true; // a new shelf stands in place, no sliding
    // The library selection moves onto the shown shelf when that shelf changed, not while a dialog,
    // a start or the Transfer Pak picker uses the selected cart.
    if (!m_on_shelf.empty() &&
        app::nav::snap_selection_to_shelf(changed, on_shelf(m_selected), m_modal != Modal::None, running(),
                                          m_pending.waiting() || (m_modal == Modal::TransferPak && m_pak_game.held()))) {
        m_selected = m_on_shelf.front();
        m_shelf_snap = true;
    }
    // The keys leave the shelf tabs with the library page's content (another zone, page or a game started).
    m_detail_focus = app::nav::shelf_detail_focus(m_detail_focus, m_zone == Zone::Content && m_tab == Tab::Library && !running(),
                                                 !m_shelf_tabs.empty());
    if (m_opts.data_dir) { // for the checks: the tabs and the shown shelf, when they change
        std::string line = "shelves: ";
        if (m_shelf_tabs.empty()) {
            line += "no tabs";
        } else {
            for (size_t k = 0; k < m_shelf_tabs.size(); k++) line += (k ? " " : "") + m_shelf_tabs[k];
            line += "; shown " + m_shelf_shown + " (chosen " + m_cfg.shelf + "), " + std::to_string(m_on_shelf.size()) + " cart(s)";
        }
        if (line != m_shelves_logged) PV_LOG("%s", (m_shelves_logged = line).c_str());
    }
}

bool HostApp::on_shelf(int game) const { return shelf_pos(game) >= 0; }

int HostApp::shelf_pos(int game) const {
    for (size_t k = 0; k < m_on_shelf.size(); k++)
        if (m_on_shelf[k] == game) return (int)k;
    return -1;
}

void HostApp::set_shelf(app::Shelf s, const char* how) { // a copy: callers may pass one of m_shelf_tabs
    if (m_drag_cart >= 0 || m_drag_back >= 0) return; // a cart in the hand keeps its row
    const bool changed = s != m_shelf_shown || m_cfg.shelf != s;
    if (changed) {
        m_cfg.shelf = s;
        save_config();
        PV_LOG("shelf chosen: %s (%s)", m_cfg.shelf.c_str(), how);
        g_ui.play(Sfx::Tick);
    }
    refresh_shelves();
    // Both rows start again from their first cart; the selection moves onto the shelf.
    if (!on_shelf(m_selected) && !m_on_shelf.empty()) m_selected = m_on_shelf.front();
    if (m_row_focus >= 0 && !on_shelf(m_row_focus)) m_row_focus = m_on_shelf.empty() ? -1 : m_on_shelf.front();
    if (m_cart_menu >= 0 && !on_shelf(m_cart_menu)) m_cart_menu = -1;
    for (size_t k = 0; k < m_shelf_tabs.size(); k++)
        if (m_shelf_tabs[k] == m_shelf_shown) m_shelf_focus = (int)k;
    if (changed) {
        m_shelf_sc.s.jump(0);
        m_row_sc.s.jump(0);
        m_shelf_snap = true;
    }
}

void HostApp::step_shelf(int dir, const char* how) {
    const int nt = (int)m_shelf_tabs.size();
    if (nt == 0) return;
    int at = 0;
    for (int k = 0; k < nt; k++)
        if (m_shelf_tabs[k] == m_shelf_shown) at = k;
    set_shelf(m_shelf_tabs[((at + dir) % nt + nt) % nt], how);
}

void HostApp::draw_shelf_tabs(double y, double alpha, bool live) {
    const Theme& t = T();
    const double x0 = std::round((page_w() - px(shelf_width())) / 2);
    const bool keys = live && m_zone == Zone::Content && m_detail_focus == -2 && page_has_keys();
    const bool consumed = g_ui.mouse_consumed;
    if (!live) g_ui.mouse_consumed = true; // sliding away under the top row
    double x = x0;
    const ChipRow row = shelf_chip_row(m_shelf_tabs, px(shelf_width()));
    for (size_t k = 0; k < m_shelf_tabs.size(); k++) {
        const app::Shelf s = m_shelf_tabs[k];
        const RectF r{x, y, row.widths[k], px(40)};
        if (shelf_chip(r, s, row.labels[k], s == m_shelf_shown, keys && m_shelf_focus == (int)k, live,
                       (int)app::shelf_games(m_games, s, m_consoles).size())) {
            m_shelf_focus = (int)k;
            set_shelf(s, "click");
        }
        x += r.w + px(10);
    }
    if (!live) g_ui.mouse_consumed = consumed;
    (void)alpha;
    (void)t;
}

HostApp::ChipRow HostApp::shelf_chip_row(const std::vector<app::Shelf>& shelves, double room) const {
    const double gap = px(10);
    ChipRow row;
    for (const bool short_name : {false, true}) {
        row.labels.clear();
        row.widths.clear();
        for (const app::Shelf& s : shelves) {
            row.labels.push_back(shelf_name(s, short_name));
            row.widths.push_back(pill_width(row.labels.back(), 20, 22));
        }
        if (app::page::row_fits(row.widths, room, gap)) return row;
    }
    row.widths = app::page::fit_widths(row.widths, room, gap);
    return row;
}

bool HostApp::shelf_chip(const RectF& r, const app::Shelf& s, const String& name, bool on, bool focused, bool live, int games) {
    const Theme& t = T();
    const String label = shelf_name(s, false); // the tip names the console in full
    // A chip; the shown shelf in the accent, as the page tab that is on in the Ultra Ball theme.
    const s3d::RoundRect rr = r.rounded(r.h / 2);
    const Feel f = feel(r);
    {
        const Transformer2D squeeze{press_squeeze(f, r.center())};
        rr.draw(on ? t.accent : t.surface_alt);
        draw_feel(rr, f, on);
        if (text_width(name, 20) <= r.w - px(28)) text_center(name, 20, r.center(), on ? t.accent_ink : t.ink);
        else text_fit(name, 20, 20, Vec2{r.x + px(14), r.center().y}, r.w - px(28), on ? t.accent_ink : t.ink);
        if (focused) focus_ring(rr, on ? t.accent : t.surface_alt);
    }
    if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
    if (live && (r.mouseOver() || (focused && g_ui.focus_visible)))
        tooltip_offer(key_of(r), r, games == 1 ? fill(tr(Str::TipShelfOne), label) : format_str(tr(Str::TipShelfMany), {label, Format(games)}),
                      focused && !r.mouseOver());
    return f.fired;
}

void HostApp::draw_row_shelves(const RectF& area, bool live) {
    const Theme& t = T();
    const double h = px(44);
    const RectF r{area.x, area.y + px(57) - h / 2, area.w, h};
    const s3d::RoundRect rr = r.rounded(h / 2);
    const RectF left{r.x, r.y, r.w / 2, r.h}, right{r.x + r.w / 2, r.y, r.w / 2, r.h};
    const bool consumed = g_ui.mouse_consumed;
    if (!live) g_ui.mouse_consumed = true;
    const Feel fl = feel(left), fr = feel(right);
    if (!live) g_ui.mouse_consumed = consumed;
    rr.draw(t.band);
    {
        const Feel& f = fl.hover >= fr.hover ? fl : fr; // the half under the pointer lights up
        const ScopedRenderStates2D rs{RasterizerState::SolidCullNoneScissor};
        const Rect old = Graphics2D::GetScissorRect();
        Graphics2D::SetScissorRect(page_clip(&f == &fl ? left : right));
        draw_feel(rr, f, true);
        Graphics2D::SetScissorRect(old);
    }
    // ◀ name ▶, like a game's L/R pages; dots under it, one per shelf.
    const double cy = r.center().y, a = px(7);
    const ColorF ink = t.band_ink;
    Triangle{Vec2{r.x + px(16), cy}, Vec2{r.x + px(16) + a * 1.3, cy - a}, Vec2{r.x + px(16) + a * 1.3, cy + a}}.draw(ink);
    Triangle{Vec2{r.x + r.w - px(16), cy}, Vec2{r.x + r.w - px(16) - a * 1.3, cy + a}, Vec2{r.x + r.w - px(16) - a * 1.3, cy - a}}.draw(ink);
    text_center(shelf_name(m_shelf_shown, true), 20, r.center(), ink);
    const int nt = (int)m_shelf_tabs.size();
    for (int k = 0; k < nt; k++) {
        const Vec2 c{r.center().x + (k - (nt - 1) / 2.0) * px(14), r.y + r.h + px(13)};
        if (m_shelf_tabs[k] == m_shelf_shown) Circle{c, px(4)}.draw(t.accent);
        else Circle{c, px(3)}.draw(with_alpha(t.ink_muted, 0.55));
    }
    const bool focused = m_zone == Zone::Row && m_row_focus < 0 && page_has_keys();
    if (focused) focus_ring(rr);
    if (fl.over || fr.over) Cursor::RequestStyle(CursorStyle::Hand);
    if (live && (r.mouseOver() || (focused && g_ui.focus_visible))) {
        const String name = shelf_name(m_shelf_shown, false);
        const int count = (int)m_on_shelf.size();
        tooltip_offer(tipkey::kShelves, r, count == 1 ? fill(tr(Str::TipShelfOne), name) : format_str(tr(Str::TipShelfMany), {name, Format(count)}),
                      focused && !r.mouseOver());
    }
    if (fl.fired) step_shelf(-1, "click");
    if (fr.fired) step_shelf(+1, "click");
}

double HostApp::shelf_width() const {
    // The library's content follows the page's width: wider pages hold more games on a board.
    // Beside the docked achievements panel the page is narrower: the boards then fit what is left.
    const double w = page_w() / px(1);
    if (m_lib_x <= 0) return std::clamp(w - 240.0, 1344.0, 1800.0);
    return std::clamp(w - 240.0, std::min(1344.0, w - 48.0), 1800.0);
}

double HostApp::shelf_plaque_size() const { return std::max(16.0, 14 / g_ui.u); }

// ---------------------------------------------------------------------------
// the shelf's achievement marks
// ---------------------------------------------------------------------------

const app::marks::Mark& HostApp::shelf_mark(int game) {
    static const app::marks::Mark no_mark;
    update_shelf_marks();
    return game >= 0 && game < (int)m_marks.size() ? m_marks[(size_t)game] : no_mark;
}

void HostApp::update_shelf_marks() {
    if (m_marks_frame == Scene::FrameCount() && m_marks.size() == m_games.size()) return;
    m_marks_frame = Scene::FrameCount();
    // Only what is kept on disk, and only while signed in: no request is made for the marks.
    const bool signed_in = marks_signed_in();
    m_marks.assign(m_games.size(), app::marks::Mark{});
    int strips = 0, pins = 0, plaques = 0, notched = 0;
    std::string games;
    for (size_t i = 0; i < m_games.size(); i++) {
        const app::marks::Mark m = app::marks::mark_of(signed_in ? bc_progress((int)i) : nullptr, m_cfg.achievements_on_shelf, signed_in);
        m_marks[i] = m;
        strips += m.strip;
        pins += m.pin();
        plaques += m.plaque();
        notched += m.gap;
        if (m.level != app::cheevos::Ribbon::None)
            games += std::string(games.empty() ? "" : ", ") + m_games[i].game.id + " " + app::cheevos::ribbon_name(m.level) +
                     (m.gold ? " gold" : " silver") + (m.gap ? " notched" : "");
    }
    if (m_opts.data_dir) { // for the checks: what the shelf marks, when it changes
        char line[200];
        snprintf(line, sizeof line, "shelf marks: %s; %d strip(s), %d pin(s), %d plaque(s) (%d notched)",
                 m_cfg.achievements_on_shelf ? (signed_in ? "signed in" : "signed out") : "off", strips, pins, plaques, notched);
        const std::string said = std::string(line) + (games.empty() ? "" : "; " + games);
        if (said != m_marks_logged) PV_LOG("%s", (m_marks_logged = said).c_str());
    }
}

bool HostApp::mark_settling(const std::string& game) const {
    return m_marks_waiting.count(game) > 0 || m_mark_land.count(game) > 0;
}

void HostApp::land_shelf_marks() {
    for (auto it = m_marks_waiting.begin(); it != m_marks_waiting.end();) {
        const int gi = game_index(it->first);
        if (gi < 0) {
            it = m_marks_waiting.erase(it);
            continue;
        }
        // It waits for its shelf to show, and for a mark to draw (signed in, the switch on, a level).
        if (!on_shelf(gi) || shelf_mark(gi).level == app::cheevos::Ribbon::None) {
            ++it;
            continue;
        }
        m_mark_land[it->first] = 0;
        PV_LOG("shelf mark lands: %s %s", it->first.c_str(), app::cheevos::ribbon_name(it->second));
        it = m_marks_waiting.erase(it);
    }
}

void HostApp::draw_shelf_mark(int game, const RectF& base, const RectF& front, const ColorF& board, bool live) {
    const app::marks::Mark& m = shelf_mark(game);
    if (!m.strip && m.level == app::cheevos::Ribbon::None) return;
    const Theme& t = T();
    const std::string& id = m_games[game].game.id;
    // In the board's front edge, under the game: never over the cart, as wide as it is.
    const double x = base.x + px(2), w = std::max(0.0, base.w - px(4)), top = front.y - px(3);
    if (m.strip) {
        const double h = std::max(px(4), 3.0);
        const RectF track{x, top, w, h};
        track.rounded(h / 2).draw(with_alpha(t.ink_muted, 0.22));
        // Each part at least as wide as the strip is high (a small share is a short bar, never a blip).
        double wg = m.hard > 0 ? std::max(w * m.hard, h) : 0;
        double ws = m.soft > 0 ? std::max(w * m.soft, h) : 0;
        wg = std::min(wg, w);
        ws = std::min(ws, w - wg);
        const double line = std::max(1.0, px(1));
        if (wg > 0) {
            RectF{x, top, wg, h}.rounded(std::min(h, wg) / 2).draw(t.medal_gold);
            RectF{x, top + h - line, wg, line}.draw(t.medal_gold_edge);
        }
        if (ws > 0) {
            RectF{x + wg, top, ws, h}.rounded(std::min(h, ws) / 2).draw(t.medal_silver);
            RectF{x + wg, top + h - line, ws, line}.draw(t.medal_silver_edge);
        }
    }
    if (m.level == app::cheevos::Ribbon::None || m_marks_waiting.count(id)) return;
    // Landing: it drops from above and settles with the seat click.
    double drop = 0;
    if (auto it = m_mark_land.find(id); it != m_mark_land.end()) {
        double& lt = it->second;
        drop = app::marks::land_drop(lt, g_ui.animations);
        if (live) {
            const double before = lt;
            lt += g_ui.dt;
            if (!g_ui.animations || (before < app::marks::kLandTime && lt >= app::marks::kLandTime)) {
                g_ui.play(Sfx::Seat);
                m_mark_land.erase(it);
            }
        }
    }
    const ScopedColorMul2D land_fade{ColorF{1, 1 - drop * 0.6}};
    const double dy = -drop * px(22);
    const ColorF metal = m.gold ? t.medal_gold : t.medal_silver, edge = m.gold ? t.medal_gold_edge : t.medal_silver_edge;
    if (m.pin()) {
        // A push pin on the board's front edge at the strip's right end, kept within a narrow spine.
        const double r = std::min(std::max(px(5.5), 4.0), std::max(2.0, base.w * 0.3));
        const double cx = std::clamp(base.x + base.w - px(8), base.x + r, base.x + base.w - r);
        const Vec2 c{cx, front.y - px(1) + dy};
        Circle{c.movedBy(0, r * 0.45), r}.draw(with_alpha(t.shadow, t.shadow.a * 0.9));
        Circle{c, r}.draw(metal);
        Circle{c, r}.drawFrame(std::max(1.0, px(1.4)), edge);
        Circle{c.movedBy(-r * 0.32, -r * 0.32), r * 0.3}.draw(with_alpha(ColorF{1, 1, 1}, 0.7));
        return;
    }
    // A nameplate as wide as the game, in the strip's place: silver completed, gold mastered (its star).
    const double h = std::max(px(10), 7.0);
    const RectF pl{x, top + dy, w, h};
    const double rad = std::min({h / 2, px(3), w / 2});
    pl.movedBy(0, std::max(1.0, px(1.5))).rounded(rad).draw(with_alpha(t.shadow, t.shadow.a * 0.8));
    pl.rounded(rad).draw(metal);
    if (pl.w > 2 * rad) RectF{pl.x + rad, pl.y + std::max(1.0, px(1)), pl.w - 2 * rad, std::max(1.0, px(1.2))}.draw(with_alpha(ColorF{1, 1, 1}, 0.55));
    pl.rounded(rad).drawFrame(std::max(1.0, px(1)), edge);
    const double mark_r = std::min(h * 0.46, pl.w * 0.3); // within a narrow spine's plaque
    if (m.gold) Shape2D::Star(mark_r, pl.center()).draw(edge);
    else Circle{pl.center(), std::min(h * 0.2, mark_r)}.draw(edge);
    if (m.gap) {
        // A set update re-opened it: a gap in the plaque, and the part after it faint.
        const double gx = pl.x + pl.w * 0.72, gw = std::max(px(3), 2.0);
        RectF{gx + gw, pl.y, std::max(0.0, pl.x + pl.w - gx - gw), pl.h}.draw(with_alpha(board, 0.55));
        RectF{gx, pl.y - 1, gw, pl.h + 2}.draw(board);
    }
    // The light across it as its game is picked (none with Animations off).
    if (id == m_mark_sweep_game) {
        const double s = app::marks::sweep_at(m_mark_sweep_t, g_ui.animations);
        if (s >= 0) {
            const double c = pl.x + s * pl.w, half = std::max(px(9), 5.0);
            const double l = std::max(pl.x, c - half), r = std::min(pl.x + pl.w, c + half);
            if (r > l) RectF{l, pl.y, r - l, pl.h}.draw(Arg::left = with_alpha(ColorF{1, 1, 1}, 0.0), Arg::right = with_alpha(ColorF{1, 1, 1}, 0.75));
        }
    }
}

app::marks::Line HostApp::detail_line() {
    if (m_selected < 0 || m_selected >= (int)m_games.size()) return {};
    return app::marks::line_of(bc_progress(m_selected), m_cfg.achievements_on_shelf, marks_signed_in(),
                               m_selected >= 0 && m_selected < (int)m_games.size() ? m_rp_dates.of(m_games[m_selected].game.id) : nullptr);
}

void HostApp::lay_out_shelf() {
    // Under All each console's name stands on the board's edge: a console of few games still keeps
    // room for it when it shares a board.
    const bool named = m_shelf_shown == app::kShelfAll && !m_shelf_tabs.empty();
    std::map<std::string, double> label_w;
    std::vector<app::shelf::Item> items;
    for (int i : m_on_shelf) {
        const app::CatalogGame& g = m_games[i].game;
        const std::string console = app::shelf_of(g);
        if (named && !label_w.count(console)) label_w[console] = text_width(shelf_name(console, false), shelf_plaque_size()) / px(1) + 28;
        items.push_back(app::shelf::Item{i, console, app::shelf::scaled(app::shelf::item_size(g.form), m_shelf_scale),
                                         app::shelf::scaled(app::shelf::spine_size(g.form), m_shelf_scale), named ? label_w[console] : 0.0});
    }
    // A board per console on All; one console's games wrap from board to board. Crowded boards
    // stand their games as spines, the selected one face-out.
    m_shelf_layout = app::shelf::lay_out(items, m_shelf_shown == app::kShelfAll, shelf_width() - 2 * kShelfBoardLead, m_selected);
}

void HostApp::draw_shelf(double alpha, double offset_y) {
    const Theme& t = T();
    const ScopedColorMul2D fade{ColorF{1, alpha}};
    const double W = page_w();
    const double cw = shelf_width();
    const double x0 = std::round((W - px(cw)) / 2);
    const double top = px(72) + offset_y;
    const int n = (int)m_games.size();
    // The boards take all the height the detail card (with its note under it) and the hint bar
    // leave: as many as fit at a readable size, sharing it out; the games stand smaller on low boards.
    const bool tabs = !m_shelf_tabs.empty();
    const double band_top = tabs ? 158 : 106;
    const double avail = content_bottom() / px(1) - 72 - band_top - (16 + 236 + 54);
    const int rows = app::shelf::rows_in_view(avail, g_ui.u);
    const double pitch = app::shelf::pitch_for(std::max(avail, 1.0), rows);
    // The boards' front edge holds the consoles' names at 14 px at least.
    const double plaque_fs = shelf_plaque_size();
    const double front_h = std::max(26.0, plaque_fs + 12 / g_ui.u), top_d = 10;
    m_shelf_pitch = pitch;
    m_shelf_scale = app::shelf::item_scale(pitch, front_h + top_d / 2);
    lay_out_shelf();
    const app::shelf::Layout& lay = m_shelf_layout;
    const int boards = (int)lay.boards.size();

    // Keyboard: arrows pick a cart (Left/Right in shelf order, Up/Down from board to board), Enter
    // plays, Down from the last board reaches the detail buttons.
    const bool keys = m_zone == Zone::Content && page_has_keys() && !running() && m_tab == Tab::Library &&
                      Scene::FrameCount() != m_keys_used_frame;
    if (keys) {
        if (m_detail_focus == -2 && m_shelf_tabs.empty()) m_detail_focus = -1;
        if (m_detail_focus == -2) {
            // The shelf tabs: Left/Right go along them, Enter shows one (LB/RB show the next one at once).
            const int nt = (int)m_shelf_tabs.size();
            m_shelf_focus = std::clamp(m_shelf_focus, 0, nt - 1);
            if (nav_left() && m_shelf_focus > 0) {
                m_shelf_focus--;
                g_ui.play(Sfx::Tick);
            }
            if (nav_right() && m_shelf_focus + 1 < nt) {
                m_shelf_focus++;
                g_ui.play(Sfx::Tick);
            }
            if (nav_enter() || key_space()) set_shelf(m_shelf_tabs[m_shelf_focus], "Enter");
            if (nav_down()) m_detail_focus = -1;
            if (nav_up()) {
                m_zone = Zone::Tabs;
                m_tab_focus = (int)m_tab;
            }
        } else if (m_detail_focus < 0) {
            const int at = shelf_pos(m_selected), shown = (int)m_on_shelf.size();
            if (at < 0 && shown > 0 && (nav_left() || nav_right() || nav_down())) { // a selection from elsewhere: back onto the shelf
                m_selected = m_on_shelf.front();
                g_ui.play(Sfx::Tick);
            } else {
                if (nav_left() && m_bc_open && bc_docked() && app::shelf::board_first(lay, m_selected) == m_selected) {
                    // Left from a board's first cart: back into the docked achievements panel.
                    m_bc_keys = true;
                    m_keys_used_frame = Scene::FrameCount();
                    g_ui.play(Sfx::Tick);
                } else if (nav_left() && at > 0) {
                    m_selected = m_on_shelf[at - 1];
                    g_ui.play(Sfx::Tick);
                }
                if (nav_right() && at + 1 < shown) {
                    m_selected = m_on_shelf[at + 1];
                    g_ui.play(Sfx::Tick);
                }
                // Home/End: the ends of this board; PageUp/PageDown: a screenful of boards.
                if (KeyHome.down() || KeyEnd.down()) {
                    const int to = KeyHome.down() ? app::shelf::board_first(lay, m_selected) : app::shelf::board_last(lay, m_selected);
                    if (to >= 0 && to != m_selected) {
                        m_selected = to;
                        g_ui.play(Sfx::Tick);
                    }
                }
                if (KeyPageUp.down() || KeyPageDown.down()) {
                    const int to = app::shelf::game_boards_away(lay, m_selected, KeyPageUp.down() ? -1 : +1, rows);
                    if (to >= 0 && to != m_selected) {
                        m_selected = to;
                        g_ui.play(Sfx::Tick);
                    }
                }
                if (nav_down()) {
                    const int below = app::shelf::game_beside_vertically(lay, m_selected, +1);
                    if (below >= 0) {
                        m_selected = below;
                        g_ui.play(Sfx::Tick);
                    } else {
                        m_detail_focus = 1;
                    }
                }
            }
            if (nav_up()) {
                const int above = app::shelf::game_beside_vertically(lay, m_selected, -1);
                if (above >= 0) {
                    m_selected = above;
                    g_ui.play(Sfx::Tick);
                } else if (!m_shelf_tabs.empty()) { // the shelf tabs sit above the boards
                    m_detail_focus = -2;
                    m_shelf_focus = 0;
                    for (size_t k = 0; k < m_shelf_tabs.size(); k++)
                        if (m_shelf_tabs[k] == m_shelf_shown) m_shelf_focus = (int)k;
                    g_ui.play(Sfx::Tick);
                } else {
                    m_zone = Zone::Tabs;
                    m_tab_focus = (int)m_tab;
                }
            }
            if (nav_enter()) start_game(m_selected);
        } else {
            // The card's stops: the achievements line, Manage save (no Manage save on Stadium), Play.
            // Manage save is on the card of a handheld cartridge and of a Nintendo 64 game (its own save).
            const bool sel_gb = m_games[m_selected].game.handheld() || m_games[m_selected].game.n64();
            const bool line = app::marks::has_line(detail_line());
            const int before = m_detail_focus;
            m_detail_focus = app::nav::detail_focus_step(m_detail_focus, nav_left(), nav_right(), nav_up(), sel_gb, line);
            if (m_detail_focus != before && m_detail_focus >= 0 && (nav_left() || nav_right())) g_ui.play(Sfx::Tick);
            if (nav_enter()) {
                if (m_detail_focus == app::nav::kDetailLine) open_detail_line("Enter on the card's line");
                else if (m_detail_focus == 1) start_game(m_selected);
                else if (m_detail_focus == 0) open_saves_on(m_selected);
            }
        }
        // X: Manage save, from the carts and from their buttons alike.
        if (m_tab == Tab::Library && pad_pressed(app::nav::Button::Extra) && m_games[m_selected].game.handheld())
            open_saves_on(m_selected);
    }

    // Heading
    const double hy = top + px(46);
    const RectF head = text(tr(Str::ShelfHeading), 32, Vec2{x0, hy}, t.ink);
    // The count of the shown shelf (all of them on All).
    const int counted = m_shelf_tabs.empty() || m_shelf_shown == app::kShelfAll ? n : (int)m_on_shelf.size();
    const RectF count = text(counted == 1 ? tr(Str::ShelfCountOne) : fill(tr(Str::ShelfCountMany), Format(counted)), 20,
                             Vec2{head.x + head.w + px(18), hy + px(12)}, t.ink_muted);
    // The ROMs folder: a scan's rising count (with Cancel for a newly chosen folder), or that it is gone.
    const double right = x0 + px(cw);
    const bool live = alpha >= 1 && offset_y == 0 && !running() && m_tab == Tab::Library;
    if (live) {
        // The moments reached while away land now; a plaque catches the light as its game is picked.
        land_shelf_marks();
        // A new selection while the shelf was already live (never the first frame it shows).
        const bool was_live = m_marks_live_frame == Scene::FrameCount() - 1;
        m_marks_live_frame = Scene::FrameCount();
        const std::string sel = m_selected >= 0 && m_selected < n ? m_games[m_selected].game.id : std::string();
        if (sel != m_mark_sel_seen && was_live && shelf_mark(m_selected).plaque()) m_mark_sweep_game = sel, m_mark_sweep_t = 0;
        m_mark_sweep_t += g_ui.dt;
    }
    // Followed on every frame, live or not.
    m_mark_sel_seen = m_selected >= 0 && m_selected < n ? m_games[m_selected].game.id : std::string();
    if (m_rv.scanning && (m_rv.chosen || m_scan_shown_t > 0.5)) {
        const double pw = px(640);
        if (draw_roms_progress(RectF{right - pw, hy - px(6), pw, px(52)}, false)) m_roms->cancel();
    } else if (m_rv.missing) {
        text_fit(fill(tr(Str::RomsMissingLine), u8(m_rv.folder)), 20, 14, Vec2{count.x + count.w + px(28), hy + px(24)},
                 right - (count.x + count.w + px(28)), t.warning_text);
    } else if (const int nr = not_recognised_count(); nr > 0 && live) {
        // The files of the folder that are no supported dump: a quiet link beside the heading, never an error.
        const String link = fill(tr(Str::RomsNotRecognised), Format(nr));
        if (draw_text_link(link, Vec2{right - text_width(link, 18), hy + px(22)}, 18)) open_not_recognised();
    }

    // The shelf tabs (with carts of two consoles or more), between the heading and the boards.
    if (tabs) draw_shelf_tabs(top + px(104), alpha, live);

    // The boards: as many in view as the height gives, the others scroll up and down on the shared
    // scroller (dragged, flicked, one board per wheel notch); a new selection brings its board into view.
    const double view_h = rows * pitch;
    const RectF view{0, top + px(band_top), W, px(view_h)};
    const double max_scroll = app::shelf::max_scroll(boards, rows, pitch);
    m_shelf_sc.update(view, max_scroll, Axis::Y, pitch, live);
    // The card under the boards shows a game of the shown shelf: a selection left off it (picked
    // while a dialog or a start held it, or by a check's select-) moves to the shelf's first cart
    // once nothing holds it.
    if (!m_on_shelf.empty() && m_selected >= 0 && m_selected < n &&
        app::nav::snap_selection_to_shelf(true, on_shelf(m_selected), m_modal != Modal::None, running(),
                                          m_pending.waiting() || (m_modal == Modal::TransferPak && m_pak_game.held()))) {
        PV_LOG("selection: %s is not on the %s shelf; %s selected instead", m_games[m_selected].game.id.c_str(), m_shelf_shown.c_str(),
               m_games[m_on_shelf.front()].game.id.c_str());
        m_selected = m_on_shelf.front();
        m_shelf_snap = true;
    }
    const int sel_board = app::shelf::board_of(lay, m_selected);
    if (n > 0) {
        m_selected = std::clamp(m_selected, 0, n - 1);
        if (sel_board >= 0) {
            const double follow = app::shelf::follow_board(m_shelf_sc.s.settled(), sel_board, boards, rows, pitch);
            // The shelf appears at the selected cart, and stays on it when the window's size changes the boards.
            const bool resized = m_shelf_seen_pitch != pitch || m_shelf_seen_rows != rows;
            if (m_shelf_snap || m_shelf_seen < 0 || resized) m_shelf_sc.s.jump(follow);
            else if (m_selected != m_shelf_seen) m_shelf_sc.s.scroll_to(follow, g_ui.animations);
        }
        m_shelf_seen = m_selected;
        m_shelf_seen_pitch = pitch, m_shelf_seen_rows = rows;
    }
    m_shelf_snap = false;
    const double slide = px(m_shelf_sc.offset());
    // The shelf: one piece of furniture in the theme's colours. Side posts and a top rail frame a
    // back panel; each board has a top face, a thick front edge (the consoles' names stand on it)
    // and a shadow on the panel under it. Empty boards fill the height under the last games.
    const double cab_x = x0 - px(36), cab_w = px(cw + 72);
    const RectF inner{cab_x + px(14), view.y, cab_w - px(28), view.h};
    const ColorF frame_c = t.dark ? t.surface.lerp(t.ink, 0.12) : t.surface_alt.lerp(t.ink, 0.26);
    const ColorF back_c = t.dark ? t.surface.lerp(t.bg, 0.6) : t.surface_alt.lerp(t.ink, 0.05);
    const ColorF top_c = t.dark ? t.surface.lerp(t.ink, 0.18) : t.surface;
    const ColorF front_c = t.dark ? t.surface.lerp(t.ink, 0.07) : t.surface_alt.lerp(t.ink, 0.18);
    const s3d::RoundRect cabinet{RectF{cab_x, view.y - px(14), cab_w, view.h + px(14)}, px(12)};
    cabinet.drawShadow(Vec2{0, px(10)}, px(30), 0, t.shadow);
    cabinet.draw(frame_c);
    inner.draw(back_c);
    RectF{inner.x, inner.y, inner.w, px(22)}.draw(Arg::top = t.shadow, Arg::bottom = with_alpha(t.shadow, 0)); // under the top rail
    RectF play_from{0, 0, 0, 0};
    m_shelf_carts.assign((size_t)n, RectF{0, 0, 0, 0});
    // A new shelf (or set of games) stands in place at once; within one, the games slide.
    const bool snap_places = m_shelf_snap_places || m_shelf_x.size() != (size_t)n;
    if (m_shelf_x.size() != (size_t)n) {
        m_shelf_x.assign((size_t)n, motion::Spring{});
        m_shelf_face.assign((size_t)n, motion::Spring{});
        m_shelf_placed.assign((size_t)n, 0);
    }
    m_shelf_snap_places = false;
    // Carts dropping onto the shelf (after the setup steps, or a ROM added to the folder); a click skips it.
    if (!m_drop_at.empty() && live && mouse_down()) m_drop_at.clear();
    auto front_of = [&](int b) { return RectF{inner.x, view.y + px((b + 1) * pitch - front_h) - slide, inner.w, px(front_h)}; };
    const Rect old_clip = Graphics2D::GetScissorRect();
    {
        const ScopedRenderStates2D clip_state{RasterizerState::SolidCullNoneScissor};
        Graphics2D::SetScissorRect(page_clip(RectF{0, view.y - px(6), W, view.h + px(6)}));
        for (int b = 0; b < std::max(boards, rows + 1); b++) {
            const double slot_y = view.y + px(b * pitch) - slide;
            if (slot_y > view.y + view.h || slot_y + px(pitch) < view.y) continue;
            const RectF front = front_of(b);
            const double board_y = front.y - px(top_d * 0.4); // the games stand on the board's top face
            // The board's shadow on the panel under it, its top face (lit from above) and its front edge.
            RectF{inner.x, front.y + front.h, inner.w, px(18)}.draw(Arg::top = t.shadow, Arg::bottom = with_alpha(t.shadow, 0));
            RectF{inner.x, front.y - px(top_d), inner.w, px(top_d)}.draw(Arg::top = top_c.lerp(back_c, 0.4), Arg::bottom = top_c);
            front.draw(front_c);
            RectF{front.x, front.y, front.w, px(1.5)}.draw(with_alpha(ColorF{1, 1, 1}, t.dark ? 0.12 : 0.7));
            RectF{front.x, front.y + front.h - px(2), front.w, px(2)}.draw(with_alpha(t.ink, 0.12));
            if (b >= boards) continue;
            const app::shelf::Board& board = lay.boards[(size_t)b];
            for (const app::shelf::Placed& p : board.items) {
                const int i = p.game;
                const auto& g = m_games[i];
                // It slides to its place and turns face-out (or back to a spine) as the selection moves.
                const app::shelf::Size face = app::shelf::scaled(app::shelf::item_size(g.game.form), m_shelf_scale),
                                       spine = app::shelf::scaled(app::shelf::spine_size(g.game.form), m_shelf_scale);
                if (!m_shelf_placed[(size_t)i] || snap_places) {
                    m_shelf_x[(size_t)i] = motion::Spring{p.x, 0};
                    m_shelf_face[(size_t)i] = motion::Spring{p.face ? 1.0 : 0.0, 0};
                    m_shelf_placed[(size_t)i] = 1;
                }
                m_shelf_x[(size_t)i].step(p.x, g_ui.dt, g_ui.animations);
                m_shelf_face[(size_t)i].step(p.face ? 1.0 : 0.0, g_ui.dt, g_ui.animations);
                const double turn = std::clamp(m_shelf_face[(size_t)i].x, 0.0, 1.0);
                const double w = px(spine.w + (face.w - spine.w) * turn), h = px(spine.h + (face.h - spine.h) * turn);
                bool landed = false;
                const double drop = cart_drop(i, &landed);
                if (landed) g_ui.play(Sfx::Seat, 0.5);
                const ScopedColorMul2D drop_fade{ColorF{1, (g.folder_missing ? 0.5 : 1.0) * std::min(1.0, drop * 2)}};
                const RectF base{x0 + px(kShelfBoardLead + m_shelf_x[(size_t)i].x), board_y - h - (1 - motion::ease_out(drop)) * px(160), w, h};
                // The selected game stands 20 px up, a hovered one rises 6 px; a pressed one dips 2 px.
                const RectF hit = base.stretched(px(20), 0, 0, 0);
                const bool in_view = hit.y + hit.h > view.y && hit.y < view.y + view.h;
                if (live && in_view) note_clickable(hit);
                const Feel feel_i = feel(kShelfCartKey + (uint64)i, in_view && hit.mouseOver() && view.mouseOver(), live);
                const double lift = (i == m_selected ? motion::kCartLift : feel_i.over ? motion::kCartHoverLift : 0.0) -
                                    (feel_i.held ? motion::kCartPressDip : 0.0);
                m_lift[i].step(lift, g_ui.dt, g_ui.animations);
                const RectF cr = base.movedBy(0, -px(m_lift[i].x));
                // Its soft shadow on the board.
                s3d::Ellipse{Vec2{base.center().x, board_y}, base.w * 0.5, px(5)}.draw(with_alpha(t.shadow, t.shadow.a * std::min(1.0, drop * 2)));
                m_shelf_carts[i] = cr;
                const CartArt art = cart_art(g.game);
                const s3d::RoundRect ring{cr.stretched(px(4)), px(12)};
                if (i == m_selected) ring.drawShadow(Vec2{0, 0}, px(18), px(6), t.glow);
                else if (feel_i.hover > 0) // a larger shadow, never the glow
                    ring.drawShadow(Vec2{0, px(16)}, px(30), 0, with_alpha(t.shadow, feel_i.hover));
                if (!pak_holds(i) && pak_port(i) == 0) { // else it has left the shelf
                    // Turning: the spine narrows away, then the face opens out (a quarter turn).
                    const bool show_face = turn >= 0.5;
                    const double squeeze = show_face ? 2 * turn - 1 : 1 - 2 * turn;
                    const RectF full{cr.center().x - px(show_face ? face.w : spine.w) / 2, cr.y, px(show_face ? face.w : spine.w), cr.h};
                    const Transformer2D flip{Mat3x2::Scale(std::max(0.02, squeeze), 1.0, cr.center())};
                    if (show_face) draw_shelf_item(full, art);
                    else draw_spine(full, art);
                }
                if (!pak_holds(i) && pak_port(i) == 0) draw_shelf_mark(i, base, front, front_c, live);
                if (g.folder_missing) // why it is greyed, on its board
                    text_center(tr(Str::RomsFolderNotFound), std::max(13.0, 12 / g_ui.u), Vec2{cr.center().x, front.center().y}, t.warning_text);
                if (i == m_selected) selection_ring(ring);
                if (feel_i.over) Cursor::RequestStyle(CursorStyle::Hand);
                if (feel_i.over && !feel_i.held && turn < 0.5) // a spine names its game
                    tooltip_offer(key_of(cr), cr, u8(g.game.title), false);
                if (feel_i.fired) {
                    if (m_selected != i) g_ui.play(Sfx::Tick);
                    m_selected = i;
                    m_detail_focus = -1;
                }
                if (i == m_selected) play_from = cr;
            }
        }
        Graphics2D::SetScissorRect(old_clip);
    }
    // A cart started from elsewhere (a dialog, the Saves page) whose console's shelf is not shown
    // rises from the left end of the first board in view.
    if (play_from.w <= 0 && m_selected >= 0 && m_selected < n) {
        const app::shelf::Size sz = app::shelf::scaled(app::shelf::item_size(m_games[m_selected].game.form), m_shelf_scale);
        play_from = RectF{x0, view.y + px(pitch - front_h - sz.h), px(sz.w), px(sz.h)};
    }
    m_flight_from = play_from;
    edge_fades(inner, Axis::Y, m_shelf_sc.offset(), max_scroll, back_c);
    // The consoles' names (All): a label on the front edge where each console's games begin, over
    // the fades so a name is never faded, and only within the view.
    if (m_shelf_shown == app::kShelfAll && tabs) {
        const ScopedRenderStates2D clip_state{RasterizerState::SolidCullNoneScissor};
        Graphics2D::SetScissorRect(page_clip(view));
        for (int b = 0; b < boards; b++) {
            const RectF front = front_of(b);
            if (front.y > view.y + view.h || front.y + front.h < view.y) continue;
            for (const app::shelf::Part& part : lay.boards[(size_t)b].parts) {
                if (!part.first) continue;
                const String name = shelf_name(part.console, false);
                // With the achievement marks on, the name sits a little lower: they take the edge's top.
                // (only while marks can show: signed in, the switch on; else exactly as before). Never
                // shorter than its text and 4 px, at any UI scale.
                const bool marks = m_cfg.achievements_on_shelf && marks_signed_in();
                const double ph = marks ? std::max(front.h - px(10), text_px(plaque_fs) + 4.0) : front.h - px(8);
                const double py = marks ? std::min(front.y + px(7), front.y + front.h - px(1) - ph) : front.center().y - ph / 2;
                const RectF plaque{x0 + px(kShelfBoardLead + part.x), py, text_width(name, plaque_fs) + px(24), ph};
                plaque.rounded(px(5)).draw(t.surface);
                plaque.rounded(px(5)).drawFrame(px(1), with_alpha(t.ink, 0.22));
                text_center(name, plaque_fs, plaque.center(), t.ink);
            }
        }
        Graphics2D::SetScissorRect(old_clip);
    }
    if (max_scroll > 0) // the boards' scrollbar, right of the cabinet
        scrollbar(RectF{cab_x + cab_w + px(14), view.y + px(12), px(8), view.h - px(24)}, m_shelf_sc, view_h, live);
    if (live) { // for the window check: how the boards first show
        std::string boards_line;
        for (const app::shelf::Board& b : lay.boards) {
            std::string row;
            for (const app::shelf::Part& part : b.parts) row += (row.empty() ? "" : "+") + part.console + ":" + std::to_string(part.count);
            boards_line += (boards_line.empty() ? "" : " ") + row;
        }
        char state[200];
        snprintf(state, sizeof state, "shelf: %d cart(s) at %dx%d, %.0f of %.0f px scrolled, edge fade %s%s%s%s", (int)m_on_shelf.size(),
                 page_w(), page_h(), m_shelf_sc.offset(), max_scroll, m_shelf_sc.offset() > 0.5 ? "top " : "",
                 max_scroll - m_shelf_sc.offset() > 0.5 ? "bottom" : "", tabs ? ", shelf " : "", tabs ? m_shelf_shown.c_str() : "");
        char view_line[80];
        snprintf(view_line, sizeof view_line, "; %d board(s) in view at %.0f px, games at %.0f%%", rows, pitch, m_shelf_scale * 100);
        const std::string line = std::string(state) + view_line + "; boards " + boards_line;
        if (m_shelf_logged != line && !m_shelf_sc.s.moving() && !m_shelf_sc.s.dragging()) {
            m_shelf_logged = line;
            PV_LOG("%s", line.c_str());
        }
    }

    // Detail card for the selected cart
    if (m_selected < 0 || m_selected >= n) return;
    const auto& g = m_games[m_selected];
    const std::string sid = m_library->cartridge_save(g.game.id);
    const bool gb = g.game.handheld();
    const app::SaveSummary& sum = summary(sid);
    const RectF card{x0, view.y + view.h + px(16), px(cw), px(236)};
    s3d::RoundRect cr = card.rounded(px(24));
    cr.drawShadow(Vec2{0, px(8)}, px(28), 0, t.shadow);
    cr.draw(t.surface);
    ball_icon(Vec2{card.x + px(40 + 28), card.center().y}, px(28), game_color(g.game.id));
    const double tx = card.x + px(40 + 56 + 26);
    // The title has the card's whole width; the buttons sit below it, so a long
    // title such as Yellow's never runs under them.
    text_fit(u8(g.game.title), 36, 24, Vec2{tx, card.y + px(34 + 24)}, card.x + card.w - px(40) - tx, t.ink);
    if (gb) { // Gen 1 saves live in Game Boy cartridges only
        text(sum.has_data ? save_line(sum, true) : tr(Str::DetailNoSave), 26, Vec2{tx, card.y + px(34 + 48)}, t.ink);
        const auto rec = m_library->record(sid);
        const String last = last_played_line(rec ? rec->last_played : std::string());
        text(last, 20, Vec2{tx, card.y + px(34 + 48 + 40)}, t.ink_muted);
    } else {
        const auto rec = m_library->record(sid);
        text(last_played_line(rec ? rec->last_played : std::string()),
             20, Vec2{tx, card.y + px(34 + 52)}, t.ink_muted);
    }

    const String play = tr(Str::Play);
    const double pw = pill_width(play, 32, 64);
    const RectF play_r{card.x + card.w - px(40) - pw, card.y + card.h - px(34 + 88), pw, px(88)};
    const String manage = tr(Str::ManageSave);
    const bool has_manage = gb || g.game.n64(); // a Nintendo 64 game's own save is on the Saves page too
    const double mw = pill_width(manage, 24, 40);
    const RectF manage_r{play_r.x - px(16) - mw, play_r.center().y - px(34), mw, px(68)};
    // The achievements line under the text, left of the buttons: a click, or Enter on it, opens the panel.
    {
        const double line_y = card.y + px(gb ? 34 + 48 + 40 + 50 : 34 + 52 + 50);
        const double line_end = (has_manage ? manage_r.x : play_r.x) - px(24);
        if (!app::dump_has_achievements(g)) {
            // A version RetroAchievements has no set for: it plays, and the card says so.
            status_pill(Vec2{tx, line_y}, false, Tone::Off, PillIcon::StarCrossed, tr(Str::PlayNoAchievementsVersion), px(40), 18);
        } else if (draw_detail_line(Vec2{tx, line_y}, line_end - tx, keys && m_detail_focus == app::nav::kDetailLine)) {
            open_detail_line("a click on the card's line");
        }
    }
    // A DS game: no wireless trading or battles with another game yet; the card says so once, not at every start.
    if (g.game.ds())
        status_pill(Vec2{tx, card.y + card.h + px(30)}, false, Tone::Off, PillIcon::None, tr(Str::DsNoTrading), px(40), 18);
    if (has_manage && pill_button(manage_r, manage, ButtonKind::Secondary, keys && m_detail_focus == 0)) open_saves_on(m_selected);
    const String blocked = cart_block_reason(m_selected);
    if (pill_button(play_r, play, ButtonKind::Primary, keys && m_detail_focus == 1, blocked.isEmpty(), 32)) start_game(m_selected);
    // A disabled Play says why, on hover and on focus.
    if (!blocked.isEmpty() && ((play_r.mouseOver() && !g_ui.mouse_consumed) || (keys && m_detail_focus == 1 && g_ui.focus_visible)))
        tooltip_offer(key_of(play_r), play_r, blocked, !play_r.mouseOver());
    if (!blocked.isEmpty()) // why Play is off, under the card
        text_right_center(blocked, 20, Vec2{card.x + card.w - px(40), card.y + card.h + px(30)}, t.ink_muted);
}


void HostApp::open_detail_line(const char* how) {
    if (m_bc_open) {
        m_bc_keys = true;
        m_keys_used_frame = Scene::FrameCount();
        PV_LOG("achievements panel: keys from %s", how);
    } else {
        open_badge_case(how);
    }
}

bool HostApp::draw_detail_line(const Vec2& left_center, double max_w, bool focused) {
    using Kind = app::marks::Line::Kind;
    const Theme& t = T();
    const app::marks::Line l = detail_line();
    String said;
    if (l.kind == Kind::Progress) {
        said = format_str(tr(Str::ShelfLineCount), {Format(l.got), Format(l.total), Format(l.points)});
        if (l.beaten) said += U" · " + tr(Str::BcBeaten);
        else if (!l.next.empty()) said += U" · " + fill(tr(Str::BcNext), u8(l.next));
    } else if (l.kind == Kind::Done) {
        const bool m = l.level == app::cheevos::Ribbon::Mastered;
        said = l.day.empty() ? tr(m ? Str::BcMastered : Str::BcCompleted)
                             : format_str(tr(m ? Str::ShelfMasteredOn : Str::ShelfCompletedOn), {u8(app::badges::short_date(l.day, false))});
    }
    if (m_opts.data_dir) {
        const std::string line = "card line: " + (m_selected >= 0 && m_selected < (int)m_games.size() ? m_games[m_selected].game.id : std::string("?")) +
                                 " " + (said.isEmpty() ? std::string("none") : said.toUTF8());
        if (line != m_detail_line_logged) PV_LOG("%s", (m_detail_line_logged = line).c_str());
    }
    if (!app::marks::has_line(l)) return false; // the same rule the card's stops use
    const double icon_w = px(24);
    const Vec2 ic{left_center.x + icon_w / 2, left_center.y};
    if (l.kind == Kind::Progress) {
        // A small Poké Ball ring: gold for hardcore, silver for softcore only, the rest the track.
        const double rr = icon_w / 2, w = std::max(3.0, px(4));
        const double fh = l.total ? (double)l.hard / l.total : 0, fs = l.total ? (double)(l.got - l.hard) / l.total : 0;
        Circle{ic, rr - w / 2}.drawArc(0_deg, 360_deg, w / 2, w / 2, t.surface_alt.lerp(t.ink_muted, 0.25));
        if (fh > 0) Circle{ic, rr - w / 2}.drawArc(0_deg, fh * 360_deg, w / 2, w / 2, t.medal_gold);
        if (fs > 0) Circle{ic, rr - w / 2}.drawArc(fh * 360_deg, fs * 360_deg, w / 2, w / 2, t.medal_silver);
        Line{ic.movedBy(-(rr - w), 0), ic.movedBy(rr - w, 0)}.draw(std::max(1.0, px(1.5)), with_alpha(t.ink, 0.3));
        Circle{ic, (rr - w) * 0.45}.draw(t.surface);
        Circle{ic, (rr - w) * 0.45}.drawFrame(std::max(1.0, px(1.5)), with_alpha(t.ink, 0.3));
    } else {
        // The plaque of the shelf, small.
        const RectF pl{ic.x - icon_w / 2, ic.y - px(6), icon_w, px(12)};
        const ColorF metal = l.gold ? t.medal_gold : t.medal_silver, edge = l.gold ? t.medal_gold_edge : t.medal_silver_edge;
        pl.rounded(px(3)).draw(metal);
        pl.rounded(px(3)).drawFrame(std::max(1.0, px(1)), edge);
        if (l.gold) Shape2D::Star(px(5), pl.center()).draw(edge);
        else Circle{pl.center(), px(2.4)}.draw(edge);
    }
    const RectF tr_ = text_fit(said, 20, 14, Vec2{left_center.x + icon_w + px(10), left_center.y}, max_w - icon_w - px(10), t.ink);
    const RectF hit{left_center.x - px(6), left_center.y - px(18), tr_.x + tr_.w - left_center.x + px(12), px(36)};
    note_clickable(hit);
    const Feel f = feel(hit);
    draw_feel(hit.rounded(px(10)), f, false);
    if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
    if (f.over || (focused && g_ui.focus_visible)) tooltip_offer(key_of(hit), hit, tr(Str::ShelfLineTip), focused && !f.over);
    if (focused) focus_ring(hit.rounded(px(10)));
    return f.fired;
}

// ---------------------------------------------------------------------------
// modal and toast
// ---------------------------------------------------------------------------

void HostApp::draw_modal() {
    // The Box warning's game and carts live only as long as its dialog, whatever closed it.
    if (m_modal != Modal::BoxWarn && (m_box_start.held() || !m_box_carts.empty())) clear_box_warning();
    if (m_modal != Modal::CenterNote && (m_center_start.held() || !m_center_carts.empty())) clear_center_reminder();
    if (m_modal == Modal::None) return;
    if (m_modal == Modal::TransferPak) return draw_transfer_pak();
    const Theme& t = T();
    const double W = page_w(), H = page_h();
    RectF{0, 0, W, H}.draw(t.scrim);
    const double k = g_ui.animations ? ease_out(m_modal_t / 0.16) : 1.0;
    const double scale = 0.96 + 0.04 * k;
    const ScopedColorMul2D fade{ColorF{1, g_ui.animations ? k : 1.0}};

    if (m_modal == Modal::ConfirmClose) {
        // The same card as every dialog: the header band, the lines, Cancel and the action.
        const std::vector<DialogLine> lines{{tr(Str::CloseGamesBody), 24, t.ink, 0}};
        const RectF card = dialog_card(820, lines, W, H);
        const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
        card.rounded(px(24)).drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
        const RectF body = card_with_header(card, tr(Str::AppName), tr(Str::CloseAppTitle), t.accent);
        draw_dialog_lines(lines, body.x + px(40), body.y + px(26), body.w - px(80), card.y + card.h - px(28 + 68 + 32));
        using A = app::nav::FooterAnswer;
        FooterSpec f{tr(Str::Cancel), tr(Str::CloseGamesConfirm), ButtonKind::DangerFilled};
        f.enter = std::exchange(m_close_enter, false);
        const A answer = dialog_footer(card, f);
        if (answer == A::Cancel) {
            m_modal = Modal::None;
            PV_LOG("close confirmation answered: Cancel");
        } else if (answer == A::Confirm) {
            PV_LOG("close confirmation answered: Turn off and close");
            System::Exit();
        }
        return;
    }
    if (m_modal == Modal::Backups) return draw_backups_modal(scale);
    if (m_modal == Modal::ConfirmDelete) return draw_delete_modal(scale);
    if (m_modal == Modal::ConfirmStadium) return draw_stadium_modal(scale);
    if (m_modal == Modal::Relink) return draw_relink_modal(scale);
    if (m_modal == Modal::SgbOffer) return draw_sgb_offer_modal(scale);
    if (m_modal == Modal::Gen3Link) return draw_gen3_link_modal(scale);
    if (m_modal == Modal::Gen3Unplug) return draw_gen3_unplug_modal(scale);
    if (m_modal == Modal::GbaRestart) return draw_gba_restart_modal(scale);
    if (m_modal == Modal::CatchWarn || m_modal == Modal::BoxWarn) return draw_catch_warn_modal(scale);
    if (m_modal == Modal::CenterNote) return draw_center_reminder(scale);
    if (m_modal == Modal::SecondCopy) return draw_second_copy_modal(scale);
    if (m_modal == Modal::EventGift) return draw_event_gift_modal(scale);
    if (m_modal == Modal::GiftStop) return draw_gift_stop_modal(scale);
    if (m_modal == Modal::NotRecognised) return draw_not_recognised_modal(scale);
    if (m_modal == Modal::ConfirmRoms) return draw_confirm_roms_modal(scale);
    if (m_modal == Modal::SignIn) return draw_sign_in_modal(scale);
    if (m_modal == Modal::TrainerCard) return draw_trainer_card(scale);

    if (m_modal == Modal::MidSave) {
        const RectF card{W / 2 - px(430), H / 2 - px(200), px(860), px(400)};
        const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
        s3d::RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
        // The kicker names the game the warning is about (several may be running).
        String kicker = tr(Str::MidSaveKicker);
        if (Handheld* h = handheld_by_serial(m_midsave_serial); h && h->game >= 0)
            kicker = copy_name(u8(m_games[h->game].game.title), h->copy);
        const RectF body = card_with_header(card, kicker, tr(Str::MidSaveTitle), t.accent);
        text_box(tr(Str::MidSaveBody), 26, RectF{body.x + px(40), body.y + px(30), body.w - px(80), px(120)}, t.ink);
        using A = app::nav::FooterAnswer;
        const A answer = dialog_footer(card, {tr(Str::KeepWaiting), tr(Str::TurnOffAnyway), ButtonKind::DangerFilled, 0, 0});
        if (answer == A::Cancel) m_modal = Modal::None;
        const bool anyway_hit = answer == A::Confirm;
        if (anyway_hit) {
            m_modal = Modal::None;
            // Only the session it was about: a game started again since is another one.
            if (Handheld* h = handheld_by_serial(m_midsave_serial);
                h && h->session && h->session->instance_id() == m_midsave_instance && !h->session->finished())
                h->session->request_kill();
        }
        return;
    }

    if (m_modal == Modal::Notice) {
        const RectF card{W / 2 - px(460), H / 2 - px(250), px(920), px(500)};
        const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
        s3d::RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
        const RectF body = card_with_header(card, m_note_kicker, m_note_title, t.accent);
        text_box(m_note_body, 24, RectF{body.x + px(40), body.y + px(28), body.w - px(80), px(230)}, t.ink);
        if (!m_note_link.empty()) {
            // A page to open: Got it, or the page in the browser (the note goes either way).
            using A = app::nav::FooterAnswer;
            const A answer = dialog_footer(card, {m_note_ok_label, m_note_link_label, ButtonKind::Primary, 160, 160});
            if (answer == A::Confirm) {
                const std::string link = m_note_link;
                m_modal = Modal::None;
                open_ra_page(link, "the subsets note");
            } else if (answer == A::Cancel) {
                m_modal = Modal::None;
                PV_LOG("subsets note: %s", m_note_ok_label.toUTF8().c_str());
            }
            return;
        }
        const String ok = tr(Str::Ok);
        const double ow = std::max(pill_width(ok, 24, 40), px(160));
        bool ok_hit = pill_button(RectF{card.x + card.w - px(40) - ow, card.y + card.h - px(32 + 68), ow, px(68)}, ok,
                                  ButtonKind::Primary, true);
        // m_modal_t is still 0 in the frame that opened the notice: the Enter that
        // confirmed the change must not dismiss it at once.
        if (m_modal_t > 0 && nav_enter()) ok_hit = true;
        if (ok_hit) m_modal = Modal::None;
        return;
    }

    // Error dialog
    const double details_h = m_err_expanded ? px(240) : 0;
    const double body_h = m_err_long ? px(184) : px(110);
    const double card_h = px(330) + body_h + details_h;
    const RectF card{W / 2 - px(460), H / 2 - card_h / 2, px(920), card_h};
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    s3d::RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const RectF body = card_with_header(card, tr(Str::ErrorKicker), m_err_title, t.accent);
    text_box(m_err_body, 26, RectF{body.x + px(40), body.y + px(30), body.w - px(80), body_h}, t.ink);
    const double row_y = body.y + px(40) + body_h;
    const String det = m_err_expanded ? tr(Str::HideDetails) : tr(Str::Details);
    const double dw = pill_width(det, 20, 26);
    const RectF dr{body.x + px(40), row_y, dw, px(52)};
    if (nav_left()) m_modal_focus = std::max(0, m_modal_focus - 1);
    if (nav_right()) m_modal_focus = std::min(m_err_expanded ? 2 : 1, m_modal_focus + 1);
    const int ok_index = m_err_expanded ? 2 : 1;
    bool det_hit = pill_button(dr, det, ButtonKind::Secondary, m_modal_focus == 0, true, 20);
    bool copy_hit = false;
    if (m_err_expanded) {
        const RectF box{body.x + px(40), row_y + px(68), body.w - px(80), details_h - px(20)};
        box.rounded(px(18)).draw(t.surface_alt);
        text_box(m_err_details.isEmpty() ? U"—" : m_err_details, 18,
                 RectF{box.x + px(20), box.y + px(16), box.w - px(40), box.h - px(32)}, t.ink);
        const String copy = m_copied_t >= 0 && m_copied_t < 1.5 ? tr(Str::Copied) : tr(Str::Copy);
        const double cw = pill_width(copy, 20, 26);
        copy_hit = pill_button(RectF{dr.x + dr.w + px(12), row_y, cw, px(52)}, copy, ButtonKind::Secondary,
                               m_modal_focus == 1, true, 20);
    }
    const String ok = tr(Str::Ok);
    const double ow = std::max(pill_width(ok, 24, 40), px(160));
    bool ok_hit = pill_button(RectF{card.x + card.w - px(40) - ow, card.y + card.h - px(32 + 68), ow, px(68)}, ok,
                              ButtonKind::Primary, m_modal_focus == ok_index);
    if (nav_enter()) {
        if (m_modal_focus == 0) det_hit = true;
        else if (m_modal_focus == ok_index) ok_hit = true;
        else copy_hit = true;
    }
    if (det_hit) {
        m_err_expanded = !m_err_expanded;
        m_modal_focus = 0;
    }
    if (copy_hit) {
        Clipboard::SetText(m_err_title + U"\n" + m_err_details);
        m_copied_t = 0;
    }
    if (ok_hit) m_modal = Modal::None;
}

namespace {

// An unlock's toast that plays its moment: one with its badge, or a celebration (else a star).
bool plays_moment(const app::toast::Toast& t) {
    return t.kind == app::toast::Kind::Unlock && !t.summary && (!t.badge.empty() || t.celebration);
}

MomentToast moment_words(const app::toast::Toast& t) {
    MomentToast m;
    m.message = Unicode::FromUTF8(t.message);
    m.detail = Unicode::FromUTF8(t.detail);
    m.message2 = Unicode::FromUTF8(t.message2);
    m.detail2 = Unicode::FromUTF8(t.detail2);
    m.description = Unicode::FromUTF8(t.description);
    m.tag_kind = Unicode::FromUTF8(t.subset_kind);
    m.tag_name = Unicode::FromUTF8(t.subset_name);
    m.to = t.total > 0 ? (double)t.of / t.total : 0;
    m.from = t.total > 0 ? (double)std::max(0, t.of - 1) / t.total : 0;
    m.pin = t.moment == (int)app::moments::Moment::Beaten;
    m.burst = t.moment == (int)app::moments::Moment::Completed || t.moment == (int)app::moments::Moment::Mastered;
    return m;
}

// Its moment's clock: from the end of its fade-in.
double moment_t(const app::toast::Toast& t) { return t.t - app::toast::kFadeIn; }

ToastForm form_of(const app::toast::Level& lv, double room) {
    return ToastForm{room, lv.narrow, lv.small_desc, lv.wide_column, lv.terse, lv.thin};
}

} // namespace

void HostApp::play_unlock_cues() {
    namespace mo = app::moments;
    for (int i = 0; i < (int)m_toasts.shown.size() && i < (int)m_toast_placed.size(); i++) {
        if (!m_toast_placed[(size_t)i]) continue;
        app::toast::Toast& tt = m_toasts.shown[(size_t)i];
        if (tt.kind != app::toast::Kind::Unlock) continue;
        if (m_toast_hold >= 0) tt.t = std::min(tt.len - 0.01, app::toast::kFadeIn + m_toast_hold); // checks: pinned
        const double m = std::max(0.0, moment_t(tt));
        if (tt.cued >= m) continue;
        for (const mo::Cue c : mo::cues_between((mo::Moment)tt.moment, tt.hardcore, g_ui.animations, g_ui.sounds, tt.cued, m))
            g_ui.play(c == mo::Cue::Tick ? Sfx::Tick : c == mo::Cue::Seat ? Sfx::Seat : Sfx::Chime);
        tt.cued = m;
    }
}

app::toast::Toast HostApp::fullscreen_summary(int count) const {
    // "3 achievements unlocked while in fullscreen", and the games they came from.
    String games;
    std::vector<std::string> seen, ids = m_toasts.held_games; // the ones kept only as a count, then the rest
    for (const app::toast::Toast& t : m_toasts.held) ids.push_back(t.game);
    for (const std::string& id : ids) {
        if (id.empty() || std::find(seen.begin(), seen.end(), id) != seen.end()) continue;
        seen.push_back(id);
        for (const auto& g : m_games)
            if (g.game.id == id) games += (games.isEmpty() ? U"" : U" · ") + u8(g.game.title);
    }
    app::toast::Toast s{0, app::toast::Kind::Unlock, format_str(tr(Str::RaFsSummary), {Format(count)}).toUTF8(),
                        format_str(tr(Str::RaFsSummaryDetail), {games.isEmpty() ? tr(Str::BcKicker) : games}).toUTF8(), 6.0};
    return s;
}

// Where the shown toasts go: stacked at the top of the stage (under it the game pictures stay
// clear) or above the hint band of a page; in one game's fullscreen view, in the black margin beside
// the picture, the largest form that fits (full size, smaller, then narrow with the picture on top).
// Each toast is as tall as its words need. With no margin, unlocks are held (never over the
// picture) and summed up in one toast back on the stage; other toasts wait for it.
void HostApp::lay_out_toasts() {
    using app::toast::Kind;
    m_toast_at.clear();
    m_toast_level = {};
    m_toast_room = 0;
    const Handheld* sh = m_onboarding ? nullptr : solo();
    if (!sh && m_toasts.holding()) {
        // Back on the stage: one held unlock as it was, more summed up (and the celebrations among them).
        const int n = m_toasts.held_count();
        const size_t toasts = m_toasts.held.size() + (m_toasts.held_folded > 0 ? 1 : 0);
        m_toasts.release_held([&](int count) { return fullscreen_summary(count); });
        PV_LOG("toasts: %d unlock(s) held in fullscreen, back on the stage %s", n, toasts == 1 ? "as it was" : "summed up in one toast");
        m_toasts_held_logged = false;
    }
    // Their sizes in a form (the text keeps its floor; a toast with no such form is 0 wide).
    // `unlocks`: only the unlocks shown (not a summary), measured by themselves.
    auto sizes_at = [&](const app::toast::Level& lv, double room, bool unlocks = false) {
        const ScopedLayoutScale scale{lv.k};
        const ScopedToastForm form{form_of(lv, room)};
        std::vector<std::pair<double, double>> sizes;
        for (const app::toast::Toast& tt : m_toasts.shown) {
            if (unlocks && (tt.kind != Kind::Unlock || tt.summary)) continue;
            const String msg = u8(tt.message), det = u8(tt.detail);
            SizeF sz = tt.kind == Kind::Undo     ? action_toast_size(msg, tr(Str::Undo))
                       : tt.kind == Kind::Plain  ? toast_size(msg)
                       : tt.kind == Kind::Unlock ? moment_toast_size(moment_words(tt))
                                                 : link_toast_size(msg, det);
            if (lv.thin && (tt.kind != Kind::Unlock || tt.summary)) sz = {0, 0}; // only an unlock has a thin form
            sizes.push_back({sz.x, sz.y});
        }
        return sizes;
    };
    // The game pictures drawn now (in one game's fullscreen view, only that one).
    std::vector<app::toast::Box> avoid;
    for (const auto& h : m_hh) {
        if (sh && h.get() != sh) continue;
        const RectF& g = h->last_screen;
        const RectF& ga = h->last_gba_screen;
        if (g.w > 0) avoid.push_back({g.x, g.y, g.w, g.h});
        if (ga.w > 0) avoid.push_back({ga.x, ga.y, ga.w, ga.h});
    }
    const double W = page_w(), H = page_h(), gap = px(10);
    std::vector<app::toast::Box> at;
    std::vector<bool> placed;                                    // set when only some of them show
    std::vector<app::toast::Box> aligned(m_toasts.shown.size()); // their places, by index
    std::vector<std::pair<double, double>> sizes = sizes_at({}, 0);
    if (sh) {
        // Fullscreen: the black margin beside the picture, or none at all when even the narrow form
        // does not fit.
        const RectF scr = sh->last_screen;
        if (scr.w > 0) {
            app::toast::Box pic{scr.x, scr.y, scr.w, scr.h};
            if (m_toast_margin_px >= 0 && pic.x > m_toast_margin_px) {
                // Checks: a thinner margin than this screen leaves (the picture taken as wider).
                pic.w += 2 * (pic.x - m_toast_margin_px);
                pic.x = m_toast_margin_px;
            }
            const double narrow_least = app::toastlayout::kNarrowLeast * std::max(1.0, g_ui.display);
            // The form is worked out again only when the toasts, the page or the picture change.
            auto fit_for = [&](bool unlocks) -> const app::toast::MarginFit& {
                char nums[160];
                snprintf(nums, sizeof nums, "%d|%.1f,%.1f|%.4f,%.4f|%.1f,%.1f,%.1f,%.1f|", unlocks, W, H, g_ui.u, g_ui.display, pic.x, pic.y, pic.w, pic.h);
                std::string sig = nums;
                for (const auto& t : m_toasts.shown) sig += std::to_string(t.id) + (t.summary ? "s," : ",");
                FitMemo& memo = unlocks ? m_fit_unlocks : m_fit_all;
                if (memo.sig != sig) {
                    memo.sig = sig;
                    memo.fit = app::toast::margin_fit([&](const app::toast::Level& lv, double room) { return sizes_at(lv, room, unlocks); }, {0, 0, W, H},
                                                      pic, px(12), std::max(4.0, px(4)), narrow_least, px(app::toastlayout::kNarrowMost));
                }
                return memo.fit;
            };
            static const app::toast::MarginFit none;
            const app::toast::MarginFit& all = m_toasts.shown.empty() ? none : fit_for(false);
            if (all.ok) {
                sizes = sizes_at(all.level, all.room);
                at = app::toast::stack(sizes, all.inner.x + all.inner.w / 2, all.inner.y, 1, gap * all.level.k, avoid, all.inner);
                if (!at.empty()) {
                    m_toast_level = all.level;
                    m_toast_room = all.room;
                }
            }
            if (at.empty() && !m_toasts.shown.empty()) {
                // Not all of them fit (a plain or Undo toast has no narrow form): the unlocks alone, the
                // others wait for the stage (an Undo's offer still runs out).
                const app::toast::MarginFit& unl = fit_for(true);
                if (unl.ok) {
                    const auto usizes = sizes_at(unl.level, unl.room, true);
                    const auto uat = app::toast::stack(usizes, unl.inner.x + unl.inner.w / 2, unl.inner.y, 1, gap * unl.level.k, avoid, unl.inner);
                    if (!uat.empty()) {
                        m_toast_level = unl.level;
                        m_toast_room = unl.room;
                        placed = app::toast::placed_toasts(m_toasts.shown, false, true);
                        // Each unlock in turn takes the next place; past the column's end they wait.
                        size_t k = 0;
                        for (size_t i = 0; i < placed.size(); i++) {
                            if (!placed[i]) continue;
                            if (k < uat.size()) aligned[i] = uat[k++];
                            else placed[i] = false;
                        }
                    }
                }
            }
            // Held only when an unlock shown, measured by itself, finds no margin (a link or Undo
            // toast with no room never holds them). One queued this frame is measured next frame.
            const bool unlocks_fit = !at.empty() || fit_for(true).ok;
            if (at.empty() && !unlocks_fit && app::toast::hold_wanted(m_toasts.shown, unlocks_fit)) {
                // No margin holds them: the unlocks are held for the stage (the tab counts them).
                const auto wanted = sizes_at({app::toast::kMinMarginScale, true, true}, narrow_least, true);
                const int n = m_toasts.hold_unlocks();
                if (n > 0 || (m_toasts.holding() && !m_toasts_held_logged)) {
                    double w0 = 0, h0 = 0;
                    for (const auto& [sw, sh2] : wanted) w0 = std::max(w0, sw), h0 = std::max(h0, sh2);
                    PV_LOG("toasts: %d unlock(s) held while one game fills the screen with no margin (%d held in all; picture %.0f,%.0f,%.0fx%.0f, "
                           "widest band %.0f px, the narrow toast %.0fx%.0f needs %.0f px)",
                           n, m_toasts.held_count(), scr.x, scr.y, scr.w, scr.h, std::max(scr.x, W - scr.x - scr.w), w0, h0, narrow_least);
                    m_toasts_held_logged = true;
                }
            }
        }
    } else {
        // The stage (from the top) or a page (from above the hint band): as they are, else with the
        // words' column as wide as the page (fewer lines), so the first one always finds a place.
        const bool top = running() && !m_onboarding;
        const double first = top ? px(16) : m_onboarding ? H - px(46) : content_bottom() - px(16);
        for (const app::toast::Level& lv : app::toast::stage_levels()) {
            if (!(lv == app::toast::Level{})) sizes = sizes_at(lv, 0);
            at = app::toast::stack(sizes, W / 2, first, top ? 1 : -1, gap, avoid, {0, 0, W, H});
            if (!at.empty() || m_toasts.shown.empty()) {
                m_toast_level = lv;
                break;
            }
        }
        if (at.empty()) m_toast_level = {};
    }
    // Where each shown toast goes (an empty place: it waits).
    if (placed.empty()) {
        placed.assign(m_toasts.shown.size(), false);
        for (size_t i = 0; i < at.size() && i < placed.size(); i++) placed[i] = true, aligned[i] = at[i];
    }
    if (sh && m_toast_level.thin)
        for (size_t i = 0; i < placed.size() && i < m_toasts.shown.size(); i++)
            if (placed[i] && m_toasts.keep_for_stage(m_toasts.shown[i]))
                PV_LOG("toasts: an unlock shown thin in the fullscreen margin is kept for the stage, whole (%d kept)", m_toasts.held_count());
    m_toast_at.assign(m_toasts.shown.size(), RectF{});
    for (size_t i = 0; i < placed.size() && i < m_toast_at.size(); i++)
        if (placed[i]) m_toast_at[i] = RectF{aligned[i].x, aligned[i].y, aligned[i].w, aligned[i].h};
    m_toast_placed = placed;
    // For the checks: toasts that wait (no place clear of the game pictures, or no margin holds them).
    const bool waits = !m_toasts.shown.empty() && std::none_of(placed.begin(), placed.end(), [](bool b) { return b; });
    if (waits && !m_toast_wait_logged) {
        double w = 0, h = 0;
        for (const auto& [sw, sh2] : sizes) w = std::max(w, sw), h = std::max(h, sh2);
        std::string boxes;
        for (const auto& b : avoid) boxes += " " + std::to_string((int)b.x) + "," + std::to_string((int)b.y) + "," + std::to_string((int)b.w) + "x" + std::to_string((int)b.h);
        PV_LOG("toasts wait: %zu with no place (the largest %.0fx%.0f on a %.0fx%.0f page)%s; game pictures%s", m_toasts.shown.size(), w, h, W, H,
               sh ? " beside the fullscreen picture" : "", boxes.empty() ? " none" : boxes.c_str());
    }
    m_toast_wait_logged = waits;
}

RectF HostApp::undo_button_rect() const {
    for (size_t i = 0; i < m_toasts.shown.size() && i < m_toast_at.size(); i++) {
        const app::toast::Toast& tt = m_toasts.shown[i];
        if (tt.kind != app::toast::Kind::Undo || m_toast_at[i].w <= 0) continue;
        const RectF& r = m_toast_at[i];
        const ScopedLayoutScale scale{m_toast_level.k};
        return action_toast_button(u8(tt.message), tr(Str::Undo), Vec2{r.center().x, r.y});
    }
    return {};
}

RectF HostApp::summary_toast_rect() const {
    for (size_t i = 0; i < m_toasts.shown.size() && i < m_toast_at.size(); i++)
        if (m_toasts.shown[i].summary && m_toast_at[i].w > 0) return m_toast_at[i];
    return {};
}

void HostApp::draw_toast() {
    using app::toast::Kind;
    namespace mo = app::moments;
    bool undo_now = false; // the Undo pill pressed: undone once every toast of the frame is drawn
    bool open_now = false; // the fullscreen summary pressed: the panel opens once they are drawn
    const ScopedLayoutScale scale{m_toast_level.k};
    const ScopedToastForm form{form_of(m_toast_level, m_toast_room)};
    // Drawing clipped to a toast (the pin dropping in, the stars), where it shows on the page.
    auto clipped = [](const RectF& r, const auto& draw) {
        const Rect old = Graphics2D::GetScissorRect();
        const ScopedRenderStates2D clip{RasterizerState::SolidCullNoneScissor};
        const Mat3x2 m = Graphics2D::GetLocalTransform();
        Graphics2D::SetScissorRect(RectF{r.x + m._31, r.y + m._32, r.w, r.h}.asRect());
        draw();
        Graphics2D::SetScissorRect(old);
    };
    for (size_t i = 0; i < m_toasts.shown.size() && i < m_toast_at.size(); i++) {
        app::toast::Toast& tt = m_toasts.shown[i];
        const RectF& place = m_toast_at[i];
        if (place.w <= 0) continue; // it waits (a thin margin holds only the unlocks)
        const Vec2 top{place.center().x, place.y};
        // Checks: a moment pinned this frame shows (and is described) at once.
        if (m_toast_hold >= 0 && tt.kind == Kind::Unlock) tt.t = std::min(tt.len - 0.01, app::toast::kFadeIn + m_toast_hold);
        const double a = app::toast::alpha(tt);
        const String msg = u8(tt.message), det = u8(tt.detail);
        std::string phase;
        if (tt.kind == Kind::Undo && undo_acts()) {
            // "RED is now in Pokémon Red · Undo": the Undo pill answers a click, Ctrl+Z and Y. Under a
            // dialog the toast shows without it.
            const Feel& f = m_undo_feel;
            action_toast(msg, tr(Str::Undo), a, top, false, &f);
            if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
            if (f.fired) undo_now = true;
        } else if (tt.kind == Kind::Plain || tt.kind == Kind::Undo) {
            toast(msg, a, top);
        } else if (plays_moment(tt)) {
            // Its moment: the badge turns over to colour as its frame draws on, a light across a gold
            // frame, an upgrade's silver turning gold, the pin of a beaten game, the catch of a mastered one.
            const mo::Moment moment = (mo::Moment)tt.moment;
            const double mt = std::max(0.0, moment_t(tt));
            const mo::Look look = mo::look_at(moment, tt.hardcore, mt, g_ui.animations);
            phase = mo::phase_name(moment, tt.hardcore, mt, g_ui.animations);
            app::cheevos::Achievement b;
            b.badge = tt.badge;
            b.unlocked = true;
            b.hardcore = tt.hardcore;
            const RectF r = moment_toast(moment_words(tt), a, top, look.line, look.bar, [&](const RectF& pic, const RectF& whole) {
                draw_badge_moment(pic, b, look, tt.game);
                const Theme& th = T();
                // The pin and the stars scale with the picture (smaller in a narrow margin).
                const double q = pic.w / px(64);
                auto qx = [&](double v) { return px(v) * q; };
                if (look.pin >= 0) {
                    // The pin drops in at the top right corner and lands with the seat click.
                    clipped(whole, [&] {
                        const Vec2 rest{whole.x + whole.w - qx(36), whole.y + qx(34)};
                        const Vec2 head = rest.movedBy(0, -qx(48) * (1 - ease_out(look.pin)));
                        Line{head, head.movedBy(-qx(6), qx(18))}.draw(LineStyle::RoundCap, qx(3), th.toast_muted);
                        Circle{head.movedBy(qx(1), qx(3)), qx(10)}.draw(ColorF{0, 0, 0, 0.3});
                        Circle{head, qx(10)}.draw(th.accent);
                        Circle{head.movedBy(-qx(3), -qx(3)), qx(3)}.draw(ColorF{1, 1, 1, 0.7});
                    });
                }
                if (look.stars >= 0) {
                    // Six small stars out of the ball, inside the toast.
                    clipped(whole, [&] {
                        const double p = look.stars, d = pic.w * (0.5 + 0.8 * ease_out(p));
                        const RectF room = whole.stretched(-qx(8));
                        for (int s2 = 0; s2 < 6; s2++) {
                            const double ang = (-75.0 + s2 * 60.0) * Math::Pi / 180.0;
                            Vec2 c = pic.center() + Vec2{std::cos(ang), std::sin(ang)} * d;
                            c.x = std::clamp(c.x, room.x, room.x + room.w);
                            c.y = std::clamp(c.y, room.y, room.y + room.h);
                            Shape2D::Star(qx(8) * (1 - 0.4 * p), c, p * 1.5).draw(with_alpha(s2 % 2 ? th.focus : th.toast_ink, 1 - p));
                        }
                    });
                }
            });
            (void)r;
        } else if (tt.kind == Kind::Unlock) {
            // No badge to turn over (several in one, a summary, no list yet): a star.
            moment_toast(moment_words(tt), a, top, 0, 0, [](const RectF& pic, const RectF&) { unlock_star(pic); });
            if (tt.summary) {
                // Unlocks held in fullscreen, summed up: a press opens the panel.
                const Feel& f = m_summary_feel;
                if (f.hover > 0) place.rounded(moment_toast_layout(moment_words(tt)).corner).drawFrame(px(2), 0, with_alpha(T().toast_ink, 0.5 * f.hover * a));
                if (f.over) {
                    Cursor::RequestStyle(CursorStyle::Hand);
                    tooltip_offer(tipkey::kSummaryToast, place, tr(Str::RaFsSummaryTip), false);
                }
                if (f.fired) open_now = true;
            }
        } else {
            link_toast(msg, det, a, top);
        }
        if (tt.t >= app::toast::kFadeIn && !tt.logged) {
            // For the window checks: where it is, and that it never covers a game screen.
            tt.logged = true;
            std::string screens;
            bool covers = false;
            for (const auto& h : m_hh) {
                if (h->screen.w <= 0 || (solo() && h.get() != solo())) continue;
                char b[80];
                snprintf(b, sizeof b, " %.0f,%.0f,%.0fx%.0f", h->screen.x, h->screen.y, h->screen.w, h->screen.h);
                screens += b;
                covers = covers || place.intersects(h->screen);
            }
            const char* kind = tt.kind == Kind::Link             ? "link toast"
                               : tt.summary                      ? "achievement summary toast"
                               : tt.kind == Kind::Unlock && !tt.badge.empty() ? (tt.hardcore ? "achievement toast (hardcore, with its badge)" : "achievement toast (softcore, with its badge)")
                               : tt.kind == Kind::Unlock                      ? "achievement toast"
                                                                              : "toast";
            char size[256] = "";
            if (solo())
                snprintf(size, sizeof size, ", fullscreen margin at %.0f %% (%s form%s), text %.1f px", m_toast_level.k * 100,
                         m_toast_level.thin ? "thin" : m_toast_level.narrow ? "narrow" : "wide", m_toast_level.small_desc ? ", description smaller" : "", text_px(20));
            else if (!(m_toast_level == app::toast::Level{}))
                snprintf(size, sizeof size, ", %s", m_toast_level.terse ? "description left out" : "words in a wider column");
            if (tt.kind == Kind::Unlock) {
                // How its words show: whole (wrapped, never cut).
                const app::toastlayout::Layout l = moment_toast_layout(moment_words(tt));
                const size_t lines = std::max(l.title.lines.size(), l.title.lines2.size()) + l.desc.lines.size() + std::max(l.note.lines.size(), l.note.lines2.size());
                const size_t n = strlen(size);
                const bool dropped = m_toast_level.terse && !tt.description.empty();
                const bool thin = m_toast_level.thin && solo();
                snprintf(size + n, sizeof size - n, "; %zu line(s) of words%s, %s", lines, tt.description.empty() || dropped || thin ? "" : " with its description",
                         thin ? "title's start only, whole back on the stage" : dropped ? "DESCRIPTION LEFT OUT" : moment_toast_whole(moment_words(tt)) ? "all whole" : "WORDS CUT");
            }
            const std::string moment = tt.kind == Kind::Unlock && !tt.summary ? std::string("; moment ") + app::moments::moment_name((app::moments::Moment)tt.moment) : "";
            PV_LOG("%s '%s' at %.0f,%.0f,%.0fx%.0f (place %zu of %zu%s); game screens%s; %s%s%s", kind, tt.quiet ? "(not logged)" : tt.message.c_str(), place.x, place.y,
                   place.w, place.h, i + 1, m_toasts.shown.size(), size, screens.empty() ? " none" : screens.c_str(),
                   covers ? "COVERS A SCREEN" : "clear of every screen", moment.c_str(), solo() ? "; in fullscreen" : "");
        }
        if (m_toast_hold >= 0 && m_toast_hold != m_toast_hold_logged && !phase.empty() && i == 0) {
            // Checks: the moment pinned for a picture, and what it shows then.
            m_toast_hold_logged = m_toast_hold;
            PV_LOG("toast moment %s at %.0f ms: %s (%s)", app::moments::moment_name((app::moments::Moment)tt.moment), m_toast_hold * 1000,
                   phase.c_str(), g_ui.animations ? "animations on" : "animations off");
        }
    }
    if (undo_now) undo_last();
    if (open_now) open_badge_case("the fullscreen summary toast");
}

} // namespace pv::ui
