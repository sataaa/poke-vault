// Pokémon Stadium on the stage: a TV with the Nintendo 64 below it. It always
// runs alone, so this file also holds what happens before it starts or makes
// room: the confirm dialog and the start that waits for the other games.
// Four controller ports: the keyboard and the controllers find theirs by themselves.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

#include "../app/Catalogue.hpp"
#include "../app/DolphinSession.hpp"
#include "../app/HostNav.hpp"
#include "../app/InputMap.hpp"
#include "../app/Placeholder.hpp"
#include "../app/Stage.hpp"
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"
#include "TipKeys.hpp"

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

// A restart mark: a ring open at the upper left, its arrowhead going round clockwise.
void restart_arrow(const Vec2& c, double r, double lw, const ColorF& ink) {
    Circle{c, r}.drawArc(50_deg, 250_deg, lw / 2, lw / 2, ink); // angles from 12 o'clock, clockwise
    const double a = Math::ToRadians(300.0);
    const Vec2 out{std::sin(a), -std::cos(a)}, along{std::cos(a), std::sin(a)};
    const Vec2 p = c + out * r;
    const double hs = lw * 1.7;
    Triangle{p + along * hs * 1.1, p - along * hs * 0.4 + out * hs, p - along * hs * 0.4 - out * hs}.draw(ink);
}

} // namespace

// A game on the TV: Pokémon Stadium and the GameCube games. Each runs alone, on the TV and its console.
bool HostApp::is_n64(int game) const { return game >= 0 && game < (int)m_games.size() && m_games[game].game.tv(); }

bool HostApp::game_is_gba(int game) const { return game >= 0 && game < (int)m_games.size() && m_games[game].game.gba(); }

bool HostApp::runs_alone(int game) const { return game >= 0 && game < (int)m_games.size() && m_games[game].game.alone(); }

HostApp::Handheld* HostApp::alone_game() const {
    for (const auto& h : m_hh)
        if (runs_alone(h->game)) return h.get();
    return nullptr;
}

app::AloneWords HostApp::alone_words_for(int game) const {
    std::vector<std::string> running;
    for (const auto& h : m_hh)
        if (h->off_t < 0) running.push_back(m_games[h->game].game.platform);
    return app::alone_words(m_games[game].game.platform, running);
}

String HostApp::alone_note(int game) const {
    const String name = u8(app::cart_label(m_games[game].game.title).name);
    return format_str(tr(alone_words_for(game).game_boy_note ? Str::StadiumRunsAlone : Str::GameRunsAlone), {name});
}

HostApp::Handheld* HostApp::stadium() const {
    for (const auto& h : m_hh)
        if (is_n64(h->game)) return h.get();
    return nullptr;
}

