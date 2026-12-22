// The running-games stage: up to four handhelds side by side, each its own
// session. Focus (a click or F1-F4) picks which one gets the keyboard and the
// sound. Each handheld boots, saves, turns off and fails on its own. Also the
// handheld menu and the top-row cart menu.
#include <algorithm>
#include <cmath>
#include <cstring>

#include "../app/Catalogue.hpp"
#include "../app/DolphinSession.hpp"
#include "../app/Stage.hpp"
#include "../platform/Log.hpp"
#include "../app/BadgeCase.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"
#include "TipKeys.hpp"

namespace pv::ui {

namespace {

constexpr double kSeat = motion::kCartSeat;         // cart slides into the slot / handheld rises
constexpr double kPowerOn = motion::kPowerOnLine;   // bright line opens to the full screen
constexpr double kCollapse = motion::kShelfCollapse; // shelf shrinks into the top row
constexpr double kPowerOff = motion::kPowerOffLine; // screen shrinks to a line
constexpr double kDrop = 0.18;      // handheld leaves, cart flies back
constexpr double kSlide = 0.18;     // handhelds slide to their new places
constexpr double kAudioFade = 0.08; // focus change: audio crossfade
constexpr double kGlowFade = 0.12;  // focus change: glow fades in
constexpr double kQuickFade = 0.08; // state fades when animations are off
constexpr double kPlugIn = motion::kCablePlug;    // the cable runs from one port to the other
constexpr double kPlugOut = motion::kCableUnplug; // it springs back
constexpr double kFpsLogEvery = 10.0;
constexpr int kCableParts = 96;
constexpr uint64 kCableKey = 0xCAB1ull << 48; // press keys of the cables (not rectangles)     // straight pieces a cable is drawn with

String u8(const std::string& s) { return Unicode::FromUTF8(s); }
String fill(const String& pattern, const String& arg) { return pattern.replaced(U"{}", arg); }

// Where a handheld's game picture is (app::handheld_screen_rect).
RectF handheld_screen(const RectF& shell, double p, app::ScreenShape shape) {
    const app::ScreenRect r = app::handheld_screen_rect(shell.x, shell.y, p, shape);
    return RectF{r.x, r.y, r.w, r.h};
}
std::string fmt_rect(const RectF& r) {
    char b[80];
    snprintf(b, sizeof b, "%.0f,%.0f,%.0fx%.0f", r.x, r.y, r.w, r.h);
    return b;
}

ColorF times_alpha(const ColorF& c, double k) { return ColorF{c.r, c.g, c.b, c.a * k}; }

} // namespace

bool HostApp::Handheld::live() const {
    if (!session || off_t >= 0 || session->finished()) return false;
    const auto ph = session->phase();
    return ph == app::SessionPhase::Booting || ph == app::SessionPhase::Running;
}

int HostApp::handheld_of_game(int game) const {
    int live = -1, leaving = -1;
    for (int i = 0; i < (int)m_hh.size(); i++) {
        if (m_hh[(size_t)i]->game != game) continue;
        if (m_hh[(size_t)i]->off_t >= 0) {
            if (leaving < 0) leaving = i;
        } else if (i == m_focus) {
            return i;
        } else if (live < 0) {
            live = i;
        }
    }
    return live >= 0 ? live : leaving;
}

HostApp::Handheld* HostApp::handheld_by_serial(uint64 serial) {
    for (auto& h : m_hh)
        if (h->serial == serial) return h.get();
    return nullptr;
}

bool HostApp::at_cap() const { return !app::can_start_another((int)m_hh.size()); }

void HostApp::set_focus(int index) {
    if (index < 0 || index >= (int)m_hh.size()) return;
    m_pending_game_focus = m_hh[index]->serial;
    if (index == m_focus) return;
    m_focus = index;
    g_ui.play(Sfx::Tick);
}

// ---------------------------------------------------------------------------
// start, turn off, per-handheld updates
// ---------------------------------------------------------------------------

// Stadium runs alone: the confirm before the running games are turned off for it (Cancel focused).
void HostApp::ask_turn_off_for(int index) {
    PV_LOG("Play: %s asks first to turn off the running games", m_games[index].game.id.c_str());
    m_confirm_start = app::hold_game(m_games, index);
    close_handheld_menu();
    m_cable_menu = 0;
    m_cart_menu = -1;
    m_modal = Modal::ConfirmStadium;
    m_modal_t = 0;
    m_modal_focus = 0; // Cancel
    g_ui.play(Sfx::Prompt);
}

bool HostApp::start_game(int index, bool cable, const LinkStart* link) {
    if (index < 0 || index >= (int)m_games.size()) return false;
    // A cart whose folder is gone, or that this version cannot play yet.
    const app::PlayRoute way = route(index);
    if (m_games[index].folder_missing || way == app::PlayRoute::None) {
        show_toast(cart_block_reason(index));
        g_ui.play(Sfx::Error);
        PV_LOG("Play: %s refused, %s", m_games[index].game.id.c_str(),
               m_games[index].folder_missing ? "its ROMs folder is not there" : "this version cannot play it yet");
        return false;
    }
    if (!runtime_ready()) {
        show_toast(play_block_reason());
        g_ui.play(Sfx::Error);
        PV_LOG("Play: %s refused, the game runtime is not ready", m_games[index].game.id.c_str());
        return false;
    }
    const app::InstalledGame& g = m_games[index];
    // A TV game or a DS game runs alone: the others are turned off for it (asked first), and it is
    // turned off for any other game.
    const bool n64 = runs_alone(index);
    app::RunningGames running_games;
    for (const auto& h : m_hh) {
        const bool off = h->off_t >= 0;
        if (runs_alone(h->game) && !n64) {
            (off ? running_games.leaving : running_games.stadium) = true;
        } else if (n64 && off) {
            running_games.leaving = true;
        } else {
            running_games.handhelds++;
        }
    }
    running_games.this_one = handheld_of_game(index) >= 0;
    running_games.start_pending = m_pending.waiting();
    switch (app::start_action(n64, running_games)) {
    case app::StartAction::Start: break;
    case app::StartAction::Focus: { // each cartridge runs at most once
        const int existing = handheld_of_game(index);
        if (m_hh[existing]->off_t < 0) set_focus(existing);
        return false;
    }
    case app::StartAction::Full:
        PV_LOG("Play: %s refused, %d games already running", g.game.id.c_str(), (int)m_hh.size());
        show_toast(tr(Str::CapReached));
        g_ui.play(Sfx::Error);
        return false;
    case app::StartAction::Wait:
        PV_LOG("Play: %s refused, another game is about to start", g.game.id.c_str());
        show_toast(tr(Str::StartWaiting));
        g_ui.play(Sfx::Error);
        return false;
    case app::StartAction::ConfirmStadium: ask_turn_off_for(index); return false;
    case app::StartAction::ReplaceStadium:
    case app::StartAction::StartWhenEmpty: turn_off_and_start(index); return false;
    }
    // A game with a port (Stadium's Transfer Pak, a GameCube game's Game Boy Advance) asks what goes
    // in first; one without (Snap, Puzzle League, Channel) starts at once.
    const app::CatalogGame& def = m_games[index].game;
    if (is_n64(index) && !(def.gamecube() ? def.gba_port_games : def.transfer_pak_games).empty()) {
        open_transfer_pak(index); // it starts the game
        return false;
    }
    return start_session(index, {}, cable, link);
}

bool HostApp::start_session(int index, std::vector<app::PakCart> paks, bool cable, const LinkStart* link, const CopyStart* copy) {
    const app::InstalledGame& g = m_games[index];
    if (!runtime_ready()) { // before any handheld is made
        show_toast(play_block_reason());
        g_ui.play(Sfx::Error);
        PV_LOG("Play: %s refused, the game runtime is not ready", g.game.id.c_str());
        return false;
    }
    if (m_bc_open) close_badge_case("a game starts"); // the docked panel would cover the stage
    app::StageSlot place; // where it will stand: the running ones and it, it focused
    if (!is_n64(index)) {
        std::vector<app::ScreenShape> shapes;
        for (const auto& h : m_hh) shapes.push_back(target_shape(*h)); // a partner restarting for the cable: a Game Boy
        // Its shape: a Game Boy Advance, or Red and Blue as a Super Game Boy when they start on mGBA.
        const bool as_sgb = !g.game.gba() && !link && launch_plan(index, launch_request(cable, link)).super_game_boy;
        shapes.push_back(cart_shape(g.game, as_sgb));
        // Should the stage still differ once it settles, place_game_windows sizes the window to the
        // screen drawn then.
        const auto slots = stage_slots(shapes, (int)m_hh.size(), true);
        if (!slots.empty()) place = slots.back();
    }
    std::vector<int> taken;
    for (const auto& h : m_hh) taken.push_back(h->controller_index);
    const int slot = app::free_controller_slot(taken);
    app::LaunchPlan chosen;
    auto session = make_session(index, std::move(paks), cable, place, slot, m_next_serial, &chosen, link, copy);
    if (!session) return false;
    auto h = std::make_unique<Handheld>();
    h->serial = m_next_serial++;
    h->game = index;
    h->copy = copy ? copy->copy : 1;
    h->sgb = h->drawn_sgb = chosen.super_game_boy;
    h->sgb_border = m_cfg.sgb_border; // as it starts; a change in Settings reaches the next start
    if (g.game.ds()) h->ds_shape = cart_shape(g.game, false); // as it starts; kept until it ends
    // Started connected on Gambatte, where it would otherwise be a Super Game Boy: an unplug offers it
    // the way back as well, not only the partner that restarted for the cable.
    h->from_sgb = chosen.from_sgb;
    h->link_core = app::is_link_core(chosen.core); // a cart started connected: on gpSP from its first frame
    if (m_runtime) h->controller_index = slot;
    h->session = std::move(session);
    h->session->start();
    // The first cart leaves the shelf; later ones leave the top row.
    if (m_hh.empty()) {
        h->fly_from = m_flight_from;
        m_stage_t = 0;
        m_fps_t = 0;
    } else if (index < (int)m_row_carts.size()) {
        h->fly_from = m_row_carts[index];
    }
    m_hh.push_back(std::move(h));
    m_focus = app::focus_after_start((int)m_hh.size()); // a newly started game takes focus
    m_pending_game_focus = m_hh.back()->serial;
    if (m_tab != Tab::Library) switch_tab(Tab::Library);
    m_zone = Zone::Content;
    close_handheld_menu();
    m_cable_menu = 0;
    m_cart_menu = -1;
    PV_LOG("Play: %s (save %s) on %s%s, %zu running", app::copies::session_id(g.game.id, m_hh.back()->copy).c_str(),
           m_hh.back()->session->save_id().c_str(), chosen.core.c_str(), chosen.super_game_boy ? " as a Super Game Boy" : "",
           m_hh.size());
    return true;
}

std::unique_ptr<app::Session> HostApp::make_session(int index, std::vector<app::PakCart> paks, bool cable, app::StageSlot place,
                                                    int controller_index, uint64 link_id, app::LaunchPlan* chosen,
                                                    const LinkStart* link, const CopyStart* copy) {
    const app::InstalledGame& g = m_games[index];
    // A second copy plays the save it was given (picked by the player, kept across a restart); the
    // first copy plays the cartridge's.
    const std::string save_id = app::copies::save_to_play(copy, m_library->cartridge_save(g.game.id));
    const int copy_no = copy ? copy->copy : 1;
    if (m_library->is_locked(save_id)) {
        show_toast(tr(Str::SvLockedToast));
        g_ui.play(Sfx::Error);
        PV_LOG("Play: %s refused, save %s is in use", g.game.id.c_str(), save_id.c_str());
        return nullptr;
    }
    // Red and Blue with no cable: mGBA as a Super Game Boy; with one, and every other game: its own core.
    // A linked Game Boy Advance game: the link core, as host or client.
    const app::LaunchPlan choice = launch_plan(index, launch_request(cable, link));
    if (chosen) *chosen = choice;
    app::SessionSettings s;
    s.game = g;
    s.use_plan(choice);
    s.sgb_border = m_cfg.sgb_border;
    s.fast_ratio = app::fast_speed_from(m_cfg.fast_speed); // Settings' speed, for this start (a change reaches the next)
    // A DS game that starts again keeps the arrangement its handheld is drawn with.
    const Handheld* again = handheld_by_serial(link_id);
    s.ds_side = g.game.ds() && (again ? again->ds_shape : cart_shape(g.game, false)) == app::ScreenShape::DsSide;
    if (g.game.ds()) s.ds_files = ds_system_files();
    s.ds_wifi = g.game.ds() && wifi_box(link_id);
    if (choice.netplay != app::NetplayRole::None) {
        s.netplay_port = link->port;
        s.wireless = link->wireless;
    }
    s.save_id = save_id;
    s.paks = std::move(paks);
    s.volume = 0; // fades in as it takes focus
    s.muted = true;
    s.placeholder = m_opts.placeholder_games; // a check's pictures: no game starts, so no runtime is asked
    // The player's keys, for the game's runtime or the placeholder's legend.
    std::array<int, 8> keys{};
    for (int b = 0; b < app::kGbButtonCount && b < (int)keys.size(); b++) {
        const int key = m_cfg.bindings.key[b];
        keys[b] = key == app::kNoBinding ? 0 : key;
    }
    if (s.placeholder) s.placeholder_keys = keys;
    if (m_runtime && !s.placeholder) {
        if (m_fw && m_fw->status().working) {
            show_toast(tr(Str::FwWaiting));
            return nullptr;
        }
        // The game runtime plays it: RetroArch reads its level from the config, from Settings.
        app::RuntimeGame rt;
        const auto& pins = m_runtime->pins();
        rt.install = m_runtime->paths().install;
        rt.exe = rt.install / platform::path_from_utf8(pins.executable);
        for (const auto& [core, rel] : pins.cores)
            if (core == choice.core) rt.core = rt.install / platform::path_from_utf8(rel);
        // A GameCube game plays in Dolphin, part of the same runtime.
        if (g.game.gamecube()) {
            rt.core.clear();
            if (!g.source.inner.empty()) { // Dolphin reads a disc only from a file of its own
                show_toast(tr(Str::RomsZippedDisc));
                g_ui.play(Sfx::Error);
                PV_LOG("Play: %s refused, its disc is inside a .zip", g.game.id.c_str());
                return nullptr;
            }
            if (pins.dolphin.present()) rt.dolphin = (rt.install / platform::path_from_utf8(pins.dolphin.executable)).make_preferred();
            if (std::error_code ec; rt.dolphin.empty() || !std::filesystem::is_regular_file(rt.dolphin, ec)) {
                show_toast(tr(m_rt.installed_set < pins.set_version ? Str::PlayNeedsRuntimeUpdate : Str::PlayRuntimeDamaged));
                g_ui.play(Sfx::Error);
                PV_LOG("Play: %s refused, the game runtime has no Dolphin (installed set %d)", g.game.id.c_str(), m_rt.installed_set);
                return nullptr;
            }
            // The Game Boy Advance in port 2 needs the player's BIOS.
            if (!s.paks.empty()) {
                const std::optional<app::RomSource> bios = gba_bios_source();
                if (!bios) {
                    show_toast(tr(Str::GbaPortNoBios));
                    g_ui.play(Sfx::Error);
                    PV_LOG("Play: %s refused, a Game Boy Advance in port 2 without a BIOS", g.game.id.c_str());
                    return nullptr;
                }
                s.gba_bios = *bios;
                for (app::PakCart& p : s.paks) p.port = app::dolphin::kGbaPort;
            }
        } else if (std::error_code ec; rt.core.empty() || !std::filesystem::is_regular_file(rt.core, ec)) {
            // A core this version pins that the installed runtime does not have: an install from before
            // it was pinned waits for the runtime's update; any other is damaged (Check files, Repair).
            show_toast(tr(m_rt.installed_set < pins.set_version ? Str::PlayNeedsRuntimeUpdate : Str::PlayRuntimeDamaged));
            g_ui.play(Sfx::Error);
            PV_LOG("Play: %s refused, the game runtime has no %s core (installed set %d)", g.game.id.c_str(),
                   choice.core.c_str(), m_rt.installed_set);
            return nullptr;
        }
        rt.owner = s3d::Platform::Windows::Window::GetHWND();
        if (is_n64(index)) { // the TV's screen; Stadium and the GameCube games run alone
            const app::TvLayout l = app::tv_layout(page_w(), (int)page_h(), px(124));
            rt.width = (int)l.screen.w;
            rt.height = (int)l.screen.h;
            // Where Dolphin's windows are on the screen when they first open (they open minimised and
            // are then put exactly over the TV and the Game Boy Advance screen).
            const Point origin = client_on_screen(Point{0, g_ui.page_top});
            rt.tv_x = origin.x + (int)l.screen.x;
            rt.tv_y = origin.y + (int)l.screen.y;
            const app::StageRect gba = app::gba_beside_tv(l, page_w(), (int)page_h(), px(24));
            rt.gba_x = origin.x + (int)gba.x;
            rt.gba_y = origin.y + (int)gba.y;
            rt.gba_width = (int)gba.w;
            rt.gba_height = (int)gba.h;
        } else {
            // The whole multiple of the place it will stand in, for the core it starts on.
            const app::ScreenShape shape = cart_shape(g.game, choice.super_game_boy);
            const RectF scr = handheld_screen(RectF{0, 0, 0, 0}, place.picture, shape);
            rt.width = (int)scr.w;
            rt.height = (int)scr.h;
        }
        rt.keys = keys;
        rt.controller_index = controller_index;
        rt.force_mute = m_opts.mute;
        rt.test_channel = m_opts.test_pads && m_opts.mute;
        // None in muted runs (an inert one for the checks), and none for a second copy: one account
        // never runs one game twice at once, and an unlock is never counted twice.
        rt.account = app::copies::account_for_copy(copy_no, session_account());
        if (!app::copies::copy_gets_account(copy_no)) PV_LOG("Play: %s plays without achievements: they count in one copy at a time",
                    app::copies::session_id(g.game.id, copy_no).c_str());
        rt.account_live = m_ra_live;
        // Never hardcore on the link core (achievements are off there); a save that was played
        // linked plays in hardcore on mGBA again, as the player chose.
        if (rt.account && rt.account->achievements()) rt.account->hardcore = app::session_hardcore(rt.account->hardcore, choice.on_link_core);
        s.runtime = rt;
        const app::GameGain gain = app::game_gain(1.0, m_cfg.app_volume, m_opts.mute); // a new game takes focus
        s.volume = m_cfg.app_volume;
        s.muted = gain.muted;
    }
    // Its cable goes through the relay; the handheld's serial is its number there (the same
    // serial when it starts again on the other core).
    s.link_id = link_id;
    s.relay = &m_relay;
    return std::make_unique<app::Session>(*m_library, s);
}

app::LaunchRequest HostApp::launch_request(bool cable, const LinkStart* link) const {
    return app::launch_request(cable, link != nullptr, link ? link->role : app::NetplayRole::None);
}

app::LaunchSettings HostApp::launch_settings() const {
    app::LaunchSettings s;
    s.sgb_allowed = sgb_allowed();
    s.signed_in = catch_signed_in();
    return s;
}

app::LaunchPlan HostApp::launch_plan(int index, const app::LaunchRequest& request, const app::LaunchSave& save) const {
    return app::plan_launch(m_games[index].game, request, launch_settings(), save);
}

void HostApp::request_turn_off(Handheld& h) {
    if (!h.session || h.off_t >= 0) return;
    close_handheld_menu();
    if (h.restart != Handheld::Restart::None && !h.off_wanted) {
        // Turned off while it turns off to start again: it ends instead (its save is stored as for any turn off).
        h.off_wanted = true;
        PV_LOG("restart: %s turned off by the player: it does not start again", h.session->instance_id().c_str());
        g_ui.play(Sfx::Tick);
        return;
    }
    if (h.session->turn_off_requested()) {
        // A second Turn off while the game is still saving: warn first.
        m_modal = Modal::MidSave;
        m_midsave_serial = h.serial;
        m_midsave_instance = h.session->instance_id();
        m_modal_t = 0;
        m_modal_focus = app::nav::footer_first_focus(true); // Keep waiting: turning off now loses the save
        g_ui.play(Sfx::Prompt);
        return;
    }
    h.session->request_turn_off();
    g_ui.play(Sfx::Tick);
}

void HostApp::update_handhelds() {
    if (m_hh.empty()) {
        // The shelf has been drawn once with the waiting cart selected: it flies from there.
        // A dialog that is open comes first: Stadium has one of its own.
        if (m_modal == Modal::None && m_pending.waiting()) {
            const std::string id = m_pending.game().id;
            const app::Held next = m_pending.take(0, m_games);
            if (next.answer == app::HeldAnswer::Go) start_game(next.index);
            else held_game_now(app::HeldGame{id}, "the waiting start"); // it left the shelf: told
        }
        if (m_hh.empty()) return;
    }
    m_stage_t += g_ui.dt;
    for (size_t i = 0; i < m_hh.size(); i++) update_handheld(*m_hh[i], (int)i);

    // A handheld whose power-off animation is over leaves the stage; its dialog
    // (or toast) follows, one dialog at a time.
    for (int i = 0; i < (int)m_hh.size();) {
        Handheld& h = *m_hh[i];
        if (h.off_t < 0 || h.off_t < g_ui.dur(kPowerOff + kDrop)) {
            i++;
            continue;
        }
        const bool cleanly = h.ended && h.ended->end == app::SessionEnd::TurnedOff;
        if (!cleanly && m_pending.waiting()) PV_LOG("a game did not end cleanly: the waiting start is cancelled");
        m_pending.game_ended(cleanly);
        if (h.ended && !cleanly)
            m_endings.emplace_back(h.game >= 0 && h.game < (int)m_games.size() ? app::copies::session_id(m_games[h.game].game.id, h.copy) : std::string(),
                                   *h.ended);
        else if (h.ended && !h.ended->backup_error.empty()) show_toast(tr(Str::BackupFailedToast));
        if (m_menu_serial == h.serial) close_handheld_menu();
        if (m_volume_serial == h.serial) close_volume();
        m_hh.erase(m_hh.begin() + i);
        m_focus = app::focus_after_stop(m_focus, i, (int)m_hh.size());
        if (m_hh.empty()) {
            m_tab_t = 0;
            m_cart_menu = -1;
            if (m_zone == Zone::Row) m_zone = Zone::Content;
        }
    }
    log_frame_rates();
}

void HostApp::update_handheld(Handheld& h, int index) {
    const double dt = g_ui.dt;
    h.play_t += dt;
    if (!h.seat_played && h.play_t >= g_ui.dur(kSeat)) {
        g_ui.play(Sfx::Seat);
        h.seat_played = true;
    }
    if (!h.power_played && h.play_t >= g_ui.dur(kSeat) + 0.05) {
        g_ui.play(Sfx::PowerOn);
        h.power_played = true;
    }
    // With a fixed UI step (pictures of the motion), the screens stay as before the first picture.
    if (h.session && m_opts.ui_step <= 0 && h.session->take_frame(h.frame, h.frame_seq)) {
        if (h.img.width() != (int32)h.frame.width || h.img.height() != (int32)h.frame.height) {
            h.img = Image{(size_t)h.frame.width, (size_t)h.frame.height};
            std::memcpy(h.img.data(), h.frame.rgba.data(), h.frame.rgba.size());
            h.tex = DynamicTexture{h.img};
        } else {
            std::memcpy(h.img.data(), h.frame.rgba.data(), h.frame.rgba.size());
            h.tex.fill(h.img);
        }
        h.frame_seq = h.frame.sequence;
        h.have_frame = true;
    }

    // Only the focused handheld is audible; a focus change crossfades.
    const bool focused = app::is_audible(index, m_focus, h.off_t >= 0);
    h.audio = app::fade_toward(h.audio, focused ? 1.0 : 0.0, dt, kAudioFade);
    if (h.session) {
        const app::GameGain gain = app::game_gain(h.audio, m_cfg.app_volume, m_opts.mute);
        h.session->set_volume(gain.volume, gain.muted);
    }
    const bool glow = focused && m_zone == Zone::Content && page_has_keys() && !m_host_has_game_keys;
    h.glow = app::fade_toward(h.glow, glow ? 1.0 : 0.0, dt, g_ui.animations ? kGlowFade : kQuickFade);

    // Turned off to start again on the other core: the new session takes over the same handheld.
    if (h.session && h.session->finished() && h.off_t < 0 && h.restart != Handheld::Restart::None) {
        const auto out = h.session->outcome();
        const app::RelaunchStep step =
            app::relaunch_step(out ? out->end : app::SessionEnd::None, out ? out->commit_error : std::string(), h.ra_end_seen,
                               m_closing || m_modal == Modal::ConfirmClose, h.off_wanted);
        if (step == app::RelaunchStep::Wait) return; // its last unlocks are taken first (poll_progress, next frame)
        if (step == app::RelaunchStep::Start && gen3_link_waits(h)) return; // a link client waits for its host's port
        if (step == app::RelaunchStep::Start && relaunch(h)) return;
        if (step == app::RelaunchStep::End)
            PV_LOG("restart: %s is not started again (%s)", h.session->instance_id().c_str(),
                   h.off_wanted ? "turned off by the player" : m_closing || m_modal == Modal::ConfirmClose ? "the app is closing"
                                                                                                          : "it did not turn off cleanly");
    }
    if (h.restarting && h.session && (h.session->window_shown() || h.session->finished())) {
        h.restarting = false;
        h.drawn_sgb = h.sgb;
        PV_LOG("restart: %s shows again %.1f s after the restart was asked", h.session->instance_id().c_str(),
               Scene::Time() - h.restart_t);
        // The keyboard stays with the focused game: a game started again in the background never takes it.
        if (m_focus >= 0 && m_focus < (int)m_hh.size() && m_modal == Modal::None) m_pending_game_focus = m_hh[m_focus]->serial;
    }
    if (h.session && h.session->finished() && h.off_t < 0) {
        h.restart = Handheld::Restart::None;
        h.restarting = false;
        h.drawn_sgb = h.sgb;
        h.ended = h.session->outcome();
        if (h.ended) settle_gifts(h, *h.ended);
        h.off_t = 0;
        if (m_pending_game_focus == h.serial) m_pending_game_focus = 0;
        if (m_menu_serial == h.serial) close_handheld_menu();
        if (m_modal == Modal::MidSave && m_midsave_serial == h.serial) m_modal = Modal::None, m_midsave_serial = 0;
        g_ui.play(Sfx::PowerOff);
        // Focus moves to the nearest neighbour that still runs.
        if (index == m_focus) {
            std::vector<bool> live;
            for (size_t j = 0; j < m_hh.size(); j++)
                live.push_back((int)j != index && m_hh[j]->off_t < 0 && m_hh[j]->session &&
                               !m_hh[j]->session->finished());
            const int next = app::nearest_live(live, index);
            if (next >= 0) m_focus = next;
        }
    }
    if (h.off_t >= 0) h.off_t += dt;
}

// Every 10 s while two or more games run: each game's frame rate, from its frame numbers.
void HostApp::log_frame_rates() {
    m_fps_t += g_ui.dt;
    if (m_fps_t < kFpsLogEvery) return;
    m_fps_t = 0;
    const double now = Scene::Time();
    std::string line;
    for (auto& h : m_hh) {
        if (m_hh.size() < 2 || !h->have_frame || h->off_t >= 0 || !h->session) {
            h->log_time = -1;
            continue;
        }
        if (h->log_time >= 0 && now > h->log_time) {
            char buf[96];
            std::snprintf(buf, sizeof buf, "%s%s %.1f fps", line.empty() ? "" : ", ", h->session->instance_id().c_str(),
                          (double)(h->frame_seq - h->log_seq) / (now - h->log_time));
            line += buf;
        }
        h->log_seq = h->frame_seq;
        h->log_time = now;
    }
    if (!line.empty())
        PV_LOG("frame rate: %s; slowest UI frame %.1f ms (work %.1f ms)", line.c_str(), m_slow_frame * 1000,
               m_slow_work * 1000);
    m_slow_frame = m_slow_work = 0;
}

double HostApp::stage_reveal() const {
    if (m_hh.empty()) return 1.0;
    double reveal = ease_out(g_ui.animations ? m_stage_t / kCollapse : 1.0);
    // When the last game turns off, the top row slides away while its cart flies back.
    bool all_off = true;
    double least = 1e9;
    for (const auto& h : m_hh) {
        if (h->off_t < 0) all_off = false;
        else least = std::min(least, h->off_t);
    }
    if (all_off) reveal = std::min(reveal, 1.0 - ease_out(g_ui.animations ? (least - kPowerOff) / kDrop : 1.0));
    return reveal;
}

// ---------------------------------------------------------------------------
// stage
// ---------------------------------------------------------------------------

void HostApp::draw_stage() {
    if (Handheld* h = stadium()) {
        m_shells.clear();
        draw_stadium_stage(*h);
        return;
    }
    const double W = page_w(), H = page_h();
    const double dt = g_ui.dt;
    const int n = (int)m_hh.size();
    std::vector<app::ScreenShape> shapes;
    for (const auto& h : m_hh) shapes.push_back(shape_of(*h));
    const auto slots = stage_slots(shapes, m_focus);

    // Shelf collapsing away while the first game boots.
    bool any_on = false;
    for (const auto& h : m_hh) any_on = any_on || h->off_t < 0;
    const double collapse = g_ui.animations ? clamp01(m_stage_t / kCollapse) : 1.0;
    if (collapse < 1.0 && any_on) draw_shelf(1.0 - ease_out(collapse), -px(160) * ease_out(collapse));

    // Handhelds slide to their places when one starts or stops.
    const double follow = g_ui.animations ? 1.0 - std::exp(-dt * 4.0 / kSlide) : 1.0;
    std::vector<RectF> shells(n);
    for (int i = 0; i < n; i++) {
        Handheld& h = *m_hh[i];
        const double tx = slots[i].x, ty = slots[i].y, tp = slots[i].picture;
        if (!h.placed) {
            h.x = tx;
            h.y = ty;
            h.p = tp;
            h.placed = true;
        } else {
            h.x += (tx - h.x) * follow;
            h.y += (ty - h.y) * follow;
            h.p += (tp - h.p) * follow;
            if (std::abs(tx - h.x) < 0.5) h.x = tx;
            if (std::abs(ty - h.y) < 0.5) h.y = ty;
            if (std::abs(tp - h.p) < 0.01) h.p = tp;
        }
        const app::ShellGeometry geo = geometry_of(h);
        const double sw = geo.w, sh = geo.h;
        const double sy = std::round(h.y);
        // Rises in on start and drops away on power off.
        const double rise = g_ui.animations ? ease_out(h.play_t / kSeat) : 1.0;
        double drop = 0;
        if (h.off_t >= 0) drop = g_ui.animations ? ease_out((h.off_t - kPowerOff) / kDrop) : 1.0;
        const double dy = (1.0 - rise) * (H - sy + px(40)) + drop * (H - sy + px(40));
        shells[i] = RectF{std::round(h.x), sy + dy, sw, sh};
    }

    // Draw the focused handheld last so it sits on top where they overlap.
    std::vector<int> order;
    for (int i = 0; i < n; i++)
        if (i != m_focus) order.push_back(i);
    if (m_focus >= 0 && m_focus < n) order.push_back(m_focus);

    for (int i : order) {
        Handheld& h = *m_hh[i];
        const double hs = geometry_of(h).unit;
        double off_line = 0; // 0..1 screen shrink
        if (h.off_t >= 0) off_line = g_ui.animations ? clamp01(h.off_t / kPowerOff) : 1.0;
        const bool powered = h.play_t >= g_ui.dur(kSeat) && off_line < 1.0;
        double open = g_ui.animations ? clamp01((h.play_t - kSeat) / kPowerOn) : 1.0;
        if (h.off_t >= 0) open = 1.0 - off_line;
        const bool audible = app::is_audible(i, m_focus, h.off_t >= 0) && m_cfg.app_volume > 0;
        draw_handheld(h, shells[i], powered, open, audible);
        draw_fast_tag(h, shells[i], geometry_of(h).unit * 0.62);
        // Where a game in the game runtime shows its own window this frame (see place_game_windows).
        h.screen = handheld_screen(shells[i], h.p, shape_of(h));
        h.screen_open = powered && open >= 1.0;
        h.settled = h.x == slots[i].x && h.y == slots[i].y && h.p == slots[i].picture && h.play_t >= g_ui.dur(kSeat) &&
                    h.off_t < 0;
        if (h.settled && m_opts.data_dir && h.session) {
            const std::string where = fmt_rect(h.screen) + " x" + std::to_string(slots[i].picture);
            if (where != h.screen_logged) {
                h.screen_logged = where;
                PV_LOG("%s: screen %s on a %.0fx%.0f page, shell %s (%s)", h.session->instance_id().c_str(), where.c_str(), W, H,
                       fmt_rect(shells[i]).c_str(),
                       shape_of(h) == app::ScreenShape::GameBoyAdvance ? "Game Boy Advance"
                       : shape_of(h) == app::ScreenShape::PokemonMini  ? "Pokémon mini"
                       : shape_of(h) == app::ScreenShape::SuperGameBoy ? "Super Game Boy"
                       : shape_of(h) == app::ScreenShape::DsStacked    ? "Nintendo DS, stacked"
                       : shape_of(h) == app::ScreenShape::DsSide       ? "Nintendo DS, side by side"
                                                                        : "Game Boy");
            }
        }

        // The cart flies from the shelf or the top row into the slot.
        const double fly = g_ui.animations ? ease_out(h.play_t / kSeat) : 1.0;
        if (fly < 1.0 && h.game >= 0 && h.fly_from.w > 0) {
            const auto& g = m_games[h.game];
            const RectF& sh = shells[i];
            const bool gba = game_is_gba(h.game);
            const RectF to = gba ? RectF{sh.x + sh.w / 2 - 130 * hs, sh.y - 36 * hs, 260 * hs, 191 * hs}
                                 : RectF{sh.x + sh.w / 2 - 150 * hs, sh.y - 36 * hs, 300 * hs, 345 * hs};
            const RectF r{Math::Lerp(h.fly_from.x, to.x, fly), Math::Lerp(h.fly_from.y, to.y, fly),
                          Math::Lerp(h.fly_from.w, to.w, fly), Math::Lerp(h.fly_from.h, to.h, fly)};
            draw_cartridge(r, cart_art(g.game), false);
        }
    }

    // Key caps on their controls, once every shell and picture of this frame is placed (the one under
    // the pointer last, as its card may lie over a neighbour's shell).
    {
        std::vector<RectF> screens;
        for (const auto& hh : m_hh)
            if (hh->screen.w > 0) screens.push_back(hh->screen);
        int over = -1;
        for (auto it = order.rbegin(); it != order.rend() && over < 0; ++it)
            if (shells[*it].mouseOver()) over = *it;
        for (int i : order)
            if (i != over) draw_handheld_caps(*m_hh[i], shells[i], false, screens, shells);
        if (over >= 0) draw_handheld_caps(*m_hh[over], shells[over], true, screens, shells);
        draw_stage_legend(shells, screens, over);
    }

    m_shells = shells;
    // Cables lie above the shells and their ports, but behind the handhelds in between.
    layout_gift_boxes(shells);
    layout_cables(shells);
    draw_gift_boxes();
    draw_cables();
    draw_cable_menu();

    draw_charms(shells, false);
    draw_stage_volume(shells, order);

    // Menu beside its handheld, then clicks on the handhelds themselves.
    if (m_menu_open) {
        Handheld* mh = handheld_by_serial(m_menu_serial);
        int mi = -1;
        for (int i = 0; i < n; i++)
            if (m_hh[i].get() == mh) mi = i;
        if (mh && mh->off_t < 0 && mi >= 0) draw_handheld_menu(*mh, shells[mi], mi == 0 && n > 1);
        else close_handheld_menu();
    }
    // While the cart menu is open, a click either lands in it or closes it.
    const bool cart_menu_click = m_cart_menu >= 0 && mouse_down();
    int hover = -1;
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        if (m_hh[*it]->off_t < 0 && shells[*it].mouseOver()) {
            hover = *it;
            break;
        }
    }
    if (!cart_menu_click && hover >= 0 && feel(shells[hover]).fired) click_running_game(hover, kSeat + kPowerOn);
    // The first three times: after 600 ms on a shell, how its screen and shell answer a click.
    if (hover >= 0 && !g_ui.mouse_consumed && (m_cfg.shell_tips < 3 || m_shell_tip_showing) && !m_menu_open &&
        m_hh[hover]->live())
        tooltip_offer(tipkey::kShell | m_hh[hover]->serial, shells[hover], tr(Str::TipShell), false, 0.6);
    // A press on no handheld and no control of the stage: the host is picked on purpose.
    if (mouse_down() && hover < 0 && !cart_menu_click && !g_ui.mouse_consumed && g_ui.press.owner() == 0)
        m_stage_empty_press = true;
    if (hover >= 0 && !g_ui.mouse_consumed) Cursor::RequestStyle(CursorStyle::Hand);
}

