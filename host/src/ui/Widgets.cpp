#include "Widgets.hpp"

#include "app/PageLayout.hpp"
#include "app/WindowFrame.hpp"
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

double text_px(double size) {
    return g_ui.text_floor_on ? app::page::text_px(size, g_ui.u, g_ui.display, g_ui.label_floor) : px(size);
}
double line_height(double size) { return g_ui.font().height(text_px(size)); }

RectF text(const String& s, double size, const Vec2& top_left, const ColorF& color) {
    return glyphs(s).draw(text_px(size), top_left, color);
}
RectF text_center(const String& s, double size, const Vec2& center, const ColorF& color) {
    return glyphs(s).drawAt(text_px(size), center, color);
}
RectF text_left_center(const String& s, double size, const Vec2& lc, const ColorF& color) {
    return glyphs(s).draw(text_px(size), Arg::leftCenter = lc, color);
}
RectF text_right_center(const String& s, double size, const Vec2& rc, const ColorF& color) {
    return glyphs(s).draw(text_px(size), Arg::rightCenter = rc, color);
}
double text_width(const String& s, double size) { return glyphs(s).region(text_px(size)).w; }

RectF text_fit(const String& s, double size, double min_size, const Vec2& lc, double max_width, const ColorF& color) {
    // A label (from the label size up) stays at the label floor as it shrinks; past it, it ends in "…".
    const bool was = std::exchange(g_ui.label_floor, g_ui.label_floor || size >= app::page::kLabelFrom);
    struct Back {
        bool v;
        ~Back() { g_ui.label_floor = v; }
    } back{was};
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
    return line_height(size) * (double)std::max<size_t>(1, wrap_lines(s, size, width).size());
}

double dialog_lines_height(const std::vector<DialogLine>& lines, double w) {
    double h = 0;
    for (const DialogLine& l : lines) h += px(l.gap_before) + text_box_height(l.text, l.size, w);
    return h;
}