app::PortPads HostApp::stadium_ports() const {
    const Handheld* h = stadium();
    return app::stadium_ports(h ? h->controller_index : -1);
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
    m_pending.set(app::hold_game(m_games, game));
    m_selected = game; // its cart flies from the shelf
    m_detail_focus = -1;
    m_shelf_snap = true;
    for (auto& h : m_hh)
        if (h->off_t < 0 && h->session && !h->session->turn_off_requested()) h->session->request_turn_off();
    g_ui.play(Sfx::Tick);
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
        const double ch = l.cart.w * 300 / 360;
        const RectF r{Math::Lerp(h.fly_from.x, l.cart.x, rise), Math::Lerp(h.fly_from.y, l.cart.y, rise),
                      Math::Lerp(h.fly_from.w, l.cart.w, rise), Math::Lerp(h.fly_from.h, ch, rise)};
        draw_cartridge(r, cart_art(g.game), false);
    }
    draw_console(h, l, console_off, powered);
    draw_tv(h, l, tv_off, open);
    draw_fast_tag(h, RectF{l.tv.x + tv_off.x, l.tv.y, l.tv.w, l.tv.h}, g_ui.u, true);
    // A GameCube game's Game Boy Advance (port 2): its screen beside the TV, where its own window shows.
    RectF gba_body{0, 0, 0, 0};
    if (h.game >= 0 && m_games[h.game].game.gamecube() && h.session && !h.session->paks().empty()) {
        const app::StageRect g = app::gba_beside_tv(l, W, (int)H, px(24));
        const RectF scr{g.x + tv_off.x, g.y, g.w, g.h};
        const Theme& t = T();
        const double k = scr.w / 240;
        // Wide bands above and below, thin at the sides; inside the page, never over the TV.
        const app::GbaShellPlace place = app::gba_shell_place(g, l, W, H, px(36));
        const RectF body{place.body.x + tv_off.x, place.body.y, place.body.w, place.body.h};
        body.rounded(10 * k).drawShadow(Vec2{0, 8 * k}, 24 * k, 0, t.shadow);
        body.rounded(10 * k).draw(t.gba_shell);
        body.rounded(10 * k).drawFrame(2 * k, 0, ColorF{0, 0.12});
        if (h.gba_glow > 0) { // it has the keys and the controller, not the TV
            body.rounded(10 * k).drawFrame(0, px(3), times_alpha(t.focus, h.gba_glow));
            body.stretched(px(3)).rounded(10 * k + px(3)).drawFrame(0, px(1), times_alpha(t.focus_edge, h.gba_glow));
        }
        scr.stretched(4 * k).rounded(6 * k).draw(ColorF{0, 0.45});
        scr.draw(t.tv_screen);
        if (h.session->placeholder() && powered && open >= 1.0) { // a check's pictures: the neutral pattern, no game
            if (!h.gba_placeholder) {
                const app::placeholder::Size size = app::placeholder::size_for("gba", false, false);
                Image img{(size_t)size.width, (size_t)size.height};
                const std::vector<uint8_t> px = app::placeholder::picture(size);
                std::memcpy(img.data(), px.data(), px.size());
                h.gba_placeholder = Texture{img};
            }
            const ScopedRenderStates2D rs{SamplerState::ClampNearest};
            h.gba_placeholder.resized(scr.w, scr.h).draw(scr.pos);
        }
        if (place.label) {
            // Centred over the screen, left of the restart button: smaller where the room is short.
            const String name = tr(Str::GbaPortName);
            const double room = place.label_room;
            double size = std::max(12.0, 11 * k / g_ui.u);
            while (size > 12.0 && text_width(name, size) > room) size = std::max(12.0, size * 0.94);
            const double tw = std::min(text_width(name, size), room);
            text_fit(name, size, 12.0, Vec2{place.label_x + tv_off.x - tw / 2, place.label_y}, room, t.ink_muted);
        }
        if (gba_restart_offered(h) && h.off_t < 0) {
            const RectF br{place.button.x + tv_off.x, place.button.y, place.button.w, place.button.h};
            const bool still = tv_off.x == 0 && console_off.y == 0 && powered && open >= 1.0;
            const bool clear = m_modal == Modal::None && !m_menu_open && m_cart_menu < 0 && m_cable_menu == 0 && !m_volume_serial &&
                               m_drag_cart < 0 && !m_dex_open;
            draw_gba_restart_button(h, br, still && clear);
        }
        h.gba_screen = scr;
        gba_body = body; // with its label above it
        if (place.label) gba_body = RectF{body.x, std::min(body.y, place.label_y - 14 * k), body.w, body.y + body.h - std::min(body.y, place.label_y - 14 * k)};
    }
    // In the game runtime the game's own window covers the TV's screen once it stands still and is on.
    h.screen = RectF{l.screen.x + tv_off.x, l.screen.y + tv_off.y, l.screen.w, l.screen.h};
    h.screen_open = powered && open >= 1.0;
    h.settled = tv_off.x == 0 && console_off.y == 0 && h.off_t < 0;
    draw_tv_controls(h, l, tv_off.x, gba_body);

    const RectF tv{l.tv.x + tv_off.x, l.tv.y, l.tv.w, l.tv.h};
    const RectF console{l.console.x, l.console.y + console_off.y, l.console.w, l.console.h};
    draw_pak_pills(h, l, console_off.y);
    {
        std::vector<RectF> anchors;
        for (const auto& other : m_hh) anchors.push_back(other.get() == &h ? tv : RectF{0, 0, 0, 0});
        draw_charms(anchors, false);
    }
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

// Its window may be hidden right now: the menu and the dialogs that offer the restart hide it.
bool HostApp::gba_restart_offered(const Handheld& h) { return h.session && h.session->gba_window() != nullptr; }