void HostApp::close_volume() {
    if (m_volume_dragging) save_config();
    m_volume_dragging = false;
    m_volume_serial = 0;
}

void HostApp::draw_stage_volume(const std::vector<RectF>& shells, const std::vector<int>& order) {
    if (!page_has_keys() || m_cable_menu || m_cart_menu >= 0) {
        close_volume();
        return;
    }

    const Theme& theme = T();
    const auto badge = [&](int i) {
        const app::ShellGeometry g = geometry_of(*m_hh[i]);
        return Circle{shells[i].pos + Vec2{g.speaker_x, g.speaker_y}, g.speaker_r};
    };
    int clicked_badge = -1, hovered_badge = -1;
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        const int i = *it;
        if (!m_hh[i]->live()) continue;
        const Circle speaker = badge(i);
        const bool over = speaker.mouseOver();
        note_clickable(speaker.boundingRect());
        const Feel press = feel(tipkey::kSpeaker | m_hh[i]->serial, over);
        if (press.hover > 0) speaker.drawFrame(px(2), 0, with_alpha(theme.focus, press.hover));
        if (press.press > 0) speaker.draw(with_alpha(theme.focus, 0.15 * press.press));
        if (press.fired) clicked_badge = i;
        if (over && !g_ui.mouse_consumed) {
            hovered_badge = i;
            Cursor::RequestStyle(CursorStyle::Hand);
            g_ui.mouse_consumed = true;
        }
    }
    if (clicked_badge >= 0) {
        const uint64 serial = m_hh[clicked_badge]->serial;
        const bool reopen = m_volume_serial != serial;
        close_volume();
        if (reopen) {
            close_handheld_menu();
            m_volume_serial = serial;
        }
    }
    if (!m_volume_serial) {
        // After 500 ms of hover, beside the badge and clear of every game screen (draw_tooltips).
        if (hovered_badge >= 0)
            tooltip_offer(tipkey::kSpeaker | m_hh[hovered_badge]->serial, badge(hovered_badge).boundingRect(),
                          tr(Str::VolumeTooltip), false);
        return;
    }

    const auto it = std::find_if(order.begin(), order.end(), [&](int i) { return m_hh[i]->serial == m_volume_serial; });
    if (it == order.end() || !m_hh[*it]->live()) {
        close_volume();
        return;
    }

    const RectF shell = shells[*it];
    std::vector<app::StageRect> screens;
    for (const auto& hh : m_hh) screens.push_back({hh->screen.x, hh->screen.y, hh->screen.w, hh->screen.h});
    std::vector<app::StageRect> others;
    for (const RectF& r : shells) others.push_back({r.x, r.y, r.w, r.h});
    const auto room = app::volume_panel({shell.x, shell.y, shell.w, shell.h}, screens, *it, page_w(), page_h(), g_ui.u, others,
                                        stage_keep_clear());
    const RectF panel{room.x, room.y, room.w, room.h};
    if (!panel.w) {
        if (mouse_down() && !g_ui.mouse_consumed) close_volume();
        return;
    }
    if (m_opts.mute && m_opts.data_dir && (clicked_badge >= 0 || m_last_volume_serial != m_volume_serial)) {
        PV_LOG("volume popup %.0f,%.0f %.0fx%.0f clear of %zu screens", panel.x, panel.y, panel.w, panel.h, m_hh.size());
        m_last_volume_serial = m_volume_serial;
    }
    const bool over = panel.mouseOver();
    if (mouse_down() && !over && !g_ui.mouse_consumed) {
        close_volume();
        g_ui.mouse_consumed = true;
        return;
    }
    panel.rounded(px(18)).draw(theme.surface);
    panel.rounded(px(18)).drawFrame(px(2), 0, theme.focus_edge);
    text_center(Format(m_cfg.app_volume) + U"%", 20, Vec2{panel.center().x, panel.y + px(22)}, theme.ink);
    const RectF track{panel.center().x - px(20), panel.y + px(39), px(40), panel.h - px(87)};
    const auto knob_y = [&] { return track.bottomY() - track.h * m_cfg.app_volume / 100.0; };
    const RectF guide{track.center().x - px(3), track.y, px(6), track.h};
    guide.rounded(px(3)).draw(theme.surface_alt);
    for (int step = 0; step <= 10; ++step) {
        const double tick_y = track.y + step * track.h / 10;
        Line{track.rightX() - px(5), tick_y, track.rightX(), tick_y}.draw(px(1), theme.ink_muted);
    }
    Circle{track.center().x, knob_y(), px(9)}.draw(theme.focus);
    if (track.mouseOver() && mouse_down() && !g_ui.mouse_consumed) m_volume_dragging = true;
    if (m_volume_dragging) {
        if (mouse_held()) set_app_volume((int)std::round((track.bottomY() - Cursor::PosF().y) * 100 / track.h));
        else {
            m_volume_dragging = false;
            save_config();
        }
    }
    const int delta = (nav_up() || nav_right() ? 10 : 0) - (nav_down() || nav_left() ? 10 : 0) -
                      (over ? 10 * (int)Mouse::Wheel() : 0);
    if (delta) {
        set_app_volume(m_cfg.app_volume + delta);
        save_config();
    }

    const RectF mute{panel.x + px(8), panel.bottomY() - px(39), panel.w - px(16), px(31)};
    if (pill_button(mute, tr(m_cfg.app_volume ? Str::VolumeMute : Str::VolumeUnmute), ButtonKind::Secondary, false, true, 18)) {
        set_app_volume(m_cfg.app_volume ? 0 : m_cfg.last_app_volume);
        save_config();
    }
    if (over || m_volume_dragging) g_ui.mouse_consumed = true;
}

