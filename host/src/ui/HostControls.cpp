// The running games' controls on screen, as Settings' "Show controls on screen" chooses:
// - Legend (the default): one thin line in the band at the page's bottom pairing each button of
//   the focused game, by its name on the console, with the key that works it (or the controller's
//   part after a controller was used); without room there, a card beside the handheld while the
//   pointer is over it. A TV game's controller is drawn without caps, its legend under it, and a
//   GameCube's Game Boy Advance has its own under its shell.
// - Full: a cap with the key on each drawn button, on a handheld's D-pad and buttons and on the
//   controller beside the TV; a handheld too small for legible caps shows them in a card on hover.
// - Off: nothing.
// They are only drawn: they never take a click and never cover a game picture. A key held lights
// the drawn button it works (the drawings call control_lit).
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
    case Control::Cursor: return tr(Str::BtnCursor);
    case Control::Touch: return tr(Str::BtnTouch);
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

ColorF times_alpha(const ColorF& c, double k) { return ColorF{c.r, c.g, c.b, c.a * k}; }

// --- the legend's look: the console's button (round and coloured as drawn, a pill for a word)
// beside the key (a dark square cap), so the two never read as one thing.
struct LegendItem {
    String button, key;
    ColorF fill, ink;
    double glyph_w = 0, key_w = 0, w = 0;
    bool word = false;
};
struct LegendBlock {
    String title;
    double title_w = 0;
    std::vector<LegendItem> items;
    std::vector<int> rows; // pairs per row (the title counts as the first row's first)
    double ch = 24, gap = 14, row_gap = 6, text = 13;
    Vec2 size{0, 0};
    bool fits() const { return !rows.empty(); }
};

ColorF tone_fill(app::GlyphTone tone) {
    const Theme& t = T();
    switch (tone) {
    case app::GlyphTone::Face: return t.accent;
    case app::GlyphTone::Dpad: return t.dpad;
    case app::GlyphTone::Pill: return t.start_select;
    case app::GlyphTone::Blue: return hex6(0x2952CC);
    case app::GlyphTone::Green: return hex6(0x1FA36B);
    case app::GlyphTone::Red: return hex6(0xD7263D);
    case app::GlyphTone::Yellow: return hex6(0xF2C230);
    case app::GlyphTone::Grey: return hex6(0x9AA0A8);
    case app::GlyphTone::Purple: return hex6(0x6A4FD8);
    default: return hex6(0x3A3440);
    }
}

ColorF ink_on(const ColorF& c) {
    const double lum = 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b;
    return lum > 0.6 ? hex6(0x1E1A22) : ColorF{1, 1, 1};
}

constexpr ColorF kKeyCap = hex6(0x2B2630); // the key: a dark square cap, in both themes

// The pairs measured, wrapped to `max_w` (one row when it fits). `rows` is empty when even one pair
// is wider than `max_w`.
// `band_h`: the band the rows stand in (0: none), which no row is taller than less a little room.
LegendBlock measure_legend(const String& title, const std::vector<app::LegendPair>& pairs, double max_w, double band_h = 0) {
    LegendBlock b;
    b.text = app::kLegendTextRef;
    const double ratio = line_height(b.text) / std::max(1.0, text_px(b.text));
    b.ch = app::legend_row_height(g_ui.u, g_ui.display, ratio, band_h, band_h > 0 ? px(4) : 0);
    b.gap = std::round(b.ch * 0.6);
    b.row_gap = std::round(b.ch * 0.25);
    b.title = title;
    std::vector<double> widths;
    if (!title.isEmpty()) {
        b.title_w = std::ceil(text_width(title, b.text));
        widths.push_back(b.title_w);
    }
    for (const app::LegendPair& p : pairs) {
        LegendItem it;
        it.button = Unicode::FromUTF8(p.button);
        it.key = Unicode::FromUTF8(p.key);
        it.fill = tone_fill(p.tone);
        it.ink = ink_on(it.fill);
        it.word = p.word || it.button.size() > 1;
        it.glyph_w = it.word ? std::ceil(text_width(it.button, b.text - 2) + b.ch * 0.7) : b.ch;
        it.key_w = std::max(b.ch, std::ceil(text_width(it.key, b.text) + b.ch * 0.5));
        it.w = it.glyph_w + px(4) + it.key_w;
        widths.push_back(it.w);
        b.items.push_back(it);
    }
    b.rows = app::legend_rows(widths, b.gap, max_w);
    if (b.rows.empty()) return b;
    double wide = 0;
    size_t k = 0;
    for (int n : b.rows) {
        double row = 0;
        for (int i = 0; i < n; i++, k++) row += (i ? b.gap : 0) + widths[k];
        wide = std::max(wide, row);
    }
    b.size = Vec2{std::ceil(wide), b.rows.size() * b.ch + (b.rows.size() - 1) * b.row_gap};
    return b;
}

