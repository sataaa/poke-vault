// Drawing helpers shared by every screen: the textured background, bands,
// text, pill buttons, focus ring, Poké Ball icon, cartridges and so on.
// Sizes are given in reference pixels (1920x1080 window) and scaled by Ui::u.
#pragma once

#include <Siv3D.hpp>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "../app/Catalogue.hpp"
#include "../app/HostNav.hpp"
#include "../app/ToastLayout.hpp"
#include "Interaction.hpp"
#include "Theme.hpp"

namespace pv::ui {

enum class Sfx { Tick, Seat, PowerOn, PowerOff, Prompt, Chime, Error, Count };

struct Ui {
    const Theme* t = &theme_pokeball(); // until the app applies the player's theme
    double u = 1.0; // layout scale
    double display = 1.0; // the display scale (the window's dpi / 96): the text floor grows with it
    bool text_floor_on = true; // off while a drawn object (a cart, a device) prints its own markings
    bool label_floor = false;  // a label shrinking to fit: it keeps the label floor
    // The page: the window's inside below the app's own title strip, where every screen is laid
    // out and drawn (its top left is 0,0 while drawing). page_top: where it starts in the window.
    Size page{1280, 720};
    int page_top = 0;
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
    double hint_left = -1; // where the hint bar starts (physical px; < 0: its own margin)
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
    // This frame's host navigation presses from the controllers allowed to move the host UI
    // (app::nav bits); read them through the nav_* functions below.
    uint32 pad_nav = 0;
    // This frame's Tab or Shift+Tab, as the arrow it stands for on this page (app::nav bits).
    uint32 tab_nav = 0;
    // The device used last for the host UI, for the hint bar: a controller (of this kind) or the keys.
    bool pad_last = false;
    app::ControllerKind pad_last_kind = app::ControllerKind::XInput;
    app::nav::HintDevice hint_device = app::nav::HintDevice::Keys; // whose names the hint bar shows
    // Checks only: this frame's left button instead of the real one (a simulated click).
    std::optional<ix::Pointer> test_pointer;
    // The one tooltip of the frame (see tooltip_offer).
    struct TipOffer {
        uint64 key = 0;
        RectF anchor;
        String text;
        bool focused = false;
        double delay = ix::kTooltipDelay;
    } tip;
    ix::TooltipClock tip_clock;

