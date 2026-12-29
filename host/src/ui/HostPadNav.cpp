// Controllers in the host UI, the button hint bar, tooltips, Undo toasts, the quick mute and
// fullscreen.
#include <algorithm>
#include <iterator>
#include <set>

#include "../app/DolphinSession.hpp"
#include "../app/HostNav.hpp"
#include "../platform/Log.hpp"
#include "../platform/HostWindow.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"
#include "TipKeys.hpp"

namespace pv::ui {

namespace {

constexpr double kUndoToast = 6.0;

const char* button_name(app::nav::Button b) {
    static const char* names[] = {"up", "down", "left", "right", "a", "b", "lb", "rb", "menu", "x", "y", "view", "lt", "rt"};
    static_assert(std::size(names) == (size_t)app::nav::Button::Count, "a name for every button");
    const int i = (int)b;
    return i >= 0 && i < (int)app::nav::Button::Count ? names[i] : "?";
}

const char* use_name(app::nav::Use u) {
    switch (u) {
    case app::nav::Use::Host: return "moves the host UI";
    case app::nav::Use::Game: return "kept for the games";
    default: return "not used (window in the background or a button capture)";
    }
}

} // namespace

// ---------------------------------------------------------------------------
// controllers
// ---------------------------------------------------------------------------

app::nav::Gate HostApp::pad_gate() const {
    app::nav::Gate g;
    g.window_active = Window::GetState().focused;
    g.capturing = m_capture_row >= 0;
    // A game that runs alone holds its slot from its start (booting included) until its
    // window closes.
    for (const auto& h : m_hh) g.runtime_slots.push_back(fed(*h) ? -1 : h->controller_index);
    g.game_has_pad = game_has_pad();
    for (const auto& c : m_controllers)
        if (c.kind == app::ControllerKind::Generic) g.generic_connected = true;
    // Stadium: the controllers in its ports.
    const app::InputRouting r = routing();
    if (stadium() && r.pads_to_games)
        for (int key : stadium_ports())
            if (key >= 0) g.game_pads.push_back(key);
    g.menu_pad = m_menu_open ? m_menu_pad : -1;
    g.dialog = m_modal != Modal::None;
    return g;
}

bool HostApp::plays(int pad) const { return app::pad_plays(routing(), pad); }

// As the keyboard: the game has the keys, and its window is in front (or about to be).
app::feed::Place HostApp::pad_place() const {
    if (!game_has_keyboard()) return app::feed::Place::None; // no focused game to ask
    const Handheld& h = *m_hh[m_focus];
    return app::feed::place(true, m_host_has_game_keys, fed(h), gba_has_pad(h));
}

bool HostApp::gba_has_pad(const Handheld& h) const { return h.keys_on_gba && h.session && h.session->gba_window_shown(); }

int HostApp::places_to_play() const {
    int n = 0;
    for (const auto& h : m_hh)
        if (h->live()) n += h->session && h->session->gba_window_shown() ? 2 : 1;
    return n;
}

void HostApp::update_pad_feed() {
    if (m_test_pad_until > 0 && Scene::Time() >= m_test_pad_until) {
        platform::PadFeeder::test_hold({});
        m_test_trigger = false;
    }
    if (!m_feeder) return;
    platform::FeedPlan plan;
    if (const app::feed::Place at = pad_place(); at != app::feed::Place::None) {
        const Handheld& h = *m_hh[m_focus];
        const auto& g = m_games[h.game].game;
        const bool gba = at == app::feed::Place::Gba;
        plan.window = !h.session ? nullptr : gba ? h.session->gba_window() : h.session->game_window();
        plan.game = h.serial;
        if (gba) {
            const auto k = app::dolphin::gba_keys(h.session->keys());
            std::copy_n(k.begin(), 8, plan.keys.gb.begin());
            plan.keys.l = k[8], plan.keys.r = k[9];
            app::dolphin::SessionConfig c;
            c.keys = h.session->keys();
            plan.keys.guard = app::dolphin::pad_guard_key(c);
        } else if (h.session) plan.keys = app::feed::keys_for(h.session->keys(), g.gba() || g.mini(), !g.gba() && !g.mini() && !h.sgb);
        plan.bindings = m_cfg.bindings;
        for (const auto& c : m_controllers) {
            if (!plays(app::pad_key(c.kind, c.index))) continue;
            if (c.kind == app::ControllerKind::XInput) {
                plan.xinput.push_back(c.index);
            } else {
                const app::ControllerState st = controller_state(c.kind, c.index);
                plan.generic |= app::feed::buttons(m_cfg.bindings, c.kind, st.held, st.left_x, st.left_y, st.hat);
            }
        }
    }
    m_feeder->set(plan);
    const bool on = plan.window != nullptr;
    if (on != m_feed_was || (m_opts.data_dir && m_feeder->keys_sent() != m_feed_logged)) {
        PV_LOG("controller: %s (%u presses so far)", on ? m_hh[m_focus]->session->instance_id().c_str() : "no game has it", m_feeder->keys_sent());
        m_feed_was = on;
        m_feed_logged = m_feeder->keys_sent();
    }
}

int HostApp::next_open_game(int dir) const {
    // While one game is shown alone, only to games that can be shown so.
    std::vector<bool> live;
    for (const auto& h : m_hh) live.push_back(m_solo_serial ? showable(*h) : h->live());
    return app::nav::next_game(live, m_focus, dir);
}

// F1-F4 focus handheld 1-4 and give the keyboard (and the controller) back to the games; the key of
// the handheld that has it opens or closes its menu; a key with no handheld does nothing.
void HostApp::pick_handheld(int key) {
    const bool at_games = m_tab == Tab::Library && m_zone == Zone::Content && !m_dex_open && m_cart_menu < 0 && m_cable_menu == 0;
    const app::FkeyAction action = app::fkey_action(key, (int)m_hh.size(), m_focus, at_games);
    if (action == app::FkeyAction::None || m_hh[key]->off_t >= 0) return;
    if (m_solo_serial && key != solo_index()) {
        // One game shown alone: another game's key moves the view only to a game that can be shown.
        std::vector<bool> can;
        for (const auto& h : m_hh) can.push_back(showable(*h));
        if (app::solo_focus(solo_index(), key, can) != key) {
            PV_LOG("F%d: handheld %d cannot be shown alone now; the view stays", key + 1, key + 1);
            return;
        }
    }
    close_volume();
    close_dex();
    if (m_tab != Tab::Library) switch_tab(Tab::Library);
    m_zone = Zone::Content;
    close_handheld_menu();
    m_cable_menu = 0;
    m_cart_menu = -1;
    set_focus(key);
}

// --then-open hold-<button>[-<ms>]: controller 1 holds a button for the games (r3, l3, lb, a..., rt), 120 ms
// by default. Checks only (muted, own data root).
void HostApp::test_play(const std::string& what) {
    static const std::pair<const char*, int> names[] = {
        {"up", app::xi::DpadUp}, {"down", app::xi::DpadDown}, {"left", app::xi::DpadLeft}, {"right", app::xi::DpadRight},
        {"start", app::xi::Start}, {"back", app::xi::Back}, {"l3", app::xi::LThumb}, {"r3", app::xi::RThumb},
        {"lb", app::xi::LShoulder}, {"rb", app::xi::RShoulder}, {"a", app::xi::A}, {"b", app::xi::B}, {"x", app::xi::X}, {"y", app::xi::Y}};
    const std::string rest = what.substr(5);
    const size_t dash = rest.find('-');
    const std::string name = rest.substr(0, dash);
    const int ms = dash == std::string::npos ? 120 : std::atoi(rest.c_str() + dash + 1);
    for (const auto& [n, code] : names)
        if (name == n) {
            platform::PadFeeder::test_hold({code});
            m_test_pad_until = Scene::Time() + ms / 1000.0;
            m_controllers = detect_controllers();
            PV_LOG("--then-open %s: held for %d ms", what.c_str(), ms);
            return;
        }
    if (name == "rt") {
        m_test_trigger = true;
        m_test_pad_until = Scene::Time() + ms / 1000.0;
        m_controllers = detect_controllers();
        PV_LOG("--then-open %s: held for %d ms", what.c_str(), ms);
        return;
    }
    PV_LOG("--then-open %s: no such button", what.c_str());
}

// A handheld's menu is Poke Vault's own: A chooses and B goes back, as in its dialogs, whatever the
// buttons are in the game.
uint32 HostApp::menu_buttons(app::ControllerKind kind, int index) const {
    const app::ControllerState st = controller_state(kind, index);
    auto stick = app::nav::PadState{}.stick;
    return app::nav::dialog_gb_buttons(kind == app::ControllerKind::XInput
                                           ? app::nav::from_xinput(st.held, st.left_x, st.left_y, stick, st.left_trigger, st.right_trigger)
                                           : app::nav::from_generic(m_cfg.bindings, st.held, st.left_x, st.left_y, st.hat, stick));
}

void HostApp::update_pad_nav() {
    const app::nav::Gate gate = pad_gate();
    const double now = Scene::Time();
    // A dialog that opens: what is held then does nothing in it until released.
    const bool dialog_opened = (int)m_modal != m_pad_modal && m_modal != Modal::None;
    m_pad_modal = (int)m_modal;
    uint32 out = 0;
    std::vector<int> keys;
    for (const auto& c : m_controllers) {
        const int key = app::pad_key(c.kind, c.index);
        keys.push_back(key);
        const app::ControllerState st = controller_state(c.kind, c.index);
        app::nav::PadState& pad = m_pads[key];
        const uint32 held = c.kind == app::ControllerKind::XInput
                                ? app::nav::from_xinput(st.held, st.left_x, st.left_y, pad.stick, st.left_trigger, st.right_trigger)
                                : app::nav::from_generic(m_cfg.bindings, st.held, st.left_x, st.left_y, st.hat, pad.stick);
        const app::nav::Use use = app::nav::pad_use(gate, c.kind, c.index, key);
        if (pad.use != (int)use) {
            pad.use = (int)use;
            PV_LOG("controller %s: %s", c.name.toUTF8().c_str(), use_name(use));
        }
        if (dialog_opened) pad.repeat.hold_back(), pad.repeat.reset(held); // one pressed on this very frame too
        const uint32 pressed = app::nav::presses(pad, held, use == app::nav::Use::Host, now);
        if (pressed) {
            out |= pressed;
            g_ui.pad_last_kind = c.kind;
        }
    }
    app::nav::keep_connected(m_pads, keys);
    if (m_pad_injected) {
        m_pad_state_log = true;
        out |= m_pad_injected;
        g_ui.pad_last_kind = app::ControllerKind::XInput;
        m_pad_injected = 0;
    }
    g_ui.pad_nav = out;
}

// --then-open pad-<n>-<button>: a press of that button on XInput controller n (1-4), judged by the
// same rule as a real press made while the window is in front. Checks only (muted, own data root).
bool HostApp::inject_pad(const std::string& what) {
    const int n = what.size() > 6 ? what[4] - '0' : 0;
    const std::string name = what.size() > 6 ? what.substr(6) : std::string();
    int button = -1;
    for (int i = 0; i < (int)app::nav::Button::Count; i++)
        if (name == button_name((app::nav::Button)i)) button = i;
    if (n < 1 || n > 4 || what[5] != '-' || button < 0) {
        PV_LOG("--then-open %s: not pad-<1-4>-<up|down|left|right|a|b|lb|rb|menu|x|y|view|lt|rt>", what.c_str());
        return false;
    }
    app::nav::Gate g = pad_gate();
    g.window_active = true;
    const int slot = n - 1;
    const app::nav::Use use = app::nav::pad_use(g, app::ControllerKind::XInput, slot, app::pad_key(app::ControllerKind::XInput, slot));
    if (use == app::nav::Use::Host) m_pad_injected |= app::nav::bit((app::nav::Button)button);
    PV_LOG("--then-open %s: controller %d %s: %s", what.c_str(), n, name.c_str(),
           use == app::nav::Use::Host ? "host UI" : "not for the host UI, a running game reads that controller");
    return use == app::nav::Use::Host;
}

void HostApp::log_pad_state() {
    static const char* tabs[] = {"library", "saves", "settings"};
    static const char* zones[] = {"content", "tabs", "row", "frame"};
    std::string carts;
    for (const auto& g : m_games)
        if (g.game.handheld()) carts += " " + g.game.id + "=" + m_library->cartridge_save(g.game.id);
    const std::string set_at = std::string(app::settings::category_id(m_set_nav.category)) +
                               (m_set_nav.in_pane ? " row " + std::to_string(m_set_nav.row) : std::string(" column"));
    PV_LOG("host UI: tab %s, zone %s, tab focus %d, Pokedex %s, dialog %d, theme %s, settings %s, saves row %d col %d, "
           "selected %s, games %zu, saves of the selected cart %zu;%s; frame focus %d",
           tabs[(int)m_tab], zones[(int)m_zone], m_tab_focus, m_dex_open ? "open" : "closed", (int)m_modal, m_cfg.theme.c_str(),
           set_at.c_str(), m_sv_row, m_sv_col,
           m_selected >= 0 && m_selected < (int)m_games.size() ? m_games[m_selected].game.id.c_str() : "none", m_hh.size(),
           m_selected >= 0 && m_selected < (int)m_games.size() ? m_library->saves_for_game(m_games[m_selected].game.id).size() : 0,
           carts.c_str(), m_frame_focus);
}

// ---------------------------------------------------------------------------
// window and sounds
// ---------------------------------------------------------------------------

void HostApp::toggle_fullscreen() {
    const bool on = !Window::GetState().fullscreen;
    void* w = s3d::Platform::Windows::Window::GetHWND();
    // Fullscreen has no title strip and no frame; the strip comes back with the window. The window
    // procedure is told first, both ways (going on, it notes whether the window was maximised),
    // and then what the engine really did.
    platform::frame::set_fullscreen(w, on);
    Window::SetFullscreen(on);
    const bool now = Window::GetState().fullscreen;
    if (now != on) platform::frame::set_fullscreen(w, now);
    if (!now) {
        // The smallest window again, and maximised again if it was (on the next frames, once the
        // engine has put the window back).
        const app::frame::Size min = app::frame::min_inside(platform::frame::dpi(w));
        Window::SetMinimumFrameBufferSize(Size{min.w, min.h});
        if (platform::frame::maximized_before_fullscreen() && on == now) m_remax_until = Scene::Time() + 3.0;
    }
    PV_LOG("fullscreen %s (style %08lx)%s", now ? "on (borderless)" : "off", platform::frame::style(w),
           now != on ? ": the window did not change" : "");
}

void HostApp::toggle_ui_sounds() {
    m_cfg.ui_sounds = !m_cfg.ui_sounds;
    apply_theme_and_sound_prefs();
    save_config();
    PV_LOG("UI sounds %s", m_cfg.ui_sounds ? "on" : "off");
    show_toast(tr(m_cfg.ui_sounds ? Str::UiSoundsOnToast : Str::UiSoundsOffToast));
    g_ui.play(Sfx::Tick);
}

// The quick mute in the top bar: a speaker, with waves while the UI sounds are on.
RectF HostApp::draw_quick_mute(double right, double cy) {
    const Theme& t = T();
    const double d = px(44);
    const RectF r{right - d, cy - d / 2, d, d};
    note_clickable(r);
    const Feel f = feel(tipkey::kQuickMute, r.mouseOver());
    const RoundRect rr = r.rounded(d / 2);
    rr.draw(ColorF{1, 0.08});
    draw_feel(rr, f, true);
    const Vec2 c = r.center() - Vec2{px(3), 0};
    const double s = px(1);
    const ColorF ink = t.band_ink;
    RectF{c.x - 9 * s, c.y - 4.5 * s, 6 * s, 9 * s}.draw(ink);
    Quad{Vec2{c.x - 3.5 * s, c.y - 4.5 * s}, Vec2{c.x + 3 * s, c.y - 10 * s}, Vec2{c.x + 3 * s, c.y + 10 * s},
         Vec2{c.x - 3.5 * s, c.y + 4.5 * s}}
        .draw(ink);
    if (m_cfg.ui_sounds) {
        Circle{c + Vec2{3 * s, 0}, 6 * s}.drawArc(45_deg, 90_deg, 1.8 * s, 0, ink);
        Circle{c + Vec2{3 * s, 0}, 11 * s}.drawArc(45_deg, 90_deg, 1.8 * s, 0, ink);
    } else {
        Line{c.x + 7 * s, c.y - 5 * s, c.x + 15 * s, c.y + 5 * s}.draw(2 * s, ink);
        Line{c.x + 7 * s, c.y + 5 * s, c.x + 15 * s, c.y - 5 * s}.draw(2 * s, ink);
    }
    if (f.over) {
        Cursor::RequestStyle(CursorStyle::Hand);
        tooltip_offer(tipkey::kQuickMute, r, tr(m_cfg.ui_sounds ? Str::TipSoundsOn : Str::TipSoundsOff), false);
    }
    if (f.fired) toggle_ui_sounds();
    return r;
}

// ---------------------------------------------------------------------------
// undo
// ---------------------------------------------------------------------------

void HostApp::show_undo_toast(const String& s, UndoKind kind, const std::string& game_id, const std::string& save_id,
                              const std::string& previous, const std::filesystem::path& backup) {
    m_undo_toast = m_toasts.show({0, app::toast::Kind::Undo, s.toUTF8(), {}, kUndoToast});
    m_undo = kind;
    m_undo_game = game_id;
    m_undo_save = save_id;
    m_undo_previous = previous;
    m_undo_backup = backup;
    PV_LOG("toast '%s' offers Undo for %.0f s", s.toUTF8().c_str(), kUndoToast);
}

bool HostApp::undo_offered() const {
    if (m_undo == UndoKind::None || !m_toasts.undo()) return false;
    // A swap is taken back only while the cartridge still holds the save the toast names and the
    // one before is still there.
    if (m_undo == UndoKind::Swap) return m_library->swap_undoable(m_undo_game, m_undo_save, m_undo_previous);
    const auto rec = m_library->record(m_undo_save);
    return rec && rec->deleted;
}

bool HostApp::undo_acts() const { return undo_offered() && m_modal == Modal::None; }

double HostApp::toast_alpha() const {
    const app::toast::Toast* u = m_toasts.undo();
    return u ? app::toast::alpha(*u) : 0.0;
}

void HostApp::undo_last() {
    if (!undo_acts()) {
        if (m_undo != UndoKind::None && m_toasts.undo() && m_modal == Modal::None) {
            PV_LOG("undo dropped: the change can no longer be taken back");
            m_undo = UndoKind::None;
        }
        return;
    }
    const UndoKind kind = std::exchange(m_undo, UndoKind::None);
    m_toasts.drop(std::exchange(m_undo_toast, 0));
    std::string err;
    app::SaveEdit r = app::SaveEdit::NoSuchSave;
    if (kind == UndoKind::Swap) {
        r = m_library->swap(m_undo_game, m_undo_previous);
        if (r == app::SaveEdit::Ok) {
            const int gi = game_index(m_undo_game);
            show_toast(tr(Str::SvUndoneSwap)
                           .replaced(U"{0}", save_name(summary(m_undo_previous)))
                           .replaced(U"{1}", gi >= 0 ? u8(m_games[gi].game.title) : u8(m_undo_game)));
            m_sv_focus_save = m_undo_previous;
        }
    } else if (kind == UndoKind::Delete) {
        r = m_library->undelete(m_undo_save, m_undo_backup, &err);
        if (r == app::SaveEdit::Ok) {
            show_toast(fill(tr(Str::SvUndoneDelete), save_name(summary(m_undo_save))));
            m_sv_focus_save = m_undo_save;
        }
    }
    PV_LOG("undo of the %s of '%s': %s", kind == UndoKind::Swap ? "swap" : "deletion",
           (kind == UndoKind::Swap ? m_undo_previous : m_undo_save).c_str(), r == app::SaveEdit::Ok ? "done" : "refused");
    if (r == app::SaveEdit::Ok) g_ui.play(Sfx::Seat);
    else saves_edit_failed(r, err);
}

// ---------------------------------------------------------------------------
// hint bar and tooltips
// ---------------------------------------------------------------------------

void HostApp::draw_hint_bar() {
    // One game shown alone: only the view's own hint (Esc / the menu button), drawn beside the picture.
    if (m_solo_serial) {
        m_hint_drawn = RectF{0, 0, 0, 0};
        if (m_opts.data_dir && m_hint_logged != 0) {
            m_hint_logged = 0;
            PV_LOG("hint bar: none (one game fullscreen)");
        }
        return;
    }
    using B = app::nav::Button;
    app::nav::HintPage page;
    page.onboarding = m_onboarding;
    page.transfer_pak = m_modal == Modal::TransferPak;
    page.modal = m_modal != Modal::None;
    page.card = m_modal == Modal::TrainerCard;
    page.card_games = page.card && m_ra.has_value();
    page.dex = m_dex_open;
    page.dex_sections = m_dex_open && m_dexv.sections.size() > 1;
    page.stage = running() && m_tab == Tab::Library;
    page.row = page.stage && m_zone == Zone::Row && !m_shelf_tabs.empty() && page_has_keys();
    // The host has the keys on the stage (the tabs, the top row without shelves): F1-F4 and Esc.
    page.host_keys = page.stage && page_has_keys() && !game_has_keyboard() && !m_menu_open && m_cart_menu < 0 &&
                     m_cable_menu == 0 && !m_volume_serial && (m_zone == Zone::Tabs || m_zone == Zone::Row);
    page.shelf = m_tab == Tab::Library && !running() && !m_games.empty();
    page.shelves = page.shelf && m_zone == Zone::Content && m_detail_focus == -2 && !m_shelf_tabs.empty();
    page.boards = page.shelf && m_zone == Zone::Content && m_detail_focus == -1 && !m_shelf_tabs.empty();
    page.manage = m_selected >= 0 && m_selected < (int)m_games.size() && m_games[m_selected].game.handheld();
    page.detail_line = page.shelf && m_zone == Zone::Content && m_detail_focus == app::nav::kDetailLine && page_has_keys();
    page.undo = undo_acts();
    page.frame = m_zone == Zone::Frame && frame_shown() && page_has_keys();
    page.badges = bc_panel_keys();
    page.badges_docked = page.badges && bc_docked();
    page.badges_beside = page.badges && m_bc_beside;
    const bool on_page = m_zone == Zone::Content && m_tab != Tab::Library && !m_dex_open && m_modal == Modal::None; // Saves or Settings
    page.settings = on_page && m_tab == Tab::Settings && m_edit == Edit::None && m_capture_row < 0;
    page.settings_pane = page.settings && m_set_nav.in_pane;
    page.saves = on_page && m_tab == Tab::Saves && !m_games.empty();
    page.saves_chips = page.saves && m_sv_chips.size() > 1;
    const app::nav::HintDevice device = g_ui.hint_device;
    std::vector<app::nav::HintItem> items = app::nav::one_per_key(app::nav::hint_items(page), device);
    auto key = [&](B b) -> String {
        switch (b) {
        case B::Confirm: return tr(Str::KeyEnter);
        case B::Back:
        case B::Menu: return tr(Str::KeyEsc);
        case B::Undo: return page.badges && !page.undo ? String(U"F5") : tr(Str::KeyCtrl) + U"+Z";
        case B::Down: return tr(Str::BtnDown);
        case B::Count: return page.badges || page.saves ? tr(Str::KeyAtoZ) : tr(Str::KeyF1F4);
        case B::View: return tr(Str::KeyCtrl) + U"+A";
        case B::Right: return page.badges ? String(U"→") : String();
        case B::TabNext: return page.badges || page.card || page.dex ? tr(Str::KeyTab) : String(); // Shift+Tab steps back
        default: return U"";
        }
    };
    auto pad = [&](B b) -> String {
        if (b == B::Count) return String(); // no controller button chooses a game
        if (device == app::nav::HintDevice::XInput) {
            if (b == B::TabNext) return tr(Str::PadLbRb);
            const int code = app::nav::xinput_code(b);
            return code < 0 ? String() : pad_label(app::ControllerKind::XInput, code);
        }
        const int code = app::nav::generic_code(m_cfg.bindings, b);
        return code < 0 ? String() : pad_label(app::ControllerKind::Generic, code);
    };
    auto label = [&](app::nav::HintLabel l) {
        using L = app::nav::HintLabel;
        switch (l) {
        case L::Play: return tr(Str::HintPlay);
        case L::Choose: return tr(Str::HintChoose);
        case L::Back: return tr(Str::HintBack);
        case L::Close: return tr(Str::HintClose);
        case L::Tabs: return tr(Str::HintTabs);
        case L::Menu: return tr(Str::HintMenu);
        case L::Manage: return tr(Str::HintManage);
        case L::Filter: return tr(Str::HintFilter);
        case L::Scroll: return tr(Str::HintScroll);
        case L::Shelves: return tr(Str::HintShelves);
        case L::ChangeTab: return tr(Str::HintChangeTab);
        case L::ChooseGame: return tr(Str::HintChooseGame);
        case L::ToGame: return tr(Str::HintToGame);
        case L::Expand: return tr(Str::HintExpand);
        case L::Show: return tr(Str::HintShow);
        case L::Sort: return tr(Str::HintSort);
        case L::Refresh: return tr(Str::HintRefresh);
        case L::Shelf: return tr(Str::HintShelf);
        case L::Achievements: return tr(Str::BcMenuItem);
        case L::TypeJump: return tr(Str::HintTypeJump);
        case L::Section: return tr(Str::HintSection);
        case L::Generation: return tr(Str::HintGeneration);
        case L::OpenGame: return tr(Str::HintOpenGame);
        case L::Category: return tr(Str::HintCategory);
        default: return tr(Str::HintUndo);
        }
    };
    std::vector<Hint> h;
    for (const auto& it : items) h.push_back({key(it.button), pad(it.button), label(it.label)});
    // On the stage the bar has no band of its own: it shows only where it is clear of every game picture.
    bool hidden = false;
    // Over a scrim (a dialog, the Trainer Card, the Pokédex) the bar gets a surface pill behind it.
    const bool backed = page.modal || page.card || page.dex;
    if (page.stage && !h.empty()) {
        const RectF bar = hint_bar(h, true).stretched(px(backed ? 12 : 6)); // the pill reaches 12 px out
        for (const auto& hh : m_hh)
            if (hh->screen.w > 0 && hh->screen.intersects(bar)) hidden = true;
        if (hidden) items.clear();
    }
    if (m_opts.data_dir) { // for the checks: what the bar lists, when that changes
        uint64 key_now = 1;
        std::string list;
        for (const auto& it : items) {
            key_now = key_now * 32 + (uint64)it.label + 1;
            list += (list.empty() ? "" : ", ") + std::string(app::nav::hint_label_name(it.label));
        }
        if (hidden) key_now = 2;
        if (key_now != m_hint_logged) {
            m_hint_logged = key_now;
            if (hidden) PV_LOG("hint bar: none (it would cover a game screen)");
            else if (list.empty()) PV_LOG("hint bar: none");
            else {
                const RectF r = hint_bar(h, true);
                PV_LOG("hint bar: %s (at %.0f,%.0f,%.0fx%.0f in a band of %.0f from y %.0f)", list.c_str(), r.x, r.y, r.w, r.h, hint_band_h(),
                       page_h() - hint_band_h());
            }
        }
    }
    if (items.empty()) {
        m_hint_drawn = RectF{0, 0, 0, 0};
        return;
    }
    m_hint_drawn = hint_bar(h, false, backed);
}

void HostApp::draw_tooltips() {
    std::vector<RectF> avoid;
    for (const auto& h : m_hh)
        if (h->screen.w > 0) avoid.push_back(h->screen);
    const bool shown = draw_tooltip(avoid);
    // The tip beside a handheld shows the first three times only: a showing counts when it ends,
    // so the third stays as long as the pointer does.
    const bool shell = shown && tipkey::same_kind(g_ui.tip_clock.key, tipkey::kShell);
    if (shell && !m_shell_tip_showing) PV_LOG("handheld tip shown (%d of 3 before)", m_cfg.shell_tips);
    if (m_shell_tip_showing && !shell) {
        m_cfg.shell_tips = std::min(3, m_cfg.shell_tips + 1);
        m_save_config_later = true; // not while drawing
        PV_LOG("handheld tip counted (%d of 3)", m_cfg.shell_tips);
    }
    m_shell_tip_showing = shell;
}

} // namespace pv::ui
