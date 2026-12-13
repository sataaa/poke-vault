// Drawing helpers shared by every screen: the textured background, bands,
// text, pill buttons, focus ring, Poké Ball icon, cartridges and so on.
// Sizes are given in reference pixels (1920x1080 window) and scaled by Ui::u.
#pragma once

#include <Siv3D.hpp>

#include <memory>

#include "Interaction.hpp"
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
    // The window background drawn once (see draw_background); released with the font.
    struct BackgroundPicture {
        MSRenderTexture picture;
        double u = 0;
        ColorF bg, stroke;
    };
    std::unique_ptr<BackgroundPicture> background;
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
    // Focus rings show after keys and hide after the mouse moves or clicks (focus-visible).
    bool focus_visible = true;
    ix::PressMachine press; // the press of the left button, shared by every clickable
    ix::PointerTracker pointer_tracker;
    ix::Pointer pointer; // this frame's left button: read it through mouse_down/held/up

    double px(double v) const { return v * u; }
    // Animation length: the given seconds, or an instant cut when animations are off.
    double dur(double seconds) const { return animations ? seconds : 0.0; }
    void play(Sfx s, double volume = 1.0) const; // volume: a share of the UI volume
};

extern Ui g_ui;

inline double px(double v) { return g_ui.px(v); }
inline const Theme& T() { return *g_ui.t; }

// The motion tokens' cubic ease-out (Interaction.hpp).
inline double ease_out(double t) { return motion::ease_out(t); }
inline double clamp01(double t) { return motion::clamp01(t); }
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

// The keyboard focus ring: only while focus is visible (after keys, not after the mouse).
void focus_ring(const RoundRect& r);
void focus_ring_circle(const Circle& c);
// The same gold ring as a mark of selection (the selected cart): always shown.
void selection_ring(const RoundRect& r);
void soft_shadow(const RoundRect& r, double blur, double offset_y, const ColorF& color);

enum class ButtonKind { Primary, Secondary, Danger, DangerFilled };
// A pill button; returns true when clicked (and not consumed by a modal).
bool pill_button(const RectF& r, const String& label, ButtonKind kind, bool focused = false, bool enabled = true,
                 double font_size = 24);
double pill_width(const String& label, double font_size, double padding_x);

// Hit test that respects modal consumption.
bool hovered(const RectF& r);

// Every clickable goes through one press/release machine: it activates when the left button is
// released on it after being pressed on it, shows a pressed look meanwhile, and does nothing when
// the pointer leaves before the release. Hover and the pressed look are eased (motion tokens).
// Clickables are told apart by their rectangle, or by a key of their own.
struct Feel {
    bool over = false;  // the pointer is on it (and no other clickable holds the press)
    bool held = false;  // pressed and the pointer still on it
    bool fired = false; // released on it: activate now
    double hover = 0;   // eased hover level 0..1
    double press = 0;   // eased pressed level 0..1
};
// Starts a frame: the left button and the keys, for the press machine and focus-visible.
void begin_frame_input();
// The left button this frame. Unlike MouseL, it also counts the click that brought the window to
// the front while a game window had it.
inline bool mouse_down() { return g_ui.pointer.down; }
inline bool mouse_held() { return g_ui.pointer.held; }
inline bool mouse_up() { return g_ui.pointer.up; }
uint64 key_of(const RectF& r);
Feel feel(const RectF& r, bool enabled = true);
Feel feel(uint64 key, bool over, bool enabled = true);
bool clicked(const RectF& r); // feel(r).fired
bool held_now(const RectF& r); // this rectangle's press is held now (for a look drawn elsewhere)
// The hover overlay (white on filled shapes and dark themes, ink on light outlined ones) and the
// pressed overlay; the scale that squeezes a pressed pill about `center`.
void draw_hover(const RoundRect& shape, const Feel& f, bool filled);
void draw_pressed(const RoundRect& shape, const Feel& f);
inline void draw_feel(const RoundRect& shape, const Feel& f, bool filled) {
    draw_hover(shape, f, filled);
    draw_pressed(shape, f);
}
Mat3x2 press_squeeze(const Feel& f, const Vec2& center);

// A scrolling list or row on the shared scroller (Interaction.hpp): drag after the threshold,
// glide, rubber-band ends, catch, the eased wheel (sideways rows turn the wheel sideways),
// horizontal touchpad scroll 1:1 on rows. Offsets are in reference pixels.
enum class Axis { X, Y };
struct ScrollArea {
    scroll::Scroller s;
    double thumb_grab = -1;     // where the thumb was taken, while it is dragged
    // Once a frame, before the content is drawn: `view` takes the presses and the wheel, `max`
    // is the scrollable length, `step` one wheel notch; `live`: input reaches it.
    void update(const RectF& view, double max, Axis axis, double step, bool live);
    double offset() const { return s.offset(); }
    // A slider (or any control with its own drag) took this press.
    void disarm() { s.disarm(); }
};
// The draggable scrollbar of a vertical list beside `track`, for a view of `view_len` reference px.
void scrollbar(const RectF& track, ScrollArea& a, double view_len, bool live);
// Fades over the sides of `view` where content is hidden (`offset` and `max` in reference px).
void edge_fades(const RectF& view, Axis axis, double offset, double max, const ColorF& color);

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

void toast(const String& message, double alpha, bool top);
// Link cable toast: an icon disc, the message and the two games in muted text.
// Returns where it is drawn.
RectF link_toast(const String& message, const String& games, double alpha, bool top);
// The little cable with a plug at each end, centred on `c`.
void cable_icon(const Vec2& c, double scale, const ColorF& color);

} // namespace pv::ui