void HostApp::click_running_game(int index, double boot_animation) {
    Handheld& h = *m_hh[index];
    if (h.play_t < g_ui.dur(boot_animation)) {
        // A click during the boot animation only skips it (and focuses that handheld).
        h.play_t = boot_animation;
        m_zone = Zone::Content;
        set_focus(index);
    } else if (index != m_focus) {
        m_zone = Zone::Content; // a click on an unfocused handheld focuses it
        close_handheld_menu();
        set_focus(index);
    } else if (m_zone != Zone::Content) {
        m_zone = Zone::Content;
        g_ui.play(Sfx::Tick);
    } else if (h.session && h.session->turn_off_requested()) {
        request_turn_off(h); // still saving: offer Turn off anyway
    } else if (m_menu_open && m_menu_serial == h.serial) {
        close_handheld_menu();
        g_ui.play(Sfx::Tick);
    } else {
        open_handheld_menu(h, -1); // a click on the focused handheld opens its menu
        g_ui.play(Sfx::Tick);
    }
}

bool HostApp::game_windows_covered() const {
    return m_tab != Tab::Library || m_modal != Modal::None || m_dex_open || m_dex_k > 0 || m_menu_open || m_cart_menu >= 0 ||
           m_cable_menu != 0 || m_page_t >= 0 || m_drag_cart >= 0 ||
           m_drag_back >= 0 || (m_bc_k > 0 && !m_bc_beside); // the achievements panel opens over the stage (unless beside the games)
}

// A game shows its own window exactly over its drawn screen, only when the
// power-on line has fully opened, its first frame is there (the window thread checks) and nothing
// of the host is drawn over that place. Otherwise the host draws its last still there.
void HostApp::place_game_windows() {
    const bool covered = game_windows_covered();
    if (covered != m_last_windows_covered && running() && m_opts.mute && m_opts.data_dir) {
        // The games keep running beneath; the focused one keeps its sound (its level before muting).
        const double sound = m_focus >= 0 && m_focus < (int)m_hh.size() ? m_hh[m_focus]->audio : 0.0;
        PV_LOG("game windows %s; focused game %d (sound level %.2f)", covered ? "covered by host overlay" : "uncovered",
               m_focus + 1, sound);
    }
    m_last_windows_covered = covered;
    // The game window is placed in the window's inside, where the page starts below the title strip.
    // The size handed on is the one this frame was laid out for (the engine's picture), not the
    // window's inside now: the game's window thread compares the two and shows the still in its
    // place while they differ (a resize, maximise, fullscreen), so a layout a frame late never
    // puts the game window in the wrong place.
    const Size client = Scene::Size();
    const int top = g_ui.page_top;
    for (auto& hp : m_hh) {
        Handheld& h = *hp;
        if (!h.session) continue;
        const RectF& r = h.screen;
        // Not while the fullscreen view's picture moves: the still is drawn where the motion has it.
        const bool visible = !covered && r.w > 0 && h.screen_open && h.settled && h.off_t < 0 &&
                             !h.session->turn_off_requested() && m_opts.ui_step <= 0 && !m_solo_mo.hides(h.serial);
        // Its screen drawn under the host's own layer (a menu, a dialog, the Pokédex): the still there
        // follows the game. Not while it saves to turn off or starts again (the game is not there), nor
        // in the checks' fixed-step pictures.
        const bool live = !visible && r.w > 0 && h.screen_open && h.off_t < 0 && !h.session->turn_off_requested() &&
                          h.restart == Handheld::Restart::None && !h.restarting && m_opts.ui_step <= 0;
        const bool was_shown = h.session->window_shown();
        if (was_shown && !visible && m_opts.mute && m_opts.data_dir)
            PV_LOG("game screen showing still: %s", h.session->instance_id().c_str());
        h.session->place_window((int)r.x, (int)r.y + top, (int)r.w, (int)r.h, client.x, client.y, visible, live);
        const RectF& g = h.gba_screen;
        if (g.w > 0 || h.session->gba_window_shown())
            h.session->place_gba_window((int)g.x, (int)g.y + top, (int)g.w, (int)g.h, client.x, client.y, visible && g.w > 0);
        h.last_screen = h.screen;
        h.last_gba_screen = h.gba_screen;
        h.screen = RectF{0, 0, 0, 0};
        h.gba_screen = RectF{0, 0, 0, 0};
    }
    m_last_page = Vec2{page_w(), page_h()};
    // The fullscreen view's motion goes on (it ends where it is drawn; at the latest here).
    // A frame at most a 30th of a second on: the frame that turns the window fullscreen, or back,
    // takes long, and the motion would skip half its way.
    if (solo_flying()) {
        const motion::SoloMotion was = m_solo_mo;
        if (!m_solo_mo.step(g_ui.dt) && m_opts.data_dir)
            PV_LOG("game fullscreen motion: %s not drawn to its end, ended after %d frame(s), %.0f ms", motion::solo_kind_name(was.kind),
                   was.frames + 1, was.t * 1000);
    }
}

app::ScreenShape HostApp::cart_shape(const app::CatalogGame& g, bool super_game_boy) const {
    if (g.gba()) return app::ScreenShape::GameBoyAdvance;
    if (g.mini()) return app::ScreenShape::PokemonMini;
    // A DS game that starts now: its arrangement from Settings, Auto by what fits the stage.
    if (g.ds()) return app::ds_shape(app::ds_arrangement_from(m_cfg.ds_layout), page_w(), page_h(), px(124));
    return app::game_boy_shape(super_game_boy, m_cfg.sgb_border);
}

app::ScreenShape HostApp::shape_of(const Handheld& h, bool drawn) const {
    if (game_is_gba(h.game)) return app::ScreenShape::GameBoyAdvance;
    if (h.game >= 0 && h.game < (int)m_games.size() && m_games[h.game].game.mini()) return app::ScreenShape::PokemonMini;
    if (h.game >= 0 && h.game < (int)m_games.size() && m_games[h.game].game.ds()) return h.ds_shape;
    return app::game_boy_shape(drawn ? h.drawn_sgb : h.sgb, h.sgb_border);
}

app::ShellGeometry HostApp::geometry_of(const Handheld& h) const { return app::shell_geometry(shape_of(h), std::max(1.0, h.p)); }

app::ScreenShape HostApp::target_shape(const Handheld& h) const {
    if (h.restart == Handheld::Restart::ToGambatte) return app::ScreenShape::GameBoy;
    if (h.restart == Handheld::Restart::ToSgb) return app::game_boy_shape(true, m_cfg.sgb_border);
    return shape_of(h);
}

std::vector<app::StageSlot> HostApp::stage_slots(const std::vector<app::ScreenShape>& shapes, int focus, bool what_if) {
    const double w = page_w(), h = page_h(), top = px(124);
    const app::StageRect clear = stage_keep_clear();
    const double band = legend_band_h();
    StageLayoutCache& c = m_stage_cache[what_if ? 1 : 0];
    if (c.shapes != shapes || c.focus != focus || c.w != w || c.h != h || c.top != top || c.cx != clear.x || c.cy != clear.y ||
        c.cw != clear.w || c.ch != clear.h || c.band != band) {
        // The achievements tab on the left edge keeps its room only where no game loses a size step for it.
        const app::StageRect tab = bc_keep_clear();
        const bool whole = tab.w > 0 && app::badges::tab_fits_stage(shapes, focus, w, h, top, clear, tab);
        const app::StageRect left = whole ? tab : app::StageRect{};
        // The controls' legend band at the bottom likewise: only where no picture loses its multiple.
        const bool keep_band = band > 0 && app::legend_band_fits(shapes, focus, w, h, top, band, clear, left);
        c = {shapes, focus, w, h, top, clear.x, clear.y, clear.w, clear.h, band,
             app::stage_layout(shapes, focus, w, keep_band ? h - band : h, top, clear, left), keep_band, !whole};
    }
    if (!what_if) {
        m_bc_medal_only = c.medal_only;
        m_legend_band = c.legend_band;
    }
    return c.slots;
}

app::StageRect HostApp::stage_keep_clear() const {
    if (solo() || !m_dex_parts.dock) return {};
    const RectF d = pokedex_dock_rect();
    return {d.x - px(8), d.y, d.w + px(8), d.h};
}

void HostApp::draw_handheld(const Handheld& h, const RectF& shell, bool powered, double open, bool audible) {
    if (shape_of(h) == app::ScreenShape::GameBoyAdvance) return draw_gba_handheld(h, shell, powered, open, audible);
    if (shape_of(h) == app::ScreenShape::PokemonMini) return draw_mini_handheld(h, shell, powered, open, audible);
    if (app::is_ds_shape(shape_of(h))) return draw_ds_handheld(h, shell, powered, open, audible);
    // Upright, hugging its picture: the lens, then the controls in the band under it. Units: `u`
    // (1 at a 432 px high picture); x from the left edge, y from the band's top.
    const Theme& t = T();
    const app::ShellGeometry geo = geometry_of(h);
    const double u = geo.unit, W = geo.w / u;
    const double band = (geo.lens.y + geo.lens.h) / u; // where the controls start, in units
    auto at = [&](double x, double y) { return Vec2{shell.x + x * u, shell.y + (band + y) * u}; };

    // Cart standing out of the slot (behind the shell).
    if (h.game >= 0 && h.play_t >= g_ui.dur(kSeat)) {
        const auto& g = m_games[h.game];
        const RectF peek{shell.x + shell.w / 2 - 130 * u, shell.y - 36 * u, 260 * u, 70 * u};
        const Polygon pp = peek.rounded(12 * u, 12 * u, 0, 0);
        pp.draw(colour_from_hex(g.game.look.shell, t.cart_gb)); // the cart's own plastic
        pp.drawFrame(2 * u, hex(0x3A2A3124));
        const RectF lab{peek.x + 18 * u, peek.y + 8 * u, peek.w - 36 * u, 24 * u};
        lab.rounded(6 * u).draw(game_color(g.game.id));
        const ArtText art_text;
        text_center(u8(app::cart_label(g.game.title).name).uppercased(), 17 * u / g_ui.u, lab.center(), game_label_ink(g.game.id));
        // A second copy: its number on the label's end, so the two copies are told apart at a glance.
        if (h.copy >= 2) draw_copy_mark(Vec2{lab.x + lab.w - 13 * u, lab.center().y}, 11 * u, h.copy);
    }

    const double r = 24 * u, rb = 72 * u;
    const Polygon body = shell.rounded(r, r, rb, r);
    const double gl = h.glow;
    if (gl > 0) RoundRect{shell, r}.drawShadow(Vec2{0, 0}, px(18), px(8), times_alpha(t.glow, gl));
    RoundRect{shell, r}.drawShadow(Vec2{0, 14 * u}, 32 * u, 0, t.shadow);
    body.draw(t.shell);
    body.drawFrame(2 * u, t.shell_edge);
    if (gl > 0) {
        for (const auto& [grow, width, colour] : {std::tuple{px(1.5), px(3), t.focus}, std::tuple{px(3.5), px(1), t.focus_edge}})
            shell.stretched(grow).rounded(r + grow, r + grow, rb + grow, r + grow).drawFrame(width, times_alpha(colour, gl));
    }

    // Lens and screen. While it restarts on the other core the old shape's still shows inside the new screen.
    const RectF lens{shell.x + geo.lens.x, shell.y + geo.lens.y, geo.lens.w, geo.lens.h};
    const double lr = 12 * u; // no rounder than the lens is wide around the picture
    lens.rounded(lr, lr, std::min(36 * u, lr), lr).draw(t.lens);
    RectF scr = handheld_screen(shell, h.p, shape_of(h));
    const app::ScreenShape drawn = shape_of(h, true);
    if (drawn != shape_of(h)) {
        scr.draw(t.screen_off);
        const app::ScreenRect old = app::picture_size(drawn, 1);
        const app::ScreenRect f = app::fit_picture(old.w, old.h, scr.w, scr.h);
        scr = RectF{scr.x + f.x, scr.y + f.y, f.w, f.h};
    }
    draw_handheld_screen(h, scr, u, powered, open);

    // Ports, LED, controls (the cable plugs into the sides).
    RectF{shell.x - 4 * u, shell.y + 40 * u, 10 * u, 40 * u}.rounded(3 * u).draw(t.link_port);
    RectF{shell.x + shell.w - 6 * u, shell.y + 40 * u, 10 * u, 40 * u}.rounded(3 * u).draw(t.link_port);
    const Circle led{at(24, 14), 6 * u};
    if (powered) {
        led.drawShadow(Vec2{0, 0}, 7 * u, 0, t.power_led);
        led.draw(t.power_led);
    } else {
        led.draw(hex6(0xC9BFC4));
    }
    RectF{Arg::center = at(72, 52), 92 * u, 30 * u}.rounded(7 * u).draw(t.dpad);
    RectF{Arg::center = at(72, 52), 30 * u, 92 * u}.rounded(7 * u).draw(t.dpad);
    Circle{at(W - 46, 40), 25 * u}.draw(t.accent);
    Circle{at(W - 106, 66), 25 * u}.draw(t.accent);
    // Start and Select with their words under them, all inside the band (104 units).
    for (double cx : {W / 2 - 26, W / 2 + 30}) {
        const Transformer2D rot{Mat3x2::Rotate(-22_deg, at(cx, 76))};
        RectF{Arg::center = at(cx, 76), 46 * u, 12 * u}.rounded(6 * u).draw(t.start_select);
    }
    {
        // The console's own markings: A and B on their buttons, SELECT and START under the pills.
        const ArtText art_text;
        text_center(U"A", 22 * u / g_ui.u, at(W - 46, 40), t.accent_ink);
        text_center(U"B", 22 * u / g_ui.u, at(W - 106, 66), t.accent_ink);
        for (const auto& [cx, word] : {std::pair{W / 2 - 26, Str::LegendSelect}, std::pair{W / 2 + 30, Str::LegendStart}}) {
            const Transformer2D rot{Mat3x2::Rotate(-22_deg, at(cx, 76))};
            text_center(tr(word), 10 * u / g_ui.u, at(cx, 76 + 17), with_alpha(t.ink_muted, 0.85));
        }
        // A key held lights the button it works.
        draw_control_light(at(W - 46, 40), 25 * u, control_lit(h, app::Control::A));
        draw_control_light(at(W - 106, 66), 25 * u, control_lit(h, app::Control::B));
        draw_control_light(RectF{Arg::center = at(72, 52 - 31), 30 * u, 31 * u}, 7 * u, control_lit(h, app::Control::Up));
        draw_control_light(RectF{Arg::center = at(72, 52 + 31), 30 * u, 31 * u}, 7 * u, control_lit(h, app::Control::Down));
        draw_control_light(RectF{Arg::center = at(72 - 31, 52), 31 * u, 30 * u}, 7 * u, control_lit(h, app::Control::Left));
        draw_control_light(RectF{Arg::center = at(72 + 31, 52), 31 * u, 30 * u}, 7 * u, control_lit(h, app::Control::Right));
        for (const auto& [cx, c] : {std::pair{W / 2 - 26, app::Control::Select}, std::pair{W / 2 + 30, app::Control::Start}}) {
            const Transformer2D rot{Mat3x2::Rotate(-22_deg, at(cx, 76))};
            draw_control_light(RectF{Arg::center = at(cx, 76), 46 * u, 12 * u}, 6 * u, control_lit(h, c));
        }
    }

    // Its own controller: a small badge in the band, between the D-pad and the buttons.
    if (h.pad) draw_pad_badge(h, at(W / 2 - 60, 10), u * 0.7);
    draw_speaker_badge(Circle{shell.x + geo.speaker_x, shell.y + geo.speaker_y, geo.speaker_r}, u * 0.7, audible);
}

// The Game Boy Advance, wide as the real one, hugging its picture: the D-pad on the left wing with
// Start and Select under it, A and B on the right wing, L and R on the top corners, the cart in the
// top edge. Units: `u` (1 at a 320 px high picture).
void HostApp::draw_gba_handheld(const Handheld& h, const RectF& shell, bool powered, double open, bool audible) {
    const Theme& t = T();
    const app::ShellGeometry geo = geometry_of(h);
    const double u = geo.unit, W = geo.w / u, H = geo.h / u;
    auto at = [&](double x, double y) { return Vec2{shell.x + x * u, shell.y + y * u}; };
    auto rect = [&](double x, double y, double w, double hh) { return RectF{shell.x + x * u, shell.y + y * u, w * u, hh * u}; };

    // The shoulder buttons over the top corners and the cart in the middle of the top edge (behind the body).
    // (clear of the speaker badge over the top-right corner)
    rect(56, -12, 140, 40).rounded(18 * u, 18 * u, 0, 0).draw(t.dpad);
    rect(W - 56 - 140, -12, 140, 40).rounded(18 * u, 18 * u, 0, 0).draw(t.dpad);
    if (h.game >= 0 && h.play_t >= g_ui.dur(kSeat)) {
        const auto& g = m_games[h.game];
        const Polygon pp = rect(W / 2 - 120, -36, 240, 60).rounded(12 * u, 12 * u, 0, 0);
        pp.draw(colour_from_hex(g.game.look.shell, t.cart_gba));
        pp.drawFrame(2 * u, hex(0x3A2A3124));
        const RectF lab = rect(W / 2 - 102, -28, 204, 24);
        lab.rounded(6 * u).draw(game_color(g.game.id));
        const ArtText art_text;
        text_center(u8(app::cart_label(g.game.title).name).uppercased(), 17 * u / g_ui.u, lab.center(), game_label_ink(g.game.id));
    }

    const double rt = std::min(60 * u, geo.h / 2), rb = std::min(140 * u, geo.h / 2); // round wings, a flatter top
    const Polygon body = shell.rounded(rt, rt, rb, rb);
    const double gl = h.glow;
    if (gl > 0) RoundRect{shell, rt}.drawShadow(Vec2{0, 0}, px(18), px(8), times_alpha(t.glow, gl));
    RoundRect{shell, rt}.drawShadow(Vec2{0, 14 * u}, 32 * u, 0, t.shadow);
    body.draw(t.gba_shell);
    body.drawFrame(2 * u, t.shell_edge);
    if (gl > 0) {
        for (const auto& [grow, width, colour] : {std::tuple{px(1.5), px(3), t.focus}, std::tuple{px(3.5), px(1), t.focus_edge}})
            shell.stretched(grow).rounded(rt + grow, rt + grow, rb + grow, rb + grow).drawFrame(width, times_alpha(colour, gl));
    }

    // Lens and screen.
    RectF{shell.x + geo.lens.x, shell.y + geo.lens.y, geo.lens.w, geo.lens.h}.rounded(12 * u).draw(t.lens);
    draw_handheld_screen(h, handheld_screen(shell, h.p, app::ScreenShape::GameBoyAdvance), u, powered, open);

    // The cable plugs into the sides, as on the Game Boy.
    rect(-4, 40, 10, 40).rounded(3 * u).draw(t.link_port);
    rect(W - 6, 40, 10, 40).rounded(3 * u).draw(t.link_port);
    // Power LED at the top of the left wing.
    const Circle led{at(30, 30), 6 * u};
    if (powered) {
        led.drawShadow(Vec2{0, 0}, 7 * u, 0, t.power_led);
        led.draw(t.power_led);
    } else {
        led.draw(hex6(0xC9BFC4));
    }
    // D-pad, with Start and Select under it, on the left wing (96 units wide).
    const double mid = H * 0.42;
    RectF{Arg::center = at(50, mid), 76 * u, 26 * u}.rounded(6 * u).draw(t.dpad);
    RectF{Arg::center = at(50, mid), 26 * u, 76 * u}.rounded(6 * u).draw(t.dpad);
    for (double dy : {62.0, 84.0}) RectF{Arg::center = at(50, mid + dy), 40 * u, 12 * u}.rounded(6 * u).draw(t.start_select);
    // A and B on the right wing.
    Circle{at(W - 32, mid - 18), 20 * u}.draw(t.accent);
    Circle{at(W - 74, mid + 14), 20 * u}.draw(t.accent);
    {
        // The console's own markings: A and B on their buttons, L and R on the shoulders, SELECT
        // (the upper pill) and START on theirs.
        const ArtText art_text;
        text_center(U"A", 18 * u / g_ui.u, at(W - 32, mid - 18), t.accent_ink);
        text_center(U"B", 18 * u / g_ui.u, at(W - 74, mid + 14), t.accent_ink);
        text_center(U"L", 11 * u / g_ui.u, at(76, -5), with_alpha(ColorF{1, 1, 1}, 0.8));
        text_center(U"R", 11 * u / g_ui.u, at(W - 76, -5), with_alpha(ColorF{1, 1, 1}, 0.8));
        text_center(tr(Str::LegendSelect), 7 * u / g_ui.u, at(50, mid + 62), with_alpha(ColorF{1, 1, 1}, 0.8));
        text_center(tr(Str::LegendStart), 7 * u / g_ui.u, at(50, mid + 84), with_alpha(ColorF{1, 1, 1}, 0.8));
        draw_control_light(at(W - 32, mid - 18), 20 * u, control_lit(h, app::Control::A));
        draw_control_light(at(W - 74, mid + 14), 20 * u, control_lit(h, app::Control::B));
        draw_control_light(rect(56, -12, 140, 16), 8 * u, control_lit(h, app::Control::L));
        draw_control_light(rect(W - 56 - 140, -12, 140, 16), 8 * u, control_lit(h, app::Control::R));
        draw_control_light(RectF{Arg::center = at(50, mid + 62), 40 * u, 12 * u}, 6 * u, control_lit(h, app::Control::Select));
        draw_control_light(RectF{Arg::center = at(50, mid + 84), 40 * u, 12 * u}, 6 * u, control_lit(h, app::Control::Start));
        draw_control_light(RectF{Arg::center = at(50, mid - 25), 26 * u, 25 * u}, 6 * u, control_lit(h, app::Control::Up));
        draw_control_light(RectF{Arg::center = at(50, mid + 25), 26 * u, 25 * u}, 6 * u, control_lit(h, app::Control::Down));
        draw_control_light(RectF{Arg::center = at(25, mid), 25 * u, 26 * u}, 6 * u, control_lit(h, app::Control::Left));
        draw_control_light(RectF{Arg::center = at(75, mid), 25 * u, 26 * u}, 6 * u, control_lit(h, app::Control::Right));
    }
    // Speaker holes under them.
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) Circle{at(W - 70 + c * 16 + r * 6, mid + 62 + r * 16), 3.5 * u}.draw(hex(0x7F6E7866));

    // Its own controller and the linked badge over the top edge, either side of the cart (never on the lens).
    if (h.pad) draw_pad_badge(h, at(20, -36), u * 0.62);
    if (h.link_core) draw_gen3_badge(h, at(W - 50, -36), u * 0.62);
    draw_speaker_badge(Circle{shell.x + geo.speaker_x, shell.y + geo.speaker_y, geo.speaker_r}, u * 0.7, audible);
}