bool HostApp::gba_restart_button_shown() const { return m_gba_button_frame >= Scene::FrameCount() - 1; }

// A small round button as the stage's others (the speakers, the quick mute): the page's surface,
// the shared hover and pressed looks, the focus ring from the top bar's keys, its tip on hover or focus.
void HostApp::draw_gba_restart_button(Handheld& h, const RectF& r, bool live) {
    const Theme& t = T();
    m_gba_button_serial = h.serial;
    m_gba_button_frame = Scene::FrameCount();
    const uint64 key = tipkey::kGbaRestart | h.serial;
    const bool over = live && r.mouseOver() && !g_ui.mouse_consumed;
    if (live) note_clickable(r);
    const Feel f = feel(key, over, live);
    const RoundRect rr = r.rounded(r.h / 2);
    const bool focused = m_zone == Zone::Tabs && m_tab_focus == app::nav::kTabStopGba && page_has_keys();
    {
        const Transformer2D squeeze{press_squeeze(f, r.center())};
        rr.drawShadow(Vec2{0, r.h * 0.08}, r.h * 0.3, 0, t.shadow);
        rr.draw(t.surface);
        rr.drawFrame(std::max(1.0, r.h / 20), 0, with_alpha(t.ink, 0.28));
        draw_feel(rr, f, false);
        restart_arrow(r.center(), r.h * 0.26, std::max(1.5, r.h * 0.09), t.ink);
    }
    if (focused) focus_ring(rr, t.surface);
    if (over) {
        Cursor::RequestStyle(CursorStyle::Hand);
        g_ui.mouse_consumed = true;
    }
    if (over || focused) tooltip_offer(key, r, tr(Str::GbaRestart), focused && !f.over);
    if (f.fired) press_gba_restart_button("its button");
}

void HostApp::press_gba_restart_button(const char* how) {
    Handheld* h = handheld_by_serial(m_gba_button_serial);
    if (!h || !gba_restart_button_shown() || !gba_restart_offered(*h)) {
        PV_LOG("Game Boy Advance restart button (%s): not on the stage", how);
        return;
    }
    PV_LOG("%s: Game Boy Advance restart button pressed (%s)", h->session->instance_id().c_str(), how);
    ask_gba_restart(*h);
}

