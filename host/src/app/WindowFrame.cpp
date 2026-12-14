#include "WindowFrame.hpp"

#include <algorithm>

namespace pv::app::frame {

int scaled(int px96, unsigned dpi) {
    if (dpi == 0) dpi = 96;
    return (int)((px96 * (long long)dpi + 48) / 96);
}

Box Geometry::button(Button b) const {
    if (strip <= 0 || b == Button::Count) return {};
    const int from_right = (int)Button::Count - (int)b; // close is the rightmost
    return Box{width - from_right * button_w, 0, button_w, strip};
}

Geometry geometry(int width, int height, unsigned dpi, bool maximized, bool fullscreen) {
    Geometry g;
    g.width = std::max(0, width);
    g.height = std::max(0, height);
    g.maximized = maximized && !fullscreen;
    g.fullscreen = fullscreen;
    g.strip = fullscreen ? 0 : std::min(g.height, scaled(kStripHeight, dpi));
    g.button_w = scaled(kButtonWidth, dpi);
    g.resize = g.maximized || fullscreen ? 0 : scaled(kTopResize, dpi);
    g.corner = scaled(kTopCorner, dpi);
    return g;
}

Hit hit_test(const Geometry& g, int x, int y) {
    if (g.fullscreen || g.strip <= 0 || x < 0 || y < 0 || x >= g.width || y >= g.height) return Hit::Client;
    if (y < g.resize) {
        if (x < g.corner) return Hit::TopLeft;
        if (x >= g.width - g.corner) return Hit::TopRight;
        return Hit::Top;
    }
    if (y >= g.strip) return Hit::Client;
    if (g.button(Button::Minimize).contains(x, y)) return Hit::Minimize;
    if (g.button(Button::Maximize).contains(x, y)) return Hit::Maximize;
    if (g.button(Button::Close).contains(x, y)) return Hit::Close;
    return Hit::Caption;
}

Size min_inside(unsigned dpi) { return Size{kMinWidth, kMinPageHeight + scaled(kStripHeight, dpi)}; }

Rect maximized_inside(const Rect& work, unsigned autohide_edges) {
    Rect r = work;
    if (autohide_edges & kLeft) r.left += kAutoHideGap;
    if (autohide_edges & kTop) r.top += kAutoHideGap;
    if (autohide_edges & kRight) r.right -= kAutoHideGap;
    if (autohide_edges & kBottom) r.bottom -= kAutoHideGap;
    return r;
}

Front classify_front(const void* foreground, const void* host, bool is_game, unsigned long foreground_pid,
                     unsigned long own_pid) {
    if (!foreground) return Front::Nobody;
    if (host && foreground == host) return Front::Host;
    if (is_game) return Front::Game;
    if (own_pid && foreground_pid == own_pid) return Front::OwnProcess;
    return Front::Other;
}

bool strip_active(Front f) { return f != Front::Other; }

const char* front_name(Front f) {
    switch (f) {
    case Front::Nobody: return "nobody";
    case Front::Host: return "the app";
    case Front::Game: return "a game window";
    case Front::OwnProcess: return "another window of the app";
    case Front::Other: return "another program";
    }
    return "?";
}

Size texture_size(int need_w, int need_h, int have_w, int have_h, bool settled) {
    need_w = std::max(1, need_w), need_h = std::max(1, need_h);
    auto step = [](int v) { return (v + kTextureStep - 1) / kTextureStep * kTextureStep; };
    if (need_w > have_w || need_h > have_h) return Size{std::max(have_w, step(need_w)), std::max(have_h, step(need_h))};
    if (settled && (have_w - need_w > kTextureSlack || have_h - need_h > kTextureSlack)) return Size{step(need_w), step(need_h)};
    return Size{have_w, have_h};
}

void ClickQueue::push(Button b) {
    if (b == Button::Count) return;
    if (m_count == kSize) m_first = (m_first + 1) % kSize, m_count--; // the oldest goes
    m_items[(m_first + m_count) % kSize] = b;
    m_count++;
}

Button ClickQueue::pop() {
    if (m_count == 0) return Button::Count;
    const Button b = m_items[m_first];
    m_first = (m_first + 1) % kSize;
    m_count--;
    return b;
}

} // namespace pv::app::frame
