// The app's own title strip: its place above the page, the three buttons (minimise, maximise or
// restore, close) drawn in the host's style, their keys, and the look that stays the same while
// one of the app's own game windows is in front.
#include "../platform/Log.hpp"
#include "../platform/HostWindow.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"
#include "TipKeys.hpp"

namespace pv::ui {

namespace {

using app::frame::Button;

void* host_hwnd() { return s3d::Platform::Windows::Window::GetHWND(); }

const char* button_name(Button b) {
    switch (b) {
    case Button::Minimize: return "minimise";
    case Button::Maximize: return "maximise/restore";
    case Button::Close: return "close";
    default: return "none";
    }
}

Str button_label(Button b, bool maximized) {
    switch (b) {
    case Button::Minimize: return Str::FrameMinimize;
    case Button::Maximize: return maximized ? Str::FrameRestore : Str::FrameMaximize;
    default: return Str::FrameClose;
    }
}

RectF box_rect(const app::frame::Box& b) { return RectF{(double)b.x, (double)b.y, (double)b.w, (double)b.h}; }

} // namespace

bool HostApp::frame_blocked() const {
    // A dialog, the Pokédex, a handheld's menu, a cartridge's or the cable's menu, the volume: the
    // keys belong to it, not to the strip.
    return m_onboarding || m_modal != Modal::None || m_dex_open || m_menu_open || m_cable_menu != 0 || m_cart_menu >= 0 ||
           m_volume_serial != 0;
}

void HostApp::update_window_frame() {
    void* w = host_hwnd();
    // Fullscreen as the engine has it (the window procedure follows it).
    const bool full = Window::GetState().fullscreen;
    if (full != platform::frame::fullscreen()) platform::frame::set_fullscreen(w, full);
    const double now = Scene::Time();
    if (m_remax_until > 0) {
        // Back from fullscreen to a window that was maximised before: maximised again, once the
        // engine has given the window its frame back.
        if (platform::frame::maximized(w)) {
            PV_LOG("window frame: maximised again after fullscreen, as before it");
            m_remax_until = 0;
        } else if (now > m_remax_until) {
            PV_LOG("window frame: the window could not be maximised again after fullscreen");
            m_remax_until = 0;
        } else if (!full && !platform::frame::minimized(w) && now - m_remax_asked >= 0.25) {
            m_remax_asked = now;
            platform::frame::maximize(w);
        }
    }
    // Minimised, or no inside: the last frame, page and keys stay as they were.
    if (platform::frame::minimized(w) || Scene::Width() <= 0 || Scene::Height() <= 0) return;

    const app::frame::Geometry before = m_frame;
    m_frame = platform::frame::geometry(w, Scene::Width(), Scene::Height());
    g_ui.page_top = m_frame.strip;
    g_ui.page = Size{m_frame.width, std::max(1, m_frame.height - m_frame.strip)};
    const unsigned dpi = platform::frame::dpi(w);
    const unsigned long style = platform::frame::style(w);
    const bool changed = m_frame.width != before.width || m_frame.height != before.height || m_frame.strip != before.strip ||
                         m_frame.button_w != before.button_w || m_frame.maximized != before.maximized ||
                         m_frame.fullscreen != before.fullscreen || dpi != m_frame_dpi || style != m_frame_style;
    if (changed) {
        m_frame_dpi = dpi;
        m_frame_style = style;
        m_frame_seen_at = now;
        char line[300];
        snprintf(line, sizeof line,
                 "window frame: inside %dx%d, title strip %d px, buttons %d px from x %d, page %dx%d at y %d, %s (%u dpi, style %08lx)",
                 m_frame.width, m_frame.height, m_frame.strip, m_frame.button_w, m_frame.button(Button::Minimize).x,
                 g_ui.page.x, g_ui.page.y, m_frame.strip,
                 m_frame.fullscreen ? "fullscreen" : m_frame.maximized ? "maximised" : "restored", dpi, style);
        m_frame_line = line;
    }
    // Logged once the frame has stayed the same for a moment (not on every frame of a resize).
    m_frame_settled = now - m_frame_seen_at > 0.25;
    if (m_frame_logged != m_frame_line && (m_frame_logged.empty() || m_frame_settled)) {
        m_frame_logged = m_frame_line;
        PV_LOG("%s", m_frame_line.c_str());
    }
    if (m_frame.strip != before.strip && m_frame.strip > 0) {
        // The smallest window keeps a page of 1280 x 720 below the strip.
        const app::frame::Size min = app::frame::min_inside(dpi);
        Window::SetMinimumFrameBufferSize(Size{min.w, min.h});
    }
    if (m_zone == Zone::Frame && (!frame_shown() || frame_blocked())) m_zone = Zone::Tabs;

    // Who is in front: the strip looks the same for the app and its game windows.
    m_front = m_front_test >= 0 ? (app::frame::Front)m_front_test : front_now();
    const bool active = app::frame::strip_active(m_front);
    m_frame_dim.step(!active, g_ui.dt, motion::fade_time(motion::kQuick, g_ui.animations),
                     motion::fade_time(motion::kQuick, g_ui.animations));
    const int front_key = (int)m_front * 2 + (m_front_test >= 0);
    if (front_key != m_front_logged) {
        m_front_logged = front_key;
        PV_LOG("window frame: in front: %s (%s)%s", app::frame::front_name(m_front),
               active ? "title strip as for the app" : "title strip dimmed", m_front_test >= 0 ? " [as set by --then-open]" : "");
    }
    const platform::frame::MenuNote menu = platform::frame::menu_note();
    if (menu.count != m_sysmenu_logged) {
        m_sysmenu_logged = menu.count;
        PV_LOG("window frame: system menu opened %s at %d,%d", menu.by_key ? "by Alt+Space" : "by a right click", menu.x, menu.y);
    }

    // The buttons: pressed and released over themselves in the window procedure; the look here.
    m_frame_pointed = frame_shown() ? platform::frame::pointed_button(w, m_frame) : Button::Count;
    const Button held = platform::frame::held_button();
    for (int i = 0; i < 3; i++) {
        const bool over = m_frame_pointed == (Button)i && (held == Button::Count || held == (Button)i);
        m_frame_hover[i].step(over, g_ui.dt, motion::fade_time(motion::kHoverIn, g_ui.animations),
                              motion::fade_time(motion::kHoverOut, g_ui.animations));
        m_frame_press[i].step(held == (Button)i && over, g_ui.dt, motion::move_time(motion::kPress, g_ui.animations),
                              motion::move_time(motion::kPress, g_ui.animations));
    }
    // Every click since the last frame, in order.
    for (Button click; (click = platform::frame::take_click()) != Button::Count;)
        if (frame_shown()) frame_button(click, "click");
}

// The strip's tooltip: on hover (not over maximise, where Windows shows its snap layouts) or on
// keyboard and controller focus. Offered in page coordinates, so it lands below the strip.
void HostApp::offer_frame_tip() {
    if (!frame_shown()) return;
    const Button pointed = m_frame_pointed; // asked once this frame
    const bool focused = m_zone == Zone::Frame && page_has_keys();
    const Button b = focused ? (Button)m_frame_focus : pointed == Button::Maximize ? Button::Count : pointed;
    if (b == Button::Count) return;
    RectF anchor = box_rect(m_frame.button(b));
    anchor.y -= m_frame.strip;
    tooltip_offer(tipkey::kFrame | (uint64)b, anchor, tr(button_label(b, m_frame.maximized)), focused);
}

void HostApp::frame_button(Button b, const char* how) {
    void* w = host_hwnd();
    PV_LOG("window frame: %s by %s", button_name(b), how);
    switch (b) {
    case Button::Minimize: platform::frame::minimize(w); break;
    case Button::Maximize: platform::frame::toggle_maximize(w); break;
    case Button::Close: request_close(); break; // the same safe close as before: asks while games run
    default: break;
    }
}

void HostApp::handle_frame_keys() {
    if (!frame_shown()) {
        m_zone = Zone::Tabs;
        return;
    }
    if (nav_left() || nav_right() || nav_enter() || key_space() || nav_down())
        m_keys_used_frame = Scene::FrameCount(); // the page below must not act on the same press
    if (nav_left() && m_frame_focus > 0) {
        m_frame_focus--;
        g_ui.play(Sfx::Tick);
    }
    if (nav_right() && m_frame_focus < 2) {
        m_frame_focus++;
        g_ui.play(Sfx::Tick);
    }
    if (nav_enter() || key_space()) {
        g_ui.play(Sfx::Tick);
        frame_button((Button)m_frame_focus, g_ui.pad_nav ? "controller" : "key");
    }
    if (nav_down()) {
        m_zone = Zone::Tabs;
        m_tab_focus = (int)m_tab;
        g_ui.play(Sfx::Tick);
    }
}

void HostApp::draw_window_frame() {
    if (!frame_shown()) return;
    const Theme& t = T();
    const double s = m_frame.strip / (double)app::frame::kStripHeight; // the display scale
    const RectF strip = box_rect(m_frame.strip_box());
    const double dim = m_frame_dim.eased();
    strip.draw(t.band);
    draw_texture_pattern(strip, with_alpha(t.band_texture, t.band_texture.a * (1.0 - 0.5 * dim)));
    const ColorF ink = t.band_ink.lerp(t.band_muted, 0.75 * dim);
    // The app's name, small, as the system's title bar showed it.
    const double cy = strip.center().y;
    const Vec2 ic{12 * s + 8 * s, cy};
    if (t.dark) ultra_ball_icon(ic, 8 * s);
    else ball_icon(ic, 8 * s, t.accent);
    if (dim > 0) Circle{ic, 8.5 * s}.draw(with_alpha(t.band, 0.45 * dim));
    text_left_center(tr(Str::AppName), 15 * s / g_ui.u, Vec2{ic.x + 16 * s, cy}, with_alpha(ink, 0.85));

    const bool focus_here = m_zone == Zone::Frame && page_has_keys();
    for (int i = 0; i < 3; i++) {
        const Button b = (Button)i;
        const RectF box = box_rect(m_frame.button(b));
        const RectF pill_r = box.stretched(-5 * s, -4 * s);
        const RoundRect pill = pill_r.rounded(pill_r.h / 2);
        const double hover = m_frame_hover[i].eased(), press = m_frame_press[i].eased();
        const Transformer2D squeeze{Mat3x2::Scale(1.0 - 0.04 * press, pill_r.center())};
        ColorF glyph = ink;
        if (b == Button::Close) {
            if (hover > 0) pill.draw(with_alpha(t.danger_fill, hover));
            glyph = ink.lerp(t.danger_ink, hover);
        } else if (hover > 0) {
            pill.draw(with_alpha(t.band_hover, t.band_hover.a * hover));
        }
        if (press > 0) pill.draw(with_alpha(t.band_press, t.band_press.a * press));
        const Vec2 c = pill_r.center();
        const double g = 5 * s, lw = std::max(1.0, 1.4 * s);
        switch (b) {
        case Button::Minimize: Line{c.x - g, c.y, c.x + g, c.y}.draw(LineStyle::RoundCap, lw, glyph); break;
        case Button::Maximize:
            if (m_frame.maximized) { // restore: two windows, one behind the other
                RectF{c.x - g + 2 * s, c.y - g, 2 * g - 2 * s, 2 * g - 2 * s}.rounded(2 * s).drawFrame(lw, glyph);
                const RectF front{c.x - g, c.y - g + 2 * s, 2 * g - 2 * s, 2 * g - 2 * s};
                front.rounded(2 * s).draw(t.band); // the front window hides the one behind: the strip's colour,
                if (hover > 0) front.rounded(2 * s).draw(with_alpha(t.band_hover, t.band_hover.a * hover)); // with the pill's over it
                if (press > 0) front.rounded(2 * s).draw(with_alpha(t.band_press, t.band_press.a * press));
                front.rounded(2 * s).drawFrame(lw, glyph);
            } else {
                RectF{c.x - g, c.y - g, 2 * g, 2 * g}.rounded(2.5 * s).drawFrame(lw, glyph);
            }
            break;
        case Button::Close:
            Line{c.x - g, c.y - g, c.x + g, c.y + g}.draw(LineStyle::RoundCap, lw, glyph);
            Line{c.x - g, c.y + g, c.x + g, c.y - g}.draw(LineStyle::RoundCap, lw, glyph);
            break;
        default: break;
        }
        if (focus_here && m_frame_focus == i) focus_ring(pill);
    }
}

} // namespace pv::ui