// Draws a measured legend with its top left at `at` (each row left-aligned, or centred in the
// block's width with `centred`).
void draw_legend_block(const LegendBlock& b, const Vec2& at, bool centred = false) {
    const Theme& t = T();
    std::vector<double> widths;
    if (!b.title.isEmpty()) widths.push_back(b.title_w);
    for (const LegendItem& it : b.items) widths.push_back(it.w);
    size_t k = 0;
    double y = at.y;
    for (int n : b.rows) {
        double row = 0;
        for (int i = 0; i < n; i++) row += (i ? b.gap : 0) + widths[k + i];
        double x = at.x + (centred ? std::round((b.size.x - row) / 2) : 0);
        for (int i = 0; i < n; i++, k++) {
            if (i > 0) {
                Circle{Vec2{x + b.gap / 2, y + b.ch / 2}, std::max(1.5, px(1.6))}.draw(with_alpha(t.ink_muted, 0.6));
                x += b.gap;
            }
            const bool is_title = !b.title.isEmpty() && k == 0;
            if (is_title) {
                text_left_center(b.title, b.text, Vec2{x, y + b.ch / 2}, t.ink_muted);
                x += b.title_w;
                continue;
            }
            const LegendItem& it = b.items[k - (b.title.isEmpty() ? 0 : 1)];
            const RectF g{x, y, it.glyph_w, b.ch};
            g.rounded(b.ch / 2).draw(it.fill);
            text_center(it.button, it.word ? b.text - 2 : b.text, g.center(), it.ink);
            const RectF c{x + it.glyph_w + px(4), y, it.key_w, b.ch};
            c.rounded(std::max(2.0, b.ch * 0.18)).draw(kKeyCap);
            c.rounded(std::max(2.0, b.ch * 0.18)).drawFrame(1, 0, with_alpha(t.ink_muted, 0.35));
            text_center(it.key, b.text, c.center(), ColorF{1, 1, 1});
            x += it.w;
        }
        y += b.ch + b.row_gap;
    }
}

