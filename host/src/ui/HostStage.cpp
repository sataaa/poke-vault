// The running-games stage: up to four handhelds side by side, each its own
// session. Focus (a click or F1-F4) picks which one gets the keyboard and the
// sound. Each handheld boots, saves, turns off and fails on its own. Also the
// handheld menu and the top-row cart menu.
#include <algorithm>
#include <cmath>
#include <cstring>

#include "../app/Catalogue.hpp"
#include "../app/Stage.hpp"
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"

namespace pv::ui {

namespace {

constexpr double kSeat = 0.18;      // cart slides into the slot / handheld rises
constexpr double kPowerOn = 0.22;   // bright line opens to the full screen
constexpr double kCollapse = 0.24;  // shelf shrinks into the top row
constexpr double kPowerOff = 0.20;  // screen shrinks to a line
constexpr double kDrop = 0.18;      // handheld leaves, cart flies back
constexpr double kSlide = 0.18;     // handhelds slide to their new places
constexpr double kAudioFade = 0.08; // focus change: audio crossfade
constexpr double kGlowFade = 0.12;  // focus change: glow fades in
constexpr double kQuickFade = 0.08; // state fades when animations are off
constexpr double kFpsLogEvery = 10.0;

String u8(const std::string& s) { return Unicode::FromUTF8(s); }
String fill(const String& pattern, const String& arg) { return pattern.replaced(U"{}", arg); }

ColorF times_alpha(const ColorF& c, double k) { return ColorF{c.r, c.g, c.b, c.a * k}; }

} // namespace

bool HostApp::Handheld::live() const {
    if (!session || off_t >= 0 || session->finished()) return false;
    const auto ph = session->phase();
    return ph == app::SessionPhase::Booting || ph == app::SessionPhase::Running;
}

int HostApp::handheld_of_game(int game) const {
    for (size_t i = 0; i < m_hh.size(); i++)
        if (m_hh[i]->game == game) return (int)i;
    return -1;
}

HostApp::Handheld* HostApp::handheld_by_serial(uint64 serial) {
    for (auto& h : m_hh)
        if (h->serial == serial) return h.get();
    return nullptr;
}

bool HostApp::at_cap() const { return !app::can_start_another((int)m_hh.size()); }

void HostApp::set_focus(int index) {
    if (index < 0 || index >= (int)m_hh.size() || index == m_focus) return;
    m_focus = index;
    g_ui.play(Sfx::Tick);
}

// ---------------------------------------------------------------------------
// start, turn off, per-handheld updates
// ---------------------------------------------------------------------------

void HostApp::start_game(int index) {
    if (index < 0 || index >= (int)m_games.size()) return;
    const app::InstalledGame& g = m_games[index];
    if (g.game.platform != "gb") {
        show_toast(tr(Str::PlayN64Later));
        return;
    }
    // Each cartridge runs at most once: starting it again focuses its handheld.
    if (const int existing = handheld_of_game(index); existing >= 0) {
        if (m_hh[existing]->off_t < 0) set_focus(existing);
        return;
    }
    if (at_cap()) {
        PV_LOG("Play: %s refused, %d games already running", g.game.id.c_str(), (int)m_hh.size());
        show_toast(tr(Str::CapReached));
        g_ui.play(Sfx::Error);
        return;
    }
    const std::string save_id = m_library->cartridge_save(g.game.id);
    if (m_library->is_locked(save_id)) {
        show_toast(tr(Str::SvLockedToast));
        g_ui.play(Sfx::Error);
        PV_LOG("Play: %s refused, save %s is in use", g.game.id.c_str(), save_id.c_str());
        return;
    }
    app::SessionSettings s;
    s.game = g;
    s.save_id = save_id;
    s.volume = 0; // fades in as it takes focus
    s.muted = true;
    s.log_frame_hash_at = m_opts.log_frame_hash_at;
    auto h = std::make_unique<Handheld>();
    h->serial = m_next_serial++;
    h->game = index;
    h->session = std::make_unique<app::Session>(*m_library, s);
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
    if (m_tab != Tab::Library) switch_tab(Tab::Library);
    m_zone = Zone::Content;
    m_menu_open = false;
    m_cart_menu = -1;
    PV_LOG("Play: %s (save %s), %zu running", g.game.id.c_str(), save_id.c_str(), m_hh.size());
}

void HostApp::request_turn_off(Handheld& h) {
    if (!h.session || h.off_t >= 0) return;
    m_menu_open = false;
    if (h.session->turn_off_requested()) {
        // A second Turn off while the game is still saving: warn first.
        m_modal = Modal::MidSave;
        m_midsave_serial = h.serial;
        m_modal_t = 0;
        m_modal_focus = 0;
        g_ui.play(Sfx::Prompt);
        return;
    }
    h.session->request_turn_off();
    g_ui.play(Sfx::Tick);
}

void HostApp::update_handhelds() {
    if (m_hh.empty()) return;
    m_stage_t += Scene::DeltaTime();
    for (size_t i = 0; i < m_hh.size(); i++) update_handheld(*m_hh[i], (int)i);

    // A handheld whose power-off animation is over leaves the stage; its dialog
    // (or toast) follows, one dialog at a time.
    for (int i = 0; i < (int)m_hh.size();) {
        Handheld& h = *m_hh[i];
        if (h.off_t < 0 || h.off_t < g_ui.dur(kPowerOff + kDrop)) {
            i++;
            continue;
        }
        if (h.ended && h.ended->end != app::SessionEnd::TurnedOff) m_endings.emplace_back(h.game, *h.ended);
        else if (h.ended && !h.ended->backup_error.empty()) show_toast(tr(Str::BackupFailedToast));
        if (m_menu_serial == h.serial) m_menu_open = false;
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
    const double dt = Scene::DeltaTime();
    h.play_t += dt;
    if (!h.seat_played && h.play_t >= g_ui.dur(kSeat)) {
        g_ui.play(Sfx::Seat);
        h.seat_played = true;
    }
    if (!h.power_played && h.play_t >= g_ui.dur(kSeat) + 0.05) {
        g_ui.play(Sfx::PowerOn);
        h.power_played = true;
    }
    if (h.session && h.session->take_frame(h.frame, h.frame_seq)) {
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
        const int vol = app::faded_volume(h.audio, m_cfg.game_volume);
        h.session->set_volume(vol, vol == 0);
    }
    const bool glow = focused && m_zone == Zone::Content && m_modal == Modal::None;
    h.glow = app::fade_toward(h.glow, glow ? 1.0 : 0.0, dt, g_ui.animations ? kGlowFade : kQuickFade);

    if (h.session && h.session->finished() && h.off_t < 0) {
        h.ended = h.session->outcome();
        h.off_t = 0;
        if (m_menu_serial == h.serial) m_menu_open = false;
        if (m_modal == Modal::MidSave && m_midsave_serial == h.serial) m_modal = Modal::None;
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
    m_fps_t += Scene::DeltaTime();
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
    if (!line.empty()) PV_LOG("frame rate: %s", line.c_str());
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
    const double W = Scene::Width(), H = Scene::Height();
    const double dt = Scene::DeltaTime();
    const double top = px(124);
    const int n = (int)m_hh.size();
    const auto slots = app::stage_layout(n, m_focus, W, (int)H);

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
        const double tx = slots[i].x, tk = slots[i].scale;
        if (!h.placed) {
            h.x = tx;
            h.k = tk;
            h.placed = true;
        } else {
            h.x += (tx - h.x) * follow;
            h.k += (tk - h.k) * follow;
            if (std::abs(tx - h.x) < 0.5) h.x = tx;
            if (std::abs(tk - h.k) < 0.01) h.k = tk;
        }
        const double hs = h.k / 3.0; // shell scale relative to the 3x reference
        const double sw = std::round(580 * hs), sh = std::round(712 * hs);
        const double sy = std::round(top + (H - top - sh) / 2 + 52 * hs / 2);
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
        const double hs = h.k / 3.0;
        double off_line = 0; // 0..1 screen shrink
        if (h.off_t >= 0) off_line = g_ui.animations ? clamp01(h.off_t / kPowerOff) : 1.0;
        const bool powered = h.play_t >= g_ui.dur(kSeat) && off_line < 1.0;
        double open = g_ui.animations ? clamp01((h.play_t - kSeat) / kPowerOn) : 1.0;
        if (h.off_t >= 0) open = 1.0 - off_line;
        const bool audible = app::is_audible(i, m_focus, h.off_t >= 0) && m_cfg.game_volume > 0;
        draw_handheld(h, shells[i], hs, powered, open, audible);

        // The cart flies from the shelf or the top row into the slot.
        const double fly = g_ui.animations ? ease_out(h.play_t / kSeat) : 1.0;
        if (fly < 1.0 && h.game >= 0 && h.fly_from.w > 0) {
            const auto& g = m_games[h.game];
            const auto label = app::cart_label(g.game.title);
            const RectF& sh = shells[i];
            const RectF to{sh.x + 140 * hs, sh.y - 52 * hs, 300 * hs, 345 * hs};
            const RectF r{Math::Lerp(h.fly_from.x, to.x, fly), Math::Lerp(h.fly_from.y, to.y, fly),
                          Math::Lerp(h.fly_from.w, to.w, fly), Math::Lerp(h.fly_from.h, to.h, fly)};
            draw_cartridge(r, CartArt{g.game.id, u8(label.kicker), u8(label.name), U"", U"", false}, false);
        }
    }

    // Menu beside its handheld, then clicks on the handhelds themselves.
    if (m_menu_open) {
        Handheld* mh = handheld_by_serial(m_menu_serial);
        int mi = -1;
        for (int i = 0; i < n; i++)
            if (m_hh[i].get() == mh) mi = i;
        if (mh && mh->off_t < 0 && mi >= 0) draw_handheld_menu(*mh, shells[mi], mi == 0 && n > 1);
        else m_menu_open = false;
    }
    // While the cart menu is open, a click either lands in it or closes it.
    const bool cart_menu_click = m_cart_menu >= 0 && MouseL.down();
    int hover = -1;
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        if (m_hh[*it]->off_t < 0 && shells[*it].mouseOver()) {
            hover = *it;
            break;
        }
    }
    if (!g_ui.mouse_consumed && !cart_menu_click && hover >= 0 && MouseL.down()) {
        Handheld& h = *m_hh[hover];
        if (h.play_t < g_ui.dur(kSeat + kPowerOn)) {
            // A click during the boot animation only skips it (and focuses that handheld).
            h.play_t = kSeat + kPowerOn;
            m_zone = Zone::Content;
            set_focus(hover);
        } else if (hover != m_focus) {
            m_zone = Zone::Content; // a click on an unfocused handheld focuses it
            m_menu_open = false;
            set_focus(hover);
        } else if (m_zone != Zone::Content) {
            m_zone = Zone::Content;
            g_ui.play(Sfx::Tick);
        } else if (h.session && h.session->turn_off_requested()) {
            request_turn_off(h); // still saving: offer Turn off anyway
        } else if (m_menu_open && m_menu_serial == h.serial) {
            m_menu_open = false;
            g_ui.play(Sfx::Tick);
        } else {
            m_menu_open = true; // a click on the focused handheld opens its menu
            m_menu_serial = h.serial;
            m_menu_controllers = false;
            m_menu_item = 1; // focus never starts on Turn off
            m_menu_t = 0;
            g_ui.play(Sfx::Tick);
        }
    }
    if (hover >= 0 && !g_ui.mouse_consumed) Cursor::RequestStyle(CursorStyle::Hand);
}

void HostApp::draw_handheld(const Handheld& h, const RectF& shell, double hs, bool powered, double open,
                            bool audible) {
    const Theme& t = T();
    auto at = [&](double x, double y) { return Vec2{shell.x + x * hs, shell.y + y * hs}; };
    auto rect = [&](double x, double y, double w, double hh) { return RectF{shell.x + x * hs, shell.y + y * hs, w * hs, hh * hs}; };

    // Cart peeking out of the slot (behind the shell).
    if (h.game >= 0 && h.play_t >= g_ui.dur(kSeat)) {
        const auto& g = m_games[h.game];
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
    const double gl = h.glow;
    if (gl > 0) RoundRect{shell, 32 * hs}.drawShadow(Vec2{0, 0}, px(18), px(8), times_alpha(t.glow, gl));
    RoundRect{shell, 40 * hs}.drawShadow(Vec2{0, 18 * hs}, 40 * hs, 0, t.shadow);
    body.draw(t.shell);
    body.drawFrame(2 * hs, t.shell_edge);
    if (gl > 0) {
        shell.stretched(px(1.5)).rounded(32 * hs + px(1.5), 32 * hs + px(1.5), 96 * hs + px(1.5), 32 * hs + px(1.5))
            .drawFrame(px(3), times_alpha(t.focus, gl));
        shell.stretched(px(3.5)).rounded(32 * hs + px(3.5), 32 * hs + px(3.5), 96 * hs + px(3.5), 32 * hs + px(3.5))
            .drawFrame(px(1), times_alpha(t.focus_edge, gl));
    }

    // Lens and screen
    rect(30, 30, 520, 472).rounded(18 * hs, 18 * hs, 44 * hs, 18 * hs).draw(t.lens);
    const RectF scr{std::round(shell.x + 50 * hs), std::round(shell.y + 50 * hs), std::round(480 * hs),
                    std::round(432 * hs)};
    scr.draw(t.screen_off);
    if (powered && open > 0) {
        const double oh = std::max(scr.h * ease_out(open), 2.0 * hs);
        const RectF band{scr.x, scr.center().y - oh / 2, scr.w, oh};
        if (h.have_frame) {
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
            const double a = 0.45 + 0.55 * Periodic::Sine0_1(1.2s);
            text_center(tr(Str::Booting), 26 * hs / g_ui.u, scr.center(), with_alpha(t.ink_muted, a));
        }
        if (h.session && h.session->turn_off_requested() && h.off_t < 0) {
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

    // Its own controller: a small badge on the shell, beside the power LED.
    if (h.pad) {
        const String label = fill(tr(Str::PadBadge), Format(h.pad->index + 1));
        const double fs = 17 * hs / g_ui.u;
        const double bw = (12 + 30 + 8 + 14) * hs + text_width(label, fs);
        const RectF badge{shell.x + 76 * hs, shell.y + 515 * hs, bw, 36 * hs};
        badge.rounded(badge.h / 2).draw(t.surface_alt);
        badge.rounded(badge.h / 2).drawFrame(1.5 * hs, 0, with_alpha(t.ink_muted, 0.35));
        const RectF icon{badge.x + 12 * hs, badge.center().y - 10 * hs, 30 * hs, 20 * hs};
        icon.rounded(10 * hs).draw(t.ink_muted);
        Circle{icon.x + 9 * hs, icon.center().y, 2.6 * hs}.draw(t.surface);
        Circle{icon.x + 21 * hs, icon.center().y, 2.6 * hs}.draw(t.surface);
        text_left_center(label, fs, Vec2{icon.x + icon.w + 8 * hs, badge.center().y}, t.ink);
    }

    // Speaker badge: on while this game is audible (it follows focus).
    const Circle spk{at(562, -4), 32 * hs};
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

void HostApp::draw_handheld_menu(Handheld& h, const RectF& shell, bool outer_left) {
    const Theme& t = T();
    const double open = g_ui.animations ? ease_out(m_menu_t / 0.12) : 1.0;
    const String off = tr(Str::TurnOff), other = tr(Str::UseAnotherController);
    std::vector<String> items = {off, other};
    if (m_menu_controllers) {
        items.push_back(tr(Str::NoOwnController));
        for (auto& c : m_controllers) items.push_back(c.name);
    }
    double w = px(252);
    for (auto& s : items) w = std::max(w, text_width(s, 20) + px(12 + 46 + 14 + 12));
    const double item_h = px(52), off_h = px(60), gap = px(10), pad = px(12);
    const double h_menu = pad * 2 + off_h + gap + item_h + (m_menu_controllers ? (items.size() - 2) * (item_h + gap) : 0);
    // On the handheld's outer side; it may overlap the shell when space is tight.
    double x;
    double slide;
    if (outer_left) {
        x = std::max(px(24), shell.x - px(36) - w);
        slide = px(24) * (1.0 - open);
    } else {
        x = shell.x + shell.w + px(36);
        if (x + w > Scene::Width() - px(70)) x = Scene::Width() - px(70) - w;
        slide = -px(24) * (1.0 - open);
    }
    const RectF menu{x + slide, shell.y + px(30), w, h_menu};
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
    auto is_own = [&](const DetectedController& c) {
        return h.pad && h.pad->kind == c.kind && h.pad->index == c.index;
    };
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
            const bool chosen = (i == 2 && !h.pad) || (i > 2 && is_own(m_controllers[i - 3]));
            if (chosen) Circle{ir.x + px(28), ir.center().y, px(6)}.draw(t.accent);
        }
        text_fit(items[i], 20, 15, Vec2{tx, ir.center().y}, ir.x + ir.w - px(12) - tx, t.ink);
        if (hovered(ir)) Cursor::RequestStyle(CursorStyle::Hand);
        if (clicked(ir)) activate = i;
        y += item_h + gap;
    }
    if (activate >= count) activate = -1;
    if (activate == 0) {
        request_turn_off(h);
    } else if (activate == 1) {
        m_menu_controllers = !m_menu_controllers;
        m_controllers = detect_controllers();
        g_ui.play(Sfx::Tick);
    } else if (activate >= 2) {
        // Assigns a controller to this handheld only (for this run; not saved).
        if (activate == 2) {
            h.pad.reset();
        } else {
            const auto& c = m_controllers[activate - 3];
            for (auto& o : m_hh) // a controller drives one handheld at a time
                if (o.get() != &h && o->pad && o->pad->kind == c.kind && o->pad->index == c.index) o->pad.reset();
            h.pad = app::ControllerChoice{c.kind, c.index, c.name.toUTF8()};
            PV_LOG("controller %s assigned to %s", h.pad->name.c_str(),
                   h.session ? h.session->instance_id().c_str() : "?");
        }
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
// top-row cart menu
// ---------------------------------------------------------------------------

void HostApp::open_cart_menu(int game) {
    if (game < 0 || game >= (int)m_games.size()) return;
    // A playing cart focuses its handheld.
    if (const int h = handheld_of_game(game); h >= 0) {
        if (m_hh[h]->off_t >= 0) return;
        if (m_tab != Tab::Library) switch_tab(Tab::Library);
        m_cart_menu = -1;
        m_menu_open = false;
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
    m_menu_open = false;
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
    const bool gb = g.game.platform == "gb";
    const bool can_start = gb && !at_cap();
    const String note = !gb ? tr(Str::PlayN64Later) : at_cap() ? tr(Str::CapReached) : String();
    const RectF from = m_row_carts[m_cart_menu];
    const double open = g_ui.animations ? ease_out(m_cart_menu_t / 0.12) : 1.0;

    const double w = px(480), pad = px(24);
    const double note_h = note.isEmpty() ? 0 : px(10 + 52);
    const double h = pad + px(36) + (gb ? px(34 + 28) : 0) + px(18) + px(60) + note_h + pad;
    const double x = std::clamp(from.x, px(24), Scene::Width() - px(24) - w);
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
        String last = tr(Str::DetailNeverPlayed);
        if (auto rec = m_library->record(sid); rec && !rec->last_played.empty())
            last = fill(tr(Str::DetailLastPlayed), u8(rec->last_played));
        text_fit(last, 17, 14, Vec2{menu.x + pad, y + px(34 + 14)}, menu.w - pad * 2, t.ink_muted);
        y += px(34 + 28);
    }
    y += px(18);
    const String start = tr(Str::StartOnItsOwn);
    const RectF sr{menu.x + pad, y, menu.w - pad * 2, px(60)};
    bool hit = pill_button(sr, start, ButtonKind::Primary, can_start, can_start, 22);
    if (can_start && (KeyEnter.down() || KeySpace.down()) && Scene::FrameCount() != m_keys_used_frame) hit = true;
    y += px(60);
    if (!note.isEmpty()) text_box(note, 17, RectF{menu.x + pad, y + px(10), menu.w - pad * 2, px(52)}, t.ink_muted);

    if (MouseL.down() && menu.mouseOver()) g_ui.mouse_consumed = true;
    if (hit && can_start) {
        start_game(m_cart_menu);
        return;
    }
    // A click outside closes it (a click on another cart opens that one instead).
    if (MouseL.down() && !menu.mouseOver() && m_cart_menu_t > 0 && !from.mouseOver()) m_cart_menu = -1;
}

} // namespace pv::ui
