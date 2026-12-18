#include "Placeholder.hpp"

#include <algorithm>
#include <cmath>

namespace pv::app::placeholder {

Size size_for(const std::string& platform, bool super_game_boy, bool ds_side) {
    if (platform == "gb" || platform == "gbc") return super_game_boy && platform == "gb" ? Size{256, 224} : Size{160, 144};
    if (platform == "gba") return {240, 160};
    if (platform == "mini") return {96, 64};
    if (platform == "nds") return ds_side ? Size{512, 192, 2, true} : Size{256, 384, 2, false};
    if (platform == "n64") return {320, 240};
    if (platform == "gc") return {640, 480};
    return {160, 144};
}

namespace {

struct Rgb {
    uint8_t r, g, b;
};

// Inside the triangle pointing right with corners a, b, c (b the tip)?
bool in_triangle(double x, double y, double ax, double ay, double bx, double by, double cx, double cy) {
    auto side = [](double px, double py, double qx, double qy, double rx, double ry) {
        return (px - rx) * (qy - ry) - (qx - rx) * (py - ry);
    };
    const double d1 = side(x, y, ax, ay, bx, by), d2 = side(x, y, bx, by, cx, cy), d3 = side(x, y, cx, cy, ax, ay);
    const bool neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
    return !(neg && pos);
}

} // namespace

std::vector<uint8_t> picture(const Size& s) {
    const int w = std::max(1, s.width), h = std::max(1, s.height);
    std::vector<uint8_t> out((size_t)w * h * 4);
    const Rgb stripe_a{0xB9, 0xC3, 0xCE}, stripe_b{0xAE, 0xB9, 0xC5}, mark{0xF7, 0xF8, 0xFA}, ring{0x8D, 0x99, 0xA7};
    const int screens = std::max(1, s.screens);
    const int sw = s.side ? w / screens : w, sh = s.side ? h : h / screens;
    const int band = std::max(4, std::min(sw, sh) / 18); // stripe width in pixels
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const int k = s.side ? x / std::max(1, sw) : y / std::max(1, sh); // which screen
            const int lx = s.side ? x - k * sw : x, ly = s.side ? y : y - k * sh;
            Rgb c = ((lx + ly) / band) % 2 ? stripe_a : stripe_b;
            const double cx = sw / 2.0, cy = sh / 2.0, r = std::min(sw, sh) * 0.22;
            const double dx = lx + 0.5 - cx, dy = ly + 0.5 - cy, d = std::sqrt(dx * dx + dy * dy);
            if (d <= r) c = ring; // a round button
            const double t = r * 0.5; // the play mark inside it
            if (in_triangle(lx + 0.5, ly + 0.5, cx - t * 0.55, cy - t, cx + t * 0.95, cy, cx - t * 0.55, cy + t)) c = mark;
            const bool edge = lx == 0 || ly == 0 || lx == sw - 1 || ly == sh - 1; // each screen's frame
            if (edge) c = ring;
            uint8_t* p = &out[((size_t)y * w + x) * 4];
            p[0] = c.r, p[1] = c.g, p[2] = c.b, p[3] = 255;
        }
    }
    return out;
}

} // namespace pv::app::placeholder
