// The key caps on the running games' controls: on a handheld's D-pad and buttons, on a controller
// drawn beside the TV (Nintendo 64, GameCube), and the keys of a GameCube's Game Boy Advance beside
// its screen. Caps look like the hint bar's; they show the keys, or the controller's buttons after a
// controller was used. They are only drawn: they never take a click and never cover a game picture.
// A handheld too small for legible caps shows them in a card beside it while the pointer is over it.
#include <algorithm>
#include <cmath>

#include "../app/ControlLabels.hpp"
#include "../app/Stage.hpp"
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"

namespace pv::ui {

namespace {

using app::Control;
using app::ControlCap;
using app::PadPart;

String u8(const std::string& s) { return Unicode::FromUTF8(s); }

app::CapBox box(const RectF& r) { return {r.x, r.y, r.w, r.h}; }
app::StageRect stage_rect(const RectF& r) { return {r.x, r.y, r.w, r.h}; }
RectF rect_of(const app::StageRect& r) { return {r.x, r.y, r.w, r.h}; }

// What a cap reads (app::cap_label_text) with the string table's words and Settings' key names.
String cap_label(const ControlCap& c, bool pad) {
    auto word = [](Str id) { return tr(id).toUTF8(); };
    static app::CapWords w;
    w.backspace = word(Str::CapBackspace);
    w.enter = word(Str::CapEnter);
    w.space = word(Str::CapSpace);
    w.num = word(Str::CapNum);
    w.dpad = tr(Str::PadDpad).replaced(U" {}", U"").toUTF8();
    w.left_stick = word(Str::PadLStick);
    w.right_stick = word(Str::PadRStick);
    w.menu = word(Str::PadMenu);
    w.view = word(Str::PadView);
    w.left_trigger = word(Str::PadLt);
    w.right_trigger = word(Str::PadRt);
    return u8(app::cap_label_text(c, pad, w, [](int vk) { return key_label(vk).toUTF8(); }));
}

// The legend's name of a control.
String control_label(Control c) {
    switch (c) {
    case Control::A: return tr(Str::BtnA);
    case Control::B: return tr(Str::BtnB);
    case Control::Start: return tr(Str::BtnStart);
    case Control::Select: return tr(Str::BtnSelect);
    case Control::C: return tr(Str::BtnC);
    case Control::Shake: return tr(Str::BtnShake);
    case Control::Power: return tr(Str::BtnPower);
    case Control::Up:
    case Control::Down:
    case Control::Left:
    case Control::Right:
    case Control::Dpad: return U"✚";
    default: return u8(app::control_name(c));
    }
}

const ControlCap* find(const std::vector<ControlCap>& caps, Control c) {
    for (const auto& cap : caps)
        if (cap.control == c) return &cap;
    return nullptr;
}

// A handheld's four D-pad caps as one (the legend's row, and a controller's D-pad).
ControlCap dpad_of(const std::vector<ControlCap>& caps) {
    ControlCap d{Control::Dpad, {}, PadPart::Dpad};
    for (Control c : {Control::Up, Control::Left, Control::Down, Control::Right})
        if (const ControlCap* k = find(caps, c)) d.keys.push_back(k->keys.empty() ? 0 : k->keys[0]);
    return d;
}

// Caps `ch` px high: the hint bar's key caps (a surface-alt pill, a thin frame), text half as high.
double cap_font(double ch) { return ch * 0.5 / g_ui.u; }

RectF cap_rect(const String& text, const Vec2& center, double ch) {
    const double w = std::max(ch, text_width(text, cap_font(ch)) + ch * 0.6);
    return RectF{Arg::center = center, std::round(w), std::round(ch)};
}

void draw_cap(const RectF& r, const String& text, double ch, const ColorF& edge) {
    const Theme& t = T();
    const RoundRect rr = r.rounded(r.h / 2);
    rr.drawShadow(Vec2{0, ch * 0.06}, ch * 0.2, 0, with_alpha(t.shadow, 0.5));
    rr.draw(t.surface_alt);
    rr.drawFrame(std::max(1.0, ch * 0.07), 0, edge);
    text_center(text, cap_font(ch), r.center(), t.ink);
}

struct Placed {
    RectF r;
    String text;
    ColorF edge;
};

// A card of rows (a control's name, its cap) in `cols` columns.
struct Legend {
    std::vector<std::pair<String, String>> rows;
    int cols = 1;
    double ch = 20, pad = 10, gap = 6, name_w = 0, cap_w = 0;
    Vec2 size() const {
        const int per = (int)((rows.size() + cols - 1) / cols);
        return {pad * 2 + cols * (name_w + gap + cap_w) + (cols - 1) * pad * 1.5, pad * 2 + per * ch + (per - 1) * gap};
    }
};

Legend make_legend(std::vector<std::pair<String, String>> rows, int cols, double ch) {
    Legend l;
    l.rows = std::move(rows);
    l.cols = std::max(1, cols);
    l.ch = ch;
    l.pad = std::round(ch * 0.5);
    l.gap = std::round(ch * 0.3);
    for (const auto& [name, cap] : l.rows) {
        l.name_w = std::max(l.name_w, text_width(name, cap_font(ch) * 1.1));
        l.cap_w = std::max(l.cap_w, std::max(ch, text_width(cap, cap_font(ch)) + ch * 0.6));
    }
    l.name_w = std::round(l.name_w);
    l.cap_w = std::round(l.cap_w);
    return l;
}

void draw_legend(const Legend& l, const RectF& at) {
    const Theme& t = T();
    const RoundRect card = at.rounded(l.ch * 0.6);
    card.drawShadow(Vec2{0, l.ch * 0.3}, l.ch, 0, t.shadow);
    card.draw(t.surface);
    card.drawFrame(1, 0, with_alpha(t.ink_muted, 0.25));
    const double y0 = at.y + l.pad;
    const int per = (int)((l.rows.size() + l.cols - 1) / l.cols);
    for (size_t i = 0; i < l.rows.size(); i++) {
        const int col = (int)i / per, row = (int)i % per;
        const double x = at.x + l.pad + col * (l.name_w + l.gap + l.cap_w + l.pad * 1.5);
        const double y = y0 + row * (l.ch + l.gap);
        text_left_center(l.rows[i].first, cap_font(l.ch) * 1.1, Vec2{x, y + l.ch / 2}, t.ink);
        const RectF cap{x + l.name_w + l.gap, y, l.cap_w, l.ch};
        draw_cap(cap, l.rows[i].second, l.ch, with_alpha(t.ink_muted, 0.35));
    }
}

std::string describe(const std::vector<ControlCap>& caps, bool pad) {
    std::string s;
    for (const auto& c : caps) s += (s.empty() ? "" : " ") + std::string(app::control_name(c.control)) + "=" + app::cap_text(c, pad);
    return s;
}

std::string rect_text(const RectF& r) {
    char b[64];
    snprintf(b, sizeof b, "%.0f,%.0f,%.0fx%.0f", r.x, r.y, r.w, r.h);
    return b;
}

// Overlapping (edges touching do not count, as in app::caps_fit).
bool meets(const RectF& a, const RectF& b) {
    return b.w > 0 && b.h > 0 && a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

bool meets_any(const RectF& r, const std::vector<RectF>& others) {
    return std::any_of(others.begin(), others.end(), [&](const RectF& o) { return meets(r, o); });
}

// The band at the page's bottom the hint bar takes (its 34 px caps 24 px up, and a gap): no card
// or controller drawing goes there.
double hint_band() { return px(24 + 34 + 12); }

} // namespace

bool HostApp::controls_shown() const { return m_cfg.show_controls; }

std::vector<app::ControlCap> HostApp::controls_of(const Handheld& h, app::ControlSet set) const {
    return app::control_caps(set, h.session ? h.session->keys() : std::array<int, 8>{});
}

// A handheld's caps, on its D-pad and buttons in the shell's own units (see draw_handheld and
// draw_gba_handheld), or, when they do not fit legibly there, in a card beside it while the pointer
// is over it. `screens`: every game picture on the stage, which nothing here may cover.
void HostApp::draw_handheld_caps(const Handheld& h, const RectF& shell, bool hovered, const std::vector<RectF>& screens,
                                 const std::vector<RectF>& shells) {
    const ArtText art_text; // markings printed on the drawing
    if (!controls_shown() || !h.session || !h.settled || !h.screen_open || h.off_t >= 0 || h.restarting) return;
    const Theme& t = T();
    const bool gba = shape_of(h) == app::ScreenShape::GameBoyAdvance;
    const bool mini = shape_of(h) == app::ScreenShape::PokemonMini;
    const std::vector<ControlCap> caps =
        controls_of(h, gba ? app::ControlSet::GameBoyAdvance : mini ? app::ControlSet::PokemonMini : app::ControlSet::GameBoy);
    const bool pad = m_controls_pad;
    const app::ShellGeometry geo = geometry_of(h);
    const double u = geo.unit, W = geo.w / u;
    const double ch = std::clamp(std::round(24 * u), 20.0, std::round(34 * std::max(1.0, g_ui.u)));
    const RectF lens{shell.x + geo.lens.x, shell.y + geo.lens.y, geo.lens.w, geo.lens.h};

    std::vector<Placed> placed;
    auto put = [&](const ControlCap* c, Vec2 at) {
        if (!c) return;
        const String text = cap_label(*c, pad);
        placed.push_back({cap_rect(text, at, ch), text, with_alpha(t.ink_muted, 0.45)});
    };
    const ControlCap dpad = dpad_of(caps);
    if (mini) {
        // On the drawing of draw_mini_handheld: the D-pad, B, A and C, the power button on the top
        // edge and the shake on the left of the top edge (the console is shaken, it has no button).
        const double band = (geo.lens.y + geo.lens.h) / u;
        auto at = [&](double x, double y) { return Vec2{shell.x + x * u, shell.y + (band + y) * u}; };
        if (pad) {
            put(&dpad, at(72, 50));
        } else {
            put(find(caps, Control::Up), at(72, 24));
            put(find(caps, Control::Down), at(72, 76));
            put(find(caps, Control::Left), at(46, 50));
            put(find(caps, Control::Right), at(98, 50));
        }
        put(find(caps, Control::B), at(W - 120, 74));
        put(find(caps, Control::A), at(W - 72, 50));
        put(find(caps, Control::C), at(W - 34, 22));
        put(find(caps, Control::Power), Vec2{shell.x + (W - 70) * u, shell.y + 2 * u});
        put(find(caps, Control::Shake), Vec2{shell.x + 70 * u, shell.y + 2 * u});
    } else if (!gba) {
        const double band = (geo.lens.y + geo.lens.h) / u;
        auto at = [&](double x, double y) { return Vec2{shell.x + x * u, shell.y + (band + y) * u}; };
        if (pad) {
            put(&dpad, at(72, 56));
        } else {
            put(find(caps, Control::Up), at(72, 26));
            put(find(caps, Control::Down), at(72, 86));
            put(find(caps, Control::Left), at(42, 56));
            put(find(caps, Control::Right), at(102, 56));
        }
        put(find(caps, Control::A), at(W - 46, 40));
        put(find(caps, Control::B), at(W - 106, 66));
        put(find(caps, Control::Select), at(W / 2 - 26, 88));
        put(find(caps, Control::Start), at(W / 2 + 30, 88));
    } else {
        const double H = geo.h / u, mid = H * 0.42;
        auto at = [&](double x, double y) { return Vec2{shell.x + x * u, shell.y + y * u}; };
        if (pad) {
            put(&dpad, at(50, mid));
        } else {
            put(find(caps, Control::Up), at(50, mid - 25));
            put(find(caps, Control::Down), at(50, mid + 25));
            put(find(caps, Control::Left), at(25, mid));
            put(find(caps, Control::Right), at(75, mid));
        }
        // Select over Start, under the D-pad, one cap apart.
        const Vec2 sel = at(50, mid + 62);
        put(find(caps, Control::Select), sel);
        put(find(caps, Control::Start), Vec2{sel.x, sel.y + ch + 2});
        put(find(caps, Control::A), at(W - 32, mid - 18));
        put(find(caps, Control::B), at(W - 74, mid + 14));
        // L and R on the shoulders, on the shell's top edge beside the lens.
        put(find(caps, Control::L), at(80, 2));
        put(find(caps, Control::R), at(W - 80, 2));
    }
    std::vector<app::CapBox> boxes;
    for (const Placed& p : placed) boxes.push_back(box(p.r));
    std::vector<app::CapBox> keep_off{box(lens)};
    for (const RectF& s : screens) keep_off.push_back(box(s));
    for (const RectF& s : shells)
        if (s != shell) keep_off.push_back(box(s)); // never on another handheld
    const RectF area{shell.x, shell.y - geo.above, shell.w, shell.h + geo.above};
    const bool fits = app::caps_fit(boxes, box(area), keep_off);

    std::string where;
    RectF legend_at{0, 0, 0, 0};
    if (fits) {
        for (const Placed& p : placed) draw_cap(p.r, p.text, ch, p.edge);
        where = "on the shell";
    } else if (hovered && !m_menu_open && !m_volume_serial && m_drag_cart < 0) {
        // Too small for legible caps: a card beside it, clear of every game picture and of the dock.
        std::vector<std::pair<String, String>> rows;
        for (Control c : {Control::A, Control::B, Control::C, Control::L, Control::R, Control::Start, Control::Select, Control::Power,
                          Control::Shake})
            if (const ControlCap* k = find(caps, c)) rows.push_back({control_label(c), cap_label(*k, pad)});
        rows.push_back({U"✚", cap_label(dpad, pad)});
        const Legend l = make_legend(rows, 2, 20);
        const Vec2 sz = l.size();
        std::vector<app::StageRect> avoid{stage_keep_clear()};
        for (const RectF& s : screens) avoid.push_back(stage_rect(s));
        std::vector<app::StageRect> others;
        for (const RectF& s : shells)
            if (s != shell) others.push_back(stage_rect(s));
        const app::StageRect page = app::card_page(page_w(), page_h(), px(124), px(8), hint_band());
        const app::StageRect r = app::card_beside(stage_rect(shell), sz.x, sz.y, page, px(8), avoid, others);
        if (r.w > 0) {
            legend_at = rect_of(r);
            draw_legend(l, legend_at);
            where = "in a card beside it";
        } else {
            where = "in no card (no room clear of the pictures)";
        }
    } else {
        where = "on hover only (too small for legible caps)";
    }
    if (m_opts.data_dir) {
        bool covers = false;
        if (fits)
            for (const Placed& p : placed) covers = covers || meets_any(p.r, screens) || meets(p.r, lens);
        if (legend_at.w > 0) covers = covers || meets_any(legend_at, screens);
        const std::string line = std::string(pad ? "controller" : "keys") + ", " + where + (legend_at.w > 0 ? " at " + rect_text(legend_at) : "") +
                                 ", caps " + std::to_string(fits ? placed.size() : 0) + " of " + std::to_string((int)ch) + " px: " +
                                 describe(caps, pad) + "; " + (covers ? "OVER A GAME PICTURE" : "clear of every game picture");
        std::string& last = m_controls_logged[h.serial];
        if (line != last) {
            last = line;
            PV_LOG("%s: controls %s", h.session->instance_id().c_str(), line.c_str());
        }
    }
}

// The controller of a game on the TV, drawn left of the TV with a cap on each control, and for a
// GameCube game with a Game Boy Advance in port 2, that Game Boy Advance's keys under or over its
// screen. Drawing units: a 320 x 230 panel.
void HostApp::draw_tv_controls(const Handheld& h, const app::TvLayout& l, double offset_x, const RectF& gba_body) {
    const ArtText art_text; // markings printed on the drawing
    if (!controls_shown() || !h.session || !h.settled || !h.screen_open || h.restarting || offset_x != 0 || h.off_t >= 0 || h.game < 0) return;
    const Theme& t = T();
    const bool gc = m_games[h.game].game.gamecube();
    const std::vector<ControlCap> caps = controls_of(h, gc ? app::ControlSet::GameCube : app::ControlSet::N64);
    const bool pad = m_controls_pad;
    const double W = page_w(), H = page_h();
    const RectF tv_rect{l.tv.x, l.tv.y, l.tv.w, l.tv.h};
    const RectF tv_screen{l.screen.x, l.screen.y, l.screen.w, l.screen.h};
    std::vector<RectF> pictures{tv_screen};
    if (h.gba_screen.w > 0) pictures.push_back(h.gba_screen);
    std::string line;

    // --- the controller
    constexpr double kW = 320, kH = 230;
    const app::StageRect place = app::pad_beside_tv(l, kW, kH, px(24), H - hint_band(), 0.5, 1.35 * std::max(1.0, g_ui.u));
    bool drawn = false;
    if (place.w > 0) {
        const double k = place.w / kW;
        const double ch = std::clamp(std::round(22 * k), 20.0, 30.0);
        auto at = [&](double x, double y) { return Vec2{place.x + x * k, place.y + y * k}; };
        auto rect = [&](double x, double y, double w, double hh) { return RectF{place.x + x * k, place.y + y * k, w * k, hh * k}; };
        std::vector<Placed> placed;
        auto put = [&](Control c, Vec2 p, const ColorF& edge) {
            if (const ControlCap* cap = find(caps, c)) {
                const String text = cap_label(*cap, pad);
                placed.push_back({cap_rect(text, p, ch), text, edge});
            }
        };
        const ColorF body = t.controller, dark = with_alpha(ColorF{0, 0, 0}, 0.28), edge = with_alpha(t.ink_muted, 0.45);
        if (!gc) {
            // The Nintendo 64 controller: three grips, L and R on top, Z under the middle one.
            for (const RectF& s : {rect(30, 26, 80, 22), rect(210, 26, 80, 22)}) s.rounded(10 * k, 10 * k, 0, 0).draw(dark);
            for (const RectF& g : {rect(30, 100, 80, 100), rect(125, 110, 70, 86), rect(210, 100, 80, 100)})
                g.rounded(32 * k).draw(body);
            rect(16, 40, 288, 92).rounded(46 * k).draw(body);
            rect(16, 40, 288, 92).rounded(46 * k).drawFrame(2 * k, 0, ColorF{0, 0.12});
            rect(142, 180, 36, 16).rounded(6 * k).draw(dark);
            RectF{Arg::center = at(70, 85), 56 * k, 18 * k}.rounded(4 * k).draw(dark);
            RectF{Arg::center = at(70, 85), 18 * k, 56 * k}.rounded(4 * k).draw(dark);
            Circle{at(160, 75), 10 * k}.draw(hex6(0xD7263D));
            Circle{at(160, 140), 22 * k}.draw(dark);
            Circle{at(160, 140), 14 * k}.draw(hex6(0x9AA0A8));
            Circle{at(210, 92), 12 * k}.draw(hex6(0x1FA36B));
            Circle{at(242, 122), 13 * k}.draw(hex6(0x2952CC));
            for (const Vec2 c : {Vec2{270, 55}, Vec2{270, 105}, Vec2{243, 80}, Vec2{297, 80}}) Circle{at(c.x, c.y), 9 * k}.draw(hex6(0xF2C230));
            put(Control::L, at(70, 26), edge);
            put(Control::R, at(250, 26), edge);
            put(Control::Dpad, at(70, 85), edge);
            put(Control::Start, at(160, 75), hex6(0xD7263D));
            put(Control::Stick, at(160, 140), edge);
            put(Control::Z, at(160, 190), edge);
            put(Control::B, at(210, 92), hex6(0x1FA36B));
            put(Control::A, at(242, 122), hex6(0x2952CC));
            if (pad) {
                put(Control::CUp, at(270, 80), hex6(0xC9A21E)); // the right stick: one cap
            } else {
                put(Control::CUp, at(270, 55), hex6(0xC9A21E));
                put(Control::CDown, at(270, 105), hex6(0xC9A21E));
                put(Control::CLeft, at(243, 80), hex6(0xC9A21E));
                put(Control::CRight, at(297, 80), hex6(0xC9A21E));
            }
        } else {
            // The GameCube controller: two grips, L and R triggers with Z under R, the stick over the
            // D-pad on the left, A with B, X and Y on the right, the C-stick under them.
            for (const RectF& s : {rect(40, 14, 80, 26), rect(200, 14, 80, 26)}) s.rounded(12 * k, 12 * k, 0, 0).draw(dark);
            rect(206, 40, 68, 16).rounded(6 * k).draw(hex6(0x6A4FD8));
            for (const RectF& g : {rect(26, 96, 92, 104), rect(202, 96, 92, 104)}) g.rounded(40 * k).draw(body);
            rect(30, 44, 260, 96).rounded(44 * k).draw(body);
            rect(30, 44, 260, 96).rounded(44 * k).drawFrame(2 * k, 0, ColorF{0, 0.12});
            Circle{at(80, 85), 24 * k}.draw(dark);
            Circle{at(80, 85), 15 * k}.draw(hex6(0x9AA0A8));
            RectF{Arg::center = at(110, 150), 40 * k, 13 * k}.rounded(3 * k).draw(dark);
            RectF{Arg::center = at(110, 150), 13 * k, 40 * k}.rounded(3 * k).draw(dark);
            Circle{at(160, 90), 8 * k}.draw(dark);
            Circle{at(240, 105), 18 * k}.draw(hex6(0x1FA36B));
            Circle{at(205, 125), 10 * k}.draw(hex6(0xD7263D));
            Circle{at(278, 92), 11 * k}.draw(hex6(0xC9CED6));
            Circle{at(232, 76), 11 * k}.draw(hex6(0xC9CED6));
            Circle{at(215, 162), 18 * k}.draw(dark);
            Circle{at(215, 162), 11 * k}.draw(hex6(0xF2C230));
            put(Control::L, at(80, 22), edge);
            put(Control::R, at(240, 22), edge);
            put(Control::Z, at(240, 50), hex6(0x6A4FD8));
            put(Control::Stick, at(80, 85), edge);
            put(Control::Dpad, at(110, 150), edge);
            put(Control::Start, at(160, 90), edge);
            put(Control::A, at(240, 105), hex6(0x1FA36B));
            put(Control::B, at(205, 125), hex6(0xD7263D));
            put(Control::X, at(278, 92), edge);
            put(Control::Y, at(232, 76), edge);
            put(Control::CStick, at(215, 162), hex6(0xC9A21E));
        }
        // Its caption: whose names the caps show.
        const String caption = pad ? tr(Str::ControlsController) : tr(Str::ControlsKeyboard);
        text_center(caption, std::max(12.0, 15 * k / g_ui.u), at(160, 216), t.ink_muted);
        std::vector<app::CapBox> boxes;
        for (const Placed& p : placed) boxes.push_back(box(p.r));
        std::vector<app::CapBox> keep_off{box(tv_rect)};
        if (gba_body.w > 0) keep_off.push_back(box(gba_body));
        const bool fits = app::caps_fit(boxes, app::CapBox{place.x - ch, place.y, place.w + 2 * ch, place.h}, keep_off);
        if (fits)
            for (const Placed& p : placed) draw_cap(p.r, p.text, ch, p.edge);
        drawn = true;
        bool covers = false;
        for (const Placed& p : placed) covers = covers || (fits && meets_any(p.r, pictures));
        line = std::string(gc ? "GameCube" : "Nintendo 64") + " controller at " + rect_text(rect_of(place)) + ", " + (pad ? "controller" : "keys") +
               ", caps " + std::to_string(fits ? placed.size() : 0) + " of " + std::to_string((int)ch) + " px: " + describe(caps, pad) +
               "; " + (covers ? "OVER A GAME PICTURE" : "clear of every game picture");
    }
    if (!drawn) line = std::string(gc ? "GameCube" : "Nintendo 64") + " controller: no room left of the TV";

    // --- a GameCube's Game Boy Advance: its own keys (keyboard only), beside its screen
    if (gc && gba_body.w > 0 && h.gba_screen.w > 0) {
        const std::vector<ControlCap> keys = controls_of(h, app::ControlSet::GameCubeGba);
        std::vector<std::pair<String, String>> rows;
        for (const ControlCap& c : keys) rows.push_back({control_label(c.control), cap_label(c, false)});
        const Legend lg = make_legend(rows, 2, 20); // under the shell's own "Game Boy Advance" label
        const Vec2 sz = lg.size();
        // The page right of the TV (where the Game Boy Advance is), or the TV's screen in the last case: never.
        const double right = l.tv.x + l.tv.w;
        const double floor = H - hint_band(); // never over the hint bar
        const app::StageRect area = gba_body.x >= right ? app::StageRect{right + px(8), px(124), W - right - px(16), floor - px(124)}
                                                        : app::StageRect{px(8), l.tv.y + l.tv.h + px(4), W - px(16), floor - (l.tv.y + l.tv.h) - px(4)};
        std::vector<app::StageRect> avoid{stage_keep_clear(), stage_rect(tv_rect), stage_rect(h.gba_screen)};
        const app::StageRect r = app::card_beside(stage_rect(gba_body), sz.x, sz.y, area, px(10), avoid, {}, true);
        if (r.w > 0) {
            draw_legend(lg, rect_of(r));
            const bool covers = meets_any(rect_of(r), pictures);
            line += "; Game Boy Advance keys at " + rect_text(rect_of(r)) + ": " + describe(keys, false) + "; " +
                    (covers ? "OVER A GAME PICTURE" : "clear of every game picture");
        } else {
            line += "; Game Boy Advance keys: no room beside its screen";
        }
    }
    if (m_opts.data_dir) {
        std::string& last = m_controls_logged[h.serial];
        if (line != last) {
            last = line;
            PV_LOG("%s: controls %s", h.session->instance_id().c_str(), line.c_str());
        }
    }
}

} // namespace pv::ui