// The Pokémon mini, a small body wider than tall hugging its 96x64 picture: the power button on the
// top edge, the D-pad under the screen on the left, A and B on the right with C over them, the cart
// in the back (its top edge over the shell). Units: `u` (1 at a 192 px high picture).
void HostApp::draw_mini_handheld(const Handheld& h, const RectF& shell, bool powered, double open, bool audible) {
    const Theme& t = T();
    const app::ShellGeometry geo = geometry_of(h);
    const double u = geo.unit, W = geo.w / u;
    const double band = (geo.lens.y + geo.lens.h) / u; // where the controls start, in units
    auto at = [&](double x, double y) { return Vec2{shell.x + x * u, shell.y + (band + y) * u}; };
    auto top_at = [&](double x, double y) { return Vec2{shell.x + x * u, shell.y + y * u}; };
    const ColorF plastic = colour_from_hex(app::console_info(m_consoles, "mini").shell, t.shell);

    // The cart standing out of the back (behind the shell), and the power button on the top edge.
    if (h.game >= 0 && h.play_t >= g_ui.dur(kSeat)) {
        const auto& g = m_games[h.game];
        const RectF peek{shell.x + shell.w / 2 - 70 * u, shell.y - 26 * u, 140 * u, 44 * u};
        const Polygon pp = peek.rounded(8 * u, 8 * u, 0, 0);
        pp.draw(colour_from_hex(g.game.look.shell, plastic));
        pp.drawFrame(2 * u, hex(0x3A2A3124));
        const RectF lab{peek.x + 10 * u, peek.y + 5 * u, peek.w - 20 * u, 16 * u};
        lab.rounded(4 * u).draw(game_color(g.game.id));
        const ArtText art_text;
        text_center(u8(app::cart_label(g.game.title).name).uppercased(), 11 * u / g_ui.u, lab.center(), game_label_ink(g.game.id));
    }
    RectF{Arg::center = top_at(W - 70, 0), 44 * u, 14 * u}.rounded(5 * u).draw(t.start_select);

    const double r = 44 * u;
    const Polygon body = shell.rounded(r, r, r, r);
    const double gl = h.glow;
    if (gl > 0) RoundRect{shell, r}.drawShadow(Vec2{0, 0}, px(18), px(8), times_alpha(t.glow, gl));
    RoundRect{shell, r}.drawShadow(Vec2{0, 14 * u}, 32 * u, 0, t.shadow);
    body.draw(plastic);
    body.drawFrame(2 * u, t.shell_edge);
    if (gl > 0) {
        for (const auto& [grow, width, colour] : {std::tuple{px(1.5), px(3), t.focus}, std::tuple{px(3.5), px(1), t.focus_edge}})
            shell.stretched(grow).rounded(r + grow).drawFrame(width, times_alpha(colour, gl));
    }

    // Lens and screen.
    RectF{shell.x + geo.lens.x, shell.y + geo.lens.y, geo.lens.w, geo.lens.h}.rounded(10 * u).draw(t.lens);
    draw_handheld_screen(h, handheld_screen(shell, h.p, app::ScreenShape::PokemonMini), u, powered, open);

    // The power LED left of the lens, the D-pad, then C over B and A (the real one's diagonal).
    const Circle led{top_at(24, geo.lens.y / u + 16), 5 * u};
    if (powered) {
        led.drawShadow(Vec2{0, 0}, 6 * u, 0, t.power_led);
        led.draw(t.power_led);
    } else {
        led.draw(hex6(0xC9BFC4));
    }
    RectF{Arg::center = at(72, 50), 78 * u, 26 * u}.rounded(6 * u).draw(t.dpad);
    RectF{Arg::center = at(72, 50), 26 * u, 78 * u}.rounded(6 * u).draw(t.dpad);
    Circle{at(W - 120, 74), 19 * u}.draw(t.accent);
    Circle{at(W - 72, 50), 19 * u}.draw(t.accent);
    Circle{at(W - 34, 22), 13 * u}.draw(t.accent);
    {
        // The console's own markings: A, B and C on their buttons.
        const ArtText art_text;
        text_center(U"B", 17 * u / g_ui.u, at(W - 120, 74), t.accent_ink);
        text_center(U"A", 17 * u / g_ui.u, at(W - 72, 50), t.accent_ink);
        text_center(U"C", 12 * u / g_ui.u, at(W - 34, 22), t.accent_ink);
        draw_control_light(at(W - 120, 74), 19 * u, control_lit(h, app::Control::B));
        draw_control_light(at(W - 72, 50), 19 * u, control_lit(h, app::Control::A));
        draw_control_light(at(W - 34, 22), 13 * u, control_lit(h, app::Control::C));
        draw_control_light(RectF{Arg::center = top_at(W - 70, 0), 44 * u, 14 * u}, 5 * u, control_lit(h, app::Control::Power));
        draw_control_light(RectF{Arg::center = at(72, 50 - 26), 26 * u, 26 * u}, 6 * u, control_lit(h, app::Control::Up));
        draw_control_light(RectF{Arg::center = at(72, 50 + 26), 26 * u, 26 * u}, 6 * u, control_lit(h, app::Control::Down));
        draw_control_light(RectF{Arg::center = at(72 - 26, 50), 26 * u, 26 * u}, 6 * u, control_lit(h, app::Control::Left));
        draw_control_light(RectF{Arg::center = at(72 + 26, 50), 26 * u, 26 * u}, 6 * u, control_lit(h, app::Control::Right));
        // The shake: the whole console lights faintly at its edge.
        if (const double shake = control_lit(h, app::Control::Shake); shake > 0)
            shell.rounded(r).drawFrame(std::max(2.0, 3 * u), times_alpha(t.focus, shake * 0.8));
    }

    if (h.pad) draw_pad_badge(h, at(W / 2 - 40, 8), u * 0.6);
    draw_speaker_badge(Circle{shell.x + geo.speaker_x, shell.y + geo.speaker_y, geo.speaker_r}, u * 0.7, audible);
}

// A Nintendo DS, open: stacked, a clamshell with the D-pad and the buttons on wings beside the
// bottom screen and the hinge between the screens; side by side, a wide body with them in a band
// under the screens. Units: `u` (1 at 2x); x and y from the shell's top left. Its key caps sit
// on the same places (ds_control_spot).
void HostApp::draw_ds_handheld(const Handheld& h, const RectF& shell, bool powered, double open, bool audible) {
    const Theme& t = T();
    const app::ScreenShape shape = shape_of(h);
    const bool side = shape == app::ScreenShape::DsSide;
    const app::ShellGeometry geo = geometry_of(h);
    const double u = geo.unit, W = geo.w / u, H = geo.h / u;
    auto at = [&](double x, double y) { return Vec2{shell.x + x * u, shell.y + y * u}; };
    const ColorF plastic = colour_from_hex(app::console_info(m_consoles, "nds").shell, t.shell);

    // The cart standing out of the back (behind the shell).
    if (h.game >= 0 && h.play_t >= g_ui.dur(kSeat)) {
        const auto& g = m_games[h.game];
        const RectF peek{shell.x + (side ? W - 200 : W / 2 - 70) * u, shell.y - 24 * u, 140 * u, 40 * u};
        const Polygon pp = peek.rounded(6 * u, 6 * u, 0, 0);
        pp.draw(colour_from_hex(g.game.look.shell, plastic));
        pp.drawFrame(2 * u, hex(0x3A2A3124));
        const RectF lab{peek.x + 10 * u, peek.y + 5 * u, peek.w - 20 * u, 16 * u};
        lab.rounded(4 * u).draw(game_color(g.game.id));
        const ArtText art_text;
        text_center(u8(app::cart_label(g.game.title).name).uppercased(), 11 * u / g_ui.u, lab.center(), game_label_ink(g.game.id));
    }
    const double r = 28 * u;
    const double gl = h.glow;
    if (gl > 0) RoundRect{shell, r}.drawShadow(Vec2{0, 0}, px(18), px(8), times_alpha(t.glow, gl));
    RoundRect{shell, r}.drawShadow(Vec2{0, 14 * u}, 32 * u, 0, t.shadow);
    const Polygon body = shell.rounded(r, r, r, r);
    body.draw(plastic);
    body.drawFrame(2 * u, t.shell_edge);
    if (gl > 0) {
        for (const auto& [grow, width, colour] : {std::tuple{px(1.5), px(3), t.focus}, std::tuple{px(3.5), px(1), t.focus_edge}})
            shell.stretched(grow).rounded(r + grow).drawFrame(width, times_alpha(colour, gl));
    }
    const ColorF seam = hex(0x00000040);
    if (!side) {
        // The lid's edge and the hinge across the wings, level with the screens' meeting line.
        const double hinge = geo.screen.y / u + geo.screen.h / u / 2;
        Line{at(0, hinge), at(W, hinge)}.draw(2 * u, seam);
        RectF{at(10, hinge - 12), 96 * u, 24 * u}.rounded(12 * u).draw(hex(0x00000026));
        RectF{at(W - 106, hinge - 12), 96 * u, 24 * u}.rounded(12 * u).draw(hex(0x00000026));
        // The speakers beside the top screen.
        for (double x : {60.0, W - 60})
            for (int row = 0; row < 3; row++)
                for (int col = 0; col < 3; col++) Circle{at(x - 12 + 12 * col, hinge - 230 + 12 * row), 3 * u}.draw(seam);
    } else {
        Line{at(W / 2, 4), at(W / 2, geo.screen.y / u - 6)}.draw(2 * u, seam);
    }
    // The lens round both screens, and the screens (one picture: the two touch).
    RectF{shell.x + geo.lens.x, shell.y + geo.lens.y, geo.lens.w, geo.lens.h}.rounded(10 * u).draw(t.lens);
    draw_handheld_screen(h, handheld_screen(shell, h.p, shape), u, powered, open);

    for (const app::Control c : {app::Control::Dpad, app::Control::A, app::Control::B, app::Control::X, app::Control::Y, app::Control::Start,
                                 app::Control::Select, app::Control::L, app::Control::R}) {
        const Vec2 p = ds_control_spot(shape, c, W, H);
        const Vec2 q = at(p.x, p.y);
        switch (c) {
        // Dark keys on the DS's dark plastic would vanish: the D-pad near black, the buttons light grey.
        case app::Control::Dpad:
            RectF{Arg::center = q, 66 * u, 22 * u}.rounded(5 * u).draw(hex6(0x141416));
            RectF{Arg::center = q, 22 * u, 66 * u}.rounded(5 * u).draw(hex6(0x141416));
            break;
        case app::Control::Start:
        case app::Control::Select: Circle{q, 7 * u}.draw(hex6(0xBFC0C6)); break;
        case app::Control::L:
        case app::Control::R: RectF{Arg::center = q, 70 * u, 10 * u}.rounded(5 * u).draw(hex(0x00000033)); break;
        default:
            Circle{q, 13 * u}.draw(hex6(0xD9DADF));
            Circle{q, 13 * u}.drawFrame(1.5 * u, hex(0x00000066));
            break;
        }
    }
    {
        // The console's own markings, as on the other handhelds: A, B, X and Y on their buttons, L and
        // R by the shoulders (the key caps of Full cover them, as they do the others').
        const ArtText art_text;
        for (const auto& [c, letter] : {std::pair{app::Control::A, U"A"}, std::pair{app::Control::B, U"B"}, std::pair{app::Control::X, U"X"},
                                        std::pair{app::Control::Y, U"Y"}}) {
            const Vec2 p = ds_control_spot(shape, c, W, H);
            text_center(letter, 14 * u / g_ui.u, at(p.x, p.y), hex6(0x3A3B40));
        }
        for (const auto& [c, letter] : {std::pair{app::Control::L, U"L"}, std::pair{app::Control::R, U"R"}}) {
            const Vec2 p = ds_control_spot(shape, c, W, H);
            text_center(letter, 11 * u / g_ui.u, at(p.x, p.y + 16), with_alpha(ColorF{1, 1, 1}, 0.75));
        }
    }
    // The power light.
    const Circle led{at(side ? W / 2 : 60, side ? H - 20 : H - 24), 4 * u};
    if (powered) led.drawShadow(Vec2{0, 0}, 6 * u, 0, t.power_led);
    led.draw(powered ? t.power_led : hex6(0x55585E));
    if (h.pad) draw_pad_badge(h, at(side ? W / 2 - 60 : 20, side ? H - 56 : -36), u * 0.62);
    draw_speaker_badge(Circle{shell.x + geo.speaker_x, shell.y + geo.speaker_y, geo.speaker_r}, u * 0.7, audible);
}

// Where a DS control is drawn, in shell units (see draw_ds_handheld), for a shell W x H units.
Vec2 ds_control_spot(app::ScreenShape shape, app::Control c, double W, double H) {
    using C = app::Control;
    if (shape == app::ScreenShape::DsSide) {
        const double y = H - 56; // the band under the screens
        switch (c) {
        case C::Dpad: return {96, y};
        case C::Select: return {196, y + 16};
        case C::Start: return {196, y - 16};
        case C::X: return {W - 96, y - 30};
        case C::A: return {W - 66, y};
        case C::B: return {W - 96, y + 30};
        case C::Y: return {W - 126, y};
        case C::L: return {70, 0};
        case C::R: return {W - 70, 0};
        case C::Cursor: return {W - 220, y - 16};
        case C::Touch: return {W - 220, y + 16};
        default: return {W / 2, y};
        }
    }
    const double y = H * 0.66; // beside the bottom screen
    switch (c) {
    case C::Dpad: return {60, y};
    case C::Select: return {W - 60, y + 150};
    case C::Start: return {W - 60, y + 118};
    case C::X: return {W - 60, y - 34};
    case C::A: return {W - 26, y};
    case C::B: return {W - 60, y + 34};
    case C::Y: return {W - 94, y};
    case C::L: return {60, H / 2 + 30};
    case C::R: return {W - 60, H / 2 + 30};
    case C::Cursor: return {60, y + 118};
    case C::Touch: return {60, y + 150};
    default: return {W / 2, y};
    }
}

// The picture on a handheld's screen: off, the power-on line, its still, or a word over it.
void HostApp::draw_handheld_screen(const Handheld& h, const RectF& scr, double hs, bool powered, double open) {
    const Theme& t = T();
    scr.draw(t.screen_off);
    if (!powered || open <= 0) return;
    const double oh = std::max(scr.h * ease_out(open), 2.0 * hs);
    const RectF band{scr.x, scr.center().y - oh / 2, scr.w, oh};
    if (h.have_frame && !solo_hides_screen(h)) {
        const Rect old = Graphics2D::GetScissorRect();
        const ScopedRenderStates2D rs{SamplerState::ClampNearest, RasterizerState::SolidCullNoneScissor};
        Graphics2D::SetScissorRect(band.asRect());
        h.tex.resized(scr.w, scr.h).draw(scr.pos);
        Graphics2D::SetScissorRect(old);
        if (open < 1.0) band.draw(ColorF{1, 1, 1, 0.6 * (1.0 - open)});
    } else {
        band.draw(open < 1.0 ? ColorF{0.96, 0.98, 0.93} : t.screen_off);
    }
    if (h.session && !h.have_frame && open >= 1.0 && h.session->seconds_since_start() > 2.0) {
        if (!h.booting_logged) {
            h.booting_logged = true;
            PV_LOG("%s: Booting… shown on its screen", h.session->instance_id().c_str());
        }
        const double a = 0.45 + 0.55 * Periodic::Sine0_1(1.2s);
        text_center(tr(Str::Booting), 26 * hs / g_ui.u, scr.center(), with_alpha(t.ink_muted, a));
    }
    if (h.session && h.session->turn_off_requested() && h.off_t < 0) {
        const RectF bar{scr.x, scr.center().y - 36 * hs, scr.w, 72 * hs};
        bar.draw(with_alpha(t.screen_off, 0.92));
        text_center(tr(Str::SavingOneMoment), 24 * hs / g_ui.u, bar.center(), t.ink_muted);
    } else if (h.restarting && h.off_t < 0) { // started again on the other core: its last still until it shows
        const RectF bar{scr.x, scr.center().y - 36 * hs, scr.w, 72 * hs};
        bar.draw(with_alpha(t.screen_off, 0.92));
        text_center(tr(Str::Restarting), 24 * hs / g_ui.u, bar.center(), t.ink_muted);
    }
}

void HostApp::draw_pad_badge(const Handheld& h, Vec2 at, double hs) {
    // Its own controller: a status pill (off grey, the controller icon).
    const String label = fill(tr(Str::PadBadge), Format(h.pad->index + 1));
    const double ph = std::max(36 * hs, line_height(17 * hs / g_ui.u) + 8 * hs);
    status_pill(Vec2{at.x, at.y + ph / 2}, false, Tone::Off, PillIcon::Pad, label, ph, 17 * hs / g_ui.u);
}

// Speaker badge: on while this game is audible (it follows focus).
void HostApp::draw_speaker_badge(const Circle& spk, double hs, bool audible) {
    const Theme& t = T();
    spk.drawShadow(Vec2{0, 4 * hs}, 14 * hs, 0, t.shadow);
    spk.draw(audible ? t.surface : t.bg);
    if (audible) spk.drawFrame(0, px(3), t.focus);
    else spk.drawFrame(2 * hs, 0, with_alpha(t.ink_muted, 0.35));
    const bool volume_on = m_cfg.app_volume > 0;
    const ColorF ic = volume_on ? t.ink : t.ink_muted;
    const Vec2 c = spk.center;
    const double s = hs * 0.75;
    Quad{c + Vec2{-14, -5} * s, c + Vec2{-7, -5} * s, c + Vec2{-7, 5} * s, c + Vec2{-14, 5} * s}.draw(ic);
    Quad{c + Vec2{-7, -5} * s, c + Vec2{2, -12} * s, c + Vec2{2, 12} * s, c + Vec2{-7, 5} * s}.draw(ic);
    if (volume_on) {
        Circle{c + Vec2{2, 0} * s, 7 * s}.drawArc(30_deg, 120_deg, 1.5 * s, 1.5 * s, ic);
        Circle{c + Vec2{2, 0} * s, 13 * s}.drawArc(30_deg, 120_deg, 1.5 * s, 1.5 * s, ic);
    } else {
        Line{c + Vec2{6, -6} * s, c + Vec2{15, 6} * s}.draw(LineStyle::RoundCap, 3 * s, ic);
        Line{c + Vec2{15, -6} * s, c + Vec2{6, 6} * s}.draw(LineStyle::RoundCap, 3 * s, ic);
    }
}

void HostApp::open_handheld_menu(Handheld& h, int pad) {
    m_menu_open = true;
    m_menu_serial = h.serial;
    m_menu_controllers = false;
    m_menu_partners = false;
    // Focus opens on the first item that is neither Turn off nor the screen change (Keep playing on
    // the TV, Use another controller on a handheld): the first item, or the second in the fullscreen
    // view. Enter or A on a menu just opened never changes the screen.
    m_menu_item = 0;
    const std::vector<MenuEntry> items = handheld_menu_entries(h);
    for (int i = (int)items.size() - 1; i >= 0; i--)
        if (items[i].kind != MenuItem::Fullscreen && items[i].kind != MenuItem::TurnOff) m_menu_item = i;
    m_menu_pad = pad;
    m_menu_pad_held = 0;
    m_menu_t = 0;
    m_cable_menu = 0;
    m_menu_logged = false;
}

void HostApp::close_handheld_menu() {
    if (!m_menu_open) return;
    m_menu_open = false;
    m_menu_pad = -1;
}

// ---------------------------------------------------------------------------
// one game fullscreen
// ---------------------------------------------------------------------------

HostApp::Handheld* HostApp::solo() const {
    if (!m_solo_serial) return nullptr;
    for (const auto& h : m_hh)
        if (h->serial == m_solo_serial) return h.get();
    return nullptr;
}

bool HostApp::showable(const Handheld& h) const {
    return app::solo_can_show(h.live(), h.restarting, h.restart != Handheld::Restart::None,
                              h.session && h.session->turn_off_requested());
}

