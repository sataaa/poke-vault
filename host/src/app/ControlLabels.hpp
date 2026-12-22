// The key caps drawn on the stage: which keyboard key or controller button works each button of
// the system a game runs on. The keys come from the same rules that write the emulators' configs
// (RetroArchConfig, DolphinSession), so a cap never names a key the game does not read. Controllers
// in the games are read by the game runtime's own profile and by Dolphin, never through Settings'
// controller column, so their caps are fixed per system. Plain rules, tested on their own.
#pragma once

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "InputMap.hpp"
#include "Stage.hpp"

namespace pv::app {

// The controls drawn: a Game Boy (also as a Super Game Boy), a Game Boy Advance, the Nintendo 64
// controller, the GameCube controller, the Game Boy Advance in a GameCube's port 2 and the Pokémon mini.
// The Nintendo DS: its buttons, and on a controller the right stick's cursor and the right trigger's
// touch (the mouse touches the bottom screen).
enum class ControlSet { GameBoy, GameBoyAdvance, N64, GameCube, GameCubeGba, PokemonMini, NintendoDs };

enum class Control {
    A, B, X, Y, Z, L, R, Start, Select,
    Up, Down, Left, Right,      // a handheld's D-pad, one cap on each arm
    Dpad, Stick, CStick,        // one cap for four keys (up, left, down, right)
    CUp, CDown, CLeft, CRight,  // the Nintendo 64's C buttons
    C, Shake, Power,            // the Pokémon mini's C button, its shake (the console shaken) and power button
    Cursor, Touch,              // the Nintendo DS's touch cursor (a controller's right stick) and touch (its right trigger)
    FastForward,                // the app's fast-forward toggle (no button of the console; the legend only)
    NextGame,                   // the app's switch to the next open game (the legend only)
};

// A part of an XInput controller, as the game runtime's profile and Dolphin read it.
enum class PadPart { None, A, B, X, Y, LB, RB, LT, RT, Menu, View, Dpad, LStick, RStick, L3, R3 };

struct ControlCap {
    Control control = Control::A;
    std::vector<int> keys; // virtual-key codes: one, or four (up, left, down, right); 0: no key
    PadPart pad = PadPart::None; // None: the keyboard only (the GameCube's Game Boy Advance)
};

// The controls of a handheld drawn with `shape` (a Super Game Boy has the Game Boy's).
ControlSet handheld_controls(ScreenShape shape);

// The caps of `set` for the player's keys (A, B, Select, Start, Right, Left, Up, Down; 0: none), as
// the game started with them.
std::vector<ControlCap> control_caps(ControlSet set, const std::array<int, kGbButtonCount>& keys);
// The same for a handheld whose controller the app reads: its A, B, Start and Select by the player's
// own controller buttons (`xinput`), its shoulders where those are free.
void bind_pad_caps(std::vector<ControlCap>& caps, const std::array<int, kGbButtonCount>& xinput);

// What a cap reads, in technical names (key_name: "X", "Enter", "←"; controller parts: "A", "LB",
// "D-pad", "L stick"). Four keys read as their names apart ("W A S D"); a control with no key reads
// "—". `controller`: the controller's part, or the keys when the control has none.
std::string cap_text(const ControlCap& c, bool controller);
const char* pad_part_name(PadPart p);
const char* control_name(Control c); // "A", "Start", "C↑"... for logs

// What a cap on the stage reads: short words for the long keys ("Bksp", "Num8"; four number-pad
// keys read "Num 8 4 5 6") and the controller's part ("D-pad", "LT", "L stick"). The words come
// from the app's string table (the defaults are its English ones); `other_key` names every other key
// (key_name when empty).
struct CapWords {
    std::string backspace = "Bksp", enter = "Enter", space = "Space", num = "Num{}";
    std::string dpad = "D-pad", left_stick = "L stick", right_stick = "R stick", menu = "Menu", view = "View";
    std::string left_trigger = "LT", right_trigger = "RT";
};
std::string cap_label_text(const ControlCap& c, bool controller, const CapWords& words,
                           const std::function<std::string(int)>& other_key = {});

// --- the legend: each button of the system, by its name on the console, paired with the key (or
// the controller's part) that works it. A handheld's four D-pad arms are one pair, as are the
// Nintendo 64's four C buttons; four arrow keys read as one word.
enum class GlyphTone { Face, Dpad, Pill, Dark, Blue, Green, Red, Yellow, Grey, Purple }; // the drawn button's colour
struct LegendPair {
    Control control = Control::A; // Dpad for a handheld's D-pad, CUp for the four C buttons
    std::string button;           // its name on the console: "A", "START", "✚", "C"
    std::string key;              // what works it: "X", "Enter", "Arrows", "W A S D"; a controller's "B", "Menu"
    GlyphTone tone = GlyphTone::Face;
    bool word = false;            // the name is a word (drawn as a pill, not a round button)
};
struct LegendWords {
    CapWords caps;
    std::string start = "START", select = "SELECT", power = "POWER", shake = "Shake", stick = "Stick", dpad = "✚", c = "C";
    std::string arrows = "Arrows";
    std::string touch = "Touch", mouse = "Mouse"; // the DS's touch screen, and what touches it without a controller
    std::string fast = "Fast";                     // fast-forward's pair: L3 on a controller, Ctrl+F on the keyboard
    std::string next = "Next game";                // the switch's pair, with two games or more: R3 on a controller
};
// The pairs of `set` in the order the legend reads them. `controller`: the controller's parts
// (a control the controller does not work, as the GameCube's Game Boy Advance, keeps its key).
std::vector<LegendPair> legend_pairs(ControlSet set, const std::vector<ControlCap>& caps, bool controller, const LegendWords& w = {},
                                     const std::function<std::string(int)>& other_key = {});
// Fast-forward's pair, after the console's: L3 on a controller (none when the player gave the left
// stick's press to a Game Boy button: `pad_button_free` false), Ctrl+F on the keyboard.
std::optional<LegendPair> fast_forward_pair(bool controller, bool pad_button_free, const LegendWords& w = {});
// The switch to the next open game: R3 on a controller, with two games or more (the keyboard's F1-F4
// are on the handhelds). None when the player gave that press to a Game Boy button.
std::optional<LegendPair> next_game_pair(bool controller, bool pad_button_free, int games, const LegendWords& w = {});
// The pairs as one line of text, for host.log and the checks: "(A) X · (B) Z · (START) Enter".
std::string legend_text(const std::vector<LegendPair>& pairs);
// What the legend line starts with: the game's name when more than one game runs (whose keys they
// are), else nothing.
std::string legend_title(const std::string& name, int running);
// The rows a legend takes when wrapped to `max_w`: how many pairs each row holds, in order, pairs
// `gap` apart. Empty when there is nothing, or one pair alone is wider than `max_w`.
std::vector<int> legend_rows(const std::vector<double>& widths, double gap, double max_w);

// The height of a legend row at layout scale `u` on a `display` display: 24 reference px, or its
// text's line (13 reference px; `line_ratio`: the font's line height over its size) and a little
// room, whichever is taller, but never taller than `band_h` less `margin` (the band it stands in).
constexpr double kLegendTextRef = 13;
double legend_row_height(double u, double display, double line_ratio, double band_h, double margin);

// --- a key pressed lights its drawn button
// The controls of `caps` that the keys held (`held(vk)`) work: a handheld's D-pad arms and the C
// buttons one by one, a control of four keys (a stick, a controller's D-pad) as one.
std::vector<Control> controls_held(const std::vector<ControlCap>& caps, const std::function<bool(int)>& held);
// The same for a controller: the parts it holds (a stick moved past its dead zone counts as held),
// with the D-pad's and the right stick's directions apart (a handheld's D-pad arms, the C buttons).
struct PadHeld {
    std::vector<PadPart> parts;
    bool up = false, down = false, left = false, right = false;             // the D-pad
    bool c_up = false, c_down = false, c_left = false, c_right = false;     // the right stick
};
std::vector<Control> controls_held_pad(const std::vector<ControlCap>& caps, const PadHeld& held);
// A button's light: full while held, then fading out over kPressGlow seconds; without animations
// it goes out at once (it still lights for every frame the key is held).
constexpr double kPressGlow = 0.12;
double press_glow(double level, bool held, double dt, bool animations);

// A controller's state as the on-screen controls read it, and whether it is input: a button, the
// hat, a stick past `dead_zone` or a trigger past half. A generic controller's sticks rest further
// off centre, so it gets the larger dead zone.
constexpr double kXInputDeadZone = 0.5, kGenericDeadZone = 0.8;
struct PadReading {
    bool button = false, hat = false;
    double left_x = 0, left_y = 0, right_x = 0, right_y = 0, left_trigger = 0, right_trigger = 0;
};
bool pad_reading_active(const PadReading& r, double dead_zone);
// The controllers' rising edges: true when a controller seen before went from rest to input this
// frame. A controller seen for the first time only records its state (a button or stick already
// held then is no press). `held`: each controller's state last frame, by its key; `now`: this
// frame's (controllers gone are forgotten).
bool pad_pressed_now(std::vector<std::pair<int, bool>>& held, const std::vector<std::pair<int, bool>>& now);

// Cap boxes for checks: whether every box lies inside `area`, none meets another and none meets
// any of `keep_off` (a game picture, a lens). Edges touching do not count.
struct CapBox {
    double x = 0, y = 0, w = 0, h = 0;
};
// `why` (optional) names the first box that does not fit and what it meets, by index.
bool caps_fit(const std::vector<CapBox>& caps, const CapBox& area, const std::vector<CapBox>& keep_off, std::string* why = nullptr);

} // namespace pv::app
