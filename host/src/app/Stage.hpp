// Rules of the running-games stage: up to four handhelds side by side, which
// one has focus, how big each is drawn and where, which input reaches which
// game and how loud each one is. Plain rules, no Windows or Siv3D code, so
// they can be tested on their own.
#pragma once

#include <cstdint>
#include <vector>

#include "InputMap.hpp"

namespace pv::app {

constexpr int kMaxHandhelds = 4;
constexpr int kShortWindowHeight = 960; // below this every handheld is drawn at 2x

// Whether another game may start while `running` handhelds are on the stage.
bool can_start_another(int running);

// --- focus (handheld indices, left to right in start order; -1 = none)

// A new handheld goes to the right of the others and takes focus.
int focus_after_start(int count_after);
// The handheld at `removed` left the stage; `count_after` remain. Indices to its
// right shift left. If it had focus, its left neighbour takes it (else the right one).
int focus_after_stop(int focus, int removed, int count_after);
// `from` if that handheld is live, else the nearest live one (the left one on a
// tie), or -1 when none is live.
int nearest_live(const std::vector<bool>& live, int from);
// F1-F4 (`key` 0..3) focus handheld 1-4; a key with no handheld changes nothing.
int focus_for_fkey(int key, int count, int focus);
// What F1-F4 does: the key of another handheld focuses it, the key of the one that
// already has the keyboard opens or closes its menu, like a click on it. `at_games`:
// the stage is shown and the keyboard is with the games (or with that menu).
enum class FkeyAction { None, Focus, ToggleMenu };
FkeyAction fkey_action(int key, int count, int focus, bool at_games);

// --- layout (window pixels)

// Integer Game Boy scale for one handheld: 3x for one or two games; with three
// or four, the focused one at 3x and the others at 2x; everything at 2x below
// kShortWindowHeight. Windows taller than 1080 px multiply it (2160 px: 6x / 4x).
// Never below 2x.
int handheld_scale(int count, int index, int focus, int window_h);
// Shell size of a handheld drawn at `scale` (the 3x shell is 580 x 712).
double shell_width(int scale);
double shell_height(int scale);

struct StageSlot {
    int scale = 2;
    double x = 0; // left edge of the shell
    double w = 0; // shell width
};
// Places `count` handhelds left to right, centred, at most 200 px apart (per
// 1080 px of height). When the 3x focused handheld does not fit beside the
// others, it drops to 2x too; if even that does not fit, they overlap rather
// than leave the window.
std::vector<StageSlot> stage_layout(int count, int focus, double window_w, int window_h);

// --- input routing

// A controller as the stage knows it: kind and index folded into one key.
int pad_key(ControllerKind kind, int index);

struct PadState {
    int key = -1;
    uint32_t mask = 0; // Game Boy buttons it holds right now
};

struct InputRouting {
    bool window_active = false;     // nothing reaches a game while the window is in the background
    bool keyboard_to_focus = false; // the host UI is not using the keyboard
    bool pads_to_games = false;     // assigned controllers may play (stage shown, no dialog)
    int focus = -1;
    uint32_t keyboard = 0;          // Game Boy buttons held on the keyboard
    int settings_pad = -1;          // the Settings controller; -1: none chosen, every unassigned one follows focus
    std::vector<PadState> pads;     // connected controllers
    std::vector<int> assigned;      // per handheld: the key of its own controller, or -1
    std::vector<bool> live;         // per handheld: booting or running (not powering off)
    int menu_pad = -1;              // the controller that has a handheld menu open: it and the keyboard reach no game
};

// Which assignments survive: each handheld's own controller key (or -1), with
// any controller that is no longer connected dropped (-1).
std::vector<int> surviving_assignments(const std::vector<int>& assigned, const std::vector<int>& connected);

// The pad state each handheld receives. The keyboard and the Settings
// controller (or every unassigned one) drive the focused handheld only; a
// controller assigned to a handheld drives that one only, focused or not.
std::vector<uint32_t> route_input(const InputRouting& r);

// The handheld a controller plays: its own one, else the focused one when it is
// allowed to (the Settings controller, or any when none is chosen). -1: none.
int pad_target(const InputRouting& r, int pad);

// The controller button that opens the menu of the handheld it plays: the right
// stick pressed in (XInput), button 11 on other controllers. -1 when the player
// bound that button to a Game Boy button.
int menu_button(const Bindings& b, ControllerKind kind);

// Buttons still held from a menu that has closed. No game sees them until they
// are released: `hidden` starts as what was held then and loses each bit that is
// released. Returns what is left of `held`.
uint32_t without_hidden(uint32_t& hidden, uint32_t held);

// --- link cable

struct StagePoint {
    double x = 0, y = 0;
};
struct CableEnds {
    StagePoint a, b;      // centres of the two ports it is plugged into
    bool a_is_left = true; // `a` is the handheld further left
};
// The facing ports of two handhelds whose shells start at (ax, ay) and (bx, by),
// drawn at Game Boy scales ka and kb (animated scales are fractions).
CableEnds cable_ends(double ax, double ay, double ka, double bx, double by, double kb);
// Point of the hanging cable between `from` and `to`, t = 0..1. `sag`: how far its middle hangs down.
StagePoint cable_point(StagePoint from, StagePoint to, double sag, double t);
double distance_to_segment(StagePoint p, StagePoint a, StagePoint b);

// --- sound

// Only the focused handheld is audible, and not while it powers off.
bool is_audible(int index, int focus, bool powering_off);
// Moves a 0..1 fade level toward `target`; a full fade takes `seconds` (0 = instant).
double fade_toward(double level, double target, double dt, double seconds);
// The volume sent to a game at a given fade level.
int faded_volume(double level, int game_volume);

} // namespace pv::app
