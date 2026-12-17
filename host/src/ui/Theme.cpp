#include "Theme.hpp"

#include <algorithm>
#include <cmath>

namespace pv::ui {

namespace {

Theme make_pokeball() {
    Theme t;
    t.id = U"pokeball";
    t.dark = false;
    t.bg = hex6(0xF1ECEE);
    t.texture = hex(0x8C28500D);
    t.surface = hex6(0xFFFFFF);
    t.surface_alt = hex6(0xFFF2F5);
    t.ink = hex6(0x3A2A31);
    t.ink_muted = hex6(0x776670);
    t.accent = hex6(0xE3101E);
    t.accent_ink = hex6(0xFFFFFF);
    t.accent_text = hex6(0xCC0F1C);
    t.band = hex6(0x2B1F26);
    t.band_ink = hex6(0xFFF4F7);
    t.band_muted = hex6(0xCDBFC6);
    t.band_texture = hex(0xFFFFFF09);
    t.band_hover = hex(0xFFFFFF1F); // 12 % white over the dark band
    t.band_press = hex(0x00000033); // 20 % black
    t.h_bar = ColorF{0, 0};
    t.focus = hex6(0xFFB300);
    t.focus_edge = hex6(0xB87D00);
    t.glow = hex(0xFFB3008C);
    t.success = hex6(0x2FB06E);
    t.success_text = hex6(0x17774A);
    t.warning = hex6(0xFF9F1A);
    t.warning_text = hex6(0xA65B00);
    t.danger = hex6(0xC81E40);
    t.danger_fill = hex6(0xC81E40);
    t.danger_ink = hex6(0xFFFFFF);
    t.tab_on_bg = hex6(0xFFFFFF);
    t.tab_on_ink = hex6(0x3A2A31);
    t.tab_underline = t.accent;
    t.toast_bg = hex6(0x2B1F26);
    t.toast_ink = hex6(0xFFF4F7);
    t.toast_muted = hex6(0xCDBFC6);
    t.toast_link = hex6(0xA897FF);
    t.shell = hex6(0xFFFFFF);
    t.shell_edge = hex(0x3A2A312E);
    t.screen_off = hex6(0xC9D6B8);
    t.shadow = hex(0x5A1E321A);
    t.scrim = hex(0x2B1F2673);
    t.modal_shadow = hex(0x2B1F2659);
    t.cart_gb = hex6(0xE4DDE1);
    t.cart_gba = hex6(0x8C8794);
    t.gba_shell = hex6(0x5A4FA8);
    t.cart_n64 = hex6(0x5B5360);
    t.console = hex6(0x4A4450);
    t.controller = hex6(0x5B5360);
    t.tv_body = hex6(0x3A2A31);
    t.tv_screen = hex6(0x1E2440);
    t.lens = hex6(0x2B1F26);
    t.power_led = hex6(0x2FB06E);
    t.dex_body = hex6(0xE3101E);
    t.dex_lens = hex6(0x3D7BFF);
    t.dpad = hex6(0x3A2A31);
    t.start_select = hex6(0x776670);
    t.link_port = hex6(0x776670);
    t.link_cable = hex6(0x6E56CF);
    t.badge_case = hex6(0x2B1F26); // the band's colour
    return t;
}

Theme make_ultraball() {
    Theme t;
    t.id = U"ultraball";
    t.dark = true;
    t.bg = hex6(0x121114);
    t.texture = hex(0xF5C51808);
    t.surface = hex6(0x1D1C21);
    t.surface_alt = hex6(0x26252B);
    t.ink = hex6(0xF3F1EA);
    t.ink_muted = hex6(0xA8A49A);
    t.accent = hex6(0xF5C518);
    t.accent_ink = hex6(0x1B1B1E);
    t.accent_text = hex6(0xF5C518);
    t.band = hex6(0x0A0A0B);
    t.band_ink = hex6(0xF5F1E6);
    t.band_muted = hex6(0xB9B4A8);
    t.band_texture = hex(0xFFFFFF08);
    t.band_hover = hex(0xFFFFFF1C); // 11 % white: the band is almost black
    t.band_press = hex(0x00000066); // 40 % black: the press still shows on it
    t.h_bar = hex6(0xF5C518);
    t.focus = hex6(0xF5C518);
    t.focus_edge = hex6(0xFFF3C2);
    t.glow = hex(0xF5C51873);
    t.success = hex6(0x3DD68C);
    t.success_text = hex6(0x3DD68C);
    t.warning = hex6(0xFFA94D);
    t.warning_text = hex6(0xFFA94D);
    t.danger = hex6(0xFF5A6E);
    t.danger_fill = hex6(0xC8233A);
    t.danger_ink = hex6(0xFFFFFF);
    t.tab_on_bg = hex6(0xF5C518);
    t.tab_on_ink = hex6(0x1B1B1E);
    t.tab_underline = ColorF{0, 0}; // Ultra Ball: yellow pill, no underline
    t.toast_bg = hex6(0x26252B);
    t.toast_ink = hex6(0xF3F1EA);
    t.toast_muted = hex6(0xA8A49A);
    t.toast_link = hex6(0x9D8CFF);
    t.shell = hex6(0x2E2D33);
    t.shell_edge = hex(0xFFFFFF1A);
    t.screen_off = hex6(0x3B4A3A);
    t.shadow = hex(0x00000073);
    t.scrim = hex(0x00000099);
    t.modal_shadow = hex(0x00000073);
    t.cart_gb = hex6(0x74717C);
    t.cart_gba = hex6(0x5E5B66);
    t.gba_shell = hex6(0x3F3A6E);
    t.cart_n64 = hex6(0x6B6873);
    t.console = hex6(0x6B6873);
    t.controller = hex6(0x6B6873);
    t.tv_body = hex6(0x6B6873);
    t.tv_screen = hex6(0x14182B);
    t.lens = hex6(0x0A0A0B);
    t.power_led = hex6(0x3DD68C);
    t.dex_body = hex6(0x6B6873);
    t.dex_lens = hex6(0xF5C518);
    t.dpad = hex6(0xC9C5BC);
    t.start_select = hex6(0xA8A49A);
    t.link_port = hex6(0xA8A49A);
    t.link_cable = hex6(0x9D8CFF);
    t.badge_case = hex6(0x2A2930); // graphite, with the yellow rim of the lens
    return t;
}

} // namespace

const Theme& theme_pokeball() {
    static const Theme t = make_pokeball();
    return t;
}

const Theme& theme_ultraball() {
    static const Theme t = make_ultraball();
    return t;
}

const Theme& theme_by_id(StringView id) { return id == U"ultraball" ? theme_ultraball() : theme_pokeball(); }

ColorF colour_from_hex(const std::string& s, const ColorF& fallback) {
    if (s.size() != 7 || s[0] != '#') return fallback;
    uint32 v = 0;
    for (size_t i = 1; i < 7; i++) {
        const char c = s[i];
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) return fallback;
        v = v * 16 + (uint32)d;
    }
    return hex6(v);
}

double luminance(const ColorF& c) {
    auto lin = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * lin(c.r) + 0.7152 * lin(c.g) + 0.0722 * lin(c.b);
}

double contrast(const ColorF& a, const ColorF& b) {
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

namespace {
std::vector<std::pair<std::string, ColorF>>& game_colours() {
    static std::vector<std::pair<std::string, ColorF>> c;
    return c;
}
} // namespace

void set_game_colours(const std::vector<std::pair<std::string, std::string>>& id_and_hex) {
    auto& c = game_colours();
    c.clear();
    for (const auto& [id, h] : id_and_hex)
        if (h.size() == 7) c.emplace_back(id, colour_from_hex(h, label_stadium));
}

ColorF game_color(const std::string& id) {
    for (const auto& [gid, c] : game_colours())
        if (gid == id) return c;
    return label_stadium;
}

// Dark ink on a light band (yellow, gold, silver, leaf green), white on the others.
ColorF label_ink_on(const ColorF& band) { return luminance(band) > 0.35 ? label_ink_dark : label_ink; }

ColorF game_label_ink(const std::string& id) { return label_ink_on(game_color(id)); }

} // namespace pv::ui
