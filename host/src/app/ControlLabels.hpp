// The key caps drawn on the stage: which keyboard key or controller button works each button of
// the system a game runs on. The keys come from the same rules that write the emulators' configs
// (RetroArchConfig, DolphinSession), so a cap never names a key the game does not read. Controllers
// in the games are read by the game runtime's own profile and by Dolphin, never through Settings'
// controller column, so their caps are fixed per system. Plain rules, tested on their own.
#pragma once

#include <array>
#include <functional>
#include <string>
#include <vector>

#include "InputMap.hpp"

namespace pv::app {

// The controls drawn: a Game Boy (also as a Super Game Boy), a Game Boy Advance, the Nintendo 64
// controller, the GameCube controller, the Game Boy Advance in a GameCube's port 2 and the Pokémon mini.
enum class ControlSet { GameBoy, GameBoyAdvance, N64, GameCube, GameCubeGba, PokemonMini };

enum class Control {
    A, B, X, Y, Z, L, R, Start, Select,
    Up, Down, Left, Right,      // a handheld's D-pad, one cap on each arm
    Dpad, Stick, CStick,        // one cap for four keys (up, left, down, right)
    CUp, CDown, CLeft, CRight,  // the Nintendo 64's C buttons
    C, Shake, Power,            // the Pokémon mini's C button, its shake (the console shaken) and power button
};

// A part of an XInput controller, as the game runtime's profile and Dolphin read it.
enum class PadPart { None, A, B, X, Y, LB, RB, LT, RT, Menu, View, Dpad, LStick, RStick };

struct ControlCap {
    Control control = Control::A;
    std::vector<int> keys; // virtual-key codes: one, or four (up, left, down, right); 0: no key
    PadPart pad = PadPart::None; // None: the keyboard only (the GameCube's Game Boy Advance)
};

// The caps of `set` for the player's keys (A, B, Select, Start, Right, Left, Up, Down; 0: none), as
// the game started with them.
std::vector<ControlCap> control_caps(ControlSet set, const std::array<int, kGbButtonCount>& keys);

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
bool caps_fit(const std::vector<CapBox>& caps, const CapBox& area, const std::vector<CapBox>& keep_off);

} // namespace pv::app
