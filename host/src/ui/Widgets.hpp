// Drawing helpers shared by every screen: the textured background, bands,
// text, pill buttons, focus ring, Poké Ball icon, cartridges and so on.
// Sizes are given in reference pixels (1920x1080 window) and scaled by Ui::u.
#pragma once

#include <Siv3D.hpp>

#include <memory>

#include "Theme.hpp"

namespace pv::ui {

enum class Sfx { Tick, Seat, PowerOn, PowerOff, Prompt, Chime, Error, Count };

struct Ui {
    const Theme* t = &theme_pokeball();
    double u = 1.0; // layout scale
    // Engine objects can exist only while the engine runs, so the font lives
    // behind a pointer: set in Main() after start-up, released before it returns.
    std::unique_ptr<Font> font_ptr;
    std::unique_ptr<Font> fallback_ptr; // glyphs Kosugi Maru lacks (é, ·, —)
    const Font& font() const { return *font_ptr; }
    bool animations = true;
    bool sounds = true;
    double ui_volume = 0.6;
    Array<Audio> sfx;
    bool mouse_consumed = false; // a modal or menu ate this frame's click
    // The UI clock: every animation advances by `dt` in a frame. It is the frame's time, or a
    // fixed step for pictures of the motion (the --ui-step test option).
    double dt = 0;
    double clock = 0; // the sum of every dt so far

    double px(double v) const { return v * u; }
    // Animation length: the given seconds, or an instant cut when animations are off.
    double dur(double seconds) const { return animations ? seconds : 0.0; }
    void play(Sfx s) const;
};

extern Ui g_ui;

inline double px(double v) { return g_ui.px(v); }
inline const Theme& T() { return *g_ui.t; }

double ease_out(double t);
double clamp01(double t);
ColorF with_alpha(const ColorF& c, double a);

// Text in Kosugi Maru. `size` is in reference pixels.
RectF text(const String& s, double size, const Vec2& top_left, const ColorF& color);
RectF text_center(const String& s, double size, const Vec2& center, const ColorF& color);
RectF text_left_center(const String& s, double size, const Vec2& left_center, const ColorF& color);
RectF text_right_center(const String& s, double size, const Vec2& right_center, const ColorF& color);
double text_width(const String& s, double size);
// Draws `s` shrunk (down to min_size) or ellipsised so it fits max_width.
RectF text_fit(const String& s, double size, double min_size, const Vec2& left_center, double max_width,
               const ColorF& color);
// Word-wrapped text inside `area`.
void text_box(const String& s, double size, const RectF& area, const ColorF& color);

void draw_texture_pattern(const RectF& area, const ColorF& stroke);
void draw_background(const RectF& area);

void focus_ring(const RoundRect& r);
void focus_ring_circle(const Circle& c);
void soft_shadow(const RoundRect& r, double blur, double offset_y, const ColorF& color);

enum class ButtonKind { Primary, Secondary, Danger, DangerFilled };
// A pill button; returns true when clicked (and not consumed by a modal).
bool pill_button(const RectF& r, const String& label, ButtonKind kind, bool focused = false, bool enabled = true,
                 double font_size = 24);
double pill_width(const String& label, double font_size, double padding_x);

// Hit test that respects modal consumption.
bool hovered(const RectF& r);
bool clicked(const RectF& r);

void ball_icon(const Vec2& center, double radius, const ColorF& top);
void ultra_ball_icon(const Vec2& center, double radius);
void h_bar(const RectF& area); // Ultra Ball header motif

// A card with a header band (kicker + title + ball). Returns the body rect.
RectF card_with_header(const RectF& card, const String& kicker, const String& title, const ColorF& ball_color,
                       double header_h = 128);

struct CartArt {
    std::string game_id;
    String kicker, name; // label header lines
    String line1, line2; // label body lines (shelf size only)
    bool n64 = false;
};
// Draws a cartridge into `r` (its outer box). `scale` is r.w / shelf width.
void draw_cartridge(const RectF& r, const CartArt& art, bool small);

bool toggle_switch(const RectF& r, bool on, bool focused);
// Horizontal slider, value 0..100. Returns true while the value changes.
bool slider(const RectF& r, int& value, bool focused, bool& dragging);
// A chip; returns true when clicked.
bool chip(const RectF& r, const String& label, bool active, bool focused);

// The minimised Pokédex on the right window edge.
RectF pokedex_dock_rect();
void pokedex_dock(int owned, int total, bool focused);

void toast(const String& message, double alpha);
// Link cable toast: an icon disc, the message and the two games in muted text.
void link_toast(const String& message, const String& games, double alpha);
// The little cable with a plug at each end, centred on `c`.
void cable_icon(const Vec2& c, double scale, const ColorF& color);

} // namespace pv::ui
