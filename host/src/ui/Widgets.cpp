#include "Widgets.hpp"

#include "app/Stage.hpp"

#include "../platform/Win32Util.hpp"
#include "../platform/Log.hpp"
#include "Strings.hpp"

#include <unordered_map>

namespace pv::ui {

Ui g_ui;

void Ui::play(Sfx s, double volume) const {
    size_t i = (size_t)s;
    if (!sounds || i >= sfx.size() || sfx[i].isEmpty()) return;
    sfx[i].playOneShot(ui_volume * volume);
}

ColorF with_alpha(const ColorF& c, double a) { return ColorF{c.r, c.g, c.b, c.a * a}; }

// Kosugi Maru follows the Japanese font convention of drawing U+005C as a yen
// sign, so a Windows path would read D:¥games. On screen a backslash is drawn as
// U+2216, which Kosugi Maru lacks and the M+ fallback draws as a true
// backslash. Only the drawing changes: text that is copied keeps U+005C.
namespace {
DrawableText glyphs(const String& s) {
    if (!s.contains(U'\\')) return g_ui.font()(s);
    return g_ui.font()(s.replaced(U'\\', U'\u2216'));
}
} // namespace

RectF text(const String& s, double size, const Vec2& top_left, const ColorF& color) {
    return glyphs(s).draw(px(size), top_left, color);
}
RectF text_center(const String& s, double size, const Vec2& center, const ColorF& color) {
    return glyphs(s).drawAt(px(size), center, color);
}
RectF text_left_center(const String& s, double size, const Vec2& lc, const ColorF& color) {
    return glyphs(s).draw(px(size), Arg::leftCenter = lc, color);
}
RectF text_right_center(const String& s, double size, const Vec2& rc, const ColorF& color) {
    return glyphs(s).draw(px(size), Arg::rightCenter = rc, color);
}
double text_width(const String& s, double size) { return glyphs(s).region(px(size)).w; }

RectF text_fit(const String& s, double size, double min_size, const Vec2& lc, double max_width, const ColorF& color) {
    double sz = size;
    while (sz > min_size && text_width(s, sz) > max_width) sz = std::max(min_size, sz * 0.94);
    if (text_width(s, sz) <= max_width) return text_left_center(s, sz, lc, color);
    String t = s;
    while (!t.isEmpty() && text_width(t + U"…", sz) > max_width) t.pop_back();
    return text_left_center(t + U"…", sz, lc, color);
}

// Wraps at spaces (English text must not break inside a word); a word wider
// than the box, such as a long path, is broken between characters.
namespace {

Array<String> wrap_lines(const String& s, double size, double width) {
    Array<String> lines;
    for (const String& para : s.split(U'\n')) {
        String line;
        for (const String& word : para.split(U' ')) {
            const String trial = line.isEmpty() ? word : line + U" " + word;
            if (text_width(trial, size) <= width) {
                line = trial;
                continue;
            }
            if (!line.isEmpty()) lines << line;
            line.clear();
            for (char32 ch : word) {
                if (!line.isEmpty() && text_width(line + ch, size) > width) {
                    lines << line;
                    line.clear();
                }
                line.push_back(ch);
            }
        }
        lines << line;
    }
    return lines;
}

} // namespace

double text_box_height(const String& s, double size, double width) {
    return g_ui.font().height(px(size)) * (double)std::max<size_t>(1, wrap_lines(s, size, width).size());
}

double dialog_lines_height(const std::vector<DialogLine>& lines, double w) {
    double h = 0;
    for (const DialogLine& l : lines) h += px(l.gap_before) + text_box_height(l.text, l.size, w);
    return h;
}

void draw_dialog_lines(const std::vector<DialogLine>& lines, double x, double y, double w, double bottom) {
    for (const DialogLine& l : lines) {
        y += px(l.gap_before);
        const double h = std::min(text_box_height(l.text, l.size, w), bottom - y);
        if (h < g_ui.font().height(px(l.size))) break; // not even one row fits above the buttons
        text_box(l.text, l.size, RectF{x, y, w, h + px(2)}, l.color);
        y += h;
    }
}

RectF dialog_card(double width, const std::vector<DialogLine>& lines, double W, double H) {
    // As tall as its lines need, but never taller than the page (its buttons stay on it).
    const double wanted = px(128) + px(26) + dialog_lines_height(lines, px(width - 80)) + px(28 + 68 + 32);
    const app::StageRect r = app::dialog_card_rect(px(width), wanted, W, H, px(16), px(128 + 26 + 28 + 68 + 32));
    return RectF{r.x, r.y, r.w, r.h};
}

void text_box(const String& s, double size, const RectF& area, const ColorF& color) {
    const double line_h = g_ui.font().height(px(size));
    const Array<String> lines = wrap_lines(s, size, area.w);
    const size_t max_lines = std::max<size_t>(1, (size_t)(area.h / line_h));
    for (size_t i = 0; i < lines.size() && i < max_lines; i++) {
        String l = lines[i];
        if (i + 1 == max_lines && lines.size() > max_lines) {
            while (!l.isEmpty() && text_width(l + U"…", size) > area.w) l.pop_back();
            l += U"…";
        }
        glyphs(l).draw(px(size), Vec2{area.x, area.y + i * line_h}, color);
    }
}

void draw_texture_pattern(const RectF& area, const ColorF& stroke) {
    if (stroke.a <= 0) return;
    const ScopedRenderStates2D rs{RasterizerState::SolidCullNoneScissor};
    const Rect old = Graphics2D::GetScissorRect();
    Graphics2D::SetScissorRect(area.asRect());
    const double tile = px(72), w = px(1.5);
    for (double y = area.y; y < area.y + area.h; y += tile) {
        for (double x = area.x; x < area.x + area.w; x += tile) {
            const Vec2 c{x + tile / 2, y + tile / 2};
            Circle{c, px(17)}.drawFrame(w, stroke);
            Circle{c, px(5)}.drawFrame(w, stroke);
            Line{c.x - px(17), c.y, c.x - px(5), c.y}.draw(w, stroke);
            Line{c.x + px(5), c.y, c.x + px(17), c.y}.draw(w, stroke);
        }
    }
    Graphics2D::SetScissorRect(old);
}

// The window background: the colour and the Poké Ball pattern, some 30,000 triangles at a large
// window size. Drawn anew in every frame (once for the window, once for the page layer) they
// left the engine's 2D batching in a state where the first glyphs of labels drawn later in the
// frame, after shapes, came out as solid boxes in the text colour. It is drawn once into a
// picture instead, and again only when the size, the scale or the colours change.
void draw_background(const RectF& area) {
    const Size size{(int)std::ceil(area.w), (int)std::ceil(area.h)};
    if (size.x <= 0 || size.y <= 0) return;
    auto& b = g_ui.background;
    if (!b || b->picture.size() != size || b->u != g_ui.u || b->bg != T().bg || b->stroke != T().texture) {
        if (!b || b->picture.size() != size) {
            b = std::make_unique<Ui::BackgroundPicture>();
            b->picture = MSRenderTexture{size};
        }
        b->u = g_ui.u;
        b->bg = T().bg;
        b->stroke = T().texture;
        {
            const ScopedRenderTarget2D target{b->picture.clear(T().bg)};
            const Transformer2D origin{Mat3x2::Identity(), TransformCursor::No, Transformer2D::Target::SetLocal};
            draw_texture_pattern(RectF{size}, T().texture);
        }
        Graphics2D::Flush();
        b->picture.resolve();
    }
    b->picture.draw(area.pos);
}

void selection_ring(const RoundRect& r) {
    RoundRect ring{r.rect.stretched(px(3)), r.r + px(3)};
    r.drawFrame(0, px(3), T().focus);
    ring.drawFrame(0, px(1), T().focus_edge);
}

void focus_ring(const RoundRect& r) {
    if (g_ui.focus_visible) selection_ring(r);
}

void focus_ring_circle(const Circle& c) {
    if (!g_ui.focus_visible) return;
    c.drawFrame(0, px(3), T().focus);
    Circle{c.center, c.r + px(3)}.drawFrame(0, px(1), T().focus_edge);
}

void soft_shadow(const RoundRect& r, double blur, double offset_y, const ColorF& color) {
    r.drawShadow(Vec2{0, px(offset_y)}, px(blur), 0, color);
}

bool hovered(const RectF& r) { return !g_ui.mouse_consumed && r.mouseOver(); }

namespace {

struct FeelState {
    motion::Fade hover, press;
    uint64 frame = 0;
};
std::unordered_map<uint64, FeelState> g_feel; // per clickable, while it is drawn
Array<RectF> g_clickables_now, g_clickables_last; // asked about this frame, and in the last one
bool g_record_clickables = false;

} // namespace

void begin_frame_input() {
    ix::RawPointer raw{MouseL.down(), MouseL.pressed(), MouseL.up()};
    platform::take_left_button_messages(&raw.message_downs, &raw.message_ups);
    raw.device_held = platform::left_button_down_now();
    g_ui.pointer = g_ui.pointer_tracker.step(raw);
    if (g_ui.test_pointer) g_ui.pointer = *std::exchange(g_ui.test_pointer, std::nullopt);
    if (g_ui.pointer_tracker.filled_in())
        PV_LOG("left button: a press the engine did not report (%d down and %d up messages, engine %s, window %s)",
               raw.message_downs, raw.message_ups, raw.held ? "held" : "not held",
               Window::GetState().focused ? "focused" : "not focused");
    g_ui.press.begin_frame(g_ui.pointer);
    const bool keys = KeyUp.down() || KeyDown.down() || KeyLeft.down() || KeyRight.down() || KeyTab.down() ||
                      KeyEnter.down() || KeySpace.down() || KeyEscape.down() || KeyPageUp.down() ||
                      KeyPageDown.down() || KeyHome.down() || KeyEnd.down();
    // The pointer moved on the screen (a window that moves or resizes under a still mouse is no move).
    static long last_x = 0, last_y = 0;
    static bool known = false;
    long x = 0, y = 0;
    const bool now_known = platform::cursor_on_screen(&x, &y);
    const bool moved = known && now_known && (x != last_x || y != last_y);
    known = now_known;
    last_x = x, last_y = y;
    g_ui.hint_device = app::nav::hint_device(g_ui.hint_device, keys, g_ui.pad_nav != 0, g_ui.pad_last_kind);
    g_ui.pad_last = g_ui.hint_device != app::nav::HintDevice::Keys;
    if (keys || g_ui.pad_nav) g_ui.focus_visible = true;
    else if (mouse_down() || MouseR.down() || moved) g_ui.focus_visible = false;
    g_ui.tip = {}; // offered again by this frame's controls
    g_clickables_last.swap(g_clickables_now);
    g_clickables_now.clear();
    // Forget the clickables that were not drawn lately.
    const uint64 now = Scene::FrameCount();
    std::erase_if(g_feel, [&](const auto& kv) { return kv.second.frame + 2 < now; });
}

uint64 key_of(const RectF& r) {
    // Clickables keep their place while pressed; whole pixels tell them apart.
    auto q = [](double v) { return (uint64)(uint16)(int)std::lround(v); };
    const uint64 k = q(r.x) | q(r.y) << 16 | q(r.w) << 32 | q(r.h) << 48;
    return k ? k : 1;
}

Feel feel(uint64 key, bool over, bool enabled) {
    const bool may = enabled && !g_ui.mouse_consumed && over;
    const ix::PressResult pr = g_ui.press.query(key, may);
    Feel f;
    f.over = may && (!g_ui.press.busy() || g_ui.press.owner() == key);
    f.held = pr.held;
    f.fired = pr.fired;
    FeelState& st = g_feel[key];
    const uint64 now = Scene::FrameCount();
    if (st.frame != now) { // asked twice in a frame: eased once
        st.frame = now;
        st.hover.step(f.over, g_ui.dt, motion::fade_time(motion::kHoverIn, g_ui.animations),
                      motion::fade_time(motion::kHoverOut, g_ui.animations));
        st.press.step(f.held, g_ui.dt, motion::move_time(motion::kPress, g_ui.animations),
                      motion::move_time(motion::kPress, g_ui.animations));
    }
    f.hover = st.hover.eased();
    f.press = st.press.eased();
    return f;
}

void record_clickables(bool on) {
    g_record_clickables = on;
    if (!on) g_clickables_now.clear(), g_clickables_last.clear();
}

void note_clickable(const RectF& r) {
    if (!g_record_clickables) return;
    // Its bounding box on the page, through any rotation or scale in force.
    const Mat3x2 m = Graphics2D::GetLocalTransform();
    const Vec2 c[4] = {m.transformPoint(r.tl()), m.transformPoint(r.tr()), m.transformPoint(r.br()), m.transformPoint(r.bl())};
    double x0 = c[0].x, y0 = c[0].y, x1 = c[0].x, y1 = c[0].y;
    for (const Vec2& v : c) x0 = Min(x0, v.x), y0 = Min(y0, v.y), x1 = Max(x1, v.x), y1 = Max(y1, v.y);
    const RectF box{x0, y0, x1 - x0, y1 - y0};
    for (const RectF& seen : g_clickables_now)
        if (Abs(seen.x - box.x) < 0.5 && Abs(seen.y - box.y) < 0.5 && Abs(seen.w - box.w) < 0.5 && Abs(seen.h - box.h) < 0.5)
            return; // asked twice in a frame
    g_clickables_now << box;
}

Feel feel(const RectF& r, bool enabled) {
    if (enabled) note_clickable(r);
    return feel(key_of(r), r.mouseOver(), enabled);
}
const Array<RectF>& clickables_last_frame() { return g_clickables_last; }
bool clicked(const RectF& r) { return feel(r).fired; }
bool held_now(const RectF& r) {
    return g_ui.press.busy() && g_ui.press.owner() == key_of(r) && mouse_held() && r.mouseOver();
}

void ScrollArea::update(const RectF& view, double max, Axis axis, double step, bool live) {
    s.set_max(max);
    s.frame(g_ui.dt, g_ui.animations);
    const Vec2 c = Cursor::PosF();
    const double pos = (axis == Axis::X ? c.x : c.y) / g_ui.u;
    const bool over = live && !g_ui.mouse_consumed && view.mouseOver();
    const ix::Pointer p = live && thumb_grab < 0 ? ix::Pointer{mouse_down(), mouse_held(), mouse_up()} : ix::Pointer{};
    // 6 px of pointer travel at 100 % Windows scaling, in reference pixels.
    const double threshold = scroll::kDragThreshold * std::max(1.0, Window::GetState().scaling) / g_ui.u;
    s.pointer(p, pos, over && !g_ui.press.busy(), threshold, g_ui.animations, &g_ui.press);
    if (!over || s.held()) return;
    if (const double w = Mouse::Wheel(); w != 0) s.wheel(w, step, g_ui.animations);
    // A touchpad's sideways scroll moves a row with the fingers.
    if (const double h = Mouse::WheelH(); h != 0 && axis == Axis::X) s.nudge(h * 120 / g_ui.u);
}

void scrollbar(const RectF& track, ScrollArea& a, double view_len, bool live) {
    const Theme& t = T();
    const double max = a.s.max();
    if (max <= 0) {
        a.thumb_grab = -1;
        return;
    }
    track.rounded(track.w / 2).draw(t.surface_alt);
    const double len = track.h / g_ui.u;
    const scroll::Thumb th = scroll::thumb(len, view_len, max, std::clamp(a.offset(), 0.0, max));
    const RectF thumb_r{track.x, track.y + px(th.pos), track.w, px(th.len)};
    const double y = Cursor::PosF().y / g_ui.u;
    const Feel f = feel(thumb_r.stretched(px(6), 0), live && a.thumb_grab < 0 && !a.s.held());
    if (live && f.held && mouse_down()) a.thumb_grab = y - th.pos; // taken
    if (a.thumb_grab >= 0) {
        if (!mouse_held() || !live) a.thumb_grab = -1;
        else a.s.jump(scroll::offset_for_thumb(y - a.thumb_grab, len, view_len, max));
    } else if (live && !g_ui.mouse_consumed && mouse_down() && !g_ui.press.busy() && track.stretched(px(6), 0).mouseOver()) {
        // A press on the track pages towards it.
        const double page = view_len * 0.9;
        a.s.scroll_to(a.s.settled() + (y < track.y / g_ui.u + th.pos ? -page : page), g_ui.animations);
    }
    const double level = a.thumb_grab >= 0 ? 1.0 : f.hover;
    thumb_r.rounded(track.w / 2).draw(with_alpha(t.ink_muted, 0.45 + 0.20 * level));
    if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
}

void edge_fades(const RectF& view, Axis axis, double offset, double max, const ColorF& color) {
    const double w = px(48);
    const double a0 = clamp01(offset / 48), a1 = clamp01((max - offset) / 48);
    const ColorF clear = with_alpha(color, 0.0);
    if (axis == Axis::X) {
        if (a0 > 0) RectF{view.x, view.y, w, view.h}.draw(Arg::left = with_alpha(color, a0), Arg::right = clear);
        if (a1 > 0) RectF{view.x + view.w - w, view.y, w, view.h}.draw(Arg::left = clear, Arg::right = with_alpha(color, a1));
    } else {
        if (a0 > 0) RectF{view.x, view.y, view.w, w}.draw(Arg::top = with_alpha(color, a0), Arg::bottom = clear);
        if (a1 > 0) RectF{view.x, view.y + view.h - w, view.w, w}.draw(Arg::top = clear, Arg::bottom = with_alpha(color, a1));
    }
}

void draw_hover(const RoundRect& rr, const Feel& f, bool filled) {
    if (f.hover <= 0) return;
    const Theme& t = T();
    rr.draw(t.dark || filled ? ColorF{1, 0.10 * f.hover} : with_alpha(t.ink, 0.05 * f.hover));
}

void draw_pressed(const RoundRect& rr, const Feel& f) {
    if (f.press <= 0) return;
    const Theme& t = T();
    rr.draw(t.dark ? ColorF{0, motion::kPressDarkenDark * f.press} : with_alpha(t.ink, motion::kPressDarken * f.press));
}

Mat3x2 press_squeeze(const Feel& f, const Vec2& center) {
    return Mat3x2::Scale(1.0 - (1.0 - motion::kPressScale) * f.press, center);
}

double pill_width(const String& label, double font_size, double padding_x) {
    return text_width(label, font_size) + px(padding_x) * 2;
}

bool pill_button(const RectF& r, const String& label, ButtonKind kind, bool focused, bool enabled, double font_size) {
    const Theme& t = T();
    RoundRect rr = r.rounded(r.h / 2);
    const Feel f = feel(r, enabled);
    if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
    const Transformer2D squeeze{press_squeeze(f, r.center())};
    double a = enabled ? 1.0 : 0.45;
    ColorF fg;
    switch (kind) {
    case ButtonKind::Primary:
        rr.draw(with_alpha(t.accent, a));
        fg = t.accent_ink;
        break;
    case ButtonKind::Secondary:
        rr.draw(with_alpha(t.surface, a));
        rr.drawFrame(px(2), 0, with_alpha(t.ink, 0.20 * a));
        fg = t.ink;
        break;
    case ButtonKind::Danger:
        rr.drawFrame(px(2), 0, with_alpha(t.danger, 0.45 * a));
        fg = t.danger;
        break;
    case ButtonKind::DangerFilled:
        rr.draw(with_alpha(t.danger_fill, a));
        fg = t.danger_ink;
        break;
    }
    draw_feel(rr, f, kind == ButtonKind::Primary || kind == ButtonKind::DangerFilled);
    text_center(label, font_size, r.center(), with_alpha(fg, a));
    if (focused) focus_ring(rr);
    return f.fired;
}

void ball_icon(const Vec2& c, double r, const ColorF& top) {
    const double o = std::max(1.0, r * 0.13);
    Circle{c, r}.draw(ball::white);
    Circle{c, r}.drawPie(-90_deg, 180_deg, top);
    RectF{c.x - r + o * 0.5, c.y - r * 0.12, 2 * r - o, r * 0.24}.draw(ball::outline);
    Circle{c, r}.drawFrame(o, 0, ball::outline);
    Circle{c, r * 0.34}.draw(ball::white).drawFrame(o, 0, ball::outline);
}

void ultra_ball_icon(const Vec2& c, double r) {
    const ColorF y = hex6(0xF5C518);
    const double o = std::max(1.0, r * 0.13);
    Circle{c, r}.draw(ball::white);
    Circle{c, r}.drawPie(-90_deg, 180_deg, ball::outline);
    RectF{c.x - r * 0.62, c.y - r * 0.80, r * 0.26, r * 0.62}.rounded(r * 0.08).draw(y);
    RectF{c.x + r * 0.36, c.y - r * 0.80, r * 0.26, r * 0.62}.rounded(r * 0.08).draw(y);
    RectF{c.x - r + o * 0.5, c.y - r * 0.12, 2 * r - o, r * 0.24}.draw(ball::outline);
    Circle{c, r}.drawFrame(o, 0, ball::outline);
    Circle{c, r * 0.34}.draw(ball::white).drawFrame(o, 0, ball::outline);
}

void h_bar(const RectF& a) {
    const ColorF c = T().h_bar;
    if (c.a <= 0) return;
    RectF{a.x, a.y, px(16), a.h}.rounded(px(6)).draw(c);
    RectF{a.x + a.w - px(16), a.y, px(16), a.h}.rounded(px(6)).draw(c);
    RectF{a.x, a.center().y - px(3), a.w, px(6)}.draw(c);
}

RectF card_with_header(const RectF& card, const String& kicker, const String& title, const ColorF& ball_color,
                       double header_h) {
    const Theme& t = T();
    RoundRect body = card.rounded(px(24));
    body.drawShadow(Vec2{0, px(12)}, px(40), 0, t.shadow);
    body.draw(t.surface);
    RectF band{card.x, card.y, card.w, px(header_h)};
    band.rounded(px(24), px(24), 0, 0).draw(t.band);
    draw_texture_pattern(RectF{band.x + px(24), band.y, band.w - px(48), band.h}, t.band_texture);
    const Vec2 bc{band.x + px(32 + 28), band.center().y};
    ball_icon(bc, px(28), ball_color);
    const double tx = band.x + px(32 + 56 + 20);
    const double right_pad = t.h_bar.a > 0 ? px(110) : px(32);
    text_fit(kicker, 19, 15, Vec2{tx, band.center().y - px(22)}, band.x + band.w - right_pad - tx, t.band_muted);
    text_fit(title, 36, 24, Vec2{tx, band.center().y + px(14)}, band.x + band.w - right_pad - tx, t.band_ink);
    if (t.h_bar.a > 0) h_bar(RectF{band.x + band.w - px(32 + 56), band.y + px(26), px(56), band.h - px(52)});
    return RectF{card.x, card.y + band.h, card.w, card.h - band.h};
}

double cart_ref_w(const CartArt& art, bool small) {
    return small ? (art.gba ? 112 : art.n64 ? 119 : 92) : (art.gba ? 340 : art.n64 ? 360 : 280);
}
double cart_ref_h(const CartArt& art, bool small) {
    return small ? (art.gba ? 82 : art.n64 ? 99 : 106) : (art.gba ? 250 : art.n64 ? 300 : 320);
}

namespace {
// A Game Boy Advance cartridge: wider than tall, grey plastic, a shallow notch in the middle of
// the top edge and a grip of short ridges beside it; the label fills most of the front.
void draw_gba_cartridge(const RectF& r, const CartArt& art, bool small) {
    const Theme& t = T();
    const double s = r.w / cart_ref_w(art, small);
    const double rt = (small ? 7 : 20) * s, rb = (small ? 4 : 12) * s;
    RoundRect{r, rt}.drawShadow(Vec2{0, (small ? 4 : 10) * s}, (small ? 10 : 22) * s, 0, t.shadow);
    const Polygon shell = r.rounded(rt, rt, rb, rb);
    shell.draw(t.cart_gba);
    // The notch along the top, and ridges on both sides of it.
    const double nw = (small ? 30 : 92) * s, nh = (small ? 4 : 12) * s;
    RectF{r.center().x - nw / 2, r.y, nw, nh}.rounded(0, 0, nh * 0.8, nh * 0.8).draw(hex(0x0000002A));
    const ColorF ridge = hex(0xFFFFFF1F);
    for (int side = 0; side < 2; side++)
        for (int i = 0; i < 4; i++) {
            const double gx = side == 0 ? r.center().x - nw / 2 - (10 + i * 9) * s * (small ? 0.4 : 1)
                                        : r.center().x + nw / 2 + (6 + i * 9) * s * (small ? 0.4 : 1);
            RectF{gx, r.y + (small ? 3 : 8) * s, (small ? 1.5 : 3) * s, (small ? 4 : 12) * s}.draw(ridge);
        }
    RectF{r.x + rb, r.y + r.h - 5 * s, r.w - 2 * rb, 5 * s}.draw(hex(0x3A2A3114));
    shell.drawFrame(2 * s, hex(0x3A2A3130));

    const RectF label = small ? RectF{r.x + 7 * s, r.y + 12 * s, r.w - 14 * s, 62 * s}
                              : RectF{r.x + 20 * s, r.y + 36 * s, r.w - 40 * s, 192 * s};
    const double lr = (small ? 5 : 12) * s;
    const double head_h = (small ? 34 : 70) * s;
    const RoundRect lab{label, lr};
    lab.draw(ball::white);
    RectF{label.x, label.y, label.w, head_h}.rounded(lr, lr, 0, 0).draw(game_color(art.game_id));
    lab.drawFrame(1 * s, 0, hex(0x3A2A311F));
    const ColorF hink = game_label_ink(art.game_id);
    if (small) {
        // At the Game Boy cart's small size, or the band alone when the name does not fit.
        const String name = art.name.uppercased();
        if (text_width(name, 13 * s / g_ui.u) <= label.w - 12 * s)
            text_center(name, 13 * s / g_ui.u, Vec2{label.center().x, label.y + head_h / 2}, hink);
        return;
    }
    const String head = art.kicker.isEmpty() ? art.name : art.kicker + U" " + art.name;
    const double fs = 28 * s / g_ui.u;
    text_fit(head, fs, fs * 0.7, Vec2{label.x + 14 * s, label.y + head_h / 2}, label.w - 28 * s, hink);
    const double by = label.y + head_h + 10 * s;
    if (!art.line1.isEmpty())
        text_fit(art.line1, 20 * s / g_ui.u, 15 * s / g_ui.u, Vec2{label.x + 14 * s, by + 14 * s}, label.w - 28 * s,
                 label_body_ink);
    if (!art.line2.isEmpty())
        text_fit(art.line2, 20 * s / g_ui.u, 15 * s / g_ui.u, Vec2{label.x + 14 * s, by + 42 * s}, label.w - 28 * s,
                 label_body_muted);
}
} // namespace

void draw_cartridge(const RectF& r, const CartArt& art, bool small) {
    if (art.gba) return draw_gba_cartridge(r, art, small);
    const Theme& t = T();
    // Reference geometry (shelf: 280x320 GB, 360x300 N64; top row: 92x106 GB, 119x99 N64).
    const double ref_w = small ? (art.n64 ? 119 : 92) : (art.n64 ? 360 : 280);
    const double s = r.w / ref_w;
    const double rt = (small ? 6 : 18) * s, rb = (small ? 4 : 12) * s;
    const double rg = (small ? (art.n64 ? 9 : 11) : (art.n64 ? 26 : 34)) * s;
    const RectF label = small ? (art.n64 ? RectF{r.x + 7 * s, r.y + 14 * s, 105 * s, 78 * s}
                                         : RectF{r.x + 7 * s, r.y + 16 * s, 78 * s, 83 * s})
                              : (art.n64 ? RectF{r.x + 22 * s, r.y + 42 * s, 316 * s, 236 * s}
                                         : RectF{r.x + 22 * s, r.y + 50 * s, 236 * s, 248 * s});
    const double lr = (small ? 6 : 14) * s;
    const double head_h = (small ? (art.n64 ? 48 : 51) : 86) * s;

    RoundRect{r, rt}.drawShadow(Vec2{0, (small ? 4 : 10) * s}, (small ? 10 : 22) * s, 0, t.shadow);
    const Polygon shell = r.rounded(rt, rt, rb, rb);
    const ColorF plastic = art.n64 ? t.cart_n64 : t.cart_gb;
    shell.draw(plastic);
    // Ridged grip along the top.
    const ColorF ridge = art.n64 ? ColorF{1, 0.10} : hex(0x3A2A311A);
    for (double y = r.y + 8 * s; y + 3 * s <= r.y + 8 * s + (rg - 12 * s) + 0.01; y += 9 * s)
        RectF{r.x + rt * 0.6, y, r.w - rt * 1.2, 3 * s}.draw(ridge);
    RectF{r.x + rb, r.y + r.h - 6 * s, r.w - 2 * rb, 6 * s}.draw(hex(0x3A2A3114));
    shell.drawFrame(2 * s, hex(0x3A2A3124));

    // Label: white body, game-coloured header.
    const RoundRect lab{label, lr};
    lab.draw(ball::white);
    RectF{label.x, label.y, label.w, head_h}.rounded(lr, lr, 0, 0).draw(game_color(art.game_id));
    lab.drawFrame(1 * s, 0, hex(0x3A2A311F));
    const ColorF hink = game_label_ink(art.game_id);
    if (small) {
        text_center(art.name.uppercased(), 13 * s / g_ui.u, Vec2{label.center().x, label.y + head_h / 2}, hink);
        return;
    }
    const String head = art.kicker.isEmpty() ? art.name : art.kicker + U" " + art.name;
    // Sizes are in reference px; convert the cart's own scale into font size.
    const double fs = 28 * s / g_ui.u;
    text_fit(head, fs, fs * 0.7, Vec2{label.x + 14 * s, label.y + head_h / 2}, label.w - 28 * s, hink);
    const double by = label.y + head_h + 12 * s;
    if (!art.line1.isEmpty())
        text_fit(art.line1, 20 * s / g_ui.u, 15 * s / g_ui.u, Vec2{label.x + 14 * s, by + 14 * s}, label.w - 28 * s,
                 label_body_ink);
    if (!art.line2.isEmpty())
        text_fit(art.line2, 20 * s / g_ui.u, 15 * s / g_ui.u, Vec2{label.x + 14 * s, by + 42 * s}, label.w - 28 * s,
                 label_body_muted);
}

bool toggle_switch(const RectF& r, bool on, bool focused) {
    const Theme& t = T();
    RoundRect rr = r.rounded(r.h / 2);
    const Feel f = feel(r);
    const Transformer2D squeeze{press_squeeze(f, r.center())};
    rr.draw(on ? t.accent : with_alpha(t.ink, 0.22));
    draw_feel(rr, f, true);
    const double kr = r.h / 2 - px(4);
    const double kx = on ? r.x + r.w - r.h / 2 : r.x + r.h / 2;
    Circle{kx, r.center().y, kr}.draw(on ? t.accent_ink : t.surface);
    if (focused) focus_ring(rr);
    if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
    return f.fired;
}

bool slider(const RectF& r, int& value, bool focused, bool& dragging) {
    const Theme& t = T();
    const double track_h = px(8);
    RectF track{r.x, r.center().y - track_h / 2, r.w, track_h};
    track.rounded(track_h / 2).draw(with_alpha(t.ink, 0.15));
    RectF{track.x, track.y, track.w * value / 100.0, track_h}.rounded(track_h / 2).draw(t.accent);
    const Circle knob{track.x + track.w * value / 100.0, r.center().y, px(14)};
    knob.drawShadow(Vec2{0, px(2)}, px(6), 0, t.shadow);
    knob.draw(t.surface).drawFrame(px(2), 0, with_alpha(t.ink, 0.25));
    if (focused) focus_ring_circle(knob);
    RectF hit = r.stretched(px(6), px(10));
    if (hovered(hit)) Cursor::RequestStyle(CursorStyle::Hand);
    if (!g_ui.mouse_consumed && hit.leftClicked()) dragging = true;
    if (dragging && !mouse_held()) dragging = false;
    if (dragging) {
        int v = (int)Math::Round(clamp01((Cursor::PosF().x - track.x) / track.w) * 100.0);
        if (v != value) {
            value = v;
            return true;
        }
    }
    return false;
}

bool chip(const RectF& r, const String& label, bool active, bool focused) {
    const Theme& t = T();
    RoundRect rr = r.rounded(r.h / 2);
    const Feel f = feel(r);
    const Transformer2D squeeze{press_squeeze(f, r.center())};
    rr.draw(active ? t.band : t.surface_alt);
    draw_feel(rr, f, active);
    text_center(label, 20, r.center(), active ? t.band_ink : t.ink);
    if (focused) focus_ring(rr);
    if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
    return f.fired;
}

RectF pokedex_dock_rect() {
    const double w = px(58), h = px(230);
    return RectF{page_w() - w, page_h() - px(30) - h, w, h};
}

void pokedex_dock(int owned, int total, bool focused) {
    const Theme& t = T();
    const RectF r = pokedex_dock_rect();
    r.drawShadow(Vec2{-px(6), px(8)}, px(22), 0, hex(0x5A1E3240));
    r.rounded(px(26), 0, 0, px(26)).draw(t.dex_body);
    if (held_now(r)) r.rounded(px(26), 0, 0, px(26)).draw(ColorF{0, motion::kPressDarkenDark});
    const Vec2 lc{r.x + px(12 + 18), r.y + px(14 + 18)};
    Circle{lc, px(18 + 5)}.draw(ball::white);
    Circle{lc, px(18)}.draw(t.dex_lens);
    RectF{r.x, r.y + px(66), r.w, px(4)}.draw(hex6(0x2B1F26));
    const String label = U"{} {} / {}"_fmt(tr(Str::Dex), owned, total);
    const double size = std::min(17.0, 17.0 * px(134) / text_width(label, 17)); // "251 / 251" is the longest
    const double line_h = px(17 * 1.2);
    const Vec2 pivot{r.x + px(14) + line_h, r.y + px(82)};
    if (focused) {
        // Open on the right, where the dock meets the window edge.
        const double far = px(8);
        RectF{r.x - px(1.5), r.y - px(1.5), r.w + far, r.h + px(3)}
            .rounded(px(27.5), 0, 0, px(27.5))
            .drawFrame(px(3), t.focus);
        RectF{r.x - px(3.5), r.y - px(3.5), r.w + far, r.h + px(7)}
            .rounded(px(29.5), 0, 0, px(29.5))
            .drawFrame(px(1), t.focus_edge);
    }
    const Transformer2D rot{Mat3x2::Rotate(90_deg, pivot)};
    text(label, size, pivot, ball::white);
}

void toast(const String& message, double alpha, bool top) {
    if (alpha <= 0) return;
    const Theme& t = T();
    const double w = text_width(message, 24) + px(60), h = px(64);
    const RectF r{page_w() / 2.0 - w / 2, top ? px(16) : page_h() - px(110), w, h};
    RoundRect rr = r.rounded(h / 2);
    rr.drawShadow(Vec2{0, px(6)}, px(18), 0, with_alpha(t.shadow, alpha));
    rr.draw(with_alpha(t.toast_bg, alpha));
    text_center(message, 24, r.center(), with_alpha(t.toast_ink, alpha));
}

void cable_icon(const Vec2& c, double k, const ColorF& color) {
    RectF{Arg::center = c, 22 * k, 5 * k}.rounded(2.5 * k).draw(color);
    RectF{Arg::center = c + Vec2{-11 * k, 0}, 8 * k, 13 * k}.rounded(2 * k).draw(color);
    RectF{Arg::center = c + Vec2{11 * k, 0}, 8 * k, 13 * k}.rounded(2 * k).draw(color);
}

RectF link_toast(const String& message, const String& games, double alpha, bool top) {
    if (alpha <= 0) return {};
    const Theme& t = T();
    const double tw = std::max(text_width(message, 24), text_width(games, 20));
    const double w = px(14 + 44 + 14 + 34) + tw, h = px(88);
    const RectF r{page_w() / 2.0 - w / 2, top ? px(16) : page_h() - px(122), w, h};
    RoundRect rr = r.rounded(h / 2);
    rr.drawShadow(Vec2{0, px(6)}, px(18), 0, with_alpha(t.shadow, alpha));
    rr.draw(with_alpha(t.toast_bg, alpha));
    const Vec2 disc{r.x + px(20 + 22), r.center().y};
    Circle{disc, px(22)}.draw(with_alpha(t.toast_link, 0.22 * alpha));
    cable_icon(disc, px(1), with_alpha(t.toast_link, alpha));
    const double x = disc.x + px(22 + 14);
    text_left_center(message, 24, Vec2{x, r.center().y - px(15)}, with_alpha(t.toast_ink, alpha));
    text_left_center(games, 20, Vec2{x, r.center().y + px(17)}, with_alpha(t.toast_muted, alpha));
    return r;
}

RectF unlock_toast(const String& message, const String& detail, double alpha, bool top) {
    if (alpha <= 0) return {};
    const Theme& t = T();
    // As wide as its text, never wider than the page (a long name is shrunk, then cut).
    const double frame = px(14 + 44 + 14 + 34);
    const double tw = std::min(std::max(text_width(message, 24), text_width(detail, 20)), page_w() - px(48) - frame);
    const double w = frame + tw, h = px(88);
    const RectF r{page_w() / 2.0 - w / 2, top ? px(16) : page_h() - px(122), w, h};
    RoundRect rr = r.rounded(h / 2);
    rr.drawShadow(Vec2{0, px(6)}, px(18), 0, with_alpha(t.shadow, alpha));
    rr.draw(with_alpha(t.toast_bg, alpha));
    const Vec2 disc{r.x + px(20 + 22), r.center().y};
    Circle{disc, px(22)}.draw(with_alpha(t.focus, 0.22 * alpha));
    Shape2D::Star(px(14), disc).draw(with_alpha(t.focus, alpha));
    const double x = disc.x + px(22 + 14);
    text_fit(message, 24, 16, Vec2{x, r.center().y - px(15)}, tw, with_alpha(t.toast_ink, alpha));
    text_fit(detail, 20, 14, Vec2{x, r.center().y + px(17)}, tw, with_alpha(t.toast_muted, alpha));
    return r;
}

namespace {

constexpr double kToastActionGap = 18;

double action_pill_w(const String& action) { return pill_width(action, 20, 20); }

} // namespace

RectF action_toast_button(const String& message, const String& action, bool top) {
    const double aw = action_pill_w(action), h = px(64);
    const double w = px(30) + text_width(message, 24) + px(kToastActionGap) + aw + px(12);
    const RectF r{page_w() / 2.0 - w / 2, top ? px(16) : page_h() - px(110), w, h};
    return RectF{r.x + r.w - px(12) - aw, r.y + px(12), aw, h - px(24)};
}

RectF action_toast(const String& message, const String& action, double alpha, bool top, bool focused, const Feel* f) {
    if (alpha <= 0) return {};
    const Theme& t = T();
    const RectF ar = action_toast_button(message, action, top);
    const double h = px(64);
    const double w = px(30) + text_width(message, 24) + px(kToastActionGap) + ar.w + px(12);
    const RectF r{ar.x + ar.w + px(12) - w, ar.y - px(12), w, h};
    RoundRect rr = r.rounded(h / 2);
    rr.drawShadow(Vec2{0, px(6)}, px(18), 0, with_alpha(t.shadow, alpha));
    rr.draw(with_alpha(t.toast_bg, alpha));
    text_left_center(message, 24, Vec2{r.x + px(30), r.center().y}, with_alpha(t.toast_ink, alpha));
    const RoundRect pill = ar.rounded(ar.h / 2);
    pill.drawFrame(px(2), 0, with_alpha(t.toast_ink, 0.55 * alpha));
    if (f) {
        if (f->hover > 0) pill.draw(with_alpha(t.toast_ink, 0.12 * f->hover * alpha));
        if (f->press > 0) pill.draw(with_alpha(t.toast_ink, 0.18 * f->press * alpha));
    }
    text_center(action, 20, ar.center(), with_alpha(t.toast_ink, alpha));
    if (focused) focus_ring(pill);
    return ar;
}

void tooltip_offer(uint64 key, const RectF& anchor, const String& text, bool focused, double delay) {
    if (!key || text.isEmpty()) return;
    // The pointer's control wins over a focused one; otherwise the last offer of the frame.
    if (g_ui.tip.key && !g_ui.tip.focused && focused) return;
    g_ui.tip = {key, anchor, text, focused, delay};
}

bool draw_tooltip(const std::vector<RectF>& avoid) {
    const auto& o = g_ui.tip;
    if (!g_ui.tip_clock.step(o.key, o.focused, g_ui.dt, o.delay)) return false;
    const Theme& t = T();
    const double w = text_width(o.text, 17) + px(28), h = px(17 * 1.3 + 16);
    std::vector<ix::Box> boxes;
    for (const RectF& a : avoid) boxes.push_back({a.x, a.y, a.w, a.h});
    const ix::TipPlace at = ix::place_tooltip({o.anchor.x, o.anchor.y, o.anchor.w, o.anchor.h}, w, h, px(8), page_w(),
                                              page_h(), boxes);
    static String logged;
    if (!at.ok) {
        if (logged != U"none " + o.text) {
            logged = U"none " + o.text;
            PV_LOG("tooltip '%s' not shown: no room clear of the game screens", o.text.toUTF8().c_str());
        }
        return false;
    }
    const RectF r{at.at.x, at.at.y, at.at.w, at.at.h};
    r.rounded(h / 2).drawShadow(Vec2{0, px(4)}, px(12), 0, t.shadow);
    r.rounded(h / 2).draw(t.band);
    text_center(o.text, 17, r.center(), t.band_ink);
    if (logged != o.text) {
        logged = o.text;
        bool covers = false;
        for (const RectF& a : avoid) covers = covers || a.intersects(r);
        PV_LOG("tooltip '%s' at %.0f,%.0f,%.0fx%.0f (%s); %zu game screen(s), %s", o.text.toUTF8().c_str(), r.x, r.y, r.w, r.h,
               o.focused ? "focus" : "hover", avoid.size(), covers ? "COVERS A SCREEN" : "clear of every screen");
    }
    return true;
}

RectF hint_bar(const std::vector<Hint>& hints) {
    const Theme& t = T();
    const bool pad = g_ui.pad_last;
    const double h = px(34), y = page_h() - px(24) - h;
    double x = px(24);
    const double x0 = x;
    bool any = false;
    for (const Hint& hint : hints) {
        const String& glyph = pad ? hint.pad : hint.key;
        if (glyph.isEmpty()) continue;
        if (any) {
            text_left_center(U"·", 17, Vec2{x, y + h / 2}, t.ink_muted);
            x += px(18);
        }
        any = true;
        // A key cap or a controller glyph in a surface-alt disc (a pill for longer names).
        const double gw = std::max(h, text_width(glyph, 15) + px(18));
        const RectF g{x, y, gw, h};
        g.rounded(h / 2).draw(t.surface_alt);
        g.rounded(h / 2).drawFrame(px(1.5), 0, with_alpha(t.ink_muted, 0.35));
        text_center(glyph, 15, g.center(), t.ink);
        x += gw + px(8);
        const RectF l = text_left_center(hint.label, 17, Vec2{x, y + h / 2}, t.ink_muted);
        x = l.x + l.w + px(14);
    }
    return any ? RectF{x0, y, x - x0, h} : RectF{};
}

} // namespace pv::ui
