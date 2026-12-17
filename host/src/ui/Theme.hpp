// Colour roles for the two themes. Every theme fills the same roles, and
// components only ever use roles, so switching theme swaps every colour.
#pragma once

#include <Siv3D.hpp>

#include <string>
#include <utility>
#include <vector>

namespace pv::ui {

// 0xRRGGBBAA -> ColorF
constexpr ColorF hex(uint32 rgba) {
    return ColorF{((rgba >> 24) & 0xFF) / 255.0, ((rgba >> 16) & 0xFF) / 255.0, ((rgba >> 8) & 0xFF) / 255.0,
                  (rgba & 0xFF) / 255.0};
}
constexpr ColorF hex6(uint32 rgb) { return hex((rgb << 8) | 0xFF); }

struct Theme {
    StringView id;
    bool dark = false;
    ColorF bg, texture, surface, surface_alt, ink, ink_muted;
    ColorF accent, accent_ink, accent_text;
    ColorF band, band_ink, band_muted, band_texture, h_bar;
    ColorF band_hover, band_press; // over a button of the title strip (on the band) under the pointer, pressed
    ColorF focus, focus_edge, glow;
    ColorF success, success_text, warning, warning_text;
    ColorF danger, danger_fill, danger_ink;
    ColorF tab_on_bg, tab_on_ink, tab_underline;
    ColorF toast_bg, toast_ink, toast_muted, toast_link;
    ColorF shell, shell_edge, screen_off, shadow, scrim, modal_shadow;
    // An unlock's metal: silver for softcore, gold for hardcore (never the games' ball colours).
    ColorF medal_silver = hex6(0xB8BEC8), medal_silver_edge = hex6(0x8A909B), medal_gold = hex6(0xE0A526), medal_gold_edge = hex6(0x9C6F0E);
    ColorF badge_case = hex6(0x3A2A31); // the achievements tab's case
    ColorF cart_gb, cart_gba, gba_shell, cart_n64, console, controller, tv_body, tv_screen, lens, power_led, dex_body, dex_lens, dpad, start_select, link_port, link_cable;
};

// How far a control that is shown but turned off fades (its colours times this alpha).
constexpr double kDisabledAlpha = 0.45;

const Theme& theme_pokeball();
const Theme& theme_ultraball();
const Theme& theme_by_id(StringView id);

// Theme-independent per-game colours.
namespace ball {
constexpr ColorF red = hex6(0xFF3B5C);
constexpr ColorF blue = hex6(0x3D7BFF);
constexpr ColorF yellow = hex6(0xFFD43B);
constexpr ColorF gold = hex6(0xE8B23A);
constexpr ColorF silver = hex6(0xC2C7D0);
constexpr ColorF crystal = hex6(0x9A5BE8);
constexpr ColorF ruby = hex6(0xD7263D);
constexpr ColorF sapphire = hex6(0x2952CC);
constexpr ColorF emerald = hex6(0x1FA36B);
constexpr ColorF firered = hex6(0xF2652C);
constexpr ColorF leafgreen = hex6(0x6CC04A);
constexpr ColorF outline = hex6(0x1A1A1A);
constexpr ColorF white = hex6(0xFFFFFF);
} // namespace ball
constexpr ColorF label_stadium = hex6(0x5B6B82);
constexpr ColorF label_ink = hex6(0xFFFFFF);
constexpr ColorF label_ink_dark = hex6(0x3A2A31);
constexpr ColorF label_body_ink = hex6(0x3A2A31);
constexpr ColorF label_body_muted = hex6(0x776670);

// "#RRGGBB" -> ColorF; `fallback` when it is not one.
ColorF colour_from_hex(const std::string& s, const ColorF& fallback);
// Relative luminance (WCAG) and the contrast ratio of two colours.
double luminance(const ColorF& c);
double contrast(const ColorF& a, const ColorF& b);
// The label band colours of the games (games.json "looks"), set when the catalogue loads.
void set_game_colours(const std::vector<std::pair<std::string, std::string>>& id_and_hex);
// Label header colour and its text colour for a game id: the game's band colour (slate when it
// has none), with dark ink on a light band and white on a dark one.
ColorF game_color(const std::string& game_id);
ColorF game_label_ink(const std::string& game_id);
ColorF label_ink_on(const ColorF& band);

} // namespace pv::ui
