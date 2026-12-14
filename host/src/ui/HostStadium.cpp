// Pokémon Stadium on the stage: a TV with the Nintendo 64 below it. It always
// runs alone, so this file also holds what happens before it starts or makes
// room: the confirm dialog and the start that waits for the other games.
// Four controller ports: the keyboard and the controllers find theirs by themselves.
#include <algorithm>
#include <cmath>

#include "../app/Catalogue.hpp"
#include "../app/InputMap.hpp"
#include "../app/Stage.hpp"
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"

namespace pv::ui {

namespace {

constexpr double kCollapse = motion::kShelfCollapse; // shelf shrinks into the top row
constexpr double kConsoleIn = 0.18; // console rises, cart slides into its slot
constexpr double kTvIn = 0.26;     // the TV slides in from the side
constexpr double kPowerOn = motion::kPowerOnLine;  // bright line opens to the full screen
constexpr double kPowerOff = motion::kPowerOffLine; // screen shrinks to a line
constexpr double kLeave = 0.18;    // console and TV leave

String u8(const std::string& s) { return Unicode::FromUTF8(s); }
ColorF times_alpha(const ColorF& c, double k) { return ColorF{c.r, c.g, c.b, c.a * k}; }

} // namespace

bool HostApp::is_n64(int game) const {
    return game >= 0 && game < (int)m_games.size() && m_games[game].game.platform == "n64";
}

HostApp::Handheld* HostApp::stadium() const {
    for (const auto& h : m_hh)
        if (is_n64(h->game)) return h.get();
    return nullptr;
}

// Turns every running game off. `game` starts when all of them ended cleanly.
void HostApp::turn_off_and_start(int game) {
    if (game < 0 || game >= (int)m_games.size()) return;
    close_handheld_menu();
    m_cable_menu = 0;
    m_cart_menu = -1;
    if (!m_endings.empty()) { // one of them has just failed: its dialog comes first
        PV_LOG("Play: %s not started, another game did not end cleanly", m_games[game].game.id.c_str());
        return;
    }
    PV_LOG("Play: %s starts when every running game is off", m_games[game].game.id.c_str());
    m_pending.set(game);
    m_selected = game; // its cart flies from the shelf
    m_detail_focus = -1;
    m_shelf_snap = true;
    for (auto& h : m_hh)
        if (h->off_t < 0 && h->session && !h->session->turn_off_requested()) h->session->request_turn_off();
    g_ui.play(Sfx::Tick);
}

// ---------------------------------------------------------------------------
// controllers
// ---------------------------------------------------------------------------

void HostApp::forward_stadium_input(Handheld& h) {
    if (!h.session) return;
    app::PortRouting r;
    r.window_active = Window::GetState().focused;
    r.keyboard = game_has_keyboard();
    r.pads = m_tab == Tab::Library && page_has_keys();
    r.ports = m_ports;
    r.menu_pad = m_menu_open ? m_menu_pad : -1;
    // What is held while a menu, a dialog or another page has the input stays hidden until it is released.
    std::vector<int> held;
    for (int code = 0x08; code <= 0xFE; code++)
        if (!app::is_reserved_key(code) && Input{InputDeviceType::Keyboard, (uint8)code}.pressed()) held.push_back(code);
    if (!r.window_active || !r.keyboard) m_n64_keys_hidden = held;
    auto is_hidden = [&](int code) {
        return std::find(m_n64_keys_hidden.begin(), m_n64_keys_hidden.end(), code) != m_n64_keys_hidden.end();
    };
    std::erase_if(m_n64_keys_hidden, [&](int code) { return std::find(held.begin(), held.end(), code) == held.end(); });
    std::erase_if(held, is_hidden);
    r.keys = app::n64_keyboard(m_cfg.bindings, held);
    for (const auto& c : m_controllers) {
        const int key = app::pad_key(c.kind, c.index);
        const auto now = app::n64_controller(m_cfg.bindings, c.kind, controller_state(c.kind, c.index));
        platform::pad::Port& hidden = m_n64_pads_hidden[key];
        if (!r.window_active || !r.pads || key == r.menu_pad) hidden = now;
        r.controllers.push_back({key, app::n64_without_hidden(hidden, now)});
    }
    h.session->set_ports(app::route_ports(r));
}

void HostApp::hide_n64_input() {
    m_n64_keys_hidden.clear();
    for (int code = 0x08; code <= 0xFE; code++)
        if (!app::is_reserved_key(code) && Input{InputDeviceType::Keyboard, (uint8)code}.pressed()) m_n64_keys_hidden.push_back(code);
    for (const auto& c : m_controllers)
        m_n64_pads_hidden[app::pad_key(c.kind, c.index)] =
            app::n64_controller(m_cfg.bindings, c.kind, controller_state(c.kind, c.index));
}

// Xbox-style controllers vibrate while the game runs the motor of their port.
void HostApp::update_rumble(const Handheld* h) {
    const bool on_stage = h && h->live() && Window::GetState().focused && m_tab == Tab::Library && page_has_keys() && !m_menu_open;
    for (int i = 0; i < (int)m_rumbling.size(); i++) {
        bool want = false;
        for (int port = 0; on_stage && port < (int)m_ports.size(); port++)
            want = want || (m_ports[port] == app::pad_key(app::ControllerKind::XInput, i) && h->session->rumble(port));
        if (want == m_rumbling[i]) continue;
        m_rumbling[i] = want;
        if (want) XInput(i).setVibration(XInputVibration{0.6, 0.6});
        else XInput(i).stopVibration();
    }
}

// ---------------------------------------------------------------------------
// stage
// ---------------------------------------------------------------------------

void HostApp::draw_stadium_stage(Handheld& h) {
    const double W = page_w(), H = page_h();
    const app::TvLayout l = app::tv_layout(W, (int)H, px(124));

    const double collapse = g_ui.animations ? clamp01(m_stage_t / kCollapse) : 1.0;
    if (collapse < 1.0 && h.off_t < 0) draw_shelf(1.0 - ease_out(collapse), -px(160) * ease_out(collapse));

    // In: the console rises from below, the TV slides in from the right. Out: the other way round.
    const double rise = g_ui.animations ? ease_out(h.play_t / kConsoleIn) : 1.0;
    const double slide = g_ui.animations ? ease_out(h.play_t / kTvIn) : 1.0;
    double leave = 0, off_line = 0;
    if (h.off_t >= 0) {
        leave = g_ui.animations ? ease_out((h.off_t - kPowerOff) / kLeave) : 1.0;
        off_line = g_ui.animations ? clamp01(h.off_t / kPowerOff) : 1.0;
    }
    const Vec2 console_off{0, std::round(std::max(1.0 - rise, leave) * (H - l.cart.y + px(40)))};
    const Vec2 tv_off{std::round(std::max(1.0 - slide, leave) * (W - l.tv.x + px(40))), 0};
    const bool powered = h.play_t >= g_ui.dur(kTvIn) && off_line < 1.0;
    double open = powered ? (g_ui.animations ? clamp01((h.play_t - kTvIn) / kPowerOn) : 1.0) : 0.0;
    if (h.off_t >= 0) open = 1.0 - off_line;

    // The cart flies from the shelf or the top row into the slot, behind the console's front.
    if (rise < 1.0 && h.game >= 0 && h.fly_from.w > 0) {
        const auto& g = m_games[h.game];
        const auto label = app::cart_label(g.game.title);
        const double ch = l.cart.w * 300 / 360;
        const RectF r{Math::Lerp(h.fly_from.x, l.cart.x, rise), Math::Lerp(h.fly_from.y, l.cart.y, rise),
                      Math::Lerp(h.fly_from.w, l.cart.w, rise), Math::Lerp(h.fly_from.h, ch, rise)};
        draw_cartridge(r, CartArt{g.game.id, u8(label.kicker), u8(label.name), U"", U"", true}, false);
    }
    draw_console(h, l, console_off, powered);
    draw_tv(h, l, tv_off, open);
    // In the game runtime the game's own window covers the TV's screen once it stands still and is on.
    h.screen = RectF{l.screen.x + tv_off.x, l.screen.y + tv_off.y, l.screen.w, l.screen.h};
    h.screen_open = powered && open >= 1.0;
    h.settled = tv_off.x == 0 && console_off.y == 0 && h.off_t < 0;

    const RectF tv{l.tv.x + tv_off.x, l.tv.y, l.tv.w, l.tv.h};
    const RectF console{l.console.x, l.console.y + console_off.y, l.console.w, l.console.h};
    draw_pak_pills(h, l, console_off.y);
    if (m_menu_open) {
        if (m_menu_serial == h.serial && h.off_t < 0) draw_handheld_menu(h, tv, false);
        else close_handheld_menu();
    }
    const bool cart_menu_click = m_cart_menu >= 0 && mouse_down();
    if (h.off_t < 0 && !g_ui.mouse_consumed && (tv.mouseOver() || console.mouseOver())) {
        Cursor::RequestStyle(CursorStyle::Hand);
        if (!cart_menu_click && feel(0x57AD1ull << 44, true).fired) click_running_game(m_focus, kTvIn + kPowerOn);
    }
}

void HostApp::draw_tv(const Handheld& h, const app::TvLayout& l, const Vec2& offset, double open) {
    const Theme& t = T();
    const double k = l.scale;
    const RectF body{l.tv.x + offset.x, l.tv.y + offset.y, l.tv.w, l.tv.h};
    const RectF scr{l.screen.x + offset.x, l.screen.y + offset.y, l.screen.w, l.screen.h};
    const RoundRect frame{body, 36 * k};

    // Feet, then the frame.
    for (double side : {-1.0, 1.0})
        RectF{Arg::topCenter = Vec2{body.center().x + side * 210 * k, body.y + body.h - 4 * k}, 130 * k, 16 * k}
            .rounded(0, 0, 10 * k, 10 * k)
            .draw(t.tv_body);
    if (h.glow > 0) frame.drawShadow(Vec2{0, 0}, px(18), px(8), times_alpha(t.glow, h.glow));
    frame.drawShadow(Vec2{0, 18 * k}, 44 * k, 0, t.shadow);
    frame.draw(t.tv_body);
    frame.drawFrame(2 * k, 0, ColorF{1, 0.08});
    if (h.glow > 0) {
        frame.drawFrame(0, px(3), times_alpha(t.focus, h.glow));
        frame.stretched(px(3)).drawFrame(0, px(1), times_alpha(t.focus_edge, h.glow));
    }
    const double r = 10 * k;
    scr.stretched(5 * k).rounded(r + 5 * k).draw(ColorF{0, 0.35});
    scr.rounded(r).draw(t.tv_screen);

    const double size = 26 * k / g_ui.u;
    if (open > 0) {
        const double oh = std::max(scr.h * ease_out(open), 2.0 * k);
        const RectF band{scr.x, scr.center().y - oh / 2, scr.w, oh};
        if (h.have_frame) {
            const Rect old = Graphics2D::GetScissorRect();
            const ScopedRenderStates2D rs{SamplerState::ClampLinear, RasterizerState::SolidCullNoneScissor};
            Graphics2D::SetScissorRect(band.asRect());
            scr.rounded(r)(h.tex).draw();
            Graphics2D::SetScissorRect(old);
            if (open < 1.0) band.draw(ColorF{1, 1, 1, 0.6 * (1.0 - open)});
        } else if (open < 1.0) {
            band.draw(ColorF{0.93, 0.96, 1.0});
        }
        if (h.session && !h.have_frame && open >= 1.0 && h.session->seconds_since_start() > 2.0) {
            if (!h.booting_logged) {
                h.booting_logged = true;
                PV_LOG("%s: Booting… shown on its screen", h.session->instance_id().c_str());
            }
            const double a = 0.45 + 0.55 * Periodic::Sine0_1(1.2s);
            text_center(tr(Str::Booting), size, scr.center(), ColorF{hex6(0xC9D0EE), a});
        }
        if (h.session && h.session->turn_off_requested() && h.off_t < 0) {
            const RectF bar{scr.x, scr.center().y - 40 * k, scr.w, 80 * k};
            bar.draw(with_alpha(t.tv_screen, 0.92));
            text_center(tr(Str::SavingOneMoment), size, bar.center(), hex6(0xC9D0EE));
        }
    }

    const RectF led{Arg::center = Vec2{body.x + body.w - 50 * k, body.y + body.h - 14 * k}, 14 * k, 8 * k};
    if (open > 0) {
        led.rounded(4 * k).drawShadow(Vec2{0, 0}, 8 * k, 0, t.power_led);
        led.rounded(4 * k).draw(t.power_led);
    } else {
        led.rounded(4 * k).draw(hex6(0x8A7F85));
    }
}

void HostApp::draw_console(const Handheld& h, const app::TvLayout& l, const Vec2& offset, bool powered) {
    const Theme& t = T();
    const double k = l.console_scale;
    const RectF body{l.console.x + offset.x, l.console.y + offset.y, l.console.w, l.console.h};
    auto at = [&](double x, double y) { return Vec2{body.x + x * k, body.y + y * k}; };
    auto rect = [&](double x, double y, double w, double hh) { return RectF{body.x + x * k, body.y + y * k, w * k, hh * k}; };

    // The cartridge stands in the slot, its label just above the console.
    if (h.game >= 0 && h.play_t >= g_ui.dur(kConsoleIn)) {
        const auto& g = m_games[h.game];
        const RectF cart{l.cart.x + offset.x, l.cart.y + offset.y, l.cart.w, l.cart.h + 20 * k};
        const Polygon shape = cart.rounded(14 * k, 14 * k, 0, 0);
        shape.draw(t.cart_n64);
        shape.drawFrame(2 * k, hex(0x00000033));
        const RectF label = cart.stretched(-12 * k, -24 * k, -22 * k, -24 * k);
        label.rounded(6 * k).draw(game_color(g.game.id));
        text_center(u8(app::cart_label(g.game.title).name).uppercased(), 16 * k / g_ui.u, label.center(),
                    game_label_ink(g.game.id));
    }

    RoundRect{body, 30 * k}.drawShadow(Vec2{0, 14 * k}, 32 * k, 0, t.shadow);
    const Polygon shape = body.rounded(28 * k, 28 * k, 40 * k, 40 * k);
    shape.draw(t.console);
    shape.drawFrame(2 * k, ColorF{1, 0.10});
    rect(86, 0, 228, 12).rounded(0, 0, 8 * k, 8 * k).draw(ColorF{0, 0.30}); // the slot
    rect(40, 26, 64, 18).rounded(9 * k).draw(ColorF{1, 0.16});              // two buttons
    rect(116, 26, 40, 18).rounded(9 * k).draw(ColorF{1, 0.10});
    const Circle led{at(352, 35), 8 * k};
    if (powered) {
        led.drawShadow(Vec2{0, 0}, 9 * k, 0, t.power_led);
        led.draw(t.power_led);
    } else {
        led.draw(hex6(0x8A7F85));
    }

    // Four ports; a ring marks the ones that somebody plays.
    rect(34, 62, 332, 72).rounded(26 * k).draw(ColorF{0, 0.20});
    for (int port = 0; port < (int)m_ports.size(); port++) {
        const Vec2 c = at(82 + port * 78.7, 98);
        const bool plugged = port == 0 || m_ports[port] >= 0;
        Circle{c, 23 * k}.draw(ColorF{0, 0.45});
        Circle{c, 23 * k}.drawFrame(2.5 * k, 0, plugged ? t.power_led : ColorF{1, 0.22});
        text_center(Format(port + 1), 17 * k / g_ui.u, c, plugged ? ColorF{1} : ColorF{1, 0.45});
    }
}

// ---------------------------------------------------------------------------
// "Start Pokémon Stadium?"
// ---------------------------------------------------------------------------

void HostApp::draw_stadium_modal(double scale) {
    const Theme& t = T();
    const double W = page_w(), H = page_h();
    const RectF card{W / 2 - px(460), H / 2 - px(200), px(920), px(400)};
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const bool known = m_confirm_start >= 0 && m_confirm_start < (int)m_games.size();
    const RectF body = card_with_header(card, known ? u8(m_games[m_confirm_start].game.title) : String(),
                                        tr(Str::StadiumTitle), known ? game_color(m_games[m_confirm_start].game.id) : t.accent);
    Array<String> names;
    for (const auto& h : m_hh)
        if (h->off_t < 0) names << u8(app::cart_label(m_games[h->game].game.title).name);
    if (names.isEmpty()) { // the last one has just ended by itself
        m_modal = Modal::None;
        return;
    }
    String lead = tr(Str::StadiumLeadAll), lose = tr(Str::StadiumLoseAll);
    if (names.size() == 1) {
        lead = tr(Str::StadiumLeadOne);
        lose = tr(Str::StadiumLoseOne).replaced(U"{0}", names[0]);
    } else if (names.size() == 2) {
        lead = tr(Str::StadiumLeadTwo);
        lose = tr(Str::StadiumLoseTwo).replaced(U"{0}", names[0]).replaced(U"{1}", names[1]);
    }
    text_box(lead, 26, RectF{body.x + px(40), body.y + px(30), body.w - px(80), px(44)}, t.ink);
    text_box(lose, 22, RectF{body.x + px(40), body.y + px(78), body.w - px(80), px(72)}, t.ink_muted);

    const String cancel = tr(Str::Cancel), go = tr(Str::TurnOffAndContinue);
    const double cw = std::max(pill_width(cancel, 24, 40), px(160)), gw = pill_width(go, 24, 40);
    const double by = card.y + card.h - px(32 + 68);
    const RectF gr{card.x + card.w - px(40) - gw, by, gw, px(68)};
    const RectF cr{gr.x - px(16) - cw, by, cw, px(68)};
    const uint32 pad = dialog_input();
    auto pressed = [&](app::GbButton b) { return (pad & app::gb_button_bit(b)) != 0; };
    if (KeyLeft.down() || pressed(app::GbButton::Left)) m_modal_focus = 0;
    if (KeyRight.down() || pressed(app::GbButton::Right)) m_modal_focus = 1;
    bool cancel_hit = pill_button(cr, cancel, ButtonKind::Secondary, m_modal_focus == 0);
    bool go_hit = pill_button(gr, go, ButtonKind::DangerFilled, m_modal_focus == 1);
    if (m_modal_t > 0 && (key_enter() || pressed(app::GbButton::A))) (m_modal_focus == 0 ? cancel_hit : go_hit) = true;
    if (pressed(app::GbButton::B)) cancel_hit = true;
    if (cancel_hit) m_modal = Modal::None;
    if (go_hit) {
        m_modal = Modal::None;
        turn_off_and_start(m_confirm_start);
    }
}

} // namespace pv::ui