int HostApp::solo_index() const {
    for (int i = 0; i < (int)m_hh.size(); i++)
        if (m_solo_serial && m_hh[i]->serial == m_solo_serial) return i;
    return -1;
}

namespace {
motion::Box box_of(const RectF& r) { return {r.x, r.y, r.w, r.h}; }
RectF rect_of(const motion::Box& b) { return RectF{b.x, b.y, b.w, b.h}; }
} // namespace

app::SoloSystem HostApp::solo_system(const Handheld& h) const {
    // The picture's own size (the Game Boy's 160x144, the Super Game Boy's 256x224 with its border,
    // the Game Boy Advance's 240x160, the Nintendo 64's 320x240, the GameCube's 4:3), at a whole
    // multiple or as large as fits (Settings' Fullscreen picture).
    const bool n64 = is_n64(h.game), gba = game_is_gba(h.game);
    const bool gc = h.game >= 0 && m_games[h.game].game.gamecube();
    const bool mini = h.game >= 0 && m_games[h.game].game.mini();
    const bool ds = h.game >= 0 && m_games[h.game].game.ds();
    return ds     ? (h.ds_shape == app::ScreenShape::DsSide ? app::SoloSystem::DsSide : app::SoloSystem::DsStacked)
           : gc   ? app::SoloSystem::GameCube
           : n64  ? app::SoloSystem::Nintendo64
           : gba  ? app::SoloSystem::GameBoyAdvance
           : mini ? app::SoloSystem::PokemonMini
           : h.sgb && h.sgb_border ? app::SoloSystem::SuperGameBoy
                                   : app::SoloSystem::GameBoy;
}

RectF HostApp::solo_rect(const Handheld& h) const {
    const RectF page = page_rect();
    const app::ScreenRect f = app::solo_picture(solo_system(h), m_cfg.fullscreen_whole, page.w, page.h).rect;
    return RectF{f.x, f.y, f.w, f.h};
}

// The view's motion begins (motion::SoloMotion::begin): from where its picture is now. Nothing with
// Animations off: the view cuts, as before.
void HostApp::begin_solo_motion(motion::SoloKind kind, const Handheld& h, uint64 old_serial) {
    const motion::SoloMotion::Begun b = m_solo_mo.begin(kind, h.serial, old_serial, box_of(h.last_screen), m_last_page.x, m_last_page.y,
                                                        g_ui.animations);
    if (!m_opts.data_dir) return;
    if (b.replaced != motion::SoloKind::None)
        PV_LOG("game fullscreen motion: %s replaced after %d frame(s), %.0f ms", motion::solo_kind_name(b.replaced), b.replaced_frames,
               b.replaced_t * 1000);
    if (b.started)
        PV_LOG("game fullscreen motion: %s%s, from %.0f,%.0f,%.0fx%.0f on a %.0fx%.0f page", motion::solo_kind_name(kind),
               b.turns_back ? " (from where the motion before left it)" : kind == motion::SoloKind::Switch ? " (a cross-fade)" : "",
               m_solo_mo.from.x, m_solo_mo.from.y, m_solo_mo.from.w, m_solo_mo.from.h, m_solo_mo.from_w, m_solo_mo.from_h);
}

// The motion ends: the game's window may show again (place_game_windows).
void HostApp::end_solo_motion(const char* how) {
    if (m_solo_mo.active() && m_opts.data_dir)
        PV_LOG("game fullscreen motion: %s %s after %d frame(s), %.0f ms", motion::solo_kind_name(m_solo_mo.kind), how, m_solo_mo.frames,
               m_solo_mo.t * 1000);
    m_solo_mo.end();
}

bool HostApp::solo_hides_screen(const Handheld& h) const {
    return m_solo_mo.kind == motion::SoloKind::Leave && m_solo_mo.serial == h.serial;
}

// Back on the stage: the game's picture shrinks from where the view had it onto its handheld's
// screen while the black around it fades; over the stage, the top row and the dock.
void HostApp::draw_solo_fly() {
    if (m_solo_mo.kind != motion::SoloKind::Leave) return;
    Handheld* h = handheld_by_serial(m_solo_mo.serial);
    if (!h || solo() || m_tab != Tab::Library || !running() || !h->have_frame || h->screen.w <= 0) {
        end_solo_motion("the stage is not shown");
        return;
    }
    // Something of the app opened over the stage (a dialog, the Trainer Card, the Pokédex, the
    // achievements panel): the picture is not drawn over it; it is simply back.
    if (m_modal != Modal::None || m_dex_open || m_dex_k > 0 || m_bc_open || m_bc_k > 0) {
        end_solo_motion("covered");
        return;
    }
    const RectF page = page_rect();
    const motion::SoloFly f = motion::solo_fly(m_solo_mo.start_on(page.w, page.h), box_of(h->screen), m_solo_mo.t, g_ui.animations);
    const ScopedRenderStates2D rs{is_n64(h->game) ? SamplerState::ClampLinear : SamplerState::ClampNearest};
    if (!f.active) {
        // Its screen was left empty for it this frame: the picture lands there (its window shows
        // from the next frames, or its screen draws it again).
        h->tex.resized(h->screen.w, h->screen.h).draw(h->screen.pos);
        end_solo_motion("done");
        return;
    }
    page.draw(ColorF{0, 0, 0, 1 - f.k});
    const RectF r = rect_of(f.rect);
    h->tex.resized(r.w, r.h).draw(r.pos);
    m_solo_mo.drew(f.rect, page.w, page.h);
}

// The window goes fullscreen as F11 makes it (unless it already is), the game keeps the keys and
// the sound, and the page shows only its picture.
void HostApp::enter_solo(Handheld& h) {
    int index = -1;
    for (int i = 0; i < (int)m_hh.size(); i++)
        if (m_hh[i].get() == &h) index = i;
    if (index < 0) return;
    if (!showable(h)) { // restarting, a restart asked for, or turning off: it stays on the stage
        PV_LOG("game fullscreen: %s cannot be shown now (restarting or turning off); nothing changes",
               h.session ? h.session->instance_id().c_str() : "?");
        return;
    }
    const uint64 before = m_solo_serial;
    if (!m_solo_serial) {
        m_solo_made_full = false;
        if (!Window::GetState().fullscreen) {
            toggle_fullscreen();
            if (!Window::GetState().fullscreen) {
                PV_LOG("game fullscreen: the window did not go fullscreen, so the stage stays");
                return;
            }
            m_solo_made_full = true;
        }
    }
    m_solo_serial = h.serial;
    if (!before) begin_solo_motion(motion::SoloKind::Enter, h);
    else if (before != h.serial) begin_solo_motion(motion::SoloKind::Switch, h, before);
    m_solo_t = 0;
    m_solo_press = false;
    m_solo_logged = false;
    m_solo_picture_logged = false;
    m_zone = Zone::Content;
    close_volume();
    m_cable_menu = 0;
    m_cart_menu = -1;
    if (m_drag_cart >= 0) cancel_cart_drag(); // the top row is not drawn in the view
    m_drag_back = -1;
    set_focus(index); // the keyboard goes back to the game (its window is asked to the front)
    PV_LOG("game fullscreen on: %s (%s)", h.session ? h.session->instance_id().c_str() : "?",
           m_solo_made_full ? "the window went fullscreen" : "the window was fullscreen already and stays so");
}

void HostApp::leave_solo(const char* why) {
    if (!m_solo_serial) return;
    Handheld* h = solo();
    // Its picture shrinks back onto its handheld (only a game still there).
    if (h && h->live()) begin_solo_motion(motion::SoloKind::Leave, *h);
    else end_solo_motion("the game is not there");
    m_solo_serial = 0;
    m_solo_press = false;
    close_handheld_menu();
    const bool turn_back = m_solo_made_full && Window::GetState().fullscreen;
    m_solo_made_full = false;
    if (turn_back) toggle_fullscreen(); // as F11 does: maximised again if it was
    // The game had the keys: it keeps them back on the stage (unless what ended the view has them).
    if (h && h->live() && m_modal == Modal::None && !m_dex_open) m_pending_game_focus = h->serial;
    PV_LOG("game fullscreen off (%s): back to the stage%s", why, turn_back ? ", the window as before" : ", the window stays fullscreen");
}

void HostApp::update_solo() {
    if (!m_solo_serial) return;
    // The game shown is gone (its handheld removed): its picture's motion goes with it. (A leave
    // has no game shown; draw_solo_fly ends that one when its handheld is gone.)
    if (!solo() && m_solo_mo.active() && m_solo_mo.kind != motion::SoloKind::Leave) end_solo_motion("the game is gone");
    std::vector<bool> can;
    const int shown = solo_index();
    for (const auto& h : m_hh) can.push_back(showable(*h));
    const bool full = Window::GetState().fullscreen;
    const bool page_free = full && m_tab == Tab::Library && m_modal == Modal::None && !m_dex_open && !m_onboarding && running();
    const int next = app::solo_after(shown, m_focus, page_free, can);
    if (next < 0) {
        leave_solo(!full ? "the window left fullscreen"
                   : m_modal != Modal::None ? "a dialog opened"
                   : m_dex_open ? "the Pokédex opened"
                   : m_tab != Tab::Library ? "another tab"
                                           : "the game is turning off, restarting or gone");
        return;
    }
    if (m_hh[next]->serial != m_solo_serial) {
        begin_solo_motion(motion::SoloKind::Switch, *m_hh[next], m_solo_serial);
        m_solo_serial = m_hh[next]->serial;
        m_solo_logged = false;
        m_solo_picture_logged = false;
        close_handheld_menu(); // a menu of the game shown before, by mouse or by its controller
        PV_LOG("game fullscreen: follows the focus to handheld %d", next + 1);
    } else if (m_focus != next) {
        // The focus went to a game that cannot be shown: the keys and the sound come back.
        PV_LOG("game fullscreen: handheld %d cannot be shown, so the focus stays on handheld %d", m_focus + 1, next + 1);
        set_focus(next);
    }
    m_solo_t += g_ui.dt;
}

void HostApp::draw_solo(Handheld& h) {
    const RectF page = page_rect();
    page.draw(ColorF{0, 0, 0});
    const bool n64 = is_n64(h.game);
    const bool gc = h.game >= 0 && m_games[h.game].game.gamecube();
    const app::SoloSystem system = solo_system(h);
    const app::SoloPicture pic = app::solo_picture(system, m_cfg.fullscreen_whole, page.w, page.h);
    const app::ScreenRect f = pic.rect;
    const RectF scr{f.x, f.y, f.w, f.h};
    // Its window goes there; the others show nowhere (their screens stay empty this frame).
    h.screen = scr;
    h.screen_open = h.play_t >= g_ui.dur(kSeat) && (!g_ui.animations || h.play_t >= kSeat + kPowerOn);
    h.settled = true;
    // Its last picture, for while something is drawn over it (its menu) or its window is not there
    // yet; while the view grows in from the handheld's screen, or fades in over the game shown
    // before, the picture where the motion has it (the window waits, see place_game_windows).
    RectF shown = scr;
    double alpha = 1;
    if (m_solo_mo.kind == motion::SoloKind::Enter && m_solo_mo.serial == h.serial) {
        const motion::SoloFly f = motion::solo_fly(m_solo_mo.start_on(page.w, page.h), box_of(scr), m_solo_mo.t, g_ui.animations);
        if (f.active) shown = rect_of(f.rect);
        else end_solo_motion("done");
    } else if (m_solo_mo.kind == motion::SoloKind::Switch && m_solo_mo.serial == h.serial) {
        const Handheld* old = handheld_by_serial(m_solo_mo.old_serial);
        const RectF o = old ? solo_rect(*old) : RectF{0, 0, 0, 0};
        const motion::SoloSwitch sw = motion::solo_switch(m_solo_mo.t, g_ui.animations, o == scr);
        if (sw.active) {
            alpha = sw.new_alpha;
            if (old && old->have_frame) {
                const ScopedRenderStates2D rs{is_n64(old->game) ? SamplerState::ClampLinear : SamplerState::ClampNearest};
                old->tex.resized(o.w, o.h).draw(o.pos, ColorF{1, sw.old_alpha});
            }
        } else {
            end_solo_motion("done");
        }
    } else if (m_solo_mo.active()) {
        end_solo_motion("replaced"); // a motion of another game, or the leave of this one: it is shown here now
    }
    m_solo_mo.drew(box_of(shown), page.w, page.h);
    if (h.have_frame) {
        const ScopedRenderStates2D rs{n64 ? SamplerState::ClampLinear : SamplerState::ClampNearest};
        h.tex.resized(shown.w, shown.h).draw(shown.pos, ColorF{1, alpha});
    }
    // A GameCube game's Game Boy Advance in port 2: its screen in a corner of the page, where its
    // own window shows (above the TV's; a click on it gives it the keys).
    RectF gba_scr{0, 0, 0, 0};
    if (gc && h.session && !h.session->paks().empty()) {
        const app::StageRect g = app::gba_in_solo(app::StageRect{scr.x, scr.y, scr.w, scr.h}, page.w, page.h, px(16));
        gba_scr = RectF{g.x, g.y, g.w, g.h};
        gba_scr.stretched(px(3)).rounded(px(4)).draw(with_alpha(T().gba_shell, 0.9));
        gba_scr.draw(T().tv_screen);
        h.gba_screen = gba_scr;
    }
    const bool first = !m_solo_logged;
    if (first && m_opts.data_dir) m_solo_logged = true; // the way-back hint below logs once per view
    if (!m_solo_picture_logged && m_opts.data_dir) {
        m_solo_picture_logged = true;
        const std::string how = pic.multiple > 0 ? "whole-number " + std::to_string(pic.multiple) + "x"
                                : !m_cfg.fullscreen_whole ? std::string("fit")
                                : gc ? std::string("fit, a GameCube picture has no whole multiple")
                                     : std::string("fit, the page is smaller than the picture");
        PV_LOG("game fullscreen: %s picture at %.0f,%.0f,%.0fx%.0f on a %dx%d page, black around it (%s %.0fx%.0f, %s)",
               h.session ? h.session->instance_id().c_str() : "?", scr.x, scr.y, scr.w, scr.h, page_w(), page_h(),
               app::solo_system_name(system), pic.pic_w, pic.pic_h, how.c_str());
        if (gba_scr.w > 0)
            PV_LOG("game fullscreen: Game Boy Advance screen at %.0f,%.0f,%.0fx%.0f", gba_scr.x, gba_scr.y, gba_scr.w, gba_scr.h);
    }

    // Fast-forward on: its tag in the black at the page's top right, when the picture leaves room there
    // (the game's own window covers the picture).
    if (h.session && h.session->fast() && h.live() && !h.session->turn_off_requested()) {
        const String label = fill(tr(Str::FastTag), Format(h.session->fast_ratio()));
        const double ph = px(36), w = status_pill_width(PillIcon::None, label, ph, 18);
        if (page.x + page.w - (scr.x + scr.w) >= w + px(32) || scr.y - page.y >= ph + px(32))
            status_pill(Vec2{page.x + page.w - px(16), page.y + px(16) + ph / 2}, true, Tone::Ok, PillIcon::None, label, ph, 18);
    }

    // Its menu beside the picture (it may overlap it: the still shows while the menu is open).
    const bool was_open = m_menu_open;
    if (m_menu_open) {
        Handheld* mh = handheld_by_serial(m_menu_serial);
        if (mh && mh->off_t < 0) draw_handheld_menu(*mh, scr, false);
        else close_handheld_menu();
        // A click on the picture (its still) closes the menu too: the picture may fill the page.
        if (m_menu_open && mouse_down() && !g_ui.mouse_consumed && scr.mouseOver()) {
            close_handheld_menu();
            g_ui.mouse_consumed = true;
            g_ui.play(Sfx::Tick);
        }
    }
    // A click on the black around the picture opens the game's menu, as a click on its handheld does.
    const bool over_black = page.mouseOver() && !scr.mouseOver() && !gba_scr.mouseOver();
    if (mouse_down()) m_solo_press = !was_open && !g_ui.mouse_consumed && over_black;
    if (m_solo_press && !m_menu_open && over_black) Cursor::RequestStyle(CursorStyle::Hand);
    if (mouse_up()) {
        if (m_solo_press && !m_menu_open && over_black) {
            open_handheld_menu(h, -1);
            g_ui.play(Sfx::Tick);
            PV_LOG("game fullscreen: a click beside the picture opened its menu");
        }
        m_solo_press = false;
    }

    // The way back, for the first seconds: Esc (or the controller's menu button), in the corner when
    // the black beside the picture has room for it.
    constexpr double kHint = 4.0, kHintFade = 0.4;
    if (m_solo_t < kHint && !m_menu_open) {
        const int code = g_ui.pad_last ? app::menu_button(m_cfg.bindings, g_ui.pad_last_kind) : -1;
        const Hint hint = code >= 0 ? Hint{tr(Str::KeyEsc), pad_label(g_ui.pad_last_kind, code), tr(Str::HintMenu)}
                                    : Hint{tr(Str::KeyEsc), tr(Str::KeyEsc), tr(Str::HintBack)};
        const String& glyph = g_ui.pad_last ? hint.pad : hint.key; // what hint_bar draws
        const double need = px(24) + hint_bar({hint}, true).w + px(24);
        const bool room = need <= scr.x;
        if (room) {
            const double a = g_ui.animations ? clamp01((kHint - m_solo_t) / kHintFade) : 1.0;
            const ScopedColorMul2D fade{ColorF{1, a}};
            hint_bar({hint});
        }
        if (first && m_opts.data_dir)
            PV_LOG("game fullscreen: the way back (%s %s) %s", glyph.toUTF8().c_str(), hint.label.toUTF8().c_str(),
                   room ? "shown beside the picture" : "not shown: no room beside the picture");
    }
}

void HostApp::set_fullscreen_whole(bool whole, const char* why) {
    if (m_cfg.fullscreen_whole != whole) {
        m_cfg.fullscreen_whole = whole;
        save_config();
    }
    m_solo_picture_logged = false; // a game shown alone is placed again and its picture line logged again
    PV_LOG("fullscreen picture: %s (%s)", whole ? "whole-number" : "fit", why);
}

void HostApp::set_sgb_border(bool shown, const char* why) {
    if (m_cfg.sgb_border != shown) {
        m_cfg.sgb_border = shown;
        save_config();
    }
    PV_LOG("Super Game Boy border: %s, for games started from now on (%s)", shown ? "shown" : "hidden", why);
}

std::vector<HostApp::MenuEntry> HostApp::handheld_menu_entries(const Handheld& h) const {
    // The harmless item first (the cursor opens there), the screen and the cable next, Turn off last
    // below a line. In the fullscreen view "Back to the stage" leads, and the cursor opens on the item
    // after it: Enter on a menu just opened never changes the screen.
    std::vector<MenuEntry> out;
    const MenuEntry screen{MenuItem::Fullscreen, -1, 0, tr(solo() == &h ? Str::LeaveFullscreen : Str::Fullscreen)};
    // Fast-forward: its speed to turn it on, Normal speed while it runs fast, or turned off with its
    // reason (a cable, a game that runs at normal speed only, no firewall rule). None while it starts.
    auto add_fast = [&] {
        const app::FastOff off = app::fast_off(fast_side(h));
        if (h.session && h.session->fast()) out.push_back({MenuItem::FastForward, 1, 0, tr(Str::FastMenuOff)});
        else if (off == app::FastOff::None) out.push_back({MenuItem::FastForward, 0, 0, fill(tr(Str::FastMenuOn), Format(h.session->fast_ratio()))});
        else if (off != app::FastOff::NotRunning) out.push_back({MenuItem::FastForward, -1, (uint64)off, tr(Str::FastMenuItem)});
    };
    if (solo() == &h) out.push_back(screen);
    if (is_n64(h.game)) { // its controllers find their ports by themselves
        out.push_back({MenuItem::KeepPlaying, -1, 0, tr(Str::KeepPlaying)});
        if (solo() != &h) out.push_back(screen);
        add_fast();
        // A GameCube game's Game Boy Advance in port 2: its power switch, off and on again.
        if (gba_restart_offered(h)) out.push_back({MenuItem::GbaRestart, -1, 0, tr(Str::GbaRestart)});
        out.push_back({MenuItem::Achievements, -1, 0, tr(Str::BcMenuItem)});
        out.push_back({MenuItem::TurnOff, -1, 0, tr(Str::TurnOff)});
        return out;
    }
    out.push_back({MenuItem::Controller, -1, 0, tr(Str::UseAnotherController)});
    if (m_menu_controllers) {
        out.push_back({MenuItem::ControllerChoice, -1, 0, tr(Str::NoOwnController)});
        for (size_t i = 0; i < m_controllers.size(); i++)
            out.push_back({MenuItem::ControllerChoice, (int)i, 0, m_controllers[i].name});
    }
    if (solo() != &h) out.push_back(screen);
    add_fast();
    // A cable that cannot work is shown turned off and says why (its target: the reason): a Game Boy
    // Advance game without gpSP in the runtime, or a link game running without the firewall rule.
    // A game no other game links with, and that does not link with a copy of itself, has no cable item.
    const bool has_partner_game =
        h.game >= 0 && (app::link_partner_exists(m_games[h.game].game.id) || app::link_self(m_games[h.game].game.id));
    if (!has_partner_game) {
    } else if (const app::CableOff off = app::cable_item_off(cable_side(h), have_link_core()); off != app::CableOff::None) {
        out.push_back({MenuItem::CableUnavailable, -1, (uint64)off, tr(off == app::CableOff::NeedsLinkCore ? Str::CableUnavailable : Str::ConnectCable)});
    } else {
        const std::vector<app::Cable> cables = all_cables();
        if (const app::Cable* c = app::cable_of(cables, h.serial)) {
            out.push_back({MenuItem::Unplug, -1, c->id, tr(Str::UnplugCable)});
        } else if (const auto partners = app::link_partners(link_games(), cables, h.serial); !partners.empty()) {
            out.push_back({MenuItem::Connect, -1, 0, tr(Str::ConnectCable)});
            if (m_menu_partners)
                for (uint64_t p : partners) out.push_back({MenuItem::CablePartner, -1, p, handheld_name(p)});
        }
    }
    if (gifts_offered(h)) out.push_back({MenuItem::EventGift, -1, 0, tr(app::gen3_link_game(h.session->game_id()) || m_games[h.game].game.ds() ? Str::GiftItemCart : Str::GiftItem)});
    // The Trading Card Games: a second copy, with a save of its own, to duel and trade with over the cable.
    // With the first copy ended, the one left offers "another" (it would be the first again).
    if (second_copy_offered(h))
        out.push_back({MenuItem::SecondCopy, -1, 0, tr(next_copy_of(h.game) == 2 ? Str::CopyItem : Str::CopyItemAnother)});
    // The legend in its card, when the band at the bottom has no room for it (keys and pad players
    // have no pointer to hover with). Only with the legend chosen: Off shows no keys.
    if (controls_shown() == app::ControlsShown::Legend && solo() != &h &&
        (m_legend_card_kept == h.serial || (m_legend_hover_only && m_focus >= 0 && m_focus < (int)m_hh.size() && m_hh[m_focus].get() == &h)))
        out.push_back({MenuItem::ControlsCard, -1, 0, tr(m_legend_card_kept == h.serial ? Str::ControlsCardHide : Str::ControlsCardShow)});
    out.push_back({MenuItem::Achievements, -1, 0, tr(Str::BcMenuItem)});
    out.push_back({MenuItem::TurnOff, -1, 0, tr(Str::TurnOff)});
    return out;
}

