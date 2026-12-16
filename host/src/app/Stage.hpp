// Rules of the running-games stage: up to four handhelds side by side, which
// one has focus, how big each is drawn and where, which input reaches which
// game and how loud each one is. Plain rules, no Windows or Siv3D code, so
// they can be tested on their own.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "InputMap.hpp"

namespace pv::app {

constexpr int kMaxHandhelds = 4;
constexpr int kShortWindowHeight = 960; // below this every handheld is drawn at 2x

// Where a handheld's game picture is, for a shell whose top left is (sx, sy) drawn at `hs` of the 3x
// reference: the Game Boy's 160x144 at 3x (480x432); a Game Boy Advance's 240x160 at 2x (480x320);
// a Super Game Boy's 256x224 with its border (8:7, 480x420); as wide and centred in the same place,
// so every handheld keeps the same footprint. Rounded to whole pixels.
enum class ScreenShape { GameBoy, GameBoyAdvance, SuperGameBoy };
struct ScreenRect {
    double x = 0, y = 0, w = 0, h = 0;
};
ScreenRect handheld_screen_rect(double sx, double sy, double hs, ScreenShape shape);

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
// Who should be the foreground window this frame: the host keeps it unless an event hands it over.
struct ForegroundState {
    bool host_foreground = false;  // the host window is the OS foreground
    bool game_foreground = false;  // a game window is (any game)
    bool focused_foreground = false; // the focused game's own window is
    bool keyboard = false;         // the focused game would get the keys (no host UI uses them)
    bool covered = false;          // host overlays cover the game windows
    bool window_shown = false;     // the focused game's window is shown and can take the foreground
    bool pending = false;          // a start, F1-F4 or a click on its handheld picked the focused game
    bool overlay_closed = false;   // an overlay opened over the focused game (which had the keys) closed
};
enum class ForegroundAction { None, ToHost, ToGame };
ForegroundAction foreground_action(const ForegroundState& s);
// Whether the focused game had the keys, to give them back when the host UI that took them closes
// (a menu, or Settings and back to the Library). Set while its window is in front or about to be;
// cleared only by a deliberate pick of the host (`host_pick`: a click on an empty part of the stage).
// A click that merely brings the host to the front keeps it.
bool keys_were_with_game(bool before, const ForegroundState& s, bool host_pick);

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

// --- Pokémon Stadium: the Nintendo 64 runs alone

// What picking a cartridge does.
enum class StartAction {
    Start,
    StartWhenEmpty, // a game of the other console is off, but has not left the stage yet
    Focus,          // it is already running
    Full,           // four handhelds run
    ConfirmStadium, // Stadium while Game Boys run: ask before turning them off
    ReplaceStadium, // a Game Boy game while Stadium runs: offer to turn Stadium off
    Wait,           // another start is waiting for games that are turning off
};
struct RunningGames {
    int handhelds = 0;
    bool stadium = false;
    bool this_one = false;      // the picked cartridge is one of them
    bool start_pending = false; // see PendingStart
    bool leaving = false;       // a game of the other console is off and leaving the stage
};
StartAction start_action(bool is_n64, const RunningGames& r);

// A start that waits until every running game is off. A game that ends other
// than cleanly cancels it.
class PendingStart {
public:
    void set(int game) { m_game = game; }
    void cancel() { m_game = -1; }
    bool waiting() const { return m_game >= 0; }
    void game_ended(bool cleanly) {
        if (!cleanly) cancel();
    }
    // The game to start now, or -1.
    int take(int running) {
        if (running > 0) return -1;
        const int game = m_game;
        m_game = -1;
        return game;
    }

private:
    int m_game = -1; // index of the installed game
};

struct StageRect {
    double x = 0, y = 0, w = 0, h = 0;
};
// Places a vertical volume control beside the shell or beneath its screen.
// An empty rectangle means there is no room clear of every game picture.
StageRect volume_panel(StageRect shell, const std::vector<StageRect>& screens, int selected,
                       double width, double height, double ui_scale);

struct TvLayout {
    double scale = 1;         // of everything belonging to the TV: 1 = the 800 x 600 screen
    double console_scale = 1; // of the console, which gives way when the window is short
    StageRect tv, screen, console, cart;
};
// The TV with the console centred below it, between the top row (`top`) and the
// bottom of the window. The screen is 2.5 times the console's 320 x 240 in a 1080 px
// high window, more in a higher one, and twice below kShortWindowHeight.
TvLayout tv_layout(double window_w, int window_h, double top);

// Which controller (its pad_key) plays which port of Stadium's console; -1: nobody.
using PortPads = std::array<int, 4>;
// The game runtime gives Stadium one player: port 1 is the XInput slot it was started with
// (`runtime_slot`, -1: none) and ports 2-4 are nobody's, so those controllers stay the host's.
PortPads stadium_ports(int runtime_slot);

// --- input routing

// A controller as the stage knows it: kind and index folded into one key.
int pad_key(ControllerKind kind, int index);

struct InputRouting {
    bool window_active = false;     // the host window is in front
    bool keyboard_to_focus = false; // the host UI is not using the keyboard
    bool pads_to_games = false;     // assigned controllers may play (stage shown, no dialog)
    int focus = -1;
    int settings_pad = -1;          // the Settings controller; -1: none chosen, every unassigned one follows focus
    std::vector<int> assigned;      // per handheld: the key of its own controller, or -1
    std::vector<bool> live;         // per handheld: booting or running (not powering off)
    int menu_pad = -1;              // the controller that has a handheld menu open
};

// Which assignments survive: each handheld's own controller key (or -1), with
// any controller that is no longer connected dropped (-1).
std::vector<int> surviving_assignments(const std::vector<int>& assigned, const std::vector<int>& connected);

// The handheld a controller plays: its own one, else the focused one when it is
// allowed to (the Settings controller, or any when none is chosen). -1: none.
int pad_target(const InputRouting& r, int pad);

// The controller button that opens the menu of the handheld it plays: the right
// stick pressed in (XInput), button 11 on other controllers. -1 when the player
// bound that button to a Game Boy button.
int menu_button(const Bindings& b, ControllerKind kind);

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

// What one handheld's game is sent: the one app level scaled by its focus fade (1 = focused,
// 0 = not). A muted run, a level of 0 or an unfocused handheld are muted. A game that starts
// takes focus, so it starts at fade 1: the same level as every other focused game.
struct GameGain {
    int volume = 0;
    bool muted = true;
};
GameGain game_gain(double focus_fade, int app_volume, bool force_mute);

// --- controllers

// The XInput slot (0-3) for a game that starts: the lowest one no running handheld holds.
// `taken` lists the slots of the running handhelds (-1 for none). -1 when all four are held.
int free_controller_slot(const std::vector<int>& taken);

// --- one game fullscreen (from its handheld's menu)

// The largest rectangle of a `pic_w` x `pic_h` picture's shape that fits a `page_w` x `page_h` page,
// centred, in whole pixels. Empty for an empty picture or page.
ScreenRect fit_picture(double pic_w, double pic_h, double page_w, double page_h);

// Which handheld the one-game view shows on the next frame, -1: the view ends. `shown`: the one it
// shows now; `focus`: the focused handheld; `page_free`: the stage is the page and nothing covers
// it for good (no dialog, no Pokédex, another tab); `showable`: per handheld, live and not turning
// off or restarting. It ends when the page is not free or the handheld it shows cannot be shown
// (turned off from its menu: back to the stage, never on to a neighbour); otherwise it follows the
// focus to another showable handheld (F1-F4, Ctrl+Tab).
int solo_after(int shown, int focus, bool page_free, const std::vector<bool>& showable);
// Whether a handheld can be shown alone: booting or running (`live`), not started again on another
// core (`restarting`), no such restart asked for (`restart_pending`) and no turn off asked for.
bool solo_can_show(bool live, bool restarting, bool restart_pending, bool turn_off_asked);
// The handheld the focus may go to while one game is shown alone: `wanted` when it can be shown,
// else it stays on `shown` (F1-F4 or Ctrl+Tab never take the keys and the sound from the shown game
// for one that cannot be shown). Without a view (`shown` < 0): `wanted`.
int solo_focus(int shown, int wanted, const std::vector<bool>& showable);

// --- dragging a top-row cart onto the stage

// Dropped on a running handheld: started joined to it by a cable; on the empty stage: started on
// its own; anywhere else, or when it cannot start (the cap) or cannot be joined: it flies back.
enum class CartDrop { FlyBack, StartAlone, StartConnected };
// `on_stage`: the pointer is on the stage, below the top row; `over_handheld`: a running handheld
// is under it (-1: none).
CartDrop cart_drop(bool on_stage, int over_handheld, bool can_start, bool can_connect);

} // namespace pv::app