// A legend in a card (the hover card): the block with the card's padding around it.
void draw_legend_card(const LegendBlock& b, const RectF& at) {
    const Theme& t = T();
    const RoundRect card = at.rounded(b.ch * 0.5);
    card.drawShadow(Vec2{0, b.ch * 0.3}, b.ch, 0, t.shadow);
    card.draw(t.surface);
    card.drawFrame(1, 0, with_alpha(t.ink_muted, 0.25));
    draw_legend_block(b, Vec2{at.x + (at.w - b.size.x) / 2, at.y + (at.h - b.size.y) / 2});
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

app::ControlsShown HostApp::controls_shown() const { return m_cfg.show_controls; }

void HostApp::set_controls_shown(app::ControlsShown v, const char* why) {
    if (m_cfg.show_controls == v) return;
    m_cfg.show_controls = v;
    m_controls_logged.clear();
    m_legend_logged.clear();
    PV_LOG("show controls on screen: %s (%s)", app::controls_shown_id(v), why);
}

double HostApp::legend_band_h() const { return controls_shown() == app::ControlsShown::Legend ? hint_band_h() : 0.0; }

std::vector<app::ControlCap> HostApp::controls_of(const Handheld& h, app::ControlSet set) const {
    auto caps = app::control_caps(set, h.session ? h.session->keys() : std::array<int, 8>{});
    if (fed(h) || (set == app::ControlSet::GameCubeGba && h.controller_index >= 0)) app::bind_pad_caps(caps, m_cfg.bindings.xinput); // read by the app: Settings' buttons
    return caps;
}

// The legend's pairs with the string table's words and Settings' key names.
std::vector<app::LegendPair> HostApp::legend_of(const Handheld& h, app::ControlSet set) const {
    auto word = [](Str id) { return tr(id).toUTF8(); };
    app::LegendWords w;
    w.caps.backspace = word(Str::CapBackspace);
    w.caps.enter = word(Str::CapEnter);
    w.caps.space = word(Str::CapSpace);
    w.caps.num = word(Str::CapNum);
    w.caps.dpad = tr(Str::PadDpad).replaced(U" {}", U"").toUTF8();
    w.caps.left_stick = word(Str::PadLStick);
    w.caps.right_stick = word(Str::PadRStick);
    w.caps.menu = word(Str::PadMenu);
    w.caps.view = word(Str::PadView);
    w.caps.left_trigger = word(Str::PadLt);
    w.caps.right_trigger = word(Str::PadRt);
    w.start = word(Str::LegendStart);
    w.select = word(Str::LegendSelect);
    w.power = word(Str::LegendPower);
    w.shake = word(Str::BtnShake);
    w.stick = word(Str::LegendStick);
    w.c = word(Str::BtnC);
    w.arrows = word(Str::LegendArrows);
    w.touch = word(Str::BtnTouch);
    w.mouse = word(Str::LegendMouse);
    w.fast = word(Str::LegendFast);
    w.next = word(Str::LegendNextGame);
    std::vector<app::LegendPair> pairs =
        app::legend_pairs(set, controls_of(h, set), m_controls_pad, w, [](int vk) { return key_label(vk).toUTF8(); });
    // Fast-forward, for a game that can run fast now (never on a cable, never for a GameCube game).
    if (app::fast_off(fast_side(h)) == app::FastOff::None || (h.session && h.session->fast())) {
        const app::ControllerKind kind = m_cfg.controller.index >= 0 ? m_cfg.controller.kind : app::ControllerKind::XInput;
        if (auto p = app::fast_forward_pair(m_controls_pad, app::fast_button(m_cfg.bindings, kind) >= 0, w)) pairs.push_back(*p);
    }
    const app::ControllerKind pad = m_cfg.controller.index >= 0 ? m_cfg.controller.kind : app::ControllerKind::XInput;
    if (auto p = app::next_game_pair(m_controls_pad, app::menu_button(m_cfg.bindings, pad) >= 0, places_to_play(), w)) pairs.push_back(*p);
    return pairs;
}

double HostApp::control_lit(const Handheld& h, app::Control c, bool gba) const {
    const size_t i = (size_t)c;
    const auto& lit = gba ? h.gba_lit : h.lit;
    return i < lit.size() ? lit[i] : 0.0;
}

// A pressed button's light: the focus glow's colours, smaller, over the button.
void HostApp::draw_control_light(const Vec2& center, double r, double level) const {
    if (level <= 0) return;
    const Theme& t = T();
    Circle{center, r}.drawShadow(Vec2{0, 0}, std::max(px(8), r * 0.6), r * 0.15, times_alpha(t.glow, level));
    Circle{center, r}.draw(times_alpha(with_alpha(t.focus, 0.45), level));
    Circle{center, r + std::max(1.0, r * 0.08)}.drawFrame(std::max(1.5, r * 0.14), times_alpha(t.focus, level));
}

void HostApp::draw_control_light(const RectF& r, double round, double level) const {
    if (level <= 0 || r.w <= 0) return;
    const Theme& t = T();
    const double m = std::min(r.w, r.h);
    r.rounded(round).drawShadow(Vec2{0, 0}, std::max(px(8), m * 0.6), m * 0.15, times_alpha(t.glow, level));
    r.rounded(round).draw(times_alpha(with_alpha(t.focus, 0.45), level));
    r.stretched(std::max(1.0, m * 0.08)).rounded(round).drawFrame(std::max(1.5, m * 0.14), times_alpha(t.focus, level));
}

// The focused handheld's legend: one line in the band at the page's bottom, centred under it, or
// slid along the band clear of every shell, picture, the hint bar, the Pokédex dock and the
// achievements tab. Without room there, a card beside it while the pointer is over it.
void HostApp::draw_stage_legend(const std::vector<RectF>& shells, const std::vector<RectF>& screens, int over) {
    m_legend_hover_only = false;
    if (m_legend_card_t > 0) m_legend_card_t = std::max(0.0, m_legend_card_t - g_ui.dt);
    if (controls_shown() != app::ControlsShown::Legend || m_focus < 0 || m_focus >= (int)m_hh.size()) return;
    const Handheld& h = *m_hh[m_focus];
    if (m_legend_card_kept && m_legend_card_kept != h.serial) m_legend_card_kept = 0; // the focus moved on
    if (!h.session || !h.settled || !h.screen_open || h.off_t >= 0 || h.restarting) return;
    // A game that takes the focus (or starts) shows its card for a while when the band has no room.
    if (m_legend_seen != h.serial) {
        m_legend_seen = h.serial;
        m_legend_card_t = kLegendCardSeconds;
    }
    const app::ControlSet set = app::handheld_controls(shape_of(h));
    const std::vector<app::LegendPair> pairs = legend_of(h, set);
    int running = 0;
    for (const auto& hh : m_hh) running += hh->live() ? 1 : 0;
    const String title = Unicode::FromUTF8(app::legend_title(handheld_name(h.serial).toUTF8(), running));
    const double W = page_w(), H = page_h(), band_h = hint_band_h();
    const app::StageRect band{px(16), H - band_h, W - px(32), band_h};
    const RectF shell = shells[(size_t)m_focus];
    std::vector<app::StageRect> avoid;
    for (const RectF& s : shells) avoid.push_back(stage_rect(s));
    for (const RectF& s : screens) avoid.push_back(stage_rect(s));
    if (m_hint_drawn.w > 0) avoid.push_back(stage_rect(m_hint_drawn));
    for (const GiftBox& b : m_gift_boxes) avoid.push_back(stage_rect(b.rect)); // where the last frame drew them
    avoid.push_back(stage_keep_clear());
    avoid.push_back(bc_keep_clear());
    // One line across the band; where the handhelds leave only the room beside them, the pairs
    // wrapped to narrower rows there, standing on the page's bottom.
    LegendBlock line;
    app::StageRect spot{};
    for (const double max_w : {band.w, px(480), px(400), px(330), px(270), px(220)}) {
        line = measure_legend(title, pairs, max_w, band_h);
        if (!line.fits() || line.rows.size() > 3) continue;
        const double tall = std::max(band_h, line.size.y + px(12));
        const app::StageRect b{band.x, H - tall, band.w, tall};
        spot = app::legend_spot(line.size.x, line.size.y, shell.x + shell.w / 2, b, avoid, px(12));
        if (spot.w > 0) break;
    }
    std::string where;
    RectF at{0, 0, 0, 0};
    if (spot.w > 0) {
        at = rect_of(spot);
        draw_legend_block(line, at.pos);
        const bool in_band = m_legend_band && at.y >= H - band_h - 0.5;
        where = std::string("in the band at ") + rect_text(at) + (in_band ? " (band kept)" : " (beside the handhelds)");
    } else if (!m_menu_open && !m_volume_serial && m_drag_cart < 0 &&
               (over == m_focus || m_legend_card_t > 0 || m_legend_card_kept == h.serial)) {
        m_legend_hover_only = true;
        // No room in the band: the same pairs in a card beside it while the pointer is over it.
        const LegendBlock card = measure_legend(String{}, pairs, px(300));
        const double pad = std::round(card.ch * 0.5);
        const Vec2 sz{card.size.x + pad * 2, card.size.y + pad * 2};
        std::vector<app::StageRect> keep{stage_keep_clear()};
        for (const RectF& s : screens) keep.push_back(stage_rect(s));
        std::vector<app::StageRect> others;
        for (const RectF& s : shells)
            if (s != shell) others.push_back(stage_rect(s));
        const app::StageRect page = app::card_page(W, H, px(124), px(8), hint_band());
        const app::StageRect r = card.fits() ? app::card_beside(stage_rect(shell), sz.x, sz.y, page, px(8), keep, others) : app::StageRect{};
        if (r.w > 0) {
            at = rect_of(r);
            draw_legend_card(card, at);
            where = "in a card beside it at " + rect_text(at) +
                    (m_legend_card_kept == h.serial ? " (kept by its menu)" : over == m_focus ? " (pointer over it)" : " (the game took the focus)");
        } else {
            where = "in no card (no room clear of the pictures)";
        }
    } else {
        m_legend_hover_only = true;
        where = "on hover only (no room in the band)";
    }
    if (m_opts.data_dir) {
        const bool covers = at.w > 0 && meets_any(at, screens);
        const std::string text = std::string(m_controls_pad ? "controller" : "keys") + ", legend " + where + ": " +
                                 (title.isEmpty() ? "" : title.toUTF8() + ": ") + app::legend_text(pairs) + "; " +
                                 (covers ? "OVER A GAME PICTURE" : "clear of every game picture");
        const std::string line_now = h.session->instance_id() + ": controls " + text;
        if (line_now != m_legend_logged) {
            m_legend_logged = line_now;
            PV_LOG("%s", line_now.c_str());
        }
    }
}

// A handheld's caps, on its D-pad and buttons in the shell's own units (see draw_handheld and
// draw_gba_handheld), or, when they do not fit legibly there, in a card beside it while the pointer
// is over it. `screens`: every game picture on the stage, which nothing here may cover.
void HostApp::draw_handheld_caps(const Handheld& h, const RectF& shell, bool hovered, const std::vector<RectF>& screens,
                                 const std::vector<RectF>& shells) {
    const ArtText art_text; // markings printed on the drawing
    if (controls_shown() != app::ControlsShown::Full || !h.session || !h.settled || !h.screen_open || h.off_t >= 0 || h.restarting) return;
    const Theme& t = T();
    const bool gba = shape_of(h) == app::ScreenShape::GameBoyAdvance;
    const bool mini = shape_of(h) == app::ScreenShape::PokemonMini;
    const bool ds = app::is_ds_shape(shape_of(h));
    const std::vector<ControlCap> caps = controls_of(h, ds     ? app::ControlSet::NintendoDs
                                                        : gba  ? app::ControlSet::GameBoyAdvance
                                                        : mini ? app::ControlSet::PokemonMini
                                                               : app::ControlSet::GameBoy);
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
    if (ds) {
        // On the drawing of draw_ds_handheld. The touch cursor and touch are on the controller only.
        const double W = geo.w / u, H = geo.h / u;
        auto spot = [&](Control c) {
            const Vec2 p = ds_control_spot(shape_of(h), c, W, H);
            return Vec2{shell.x + p.x * u, shell.y + p.y * u};
        };
        if (pad) {
            put(&dpad, spot(Control::Dpad));
        } else {
            const Vec2 d = spot(Control::Dpad);
            put(find(caps, Control::Up), d + Vec2{0, -28 * u});
            put(find(caps, Control::Down), d + Vec2{0, 28 * u});
            put(find(caps, Control::Left), d + Vec2{-28 * u, 0});
            put(find(caps, Control::Right), d + Vec2{28 * u, 0});
        }
        for (Control c : {Control::A, Control::B, Control::X, Control::Y, Control::L, Control::R, Control::Start, Control::Select})
            put(find(caps, c), spot(c));
        if (pad) // the controller's touch: the right stick's cursor over the right trigger's touch
            for (Control c : {Control::Cursor, Control::Touch}) put(find(caps, c), spot(c));
    } else if (mini) {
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
            put(&dpad, at(72, 52));
        } else {
            put(find(caps, Control::Up), at(72, 22));
            put(find(caps, Control::Down), at(72, 82));
            put(find(caps, Control::Left), at(42, 52));
            put(find(caps, Control::Right), at(102, 52));
        }
        put(find(caps, Control::A), at(W - 46, 40));
        put(find(caps, Control::B), at(W - 106, 66));
        put(find(caps, Control::Select), at(W / 2 - 26, 76));
        put(find(caps, Control::Start), at(W / 2 + 30, 76));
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
        for (Control c : {Control::A, Control::B, Control::X, Control::Y, Control::C, Control::L, Control::R, Control::Start,
                          Control::Select, Control::Power, Control::Shake, Control::Cursor, Control::Touch})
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

// The controller of a game on the TV, drawn left of the TV with the console's own markings on its
// buttons, and its keys: in Full a cap on each control, in Legend the legend under the drawing. For
// a GameCube game with a Game Boy Advance in port 2, that Game Boy Advance's keys under or over its
// screen (a card in Full, the legend in Legend). A key held lights its button. Drawing units: a
// 320 x 230 panel.
void HostApp::draw_tv_controls(const Handheld& h, const app::TvLayout& l, double offset_x, const RectF& gba_body) {
    // Off shows no keys anywhere; the controller is still drawn (without them) when its buttons light.
    const app::ControlsShown mode = controls_shown();
    const bool off = mode == app::ControlsShown::Off;
    if ((off && !m_cfg.light_buttons) || !h.session || !h.settled || !h.screen_open || h.restarting || offset_x != 0 || h.off_t >= 0 ||
        h.game < 0)
        return;
    const bool full = mode == app::ControlsShown::Full;
    const Theme& t = T();
    const bool gc = m_games[h.game].game.gamecube();
    const app::ControlSet set = gc ? app::ControlSet::GameCube : app::ControlSet::N64;
    const std::vector<ControlCap> caps = controls_of(h, set);
    const bool pad = m_controls_pad;
    const double W = page_w(), H = page_h();
    const RectF tv_rect{l.tv.x, l.tv.y, l.tv.w, l.tv.h};
    const RectF tv_screen{l.screen.x, l.screen.y, l.screen.w, l.screen.h};
    std::vector<RectF> pictures{tv_screen};
    if (h.gba_screen.w > 0) pictures.push_back(h.gba_screen);
    std::string line;
    const char* system = gc ? "GameCube" : "Nintendo 64";

    // --- the legend under the drawing (Legend): measured first, so the drawing leaves it room
    const std::vector<app::LegendPair> pairs = full || off ? std::vector<app::LegendPair>{} : legend_of(h, set);
    const double column = std::max(0.0, l.tv.x - px(24) * 2);
    const LegendBlock legend = full || off ? LegendBlock{} : measure_legend(String{}, pairs, column);
    const double legend_room = legend.fits() ? legend.size.y + px(10) : 0.0;

    // --- the controller
    constexpr double kW = 320, kH = 230;
    const double floor = H - hint_band();
    const app::StageRect place =
        app::pad_beside_tv(l, kW, full ? kH : kH - 24, px(24), floor - legend_room, 0.5, 1.35 * std::max(1.0, g_ui.u));
    bool drawn = false;
    RectF legend_at{0, 0, 0, 0};
    if (place.w > 0) {
        const double k = place.w / kW;
        const double ch = std::clamp(std::round(22 * k), 20.0, 30.0);
        auto at = [&](double x, double y) { return Vec2{place.x + x * k, place.y + y * k}; };
        auto rect = [&](double x, double y, double w, double hh) { return RectF{place.x + x * k, place.y + y * k, w * k, hh * k}; };
        auto lit = [&](Control c) { return control_lit(h, c); };
        std::vector<Placed> placed;
        auto put = [&](Control c, Vec2 p, const ColorF& edge) {
            if (const ControlCap* cap = find(caps, c)) {
                const String text = cap_label(*cap, pad);
                placed.push_back({cap_rect(text, p, ch), text, edge});
            }
        };
        const ArtText art_text; // markings printed on the drawing
        auto mark = [&](const String& s, Vec2 p, double size, const ColorF& ink) { text_center(s, size * k / g_ui.u, p, ink); };
        const ColorF body = t.controller, dark = with_alpha(ColorF{0, 0, 0}, 0.28), edge = with_alpha(t.ink_muted, 0.45);
        const ColorF on_dark = with_alpha(ColorF{1, 1, 1}, 0.85);
        if (!gc) {
            // The Nintendo 64 controller: three grips, L and R on top, Z under the middle one.
            for (const RectF& s : {rect(30, 18, 80, 24), rect(210, 18, 80, 24)}) s.rounded(10 * k, 10 * k, 0, 0).draw(dark);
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
            for (const Vec2 c : {Vec2{262, 56}, Vec2{262, 104}, Vec2{238, 80}, Vec2{286, 80}}) Circle{at(c.x, c.y), 9 * k}.draw(hex6(0xF2C230));
            // Its markings, as the controller has them.
            mark(U"L", at(70, 29), 12, on_dark);
            mark(U"R", at(250, 29), 12, on_dark);
            mark(U"Z", at(160, 188), 11, on_dark);
            mark(U"A", at(242, 122), 13, ColorF{1, 1, 1});
            mark(U"B", at(210, 92), 12, ColorF{1, 1, 1});
            mark(tr(Str::LegendStart), at(160, 94), 8, with_alpha(t.ink_muted, 0.9));
            for (const auto& [c, glyph] : {std::pair{Vec2{262, 56}, U"▲"}, std::pair{Vec2{262, 104}, U"▼"}, std::pair{Vec2{238, 80}, U"◀"},
                                           std::pair{Vec2{286, 80}, U"▶"}})
                mark(glyph, at(c.x, c.y), 8, hex6(0x6B5310));
            // Lit while its key is held.
            draw_control_light(rect(30, 18, 80, 24), 10 * k, lit(Control::L));
            draw_control_light(rect(210, 18, 80, 24), 10 * k, lit(Control::R));
            draw_control_light(RectF{Arg::center = at(70, 85), 56 * k, 56 * k}, 6 * k, lit(Control::Dpad));
            draw_control_light(at(160, 75), 10 * k, lit(Control::Start));
            draw_control_light(at(160, 140), 22 * k, lit(Control::Stick));
            draw_control_light(rect(142, 180, 36, 16), 6 * k, lit(Control::Z));
            draw_control_light(at(210, 92), 12 * k, lit(Control::B));
            draw_control_light(at(242, 122), 13 * k, lit(Control::A));
            draw_control_light(at(262, 56), 9 * k, lit(Control::CUp));
            draw_control_light(at(262, 104), 9 * k, lit(Control::CDown));
            draw_control_light(at(238, 80), 9 * k, lit(Control::CLeft));
            draw_control_light(at(286, 80), 9 * k, lit(Control::CRight));
            put(Control::L, at(70, 18), edge);
            put(Control::R, at(250, 18), edge);
            put(Control::Dpad, at(70, 85), edge);
            put(Control::Start, at(160, 75), hex6(0xD7263D));
            put(Control::Stick, at(160, 140), edge);
            put(Control::Z, at(160, 190), edge);
            put(Control::B, at(210, 92), hex6(0x1FA36B));
            put(Control::A, at(242, 122), hex6(0x2952CC));
            if (pad) {
                put(Control::CUp, at(262, 80), hex6(0xC9A21E)); // the right stick: one cap
            } else {
                put(Control::CUp, at(262, 56), hex6(0xC9A21E));
                put(Control::CDown, at(262, 104), hex6(0xC9A21E));
                put(Control::CLeft, at(238, 80), hex6(0xC9A21E));
                put(Control::CRight, at(286, 80), hex6(0xC9A21E));
            }
        } else {
            // The GameCube controller: two grips, L and R triggers with Z under R, the stick over the
            // D-pad on the left, A with B, X and Y on the right, the C-stick under them.
            for (const RectF& s : {rect(40, 14, 80, 26), rect(200, 14, 80, 26)}) s.rounded(12 * k, 12 * k, 0, 0).draw(dark);
            for (const RectF& g : {rect(26, 96, 92, 104), rect(202, 96, 92, 104)}) g.rounded(40 * k).draw(body);
            rect(30, 44, 260, 96).rounded(44 * k).draw(body);
            rect(30, 44, 260, 96).rounded(44 * k).drawFrame(2 * k, 0, ColorF{0, 0.12});
            rect(206, 40, 68, 16).rounded(6 * k).draw(hex6(0x6A4FD8)); // Z, on the body's top edge
            Circle{at(80, 85), 24 * k}.draw(dark);
            Circle{at(80, 85), 15 * k}.draw(hex6(0x9AA0A8));
            RectF{Arg::center = at(96, 146), 40 * k, 13 * k}.rounded(3 * k).draw(dark);
            RectF{Arg::center = at(96, 146), 13 * k, 40 * k}.rounded(3 * k).draw(dark);
            Circle{at(160, 90), 8 * k}.draw(dark);
            Circle{at(236, 108), 18 * k}.draw(hex6(0x1FA36B));
            Circle{at(205, 125), 10 * k}.draw(hex6(0xD7263D));
            Circle{at(266, 94), 11 * k}.draw(hex6(0xC9CED6));
            Circle{at(230, 78), 11 * k}.draw(hex6(0xC9CED6));
            Circle{at(222, 152), 18 * k}.draw(dark);
            Circle{at(222, 152), 11 * k}.draw(hex6(0xF2C230));
            // Its markings.
            mark(U"L", at(80, 28), 12, on_dark);
            mark(U"R", at(240, 28), 12, on_dark);
            mark(U"Z", at(240, 48), 10, ColorF{1, 1, 1});
            mark(U"A", at(236, 108), 15, ColorF{1, 1, 1});
            mark(U"B", at(205, 125), 10, ColorF{1, 1, 1});
            mark(U"X", at(266, 94), 10, hex6(0x3A3440));
            mark(U"Y", at(230, 78), 10, hex6(0x3A3440));
            mark(U"C", at(222, 152), 10, hex6(0x6B5310));
            mark(tr(Str::LegendStart), at(160, 106), 8, with_alpha(t.ink_muted, 0.9));
            draw_control_light(rect(40, 14, 80, 26), 12 * k, lit(Control::L));
            draw_control_light(rect(200, 14, 80, 26), 12 * k, lit(Control::R));
            draw_control_light(rect(206, 40, 68, 16), 6 * k, lit(Control::Z));
            draw_control_light(at(80, 85), 24 * k, lit(Control::Stick));
            draw_control_light(RectF{Arg::center = at(96, 146), 40 * k, 40 * k}, 4 * k, lit(Control::Dpad));
            draw_control_light(at(160, 90), 8 * k, lit(Control::Start));
            draw_control_light(at(236, 108), 18 * k, lit(Control::A));
            draw_control_light(at(205, 125), 10 * k, lit(Control::B));
            draw_control_light(at(266, 94), 11 * k, lit(Control::X));
            draw_control_light(at(230, 78), 11 * k, lit(Control::Y));
            draw_control_light(at(222, 152), 18 * k, lit(Control::CStick));
            // Full: R's cap above its trigger and Y's left of its button, clear of Z's.
            put(Control::L, at(80, 14), edge);
            put(Control::R, at(240, 14), edge);
            put(Control::Z, at(240, 50), hex6(0x6A4FD8));
            put(Control::Stick, at(80, 85), edge);
            put(Control::Dpad, at(96, 146), edge);
            put(Control::Start, at(160, 90), edge);
            put(Control::A, at(236, 108), hex6(0x1FA36B));
            put(Control::B, at(205, 125), hex6(0xD7263D));
            put(Control::X, at(266, 94), edge);
            put(Control::Y, at(201, 78), edge); // clear of Start's cap on its left and Z's above
            put(Control::CStick, at(222, 152), hex6(0xC9A21E));
        }
        if (full) {
            // Its caption: whose names the caps show.
            const String caption = pad ? tr(Str::ControlsController) : tr(Str::ControlsKeyboard);
            text_center(caption, std::max(12.0, 15 * k / g_ui.u), at(160, 216), t.ink_muted);
            std::vector<app::CapBox> boxes;
            for (const Placed& p : placed) boxes.push_back(box(p.r));
            std::vector<app::CapBox> keep_off{box(tv_rect)};
            if (gba_body.w > 0) keep_off.push_back(box(gba_body));
            std::string why;
            const bool fits = app::caps_fit(boxes, app::CapBox{place.x - ch, place.y, place.w + 2 * ch, place.h}, keep_off, &why);
            if (fits)
                for (const Placed& p : placed) draw_cap(p.r, p.text, ch, p.edge);
            bool covers = false;
            for (const Placed& p : placed) covers = covers || (fits && meets_any(p.r, pictures));
            line = std::string(system) + " controller at " + rect_text(rect_of(place)) + ", " + (pad ? "controller" : "keys") + ", caps " +
                   std::to_string(fits ? placed.size() : 0) + " of " + std::to_string((int)ch) + " px" + (fits ? "" : " (" + why + ")") + ": " +
                   describe(caps, pad) + "; " +
                   (covers ? "OVER A GAME PICTURE" : "clear of every game picture");
        } else if (off) {
            line = std::string(system) + " controller at " + rect_text(rect_of(place)) + ", no keys (Off)";
        } else if (legend.fits()) {
            // The legend under the drawing, centred on it, kept in the column left of the TV.
            const double lx = std::clamp(place.x + place.w / 2 - legend.size.x / 2, px(24), std::max(px(24), l.tv.x - px(24) - legend.size.x));
            legend_at = RectF{std::round(lx), std::round(place.y + (kH - 24) * k + px(6)), legend.size.x, legend.size.y};
            draw_legend_block(legend, legend_at.pos, true);
        }
        drawn = true;
        if (!full && !off)
            line = std::string(system) + " controller at " + rect_text(rect_of(place)) + ", " + (pad ? "controller" : "keys") + ", legend " +
                   (legend_at.w > 0 ? "under it at " + rect_text(legend_at) : std::string("in no place (no room left of the TV)")) + ": " +
                   app::legend_text(pairs) + "; " +
                   (legend_at.w > 0 && (meets_any(legend_at, pictures) || meets(legend_at, tv_rect)) ? "OVER A GAME PICTURE"
                                                                                                      : "clear of every game picture");
    }
    if (!drawn) line = std::string(system) + " controller: no room left of the TV";

    // --- a GameCube's Game Boy Advance: its own keys (or the controller's buttons), beside its screen
    if (gc && !off && gba_body.w > 0 && h.gba_screen.w > 0) {
        const std::vector<ControlCap> keys = controls_of(h, app::ControlSet::GameCubeGba);
        // The page right of the TV (where the Game Boy Advance is), or the TV's screen in the last case: never.
        const double right = l.tv.x + l.tv.w;
        const app::StageRect area = gba_body.x >= right ? app::StageRect{right + px(8), px(124), W - right - px(16), floor - px(124)}
                                                        : app::StageRect{px(8), l.tv.y + l.tv.h + px(4), W - px(16), floor - (l.tv.y + l.tv.h) - px(4)};
        std::vector<app::StageRect> avoid{stage_keep_clear(), stage_rect(tv_rect), stage_rect(h.gba_screen)};
        RectF r_at{0, 0, 0, 0};
        std::string what;
        if (full) {
            std::vector<std::pair<String, String>> rows;
            for (const ControlCap& c : keys) rows.push_back({control_label(c.control), cap_label(c, m_controls_pad)});
            const Legend lg = make_legend(rows, 2, 20); // under the shell's own "Game Boy Advance" label
            const Vec2 sz = lg.size();
            const app::StageRect r = app::card_beside(stage_rect(gba_body), sz.x, sz.y, area, px(10), avoid, {}, true);
            if (r.w > 0) {
                r_at = rect_of(r);
                draw_legend(lg, r_at);
            }
            what = describe(keys, m_controls_pad);
        } else {
            const std::vector<app::LegendPair> gba_pairs = legend_of(h, app::ControlSet::GameCubeGba);
            const LegendBlock lb = measure_legend(String{}, gba_pairs, std::max(gba_body.w, std::min(area.w, px(320))));
            const app::StageRect r = lb.fits() ? app::card_beside(stage_rect(gba_body), lb.size.x, lb.size.y, area, px(8), avoid, {}, true)
                                               : app::StageRect{};
            if (r.w > 0) {
                r_at = rect_of(r);
                draw_legend_block(lb, r_at.pos, true);
            }
            what = app::legend_text(gba_pairs);
        }
        if (r_at.w > 0) {
            const bool covers = meets_any(r_at, pictures);
            line += std::string("; Game Boy Advance keys at ") + rect_text(r_at) + ": " + what + "; " +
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