void HostApp::draw_handheld_menu(Handheld& h, const RectF& shell, bool outer_left) {
    const Theme& t = T();
    const double open = g_ui.animations ? ease_out(m_menu_t / 0.12) : 1.0;
    const std::vector<MenuEntry> items = handheld_menu_entries(h);
    double w = px(252);
    // The widest label whole: the item inset (12 each side), the icon (12 + 46) and its right padding (12).
    for (const MenuEntry& e : items) w = std::max(w, text_width(e.label, 20) + px(12 + 46 + 12 + 24));
    double item_h = px(52), off_h = px(60), gap = px(10), pad = px(12), sep = px(10);
    // Two copies of its game run: its name heads the menu ("Trading Card Game (2)"), so the menu says
    // which copy it belongs to.
    const bool titled = h.game >= 0 && copies_running(h.game) > 1;
    const String title = titled ? handheld_name(h.serial) : String();
    if (titled) w = std::max(w, text_width(title, 20) + px(12 + 34 + 12 + 24));
    if (h.copy >= 2) w = std::max(w, text_width(tr(Str::CopyAchievementsOff), 14) + px(12 + 46 + 12 + 24));
    double title_h = titled ? px(44) : 0;
    double h_menu = pad * 2 + title_h + (items.size() - 1) * (item_h + gap) + sep + off_h;
    // Taller than the page under the top row (many controllers, a small window): its rows shrink to fit.
    const double room = page_h() - px(124) - px(12);
    if (h_menu > room && room > 0) {
        const double k = room / h_menu;
        item_h *= k, off_h *= k, gap *= k, pad *= k, sep *= k, title_h *= k;
        h_menu = room;
    }
    // On the handheld's outer side; it may overlap the shell when space is tight.
    double x;
    double slide;
    if (outer_left) {
        x = std::max(px(24), shell.x - px(36) - w);
        slide = px(24) * (1.0 - open);
    } else {
        x = shell.x + shell.w + px(36);
        if (x + w > page_w() - px(70)) x = page_w() - px(70) - w;
        slide = -px(24) * (1.0 - open);
    }
    // Beside the shell's top, under the top row, and on the page above all (a handheld in the lower
    // row has its menu raised): the bottom limit comes last.
    const double menu_y = std::min(std::max(shell.y + px(30), px(124)), page_h() - px(12) - h_menu);
    const RectF menu{x + slide, menu_y, w, h_menu};
    const ScopedColorMul2D fade{ColorF{1, open}};
    RoundRect mr = menu.rounded(px(18));
    mr.drawShadow(Vec2{0, px(14)}, px(40), 0, t.modal_shadow);
    mr.draw(t.surface);

    const int count = (int)items.size();
    // The lists can shrink while the menu is open (controllers are looked for every second).
    m_menu_item = std::clamp(m_menu_item, 0, count - 1);
    const bool keys = page_has_keys(); // not while a dialog covers the menu
    if ((keys && nav_up()) || m_menu_nav < 0) m_menu_item = std::max(0, m_menu_item - 1);
    if ((keys && nav_down()) || m_menu_nav > 0) m_menu_item = std::min(count - 1, m_menu_item + 1);
    const bool pick = std::exchange(m_menu_pick, false); // --then-open pick-fullscreen
    int activate = (keys && nav_enter()) || m_menu_confirm || pick ? m_menu_item : -1;

    // Checks: where each label was drawn, once the menu is fully open (one frame later, so the
    // picture taken after the line shows it).
    const bool log_now = m_opts.mute && m_opts.data_dir && open >= 1.0 && !m_menu_logged;
    auto log_label = [&](const String& label, const RectF& r, double) {
        if (log_now) PV_LOG("menu label '%s' at %.0f,%.0f,%.0fx%.0f", label.toUTF8().c_str(), r.x, r.y, r.w, r.h);
    };
    if (log_now) PV_LOG("menu: %d items, focus on item %d", count, m_menu_item + 1);
    double y = menu.y + pad;
    if (titled) {
        if (h.game < (int)m_games.size()) ball_icon(Vec2{menu.x + pad + px(29), y + title_h / 2}, px(10), game_color(m_games[h.game].game.id));
        const double tx = menu.x + pad + px(46 + 12);
        log_label(title, text_fit(title, 20, 15, Vec2{tx, y + title_h / 2}, menu.x + menu.w - pad - px(12) - tx, t.ink_muted), open);
        y += title_h;
    }
    auto is_own = [&](const DetectedController& c) {
        return h.pad && h.pad->kind == c.kind && h.pad->index == c.index;
    };
    for (int i = 0; i < count; i++) {
        if (items[i].kind == MenuItem::TurnOff) {
            // Last, below a line: a white pill outlined in danger red.
            Line{menu.x + pad + px(8), y + sep / 2 - gap / 2, menu.x + menu.w - pad - px(8), y + sep / 2 - gap / 2}
                .draw(px(1.5), with_alpha(t.ink_muted, 0.3));
            y += sep;
            const RectF off_r{menu.x + pad, y, menu.w - pad * 2, off_h};
            RoundRect rr = off_r.rounded(off_h / 2);
            rr.draw(t.surface);
            rr.drawFrame(px(2), 0, with_alpha(t.danger, 0.45));
            const Vec2 ic{off_r.x + px(24 + 13), off_r.center().y};
            Circle{ic, px(10)}.drawArc(35_deg, 290_deg, px(1.3), px(1.3), t.danger);
            Line{ic + Vec2{0, -px(13)}, ic + Vec2{0, -px(3)}}.draw(LineStyle::RoundCap, px(2.6), t.danger);
            const RectF lr = text_left_center(items[i].label, 24, Vec2{ic.x + px(13 + 10), off_r.center().y}, t.danger);
            log_label(items[i].label, lr, open);
            const Feel f = feel(off_r);
            draw_feel(rr, f, false);
            if (m_menu_item == i) focus_ring(rr);
            if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
            if (f.fired) activate = i;
            y += off_h + gap;
            continue;
        }
        const MenuEntry& e = items[i];
        const RectF ir{menu.x + pad, y, menu.w - pad * 2, item_h};
        RoundRect rr = ir.rounded(item_h / 2);
        const Feel f = feel(ir);
        const bool fast_item = e.kind == MenuItem::FastForward;
        const bool fast_off_item = fast_item && e.index < 0;
        // Shown, but it does nothing: hover says why.
        const bool off = e.kind == MenuItem::CableUnavailable || fast_off_item;
        // A turned-off item fades, but not the reason under it: that stays at full contrast.
        std::optional<ScopedColorMul2D> dim;
        if (off) dim.emplace(ColorF{1, kDisabledAlpha * open});
        const String off_reason = !off ? String() : fast_off_item ? fast_off_reason((app::FastOff)e.target, false) : cable_off_reason(e.target);
        if (off && (f.over || m_menu_item == i))
            tooltip_offer((fast_off_item ? tipkey::kNoFast : tipkey::kNoCable) | h.serial, ir, off_reason, m_menu_item == i && !f.over, 0.4);
        if (m_menu_item == i) {
            rr.draw(t.surface_alt);
            focus_ring(rr);
        } else if (f.hover > 0) {
            rr.draw(with_alpha(t.surface_alt, 0.7 * f.hover));
        }
        draw_pressed(rr, f);
        double tx = ir.x + px(12);
        if (e.kind == MenuItem::KeepPlaying) {
            const Vec2 c{tx + px(17), ir.center().y};
            Triangle{c + Vec2{-px(8), -px(10)}, c + Vec2{px(10), 0}, c + Vec2{-px(8), px(10)}}.draw(t.ink_muted);
        } else if (e.kind == MenuItem::Fullscreen) {
            // Four corners: pointing out to fill the screen, in to come back.
            const Vec2 c{tx + px(17), ir.center().y};
            const double r = px(10), l = px(6), in = solo() == &h ? -1.0 : 1.0;
            for (const double sx : {-1.0, 1.0})
                for (const double sy : {-1.0, 1.0}) {
                    const Vec2 corner = in > 0 ? c + Vec2{sx * r, sy * r} : c + Vec2{sx * (r - l), sy * (r - l)};
                    const Vec2 dx{-sx * l * in, 0}, dy{0, -sy * l * in};
                    LineString{corner + dx, corner, corner + dy}.draw(LineStyle::RoundCap, px(2.4), t.ink_muted);
                }
        } else if (e.kind == MenuItem::SecondCopy) {
            // Two cartridges, one behind the other.
            const Vec2 c{tx + px(17), ir.center().y};
            for (const double d : {-px(5), px(5)}) {
                const RectF cart{c.x - px(8) + d, c.y - px(10) - d * 0.4, px(16), px(19)};
                cart.rounded(px(2.5)).draw(t.surface);
                cart.rounded(px(2.5)).drawFrame(px(2), t.ink_muted);
            }
        } else if (e.kind == MenuItem::Achievements) {
            // A medal: a ring with a star.
            const Vec2 c{tx + px(17), ir.center().y};
            Circle{c, px(11)}.draw(t.medal_silver);
            Circle{c, px(11)}.drawFrame(px(1.5), t.medal_silver_edge);
            Shape2D::Star(px(6.5), c).draw(t.medal_silver_edge);
        } else if (e.kind == MenuItem::EventGift) {
            // A present: a box, its lid, and a ribbon with its bow.
            const Vec2 c{tx + px(17), ir.center().y};
            RectF{c.x - px(9), c.y - px(2), px(18), px(12)}.rounded(px(2)).drawFrame(px(1.6), 0, t.ink_muted);
            RectF{c.x - px(11), c.y - px(6), px(22), px(5)}.rounded(px(1.5)).draw(t.ink_muted);
            RectF{c.x - px(1.5), c.y - px(6), px(3), px(16)}.draw(t.accent);
            Circle{c + Vec2{-px(4), -px(9)}, px(3)}.drawFrame(px(1.6), 0, t.accent);
            Circle{c + Vec2{px(4), -px(9)}, px(3)}.drawFrame(px(1.6), 0, t.accent);
        } else if (e.kind == MenuItem::GbaRestart) {
            // A power switch: a ring open at the top with a bar through the gap.
            const Vec2 c{tx + px(17), ir.center().y};
            Circle{c, px(10)}.drawArc(30_deg, 300_deg, px(1.2), px(1.2), t.ink_muted);
            Line{c + Vec2{0, -px(13)}, c + Vec2{0, -px(2)}}.draw(LineStyle::RoundCap, px(2.4), t.ink_muted);
        } else if (e.kind == MenuItem::Controller) {
            const RectF padicon{tx, ir.center().y - px(11), px(34), px(22)};
            padicon.rounded(px(11)).draw(t.ink_muted);
            Circle{padicon.x + px(10), padicon.center().y, px(3)}.draw(t.surface);
            Circle{padicon.x + px(24), padicon.center().y, px(3)}.draw(t.surface);
        } else if (fast_item) {
            // Two triangles pointing on: fast-forward.
            const Vec2 c{tx + px(17), ir.center().y};
            for (const double dx : {-px(9), px(2)})
                Triangle{c + Vec2{dx, -px(8)}, c + Vec2{dx + px(10), 0}, c + Vec2{dx, px(8)}}.draw(e.index > 0 ? t.accent : t.ink_muted);
        } else if (e.kind == MenuItem::Unplug || e.kind == MenuItem::Connect || off) {
            cable_icon(Vec2{tx + px(17), ir.center().y}, px(1), t.link_cable);
        } else if (e.kind == MenuItem::CablePartner) {
            if (Handheld* o = handheld_by_serial(e.target); o && o->game >= 0)
                ball_icon(Vec2{ir.x + px(29), ir.center().y}, px(10), game_color(m_games[o->game].game.id));
        } else if (e.index < 0 ? !h.pad : is_own(m_controllers[e.index])) {
            Circle{ir.x + px(28), ir.center().y, px(6)}.draw(t.accent);
        }
        tx += px(46);
        if (e.kind == MenuItem::Achievements && h.copy >= 2 && item_h >= px(46)) {
            // A second copy plays without achievements: why, on a small line under the item.
            log_label(e.label, text_fit(e.label, 18, 14, Vec2{tx, ir.center().y - px(10)}, ir.x + ir.w - px(12) - tx, t.ink), open);
            const String why = tr(Str::CopyAchievementsOff);
            const RectF wr = text_fit(why, 14, 11, Vec2{tx, ir.center().y + px(12)}, ir.x + ir.w - px(12) - tx, t.ink_muted);
            if (log_now) PV_LOG("menu item '%s': '%s' under it at %.0f,%.0f,%.0fx%.0f", e.label.toUTF8().c_str(), why.toUTF8().c_str(), wr.x, wr.y, wr.w, wr.h);
        } else if (off && item_h >= px(46)) { // greyed, its reason on a small line under the label (the tooltip and toast carry it too)
            const String why = fast_off_item ? fast_off_reason((app::FastOff)e.target, true)
                                             : tr(e.target == (uint64)app::CableOff::NeedsLinkCore ? Str::CableOffCoreShort : Str::CableOffRuleShort);
            log_label(e.label, text_fit(e.label, 18, 14, Vec2{tx, ir.center().y - px(10)}, ir.x + ir.w - px(12) - tx, t.ink), open);
            dim.reset();
            const RectF wr = text_fit(why, 14, 11, Vec2{tx, ir.center().y + px(12)}, ir.x + ir.w - px(12) - tx, t.ink_muted);
            if (log_now)
                PV_LOG("menu item '%s' turned off: '%s' under it at %.0f,%.0f,%.0fx%.0f; %s", e.label.toUTF8().c_str(), why.toUTF8().c_str(),
                       wr.x, wr.y, wr.w, wr.h, off_reason.toUTF8().c_str());
        } else {
            log_label(e.label, text_fit(e.label, 20, 15, Vec2{tx, ir.center().y}, ir.x + ir.w - px(12) - tx, t.ink), open);
            if (off && log_now)
                PV_LOG("menu item '%s' turned off (no room for its reason line): %s", e.label.toUTF8().c_str(),
                       off_reason.toUTF8().c_str());
        }
        if (f.over && !off) Cursor::RequestStyle(CursorStyle::Hand);
        if (f.fired) activate = i;
        y += item_h + gap;
    }
    if (log_now) m_menu_logged = true;
    if (activate >= 0) {
        const MenuEntry& e = items[activate];
        switch (e.kind) {
        case MenuItem::TurnOff:
            if (!ask_gift_stop(0, h.serial, true)) request_turn_off(h);
            break;
        case MenuItem::EventGift:
            close_handheld_menu();
            open_event_gifts(h, "its menu");
            break;
        case MenuItem::Fullscreen:
            close_handheld_menu();
            g_ui.play(Sfx::Tick);
            if (solo() == &h) leave_solo("its menu's item");
            else enter_solo(h);
            break;
        case MenuItem::KeepPlaying:
            close_handheld_menu();
            g_ui.play(Sfx::Tick);
            break;
        case MenuItem::GbaRestart: ask_gba_restart(h); break;
        case MenuItem::SecondCopy:
            close_handheld_menu();
            open_second_copy(h, "its menu");
            break;
        case MenuItem::ControlsCard:
            m_legend_card_kept = m_legend_card_kept == h.serial ? 0 : h.serial;
            PV_LOG("controls card %s (its menu)", m_legend_card_kept ? "kept open" : "closed");
            close_handheld_menu();
            g_ui.play(Sfx::Tick);
            break;
        case MenuItem::Achievements:
            // The panel shows this game: it becomes the focused one (a fullscreen view goes back to the stage).
            for (int i = 0; i < (int)m_hh.size(); i++)
                if (m_hh[i].get() == &h) set_focus(i);
            close_handheld_menu();
            open_badge_case("its game's menu");
            break;
        case MenuItem::Controller:
            m_menu_controllers = !m_menu_controllers;
            m_menu_partners = false;
            m_controllers = detect_controllers();
            g_ui.play(Sfx::Tick);
            break;
        case MenuItem::ControllerChoice:
            // Assigns a controller to this handheld only (for this run; not saved).
            if (e.index < 0) {
                h.pad.reset();
            } else {
                const auto& c = m_controllers[e.index];
                for (auto& o : m_hh) // a controller drives one handheld at a time
                    if (o.get() != &h && o->pad && o->pad->kind == c.kind && o->pad->index == c.index) o->pad.reset();
                h.pad = app::ControllerChoice{c.kind, c.index, c.name.toUTF8()};
                PV_LOG("controller %s assigned to %s", h.pad->name.c_str(),
                       h.session ? h.session->instance_id().c_str() : "?");
            }
            g_ui.play(Sfx::Tick);
            close_handheld_menu();
            break;
        case MenuItem::Unplug:
            unplug_cable(e.target);
            close_handheld_menu();
            break;
        case MenuItem::Connect: {
            const auto partners = app::link_partners(link_games(), all_cables(), h.serial);
            if (partners.size() == 1) {
                connect_cable(h.serial, partners[0]);
                close_handheld_menu();
            } else {
                m_menu_partners = !m_menu_partners;
                m_menu_controllers = false;
                g_ui.play(Sfx::Tick);
                // The list of controllers above may have closed: stay on this item.
                const std::vector<MenuEntry> now = handheld_menu_entries(h);
                for (int i = 0; i < (int)now.size(); i++)
                    if (now[i].kind == MenuItem::Connect) m_menu_item = i;
            }
            break;
        }
        case MenuItem::CableUnavailable: // it says why, and stays open
            show_toast(cable_off_reason(e.target));
            g_ui.play(Sfx::Error);
            PV_LOG("cable item of %s: unavailable, %s", h.session ? h.session->instance_id().c_str() : "?",
                   e.target == (uint64)app::CableOff::NeedsLinkCore ? "the game runtime has no gpSP" : "it runs without the firewall rule");
            break;
        case MenuItem::CablePartner:
            connect_cable(h.serial, e.target);
            close_handheld_menu();
            break;
        case MenuItem::FastForward:
            if (e.index < 0) { // it says why, and stays open
                show_toast(fast_off_reason((app::FastOff)e.target, false));
                g_ui.play(Sfx::Error);
                PV_LOG("fast-forward item of %s: turned off, %s", h.session ? h.session->instance_id().c_str() : "?",
                       fast_off_reason((app::FastOff)e.target, false).toUTF8().c_str());
                break;
            }
            close_handheld_menu();
            toggle_fast(h, "its menu");
            break;
        }
    }
    // A click outside closes the menu (and is not passed to the handheld).
    if (mouse_down() && !menu.mouseOver()) {
        if (!shell.mouseOver()) close_handheld_menu();
    } else if (mouse_down()) {
        g_ui.mouse_consumed = true;
    }
}

// ---------------------------------------------------------------------------
// link cables
// ---------------------------------------------------------------------------

std::vector<app::LinkGame> HostApp::link_games() const {
    std::vector<app::LinkGame> out;
    for (const auto& h : m_hh) {
        // A game can take a cable once its link port is open. A Super Game Boy game can too (it
        // starts again on Gambatte, after the player's yes) when a port would be allowed.
        app::CableSide side = cable_side(*h);
        side.has_cable = false; // the partner list leaves out games with a cable by itself
        const bool live = app::can_take_cable(side);
        out.push_back({h->serial, h->game >= 0 ? m_games[h->game].game.id : std::string(), live});
    }
    return out;
}

