#include "HostApp.hpp"

#include "../app/Catalogue.hpp"
#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "Strings.hpp"

namespace pv::ui {

using platform::path_from_utf8;
using platform::path_utf8;

namespace {

constexpr double kSeat = 0.18;     // cart slides into the slot / handheld rises
constexpr double kPowerOn = 0.22;  // bright line opens to the full screen
constexpr double kCollapse = 0.24; // shelf shrinks into the top row
constexpr double kPowerOff = 0.20; // screen shrinks to a line
constexpr double kDrop = 0.18;     // handheld leaves, cart flies back
constexpr double kToast = 2.6;

String u8(const std::string& s) { return Unicode::FromUTF8(s); }

// Fills the single "{}" of a string-table pattern.
String fill(const String& pattern, const String& arg) { return pattern.replaced(U"{}", arg); }

// Integer Game Boy scale: 3x, falling back to 2x below about 960 px of height.
int gb_scale() {
    const int h = Scene::Height();
    if (h < 960) return 2;
    return 3 * std::max(1, h / 1080);
}

double approach(double v, double target, double rate) {
    const double d = target - v;
    const double step = rate * Scene::DeltaTime();
    if (std::abs(d) <= step) return target;
    return v + (d > 0 ? step : -step);
}

} // namespace

HostApp::HostApp(StartupOptions opts) : m_opts(std::move(opts)) {
    m_paths = m_opts.data_dir ? app::DataPaths{*m_opts.data_dir} : app::DataPaths::standard();
}

HostApp::~HostApp() = default;

void HostApp::init() {
    std::string err;
    m_onboarding = !app::load_config(m_paths.config(), &m_cfg, &err);
    if (!err.empty()) PV_LOG("%s (defaults used)", err.c_str());
    if (!m_cfg.saves_dir.empty()) m_paths.saves_dir = path_from_utf8(m_cfg.saves_dir);
    m_library = std::make_unique<app::SaveLibrary>(m_paths);
    err.clear();
    auto quarantined = m_library->load(&err);
    if (!err.empty()) PV_LOG("%s", err.c_str());
    load_games();
    apply_theme_and_sound_prefs();
    m_controllers = detect_controllers();
    if (!quarantined.empty())
        show_toast(fill(tr(Str::StartupSetAside), Format(quarantined.size())));
    if (m_onboarding) {
        m_onboard_t = 0;
        g_ui.play(Sfx::Chime);
    } else if (!m_opts.autoplay.empty()) {
        int i = game_index(m_opts.autoplay);
        if (i >= 0) start_game(i);
        else PV_LOG("--play %s: no such installed game", m_opts.autoplay.c_str());
    }
}

std::filesystem::path HostApp::install_root() const {
    if (!m_cfg.install_root.empty()) return path_from_utf8(m_cfg.install_root);
    return platform::exe_dir() / "games";
}

void HostApp::load_games() {
    std::filesystem::path catalog_path = platform::exe_dir() / "games.json";
    std::string err;
    auto catalog = app::parse_games_json(platform::read_text(catalog_path), &err);
    if (!err.empty()) PV_LOG("catalogue %s: %s", path_utf8(catalog_path).c_str(), err.c_str());
    auto scan = app::scan_install_root(install_root(), catalog);
    for (auto& s : scan.skipped) PV_LOG("skipped game folder %s", s.c_str());
    m_games = std::move(scan.games);
    PV_LOG("%zu installed game(s) under %s", m_games.size(), path_utf8(install_root()).c_str());
    m_library->set_installed(m_games);
    m_lift.assign(m_games.size(), 0.0);
    m_selected = std::clamp(m_selected, 0, std::max(0, (int)m_games.size() - 1));
}

int HostApp::game_index(const std::string& id) const {
    for (size_t i = 0; i < m_games.size(); i++)
        if (m_games[i].game.id == id) return (int)i;
    return -1;
}

void HostApp::apply_theme_and_sound_prefs() {
    g_ui.t = &theme_by_id(u8(m_cfg.theme));
    g_ui.animations = m_cfg.animations;
    g_ui.sounds = m_cfg.ui_sounds;
    g_ui.ui_volume = m_cfg.ui_volume / 100.0;
}

void HostApp::save_config() {
    std::string err;
    if (!app::save_config(m_paths.config(), m_cfg, &err)) PV_LOG("cannot save config.json: %s", err.c_str());
}

void HostApp::show_toast(const String& s) {
    m_toast = s;
    m_toast_t = 0;
}

void HostApp::switch_tab(Tab t) {
    if (m_tab != t) {
        m_tab = t;
        m_tab_t = 0;
        g_ui.play(Sfx::Tick);
    }
    m_edit = Edit::None;
    m_capture_row = -1;
    m_menu_open = false;
    m_zone = Zone::Content;
}

RectF HostApp::content_area() const {
    const double top = running() ? px(124) : px(72);
    return RectF{0, top, (double)Scene::Width(), Scene::Height() - top};
}

bool HostApp::game_has_keyboard() const {
    if (!m_session || m_off_t >= 0) return false;
    auto ph = m_session->phase();
    if (ph != app::SessionPhase::Booting && ph != app::SessionPhase::Running) return false;
    return m_tab == Tab::Library && m_zone == Zone::Content && m_modal == Modal::None && !m_menu_open;
}

// ---------------------------------------------------------------------------
// frame
// ---------------------------------------------------------------------------

void HostApp::update_layout() {
    const double w = Scene::Width(), h = Scene::Height();
    g_ui.u = std::clamp(std::min(w / 1920.0, h / 1080.0), 2.0 / 3.0, 3.0);
}

void HostApp::frame() {
    const double dt = Scene::DeltaTime();
    g_ui.mouse_consumed = false;
    update_layout();
    m_tab_t += dt;
    m_modal_t += dt;
    m_menu_t += dt;
    if (m_toast_t >= 0) {
        m_toast_t += dt;
        if (m_toast_t > kToast) m_toast_t = -1;
    }
    if (m_copied_t >= 0) m_copied_t += dt;
    if (m_set_message_t >= 0) m_set_message_t += dt;
    m_controllers_t += dt;
    if (m_controllers_t < 0 || m_controllers_t > 1.0) {
        m_controllers = detect_controllers();
        m_controllers_t = 0;
    }

    draw_background(Scene::Rect());

    if (m_onboarding) {
        draw_onboarding();
        draw_toast();
        return;
    }

    update_session();
    handle_global_keys();
    forward_input();

    if (m_modal != Modal::None) g_ui.mouse_consumed = true;

    const bool stage = running();
    if (!stage || m_tab != Tab::Library) {
        switch (m_tab) {
        case Tab::Library: draw_library(); break;
        case Tab::Saves: draw_saves(); break;
        case Tab::Settings: draw_settings(); break;
        }
    } else {
        draw_stage();
    }
    if (stage) {
        // The top row slides in while the shelf collapses, and back out on power off.
        double reveal = ease_out(g_ui.dur(kCollapse) > 0 ? m_play_t / kCollapse : 1.0);
        if (m_off_t >= 0) {
            const double back = (m_off_t - kPowerOff) / kDrop;
            reveal = std::min(reveal, 1.0 - ease_out(g_ui.animations ? back : 1.0));
        }
        if (m_tab != Tab::Library) reveal = 1.0;
        if (reveal < 1.0) draw_top_bar();
        draw_top_row(reveal);
    } else {
        draw_top_bar();
    }
    pokedex_dock(0, 151);
    draw_toast();

    g_ui.mouse_consumed = false;
    draw_modal();
}

void HostApp::shutdown() {
    m_closing = true;
    if (m_session) {
        PV_LOG("window closing: turning %s off", m_session->instance_id().c_str());
        m_session->shutdown(1800);
        auto o = m_session->outcome();
        PV_LOG("window closing: game off (%s)", o && o->committed ? "save committed" : "no commit");
        m_session.reset();
    }
}

// ---------------------------------------------------------------------------
// session
// ---------------------------------------------------------------------------

void HostApp::start_game(int index) {
    if (index < 0 || index >= (int)m_games.size() || m_session) return;
    const app::InstalledGame& g = m_games[index];
    if (g.game.platform != "gb") {
        show_toast(tr(Str::PlayN64Later));
        return;
    }
    app::SessionSettings s;
    s.game = g;
    s.save_id = m_library->cartridge_save(g.game.id);
    s.volume = m_cfg.game_volume;
    s.muted = m_cfg.game_volume == 0;
    s.log_frame_hash_at = m_opts.log_frame_hash_at;
    m_session = std::make_unique<app::Session>(*m_library, s);
    m_session->start();
    m_session_game = index;
    m_have_frame = false;
    m_frame_seq = 0;
    m_play_t = 0;
    m_off_t = -1;
    m_seat_played = m_power_played = false;
    m_tab = Tab::Library;
    m_zone = Zone::Content;
    m_menu_open = false;
    PV_LOG("Play: %s (save %s)", g.game.id.c_str(), s.save_id.c_str());
}

void HostApp::request_turn_off() {
    if (!m_session || m_off_t >= 0) return;
    m_menu_open = false;
    if (m_session->turn_off_requested()) {
        // A second Turn off while the game is still saving: warn first.
        m_modal = Modal::MidSave;
        m_modal_t = 0;
        m_modal_focus = 0;
        g_ui.play(Sfx::Prompt);
        return;
    }
    m_session->request_turn_off();
    g_ui.play(Sfx::Tick);
}

void HostApp::update_session() {
    if (!m_session) return;
    const double dt = Scene::DeltaTime();
    m_play_t += dt;
    if (!m_seat_played && m_play_t >= g_ui.dur(kSeat)) {
        g_ui.play(Sfx::Seat);
        m_seat_played = true;
    }
    if (!m_power_played && m_play_t >= g_ui.dur(kSeat) + 0.05) {
        g_ui.play(Sfx::PowerOn);
        m_power_played = true;
    }
    if (m_session->take_frame(m_frame, m_frame_seq)) {
        if (m_screen_img.width() != (int32)m_frame.width || m_screen_img.height() != (int32)m_frame.height) {
            m_screen_img = Image{(size_t)m_frame.width, (size_t)m_frame.height};
            std::memcpy(m_screen_img.data(), m_frame.rgba.data(), m_frame.rgba.size());
            m_screen_tex = DynamicTexture{m_screen_img};
        } else {
            std::memcpy(m_screen_img.data(), m_frame.rgba.data(), m_frame.rgba.size());
            m_screen_tex.fill(m_screen_img);
        }
        m_frame_seq = m_frame.sequence;
        m_have_frame = true;
    }
    // Only one game runs, and it always has focus: it is the audible one.
    m_session->set_volume(m_cfg.game_volume, m_cfg.game_volume == 0);

    if (m_session->finished() && m_off_t < 0) {
        m_ended = m_session->outcome();
        m_off_t = 0;
        m_menu_open = false;
        if (m_modal == Modal::MidSave) m_modal = Modal::None;
        g_ui.play(Sfx::PowerOff);
    }
    if (m_off_t >= 0) {
        m_off_t += dt;
        if (m_off_t >= g_ui.dur(kPowerOff + kDrop)) {
            if (m_ended && m_ended->end != app::SessionEnd::TurnedOff) open_error(*m_ended);
            else if (m_ended && !m_ended->backup_error.empty()) show_toast(tr(Str::BackupFailedToast));
            m_session.reset();
            m_session_game = -1;
            m_have_frame = false;
            m_off_t = -1;
            m_tab_t = 0;
            m_ended.reset();
        }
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
    case P::SpawnFailed: lines << fill(tr(Str::ProbSpawn), tech); break;
    case P::NoConnect: lines << fill(tr(Str::ProbNoConnect), tech); break;
    case P::HandshakeFailed: lines << fill(tr(Str::ProbHandshake), tech); break;
    case P::GameError: lines << tr(Str::ProbGameError); break;
    case P::Exited: lines << tr(Str::ProbExited); break;
    case P::PipeClosed: lines << tr(Str::ProbPipeClosed); break;
    case P::NoHeartbeat: lines << tr(Str::ProbNoHeartbeat); break;
    case P::NoPicture: lines << tr(Str::ProbNoPicture); break;
    case P::ExitFailed: lines << tr(Str::ProbExitFailed); break;
    }
    if (o.game_error != 0)
        lines << fill(tr(Str::DetGameError), Format(o.game_error) + U" " + u8(o.game_error_text));
    if (o.has_exit_code) lines << fill(tr(Str::DetExitCode), exit_code_label(o.exit_code));
    if (!o.commit_error.empty()) lines << fill(tr(Str::DetCommit), u8(o.commit_error));
    if (!o.backup_error.empty()) lines << fill(tr(Str::DetBackup), u8(o.backup_error));
    if (!o.quarantined.empty()) lines << fill(tr(Str::DetSetAside), u8(path_utf8(o.quarantined)));
    else if (!o.quarantine_error.empty()) lines << fill(tr(Str::DetSetAsideFailed), u8(o.quarantine_error));
    if (!o.game_log.empty()) lines << fill(tr(Str::DetGameLog), u8(path_utf8(o.game_log)));
    return lines.join(U"\n", U"", U"");
}

void HostApp::open_error(const app::SessionOutcome& o) {
    const String game = m_session_game >= 0 && m_session_game < (int)m_games.size()
                            ? u8(m_games[m_session_game].game.title)
                            : tr(Str::TheGame);
    switch (o.end) {
    case app::SessionEnd::BootFailed:
        m_err_title = fill(tr(Str::BootFailedTitle), game);
        m_err_body = o.rom_problem
                         ? tr(Str::RomMissingBody)
                         : tr(Str::BootFailedBody);
        break;
    case app::SessionEnd::Crashed:
        m_err_title = fill(tr(Str::CrashedTitle), game);
        m_err_body = tr(Str::CrashedBody);
        break;
    default:
        m_err_title = fill(tr(Str::ForcedOffTitle), game);
        m_err_body = o.commit_error.empty() ? tr(Str::ForcedOffBody) : tr(Str::CommitFailedBody);
        break;
    }
    m_err_details = outcome_details(o);
    m_err_expanded = false;
    m_modal = Modal::Error;
    m_modal_t = 0;
    m_modal_focus = 0;
    m_copied_t = -1;
    g_ui.play(Sfx::Prompt); // every dialog opens with the soft prompt tone
}

void HostApp::open_notice(const String& kicker, const String& title, const String& body) {
    m_note_kicker = kicker;
    m_note_title = title;
    m_note_body = body;
    m_modal = Modal::Notice;
    m_modal_t = 0;
    m_modal_focus = 0;
    g_ui.play(Sfx::Prompt);
}

// ---------------------------------------------------------------------------
// input
// ---------------------------------------------------------------------------

void HostApp::handle_global_keys() {
    const bool editing = m_edit != Edit::None || m_capture_row >= 0;
    // While a Settings capture or text edit is active, F1 belongs to it (the capture
    // answers with the reserved-key message).
    if (KeyF1.down() && running() && m_modal == Modal::None && !editing) {
        // F1 focuses handheld 1: back to the game.
        if (m_tab != Tab::Library) switch_tab(Tab::Library);
        m_zone = Zone::Content;
        m_menu_open = false;
    }
    if (KeyEscape.down() && !editing) {
        if (m_modal == Modal::Error || m_modal == Modal::Notice || m_modal == Modal::Backups ||
            m_modal == Modal::ConfirmDelete) {
            m_modal = Modal::None;
        } else if (m_modal == Modal::MidSave) {
            m_modal = Modal::None; // Esc = Keep waiting
        } else if (m_menu_open) {
            m_menu_open = false;
        } else {
            // Esc opens the host menu: keyboard focus moves to the tabs.
            m_zone = m_zone == Zone::Tabs ? Zone::Content : Zone::Tabs;
            m_keys_used_frame = Scene::FrameCount();
            m_tab_focus = (int)m_tab;
            g_ui.play(Sfx::Tick);
        }
        return;
    }
    if (m_modal != Modal::None || editing) return;
    if (m_zone == Zone::Tabs) {
        if (KeyLeft.down() || KeyRight.down() || KeyEnter.down() || KeySpace.down() || KeyDown.down())
            m_keys_used_frame = Scene::FrameCount(); // the page below must not act on the same press
        if (KeyLeft.down()) m_tab_focus = std::max(0, m_tab_focus - 1);
        if (KeyRight.down()) m_tab_focus = std::min(2, m_tab_focus + 1);
        if (KeyEnter.down() || KeySpace.down()) switch_tab((Tab)m_tab_focus);
        if (KeyDown.down()) m_zone = Zone::Content;
    }
}

std::vector<DetectedController> HostApp::detect_controllers() const {
    std::vector<DetectedController> out;
    for (size_t i = 0; i < 4; i++) {
        if (XInput(i).isConnected())
            out.push_back({app::ControllerKind::XInput, (int)i, fill(tr(Str::ControllerXInput), Format(i + 1))});
    }
    for (size_t i = 0; i < 8; i++) {
        const auto& gp = Gamepad(i);
        if (!gp.isConnected()) continue;
        const auto& info = gp.getInfo();
        if (info.vendorID == 0x045E) continue; // Microsoft pads are already listed through XInput
        out.push_back({app::ControllerKind::Generic, (int)i, info.name.isEmpty() ? fill(tr(Str::ControllerGeneric), Format(i + 1)) : info.name});
    }
    return out;
}

namespace {

void xinput_held(size_t index, std::vector<int>& held, double& ax, double& ay) {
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

uint32 HostApp::controller_mask() const {
    uint32 mask = 0;
    auto read = [&](app::ControllerKind kind, int index) {
        std::vector<int> held;
        double ax = 0, ay = 0;
        uint32 hat = 0;
        if (kind == app::ControllerKind::XInput) xinput_held((size_t)index, held, ax, ay);
        else generic_held((size_t)index, held, ax, ay, hat);
        mask |= app::pad_mask(m_cfg.bindings, kind, held) | app::direction_mask(ax, ay) | hat;
    };
    if (m_cfg.controller.index >= 0) {
        read(m_cfg.controller.kind, m_cfg.controller.index);
    } else {
        // No controller chosen: every connected one drives the game.
        for (const auto& c : m_controllers) read(c.kind, c.index);
    }
    return mask;
}

void HostApp::forward_input() {
    if (!m_session) return;
    uint32 mask = 0;
    // Neither the keyboard nor a controller drives the game while the window is in the background.
    if (game_has_keyboard() && Window::GetState().focused) {
        std::vector<int> held;
        for (int code = 0x08; code <= 0xFE; code++) {
            if (app::is_reserved_key(code)) continue; // F1-F4 and Esc stay with the host
            if (Input{InputDeviceType::Keyboard, (uint8)code}.pressed()) held.push_back(code);
        }
        mask |= app::keyboard_mask(m_cfg.bindings, held);
        mask |= controller_mask();
    }
    m_session->set_pad(mask);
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
        RoundRect rr = r.rounded(h / 2);
        if (on) {
            rr.draw(t.tab_on_bg);
            if (t.tab_underline.a > 0) {
                const ScopedRenderStates2D rs{RasterizerState::SolidCullNoneScissor};
                const Rect old = Graphics2D::GetScissorRect();
                Graphics2D::SetScissorRect(RectF{r.x, r.y + r.h - px(3), r.w, px(3)}.asRect());
                rr.draw(t.tab_underline);
                Graphics2D::SetScissorRect(old);
            }
        } else if (hovered(r)) {
            rr.draw(ColorF{1, 0.06});
        }
        text_center(label, 20, r.center(), on ? t.tab_on_ink : t.band_muted);
        if (m_zone == Zone::Tabs && m_tab_focus == i && m_modal == Modal::None) focus_ring(rr);
        if (hovered(r)) Cursor::RequestStyle(CursorStyle::Hand);
        if (clicked(r)) {
            switch_tab((Tab)i);
            if (running() && (Tab)i == Tab::Library) m_zone = Zone::Content;
        }
        x += w + px(8);
    }
}

void HostApp::draw_profile(const Vec2& rc) {
    const Theme& t = T();
    const String name = u8(m_cfg.profile_name);
    const double h = px(52);
    const double w = px(6 + 40 + 12 + 20) + text_width(name, 20);
    const RectF r{rc.x - w, rc.y - h / 2, w, h};
    r.rounded(h / 2).draw(ColorF{1, 0.08});
    const Vec2 ac{r.x + px(6 + 20), rc.y};
    Circle{ac, px(20)}.draw(t.accent);
    text_center(name.isEmpty() ? U"?" : name.substr(0, 1).uppercased(), 20, ac, t.accent_ink);
    text_left_center(name, 20, Vec2{ac.x + px(20 + 12), rc.y}, t.band_ink);
}

void HostApp::draw_top_bar() {
    const Theme& t = T();
    const RectF bar{0, 0, (double)Scene::Width(), px(72)};
    bar.draw(t.band);
    draw_texture_pattern(bar, t.band_texture);
    double x = px(24);
    if (t.dark) ultra_ball_icon(Vec2{x + px(15), bar.center().y}, px(15));
    else ball_icon(Vec2{x + px(15), bar.center().y}, px(15), t.accent);
    const RectF brand = text_left_center(tr(Str::AppName), 24, Vec2{x + px(30 + 12), bar.center().y}, t.band_ink);
    x = brand.x + brand.w + px(24 + 8);
    draw_tabs(Vec2{x, bar.center().y}, false);
    draw_profile(Vec2{bar.w - px(24), bar.center().y});
}

void HostApp::draw_top_row(double reveal) {
    const Theme& t = T();
    const double h = px(124);
    const double y0 = -h * (1.0 - reveal);
    const RectF row{0, y0, (double)Scene::Width(), h};
    const RoundRect shape{row.x, row.y - px(28), row.w, row.h + px(28), px(28)};
    shape.drawShadow(Vec2{0, px(6)}, px(18), 0, t.shadow);
    // Opaque base under the translucent surface so the stage never shows through text.
    shape.draw(t.bg);
    shape.draw(with_alpha(t.surface, 0.72));
    text_left_center(tr(Str::RowCartridges), 20, Vec2{px(40), y0 + px(44 + 13)}, t.ink_muted);

    double x = px(210);
    for (size_t i = 0; i < m_games.size(); i++) {
        const auto& g = m_games[i];
        const bool n64 = g.game.platform != "gb";
        const RectF cr = n64 ? RectF{x, y0 + px(9), px(119), px(99)} : RectF{x, y0 + px(2), px(92), px(106)};
        const auto label = app::cart_label(g.game.title);
        CartArt art{g.game.id, u8(label.kicker), u8(label.name), U"", U"", n64};
        const bool playing = (int)i == m_session_game;
        {
            const ScopedColorMul2D dim{ColorF{1, playing ? 0.42 : 1.0}};
            draw_cartridge(cr, art, true);
        }
        if (playing) text_center(tr(Str::Playing), 13, Vec2{cr.center().x, y0 + px(108 + 9)}, t.accent_text);
        if (!playing && clicked(cr)) show_toast(tr(Str::OneGameForNow));
        if (hovered(cr)) Cursor::RequestStyle(CursorStyle::Hand);
        x += cr.w + px(22);
    }

    // Running band pill: tabs + profile, on the right.
    const double pill_h = px(72);
    const String name = u8(m_cfg.profile_name);
    double tabs_w = 0;
    for (Str s : {Str::TabLibrary, Str::TabSaves, Str::TabSettings}) tabs_w += pill_width(tr(s), 20, 22) + px(8);
    const double prof_w = px(6 + 40 + 12 + 20) + text_width(name, 20);
    const double pill_w = px(8) + tabs_w + px(10) + prof_w + px(10);
    const RectF pill{row.w - px(24) - pill_w, y0 + px(26), pill_w, pill_h};
    pill.rounded(pill_h / 2).draw(t.band);
    draw_tabs(Vec2{pill.x + px(8), pill.center().y}, true);
    draw_profile(Vec2{pill.x + pill.w - px(10), pill.center().y});
}

// ---------------------------------------------------------------------------
// library
// ---------------------------------------------------------------------------

void HostApp::draw_library() {
    if (m_games.empty()) {
        draw_empty_state();
        return;
    }
    draw_shelf(1.0, 0.0);
}

void HostApp::draw_shelf(double alpha, double offset_y) {
    const Theme& t = T();
    const ScopedColorMul2D fade{ColorF{1, alpha}};
    const double W = Scene::Width();
    const double x0 = std::round((W - px(1344)) / 2);
    const double top = px(72) + offset_y;
    const int n = (int)m_games.size();

    // Keyboard: arrows pick a cart, Enter plays, Down reaches the detail buttons.
    const bool keys = m_zone == Zone::Content && m_modal == Modal::None && !running() && m_tab == Tab::Library &&
                      Scene::FrameCount() != m_keys_used_frame;
    if (keys) {
        if (m_detail_focus < 0) {
            if (KeyLeft.down() && m_selected > 0) {
                m_selected--;
                g_ui.play(Sfx::Tick);
            }
            if (KeyRight.down() && m_selected + 1 < n) {
                m_selected++;
                g_ui.play(Sfx::Tick);
            }
            if (KeyDown.down()) m_detail_focus = 1;
            if (KeyUp.down()) {
                m_zone = Zone::Tabs;
                m_tab_focus = (int)m_tab;
            }
            if (KeyEnter.down()) start_game(m_selected);
        } else {
            const bool sel_gb = m_games[m_selected].game.platform == "gb";
            if (KeyLeft.down() && sel_gb) m_detail_focus = 0; // no Manage save on Stadium
            if (!sel_gb && m_detail_focus == 0) m_detail_focus = 1;
            if (KeyRight.down()) m_detail_focus = 1;
            if (KeyUp.down()) m_detail_focus = -1;
            if (KeyEnter.down()) {
                if (m_detail_focus == 1) start_game(m_selected);
                else open_saves_on(m_selected);
            }
        }
    }

    // Heading
    const double hy = top + px(46);
    const RectF head = text(tr(Str::ShelfHeading), 32, Vec2{x0, hy}, t.ink);
    text(n == 1 ? tr(Str::ShelfCountOne) : fill(tr(Str::ShelfCountMany), Format(n)), 20,
         Vec2{head.x + head.w + px(18), hy + px(12)}, t.ink_muted);

    // Carts on the ledge
    const double cy = top + px(188);
    double x = x0;
    RectF play_from{0, 0, 0, 0};
    for (int i = 0; i < n; i++) {
        const auto& g = m_games[i];
        const bool n64 = g.game.platform != "gb";
        const double w = px(n64 ? 360 : 280), h = px(n64 ? 300 : 320);
        m_lift[i] = approach(m_lift[i], i == m_selected ? 20.0 : 0.0, g_ui.animations ? 20.0 / 0.12 : 1e9);
        const RectF base{x, cy + px(320) - h, w, h};
        const RectF cr = base.movedBy(0, -px(m_lift[i]));
        const auto label = app::cart_label(g.game.title);
        const std::string sid = m_library->cartridge_save(g.game.id);
        String last;
        if (auto rec = m_library->record(sid); rec && !rec->last_played.empty())
            last = fill(tr(Str::DetailLastPlayed), u8(rec->last_played));
        // A Game Boy label shows the save in the cartridge: "RED · 0:17", or "New save".
        CartArt art{g.game.id, u8(label.kicker), u8(label.name), n64 ? String() : save_line(summary(sid), false),
                    n64 ? String() : last, n64};
        if (i == m_selected) {
            RoundRect{cr, px(18)}.drawShadow(Vec2{0, 0}, px(18), px(6), t.glow);
        }
        draw_cartridge(cr, art, false);
        if (i == m_selected) focus_ring(RoundRect{cr, px(18)});
        if (hovered(base.stretched(0, px(10), 0, 0))) Cursor::RequestStyle(CursorStyle::Hand);
        if (clicked(base.stretched(px(20), 0, 0, 0))) {
            if (m_selected != i) g_ui.play(Sfx::Tick);
            m_selected = i;
            m_detail_focus = -1;
        }
        if (i == m_selected) play_from = cr;
        x += w + px(48);
    }
    m_flight_from = play_from;
    const RectF ledge{x0 - px(56), cy + px(320), px(1460), px(26)};
    ledge.rounded(ledge.h / 2).drawShadow(Vec2{0, px(10)}, px(24), 0, t.shadow);
    ledge.rounded(ledge.h / 2).draw(t.surface);

    // Detail card for the selected cart
    if (m_selected < 0 || m_selected >= n) return;
    const auto& g = m_games[m_selected];
    const std::string sid = m_library->cartridge_save(g.game.id);
    const bool gb = g.game.platform == "gb";
    const app::SaveSummary& sum = summary(sid);
    const RectF card{x0, top + px(586), px(1344), px(236)};
    RoundRect cr = card.rounded(px(24));
    cr.drawShadow(Vec2{0, px(8)}, px(28), 0, t.shadow);
    cr.draw(t.surface);
    ball_icon(Vec2{card.x + px(40 + 28), card.center().y}, px(28), game_color(g.game.id));
    const double tx = card.x + px(40 + 56 + 26);
    // The title has the card's whole width; the buttons sit below it, so a long
    // title such as Yellow's never runs under them.
    text_fit(u8(g.game.title), 36, 24, Vec2{tx, card.y + px(34 + 24)}, card.x + card.w - px(40) - tx, t.ink);
    if (gb) { // Gen 1 saves live in Game Boy cartridges only
        text(sum.has_data ? save_line(sum, true) : tr(Str::DetailNoSave), 26, Vec2{tx, card.y + px(34 + 48)}, t.ink);
        String last = tr(Str::DetailNeverPlayed);
        if (auto rec = m_library->record(sid); rec && !rec->last_played.empty())
            last = fill(tr(Str::DetailLastPlayed), u8(rec->last_played));
        text(last, 20, Vec2{tx, card.y + px(34 + 48 + 40)}, t.ink_muted);
    }

    const String play = tr(Str::Play);
    const double pw = pill_width(play, 32, 64);
    const RectF play_r{card.x + card.w - px(40) - pw, card.y + card.h - px(34 + 88), pw, px(88)};
    const String manage = tr(Str::ManageSave);
    const double mw = pill_width(manage, 24, 40);
    const RectF manage_r{play_r.x - px(16) - mw, play_r.center().y - px(34), mw, px(68)};
    if (gb && pill_button(manage_r, manage, ButtonKind::Secondary, keys && m_detail_focus == 0)) open_saves_on(m_selected);
    if (pill_button(play_r, play, ButtonKind::Primary, keys && m_detail_focus == 1, gb, 32)) start_game(m_selected);
    if (!gb) text(tr(Str::PlayN64Later), 17, Vec2{play_r.x, play_r.y + play_r.h + px(6)}, t.ink_muted);
}

void HostApp::draw_empty_state() {
    const Theme& t = T();
    const double W = Scene::Width();
    const RectF card{std::round((W - px(960)) / 2), px(72 + 116), px(960), px(470)};
    const RectF body = card_with_header(card, tr(Str::EmptyKicker), tr(Str::EmptyTitle), t.accent);
    const double x = body.x + px(40);
    text_box(tr(Str::EmptyLead), 26, RectF{x, body.y + px(30), body.w - px(80), px(110)}, t.ink);
    const RectF ptr{x, body.y + px(150), body.w - px(80), px(110)};
    ptr.rounded(px(18)).draw(t.surface_alt);
    const RectF icon{ptr.x + px(26), ptr.center().y - px(28), px(56), px(56)};
    icon.rounded(px(14)).draw(t.cart_gb);
    icon.rounded(px(14)).drawFrame(px(2), 0, hex(0x3A2A3124));
    RectF{icon.x + px(10), icon.y + px(10), px(36), px(12)}.rounded(px(4)).draw(hex6(0x2B1F26));
    const double px0 = icon.x + icon.w + px(20);
    text(tr(Str::EmptyPointerTitle), 20, Vec2{px0, ptr.y + px(18)}, t.ink_muted);
    const RectF l2 = text(tr(Str::EmptyPointerBody), 24, Vec2{px0, ptr.y + px(52)}, t.ink);
    text(tr(Str::EmptyPointerPath), 22, Vec2{l2.x + l2.w + px(10), ptr.y + px(54)}, t.accent_text);
    text(tr(Str::EmptyFootnote), 20, Vec2{x, ptr.y + ptr.h + px(18)}, t.ink_muted);
    const RectF ledge{std::round((W - px(1460)) / 2), px(72 + 788), px(1460), px(26)};
    const ScopedColorMul2D fade{ColorF{1, 0.7}};
    ledge.rounded(ledge.h / 2).drawShadow(Vec2{0, px(10)}, px(24), 0, t.shadow);
    ledge.rounded(ledge.h / 2).draw(t.surface);
}

// ---------------------------------------------------------------------------
// stage
// ---------------------------------------------------------------------------

void HostApp::draw_stage() {
    const Theme& t = T();
    const double W = Scene::Width(), H = Scene::Height();
    const int k = gb_scale();
    const double hs = k / 3.0; // shell scale relative to the 3x reference
    const double sw = std::round(580 * hs), sh = std::round(712 * hs);
    const double top = px(124);
    const double peek = 52 * hs;
    double sx = std::round(W / 2 - sw / 2);
    double sy = std::round(top + (H - top - sh) / 2 + peek / 2);

    // Shelf collapsing away while the game boots.
    const double collapse = g_ui.animations ? clamp01(m_play_t / kCollapse) : 1.0;
    if (collapse < 1.0 && m_off_t < 0) draw_shelf(1.0 - ease_out(collapse), -px(160) * ease_out(collapse));

    // Handheld rises in on Play and drops away on power off.
    double rise = g_ui.animations ? ease_out(m_play_t / kSeat) : 1.0;
    double off_line = 0; // 0..1 screen shrink
    double drop = 0;
    if (m_off_t >= 0) {
        off_line = g_ui.animations ? clamp01(m_off_t / kPowerOff) : 1.0;
        drop = g_ui.animations ? ease_out((m_off_t - kPowerOff) / kDrop) : 1.0;
    }
    const double dy = (1.0 - rise) * (H - sy + px(40)) + drop * (H - sy + px(40));
    const RectF shell{sx, sy + dy, sw, sh};

    const bool powered = m_play_t >= g_ui.dur(kSeat) && off_line < 1.0;
    double open = g_ui.animations ? clamp01((m_play_t - kSeat) / kPowerOn) : 1.0;
    if (m_off_t >= 0) open = 1.0 - off_line;

    const bool focused = m_zone == Zone::Content && m_modal == Modal::None;
    draw_handheld(shell, hs, powered, open, focused && m_off_t < 0);

    // The cart flies from the shelf into the slot.
    const double fly = g_ui.animations ? ease_out(m_play_t / kSeat) : 1.0;
    if (fly < 1.0 && m_session_game >= 0 && m_flight_from.w > 0) {
        const auto& g = m_games[m_session_game];
        const auto label = app::cart_label(g.game.title);
        const RectF to{shell.x + 140 * hs, shell.y - 52 * hs, 300 * hs, 345 * hs};
        const RectF r{Math::Lerp(m_flight_from.x, to.x, fly), Math::Lerp(m_flight_from.y, to.y, fly),
                      Math::Lerp(m_flight_from.w, to.w, fly), Math::Lerp(m_flight_from.h, to.h, fly)};
        draw_cartridge(r, CartArt{g.game.id, u8(label.kicker), u8(label.name), U"", U"", false}, false);
    }

    // Menu beside the handheld, then clicks on the handheld itself.
    if (m_menu_open && m_off_t < 0) draw_handheld_menu(shell);
    if (!g_ui.mouse_consumed && m_off_t < 0 && MouseL.down()) {
        // A click during the boot animation only skips it.
        if (m_play_t < g_ui.dur(kSeat + kPowerOn)) {
            m_play_t = kSeat + kPowerOn;
        } else if (shell.mouseOver()) {
            if (m_zone != Zone::Content) {
                m_zone = Zone::Content; // first click focuses
                g_ui.play(Sfx::Tick);
            } else if (m_session && m_session->turn_off_requested()) {
                request_turn_off(); // still saving: offer Turn off anyway
            } else {
                m_menu_open = !m_menu_open;
                m_menu_controllers = false;
                m_menu_item = 1; // focus never starts on Turn off
                m_menu_t = 0;
                g_ui.play(Sfx::Tick);
            }
        }
    }
    if (m_off_t < 0 && shell.mouseOver() && !g_ui.mouse_consumed) Cursor::RequestStyle(CursorStyle::Hand);
    (void)t;
}

void HostApp::draw_handheld(const RectF& shell, double hs, bool powered, double open, bool focused) {
    const Theme& t = T();
    auto at = [&](double x, double y) { return Vec2{shell.x + x * hs, shell.y + y * hs}; };
    auto rect = [&](double x, double y, double w, double h) { return RectF{shell.x + x * hs, shell.y + y * hs, w * hs, h * hs}; };

    // Cart peeking out of the slot (behind the shell).
    if (m_session_game >= 0 && m_play_t >= g_ui.dur(kSeat)) {
        const auto& g = m_games[m_session_game];
        const RectF peek = rect(140, -52, 300, 90);
        const Polygon pp = peek.rounded(14 * hs, 14 * hs, 0, 0);
        pp.draw(t.cart_gb);
        pp.drawFrame(2 * hs, hex(0x3A2A3124));
        const RectF lab = rect(166, -40, 248, 36);
        lab.rounded(8 * hs).draw(game_color(g.game.id));
        text_center(u8(app::cart_label(g.game.title).name).uppercased(), 20 * hs / g_ui.u, lab.center(),
                    game_label_ink(g.game.id));
    }

    const Polygon body = shell.rounded(32 * hs, 32 * hs, 96 * hs, 32 * hs);
    if (focused) RoundRect{shell, 32 * hs}.drawShadow(Vec2{0, 0}, px(18), px(8), t.glow);
    RoundRect{shell, 40 * hs}.drawShadow(Vec2{0, 18 * hs}, 40 * hs, 0, t.shadow);
    body.draw(t.shell);
    body.drawFrame(2 * hs, t.shell_edge);
    if (focused) {
        shell.stretched(px(1.5)).rounded(32 * hs + px(1.5), 32 * hs + px(1.5), 96 * hs + px(1.5), 32 * hs + px(1.5))
            .drawFrame(px(3), t.focus);
        shell.stretched(px(3.5)).rounded(32 * hs + px(3.5), 32 * hs + px(3.5), 96 * hs + px(3.5), 32 * hs + px(3.5))
            .drawFrame(px(1), t.focus_edge);
    }

    // Lens and screen
    rect(30, 30, 520, 472).rounded(18 * hs, 18 * hs, 44 * hs, 18 * hs).draw(t.lens);
    const RectF scr{std::round(shell.x + 50 * hs), std::round(shell.y + 50 * hs), std::round(480 * hs),
                    std::round(432 * hs)};
    scr.draw(t.screen_off);
    if (powered && open > 0) {
        const double oh = std::max(scr.h * ease_out(open), 2.0 * hs);
        const RectF band{scr.x, scr.center().y - oh / 2, scr.w, oh};
        if (m_have_frame) {
            const Rect old = Graphics2D::GetScissorRect();
            const ScopedRenderStates2D rs{SamplerState::ClampNearest, RasterizerState::SolidCullNoneScissor};
            Graphics2D::SetScissorRect(band.asRect());
            m_screen_tex.resized(scr.w, scr.h).draw(scr.pos);
            Graphics2D::SetScissorRect(old);
            if (open < 1.0) band.draw(ColorF{1, 1, 1, 0.6 * (1.0 - open)});
        } else {
            band.draw(open < 1.0 ? ColorF{0.96, 0.98, 0.93} : t.screen_off);
        }
        if (m_session && !m_have_frame && open >= 1.0 && m_session->seconds_since_start() > 2.0) {
            const double a = 0.45 + 0.55 * Periodic::Sine0_1(1.2s);
            text_center(tr(Str::Booting), 26 * hs / g_ui.u, scr.center(), with_alpha(t.ink_muted, a));
        }
        if (m_session && m_session->turn_off_requested() && m_off_t < 0) {
            const RectF bar{scr.x, scr.center().y - 36 * hs, scr.w, 72 * hs};
            bar.draw(with_alpha(t.screen_off, 0.92));
            text_center(tr(Str::SavingOneMoment), 24 * hs / g_ui.u, bar.center(), t.ink_muted);
        }
    }

    // Ports, LED, controls
    rect(-4, 110, 10, 40).rounded(3 * hs).draw(t.link_port);
    rect(574, 110, 10, 40).rounded(3 * hs).draw(t.link_port);
    const Circle led{at(53, 533), 7 * hs};
    if (powered) {
        led.drawShadow(Vec2{0, 0}, 8 * hs, 0, t.power_led);
        led.draw(t.power_led);
    } else {
        led.draw(hex6(0xC9BFC4));
    }
    rect(70, 590, 120, 40).rounded(8 * hs).draw(t.dpad);
    rect(110, 550, 40, 120).rounded(8 * hs).draw(t.dpad);
    Circle{at(473, 585), 33 * hs}.draw(t.accent);
    Circle{at(389, 625), 33 * hs}.draw(t.accent);
    for (double cx : {248.0, 328.0}) {
        const Transformer2D rot{Mat3x2::Rotate(-22_deg, at(cx, 684))};
        RectF{Arg::center = at(cx, 684), 64 * hs, 16 * hs}.rounded(8 * hs).draw(t.start_select);
    }
    {
        const Transformer2D rot{Mat3x2::Rotate(-30_deg, at(465, 662))};
        for (int i = 0; i < 5; i++) RectF{shell.x + (420 + i * 18) * hs, shell.y + 640 * hs, 8 * hs, 44 * hs}.rounded(4 * hs).draw(hex(0x7F6E7866));
    }

    // Speaker badge: on while this game is audible.
    const Circle spk{at(562, -4), 32 * hs};
    const bool audible = m_session && m_cfg.game_volume > 0 && m_off_t < 0;
    spk.drawShadow(Vec2{0, 4 * hs}, 14 * hs, 0, t.shadow);
    spk.draw(audible ? t.surface : t.bg);
    if (audible) spk.drawFrame(0, px(3), t.focus);
    else spk.drawFrame(2 * hs, 0, with_alpha(t.ink_muted, 0.35));
    const ColorF ic = audible ? t.ink : t.ink_muted;
    const Vec2 c = spk.center;
    const double s = hs * 0.75;
    Quad{c + Vec2{-14, -5} * s, c + Vec2{-7, -5} * s, c + Vec2{-7, 5} * s, c + Vec2{-14, 5} * s}.draw(ic);
    Quad{c + Vec2{-7, -5} * s, c + Vec2{2, -12} * s, c + Vec2{2, 12} * s, c + Vec2{-7, 5} * s}.draw(ic);
    if (audible) {
        Circle{c + Vec2{2, 0} * s, 7 * s}.drawArc(30_deg, 120_deg, 1.5 * s, 1.5 * s, ic);
        Circle{c + Vec2{2, 0} * s, 13 * s}.drawArc(30_deg, 120_deg, 1.5 * s, 1.5 * s, ic);
    } else {
        Line{c + Vec2{6, -6} * s, c + Vec2{15, 6} * s}.draw(LineStyle::RoundCap, 3 * s, ic);
        Line{c + Vec2{15, -6} * s, c + Vec2{6, 6} * s}.draw(LineStyle::RoundCap, 3 * s, ic);
    }
}

void HostApp::draw_handheld_menu(const RectF& shell) {
    const Theme& t = T();
    const double open = g_ui.animations ? ease_out(m_menu_t / 0.12) : 1.0;
    const String off = tr(Str::TurnOff), other = tr(Str::UseAnotherController);
    std::vector<String> items = {off, other};
    if (m_menu_controllers) {
        items.push_back(tr(Str::KeyboardOnly));
        for (auto& c : m_controllers) items.push_back(c.name);
    }
    double w = px(252);
    for (auto& s : items) w = std::max(w, text_width(s, 20) + px(12 + 46 + 14 + 12));
    const double item_h = px(52), off_h = px(60), gap = px(10), pad = px(12);
    const double h = pad * 2 + off_h + gap + item_h + (m_menu_controllers ? (items.size() - 2) * (item_h + gap) : 0);
    double x = shell.x + shell.w + px(36);
    if (x + w > Scene::Width() - px(70)) x = Scene::Width() - px(70) - w; // may overlap the shell when tight
    const RectF menu{x - px(24) * (1.0 - open), shell.y + px(30), w, h};
    const ScopedColorMul2D fade{ColorF{1, open}};
    RoundRect mr = menu.rounded(px(18));
    mr.drawShadow(Vec2{0, px(14)}, px(40), 0, t.modal_shadow);
    mr.draw(t.surface);

    const int count = (int)items.size();
    // The controller list can shrink while the menu is open (it is refreshed every second).
    m_menu_item = std::clamp(m_menu_item, 0, count - 1);
    if (KeyUp.down()) m_menu_item = std::max(0, m_menu_item - 1);
    if (KeyDown.down()) m_menu_item = std::min(count - 1, m_menu_item + 1);
    int activate = KeyEnter.down() ? m_menu_item : -1;

    double y = menu.y + pad;
    // Turn off: white pill outlined in danger red.
    const RectF off_r{menu.x + pad, y, menu.w - pad * 2, off_h};
    {
        RoundRect rr = off_r.rounded(off_h / 2);
        rr.draw(t.surface);
        rr.drawFrame(px(2), 0, with_alpha(t.danger, 0.45));
        const Vec2 ic{off_r.x + px(24 + 13), off_r.center().y};
        Circle{ic, px(10)}.drawArc(35_deg, 290_deg, px(1.3), px(1.3), t.danger);
        Line{ic + Vec2{0, -px(13)}, ic + Vec2{0, -px(3)}}.draw(LineStyle::RoundCap, px(2.6), t.danger);
        text_left_center(off, 24, Vec2{ic.x + px(13 + 10), off_r.center().y}, t.danger);
        if (m_menu_item == 0) focus_ring(rr);
        if (hovered(off_r)) Cursor::RequestStyle(CursorStyle::Hand);
        if (clicked(off_r)) activate = 0;
    }
    y += off_h + gap;
    for (int i = 1; i < count; i++) {
        const RectF ir{menu.x + pad, y, menu.w - pad * 2, item_h};
        RoundRect rr = ir.rounded(item_h / 2);
        if (m_menu_item == i) {
            rr.draw(t.surface_alt);
            focus_ring(rr);
        } else if (hovered(ir)) {
            rr.draw(with_alpha(t.surface_alt, 0.7));
        }
        double tx = ir.x + px(12);
        if (i == 1) {
            const RectF padicon{tx, ir.center().y - px(11), px(34), px(22)};
            padicon.rounded(px(11)).draw(t.ink_muted);
            Circle{padicon.x + px(10), padicon.center().y, px(3)}.draw(t.surface);
            Circle{padicon.x + px(24), padicon.center().y, px(3)}.draw(t.surface);
            tx += px(34 + 12);
        } else {
            tx += px(46);
            const bool chosen = (i == 2 && m_cfg.controller.index < 0) ||
                                (i > 2 && m_cfg.controller.index == m_controllers[i - 3].index &&
                                 m_cfg.controller.kind == m_controllers[i - 3].kind);
            if (chosen) Circle{ir.x + px(28), ir.center().y, px(6)}.draw(t.accent);
        }
        text_fit(items[i], 20, 15, Vec2{tx, ir.center().y}, ir.x + ir.w - px(12) - tx, t.ink);
        if (hovered(ir)) Cursor::RequestStyle(CursorStyle::Hand);
        if (clicked(ir)) activate = i;
        y += item_h + gap;
    }
    if (activate >= count) activate = -1;
    if (activate == 0) {
        request_turn_off();
    } else if (activate == 1) {
        m_menu_controllers = !m_menu_controllers;
        m_controllers = detect_controllers();
        g_ui.play(Sfx::Tick);
    } else if (activate >= 2) {
        if (activate == 2) {
            m_cfg.controller.index = -1;
            m_cfg.controller.name.clear();
        } else {
            const auto& c = m_controllers[activate - 3];
            m_cfg.controller.kind = c.kind;
            m_cfg.controller.index = c.index;
            m_cfg.controller.name = c.name.toUTF8();
        }
        save_config();
        g_ui.play(Sfx::Tick);
        m_menu_open = false;
    }
    // A click outside closes the menu (and is not passed to the handheld).
    if (MouseL.down() && !menu.mouseOver()) {
        if (!shell.mouseOver()) m_menu_open = false;
    } else if (MouseL.down()) {
        g_ui.mouse_consumed = true;
    }
}

// ---------------------------------------------------------------------------
// modal and toast
// ---------------------------------------------------------------------------

void HostApp::draw_modal() {
    if (m_modal == Modal::None) return;
    const Theme& t = T();
    const double W = Scene::Width(), H = Scene::Height();
    RectF{0, 0, W, H}.draw(t.scrim);
    const double k = g_ui.animations ? ease_out(m_modal_t / 0.16) : 1.0;
    const double scale = 0.96 + 0.04 * k;
    const ScopedColorMul2D fade{ColorF{1, g_ui.animations ? k : 1.0}};

    if (m_modal == Modal::Backups) return draw_backups_modal(scale);
    if (m_modal == Modal::ConfirmDelete) return draw_delete_modal(scale);

    if (m_modal == Modal::MidSave) {
        const RectF card{W / 2 - px(430), H / 2 - px(200), px(860), px(400)};
        const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
        RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
        const RectF body = card_with_header(card, tr(Str::MidSaveKicker), tr(Str::MidSaveTitle), t.accent);
        text_box(tr(Str::MidSaveBody), 26, RectF{body.x + px(40), body.y + px(30), body.w - px(80), px(120)}, t.ink);
        const String keep = tr(Str::KeepWaiting), anyway = tr(Str::TurnOffAnyway);
        const double kw = pill_width(keep, 24, 40), aw = pill_width(anyway, 24, 40);
        const double by = card.y + card.h - px(32 + 68);
        const RectF ar{card.x + card.w - px(40) - aw, by, aw, px(68)};
        const RectF kr{ar.x - px(16) - kw, by, kw, px(68)};
        if (KeyLeft.down()) m_modal_focus = 0;
        if (KeyRight.down()) m_modal_focus = 1;
        bool keep_hit = pill_button(kr, keep, ButtonKind::Secondary, m_modal_focus == 0);
        bool anyway_hit = pill_button(ar, anyway, ButtonKind::DangerFilled, m_modal_focus == 1);
        if (KeyEnter.down()) (m_modal_focus == 0 ? keep_hit : anyway_hit) = true;
        if (keep_hit) m_modal = Modal::None;
        if (anyway_hit) {
            m_modal = Modal::None;
            if (m_session) m_session->request_kill();
        }
        return;
    }

    if (m_modal == Modal::Notice) {
        const RectF card{W / 2 - px(460), H / 2 - px(250), px(920), px(500)};
        const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
        RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
        const RectF body = card_with_header(card, m_note_kicker, m_note_title, t.accent);
        text_box(m_note_body, 24, RectF{body.x + px(40), body.y + px(28), body.w - px(80), px(230)}, t.ink);
        const String ok = tr(Str::Ok);
        const double ow = std::max(pill_width(ok, 24, 40), px(160));
        bool ok_hit = pill_button(RectF{card.x + card.w - px(40) - ow, card.y + card.h - px(32 + 68), ow, px(68)}, ok,
                                  ButtonKind::Primary, true);
        // m_modal_t is still 0 in the frame that opened the notice: the Enter that
        // confirmed the change must not dismiss it at once.
        if (m_modal_t > 0 && KeyEnter.down()) ok_hit = true;
        if (ok_hit) m_modal = Modal::None;
        return;
    }

    // Error dialog
    const double details_h = m_err_expanded ? px(240) : 0;
    const RectF card{W / 2 - px(460), H / 2 - px(220) - details_h / 2, px(920), px(440) + details_h};
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const RectF body = card_with_header(card, tr(Str::ErrorKicker), m_err_title, t.accent);
    text_box(m_err_body, 26, RectF{body.x + px(40), body.y + px(30), body.w - px(80), px(110)}, t.ink);
    const double row_y = body.y + px(150);
    const String det = m_err_expanded ? tr(Str::HideDetails) : tr(Str::Details);
    const double dw = pill_width(det, 20, 26);
    const RectF dr{body.x + px(40), row_y, dw, px(52)};
    if (KeyLeft.down()) m_modal_focus = std::max(0, m_modal_focus - 1);
    if (KeyRight.down()) m_modal_focus = std::min(m_err_expanded ? 2 : 1, m_modal_focus + 1);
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
    if (KeyEnter.down()) {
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

void HostApp::draw_toast() {
    if (m_toast_t < 0) return;
    double a = 1.0;
    if (m_toast_t < 0.12) a = m_toast_t / 0.12;
    if (m_toast_t > kToast - 0.3) a = (kToast - m_toast_t) / 0.3;
    toast(m_toast, clamp01(a));
}

} // namespace pv::ui