    double px(double v) const { return v * u; }
    // Animation length: the given seconds, or an instant cut when animations are off.
    double dur(double seconds) const { return animations ? seconds : 0.0; }
    void play(Sfx s, double volume = 1.0) const; // volume: a share of the UI volume
};

extern Ui g_ui;

inline double px(double v) { return g_ui.px(v); }
// The page's size, for layout (never the window's: the title strip is above the page).
inline int page_w() { return g_ui.page.x; }
inline int page_h() { return g_ui.page.y; }
inline Size page_size() { return g_ui.page; }
inline Rect page_rect() { return Rect{0, 0, g_ui.page}; }
inline const Theme& T() { return *g_ui.t; }

// The motion tokens' cubic ease-out (Interaction.hpp).
inline double ease_out(double t) { return motion::ease_out(t); }
inline double clamp01(double t) { return motion::clamp01(t); }
ColorF with_alpha(const ColorF& c, double a);

// Text in Kosugi Maru. `size` is in reference pixels; the drawn size never goes below the text
// floor (app::page), except for markings printed on drawn objects (see ArtText).
// The physical size of text of this reference size, and the height of one of its lines.
double text_px(double size);
double line_height(double size);
// While it lives, text is the drawing's own (cart labels, device markings): it scales with the
// drawing and keeps no floor of the page's (the drawings keep their own, kTextFloorPx).
// While it lives, everything is laid out `k` times its size (a toast in a fullscreen game's
// margin): the boxes shrink, the text too but never below the floor.
// While it lives, the toasts take the form a fullscreen game's margin (or a crowded stage) leaves
// room for: at most `room` px wide (0: the page), the narrow form (picture on top), the description
// one size smaller, the words' column as wide as the page, or the description left out.
struct ToastForm {
    double room = 0;
    bool narrow = false, small_desc = false, wide_column = false, terse = false;
    bool thin = false; // a margin too thin for the narrow form: the badge and the title's start
};
inline ToastForm g_toast_form;
struct ScopedToastForm {
    ToastForm was;
    explicit ScopedToastForm(const ToastForm& f) : was(g_toast_form) { g_toast_form = f; }
    ~ScopedToastForm() { g_toast_form = was; }
    ScopedToastForm(const ScopedToastForm&) = delete;
    ScopedToastForm& operator=(const ScopedToastForm&) = delete;
};
struct ScopedLayoutScale {
    double was;
    explicit ScopedLayoutScale(double k) : was(g_ui.u) { g_ui.u *= k; }
    ~ScopedLayoutScale() { g_ui.u = was; }
    ScopedLayoutScale(const ScopedLayoutScale&) = delete;
    ScopedLayoutScale& operator=(const ScopedLayoutScale&) = delete;
};
struct ArtText {
    bool was;
    ArtText() : was(g_ui.text_floor_on) { g_ui.text_floor_on = false; }
    ~ArtText() { g_ui.text_floor_on = was; }
    ArtText(const ArtText&) = delete;
    ArtText& operator=(const ArtText&) = delete;
};
RectF text(const String& s, double size, const Vec2& top_left, const ColorF& color);
RectF text_center(const String& s, double size, const Vec2& center, const ColorF& color);
RectF text_left_center(const String& s, double size, const Vec2& left_center, const ColorF& color);
RectF text_right_center(const String& s, double size, const Vec2& right_center, const ColorF& color);
double text_width(const String& s, double size);
// Draws `s` shrunk (down to min_size) or ellipsised so it fits max_width.
RectF text_fit(const String& s, double size, double min_size, const Vec2& left_center, double max_width,
               const ColorF& color);
// Word-wrapped text inside `area`, each line from its left edge or centred.
void text_box(const String& s, double size, const RectF& area, const ColorF& color, bool centred = false);
// The height text_box needs to show all of `s` at that width (one line at least).
double text_box_height(const String& s, double size, double width);

// Lines of a dialog's body, stacked from the top with the height each needs: the card grows so
// that every line shows whole.
struct DialogLine {
    String text;
    double size;
    ColorF color;
    double gap_before; // design pixels
};
double dialog_lines_height(const std::vector<DialogLine>& lines, double w);
// `bottom`: nothing is drawn below it (a line that would reach under it ends in "…").
void draw_dialog_lines(const std::vector<DialogLine>& lines, double x, double y, double w, double bottom = 1e9);
// The card of a dialog whose body is `lines`, `width` design pixels wide, centred in a W x H page:
// header 128, lines from 26 below it, then the buttons.
RectF dialog_card(double width, const std::vector<DialogLine>& lines, double W, double H);

void draw_texture_pattern(const RectF& area, const ColorF& stroke);
void draw_background(const RectF& area);

// The keyboard focus ring: only while focus is visible (after keys, not after the mouse).
void focus_ring(const RoundRect& r);
// The same on a shape filled with `fill`: where the fill is the ring's own colour (a chosen chip in
// the Ultra Ball theme) a gap of the page parts them, so the ring still stands out.
void focus_ring(const RoundRect& r, const ColorF& fill);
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
// Host navigation: a key, or the same meaning pressed on a controller that may move the host UI.
inline bool pad_pressed(app::nav::Button b) { return (g_ui.pad_nav & app::nav::bit(b)) != 0; }
inline bool tab_pressed(app::nav::Button b) { return (g_ui.tab_nav & app::nav::bit(b)) != 0; }
inline bool nav_up() { return KeyUp.down() || pad_pressed(app::nav::Button::Up) || tab_pressed(app::nav::Button::Up); }
inline bool nav_down() { return KeyDown.down() || pad_pressed(app::nav::Button::Down) || tab_pressed(app::nav::Button::Down); }
inline bool nav_left() { return KeyLeft.down() || pad_pressed(app::nav::Button::Left) || tab_pressed(app::nav::Button::Left); }
inline bool nav_right() { return KeyRight.down() || pad_pressed(app::nav::Button::Right) || tab_pressed(app::nav::Button::Right); }
// The modifiers held now, and Enter / Space / Tab pressed as themselves (not Alt+Enter, Ctrl+Tab...).
inline app::KeyMods key_mods() {
    return app::KeyMods{KeyControl.pressed(), KeyAlt.pressed(), KeyShift.pressed(),
                        Input{InputDeviceType::Keyboard, 0x5B}.pressed() || Input{InputDeviceType::Keyboard, 0x5C}.pressed()};
}
inline bool key_enter() { return KeyEnter.down() && app::plain_key(app::vk::Enter, key_mods()); }
inline bool key_space() { return KeySpace.down() && app::plain_key(app::vk::Space, key_mods()); }
inline bool key_tab() { return KeyTab.down() && app::plain_key(app::vk::Tab, key_mods()); }
inline bool nav_enter() { return key_enter() || pad_pressed(app::nav::Button::Confirm); }
inline bool nav_back() { return KeyEscape.down() || pad_pressed(app::nav::Button::Back); }
uint64 key_of(const RectF& r);
// A scissor rectangle for `r` drawn under the current transform's shift (scissors ignore transforms).
inline Rect page_clip(const RectF& r) {
    const Mat3x2 m = Graphics2D::GetLocalTransform();
    return r.movedBy(m._31, m._32).asRect();
}
Feel feel(const RectF& r, bool enabled = true);
Feel feel(uint64 key, bool over, bool enabled = true);
bool clicked(const RectF& r); // feel(r).fired
// For the window checks, off unless a check option turns it on: the enabled clickables of the last
// whole frame, in page coordinates, each once. feel(RectF) records its rectangle; a control that
// asks feel(key, over) records its own with note_clickable (the shelf, the top row, the quick mute
// and the speakers do; the Transfer Pak picker and the cable ends, never on the library page, do not).
void record_clickables(bool on);
void note_clickable(const RectF& r);
const Array<RectF>& clickables_last_frame();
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
// The theme's emblem (its BrandMark, or its picture): a Poké Ball with `top` above, an Ultra Ball, or
// a plain disc of `top`. theme_mark: that of another theme (Settings' theme chips).
void brand_mark(const Vec2& center, double radius, const ColorF& top);
void theme_mark(const Theme& t, const Vec2& center, double radius, const ColorF& top);
void h_bar(const RectF& area); // Ultra Ball header motif

// A card with a header band (kicker + title + ball). Returns the body rect.
RectF card_with_header(const RectF& card, const String& kicker, const String& title, const ColorF& ball_color,
                       double header_h = 128);

// How a game is drawn: its console's form (games.json "consoles").
enum class CartForm { GameBoy, Gba, N64, Disc, Ds, Mini };
CartForm cart_form(const std::string& form);

struct CartArt {
    std::string game_id;
    String kicker, name; // label header lines
    String line1, line2; // label body lines (large size only)
    String short_name;   // the name on small labels, spines and cases (games.json looks "short")
    CartForm form = CartForm::GameBoy;
    ColorF shell{0.73, 0.71, 0.74}; // the real plastic (a disc: its face)
    ColorF back{0, 0, 0, 0};       // a two-coloured shell's other half (alpha 0: none)
    bool clear = false;            // translucent plastic: a lighter inner shading
    // The real label as flat colours (games.json "looks"; empty: the app's own label). Areas are
    // fractions of the label; alpha 0: none.
    struct Band {
        ColorF colour;
        double from = 0, to = 1;
    };
    std::vector<Band> label;
    ColorF title_colour{0, 0, 0, 0};
    ColorF title_ink{0, 0, 0, 0};   // the ink it is printed in (app::title_ink: 3:1 at least)
    ColorF title_plate{0, 0, 0, 0}; // a plate behind it where no ink stands out from all under it
    bool title_outline = false;     // a thin edge in the other ink (under 4.5:1)
    RectF title_area{0, 0, 1, 1};
    ColorF mascot{0, 0, 0, 0};
    RectF mascot_area{0, 0, 0, 0};
    ColorF strip{0, 0, 0, 0};      // the plastic or strip below the label
    ColorF spine{0, 0, 0, 0};      // the label's main colour, for its spine
    ColorF disc_hub{0, 0, 0, 0}, disc_logo{0, 0, 0, 0}; // a GameCube disc's hub and logo
    ColorF case_colour{0.07, 0.07, 0.07};
    bool gba() const { return form == CartForm::Gba; }
    bool tv() const { return form == CartForm::N64 || form == CartForm::Disc; }
};
// A game's cart as games.json describes it, its label from the title.
CartArt cart_art(const app::CatalogGame& game);
// Reference sizes of a cartridge (large: the stage's flight; small: the top row, the pickers).
double cart_ref_w(const CartArt& art, bool small);
double cart_ref_h(const CartArt& art, bool small);
// Draws a cartridge (or a disc) into `r` (its outer box).
void draw_cartridge(const RectF& r, const CartArt& art, bool small);
// Draws a game standing on the library shelf into `r` (app::shelf::item_size): a cartridge, or a
// disc half out of its case.
void draw_shelf_item(const RectF& r, const CartArt& art);
// Draws a game standing as a spine into `r` (app::shelf::spine_size): its end in the shell's
// colour (a disc: its case's), the game's colour band with the name read top to bottom.
void draw_spine(const RectF& r, const CartArt& art);
// The smallest type the shelf and the carts print, in physical px (reference px = this / Ui::u).
constexpr double kTextFloorPx = 12;

// A status pill: one look for every status mark (signed in, achievements off, in cartridge, in use,
// its own controller). Ok green, Warn amber, Off grey; an icon, then a word that never goes below the
// text floor. `h`: its height (physical px), `size`: the word's reference size. `on_band`: on the dark
// title band. Anchored at its left centre, or its right centre with `right_align`. Returns its rectangle.
enum class Tone { Ok, Warn, Off };
enum class PillIcon { None, Star, StarCrossed, Pad };
double status_pill_width(PillIcon icon, const String& text, double h, double size);
RectF status_pill(const Vec2& anchor, bool right_align, Tone tone, PillIcon icon, const String& text, double h, double size,
                  bool on_band = false);

bool toggle_switch(const RectF& r, bool on, bool focused);
// Horizontal slider, value 0..100. Returns true while the value changes.
bool slider(const RectF& r, int& value, bool focused, bool& dragging);
// A chip; returns true when clicked.
bool chip(const RectF& r, const String& label, bool active, bool focused);

// The minimised Pokédex on the right window edge.
RectF pokedex_dock_rect();
void pokedex_dock(int owned, int total, bool focused);

// Toasts, drawn with their top centre at `at`; their sizes (physical px) for laying them out first.
SizeF toast_size(const String& message);
SizeF link_toast_size(const String& message, const String& games);
SizeF action_toast_size(const String& message, const String& action);
RectF toast(const String& message, double alpha, const Vec2& at);
// A toast with an action at its right end ("Undo"). Returns the action's rectangle (its pill).
RectF action_toast(const String& message, const String& action, double alpha, const Vec2& at, bool focused, const Feel* f);
// Where action_toast puts its action pill, before it is drawn (to ask feel() for it once).
RectF action_toast_button(const String& message, const String& action, const Vec2& at);

// Tooltips: a control offers its tip each frame it is hovered (or focused); the tip of the one
// offered last shows after the hover delay (at once when focused), beside the control and never
// over a box in `avoid` (the live game screens). draw_tooltip runs once, at the end of the frame.
void tooltip_offer(uint64 key, const RectF& anchor, const String& text, bool focused, double delay = ix::kTooltipDelay);
// True when a tip was drawn; `logged`: what host.log last said (checks).
bool draw_tooltip(const std::vector<RectF>& avoid);

// The button hint bar: one item per action, the key or controller glyph then its meaning.
struct Hint {
    String key;    // keyboard name ("Enter"), empty: none on the keyboard
    String pad;    // controller name ("A", "LB"), empty: none on a controller
    String label;  // "Play"
};
// The hint band's height (app::page) on this page, in physical px.
double hint_band_h();
// Bottom-left in the hint band, for the device used last. Returns its rectangle (empty when
// nothing was drawn); `measure`: only where it would be, nothing drawn.
// `backed`: over a scrim, one surface pill behind the whole bar keeps its labels readable.
RectF hint_bar(const std::vector<Hint>& hints, bool measure = false, bool backed = false);
// Link cable toast: an icon disc, the message and the two games in muted text (in the narrow form
// of g_toast_form: the cable on top, the words wrapped under it; 0 wide when it has no room).
// Returns where it is drawn.
RectF link_toast(const String& message, const String& games, double alpha, const Vec2& at);
// An unlock's toast (also a folded or summed-up one): the picture square (drawn by `picture`, given
// the square and the whole toast: its badge as its moment plays, or a star), its title, the
// achievement's description wrapped whole under it, a small line (the game), and the game's bar
// ticking from `from` to `to` as `bar` goes 0..1. A celebration's words crossfade in (`line` 0..1).
// Sized for all its words from the start (both sets), so it never changes size (and never moves
// over a game) as it plays; it grows taller rather than cutting a word. The form follows
// g_toast_form (the narrow form: the picture on top, the words centred under it).
struct MomentToast {
    String message, detail;   // the title and the small line (the game; "" none)
    String message2, detail2; // a celebration's words (empty: none)
    String description;       // the achievement's description ("" none)
    String tag_kind, tag_name; // a subset's unlock: its tag above the title ("Bonus", the subset's name; "" none)
    double from = 0, to = 0;  // the bar's shares of the set (to 0: no bar)
    bool pin = false;         // room on the right for the pin (beaten)
    bool burst = false;       // room for the stars (completed, mastered)
};
// Its layout, kept until the next frame at least (do not hold it longer).
const app::toastlayout::Layout& moment_toast_layout(const MomentToast& m);
SizeF moment_toast_size(const MomentToast& m);
bool moment_toast_whole(const MomentToast& m); // every word shows (for the checks)
RectF moment_toast(const MomentToast& m, double alpha, const Vec2& at, double line, double bar,
                   const std::function<void(const RectF& picture, const RectF& toast)>& picture);
// A subset's tag, as RetroAchievements marks one (in our own drawing): a yellow chip with dark ink,
// its kind on a lighter part ending in a notch, then the subset's name; text at reference size
// `size`, its left edge and vertical centre at `left_center`. With `max_w` > 0 the name is cut with
// "…" to keep within it. Returns where it is drawn.
RectF subset_tag(const Vec2& left_center, const String& kind, const String& name, double size, double max_w = 0, double alpha = 1);
double subset_tag_width(const String& kind, const String& name, double size);
// The same at a text size in physical px, its top left at `at` (as a toast lays it out).
void draw_subset_tag(const app::toastlayout::Tag& tag, const Vec2& at, double alpha = 1);
// The star disc of an unlock toast without a badge, in its picture square.
void unlock_star(const RectF& square);
// A Poké Ball as the app draws it, tipped by `tilt` radians about its bottom, `turn` wide (1 flat),
// its button lit by `glow` (0..1) as it clicks shut.
void catch_ball(const Vec2& c, double r, const ColorF& top, double tilt, double turn, double glow);
// The little cable with a plug at each end, centred on `c`.
void cable_icon(const Vec2& c, double scale, const ColorF& color);

} // namespace pv::ui