std::vector<app::Cable> HostApp::all_cables() const {
    std::vector<app::Cable> out = m_relay.cables();
    // A Game Boy Advance link is a cable too, once both games run on the link core.
    for (const Gen3Link& l : m_links)
        if (l.joined) {
            app::Cable c;
            c.id = l.id;
            c.a = l.host;
            c.b = l.client;
            c.plugged = true;
            c.talking = l.talking;
            out.push_back(c);
        }
    // So is an event cartridge's, and the way to a DS game's gift.
    for (const GiftBox& b : m_gift_boxes)
        if ((b.cart || b.wifi) && b.device && b.joined) {
            app::Cable c;
            c.id = b.cable;
            c.a = b.game;
            c.b = b.id;
            c.plugged = true;
            c.talking = b.talking;
            out.push_back(c);
        }
    return out;
}

String HostApp::cable_off_reason(uint64 off) const {
    return tr(off == (uint64)app::CableOff::NeedsLinkCore ? Str::Gen3NeedsRuntime : Str::CableNeedsRule);
}

String HostApp::handheld_name(uint64 serial) const {
    for (const auto& h : m_hh)
        if (h->serial == serial && h->game >= 0) return copy_name(u8(app::cart_label(m_games[h->game].game.title).name), h->copy);
    return String();
}

// The new cart boots on Gambatte (no dialog of its own). A partner on mGBA has to start again:
// the player is asked first, and nothing starts on Cancel. A Game Boy Advance cart always asks
// first: its partner restarts on gpSP for the link.
void HostApp::start_connected(int index) {
    const uint64 partner = m_focus >= 0 && m_focus < (int)m_hh.size() ? m_hh[m_focus]->serial : 0;
    if (index >= 0 && index < (int)m_games.size() && m_games[index].game.cable == app::LinkCable::GameBoyAdvance)
        return ask_gen3_start(partner, index);
    if (partner && ask_catch_warning(partner, 0, index)) return; // Blue or Silver, signed in: told first
    if (const Handheld* p = handheld_by_serial(partner); p && app::start_connected_asks_first(cable_side(*p)))
        return ask_relink(partner, 0, index);
    if (!start_game(index, partner != 0) || partner == 0) return;
    connect_cable(partner, m_hh.back()->serial); // plugs in once the new game runs
}

// `a`: the handheld the cable starts from. A game on mGBA as a Super Game Boy has no cable: the
// player is asked to let it start again on Gambatte first.
void HostApp::connect_cable(uint64 a, uint64 b) {
    // A Game Boy Advance game links only with another, on the link core (both restart, after a yes).
    for (uint64 s : {a, b})
        if (const Handheld* h = handheld_by_serial(s); h && h->game >= 0 && m_games[h->game].game.cable == app::LinkCable::GameBoyAdvance)
            return ask_gen3_link(a, b);
    if (ask_catch_warning(a, b, -1)) return; // Blue or Silver, signed in: told first
    for (uint64 s : {a, b})
        if (const Handheld* h = handheld_by_serial(s); h && h->sgb) return ask_relink(a, b, -1);
    plug_cable(a, b);
}

// ---------------------------------------------------------------------------
// fast-forward
// ---------------------------------------------------------------------------

app::FastSide HostApp::fast_side(const Handheld& h) const {
    app::FastSide s;
    if (!h.session) return s;
    s.running = h.live() && h.session->phase() == app::SessionPhase::Running && !h.session->turn_off_requested() &&
                h.restart == Handheld::Restart::None && !h.restarting;
    s.on_cable = app::cable_of(all_cables(), h.serial) != nullptr;
    s.link_core = h.link_core;
    s.gamecube = h.game >= 0 && h.game < (int)m_games.size() && m_games[h.game].game.gamecube();
    s.pak_cart = is_n64(h.game) && !h.session->paks().empty();
    s.no_rule = h.session->runs_without_rule();
    s.ratio = h.session->fast_ratio();
    return s;
}

String HostApp::fast_off_reason(app::FastOff off, bool short_line) const {
    switch (off) {
    case app::FastOff::OnCable: return tr(short_line ? Str::FastOffCableShort : Str::FastOffCable);
    case app::FastOff::NoRule: return tr(short_line ? Str::FastOffRuleShort : Str::FastOffRule);
    case app::FastOff::NotHere: return tr(short_line ? Str::FastOffGameShort : Str::FastOffGame);
    default: return String();
    }
}

void HostApp::toggle_fast(Handheld& h, const char* how) {
    if (!h.session) return;
    const std::string who = h.session->instance_id();
    if (h.session->fast()) { // turning it off is always allowed
        if (h.session->set_fast(false)) {
            g_ui.play(Sfx::Tick);
            PV_LOG("fast-forward of %s off (%s)", who.c_str(), how);
        } else {
            show_toast(tr(Str::FastFailed));
            g_ui.play(Sfx::Error);
        }
        return;
    }
    const app::FastOff off = app::fast_off(fast_side(h));
    if (off == app::FastOff::NotRunning) {
        PV_LOG("fast-forward of %s: not running now, nothing happens (%s)", who.c_str(), how);
        return;
    }
    if (off != app::FastOff::None) { // nothing happens (the menu's greyed item says why)
        PV_LOG("fast-forward of %s refused (%s): %s", who.c_str(), how, fast_off_reason(off, false).toUTF8().c_str());
        return;
    }
    if (h.session->set_fast(true)) {
        g_ui.play(Sfx::Tick);
        PV_LOG("fast-forward of %s on at %dx (%s)", who.c_str(), h.session->fast_ratio(), how);
    } else {
        show_toast(tr(Str::FastFailed));
        g_ui.play(Sfx::Error);
    }
}

// The left stick, pressed in, turns fast-forward on and off for the handheld that controller plays
// (as the right stick opens its menu). Followed in the background too: a press made in another
// program does nothing here. A button the player gave to the Game Boy never toggles.
void HostApp::handle_pad_fast() {
    if (m_hh.empty()) {
        m_pad_fast.clear();
        return;
    }
    const app::InputRouting r = routing();
    // A game's own window in front counts as the app: that is where the player plays (and where
    // the controller plays the game), so the press toggles there too.
    const bool ours_in_front = r.window_active || front_now() == app::frame::Front::Game;
    for (const auto& c : m_controllers) {
        const int key = app::pad_key(c.kind, c.index);
        const bool down = controller_button(c.kind, c.index, app::fast_button(m_cfg.bindings, c.kind));
        const bool pressed = ours_in_front && down && !m_pad_fast[key];
        m_pad_fast[key] = down;
        if (!pressed) continue;
        if (m_menu_open && m_menu_pad == key) continue; // it drives a menu
        if (!r.pads_to_games || m_tab != Tab::Library || m_dex_open || m_modal != Modal::None) continue;
        const app::PortPads ports = stadium_ports();
        const bool in_port = std::find(ports.begin(), ports.end(), key) != ports.end();
        const int target = !stadium() ? app::pad_target(r, key) : in_port && stadium()->live() ? 0 : -1;
        if (target < 0 || target >= (int)m_hh.size()) continue;
        if (m_solo_serial && target != solo_index()) continue; // one game shown alone: only it
        toggle_fast(*m_hh[target], "L3");
    }
}

bool HostApp::fast_off_for_cable(uint64 a, uint64 b) {
    bool ok = true;
    for (uint64 serial : {a, b}) {
        Handheld* h = handheld_by_serial(serial);
        if (!h || !h->session || !h->session->fast()) continue;
        if (h->session->set_fast(false)) PV_LOG("fast-forward of %s off: a cable connects", h->session->instance_id().c_str());
        else ok = false;
    }
    return ok;
}

// While it runs fast: "▶▶ 4×" on the body's top right edge, above it (a shell, beside its cart,
// never on the lens), or in the bottom of its frame (`in_frame`: the TV, whose top may meet the top
// row). `hs`: the tag's scale (physical px per reference px of the pill).
void HostApp::draw_fast_tag(const Handheld& h, const RectF& body, double hs, bool in_frame) {
    const bool shown = h.session && h.session->fast() && h.live() && !h.session->turn_off_requested() && !h.restarting;
    if (!shown) {
        h.fast_tag_logged = false;
        return;
    }
    const String label = fill(tr(Str::FastTag), Format(h.session->fast_ratio()));
    double fs = 17 * hs / g_ui.u;
    double ph = std::max(30 * hs, line_height(fs) + 8 * hs);
    double right = body.x + body.w - 8 * hs, cy = body.y - 6 * hs - ph / 2;
    if (in_frame) { // in the frame under the screen: 28 of the TV's 656 units
        const double frame = body.h * 28 / 656;
        ph = std::min(ph, frame * 0.8);
        fs = std::min(fs, (ph - 4 * hs) / std::max(1.0, line_height(fs) / fs));
        right = body.x + body.w - frame * 1.5;
        cy = body.y + body.h - frame / 2;
    }
    const RectF tag = status_pill(Vec2{right, cy}, true, Tone::Ok, PillIcon::None, label, ph, fs);
    if (!h.fast_tag_logged && h.settled) {
        h.fast_tag_logged = true;
        PV_LOG("%s: fast-forward tag '%s' at %.0f,%.0f,%.0fx%.0f", h.session->instance_id().c_str(), label.toUTF8().c_str(), tag.x, tag.y,
               tag.w, tag.h);
    }
}

app::CableSide HostApp::cable_side(const Handheld& h) const {
    app::CableSide s;
    s.game = h.serial;
    s.id = h.game >= 0 && h.game < (int)m_games.size() ? m_games[h.game].game.id : std::string();
    s.live = h.live() && !h.session->turn_off_requested() && h.restart == Handheld::Restart::None;
    s.super_game_boy = h.sgb;
    s.has_port = m_relay.has_port(h.serial);
    s.cable_possible = h.session && h.session->cable_possible();
    s.has_cable = app::cable_of(all_cables(), h.serial) != nullptr;
    // A Game Boy Advance game links when the runtime has gpSP and it runs under a verified block rule
    // (not while it is part of a link that is still being made).
    bool in_link = false;
    for (const Gen3Link& l : m_links) in_link = in_link || l.host == h.serial || l.client == h.serial;
    in_link = in_link || cart_box(h.serial);
    s.link_possible = !in_link && !h.link_core && s.cable_possible && have_link_core();
    s.no_rule = h.session && h.session->phase() == app::SessionPhase::Running && h.session->runs_without_rule();
    return s;
}

bool HostApp::sgb_allowed() const {
    if (m_opts.no_sgb || !m_runtime) return false;
    for (const auto& [core, rel] : m_runtime->pins().cores)
        if (core == "mgba") {
            std::error_code ec;
            return std::filesystem::is_regular_file(m_runtime->paths().install / platform::path_from_utf8(rel), ec);
        }
    return false;
}

bool HostApp::restart_pending() const {
    if (m_relink) return true;
    for (const Gen3Link& l : m_links)
        if (!l.joined) return true;
    for (const GiftBox& b : m_gift_boxes)
        if (b.cart && b.device && !b.joined) return true;
    for (const auto& h : m_hh)
        if (h->restart != Handheld::Restart::None || h->restarting) return true;
    return false;
}

void HostApp::plug_cable(uint64 a, uint64 b) {
    // Games on a cable run at normal speed: fast-forward goes off in both before the cable joins them.
    if (!fast_off_for_cable(a, b)) {
        PV_LOG("the link cable was not connected: fast-forward could not be turned off");
        show_toast(tr(Str::CableFailed));
        g_ui.play(Sfx::Error);
        return;
    }
    const uint64 id = m_relay.connect(a, b);
    if (id == 0) { // one of them has just stopped or been joined to another
        PV_LOG("the link cable could not be connected");
        show_toast(tr(Str::CableFailed));
        return;
    }
    DrawnCable c;
    c.id = id;
    c.a = a;
    c.b = b;
    c.names = tr(Str::CablePair).replaced(U"{0}", handheld_name(a)).replaced(U"{1}", handheld_name(b));
    m_cables.push_back(std::move(c));
}

void HostApp::unplug_cable(uint64 cable) {
    // A Game Boy Advance link asks first: both games restart without it.
    for (const Gen3Link& l : m_links)
        if (l.id == cable) return ask_gen3_unplug(cable);
    for (GiftBox& b : m_gift_boxes)
        if (b.wifi && b.device && b.cable == cable) return end_wifi(b, "taken away by the player");
    if (ask_gift_stop(cable, 0, false)) return;
    for (const app::Cable& c : all_cables())
        if (c.id == cable) queue_sgb_offer({c.a, c.b});
    m_relay.unplug(cable);
}

// A game that started as a Super Game Boy and is on Gambatte only for a cable now gone is offered
// the way back once the unplug has played.
void HostApp::queue_sgb_offer(const std::vector<uint64>& serials) {
    bool queued = false;
    for (uint64 s : serials) {
        const Handheld* h = handheld_by_serial(s);
        if (h && h->session &&
            app::sgb_offer_eligible(h->from_sgb, h->live(), h->session->turn_off_requested(),
                                    h->restart != Handheld::Restart::None, false) &&
            std::find(m_sgb_offer.begin(), m_sgb_offer.end(), s) == m_sgb_offer.end()) {
            m_sgb_offer.push_back(s);
            queued = true;
        }
    }
    if (queued) m_sgb_offer_at = Scene::Time() + g_ui.dur(kPlugOut) + 0.3;
}

// Follows the relay: a cable is drawn from the moment both games were told, and
// springs back when it is gone, whoever took it out.
void HostApp::update_cables() {
    if (m_cables.empty()) return;
    const double dt = g_ui.dt;
    const std::vector<app::Cable> live = all_cables();
    for (DrawnCable& c : m_cables) {
        const auto it = std::find_if(live.begin(), live.end(), [&](const app::Cable& l) { return l.id == c.id; });
        if (it == live.end()) {
            if (c.out_t < 0) {
                c.out_t = 0;
                if (m_cable_menu == c.id) m_cable_menu = 0;
                queue_sgb_offer({c.a, c.b}); // the partner gone too (queued once: an unplug did it already)
                if (c.plugged && !(gift_box(c.b) && gift_box(c.b)->gift.wifi())) {
                    g_ui.play(Sfx::Seat);
                    show_link_toast(tr(Str::CableUnplugged), c.names);
                }
            } else {
                c.out_t += dt;
            }
            continue;
        }
        // With a fixed UI step a cable plugs in no earlier than 0.3 s of UI clock, so pictures of the
        // plug show the same moment every time.
        if (!it->plugged || (m_opts.ui_step > 0 && g_ui.clock < 0.3)) continue;
        c.plugged = true;
        c.in_t = c.in_t < 0 ? 0 : c.in_t + dt;
        // A cable clicks once, when the games talk.
        if (c.clicks == 0) c.clicks = 1;
        const bool seated = c.in_t >= g_ui.dur(kPlugIn) + (g_ui.animations ? 0.0 : 0.12);
        if (c.clicks == 1 && seated) {
            c.clicks = 2;
            if (!it->talking) PV_LOG("link cable %llu: connecting, the plug ends pulse", (unsigned long long)c.id);
        }
        // Both games talk: one plug tick and the toast.
        if (c.clicks == 2 && it->talking && !c.talking) {
            c.talking = true;
            g_ui.play(Sfx::Seat);
            show_link_toast(tr(Str::CableConnected), c.names);
            PV_LOG("link cable %llu: the games talk", (unsigned long long)c.id);
        }
        // One game has waited 5 s for the other: name it, once per wait.
        if (it->waiting_for && it->waiting_for != c.waited_for) {
            c.waited_for = it->waiting_for;
            show_link_toast(fill(tr(Str::CableWaiting), handheld_name(it->waiting_for)), c.names);
            PV_LOG("link cable %llu: waiting for %s", (unsigned long long)c.id, handheld_name(it->waiting_for).toUTF8().c_str());
        } else if (!it->waiting_for) {
            c.waited_for = 0;
        }
    }
    std::erase_if(m_cables, [](const DrawnCable& c) {
        return c.out_t >= 0 && (!c.plugged || c.out_t >= g_ui.dur(kPlugOut));
    });
}

void HostApp::layout_cables(const std::vector<RectF>& shells) {
    for (DrawnCable& c : m_cables) {
        c.points.clear();
        c.visible.clear();
        if (!c.plugged) continue;
        int ia = -1, ib = -1;
        for (int i = 0; i < (int)m_hh.size(); i++) {
            if (m_hh[i]->serial == c.a) ia = i;
            if (m_hh[i]->serial == c.b) ib = i;
        }
        const GiftBox* box = gift_box(c.b); // an event box at the other end
        if (ia >= 0 && (ib >= 0 || (box && box->rect.w > 0))) {
            std::vector<app::StageShell> all;
            for (int i = 0; i < (int)m_hh.size() && i < (int)shells.size(); i++)
                all.push_back(app::stage_shell(shells[i].x, shells[i].y, geometry_of(*m_hh[i])));
            if (box) {
                const RectF r = gift_box_body(*box);
                ib = (int)all.size();
                all.push_back({r.x, r.y, r.w, r.h, 0, r.h / 2});
            }
            // Round handhelds between the two: under them, above the controls' band where it is kept.
            c.route = app::cable_route(all, ia, ib, page_w(), page_h() - (m_legend_band ? legend_band_h() : 0.0), px(124));
            c.from = Vec2{c.route.a.x, c.route.a.y};
            c.to = Vec2{c.route.b.x, c.route.b.y};
            c.scale = box ? geometry_of(*m_hh[ia]).unit * 0.8 : std::min(geometry_of(*m_hh[ia]).unit, geometry_of(*m_hh[ib]).unit);
            c.placed = true;
        }
        if (!c.placed) continue;
        double run = g_ui.animations ? ease_out(c.in_t / kPlugIn) : 1.0;
        if (c.out_t >= 0) run *= g_ui.animations ? 1.0 - ease_out(c.out_t / kPlugOut) : 0.0;
        if (run <= 0) continue;
        const Vec2 end = c.from.lerp(c.to, run);
        const double sag = std::clamp(c.from.distanceFrom(end) * 0.24, 46 * c.scale, 190 * c.scale) * (0.35 + 0.65 * run);
        for (const app::StagePoint& p : app::cable_points(c.route, sag, run, kCableParts)) c.points.emplace_back(p.x, p.y);
        // Behind every other handheld it passes (one between the two in a row).
        for (size_t i = 0; i + 1 < c.points.size(); i++) {
            const Vec2 mid = (c.points[i] + c.points[i + 1]) / 2;
            bool seen = true;
            for (int j = 0; j < (int)shells.size(); j++)
                if (j != ia && j != ib) seen = seen && !shells[j].contains(mid);
            c.visible.push_back(seen);
        }
    }
}

HostApp::DrawnCable* HostApp::cable_under(const Vec2& pos) {
    for (DrawnCable& c : m_cables) {
        if (c.out_t >= 0) continue;
        const double reach = std::max(12.0, px(14)); // at least 24 real pixels wide, also in a small window
        for (size_t i = 0; i < c.visible.size(); i++) {
            const Vec2 &a = c.points[i], &b = c.points[i + 1];
            if (c.visible[i] && app::distance_to_segment({pos.x, pos.y}, {a.x, a.y}, {b.x, b.y}) <= reach) return &c;
        }
    }
    return nullptr;
}

void HostApp::draw_cables() {
    const Theme& t = T();
    const bool free_mouse = page_has_keys() && m_cable_menu == 0 && !g_ui.mouse_consumed && !m_menu_open && m_cart_menu < 0;
    DrawnCable* hover = free_mouse ? cable_under(Cursor::PosF()) : nullptr;
    for (DrawnCable& c : m_cables) {
        if (c.points.empty()) continue;
        const bool hot = &c == hover || m_cable_menu == c.id;
        const double width = std::max(2.0, px(4)) * (hot ? 1.9 : 1.0);
        const GiftBox* far_box = gift_box(c.b);
        const bool air = far_box && far_box->gift.wifi(); // no wire: dots, moving while it stands
        const size_t step = air && g_ui.animations ? (size_t)(g_ui.clock * 5) % 4 : 0;
        for (size_t i = 0; i < c.visible.size(); i++)
            if (air) {
                if (c.visible[i] && i % 4 == step) Circle{c.points[i], width * 0.9}.draw(t.link_cable);
            } else if (c.visible[i]) Line{c.points[i], c.points[i + 1]}.draw(LineStyle::RoundCap, width, t.link_cable);
        // Connecting: only the plug ends pulse, 60-100 % opacity, 1.2 s period (a steady 70 % with
        // animations off).
        const double pulse = c.talking || c.out_t >= 0 || !c.plugged ? 1.0
                             : !g_ui.animations
                                 ? 0.7
                                 : 0.8 + 0.2 * std::cos(2 * Math::Pi * std::fmod(g_ui.clock, 1.2) / 1.2);
        for (const Vec2& p : {c.points.front(), c.points.back()})
            if (air) {
                for (const double k : {0.35, 0.8, 1.25})
                    Circle{p.movedBy(0, 8 * c.scale), 16 * c.scale * k}.drawArc(-0.8, 1.6, std::max(1.0, 1.5 * c.scale), std::max(1.0, 1.5 * c.scale), with_alpha(t.link_cable, pulse));
            } else
            RectF{Arg::center = p, 24 * c.scale}.rounded(6 * c.scale).draw(with_alpha(t.link_cable, pulse));
        if (!c.logged && c.clicks == 2) {
            c.logged = true;
            std::string screens;
            for (const auto& h : m_hh)
                screens += fmt_rect(h->screen) + " ";
            PV_LOG("link cable %llu: plug ends %.0f,%.0f and %.0f,%.0f, size %.0f; game screens %s", (unsigned long long)c.id,
                   c.points.front().x, c.points.front().y, c.points.back().x, c.points.back().y, 24 * c.scale, screens.c_str());
        }
    }
    if (!hover) return;
    Cursor::RequestStyle(CursorStyle::Hand);
    if (feel(kCableKey | (uint64)hover->id, true).fired) {
        m_zone = Zone::Content;
        m_cable_menu = hover->id;
        m_cable_menu_at = Cursor::PosF();
        m_cable_menu_t = 0;
        g_ui.mouse_consumed = true;
        g_ui.play(Sfx::Tick);
    }
}