void draw_dialog_lines(const std::vector<DialogLine>& lines, double x, double y, double w, double bottom) {
    for (const DialogLine& l : lines) {
        y += px(l.gap_before);
        // A card sized for its lines leaves the last one exactly its height: a hair less from
        // rounding still holds it.
        const double h = std::min(text_box_height(l.text, l.size, w), bottom - y + 0.5);
        if (h < line_height(l.size)) break; // not even one row fits above the buttons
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

void text_box(const String& s, double size, const RectF& area, const ColorF& color, bool centred) {
    const double line_h = line_height(size);
    const Array<String> lines = wrap_lines(s, size, area.w);
    const size_t max_lines = std::max<size_t>(1, (size_t)(area.h / line_h));
    for (size_t i = 0; i < lines.size() && i < max_lines; i++) {
        String l = lines[i];
        if (i + 1 == max_lines && lines.size() > max_lines) {
            while (!l.isEmpty() && text_width(l + U"…", size) > area.w) l.pop_back();
            l += U"…";
        }
        const double in = centred ? std::max(0.0, (area.w - text_width(l, size)) / 2) : 0.0;
        glyphs(l).draw(text_px(size), Vec2{area.x + in, area.y + i * line_h}, color);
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
// The picture grows in steps and never shrinks, so dragging the window's edge does not make a new
// one on every frame; the pattern starts at its top-left corner, so only the area's part is drawn.
void draw_background(const RectF& area) {
    const Size size{(int)std::ceil(area.w), (int)std::ceil(area.h)};
    if (size.x <= 0 || size.y <= 0) return;
    auto& b = g_ui.background;
    const Size have = b ? b->picture.size() : Size{0, 0};
    const app::frame::Size want = app::frame::texture_size(size.x, size.y, have.x, have.y, false);
    const bool bigger = !b || want.w != have.x || want.h != have.y;
    if (bigger || b->u != g_ui.u || b->bg != T().bg || b->stroke != T().texture) {
        if (bigger) {
            b = std::make_unique<Ui::BackgroundPicture>();
            b->picture = MSRenderTexture{Size{want.w, want.h}};
            PV_LOG("window background picture made at %dx%d for %dx%d", want.w, want.h, size.x, size.y);
        }
        b->u = g_ui.u;
        b->bg = T().bg;
        b->stroke = T().texture;
        {
            const ScopedRenderTarget2D target{b->picture.clear(T().bg)};
            const Transformer2D origin{Mat3x2::Identity(), TransformCursor::No, Transformer2D::Target::SetLocal};
            draw_texture_pattern(RectF{b->picture.size()}, T().texture);
        }
        Graphics2D::Flush();
        b->picture.resolve();
    }
    b->picture(0, 0, size).draw(area.pos);
}

void selection_ring(const RoundRect& r) {
    RoundRect ring{r.rect.stretched(px(3)), r.r + px(3)};
    r.drawFrame(0, px(3), T().focus);
    ring.drawFrame(0, px(1), T().focus_edge);
}

void focus_ring(const RoundRect& r) {
    if (g_ui.focus_visible) selection_ring(r);
}

void focus_ring(const RoundRect& r, const ColorF& fill) {
    if (!g_ui.focus_visible) return;
    const Theme& t = T();
    if (contrast(t.focus, fill) >= 1.6) return selection_ring(r);
    const double gap = px(2);
    r.drawFrame(0, gap, t.bg);
    const RoundRect ring{r.rect.stretched(gap), r.r + gap};
    ring.drawFrame(0, px(3), t.focus);
    RoundRect{r.rect.stretched(gap + px(3)), r.r + gap + px(3)}.drawFrame(0, px(1), t.focus_edge);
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
    if (focused) focus_ring(rr, kind == ButtonKind::Primary ? t.accent : kind == ButtonKind::DangerFilled ? t.danger_fill : t.surface);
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

void theme_mark(const Theme& t, const Vec2& c, double r, const ColorF& top) {
    if (const Texture* p = theme_picture(t)) {
        p->resized(2 * r, 2 * r).drawAt(c);
        return;
    }
    switch (t.mark) {
    case BrandMark::UltraBall: return ultra_ball_icon(c, r);
    case BrandMark::Disc: Circle{c, r}.draw(top).drawFrame(std::max(1.0, r * 0.13), 0, ball::outline); return;
    case BrandMark::PokeBall: break;
    }
    ball_icon(c, r, top);
}

void brand_mark(const Vec2& c, double r, const ColorF& top) { theme_mark(T(), c, r, top); }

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

CartForm cart_form(const std::string& f) {
    if (f == "gba") return CartForm::Gba;
    if (f == "n64") return CartForm::N64;
    if (f == "disc") return CartForm::Disc;
    if (f == "ds") return CartForm::Ds;
    if (f == "mini") return CartForm::Mini;
    return CartForm::GameBoy;
}

CartArt cart_art(const app::CatalogGame& g) {
    CartArt a;
    a.game_id = g.id;
    const app::CartLabel label = app::cart_label(g.title);
    a.kicker = Unicode::FromUTF8(label.kicker);
    a.name = Unicode::FromUTF8(g.short_name.empty() ? label.name : g.short_name);
    a.short_name = g.look.short_name.empty() ? a.name : Unicode::FromUTF8(g.look.short_name);
    a.form = cart_form(!g.form.empty() ? g.form : g.gba() ? "gba" : g.n64() ? "n64" : g.gamecube() ? "disc" : "gb");
    a.shell = colour_from_hex(g.look.shell, a.shell);
    if (!g.look.back.empty()) a.back = colour_from_hex(g.look.back, a.back);
    a.clear = g.look.clear;
    for (const app::LookBand& b : g.look.label) a.label.push_back(CartArt::Band{colour_from_hex(b.colour, a.shell), b.from, b.to});
    auto area = [](const app::LookBox& x) { return RectF{x.cx - x.w / 2, x.cy - x.h / 2, x.w, x.h}; };
    if (!g.look.title.colour.empty()) a.title_colour = colour_from_hex(g.look.title.colour, a.title_colour), a.title_area = area(g.look.title);
    if (!g.look.label.empty()) {
        const app::TitleInk ink = app::title_ink(g.look);
        a.title_ink = colour_from_hex(ink.colour, a.title_ink);
        a.title_plate = colour_from_hex(ink.plate, a.title_plate);
        a.title_outline = ink.outline;
    }
    if (!g.look.mascot.colour.empty()) a.mascot = colour_from_hex(g.look.mascot.colour, a.mascot), a.mascot_area = area(g.look.mascot);
    a.strip = colour_from_hex(g.look.strip, a.strip);
    a.spine = colour_from_hex(app::main_label_colour(g.look), a.spine);
    a.disc_hub = colour_from_hex(g.look.disc_hub, a.disc_hub);
    a.disc_logo = colour_from_hex(g.look.disc_logo, a.disc_logo);
    a.case_colour = colour_from_hex(g.look.case_colour, a.case_colour);
    return a;
}

namespace {

struct RefSize {
    double w, h;
};
RefSize ref_size(CartForm f, bool small) {
    switch (f) {
    case CartForm::Gba: return small ? RefSize{112, 67} : RefSize{340, 250};
    case CartForm::N64: return small ? RefSize{120, 80} : RefSize{360, 300};
    case CartForm::Disc: return small ? RefSize{96, 96} : RefSize{300, 300};
    case CartForm::Ds: return small ? RefSize{78, 82} : RefSize{250, 233};
    case CartForm::Mini: return small ? RefSize{64, 60} : RefSize{200, 188};
    default: return small ? RefSize{92, 106} : RefSize{280, 320};
    }
}

// Grooves and shading that read on the plastic: dark on a light shell, light on a dark one.
ColorF on_plastic(const ColorF& shell, double a) {
    return luminance(shell) > 0.16 ? ColorF{0x3A / 255.0, 0x2A / 255.0, 0x31 / 255.0, a} : ColorF{1, 1, 1, a * 0.8};
}

// The shell's body in its real colour: a two-coloured shell shows its other half along the sides
// and the bottom; translucent plastic gets a lighter inner shading and a highlight.
void draw_plastic(const Polygon& outline, const RectF& r, const CartArt& art, double s, double radius) {
    if (art.back.a > 0) {
        outline.draw(art.back);
        r.stretched(-3 * s, -3 * s, -5 * s, -3 * s).rounded(radius, radius, radius * 0.6, radius * 0.6).draw(art.shell);
    } else {
        outline.draw(art.shell);
    }
    if (art.clear) {
        const ColorF light = art.shell.lerp(ColorF{1, 1, 1}, 0.6);
        r.stretched(-radius * 0.5).rounded(radius * 0.8).draw(Arg::top = with_alpha(light, 0.42), Arg::bottom = with_alpha(light, 0.08));
        RectF{r.x + radius * 0.45, r.y + r.h * 0.2, 3 * s, r.h * 0.58}.rounded(1.5 * s).draw(ColorF{1, 1, 1, 0.38});
    }
}

// The outline: soft on a shell that stands out from the page, stronger where the plastic is as
// dark (or as light) as the page behind it.
void plastic_frame(const Polygon& outline, const CartArt& art, double s) {
    const Theme& t = T();
    const bool faint = contrast(art.shell, t.bg) < 2.2;
    outline.drawFrame(2 * s, faint ? with_alpha(t.ink, t.dark ? 0.6 : 0.4) : hex(0x3A2A3130));
}

void small_name(const RectF& label, const Vec2& c, const CartArt& art, double s, double name_size);

// A cart's name that is wider than its label at the text floor (app::page::fit_label): its letters
// drawn narrower, as the tall, condensed lettering of a printed label; then, on the smallest labels
// (the Pokémon mini's in the top row), a little smaller, down to kLabelTightPx (under the text
// floor, as the label art's own lettering); past that, ending in "…". Centred on `c`, `room` wide.
constexpr double kLabelTightPx = 10;
struct NameFit {
    double size, squeeze, drawn_w;
    bool cut;
};
NameFit name_fit(const String& name, double fs, double room) {
    const app::page::LabelFit f = app::page::fit_label(text_width(name, fs), fs, room, kLabelTightPx / g_ui.u);
    const double w = text_width(name, f.size); // measured again at the size taken
    const double k = f.squeeze < 1 ? std::max(app::page::kLabelSqueeze, std::min(1.0, room / w)) : 1.0;
    return {f.size, k, std::min(room, w * k), w * k > room + 0.01};
}
void squeezed_name(const String& name, double fs, const Vec2& c, double room, const ColorF& ink) {
    const NameFit f = name_fit(name, fs, room);
    const Transformer2D squeeze{Mat3x2::Scale(f.squeeze, 1.0, c)};
    if (!f.cut) text_center(name, f.size, c, ink);
    else text_fit(name, f.size, f.size, Vec2{c.x - room / f.squeeze / 2, c.y}, room / f.squeeze, ink);
}

// The app's own label: white body, the game's colour band with its name.
void draw_label(const RectF& label, double lr, double head_h, const CartArt& art, bool small, double s, double name_size = 13) {
    const RoundRect lab{label, lr};
    lab.draw(ball::white);
    RectF{label.x, label.y, label.w, head_h}.rounded(lr, lr, 0, 0).draw(game_color(art.game_id));
    lab.drawFrame(1 * s, 0, hex(0x3A2A311F));
    const ColorF hink = game_label_ink(art.game_id);
    if (small) return small_name(label, Vec2{label.center().x, label.y + head_h / 2}, art, s, name_size);
    const String head = art.kicker.isEmpty() ? art.name : art.kicker + U" " + art.name;
    // Sizes are in reference px; convert the cart's own scale into font size.
    const double fs = 28 * s / g_ui.u;
    text_fit(head, fs, fs * 0.7, Vec2{label.x + 14 * s, label.y + head_h / 2}, label.w - 28 * s, hink);
    const double by = label.y + head_h + 12 * s;
    if (!art.line1.isEmpty())
        text_fit(art.line1, 20 * s / g_ui.u, 15 * s / g_ui.u, Vec2{label.x + 14 * s, by + 14 * s}, label.w - 28 * s, label_body_ink);
    if (!art.line2.isEmpty())
        text_fit(art.line2, 20 * s / g_ui.u, 15 * s / g_ui.u, Vec2{label.x + 14 * s, by + 42 * s}, label.w - 28 * s,
                 label_body_muted);
}

// The name on a small label (games.json "short" where it has one), centred on `c`, at the text
// floor or larger; a long one shrinks to the floor, then its letters narrow (squeezed_name).
void small_name(const RectF& label, const Vec2& c, const CartArt& art, double s, double name_size) {
    const String name = art.short_name.uppercased();
    const double room = label.w - 8 * s;
    const ColorF ink = game_label_ink(art.game_id);
    double fs = std::max(name_size * s, kTextFloorPx) / g_ui.u;
    if (const double w = text_width(name, fs); w > room) fs = std::max(kTextFloorPx / g_ui.u, fs * room / w);
    squeezed_name(name, fs, c, room, ink);
}

// A small cartridge's label in its recess: the game's colour all over (no white body), a sheen
// along the top, the name in the middle.
// The game's short name in `ink` centred in `area` (within `label`), at the text floor or larger,
// then narrowed as squeezed_name does; on a plate where `plate` is set, outlined in the other ink
// where `outline`.
void label_title(const RectF& label, const RectF& area, const ColorF& ink, const ColorF& plate, bool outline, const CartArt& art, double s) {
    const String name = art.short_name.uppercased();
    const double room = std::max(area.w, label.w * 0.9) - 4 * s;
    double fs = std::max(std::min(area.h * 0.55, 15 * s), kTextFloorPx) / g_ui.u;
    if (const double w = text_width(name, fs); w > room) fs = std::max(kTextFloorPx / g_ui.u, fs * room / w);
    const double x = std::clamp(area.center().x, label.x + room / 2 + 2 * s, label.x + label.w - room / 2 - 2 * s);
    const Vec2 c{text_width(name, fs) <= area.w - 4 * s ? area.center().x : x, area.center().y};
    auto draw_at = [&](const Vec2& at, const ColorF& col) { squeezed_name(name, fs, at, room, col); };
    if (plate.a > 0) {
        const NameFit f = name_fit(name, fs, room); // as wide as the name is drawn
        RectF{Arg::center = c, f.drawn_w + 6 * s, std::min(area.h, px(f.size) + 4 * s)}.rounded(2 * s).draw(plate);
    }
    if (outline) {
        const ColorF edge = luminance(ink) > 0.3 ? ColorF{0.08, 0.08, 0.1, 0.85} : ColorF{1, 1, 1, 0.85};
        for (const Vec2 d : {Vec2{-1, 0}, Vec2{1, 0}, Vec2{0, -1}, Vec2{0, 1}}) draw_at(c + d, edge);
    }
    draw_at(c, ink);
}

// The real label as flat colours (games.json "looks"): its bands top to bottom, grey side strips on
// the Game Boy's, one block of the mascot's colour when the label is large enough to show it
// (70 px high), and the game's short name in the title's colour where the title stands. No art,
// no logos.
void draw_label_data(const RectF& label, const CartArt& art, double s, double lr, bool side_strips = false) {
    const RoundRect lab{label, lr};
    if (art.label.empty()) {
        lab.draw(game_color(art.game_id));
        RectF{label.x, label.y, label.w, label.h * 0.18}.rounded(lr, lr, 0, 0).draw(ColorF{1, 1, 1, 0.2});
        lab.drawFrame(1 * s, 0, hex(0x3A2A3126));
        return small_name(label, label.center(), art, s, 13);
    }
    for (const CartArt::Band& b : art.label) {
        const RectF r{label.x, label.y + label.h * b.from, label.w, label.h * (b.to - b.from)};
        const double top = b.from <= 0.001 ? lr : 0, bot = b.to >= 0.999 ? lr : 0;
        r.rounded(top, top, bot, bot).draw(b.colour);
    }
    RectF inner = label;
    if (side_strips) {
        const double sw = label.w * 0.07;
        const ColorF grey = hex6(0x9D979B);
        RectF{label.x, label.y, sw, label.h}.rounded(lr, 0, 0, lr).draw(grey);
        RectF{label.x + label.w - sw, label.y, sw, label.h}.rounded(0, lr, lr, 0).draw(grey);
        inner = RectF{label.x + sw, label.y, label.w - 2 * sw, label.h};
    }
    auto in = [&](const RectF& f) { return RectF{inner.x + inner.w * f.x, inner.y + inner.h * f.y, inner.w * f.w, inner.h * f.h}; };
    if (art.mascot.a > 0 && label.h >= 70) {
        const RectF m = in(art.mascot_area);
        RoundRect{m, std::min(m.w, m.h) * 0.3}.draw(art.mascot);
    }
    const RectF area = art.title_colour.a > 0 ? in(art.title_area) : inner;
    label_title(inner, area, art.title_ink, art.title_plate, art.title_outline, art, s);
    lab.drawFrame(1 * s, 0, hex(0x3A2A3126));
}



// Points round a corner, `from` to `to` degrees (screen angles: 90 is down), for outlines drawn
// clockwise on screen.
void corner_points(Array<Vec2>& pts, const Vec2& c, double rad, double from, double to) {
    for (int k = 0; k <= 6; k++) {
        const double a = Math::ToRadians(from + (to - from) * k / 6.0);
        pts << c + Vec2{std::cos(a), std::sin(a)} * rad;
    }
}

// The small Game Boy cartridge (shelf faces, the top row): the real outline with its cut top-right
// corner, the moulded recess across the top, the label (29 to 84 % of the height, grey strips at
// its sides), the ridged grip with its arrow below it.
void draw_gb_small(const RectF& r, const CartArt& art) {
    const Theme& t = T();
    const double s = r.w / ref_size(CartForm::GameBoy, true).w;
    const double rt = 4 * s, rb = 6 * s, cut = 13 * s;
    Array<Vec2> pts;
    corner_points(pts, Vec2{r.x + rt, r.y + rt}, rt, 180, 270);
    pts << Vec2{r.x + r.w - cut, r.y} << Vec2{r.x + r.w, r.y + cut};
    corner_points(pts, Vec2{r.x + r.w - rb, r.y + r.h - rb}, rb, 0, 90);
    corner_points(pts, Vec2{r.x + rb, r.y + r.h - rb}, rb, 90, 180);
    const Polygon shell{pts};
    RoundRect{r, rb}.drawShadow(Vec2{0, 4 * s}, 10 * s, 0, t.shadow);
    draw_plastic(shell, r, art, s, rt);
    const ColorF ridge = on_plastic(art.shell, 0.2);
    RectF{r.x + r.w * 0.1, r.y + r.h * 0.07, r.w * 0.68, r.h * 0.15}.rounded(3 * s).draw(on_plastic(art.shell, 0.12)); // moulded recess
    const RectF label{r.x + r.w * 0.1, r.y + r.h * 0.29, r.w * 0.8, r.h * 0.55};
    draw_label_data(label, art, s, 3 * s, true);
    for (int i = 0; i < 2; i++) RectF{r.x + r.w * 0.2, r.y + r.h * (0.875 + i * 0.04), r.w * 0.6, 1.8 * s}.rounded(1 * s).draw(ridge);
    const Vec2 ac{r.center().x, r.y + r.h * 0.935};
    Triangle{ac + Vec2{-3.5 * s, -2 * s}, ac + Vec2{3.5 * s, -2 * s}, ac + Vec2{0, 2.5 * s}}.draw(ridge);
    plastic_frame(shell, art, s);
}

// The small Game Boy Advance cartridge: landscape, rounded top corners, a step cut into the top
// right, the moulded strip along the top, the label (13 to 89 % across, 17 to 85 % down), short
// ridges below it.
void draw_gba_small(const RectF& r, const CartArt& art) {
    const Theme& t = T();
    const double s = r.w / ref_size(CartForm::Gba, true).w;
    const double rt = 7 * s, rb = 4 * s, nw = 18 * s, nd = 4 * s;
    Array<Vec2> pts;
    corner_points(pts, Vec2{r.x + rt, r.y + rt}, rt, 180, 270);
    pts << Vec2{r.x + r.w - nw, r.y} << Vec2{r.x + r.w - nw, r.y + nd};
    corner_points(pts, Vec2{r.x + r.w - rt, r.y + nd + rt}, rt, 270, 360);
    corner_points(pts, Vec2{r.x + r.w - rb, r.y + r.h - rb}, rb, 0, 90);
    corner_points(pts, Vec2{r.x + rb, r.y + r.h - rb}, rb, 90, 180);
    const Polygon shell{pts};
    RoundRect{r, rb}.drawShadow(Vec2{0, 4 * s}, 10 * s, 0, t.shadow);
    draw_plastic(shell, r, art, s, rt);
    const ColorF ridge = on_plastic(art.shell, 0.2);
    RectF{r.x + r.w * 0.2, r.y + r.h * 0.035, r.w * 0.55, r.h * 0.09}.rounded(2 * s).draw(on_plastic(art.shell, 0.12)); // moulded strip
    const RectF label{r.x + r.w * 0.13, r.y + r.h * 0.17, r.w * 0.76, r.h * 0.68};
    draw_label_data(label, art, s, 3 * s);
    for (int i = 0; i < 10; i++) RectF{r.x + r.w * (0.25 + i * 0.055), r.y + r.h * 0.88, 1.6 * s, r.h * 0.08}.draw(ridge);
    plastic_frame(shell, art, s);
}

// A Game Boy Advance cartridge: wider than tall, a shallow notch in the middle of the top edge
// and a grip of short ridges beside it; the label fills most of the front.
void draw_gba_cartridge(const RectF& r, const CartArt& art, bool small) {
    if (small) return draw_gba_small(r, art);
    const Theme& t = T();
    const double s = r.w / ref_size(CartForm::Gba, small).w;
    const double rt = (small ? 7 : 20) * s, rb = (small ? 4 : 12) * s;
    RoundRect{r, rt}.drawShadow(Vec2{0, (small ? 4 : 10) * s}, (small ? 10 : 22) * s, 0, t.shadow);
    const Polygon shell = r.rounded(rt, rt, rb, rb);
    draw_plastic(shell, r, art, s, rt);
    // The notch along the top, and ridges on both sides of it.
    const double nw = (small ? 30 : 92) * s, nh = (small ? 4 : 12) * s;
    RectF{r.center().x - nw / 2, r.y, nw, nh}.rounded(0, 0, nh * 0.8, nh * 0.8).draw(on_plastic(art.shell, 0.22));
    const ColorF ridge = on_plastic(art.shell, 0.2);
    for (int side = 0; side < 2; side++)
        for (int i = 0; i < 4; i++) {
            const double gx = side == 0 ? r.center().x - nw / 2 - (10 + i * 9) * s * (small ? 0.4 : 1)
                                        : r.center().x + nw / 2 + (6 + i * 9) * s * (small ? 0.4 : 1);
            RectF{gx, r.y + (small ? 3 : 8) * s, (small ? 1.5 : 3) * s, (small ? 4 : 12) * s}.draw(ridge);
        }
    RectF{r.x + rb, r.y + r.h - 5 * s, r.w - 2 * rb, 5 * s}.draw(hex(0x3A2A3114));
    plastic_frame(shell, art, s);
    const RectF label = small ? RectF{r.x + 7 * s, r.y + 12 * s, r.w - 14 * s, 62 * s}
                              : RectF{r.x + 20 * s, r.y + 36 * s, r.w - 40 * s, 192 * s};
    draw_label(label, (small ? 5 : 12) * s, (small ? 34 : 70) * s, art, small, s);
}

// A Nintendo 64 cartridge: wide, the top corners well rounded and the top edge rising in a low
// arch, grooves along the top edge and a grip of ridges on both shoulders beside the label.
void draw_n64_cartridge(const RectF& r, const CartArt& art, bool small) {
    const Theme& t = T();
    const double s = r.w / ref_size(CartForm::N64, small).w;
    const double rt = (small ? 15 : 46) * s, rb = (small ? 4 : 12) * s, arch = (small ? 4 : 12) * s;
    const double y0 = r.y + arch; // the top edge at the corners
    Array<Vec2> pts;
    auto corner = [&](const Vec2& c, double rad, double from, double to) {
        for (int k = 0; k <= 8; k++) {
            const double a = Math::ToRadians(from + (to - from) * k / 8.0);
            pts << c + Vec2{std::cos(a), std::sin(a)} * rad;
        }
    };
    corner(Vec2{r.x + rb, r.y + r.h - rb}, rb, 90, 180);
    corner(Vec2{r.x + rt, y0 + rt}, rt, 180, 270);
    for (int k = 1; k < 16; k++) { // the arch
        const double u = k / 16.0;
        pts << Vec2{r.x + rt + (r.w - 2 * rt) * u, y0 - arch * std::sin(Math::Pi * u)};
    }
    corner(Vec2{r.x + r.w - rt, y0 + rt}, rt, 270, 360);
    corner(Vec2{r.x + r.w - rb, r.y + r.h - rb}, rb, 0, 90);
    const Polygon shell{pts};
    RoundRect{RectF{r.x, y0, r.w, r.h - arch}, rt}.drawShadow(Vec2{0, (small ? 4 : 10) * s}, (small ? 10 : 22) * s, 0, t.shadow);
    draw_plastic(shell, r, art, s, rt);
    const ColorF groove = on_plastic(art.shell, 0.2);
    // Grooves along the top edge, following the arch.
    for (int g = 0; g < 2; g++) {
        const double gy = y0 + (small ? 3 : 9) * s + g * (small ? 3 : 8) * s;
        for (int k = 0; k < 12; k++) {
            const double u0 = 0.1 + 0.8 * k / 12.0, u1 = 0.1 + 0.8 * (k + 1) / 12.0;
            const Vec2 a{r.x + r.w * u0, gy - arch * std::sin(Math::Pi * u0) * 0.9};
            const Vec2 b{r.x + r.w * u1, gy - arch * std::sin(Math::Pi * u1) * 0.9};
            Line{a, b}.draw((small ? 1.2 : 3) * s, groove);
        }
    }
    if (small) {
        // The real front: a portrait label in the middle (47 % of the width, rounded at the top),
        // the moulded wings with their vertical grooves on both sides, and the lip at the bottom.
        const RectF label{r.center().x - r.w * 0.235, r.y + r.h * 0.13, r.w * 0.47, r.h * 0.76};
        for (int side = 0; side < 2; side++)
            for (int i = 0; i < 3; i++) {
                const double gx = side == 0 ? r.x + r.w * (0.07 + i * 0.05) : r.x + r.w * (0.83 + i * 0.05);
                RectF{gx, r.y + r.h * 0.3, 1.6 * s, r.h * 0.5}.rounded(0.8 * s).draw(groove);
            }
        RectF{r.x + rb, r.y + r.h - 6 * s, r.w - 2 * rb, 6 * s}.draw(hex(0x3A2A3114));
        plastic_frame(shell, art, s);
        label.rounded(6 * s, 6 * s, 2 * s, 2 * s).draw(on_plastic(art.shell, 0.2));
        draw_label_data(label.stretched(-1.5 * s), art, s, 4 * s);
        const RectF lip{r.x + r.w * 0.08, r.y + r.h * 0.91, r.w * 0.84, r.h * 0.06};
        lip.rounded(2 * s).draw(on_plastic(art.shell, 0.2));
        return;
    }
    const RectF label = RectF{r.x + r.w * 0.13, r.y + r.h * 0.2, r.w * 0.74, r.h * 0.72};
    // A grip on each shoulder.
    for (int side = 0; side < 2; side++)
        for (int i = 0; i < 6; i++) {
            const double gy = label.y + i * label.h * 0.09;
            const double gx = side == 0 ? r.x + r.w * 0.035 : label.x + label.w + r.w * 0.025;
            RectF{gx, gy, r.w * 0.065, (small ? 1.5 : 4) * s}.rounded(1 * s).draw(groove);
        }
    RectF{r.x + rb, r.y + r.h - 6 * s, r.w - 2 * rb, 6 * s}.draw(hex(0x3A2A3114));
    plastic_frame(shell, art, s);
    draw_label(label, 14 * s, label.h * 0.36, art, small, s);
}

// The points of a disc between two heights: the band its label is printed on.
Polygon disc_band(const Vec2& c, double rad, double y0, double y1) {
    Array<Vec2> pts;
    auto x_at = [&](double y) { return std::sqrt(std::max(0.0, rad * rad - (y - c.y) * (y - c.y))); };
    for (int k = 0; k <= 10; k++) {
        const double y = y0 + (y1 - y0) * k / 10.0;
        pts << Vec2{c.x + x_at(y), y};
    }
    for (int k = 10; k >= 0; k--) {
        const double y = y0 + (y1 - y0) * k / 10.0;
        pts << Vec2{c.x - x_at(y), y};
    }
    return Polygon{pts};
}

// A GameCube disc (8 cm): its face colour, the app's colour band with the name across the upper
// half, the clear hub and the centre hole.
void draw_disc(const Vec2& c, double rad, const CartArt& art, double s, bool small, bool named = true) {
    const Theme& t = T();
    Circle{c, rad}.drawShadow(Vec2{0, rad * 0.06}, rad * 0.16, 0, t.shadow);
    // The silver face, with a soft sheen from the top left.
    Circle{c, rad}.draw(art.shell);
    Circle{c, rad}.draw(ColorF{1, 1, 1, 0.35}, ColorF{1, 1, 1, 0.0});
    Circle{c, rad * 0.97}.drawFrame(rad * 0.015, ColorF{1, 1, 1, 0.5});
    const double y0 = c.y - rad * 0.86, y1 = c.y - rad * 0.36;
    const ColorF logo = art.disc_logo.a > 0 ? art.disc_logo : game_color(art.game_id);
    disc_band(c, rad * 0.97, y0, y1).draw(logo);
    const String name = (small ? art.short_name : art.name).uppercased();
    const double fs = std::max(kTextFloorPx / g_ui.u, rad * (small ? 0.24 : 0.2) / g_ui.u);
    const double room = 2 * std::sqrt(rad * rad * 0.9 - (y1 - c.y) * (y1 - c.y)) - rad * 0.1;
    const double fit = std::max(kTextFloorPx / g_ui.u, std::min(fs, fs * room / std::max(1.0, text_width(name, fs))));
    const ColorF ink = art.disc_logo.a > 0 ? label_ink_on(logo) : game_label_ink(art.game_id);
    if (named && text_width(name, fit) <= room) text_center(name, fit, Vec2{c.x, (y0 + y1) / 2}, ink);
    else if (named) text_fit(name, fit, fit, Vec2{c.x - room / 2, (y0 + y1) / 2}, room, ink);
    // The clear ring round the hub, and the hub round the centre hole.
    Circle{c, rad * 0.4}.draw(ColorF{1, 1, 1, 0.28});
    Circle{c, rad * 0.4}.drawFrame(rad * 0.015, with_alpha(label_body_muted, 0.35));
    Circle{c, rad * 0.26}.draw(art.disc_hub.a > 0 ? art.disc_hub : art.shell.lerp(ColorF{1, 1, 1}, 0.45));
    Circle{c, rad * 0.26}.drawFrame(rad * 0.02, with_alpha(label_body_muted, 0.45));
    Circle{c, rad * 0.11}.draw(t.bg);
    Circle{c, rad * 0.11}.drawFrame(rad * 0.02, with_alpha(label_body_muted, 0.6));
    const bool faint = contrast(art.shell, t.bg) < 2.2;
    Circle{c, rad}.drawFrame(1.5 * s, faint ? with_alpha(t.ink, t.dark ? 0.6 : 0.4) : hex(0x3A2A3130));
}

// A Nintendo DS card: small, nearly square, a step cut into the top left and the label over
// most of the front.
void draw_ds_card(const RectF& r, const CartArt& art, bool small) {
    const Theme& t = T();
    const double s = r.w / ref_size(CartForm::Ds, small).w;
    const double rad = (small ? 5 : 14) * s;
    RoundRect{r, rad}.drawShadow(Vec2{0, (small ? 3 : 8) * s}, (small ? 8 : 20) * s, 0, t.shadow);
    const Polygon shell = r.rounded(rad, rad, rad * 0.6, rad * 0.6);
    draw_plastic(shell, r, art, s, rad);
    RectF{r.x + rad, r.y, r.w * 0.22, r.h * 0.06}.draw(on_plastic(art.shell, 0.22)); // the step
    for (int i = 0; i < 3; i++)
        RectF{r.x + r.w * 0.62 + i * r.w * 0.08, r.y + r.h * 0.05, r.w * 0.035, r.h * 0.1}.draw(on_plastic(art.shell, 0.18));
    plastic_frame(shell, art, s);
    if (small) return draw_label_data(RectF{r.x + r.w * 0.08, r.y + r.h * 0.1, r.w * 0.84, r.h * 0.84}, art, s, 3 * s); // a sticker over the face
    const RectF label{r.x + r.w * 0.09, r.y + r.h * 0.22, r.w * 0.82, r.h * 0.7};
    draw_label(label, 10 * s, label.h * 0.36, art, small, s, 12);
}

// A Pokémon mini cartridge: a little block with the label on its lower front.
void draw_mini_cartridge(const RectF& r, const CartArt& art, bool small) {
    const Theme& t = T();
    const double s = r.w / ref_size(CartForm::Mini, small).w;
    const double rad = (small ? 5 : 16) * s;
    RoundRect{r, rad}.drawShadow(Vec2{0, (small ? 3 : 8) * s}, (small ? 8 : 20) * s, 0, t.shadow);
    const Polygon shell = r.rounded(rad, rad, rad * 0.5, rad * 0.5);
    draw_plastic(shell, r, art, s, rad);
    for (int i = 0; i < 3; i++)
        RectF{r.x + r.w * 0.15, r.y + r.h * (0.06 + i * 0.06), r.w * 0.7, r.h * 0.025}.draw(on_plastic(art.shell, 0.2));
    plastic_frame(shell, art, s);
    if (small) return draw_label_data(RectF{r.x + r.w * 0.08, r.y + r.h * 0.3, r.w * 0.84, r.h * 0.45}, art, s, 3 * s); // landscape, across the middle
    const RectF label{r.x + r.w * 0.1, r.y + r.h * 0.28, r.w * 0.8, r.h * 0.64};
    draw_label(label, 12 * s, label.h * 0.55, art, true, s, 11);
}

} // namespace

double cart_ref_w(const CartArt& art, bool small) { return ref_size(art.form, small).w; }
double cart_ref_h(const CartArt& art, bool small) { return ref_size(art.form, small).h; }

void draw_cartridge(const RectF& r, const CartArt& art, bool small) {
    const ArtText art_text;
    switch (art.form) {
    case CartForm::Gba: return draw_gba_cartridge(r, art, small);
    case CartForm::N64: return draw_n64_cartridge(r, art, small);
    case CartForm::Ds: return draw_ds_card(r, art, small);
    case CartForm::Mini: return draw_mini_cartridge(r, art, small);
    case CartForm::Disc: {
        const double rad = std::min(r.w, r.h) / 2;
        return draw_disc(r.center(), rad, art, r.w / ref_size(CartForm::Disc, small).w, small);
    }
    default: break;
    }
    if (small) return draw_gb_small(r, art);
    const Theme& t = T();
    // A Game Boy cartridge: tall, a ridged grip along the top (shelf 280x320, top row 92x106).
    const double s = r.w / ref_size(CartForm::GameBoy, small).w;
    const double rt = (small ? 6 : 18) * s, rb = (small ? 4 : 12) * s;
    const double rg = (small ? 11 : 34) * s;
    const RectF label = small ? RectF{r.x + 7 * s, r.y + 16 * s, 78 * s, 83 * s} : RectF{r.x + 22 * s, r.y + 50 * s, 236 * s, 248 * s};
    const double lr = (small ? 6 : 14) * s;
    const double head_h = (small ? 51 : 86) * s;

    RoundRect{r, rt}.drawShadow(Vec2{0, (small ? 4 : 10) * s}, (small ? 10 : 22) * s, 0, t.shadow);
    const Polygon shell = r.rounded(rt, rt, rb, rb);
    draw_plastic(shell, r, art, s, rt);
    // Ridged grip along the top.
    const ColorF ridge = on_plastic(art.shell, 0.14);
    for (double y = r.y + 8 * s; y + 3 * s <= r.y + 8 * s + (rg - 12 * s) + 0.01; y += 9 * s)
        RectF{r.x + rt * 0.6, y, r.w - rt * 1.2, 3 * s}.draw(ridge);
    RectF{r.x + rb, r.y + r.h - 6 * s, r.w - 2 * rb, 6 * s}.draw(hex(0x3A2A3114));
    plastic_frame(shell, art, s);
    draw_label(label, lr, head_h, art, small, s);
}

void draw_spine(const RectF& r, const CartArt& art) {
    const ArtText art_text;
    const Theme& t = T();
    const double s = r.w / 40;
    const bool disc = art.form == CartForm::Disc;
    const ColorF plastic = disc ? art.case_colour.lerp(ColorF{1, 1, 1}, 0.08) : art.shell; // a disc's case is black plastic
    const double rad = std::min(6 * s, r.w * 0.2);
    RoundRect{r, rad}.drawShadow(Vec2{0, 3 * s}, 8 * s, 0, t.shadow);
    const Polygon body = r.rounded(rad, rad, rad * 0.6, rad * 0.6);
    CartArt end = art;
    end.shell = plastic;
    if (disc) end.clear = false, end.back = ColorF{0, 0, 0, 0};
    draw_plastic(body, r, end, s, rad);
    // Grooves of the grip at the top end; a disc's case shows the disc's colour at the foot.
    for (int i = 0; i < 3; i++) RectF{r.x + r.w * 0.2, r.y + (5 + i * 5) * s, r.w * 0.6, 1.6 * s}.draw(on_plastic(plastic, 0.22));
    const double foot = disc ? r.w * 0.9 : 6 * s;
    if (disc) Circle{Vec2{r.center().x, r.y + r.h - foot / 2 - 2 * s}, r.w * 0.3}.draw(art.shell);
    plastic_frame(body, end, s);
    // The band, and the name along it (top to bottom), never below the text floor.
    const RectF band{r.x + r.w * 0.16, r.y + 22 * s, r.w * 0.68, r.h - 22 * s - foot - 4 * s};
    const ColorF main = art.spine.a > 0 ? art.spine : game_color(art.game_id); // the label's main colour
    const ColorF ink = art.spine.a > 0 ? label_ink_on(main) : game_label_ink(art.game_id);
    band.rounded(3 * s).draw(main);
    const String name = art.short_name.uppercased();
    const double floor_ref = kTextFloorPx / g_ui.u;
    double fs = std::max(band.w * 0.72 / g_ui.u, floor_ref);
    const double room = band.h - 8 * s;
    if (text_width(name, fs) > room) fs = std::max(floor_ref, fs * room / std::max(1.0, text_width(name, fs)));
    const Transformer2D turn{Mat3x2::Rotate(Math::HalfPi, band.center())};
    text_fit(name, fs, fs, Vec2{band.center().x - room / 2, band.center().y}, room, ink);
}

void draw_shelf_item(const RectF& r, const CartArt& art) {
    const ArtText art_text;
    if (art.form != CartForm::Disc) return draw_cartridge(r, art, true);
    // A disc half out of its case: the GameCube keep case (0.72 : 1, black plastic, a light spine
    // edge on the left) with the cover under its clear sleeve, drawn from the cover's colours and
    // the title; the disc behind it standing out to the right.
    const Theme& t = T();
    const double s = r.h / 150;
    const RectF box{r.x, r.y, r.h * 0.72, r.h};
    const double rad = r.h * 0.34;
    draw_disc(Vec2{r.x + r.w - rad, r.y + r.h * 0.38}, rad, art, s, true, false); // its name is on the case
    const ColorF plastic = art.case_colour;
    RoundRect{box, 5 * s}.drawShadow(Vec2{0, 5 * s}, 14 * s, 0, t.shadow);
    RoundRect{box, 5 * s}.draw(plastic);
    RectF{box.x, box.y, 8 * s, box.h}.rounded(5 * s, 0, 0, 5 * s).draw(plastic.lerp(ColorF{1, 1, 1}, 0.4)); // the spine edge
    RectF{box.x + 8 * s, box.y, 1.5 * s, box.h}.draw(ColorF{0, 0, 0, 0.35});
    if (contrast(plastic, t.bg) < 2.2) RoundRect{box, 5 * s}.drawFrame(2 * s, with_alpha(t.ink, 0.5));
    const RectF cover{box.x + 13 * s, box.y + 5 * s, box.w - 17 * s, box.h - 10 * s};
    draw_label_data(cover, art, s, 2 * s);
    cover.rounded(2 * s).drawFrame(1.2 * s, ColorF{1, 1, 1, 0.22}); // the clear sleeve
}

double status_pill_width(PillIcon icon, const String& text, double h, double size) {
    const double pad = h * 0.36, icon_w = icon == PillIcon::None ? 0.0 : h * (icon == PillIcon::Pad ? 0.85 : 0.6) + h * 0.22;
    return pad + icon_w + (text.isEmpty() ? 0.0 : text_width(text, size)) + pad;
}

RectF status_pill(const Vec2& anchor, bool right_align, Tone tone, PillIcon icon, const String& text, double h, double size,
                  bool on_band) {
    const Theme& t = T();
    const double w = status_pill_width(icon, text, h, size);
    const RectF r{right_align ? anchor.x - w : anchor.x, anchor.y - h / 2, w, h};
    const ColorF base = tone == Tone::Ok ? t.success : tone == Tone::Warn ? t.warning : t.ink_muted;
    ColorF fg = tone == Tone::Ok ? t.success_text : tone == Tone::Warn ? t.warning_text : t.ink;
    const RoundRect rr = r.rounded(h / 2);
    if (on_band) {
        rr.draw(tone == Tone::Off ? ColorF{1, 0.08} : with_alpha(base, 0.32));
        fg = t.band_ink;
    } else if (tone == Tone::Off) {
        rr.draw(t.surface_alt);
        rr.drawFrame(std::max(1.0, h / 24), 0, with_alpha(t.ink_muted, 0.35));
    } else {
        rr.draw(t.surface);
        rr.draw(with_alpha(base, 0.18));
    }
    const ColorF ic = tone == Tone::Off && !on_band ? t.ink_muted : fg;
    double x = r.x + h * 0.36;
    if (icon != PillIcon::None) {
        const double iw = h * (icon == PillIcon::Pad ? 0.85 : 0.6);
        const Vec2 c{x + iw / 2, r.center().y};
        if (icon == PillIcon::Pad) {
            const RectF body{c.x - iw / 2, c.y - h * 0.28, iw, h * 0.56};
            body.rounded(body.h / 2).draw(ic);
            const ColorF hole = on_band ? t.band : tone == Tone::Off ? t.surface_alt : t.surface;
            Circle{body.x + iw * 0.27, c.y, h * 0.072}.draw(hole);
            Circle{body.x + iw * 0.73, c.y, h * 0.072}.draw(hole);
        } else {
            Shape2D::Star(h * 0.29, c).draw(ic);
            if (icon == PillIcon::StarCrossed) {
                const ColorF behind = on_band ? t.band : tone == Tone::Off ? t.surface_alt : t.surface;
                const Vec2 d{h * 0.31, -h * 0.31};
                Line{c - d, c + d}.draw(LineStyle::RoundCap, h * 0.1, behind);
                Line{c - d, c + d}.draw(LineStyle::RoundCap, h * 0.05, ic);
            }
        }
        x += iw + h * 0.22;
    }
    if (!text.isEmpty()) text_left_center(text, size, Vec2{x, r.center().y}, fg);
    return r;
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
    if (focused) focus_ring(rr, on ? t.accent : t.surface);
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
    rr.draw(active ? t.accent : t.surface_alt); // the one selected look: the accent
    draw_feel(rr, f, active);
    text_center(label, 20, r.center(), active ? t.accent_ink : t.ink);
    if (focused) focus_ring(rr, active ? t.accent : t.surface_alt);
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

SizeF toast_size(const String& message) { return {text_width(message, 24) + px(60), std::max(px(64), line_height(24) + px(24))}; }

RectF toast(const String& message, double alpha, const Vec2& at) {
    const SizeF sz = toast_size(message);
    const RectF r{at.x - sz.x / 2, at.y, sz.x, sz.y};
    if (alpha <= 0) return r;
    const Theme& t = T();
    RoundRect rr = r.rounded(sz.y / 2);
    rr.drawShadow(Vec2{0, px(6)}, px(18), 0, with_alpha(t.shadow, alpha));
    rr.draw(with_alpha(t.toast_bg, alpha));
    text_center(message, 24, r.center(), with_alpha(t.toast_ink, alpha));
    return r;
}

void cable_icon(const Vec2& c, double k, const ColorF& color) {
    RectF{Arg::center = c, 22 * k, 5 * k}.rounded(2.5 * k).draw(color);
    RectF{Arg::center = c + Vec2{-11 * k, 0}, 8 * k, 13 * k}.rounded(2 * k).draw(color);
    RectF{Arg::center = c + Vec2{11 * k, 0}, 8 * k, 13 * k}.rounded(2 * k).draw(color);
}

namespace {
double two_line_h() { return std::max(px(88), line_height(24) + line_height(20) + px(24)); }
} // namespace

namespace {

// The UI font as the pure layouts measure text (physical px).
app::toastlayout::Measure font_measure() {
    app::toastlayout::Measure m;
    m.width = [](const std::string& t, double size) { return glyphs(Unicode::FromUTF8(t)).region(size).w; };
    m.line = [](double size) { return g_ui.font().height(size); };
    return m;
}

} // namespace

void draw_subset_tag(const app::toastlayout::Tag& tag, const Vec2& at, double alpha) {
    if (tag.w <= 0 || alpha <= 0) return;
    const Theme& t = T();
    const RectF r{at.x + tag.x, at.y + tag.y, tag.w, tag.h};
    const double rad = std::min(tag.h / 2, tag.px * 0.2);
    const ColorF fill = with_alpha(t.subset_tag, alpha), ink = with_alpha(t.subset_tag_ink, alpha);
    r.rounded(rad).draw(fill);
    double x = r.x + tag.pad;
    if (tag.kind_w > 0) {
        // The kind on a lighter part, ending in a notch that points at the name (as the site's tag does).
        const ColorF light = with_alpha(t.subset_tag.lerp(ColorF{1, 1, 1}, 0.5), alpha);
        RoundRect{r.x, r.y, tag.kind_w, r.h, rad}.draw(light);
        RectF{r.x + tag.kind_w - rad, r.y, rad, r.h}.draw(light);
        Triangle{Vec2{r.x + tag.kind_w, r.y}, Vec2{r.x + tag.kind_w + tag.notch, r.center().y}, Vec2{r.x + tag.kind_w, r.y + r.h}}.draw(light);
        glyphs(Unicode::FromUTF8(tag.kind)).draw(tag.px, Arg::leftCenter = Vec2{x, r.center().y}, ink);
        x = r.x + tag.kind_w + tag.notch + 0.3 * tag.px;
    }
    glyphs(Unicode::FromUTF8(tag.name)).draw(tag.px, Arg::leftCenter = Vec2{x, r.center().y}, ink);
}

double subset_tag_width(const String& kind, const String& name, double size) {
    return app::toastlayout::tag_of(kind.toUTF8(), name.toUTF8(), text_px(size), 0, font_measure()).w;
}

RectF subset_tag(const Vec2& left_center, const String& kind, const String& name, double size, double max_w, double alpha) {
    app::toastlayout::Tag tag = app::toastlayout::tag_of(kind.toUTF8(), name.toUTF8(), text_px(size), max_w, font_measure());
    tag.x = 0;
    tag.y = 0;
    draw_subset_tag(tag, Vec2{left_center.x, left_center.y - tag.h / 2}, alpha);
    return RectF{left_center.x, left_center.y - tag.h / 2, tag.w, tag.h};
}

namespace {

// The toast words' layout as the font measures them, kept for the frames that ask again (the same
// words at the same form are laid out once).
const app::toastlayout::Layout& laid_out(const app::toastlayout::Words& w) {
    namespace tl = app::toastlayout;
    tl::Shape sh;
    sh.u = g_ui.u;
    sh.display = g_ui.display;
    sh.room = g_toast_form.room > 0 ? g_toast_form.room : page_w() - px(48);
    sh.narrow = g_toast_form.narrow;
    sh.small_desc = g_toast_form.small_desc;
    sh.terse = g_toast_form.terse;
    sh.thin = g_toast_form.thin;
    if (g_toast_form.wide_column) sh.column_most = 1e6;
    std::string key;
    for (const std::string* t : {&w.title, &w.title2, &w.description, &w.note, &w.note2, &w.tag_kind, &w.tag_name}) key += *t + '\x1f';
    char nums[160];
    snprintf(nums, sizeof nums, "%d%d%d|%.4f|%.4f|%.2f|%d%d%d|%.1f|%.2f", w.bar, w.pin, w.burst, sh.u, sh.display, sh.room, sh.narrow, sh.small_desc,
             sh.thin, sh.column_most, sh.terse ? 1.0 : 0.0);
    key += nums;
    // The font and the words' language are part of it (a layout is only good for the font that measured it).
    snprintf(nums, sizeof nums, "|%p|%p|", (const void*)g_ui.font_ptr.get(), (const void*)g_ui.fallback_ptr.get());
    key += nums + tr(Str::BcToastAll).toUTF8();
    static std::unordered_map<std::string, tl::Layout> kept;
    static uint64 frame = ~uint64{0};
    if (const auto it = kept.find(key); it != kept.end()) return it->second;
    // Emptied at most once a frame, so a layout handed out this frame stays good until the next.
    if (kept.size() > 256 && frame != Scene::FrameCount()) kept.clear();
    frame = Scene::FrameCount();
    return kept[key] = tl::lay_out(w, sh, font_measure());
}

app::toastlayout::Words words_of(const MomentToast& m) {
    app::toastlayout::Words w;
    w.title = m.message.toUTF8();
    w.title2 = m.message2 == m.message ? std::string() : m.message2.toUTF8();
    w.description = m.description.toUTF8();
    w.tag_kind = m.tag_kind.toUTF8();
    w.tag_name = m.tag_name.toUTF8();
    w.note = m.detail.toUTF8();
    w.note2 = m.detail2.toUTF8();
    w.bar = m.to > 0;
    w.pin = m.pin;
    w.burst = m.burst;
    return w;
}

// A laid-out toast drawn with its top centre at `at`: the band, the picture, the words (a
// celebration's crossfading in as `line` goes 0..1), the bar.
RectF draw_laid(const app::toastlayout::Layout& l, double alpha, const Vec2& at, double line, double from, double to, double bar,
                const std::function<void(const RectF&, const RectF&)>& picture) {
    const RectF r{at.x - l.w / 2, at.y, l.w, l.h};
    if (alpha <= 0) return r;
    const Theme& th = T();
    RoundRect rr = r.rounded(l.corner);
    rr.drawShadow(Vec2{0, px(6)}, px(18), 0, with_alpha(th.shadow, alpha));
    rr.draw(with_alpha(th.toast_bg, alpha));
    const RectF pic{r.x + l.pic_x, r.y + l.pic_y, l.pic, l.pic};
    const double x = r.x + l.text_x;
    auto lines = [&](const std::vector<std::string>& v, const app::toastlayout::Block& b, double dy, const ColorF& c) {
        for (size_t i = 0; i < v.size(); i++) {
            const String t = Unicode::FromUTF8(v[i]);
            const double y = r.y + b.y + b.line * (double)i + dy;
            if (l.centred) glyphs(t).draw(b.px, Arg::topCenter = Vec2{x + l.text_w / 2, y}, c);
            else glyphs(t).draw(b.px, Vec2{x, y}, c);
        }
    };
    const double k = clamp01(line);
    auto block = [&](const app::toastlayout::Block& b, const ColorF& c) {
        if (b.lines2.empty() || k <= 0) lines(b.lines, b, 0, with_alpha(c, alpha));
        else if (k >= 1) lines(b.lines2, b, 0, with_alpha(c, alpha));
        else {
            lines(b.lines, b, -px(6) * k, with_alpha(c, alpha * (1 - k)));
            lines(b.lines2, b, px(6) * (1 - k), with_alpha(c, alpha * k));
        }
    };
    draw_subset_tag(l.tag, r.pos, alpha);
    block(l.title, th.toast_ink);
    block(l.desc, l.narrow ? th.toast_muted : th.toast_ink); // narrow: the title stands apart in ink
    block(l.note, th.toast_muted);
    if (l.bar_y >= 0 && to > 0) {
        // The game's bar: it ticks forward from the count before to the count after.
        const RectF b{x, r.y + l.bar_y, l.text_w, l.bar_h};
        b.rounded(l.bar_h / 2).draw(with_alpha(th.toast_muted, 0.3 * alpha));
        const double f = from + (to - from) * clamp01(bar);
        if (f > 0) RectF{b.x, b.y, b.w * std::min(1.0, f), l.bar_h}.rounded(l.bar_h / 2).draw(with_alpha(th.focus, alpha));
    }
    if (picture) {
        const ScopedColorMul2D fade{ColorF{1, alpha}};
        picture(pic, r);
    }
    return r;
}

app::toastlayout::Words link_words(const String& message, const String& games) {
    app::toastlayout::Words w;
    w.title = message.toUTF8();
    w.note = games.toUTF8();
    return w;
}

} // namespace

SizeF link_toast_size(const String& message, const String& games) {
    if (g_toast_form.narrow) {
        // A thin margin: the cable on top, the words wrapped under it.
        const app::toastlayout::Layout& l = laid_out(link_words(message, games));
        return {l.fits ? l.w : 0.0, l.h};
    }
    const double tw = std::max(text_width(message, 24), text_width(games, 20));
    return {px(14 + 44 + 14 + 34) + tw, two_line_h()};
}

RectF link_toast(const String& message, const String& games, double alpha, const Vec2& at) {
    if (g_toast_form.narrow) {
        const Theme& t = T();
        return draw_laid(laid_out(link_words(message, games)), alpha, at, 0, 0, 0, 0, [&](const RectF& pic, const RectF&) {
            Circle{pic.center(), pic.w * 0.34}.draw(with_alpha(t.toast_link, 0.22));
            cable_icon(pic.center(), pic.w / 64, t.toast_link);
        });
    }
    const SizeF sz = link_toast_size(message, games);
    const RectF r{at.x - sz.x / 2, at.y, sz.x, sz.y};
    if (alpha <= 0) return r;
    const Theme& t = T();
    const double h = sz.y, half = (line_height(24) + line_height(20)) / 4 + px(2);
    RoundRect rr = r.rounded(h / 2);
    rr.drawShadow(Vec2{0, px(6)}, px(18), 0, with_alpha(t.shadow, alpha));
    rr.draw(with_alpha(t.toast_bg, alpha));
    const Vec2 disc{r.x + px(20 + 22), r.center().y};
    Circle{disc, px(22)}.draw(with_alpha(t.toast_link, 0.22 * alpha));
    cable_icon(disc, px(1), with_alpha(t.toast_link, alpha));
    const double x = disc.x + px(22 + 14);
    text_left_center(message, 24, Vec2{x, r.center().y - half}, with_alpha(t.toast_ink, alpha));
    text_left_center(games, 20, Vec2{x, r.center().y + half}, with_alpha(t.toast_muted, alpha));
    return r;
}

void unlock_star(const RectF& square) {
    const Theme& t = T();
    Circle{square.center(), square.w * 0.34}.draw(with_alpha(t.focus, 0.22));
    Shape2D::Star(square.w * 0.22, square.center()).draw(t.focus);
}

const app::toastlayout::Layout& moment_toast_layout(const MomentToast& m) { return laid_out(words_of(m)); }

bool moment_toast_whole(const MomentToast& m) {
    const app::toastlayout::Words w = words_of(m);
    return app::toastlayout::whole(w, laid_out(w));
}

SizeF moment_toast_size(const MomentToast& m) {
    const app::toastlayout::Layout& l = moment_toast_layout(m);
    return {l.fits ? l.w : 0.0, l.h};
}

RectF moment_toast(const MomentToast& m, double alpha, const Vec2& at, double line, double bar,
                   const std::function<void(const RectF&, const RectF&)>& picture) {
    return draw_laid(moment_toast_layout(m), alpha, at, line, m.from, m.to, bar, picture);
}

void catch_ball(const Vec2& c, double r, const ColorF& top, double tilt, double turn, double glow) {
    const Vec2 foot = c.movedBy(0, r);
    const Transformer2D tip{Mat3x2::Scale(std::max(0.001, turn), 1.0, c) * Mat3x2::Rotate(tilt, foot)};
    Circle{c.movedBy(0, r * 0.08), r}.draw(ColorF{0, 0, 0, 0.25}); // its shadow on the toast
    ball_icon(c, r, top);
    if (glow > 0) {
        Circle{c, r * 0.34}.draw(with_alpha(T().focus, 0.85 * glow));
        Circle{c, r * 0.34 + r * 0.25 * glow}.drawFrame(std::max(1.0, r * 0.06), with_alpha(T().focus, 0.6 * glow));
    }
}

namespace {

constexpr double kToastActionGap = 18;

double action_pill_w(const String& action) { return pill_width(action, 20, 20); }

} // namespace

SizeF action_toast_size(const String& message, const String& action) {
    return {px(30) + text_width(message, 24) + px(kToastActionGap) + action_pill_w(action) + px(12), toast_size(message).y};
}

RectF action_toast_button(const String& message, const String& action, const Vec2& at) {
    const SizeF sz = action_toast_size(message, action);
    const double aw = action_pill_w(action);
    const RectF r{at.x - sz.x / 2, at.y, sz.x, sz.y};
    return RectF{r.x + r.w - px(12) - aw, r.y + px(12), aw, sz.y - px(24)};
}

RectF action_toast(const String& message, const String& action, double alpha, const Vec2& at, bool focused, const Feel* f) {
    const RectF ar = action_toast_button(message, action, at);
    if (alpha <= 0) return ar;
    const Theme& t = T();
    const SizeF sz = action_toast_size(message, action);
    const RectF r{at.x - sz.x / 2, at.y, sz.x, sz.y};
    RoundRect rr = r.rounded(sz.y / 2);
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
    // Where it shows on the page, through a shift in force (the library beside the docked panel).
    const Mat3x2 m = Graphics2D::GetLocalTransform();
    g_ui.tip = {key, anchor.movedBy(m._31, m._32), text, focused, delay};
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

double hint_band_h() { return app::page::hint_band(g_ui.u, g_ui.display); }

RectF hint_bar(const std::vector<Hint>& hints, bool measure, bool backed) {
    const Theme& t = T();
    if (backed && !measure) {
        const RectF m = hint_bar(hints, true);
        if (m.w > 0) {
            // The last label's trailing gap is not part of the pill.
            const RectF b{m.x - px(12), m.y - px(4), m.w - px(14) + px(24), m.h + px(8)};
            b.rounded(b.h / 2).drawShadow(Vec2{0, px(4)}, px(14), 0, t.shadow);
            b.rounded(b.h / 2).draw(t.surface);
        }
    }
    const bool pad = g_ui.pad_last;
    const double band = hint_band_h();
    const double h = std::max(px(32), line_height(15) + px(10)), y = page_h() - band + (band - h) / 2;
    double x = g_ui.hint_left >= 0 ? g_ui.hint_left : px(24);
    const double x0 = x;
    bool any = false;
    for (const Hint& hint : hints) {
        const String& glyph = pad ? hint.pad : hint.key;
        if (glyph.isEmpty()) continue;
        if (any) {
            if (!measure) text_left_center(U"·", 17, Vec2{x, y + h / 2}, t.ink_muted);
            x += std::max(px(18), text_width(U"·", 17) + px(10));
        }
        any = true;
        // A key cap or a controller glyph in a surface-alt disc (a pill for longer names).
        const double gw = std::max(h, text_width(glyph, 15) + px(18));
        const RectF g{x, y, gw, h};
        if (!measure) {
            g.rounded(h / 2).draw(t.surface_alt);
            g.rounded(h / 2).drawFrame(px(1.5), 0, with_alpha(t.ink_muted, 0.35));
            text_center(glyph, 15, g.center(), t.ink);
        }
        x += gw + px(8);
        const double lw = text_width(hint.label, 17);
        if (!measure) text_left_center(hint.label, 17, Vec2{x, y + h / 2}, t.ink_muted);
        x += lw + px(14);
    }
    return any ? RectF{x0, y, x - x0, h} : RectF{};
}

} // namespace pv::ui