void HostApp::draw_tv(const Handheld& h, const app::TvLayout& l, const Vec2& offset, double open) {
    const ArtText art_text; // markings printed on the drawing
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
        if (h.have_frame && !solo_hides_screen(h)) {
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
    const ArtText art_text; // markings printed on the drawing
    if (h.game >= 0 && m_games[h.game].game.gamecube()) return draw_gamecube(h, l, offset, powered);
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
        shape.draw(colour_from_hex(g.game.look.shell, t.cart_n64)); // the cart's own plastic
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
    const app::PortPads ports = stadium_ports();
    for (int port = 0; port < (int)ports.size(); port++) {
        const Vec2 c = at(82 + port * 78.7, 98);
        const bool gba = port == app::dolphin::kGbaPort - 1 && h.game >= 0 && m_games[h.game].game.gamecube() && h.session &&
                         !h.session->paks().empty();
        const bool plugged = port == 0 || ports[port] >= 0 || gba;
        Circle{c, 23 * k}.draw(ColorF{0, 0.45});
        Circle{c, 23 * k}.drawFrame(2.5 * k, 0, plugged ? t.power_led : ColorF{1, 0.22});
        text_center(Format(port + 1), 17 * k / g_ui.u, c, plugged ? ColorF{1} : ColorF{1, 0.45});
    }
}

// A GameCube: a cube seen from the front and a little above, its handle at the back of the top,
// the disc lid on the top (the disc's colour seen through it once the game is in), a memory card
// in slot A and four controller ports along the front. Port 1 has the controller's plug, port 2
// the Game Boy Advance cable's when one is plugged in; their cords hang below. Drawn in the same
// 400 x 150 frame (and the 40 above it) as the Nintendo 64.
void HostApp::draw_gamecube(const Handheld& h, const app::TvLayout& l, const Vec2& offset, bool powered) {
    const ArtText art_text; // markings printed on the drawing
    const Theme& t = T();
    const double k = l.console_scale;
    const RectF body{l.console.x + offset.x, l.console.y + offset.y, l.console.w, l.console.h};
    auto at = [&](double x, double y) { return Vec2{body.x + x * k, body.y + y * k}; };
    auto rect = [&](double x, double y, double w, double hh) { return RectF{body.x + x * k, body.y + y * k, w * k, hh * k}; };
    const bool in = h.game >= 0 && h.play_t >= g_ui.dur(kConsoleIn);
    const bool gba = h.game >= 0 && h.session && !h.session->paks().empty();
    const ColorF top_face = t.console.lerp(ColorF{1, 1, 1}, 0.10), dark = t.console.lerp(ColorF{0, 0, 0}, 0.30);

    // Cords first: they hang from the ports, behind nothing but the page, and run out to the side
    // (the controller's to the left, the Game Boy Advance cable's to the right), never below the
    // page's bottom: on a short page the console stands at the bottom and they leave by its sides.
    const double port_y = 108, port_x0 = 110, port_dx = 60;
    const double cord_y = std::max(port_y + 20, std::min(150.0 + 34, (page_h() - body.y) / k - 8));
    auto cord = [&](int port, const ColorF& c) {
        const Vec2 from = at(port_x0 + port * port_dx, port_y + 10);
        const double side = port == 0 ? -1.0 : 1.0;
        const Vec2 to = at(port == 0 ? 24 : 376, cord_y);
        Bezier3{from, from + Vec2{0, std::max(8.0, cord_y - port_y - 10) * 0.8 * k}, to - Vec2{side * 60 * k, 0}, to}
            .draw(LineStyle::RoundCap, 7 * k, c);
    };
    if (h.game >= 0) cord(0, t.controller.lerp(ColorF{0, 0, 0}, 0.2));
    if (gba) cord(app::dolphin::kGbaPort - 1, t.link_cable);

    // The cube: shadow, the top face going back, the front face.
    RoundRect{rect(60, -4, 280, 154), 22 * k}.drawShadow(Vec2{0, 14 * k}, 32 * k, 0, t.shadow);
    // The handle at the back, above the top face.
    rect(118, -40, 164, 10).rounded(5 * k).draw(dark);
    for (double x : {118.0, 272.0}) rect(x, -38, 10, 12).rounded(3 * k).draw(dark);
    const Polygon top{at(60, -2), at(88, -30), at(312, -30), at(340, -2)};
    top.draw(top_face);
    top.drawFrame(2 * k, ColorF{1, 0.10});
    // The disc lid: a round lid seen from above, the disc's colour through it once the game is in.
    const Ellipse lid{at(200, -16), 88 * k, 11 * k};
    lid.draw(ColorF{0, 0.22});
    lid.drawFrame(1.5 * k, ColorF{1, 0.12});
    if (in) {
        Ellipse{at(200, -16), 54 * k, 6.5 * k}.draw(game_color(m_games[h.game].game.id));
        Ellipse{at(200, -16), 10 * k, 1.6 * k}.draw(ColorF{0, 0.35});
    }
    const Polygon front = rect(60, -2, 280, 152).rounded(6 * k, 6 * k, 26 * k, 26 * k);
    front.draw(t.console);
    front.drawFrame(2 * k, ColorF{1, 0.10});
    // Power and reset buttons, the power lamp.
    rect(84, 14, 46, 16).rounded(8 * k).draw(ColorF{1, 0.16});
    rect(140, 14, 30, 16).rounded(8 * k).draw(ColorF{1, 0.10});
    const Circle led{at(312, 22), 7 * k};
    if (powered) {
        led.drawShadow(Vec2{0, 0}, 9 * k, 0, t.power_led);
        led.draw(t.power_led);
    } else {
        led.draw(hex6(0x8A7F85));
    }
    // Two memory card slots; slot A holds the game's memory card (its file lives in the library).
    for (int slot = 0; slot < 2; slot++) {
        const RectF r = rect(96 + slot * 128, 46, 80, 14);
        r.rounded(4 * k).draw(ColorF{0, 0.32});
        if (slot == 0 && h.game >= 0) rect(108, 40, 56, 12).rounded(2 * k).draw(hex6(0x3B3F4A));
    }
    // Four ports; a ring marks the ones with something plugged in.
    rect(78, 86, 244, 44).rounded(22 * k).draw(ColorF{0, 0.20});
    for (int port = 0; port < 4; port++) {
        const Vec2 c = at(port_x0 + port * port_dx, port_y);
        const bool cable = port == app::dolphin::kGbaPort - 1 && gba;
        const bool plugged = (port == 0 && h.game >= 0) || cable;
        Circle{c, 17 * k}.draw(ColorF{0, 0.45});
        Circle{c, 17 * k}.drawFrame(2.5 * k, 0, plugged ? t.power_led : ColorF{1, 0.22});
        if (plugged) {
            // The plug: the controller's round one, the cable's in its own colour.
            const ColorF pc = cable ? t.link_cable : t.controller;
            RectF{Arg::center = c, 18 * k, 22 * k}.rounded(5 * k).draw(pc);
            RectF{Arg::center = c + Vec2{0, -3 * k}, 10 * k, 4 * k}.draw(ColorF{0, 0.35});
        } else {
            text_center(Format(port + 1), 15 * k / g_ui.u, c, ColorF{1, 0.45});
        }
    }
    // Which port is which: the numbers above the plugged ones.
    for (int port = 0; port < 2; port++) {
        const bool plugged = port == 0 ? h.game >= 0 : gba;
        if (plugged) text_center(Format(port + 1), 13 * k / g_ui.u, at(port_x0 + port * port_dx, 76), ColorF{1, 0.6});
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
    const int shown = app::find_game(m_games, m_confirm_start); // -1: it left the shelf (told at the answer)
    const bool known = shown >= 0;
    const RectF body = card_with_header(card, known ? u8(m_games[shown].game.title) : String(),
                                        known ? format_str(tr(Str::StadiumTitle), {u8(m_games[shown].game.title)}) : String(),
                                        known ? game_color(m_games[shown].game.id) : t.accent);
    Array<String> names;
    for (const auto& h : m_hh)
        if (h->off_t < 0) names << copy_name(u8(app::cart_label(m_games[h->game].game.title).name), h->copy);
    if (names.isEmpty()) { // the last one has just ended by itself
        m_modal = Modal::None;
        m_confirm_start.clear();
        return;
    }
    // Stadium over Game Boys keeps its Game Boy lines; any other alone game names what turns off.
    std::vector<std::string> joined;
    for (const auto& n : names) joined.push_back(n.toUTF8());
    String lead = format_str(tr(Str::AloneLeadNames),
                             {u8(app::join_names(joined, tr(Str::NamesComma).toUTF8(), tr(Str::NamesAnd).toUTF8()))});
    switch (known ? alone_words_for(shown).lead : app::AloneLead::Names) {
    case app::AloneLead::OneGameBoy: lead = tr(Str::StadiumLeadOne); break;
    case app::AloneLead::TwoGameBoys: lead = tr(Str::StadiumLeadTwo); break;
    case app::AloneLead::AllGameBoys: lead = tr(Str::StadiumLeadAll); break;
    case app::AloneLead::Names: break;
    }
    String lose = tr(Str::StadiumLoseAll);
    if (names.size() == 1) lose = tr(Str::StadiumLoseOne).replaced(U"{0}", names[0]);
    else if (names.size() == 2) lose = tr(Str::StadiumLoseTwo).replaced(U"{0}", names[0]).replaced(U"{1}", names[1]);
    text_box(lead, 26, RectF{body.x + px(40), body.y + px(30), body.w - px(80), px(44)}, t.ink);
    text_box(lose, 22, RectF{body.x + px(40), body.y + px(78), body.w - px(80), px(72)}, t.ink_muted);

    using A = app::nav::FooterAnswer;
    const A answer = dialog_footer(card, {tr(Str::Cancel), tr(Str::TurnOffAndContinue), ButtonKind::DangerFilled, 160, 0});
    if (answer == A::Cancel) {
        m_modal = Modal::None;
        m_confirm_start.clear();
    }
    if (answer == A::Confirm) {
        m_modal = Modal::None;
        const int game = held_game_now(std::exchange(m_confirm_start, {}), "Play");
        if (game >= 0) turn_off_and_start(game);
    }
}

} // namespace pv::ui