// One pill at the pointer: a click on the cable never pulls it by itself.
void HostApp::draw_cable_menu() {
    if (m_cable_menu == 0) {
        m_cable_menu_logged = false;
        return;
    }
    const Theme& t = T();
    const double open = g_ui.animations ? ease_out(m_cable_menu_t / 0.12) : 1.0;
    const GiftBox* far_box = nullptr;
    for (const GiftBox& b : m_gift_boxes)
        if (b.cable == m_cable_menu && b.wifi) far_box = &b;
    const String label = tr(far_box ? Str::GiftWifiAway : Str::UnplugCable);
    const double pad = px(12), w = text_width(label, 20) + px(12 + 46 + 18) + pad * 2, h = px(52) + pad * 2;
    const RectF menu{std::clamp(m_cable_menu_at.x - w / 2, px(24), page_w() - px(24) - w),
                     std::min(m_cable_menu_at.y + px(18), page_h() - px(24) - h) - px(8) * (1.0 - open), w, h};
    const ScopedColorMul2D fade{ColorF{1, open}};
    menu.rounded(px(18)).drawShadow(Vec2{0, px(14)}, px(40), 0, t.modal_shadow);
    menu.rounded(px(18)).draw(t.surface);
    const RectF item = menu.stretched(-pad);
    const RoundRect rr = item.rounded(item.h / 2);
    rr.draw(t.surface_alt);
    const Feel pressed = feel(item); // asked once: a press fires a single time
    draw_pressed(rr, pressed);
    focus_ring(rr);
    cable_icon(Vec2{item.x + px(12 + 17), item.center().y}, px(1), t.link_cable);
    const RectF lr = text_left_center(label, 20, Vec2{item.x + px(12 + 46), item.center().y}, t.ink);
    if (m_opts.mute && m_opts.data_dir && open >= 1.0 && !m_cable_menu_logged) {
        m_cable_menu_logged = true;
        PV_LOG("menu label '%s' at %.0f,%.0f,%.0fx%.0f", label.toUTF8().c_str(), lr.x, lr.y, lr.w, lr.h);
    }
    if (hovered(item)) Cursor::RequestStyle(CursorStyle::Hand);
    const bool fresh = m_cable_menu_t <= 0; // the click that opened it
    const bool key = page_has_keys() && (nav_enter() || key_space()); // not the Enter for a dialog above
    if ((!fresh && pressed.fired) || key) {
        unplug_cable(m_cable_menu);
        m_cable_menu = 0;
        g_ui.mouse_consumed = true;
    } else if (!fresh && mouse_down()) {
        if (!menu.mouseOver()) m_cable_menu = 0;
        g_ui.mouse_consumed = true;
    }
}

// ---------------------------------------------------------------------------
// top-row cart menu
// ---------------------------------------------------------------------------

void HostApp::open_cart_menu(int game) {
    if (game < 0 || game >= (int)m_games.size()) return;
    // A playing cart focuses its handheld. One cart stands for both copies of a game: while one of
    // them has the focus on the stage, the cart passes it to the other (so copy 2 is reached from the
    // row too); from another page it brings back the copy that had it.
    if (int h = handheld_of_game(game); h >= 0) {
        if (m_hh[h]->off_t >= 0) return;
        if (h == m_focus && m_tab == Tab::Library)
            for (int i = 1; i < (int)m_hh.size(); i++) {
                const int j = (h + i) % (int)m_hh.size();
                if (m_hh[(size_t)j]->game == game && m_hh[(size_t)j]->off_t < 0) {
                    h = j;
                    break;
                }
            }
        if (m_tab != Tab::Library) switch_tab(Tab::Library);
        m_cart_menu = -1;
        close_handheld_menu();
        m_cable_menu = 0;
        m_zone = Zone::Content;
        set_focus(h);
        return;
    }
    if (m_cart_menu == game) {
        m_cart_menu = -1;
        return;
    }
    if (m_tab != Tab::Library) switch_tab(Tab::Library); // the menu opens over the stage, not a page
    m_cart_menu = game;
    m_cart_menu_t = 0;
    m_cart_item = 0;
    close_handheld_menu();
    m_cable_menu = 0;
    m_keys_used_frame = Scene::FrameCount(); // the Enter that opened it must not start the game
    g_ui.play(Sfx::Tick);
}

void HostApp::draw_cart_menu() {
    if (m_cart_menu < 0) return;
    if (m_cart_menu >= (int)m_games.size() || m_cart_menu >= (int)m_row_carts.size() || !running() ||
        handheld_of_game(m_cart_menu) >= 0) {
        m_cart_menu = -1;
        return;
    }
    const Theme& t = T();
    const auto& g = m_games[m_cart_menu];
    const bool gb = g.game.handheld();
    // Stadium runs alone, and one start waits at a time.
    const bool replace = !runs_alone(m_cart_menu) && alone_game() != nullptr;
    const bool can_start = !m_pending.waiting() && (runs_alone(m_cart_menu) || replace || !at_cap());
    const Handheld* fh = m_focus >= 0 && m_focus < (int)m_hh.size() ? m_hh[m_focus].get() : nullptr;
    const String focus_name = fh ? handheld_name(fh->serial) : String();
    bool link = false;
    String note;
    const bool can_connect = cart_menu_connect(m_cart_menu, &link, &note);
    const RectF from = m_row_carts[m_cart_menu];
    const double open = g_ui.animations ? ease_out(m_cart_menu_t / 0.12) : 1.0;

    const double w = px(480), pad = px(24);
    const double note_h = note.isEmpty() ? 0 : px(10 + 52);
    const double h = pad + px(36) + (gb ? px(34 + 28) : 0) + px(18) + px(60) + (link ? px(12 + 60) : 0) + note_h + pad;
    const double x = std::clamp(from.x, px(24), page_w() - px(24) - w);
    const RectF menu{x, from.y + from.h + px(30) - px(12) * (1.0 - open), w, h};
    const ScopedColorMul2D fade{ColorF{1, open}};
    RoundRect mr = menu.rounded(px(18));
    mr.drawShadow(Vec2{0, px(14)}, px(40), 0, t.modal_shadow);
    mr.draw(t.surface);

    // The cart's details: title, the save in it, last played.
    double y = menu.y + pad;
    ball_icon(Vec2{menu.x + pad + px(14), y + px(18)}, px(14), game_color(g.game.id));
    const double tx = menu.x + pad + px(28 + 12);
    text_fit(u8(g.game.title), 24, 17, Vec2{tx, y + px(18)}, menu.x + menu.w - pad - tx, t.ink);
    y += px(36);
    if (gb) {
        const std::string sid = m_library->cartridge_save(g.game.id);
        const app::SaveSummary& sum = summary(sid);
        text_fit(sum.has_data ? save_line(sum, true) : tr(Str::DetailNoSave), 20, 15, Vec2{menu.x + pad, y + px(17)},
                 menu.w - pad * 2, t.ink);
        const auto rec = m_library->record(sid);
        const String last = last_played_line(rec ? rec->last_played : std::string());
        text_fit(last, 17, 14, Vec2{menu.x + pad, y + px(34 + 14)}, menu.w - pad * 2, t.ink_muted);
        y += px(34 + 28);
    }
    y += px(18);
    const Handheld* alone = replace ? alone_game() : nullptr;
    const String start = alone ? format_str(tr(Str::ReplaceStadium), {handheld_name(alone->serial)})
                               : tr(!runs_alone(m_cart_menu) ? Str::StartOnItsOwn : Str::StartStadium);
    const RectF sr{menu.x + pad, y, menu.w - pad * 2, px(60)};
    if (!can_connect) m_cart_item = 0;
    else if (nav_down()) m_cart_item = 1;
    else if (nav_up()) m_cart_item = 0;
    bool hit = pill_button(sr, start, ButtonKind::Primary, can_start && m_cart_item == 0, can_start, 22);
    // A check's press of Start connected (--then-open cart-connect), through the same gate.
    const bool test_connect = std::exchange(m_cart_test_connect, false);
    const bool enter = (nav_enter() || key_space()) && Scene::FrameCount() != m_keys_used_frame;
    if (can_start && enter && m_cart_item == 0) hit = true;
    y += px(60);
    bool connect_hit = false;
    if (link) {
        y += px(12);
        const RectF lr{menu.x + pad, y, menu.w - pad * 2, px(60)};
        connect_hit = pill_button(lr, fill(tr(Str::StartConnectedTo), focus_name), ButtonKind::Secondary,
                                  m_cart_item == 1, can_connect, 22);
        if (can_connect && enter && m_cart_item == 1) connect_hit = true;
        if (test_connect) {
            PV_LOG("--then-open cart-connect: %s is %s", fill(tr(Str::StartConnectedTo), focus_name).toUTF8().c_str(),
                   can_connect ? "enabled; pressed" : (U"turned off: " + note).toUTF8().c_str());
            connect_hit = connect_hit || can_connect;
        }
        y += px(60);
    }
    if (!note.isEmpty()) text_box(note, 17, RectF{menu.x + pad, y + px(10), menu.w - pad * 2, px(52)}, t.ink_muted);

    if (mouse_down() && menu.mouseOver()) g_ui.mouse_consumed = true;
    if (hit && can_start) {
        start_game(m_cart_menu);
        return;
    }
    if (connect_hit && can_connect) {
        start_connected(m_cart_menu);
        return;
    }
    // A click outside closes it (a click on another cart opens that one instead).
    if (mouse_down() && !menu.mouseOver() && m_cart_menu_t > 0 && !from.mouseOver()) m_cart_menu = -1;
}

// The cart menu's second item: whether it is shown (`link`), and the line below the items (`note`,
// why a start is not possible now). True when Start connected to the focused game can be pressed.
bool HostApp::cart_menu_connect(int game, bool* link, String* note) const {
    const auto& g = m_games[game];
    const bool replace = !runs_alone(game) && alone_game() != nullptr;
    // The Game Boy games, and the Game Boy Advance games, can also start joined to the focused game
    // (one of their own family).
    *link = g.game.cable != app::LinkCable::None && !replace && app::link_partner_exists(g.game.id);
    const Handheld* fh = m_focus >= 0 && m_focus < (int)m_hh.size() ? m_hh[m_focus].get() : nullptr;
    note->clear();
    if (m_pending.waiting()) *note = tr(Str::StartWaiting);
    else if (runs_alone(game)) *note = alone_note(game);
    else if (replace) note->clear();
    else if (at_cap()) *note = tr(Str::CapReached);
    else *note = link_refusal_note(game, fh);
    return *link && !m_pending.waiting() && !at_cap() && fh && note->isEmpty();
}

// What dropping cart `game` on handheld `over` does not allow: empty when it starts connected there.
String HostApp::drop_refusal(int game, int over) const {
    const auto& g = m_games[game];
    const bool replace = !runs_alone(game) && alone_game() != nullptr;
    const bool cable = g.game.cable != app::LinkCable::None && !replace;
    if (runs_alone(game)) return alone_note(game);
    if (cable) return link_refusal_note(game, m_hh[over].get());
    return fill(tr(Str::FocusNoCable), u8(app::cart_label(g.game.title).name));
}

// Why cart `game` cannot start joined to `target` by a cable, as the cart menu says it; empty when
// it can, or when the reason is not about `target` (the cap, a cart with no cable).
String HostApp::link_refusal_note(int game, const Handheld* target) const {
    const auto& g = m_games[game];
    app::LinkGame lg;
    for (const app::LinkGame& l : link_games())
        if (target && l.game == target->serial) lg = l;
    const app::LinkRefusal refusal = app::start_connected_refusal(g.game.id, target ? &lg : nullptr, all_cables(), at_cap());
    const String name = target ? handheld_name(target->serial) : String();
    if (refusal == app::LinkRefusal::FocusHasCable) return fill(tr(Str::FocusHasCable), name);
    if (refusal == app::LinkRefusal::SameGame) return tr(Str::LinkSameGame);
    if (refusal == app::LinkRefusal::OtherFamily)
        return tr(target && app::link_cable_of(lg.id) == app::LinkCable::GameBoy && g.game.cable == app::LinkCable::GameBoy
                      ? Str::GbOtherFamily
                      : Str::Gen3OnlyGen3);
    // A Game Boy Advance cart beside a Game Boy Advance game: the link's own rules say why not
    // (gpSP missing, no block rule, a link already made or under way).
    if (target && g.game.cable == app::LinkCable::GameBoyAdvance &&
        (refusal == app::LinkRefusal::None || refusal == app::LinkRefusal::FocusNotLinkable)) {
        // Still starting, or turning off: that first (its block rule is not known before it runs).
        if (!target->session || target->session->phase() != app::SessionPhase::Running || target->session->turn_off_requested())
            return fill(tr(target->session && target->session->turn_off_requested() ? Str::FocusTurningOff : Str::FocusNoCable), name);
        const app::Gen3StartPlan plan = app::plan_gen3_start(g.game.id, gen3_side(target->serial), have_link_core());
        switch (plan.refusal) {
        case app::Gen3Refusal::None: break;
        case app::Gen3Refusal::HasCable: return fill(tr(Str::FocusHasCable), name);
        case app::Gen3Refusal::NoCore: return tr(Str::Gen3NeedsRuntime);
        case app::Gen3Refusal::NoBlockRule: return tr(Str::Gen3NoBlockRule);
        case app::Gen3Refusal::NotGen3: return tr(Str::Gen3OnlyGen3);
        case app::Gen3Refusal::NotLive:
        case app::Gen3Refusal::Same:
            return fill(tr(target->session && target->session->turn_off_requested() ? Str::FocusTurningOff : Str::FocusNoCable), name);
        }
    }
    // Turning off only when it is (a game that is still booting, or has no block rule, has no link
    // port yet and is not turning off).
    if (refusal == app::LinkRefusal::FocusNotLinkable && app::linkable(lg) && target &&
        target->session && target->session->turn_off_requested())
        return fill(tr(Str::FocusTurningOff), name);
    if (refusal == app::LinkRefusal::FocusNotLinkable) return fill(tr(Str::FocusNoCable), name);
    return {};
}

// ---------------------------------------------------------------------------
// dragging a top-row cart onto the stage
// ---------------------------------------------------------------------------

void HostApp::begin_cart_drag(int game, const RectF& cart) {
    g_ui.press.cancel(); // its menu does not open on this release
    m_cart_menu = -1;
    close_handheld_menu();
    m_cable_menu = 0;
    m_drag_cart = game;
    m_drag_grab = Cursor::PosF() - cart.pos;
    m_drag_home = cart;
    m_drag_back = -1;
    PV_LOG("top-row cart %s dragged onto the stage", m_games[game].game.id.c_str());
}

// The dragged cart follows the pointer above everything but dialogs. Over a running handheld the
// link port it would be joined at lights up; at the cap the cart says so. On release it starts
// (on its own, or joined to that handheld), or flies back to its place in the row.
void HostApp::cancel_cart_drag() {
    if (m_drag_cart < 0) return;
    PV_LOG("top-row cart %s drag cancelled: flies back", m_games[m_drag_cart].game.id.c_str());
    m_drag_back = m_drag_cart;
    m_drag_back_from = RectF{Cursor::PosF() - m_drag_grab, m_drag_home.size};
    m_drag_back_t = 0;
    m_drag_cart = -1;
    g_ui.press.cancel();
    g_ui.play(Sfx::Tick);
}

void HostApp::update_cart_drag() {
    const Theme& t = T();
    if (m_drag_back >= 0) {
        m_drag_back_t += g_ui.dt;
        const double k = g_ui.animations ? ease_out(m_drag_back_t / kSeat) : 1.0;
        if (k >= 1 || m_drag_back >= (int)m_row_carts.size()) {
            m_drag_back = -1;
        } else {
            const RectF to = m_row_carts[m_drag_back];
            const RectF r{Math::Lerp(m_drag_back_from.x, to.x, k), Math::Lerp(m_drag_back_from.y, to.y, k), to.w, to.h};
            const auto& g = m_games[m_drag_back];
            draw_cartridge(r, cart_art(g.game), true);
        }
    }
    if (m_drag_cart < 0) return;
    const int game = m_drag_cart;
    if (game >= (int)m_games.size() || m_modal != Modal::None || m_tab != Tab::Library || handheld_of_game(game) >= 0) {
        m_drag_cart = -1;
        return;
    }
    const auto& g = m_games[game];
    const Vec2 p = Cursor::PosF();
    const RectF r{p - m_drag_grab, m_drag_home.size};
    // What a drop here would do.
    const bool replace = !runs_alone(game) && alone_game() != nullptr;
    const bool can_start = !m_pending.waiting() && (runs_alone(game) || replace || !at_cap());
    const bool on_stage = p.y > m_row_band.bottomY() && page_rect().contains(p.asPoint());
    int over = -1;
    for (int i = 0; i < (int)m_shells.size() && i < (int)m_hh.size(); i++)
        if (m_hh[i]->live() && m_shells[i].contains(p)) over = i;
    bool can_connect = false;
    String refused; // why it cannot start joined to the handheld it is over
    if (over >= 0 && can_start) {
        refused = drop_refusal(game, over);
        can_connect = refused.isEmpty();
    }
    const app::CartDrop drop = app::cart_drop(on_stage, over, can_start, can_connect);
    if (drop == app::CartDrop::StartConnected) {
        // The port the cable will be plugged into: the side it leaves this handheld from once the new
        // game stands on the stage (focused, on Gambatte or the link core), lit where it stands now.
        const RectF& sh = m_shells[over];
        const app::ShellGeometry geo = geometry_of(*m_hh[over]);
        const double hs = geo.unit;
        std::vector<app::ScreenShape> shapes;
        for (const auto& h : m_hh) shapes.push_back(target_shape(*h));
        if (shapes[over] == app::ScreenShape::SuperGameBoy) shapes[over] = app::ScreenShape::GameBoy; // restarts for the cable
        shapes.push_back(cart_shape(g.game, false));
        const auto slots = stage_slots(shapes, (int)m_hh.size(), true);
        bool right = true;
        if (slots.size() == shapes.size()) {
            std::vector<app::StageShell> after;
            for (size_t i = 0; i < slots.size(); i++)
                after.push_back(app::stage_shell(slots[i].x, slots[i].y, app::shell_geometry(shapes[i], slots[i].picture)));
            right = app::cable_route(after, over, (int)m_hh.size(), page_w()).a_right;
        }
        const double port_x = sh.x + (right ? geo.port_right : geo.port_left);
        const RectF port{port_x - 5 * hs, sh.y + geo.port_y - 20 * hs, 10 * hs, 40 * hs};
        const double pulse = g_ui.animations ? 0.6 + 0.4 * (0.5 + 0.5 * std::sin(g_ui.clock * Math::TwoPi / 1.2)) : 1.0;
        port.stretched(px(6)).rounded(px(8)).draw(with_alpha(t.focus, 0.35 * pulse));
        port.stretched(px(6)).rounded(px(8)).drawFrame(px(3), 0, with_alpha(t.focus, pulse));
    }
    {
        const Transformer2D lift{Mat3x2::Scale(1.08, r.center())};
        s3d::RoundRect{r, px(6)}.drawShadow(Vec2{0, px(12)}, px(24), 0, t.shadow);
        draw_cartridge(r, cart_art(g.game), true);
    }
    if (!can_start || !refused.isEmpty()) { // the cap, or why it cannot join that handheld, said on the cart
        const String note = !can_start ? (m_pending.waiting() ? tr(Str::StartWaiting) : tr(Str::CapReached)) : refused;
        const double w = std::min(px(420), text_width(note, 17) + px(28));
        const RectF tip{r.center().x - w / 2, r.y + r.h + px(14), w, px(40)};
        tip.rounded(tip.h / 2).draw(t.band);
        text_fit(note, 17, 13, Vec2{tip.x + px(14), tip.center().y}, tip.w - px(28), t.band_ink);
    }
    Cursor::RequestStyle(CursorStyle::Hand);
    if (mouse_held()) return;
    m_drag_cart = -1;
    static const char* names[] = {"flies back", "starts on its own", "starts connected"};
    PV_LOG("top-row cart %s dropped: %s", g.game.id.c_str(), names[(int)drop]);
    switch (drop) {
    case app::CartDrop::StartAlone: start_game(game); break;
    case app::CartDrop::StartConnected:
        set_focus(over);
        start_connected(game);
        break;
    case app::CartDrop::FlyBack:
        if (!refused.isEmpty()) show_toast(refused); // dropped on a handheld it cannot join
        m_drag_back = game;
        m_drag_back_from = r;
        m_drag_back_t = 0;
        g_ui.play(Sfx::Tick);
        break;
    }
}

} // namespace pv::ui
