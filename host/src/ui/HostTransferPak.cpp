// "Put a cartridge in the Transfer Pak?": the dialog before Pokémon Stadium starts. The
// cartridges leave the shelf for it, take the controller ports in the order they are
// picked, and drop into their Transfer Paks on Start. Works by mouse, keyboard and controller.
#include <algorithm>
#include <cmath>
#include <utility>

#include "../app/Catalogue.hpp"
#include "../app/InputMap.hpp"
#include "../app/Stage.hpp"
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"

namespace pv::ui {

namespace {

// Press keys of the picker's clickables that move (not rectangles).
constexpr uint64 kPakCartKey = 0x9A01ull << 48, kPakPortKey = 0x9A02ull << 48, kPakArrowKey = 0x9A03ull << 48;
constexpr double kFly = 0.18;     // carts leave the shelf and go back
constexpr double kPick = 0.12;    // a picked cart lifts, its port fills
constexpr double kDropIn = 0.22;  // loading: a cart drops into its Pak
constexpr double kDock = 0.40;    // the Pak clicks into the controller
constexpr double kSlideOff = 0.56;
constexpr double kLoaded = 0.80;

constexpr double kCartW = 168, kCartH = 192, kCardW = 920, kCardH = 800, kInset = 40;

RectF lerp(const RectF& a, const RectF& b, double k) {
    return RectF{Math::Lerp(a.x, b.x, k), Math::Lerp(a.y, b.y, k), Math::Lerp(a.w, b.w, k), Math::Lerp(a.h, b.h, k)};
}

// The Pak, seen from the front, with its slot on top.
void draw_pak(const RectF& r) {
    const double k = r.w / 56;
    r.rounded(14 * k).draw(T().console);
    r.rounded(14 * k).drawFrame(3 * k, 0, ColorF{1, 0.18});
    RectF{r.x + 10 * k, r.y + 10 * k, r.w - 20 * k, 12 * k}.rounded(4 * k).draw(hex6(0x2B1F26));
    RectF{r.x + 18 * k, r.y + r.h - 16 * k, r.w - 36 * k, 8 * k}.rounded(4 * k).draw(ColorF{1, 0.25});
}

// A controller with three grips, 260 x 150 at k = 1.
void draw_controller(const Vec2& c, double k, int port) {
    const Theme& t = T();
    auto at = [&](double x, double y) { return Vec2{c.x + x * k, c.y + y * k}; };
    for (double x : {-92.0, 0.0, 92.0}) RectF{Arg::topCenter = at(x, -30), 52 * k, (x == 0 ? 118 : 104) * k}.rounded(26 * k).draw(t.controller);
    RectF{Arg::center = at(0, -18), 260 * k, 84 * k}.rounded(40 * k).draw(t.controller);
    RectF{Arg::center = at(0, -18), 260 * k, 84 * k}.rounded(40 * k).drawFrame(2 * k, 0, ColorF{1, 0.12});
    const ColorF dark = hex6(0x2B1F26);
    RectF{Arg::center = at(-84, -18), 42 * k, 14 * k}.rounded(4 * k).draw(dark);
    RectF{Arg::center = at(-84, -18), 14 * k, 42 * k}.rounded(4 * k).draw(dark);
    Circle{at(0, 22), 17 * k}.draw(dark);
    Circle{at(0, 22), 11 * k}.draw(hex6(0xC9C5BC));
    Circle{at(0, -22), 7 * k}.draw(ball::red);
    Circle{at(52, 2), 10 * k}.draw(ball::blue);
    Circle{at(38, -20), 10 * k}.draw(t.success);
    for (const Vec2& d : {Vec2{0, -14}, Vec2{0, 14}, Vec2{-14, 0}, Vec2{14, 0}}) Circle{at(92 + d.x, -22 + d.y), 7 * k}.draw(ball::yellow);
    text_center(fill(tr(Str::PakPort), Format(port)), 20, at(0, 116), hex6(0xFFFFFF));
}

} // namespace

// ---------------------------------------------------------------------------
// opening, leaving, starting
// ---------------------------------------------------------------------------

void HostApp::open_transfer_pak(int game) {
    close_dex();
    close_handheld_menu();
    m_cable_menu = 0;
    m_cart_menu = -1;
    if (m_tab != Tab::Library) switch_tab(Tab::Library);
    const auto device = m_pak.device;
    m_pak = PakDialog{};
    m_pak.device = device; // the controls shown stay those used last
    m_pak.game = app::hold_game(m_games, game);
    m_pak.rev = m_library->revision();
    // The core takes one cartridge, in controller 1's Transfer Pak.
    // The games its Transfer Pak takes, from the catalogue; an entry without any offers nothing.
    // A GameCube game: one Game Boy Advance, in port 2, with a Gen 3 save; none without the player's BIOS.
    m_pak.gba = m_games[game].game.gamecube();
    m_pak.no_bios = m_pak.gba && !gba_bios_source();
    m_pak.takes = m_pak.gba ? m_games[game].game.gba_port_games : m_games[game].game.transfer_pak_games;
    if (m_pak.no_bios) {
        PV_LOG("Game Boy Advance port: no BIOS (ROMs folder or Settings), so nothing can be put in");
        m_pak.takes.clear();
    } else if (m_pak.takes.empty()) {
        PV_LOG("Transfer Pak: %s takes no Game Boy game in games.json", m_games[game].game.id.c_str());
    }
    m_pak.picker = app::pak::Picker(app::pak::offered(*m_library, m_games, m_pak.takes), app::pak::picker_shape(m_pak.takes).ports);
    m_modal = Modal::TransferPak;
    m_modal_t = 0;
    PV_LOG("%s: %zu save(s) offered", m_pak.gba ? "Game Boy Advance port" : "Transfer Pak", m_pak.picker.carts().size());
    g_ui.play(Sfx::Prompt);
}

bool HostApp::pak_holds(int game) const {
    if (m_modal != Modal::TransferPak) return false;
    if (game < 0 || game >= (int)m_games.size()) return false;
    for (const auto& c : m_pak.picker.carts())
        if (c.game_id == m_games[game].game.id && c.in_cartridge) return true;
    return false;
}

int HostApp::pak_port(int game) const {
    const Handheld* h = stadium();
    if (!h || !h->session || h->off_t >= 0 || game < 0 || game >= (int)m_games.size()) return 0;
    // Only a game the running Stadium's Transfer Pak takes can be in one of its ports.
    if (!app::pak::takes_game(m_games[h->game].game.transfer_pak_games, m_games[game].game.id)) return 0;
    const std::string save = m_library->cartridge_save(m_games[game].game.id);
    for (const app::PakCart& p : h->session->paks())
        if (p.save_id == save) return p.port;
    return 0;
}

// The saves may change while the dialog is open: shows them as they are now.
bool HostApp::refresh_pak() {
    m_pak.rev = m_library->revision();
    const app::pak::Picker before = m_pak.picker;
    const std::vector<std::string> out = m_pak.picker.refresh(app::pak::offered(*m_library, m_games, m_pak.takes));
    if (out.empty()) return true;
    for (const std::string& id : out) PV_LOG("Transfer Pak: save '%s' can no longer be used", id.c_str());
    // The player's name can't be read from a damaged or deleted save; its cartridge's can.
    const app::pak::Cart* now = m_pak.picker.cart(out[0]);
    const app::pak::Cart* was = before.cart(out[0]);
    const bool readable = now && now->state == app::pak::CartState::InUse;
    String name = save_names({out[0]});
    if (!readable && was) // by its game's id: the games may have changed since the picker listed it
        for (const app::CatalogGame& g : m_catalog)
            if (g.id == was->game_id) name = u8(app::cart_label(g.title).name);
    show_toast(fill(tr(Str::PakTakenOut), name));
    g_ui.play(Sfx::Error);
    return false;
}

void HostApp::toggle_pak_cart(int cart) {
    const app::pak::Pick r = m_pak.picker.toggle(cart);
    switch (r) {
    case app::pak::Pick::Picked:
    case app::pak::Pick::Unpicked: g_ui.play(Sfx::Tick); return;
    case app::pak::Pick::Full: show_toast(tr(Str::PakFullOne)); break;
    case app::pak::Pick::Unusable: {
        if (cart < 0 || cart >= (int)m_pak.picker.carts().size()) return;
        const auto state = m_pak.picker.carts()[(size_t)cart].state;
        show_toast(tr(state == app::pak::CartState::NoData    ? Str::PakNoData
                      : state == app::pak::CartState::Damaged ? Str::PakDamaged
                                                              : Str::PakInUse));
        break;
    }
    }
    g_ui.play(Sfx::Error);
}

// with_carts: load the picked ones and start. start without them: "No thanks". Neither: back to the shelf.
void HostApp::leave_transfer_pak(bool with_carts, bool start) {
    if (with_carts) {
        if (!m_pak.picker.any_picked()) return;
        // Last look at the files themselves: one may have changed without the library.
        if (!refresh_pak()) return;
    }
    m_pak.start = start;
    m_pak.phase = with_carts ? PakPhase::Loading : PakPhase::Leaving;
    m_pak.t = 0;
    m_pak.clicks = 0;
    g_ui.play(Sfx::Tick);
}

void HostApp::finish_transfer_pak() {
    const bool with_carts = m_pak.phase == PakPhase::Loading;
    m_modal = Modal::None;
    const app::HeldGame held = std::exchange(m_pak.game, {});
    m_keys_used_frame = Scene::FrameCount(); // the shelf must not act on the same press
    if (!with_carts && !m_pak.start) {
        if (const int game = app::find_game(m_games, held); game >= 0) m_selected = game;
        return;
    }
    // Looked up now: the ROMs folder may have been read again while the picker was open.
    const int game = held_game_now(held, m_pak.gba ? "Game Boy Advance port" : "Transfer Pak");
    if (game < 0) return;
    m_selected = game;
    std::vector<app::PakCart> carts = with_carts ? m_pak.picker.session_carts(m_games) : std::vector<app::PakCart>{};
    if (with_carts && carts.empty()) { // its cartridge left the shelf while loading (the picker said so)
        PV_LOG("%s: the cartridge picked is no longer on the shelf, nothing starts", m_pak.gba ? "Game Boy Advance port" : "Transfer Pak");
        return;
    }
    if (m_pak.gba) return start_gamecube_from_picker(game, std::move(carts));
    start_session(game, std::move(carts));
}

// What a controller that may move the host UI pressed this frame, by its printed buttons, as Game
// Boy buttons: A (confirm), B (back), Start (Menu) and the directions.
uint32 HostApp::dialog_input() {
    const uint32 out = app::nav::dialog_gb_buttons(g_ui.pad_nav);
    if (out) m_pak.device = g_ui.pad_last_kind;
    return out;
}

// ---------------------------------------------------------------------------
// drawing
// ---------------------------------------------------------------------------

void HostApp::draw_pak_cart(const app::pak::Cart& c, const RectF& r) {
    const ScopedColorMul2D dim{ColorF{1, c.state == app::pak::CartState::Ready ? 1.0 : 0.42}};
    if (c.game >= 0 && c.game < (int)m_games.size()) draw_cartridge(r, cart_art(m_games[c.game].game), true);
}

void HostApp::draw_transfer_pak() {
    using app::pak::CartState;
    using app::pak::Picker;
    const Theme& t = T();
    const double W = page_w(), H = page_h(), dt = g_ui.dt;
    m_pak.t += dt;
    const bool choosing = m_pak.phase == PakPhase::Choose;

    // Input. The press that opened the dialog does nothing here.
    const uint32 pad = dialog_input();
    auto pressed = [&](app::GbButton b) { return (pad & app::gb_button_bit(b)) != 0; };
    const bool fresh = m_modal_t > 0;
    const bool key = fresh && (KeyLeft.down() || KeyRight.down() || KeyUp.down() || KeyDown.down() || key_enter());
    if (key || (fresh && (mouse_down() || !Cursor::Delta().isZero()))) m_pak.device.reset();
    if (choosing && fresh && m_library->revision() != m_pak.rev) refresh_pak();
    if (choosing && fresh) {
        const int dx = (KeyRight.down() || pressed(app::GbButton::Right)) - (KeyLeft.down() || pressed(app::GbButton::Left));
        const int dy = (KeyDown.down() || pressed(app::GbButton::Down)) - (KeyUp.down() || pressed(app::GbButton::Up));
        if ((dx || dy) && m_pak.picker.move(dx, dy)) g_ui.play(Sfx::Tick);
    }
    bool choose = choosing && fresh && (key_enter() || pressed(app::GbButton::A));
    bool start = choosing && fresh && pressed(app::GbButton::Start);
    bool back = choosing && fresh && pressed(app::GbButton::B);

    const double appear = g_ui.animations ? ease_out(m_modal_t / 0.16) : 1.0;
    const double gone = choosing ? 0.0 : g_ui.animations ? clamp01(m_pak.t / kFly) : 1.0;
    const double shown = appear * (1.0 - gone);
    RectF{0, 0, W, H}.draw(ColorF{t.scrim.r, t.scrim.g, t.scrim.b, t.scrim.a * (m_pak.phase == PakPhase::Loading ? 1.0 : shown)});

    const RectF card{std::round(W / 2 - px(kCardW / 2)), std::round(H / 2 - px(kCardH / 2)), px(kCardW), px(kCardH)};
    const double x0 = card.x + px(kInset), inner = card.w - px(2 * kInset);
    const double carts_y = card.y + px(128 + 130);
    const int n = (int)m_pak.picker.carts().size();

    // Where the carts stand: the shared scroller (dragged, flicked, wheeled); the focused cart
    // is brought into view when the focus moves.
    const double pitch = n <= 3 ? 256 : n == 4 ? 224 : 200;
    // A Game Boy Advance cartridge is wide and low: as wide as its place allows, in the middle of its height.
    const double cart_w = m_pak.gba ? 184 : kCartW;
    const double row_w = n > 0 ? (n - 1) * pitch + cart_w : 0, view_w = kCardW - 2 * kInset;
    const double most = std::max(0.0, row_w - view_w);
    const RectF view{x0 - px(8), card.y + px(128 + 62), inner + px(16), px(300)};
    m_pak.sc.update(view, most, Axis::X, pitch, choosing && fresh);
    if (const int f = m_pak.picker.focused_cart(); n > 0 && f != m_pak.seen) {
        if (f >= 0) // at once when the picker opens
            m_pak.sc.s.bring_into_view(f * pitch, f * pitch + cart_w, view_w, f > 0 && f + 1 < n ? pitch - cart_w + 24 : 0,
                                       g_ui.animations && m_pak.seen >= 0);
        m_pak.seen = f;
    }
    const double first = (most > 0 ? 0.0 : (view_w - row_w) / 2) - m_pak.sc.offset();
    // More carts to the side: an arrow that is also a button, over the carts.
    auto arrow = [&](int side) -> Optional<Circle> {
        if (!choosing || most <= 0 || (side < 0 ? m_pak.sc.offset() < 1 : m_pak.sc.offset() > most - 1)) return none;
        return Circle{side < 0 ? card.x + px(22) : card.x + card.w - px(22), carts_y + px(kCartH / 2), px(24)};
    };
    const bool over_arrow = (arrow(-1) && arrow(-1)->mouseOver()) || (arrow(1) && arrow(1)->mouseOver());
    std::vector<RectF> at(n);
    for (int i = 0; i < n; i++) {
        double& lift = m_pak.lift[m_pak.picker.carts()[i].save_id];
        const double want = m_pak.picker.port_of(m_pak.picker.carts()[i].save_id) >= 0 ? 1.0 : 0.0;
        lift = app::fade_toward(lift, want, dt, g_ui.animations ? kPick : 0.0);
        double cart_h = kCartH;
        if (const int g = m_pak.picker.carts()[i].game; m_pak.gba && g >= 0 && g < (int)m_games.size()) {
            const CartArt art = cart_art(m_games[g].game);
            cart_h = cart_w * cart_ref_h(art, true) / cart_ref_w(art, true);
        }
        at[i] = RectF{x0 + px(first + i * pitch), carts_y + px((kCartH - cart_h) / 2) - px(20) * ease_out(lift), px(cart_w), px(cart_h)};
    }
    // The shelf place of a cart: of its game for the saves that are in no cartridge.
    auto home = [&](const app::pak::Cart& c) {
        return c.game >= 0 && c.game < (int)m_shelf_carts.size() && m_shelf_carts[c.game].w > 0 ? m_shelf_carts[c.game] : at[0].movedBy(0, H);
    };

    const Rect old = Graphics2D::GetScissorRect();
    if (shown > 0) {
        const ScopedColorMul2D fade{ColorF{1, shown}};
        RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
        const int pak_game = app::find_game(m_games, m_pak.game); // -1: it left the shelf (told at the answer)
        const String kicker =
            pak_game >= 0 ? fill(tr(m_pak.gba ? Str::GbaPortKicker : Str::PakKicker), u8(m_games[pak_game].game.title)) : String();
        const RectF body = card_with_header(card, kicker, tr(m_pak.gba ? Str::GbaPortTitle : Str::PakTitle),
                                            pak_game >= 0 ? game_color(m_games[pak_game].game.id) : t.accent);
        const Str nothing = m_pak.no_bios ? Str::GbaPortNoBios
                            : m_pak.gba   ? Str::GbaPortNothing
                            : app::pak::picker_shape(m_pak.takes).nothing == app::pak::NothingText::AnyGameBoy ? Str::PakNothingAny
                                                                                                                : Str::PakNothing;
        const String lead = tr(!m_pak.picker.any_ready() ? nothing : m_pak.gba ? Str::GbaPortLead : Str::PakLeadOne);
        if (text_width(lead, 26) <= inner) text(lead, 26, Vec2{x0, body.y + px(22)}, t.ink);
        else text_box(lead, 20, RectF{x0, body.y + px(14), inner, px(60)}, t.ink); // the longer reasons, on two lines

        // Captions, rings and port tags of the carts.
        {
            const ScopedRenderStates2D rs{RasterizerState::SolidCullNoneScissor};
            Graphics2D::SetScissorRect(view.asRect());
            for (int i = 0; i < n; i++) {
                const app::pak::Cart& c = m_pak.picker.carts()[i];
                const app::SaveSummary& s = summary(c.save_id);
                const bool ready = c.state == CartState::Ready;
                const String caption = ready                           ? save_line(s, false)
                                       : c.state == CartState::NoData  ? tr(Str::PakNoData)
                                       : c.state == CartState::Damaged ? tr(Str::PakDamaged)
                                                                       : tr(Str::PakInUse);
                const double size = std::min(18.0, 18.0 * px(180) / std::max(1.0, text_width(caption, 18)));
                text_center(caption, std::max(13.0, size), Vec2{at[i].center().x, carts_y + px(kCartH + 22)}, ready ? t.ink : t.ink_muted);
                const bool over = choosing && !over_arrow && view.mouseOver() && at[i].mouseOver();
                if (over) {
                    Cursor::RequestStyle(CursorStyle::Hand);
                    // One that is cut off would slide away under the mouse.
                    const bool whole = at[i].x >= view.x && at[i].x + at[i].w <= view.x + view.w;
                    if (whole && !Cursor::Delta().isZero() && !m_pak.sc.s.held() && !m_pak.sc.s.moving() && m_pak.picker.focused_cart() != i) m_pak.picker.focus_cart(i);
                    if (fresh && feel(kPakCartKey + (uint64)i, true).fired) {
                        m_pak.picker.focus_cart(i);
                        toggle_pak_cart(i);
                    }
                }
            }
            Graphics2D::SetScissorRect(old);
        }

        // The focused cart in full.
        if (const int f = m_pak.picker.focused_cart(); f >= 0) {
            const app::pak::Cart& c = m_pak.picker.carts()[f];
            const String where = c.in_cartridge && c.game >= 0 && c.game < (int)m_games.size()
                                     ? fill(tr(Str::PakInCartridge), u8(app::cart_label(m_games[c.game].game.title).name))
                                     : tr(Str::PakFromSaves);
            const String what = c.state == CartState::NoData ? tr(Str::PakNoData) : c.state == CartState::Damaged ? tr(Str::PakDamaged) : save_line(summary(c.save_id), true);
            const String line = what + U" · " + where;
            const double w = std::min(text_width(line, 22), inner);
            text_fit(line, 22, 16, Vec2{card.center().x - w / 2, card.y + px(128 + 381)}, inner, t.ink);
        }

        // The ports that can hold a cartridge, side by side across the row.
        const int ports = m_pak.picker.port_count();
        text(tr(m_pak.gba ? Str::GbaPortName : Str::PakPortsOne), 20, Vec2{x0, card.y + px(128 + 408)}, t.ink_muted);
        const int first_port = m_pak.gba ? 2 : 1; // a GameCube game's Game Boy Advance is in port 2
        const double sw = (inner - px((ports - 1) * 16)) / ports;
        for (int port = 0; port < ports; port++) {
            const RectF r{x0 + port * (sw + px(16)), card.y + px(128 + 444), sw, px(92)};
            const std::string& id = m_pak.picker.in_port(port);
            const app::pak::Cart* c = m_pak.picker.cart(id);
            m_pak.fill[port] = app::fade_toward(m_pak.fill[port], c ? 1.0 : 0.0, dt, g_ui.animations ? kPick : 0.0);
            const RoundRect rr = r.rounded(px(18));
            const String label = fill(tr(Str::PakPort), Format(port + first_port));
            if (!c) {
                rr.drawFrame(px(2), 0, with_alpha(t.ink_muted, 0.28));
                text(label, 17, Vec2{r.x + px(20), r.y + px(19)}, t.ink_muted);
                text(tr(Str::PakEmptyPort), 20, Vec2{r.x + px(20), r.y + px(44)}, t.ink_muted);
                continue;
            }
            rr.draw(t.surface_alt);
            focus_ring(rr);
            const double pop = 0.6 + 0.4 * ease_out(m_pak.fill[port]);
            const RectF mini{Arg::center = Vec2{r.x + px(18 + 20), r.center().y}, px(40) * pop, px(m_pak.gba ? 28 : 46) * pop};
            mini.rounded(px(6) * pop).draw(m_pak.gba && c->game >= 0 && c->game < (int)m_games.size() ? cart_art(m_games[c->game].game).shell : t.cart_gb);
            mini.rounded(px(6) * pop).drawFrame(px(1), 0, hex(0x3A2A3124));
            mini.stretched(-px(5) * pop, -px(5) * pop, -px(6) * pop, -px(5) * pop).movedBy(0, px(3) * pop).rounded(px(3)).draw(game_color(c->game_id));
            const double tx = r.x + px(18 + 40 + 14);
            text(label, 17, Vec2{tx, r.y + px(19)}, t.ink_muted);
            text_fit(save_name(summary(id)), 20, 14, Vec2{tx, r.y + px(57)}, r.x + r.w - px(12) - tx, t.ink);
            if (choosing && r.mouseOver()) {
                Cursor::RequestStyle(CursorStyle::Hand);
                if (fresh && feel(kPakPortKey + (uint64)port, true).fired) {
                    m_pak.picker.empty_port(port);
                    g_ui.play(Sfx::Tick);
                }
            }
        }

        // Button guide and buttons.
        const double by = card.y + card.h - px(24 + 68);
        draw_pak_guide(Vec2{x0, by + px(34)}, &choose, &start, &back);
        const String no = tr(Str::PakNoThanks), go = tr(Str::PakStart);
        const double gw = std::max(pill_width(go, 24, 40), px(150)), nw = pill_width(no, 24, 36);
        const RectF gr{card.x + card.w - px(kInset) - gw, by, gw, px(68)};
        const RectF nr{gr.x - px(16) - nw, by, nw, px(68)};
        const bool on_buttons = m_pak.picker.row() == Picker::Row::Buttons;
        if (pill_button(nr, no, ButtonKind::Secondary, on_buttons && m_pak.picker.focused_button() == Picker::kNoThanks) && choosing && fresh) {
            m_pak.picker.focus_button(Picker::kNoThanks);
            choose = true;
        }
        if (pill_button(gr, go, ButtonKind::Primary, on_buttons && m_pak.picker.focused_button() == Picker::kStart, m_pak.picker.any_picked()) && choosing && fresh) start = true;
    }

    // The carts themselves, over the dialog: they fly in from the shelf and back to it.
    const double in = choosing ? (g_ui.animations ? ease_out(m_modal_t / kFly) : 1.0) : 1.0;
    if (m_pak.phase != PakPhase::Loading || !g_ui.animations) {
        const bool moving = in < 1.0 || !choosing;
        const ScopedRenderStates2D rs{moving ? RasterizerState::Default2D : RasterizerState::SolidCullNoneScissor};
        if (!moving) Graphics2D::SetScissorRect(view.asRect());
        for (int i = 0; i < n; i++) {
            const app::pak::Cart& c = m_pak.picker.carts()[i];
            const bool in_view = at[i].x + at[i].w > view.x && at[i].x < view.x + view.w;
            if (moving && !in_view) continue;
            const double k = choosing ? in : 1.0 - ease_out(gone);
            const RectF r = lerp(home(c), at[i], k);
            const ScopedColorMul2D fade{ColorF{1, c.in_cartridge ? 1.0 : k}};
            draw_pak_cart(c, r);
            if (moving) continue;
            if (m_pak.picker.row() == Picker::Row::Carts && m_pak.picker.focused_cart() == i) focus_ring(RoundRect{r, px(11)});
            else if (m_pak.picker.port_of(c.save_id) >= 0) RoundRect{r, px(11)}.drawFrame(0, px(3), with_alpha(t.focus, 0.55));
            if (const int port = m_pak.picker.port_of(c.save_id); port >= 0) {
                const String tag = fill(tr(Str::PakPort), Format(port + (m_pak.gba ? 2 : 1)));
                const double pop = ease_out(m_pak.lift[c.save_id]);
                const RectF tr2{Arg::center = Vec2{r.center().x, r.y - px(24)}, pill_width(tag, 17, 14) * pop, px(31) * pop};
                tr2.rounded(tr2.h / 2).draw(t.band);
                text_center(tag, 17 * pop, tr2.center(), t.band_ink);
            }
        }
        if (!moving) Graphics2D::SetScissorRect(old);
    }
    if (in >= 1.0) {
        for (int side : {-1, 1}) {
            if (!arrow(side)) continue;
            const Circle c = *arrow(side);
            c.draw(t.surface).drawFrame(px(2), 0, with_alpha(t.ink, 0.2));
            Triangle{c.center.movedBy(side * px(2), 0), px(20), side * 90_deg}.draw(t.ink);
            if (!c.mouseOver()) continue;
            Cursor::RequestStyle(CursorStyle::Hand);
            if (fresh && feel(kPakArrowKey + (uint64)(side + 1), true).fired && m_pak.picker.move(side, 0)) g_ui.play(Sfx::Tick);
        }
    }

    if (m_pak.phase == PakPhase::Loading && g_ui.animations && !m_pak.gba) {
        std::vector<RectF> from;
        for (int port = 0; port < app::pak::kPorts; port++)
            for (int i = 0; i < n; i++)
                if (m_pak.picker.carts()[i].save_id == m_pak.picker.in_port(port)) from.push_back(at[i]);
        draw_pak_loading(from, m_pak.t);
    }

    if (choosing) {
        if (choose && m_pak.picker.row() == Picker::Row::Carts) toggle_pak_cart(m_pak.picker.focused_cart());
        else if (choose && m_pak.picker.focused_button() == Picker::kStart) start = true;
        else if (choose) return leave_transfer_pak(false, true); // No thanks
        if (start && m_pak.picker.any_picked()) leave_transfer_pak(true, true);
        else if (start) g_ui.play(Sfx::Error);
        else if (back) leave_transfer_pak(false, false);
        return;
    }
    const bool skip = m_pak.t > dt && (pad != 0 || mouse_down() || key_enter() || key_space() || KeyEscape.down());
    const double length = m_pak.phase == PakPhase::Loading && !m_pak.gba ? kLoaded : kFly;
    if (!g_ui.animations || skip || m_pak.t >= length) finish_transfer_pak();
}

// Every picked cart drops into a Pak, the Pak clicks into its controller, and they slide off.
void HostApp::draw_pak_loading(const std::vector<RectF>& from, double t) {
    const double W = page_w(), H = page_h();
    std::vector<int> ports;
    for (int port = 0; port < app::pak::kPorts; port++)
        if (!m_pak.picker.in_port(port).empty()) ports.push_back(port);
    const double appear = clamp01(t / 0.12);
    const double drop = ease_out(t / kDropIn), dock = ease_out((t - kDropIn) / (kDock - kDropIn));
    const double off = clamp01((t - kSlideOff) / (kLoaded - kSlideOff));
    const int due = t >= kDock ? 2 : t >= kDropIn ? 1 : 0;
    if (m_pak.clicks < due) {
        m_pak.clicks = due;
        g_ui.play(Sfx::Seat);
    }
    const double gap = px(340);
    for (size_t i = 0; i < ports.size() && i < from.size(); i++) {
        const app::pak::Cart& c = *m_pak.picker.cart(m_pak.picker.in_port(ports[i]));
        const double cx = W / 2 + ((double)i - (ports.size() - 1) / 2.0) * gap - off * off * (W / 2 + gap * 2.2);
        const double pak_y = H / 2 - px(70) + px(54) * dock;
        const RectF pak{Arg::center = Vec2{cx, pak_y}, px(176), px(120)};
        const RectF seated{Arg::bottomCenter = Vec2{cx, pak.y + px(60)}, px(kCartW * 0.88), px(kCartH * 0.88)};
        draw_pak_cart(c, lerp(from[i], seated, drop));
        const ScopedColorMul2D fade{ColorF{1, appear}};
        draw_pak(pak);
        draw_controller(Vec2{cx, H / 2 + px(96)}, px(1), ports[i] + 1);
    }
}

// What the buttons do, named after the device the player used last. Each entry can be clicked.
void HostApp::draw_pak_guide(const Vec2& lc, bool* choose, bool* start, bool* back) {
    const Theme& t = T();
    struct Entry {
        String key;
        Str what;
        bool* hit;
    };
    Array<Entry> entries;
    if (m_pak.device) {
        auto name = [&](app::GbButton b) {
            const app::nav::Button n = b == app::GbButton::A ? app::nav::Button::Confirm
                                     : b == app::GbButton::B ? app::nav::Button::Back : app::nav::Button::Menu;
            return pad_label(*m_pak.device, *m_pak.device == app::ControllerKind::XInput ? app::nav::xinput_code(n)
                                                                                         : app::nav::generic_code(m_cfg.bindings, n));
        };
        entries << Entry{name(app::GbButton::A), Str::GuideChoose, choose} << Entry{name(app::GbButton::Start), Str::GuideStart, start}
                << Entry{name(app::GbButton::B), Str::GuideBack, back};
    } else {
        entries << Entry{tr(Str::KeyEnter), Str::GuideChoose, choose} << Entry{tr(Str::KeyEsc), Str::GuideBack, back};
    }
    double x = lc.x;
    for (const Entry& e : entries) {
        const double kw = std::max(px(32), pill_width(e.key, 16, 10)), tw = text_width(tr(e.what), 18);
        const RectF key{x, lc.y - px(16), kw, px(32)};
        const RectF all{x - px(6), lc.y - px(24), kw + px(8) + tw + px(12), px(48)};
        const bool over = m_pak.phase == PakPhase::Choose && all.mouseOver();
        if (over) {
            all.rounded(px(24)).draw(with_alpha(t.ink, 0.06));
            Cursor::RequestStyle(CursorStyle::Hand);
            if (m_modal_t > 0 && feel(all).fired) *e.hit = true;
        }
        key.rounded(px(16)).draw(t.band);
        text_center(e.key, 16, key.center(), t.band_ink);
        text_left_center(tr(e.what), 18, Vec2{x + kw + px(8), lc.y}, t.ink_muted);
        x += kw + px(8) + tw + px(20);
    }
}

// On the stage: what is in the Paks, beside the console.
void HostApp::draw_pak_pills(const Handheld& h, const app::TvLayout& l, double offset_y) {
    if (!h.session || h.session->paks().empty()) return;
    const Theme& t = T();
    const double row = std::min(px(46), l.console.h / 2), size = 17 * row / px(46);
    const int count = (int)h.session->paks().size();
    const double mid = l.console.y + offset_y + l.console.h / 2;
    double x = l.console.x + l.console.w + px(28);
    for (int col = 0; col * 2 < count; col++) {
        double widest = 0;
        const int in_col = std::min(2, count - col * 2);
        for (int i = 0; i < in_col; i++) {
            const app::PakCart& p = h.session->paks()[(size_t)(col * 2 + i)];
            const bool gba = h.game >= 0 && m_games[h.game].game.gamecube();
            const String label = tr(gba ? Str::GbaPortPill : Str::PakPill).replaced(U"{0}", Format(p.port)).replaced(U"{1}", save_name(summary(p.save_id)));
            const double w = row * 0.86 + text_width(label, size) + row * 0.4;
            const RectF r{x, mid + (i - in_col / 2.0) * row + row * 0.06, w, row * 0.88};
            r.rounded(r.h / 2).draw(t.surface);
            r.rounded(r.h / 2).drawFrame(px(1), 0, with_alpha(t.ink, 0.15));
            ball_icon(Vec2{r.x + row * 0.46, r.center().y}, row * 0.24, game_color(p.game_id));
            text_left_center(label, size, Vec2{r.x + row * 0.82, r.center().y}, t.ink);
            widest = std::max(widest, w);
        }
        x += widest + px(12);
    }
}

} // namespace pv::ui
