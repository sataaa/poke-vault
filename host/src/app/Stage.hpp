// Rules of the running-games stage: up to four handhelds side by side, which
// one has focus, how big each is drawn and where, which input reaches which
// game and how loud each one is. Plain rules, no Windows or Siv3D code, so
// they can be tested on their own.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "InputMap.hpp"

namespace pv::app {

constexpr int kMaxHandhelds = 4;
constexpr int kShortWindowHeight = 960; // below this every handheld is drawn at 2x

// The three handhelds the stage draws: the Game Boy (160x144), the same upright handheld showing a
// Super Game Boy's 256x224 picture with its border, and the Game Boy Advance (240x160), wide.
// The Pokémon mini's 96x64 screen stands in a small body of its own (see shell_geometry).
// The Nintendo DS's two 256x192 screens are one picture: stacked (256x384) in a clamshell body, or side
// by side (512x192) in a wide one; it runs alone on the stage.
enum class ScreenShape { GameBoy, GameBoyAdvance, SuperGameBoy, PokemonMini, DsStacked, DsSide };
inline bool is_ds_shape(ScreenShape s) { return s == ScreenShape::DsStacked || s == ScreenShape::DsSide; }


// A Game Boy game's screen: the Super Game Boy's 256x224 only with its border shown (Settings can
// hide it: the colours stay and the picture is the Game Boy's 160x144, by its rules everywhere).
inline ScreenShape game_boy_shape(bool super_game_boy, bool border) {
    return super_game_boy && border ? ScreenShape::SuperGameBoy : ScreenShape::GameBoy;
}
struct ScreenRect {
    double x = 0, y = 0, w = 0, h = 0;
};
// How a Nintendo DS game's two screens are arranged (Settings, Display): Auto puts them side by side
// whenever the stacked shell does not fit the stage at 2x (1x is too small to touch), stacked
// otherwise. The arrangement is chosen when the game starts and kept until it ends (the core takes
// it at its start); a resize changes only the multiple. `page_w`, `page_h` and `top` as for
// stage_layout.
enum class DsArrangement { Auto, Stacked, SideBySide };
ScreenShape ds_shape(DsArrangement a, double page_w, double page_h, double top);
const char* ds_arrangement_key(DsArrangement a); // "auto", "stacked", "side" (config.json)
DsArrangement ds_arrangement_from(const std::string& key); // Auto for anything else

// The picture of a handheld drawn at whole multiple `p` (a fraction while it slides to a new size).
ScreenRect picture_size(ScreenShape shape, double p);
// A handheld hugging its picture: a thin lens around it and compact controls, all sized by `unit`
// (1 at a picture 432 px high upright, or 320 px high wide). Upright: the controls under the lens;
// wide: the D-pad and Start/Select on the left wing, A and B on the right one. Pixels, from the
// shell's top left; `above`: room kept over it for the cart standing out of its slot and its
// speaker badge. The link ports are on both sides.
struct ShellGeometry {
    double unit = 1;
    double w = 0, h = 0, above = 0;
    ScreenRect lens, screen;
    double port_left = 0, port_right = 0, port_y = 0;
    double speaker_x = 0, speaker_y = 0, speaker_r = 0;
};
ShellGeometry shell_geometry(ScreenShape shape, double p);
// The most whole multiple a Pokémon mini's picture is drawn at on the stage: 6 per 1080 px of window
// height (at least 4). Its 96x64 picture would otherwise grow to fill a window alone.
int mini_most_multiple(double window_h);
// Where its picture is for a shell whose top left is (sx, sy), in whole pixels.
ScreenRect handheld_screen_rect(double sx, double sy, double p, ScreenShape shape);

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

struct StageRect {
    double x = 0, y = 0, w = 0, h = 0;
};

// The Game Boy's scale before handhelds hugged their pictures: 3x for one or two games; with three
// or four, the focused one at 3x and the others at 2x; everything at 2x below kShortWindowHeight;
// windows taller than 1080 px multiply it. The stage keeps a Game Boy at least this large when it can.
int handheld_scale(int count, int index, int focus, int window_h);

struct StageSlot {
    int picture = 2; // the whole multiple its picture is drawn at
    double x = 0;    // left edge of the shell
    double y = 0;    // top edge of the shell
    double w = 0, h = 0;
    int row = 0;
};
// Places the handhelds (start order, left to right) in the stage under the top row (`top`, window
// pixels): one row, or two when they do not fit in one (2+1 or 1+2, 2+2 in start order or 1 and 3
// over 2 and 4), each row centred, at most 200 px apart per 1080 px of height, rows at least 16 px apart. Every handheld gets its
// own whole multiple; no shell, nor the room over it, ever overlaps another's (16 px apart, 16 px from
// the window's sides). The multiples chosen, in order: as few Game Boys as can be below
// handheld_scale (their size before); the smallest picture as large as it can be, then the next smallest and so on (two:
// as even as can be); the focused picture as large as it can be; the larger ones nearest it; one row
// rather than two; start order.
// `keep_clear`: a part of the window no handheld may cover (the Pokédex dock); a row whose height meets
// it is laid out in the width left of it. `keep_clear_left`: the same on the left edge (the
// achievements tab); a row whose height meets it starts right of it.
std::vector<StageSlot> stage_layout(const std::vector<ScreenShape>& shapes, int focus, double window_w, double window_h,
                                    double top, StageRect keep_clear = {}, StageRect keep_clear_left = {});

// The controls' legend band at the page's bottom (`band_h` high): kept free of handhelds only when
// that costs no picture its multiple (the layout with the band against the one without it).
bool legend_band_fits(const std::vector<ScreenShape>& shapes, int focus, double window_w, double window_h, double top, double band_h,
                      StageRect keep_clear = {}, StageRect keep_clear_left = {});
// Where a `w` x `h` legend line goes in `band`: centred on `anchor_x` (the focused game's middle)
// when that is clear, else the nearest place along the band clear of every one of `avoid` (shells,
// game pictures, the hint bar, the Pokédex dock), `gap` from each. Empty when none is.
StageRect legend_spot(double w, double h, double anchor_x, const StageRect& band, const std::vector<StageRect>& avoid, double gap);
// A dialog card `width` wide that wants `wanted` px of height, centred on a page_w x page_h page:
// never taller than the page less `margin` above and below, nor shorter than `least` (its header and
// buttons), so its buttons stay on the page.
StageRect dialog_card_rect(double width, double wanted, double page_w, double page_h, double margin, double least);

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
    bool start_pending = false; // a start waits (PendingStart, LaunchPlan.hpp)
    bool leaving = false;       // a game of the other console is off and leaving the stage
};
StartAction start_action(bool is_n64, const RunningGames& r);

// The words of an alone game's start (the confirm, the cart menu's line, a refused drop). Stadium
// (the Nintendo 64) starting over Game Boy games keeps its Game Boy lines ("Your Game Boy will be
// turned off."); any other alone game names the running games.
enum class AloneLead { OneGameBoy, TwoGameBoys, AllGameBoys, Names };
struct AloneWords {
    AloneLead lead = AloneLead::Names;
    bool game_boy_note = false; // "… runs on its own: the Game Boys are turned off first."
};
// `starting_platform` and `running_platforms` are catalogue platforms ("gb", "gba", "n64", "nds", ...).
AloneWords alone_words(const std::string& starting_platform, const std::vector<std::string>& running_platforms);
// "A", "A and B", "A, B and C": `comma` between the first ones, `last` before the last.
std::string join_names(const std::vector<std::string>& names, const std::string& comma, const std::string& last);

// Places a vertical volume control beside the shell or beneath its screen.
// An empty rectangle means there is no room clear of every game picture.
// It never meets another handheld's shell (`shells`, start order) nor `keep_clear` (the Pokédex dock).
StageRect volume_panel(StageRect shell, const std::vector<StageRect>& screens, int selected, double width, double height,
                       double ui_scale, const std::vector<StageRect>& shells = {}, StageRect keep_clear = {});

struct TvLayout {
    double scale = 1;         // of everything belonging to the TV: 1 = the 800 x 600 screen
    double console_scale = 1; // of the console, which gives way when the window is short
    StageRect tv, screen, console, cart;
};
// The TV with the console centred below it, between the top row (`top`) and the
// bottom of the window. The screen is 2.5 times the console's 320 x 240 in a 1080 px
// high window, more in a higher one, and twice below kShortWindowHeight.
TvLayout tv_layout(double window_w, int window_h, double top);
// Where a GameCube game's Game Boy Advance screen (240 x 160) goes on that stage: beside the TV
// at the largest whole multiple that fits there, else below it beside the console, else over the
// TV's lower right corner at a quarter of its width. `margin` keeps it off the TV and the edges.
StageRect gba_beside_tv(const TvLayout& l, double window_w, int window_h, double margin);
// The Game Boy Advance drawn around that screen: its shell (wide bands above and below the screen,
// thin at the sides) and its label above, kept inside the area the screen is in: the page beside
// or below the TV, never over the TV, or the TV's screen in the last case. Bands shrink where
// there is no room; the label is left out when it does not fit above the shell.
// Its restart button: a round button (`button`, the circle's box) at the right end of the label,
// clear of the shell; without a label, at the right end of the shell's taller band. Never left out:
// the label's text shrinks to `label_room` instead. `min_button`: the diameter it would rather not
// go under (from 20 to 26 times the screen's scale).
struct GbaShellPlace {
    StageRect body;
    bool label = false;
    double label_x = 0, label_y = 0; // the label's center
    double label_room = 0;           // the width the label's text may take, centred on label_x
    StageRect button;
};
GbaShellPlace gba_shell_place(const StageRect& screen, const TvLayout& l, double page_w, double page_h, double min_button = 0);
// The Game Boy Advance screen of a GameCube game shown alone on the page (its TV picture `tv`):
// in the lower right corner of the black beside the picture at the largest whole multiple of
// 240 x 160 that fits there (at most half the page's height), else as large as fits there when
// that is at least half size, else over the picture's lower right corner at a quarter of its
// width. `margin` keeps it off the edges.
StageRect gba_in_solo(const StageRect& tv, double page_w, double page_h, double margin);

// The controller drawn with its key caps beside a TV: a `w` x `h` drawing at scale 1, left of the
// TV (the Game Boy Advance and the menus take its right), as large as fits up to `most`, centred
// on the TV's height and kept above `bottom` (the hint bar). Its scale is the rectangle's width
// over `w`; empty when that would be below `least`.
StageRect pad_beside_tv(const TvLayout& l, double w, double h, double margin, double bottom, double least, double most);
// The room of a `w` x `h` page a card may take: under the top bar (`top`), above the hint bar's band
// at the bottom (`hint_band` high), `margin` from the sides.
StageRect card_page(double w, double h, double top, double margin, double hint_band);
// A `w` x `h` card beside `body`, `gap` apart, inside `page` and meeting none of `avoid` (game
// pictures, the Pokédex dock): on its right, its left, under it or over it (`under_first`: under it,
// over it, then the sides), aligned with it and slid along its side when that keeps it on the
// page. A place clear of `rather_not` (other handhelds) wins over one in that order. Empty when none fits.
StageRect card_beside(const StageRect& body, double w, double h, const StageRect& page, double gap,
                      const std::vector<StageRect>& avoid, const std::vector<StageRect>& rather_not = {}, bool under_first = false);
// The place on `page` for a `w` x `h` thing nearest the middle of `near_to` that meets none of `avoid`
// (it may lie over `near_to` itself). Empty when there is none.
StageRect free_spot(double w, double h, const StageRect& page, const StageRect& near_to, const std::vector<StageRect>& avoid);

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

// --- who has the keys
//
// The app's state as the keys see it; the UI fills it in each frame.
struct KeyScene {
    bool dialog = false;     // a dialog is open
    bool dex_open = false;   // the Pokédex is open
    bool bc_open = false;    // the achievements panel is open
    bool bc_keys = false;    // it has the keys (beside the games)
    bool bc_overlay = false; // it is open over the page
    bool library = false;    // the Library tab is shown (the stage, while games run)
    bool content = false;    // the keyboard is on the page, not on the tabs, the top row or the title strip
    bool focus_live = false; // the focused handheld is booting or running
    bool volume_open = false;     // a game's volume slider is open
    bool menu_open = false;       // a handheld's menu is open
    bool menu_by_pad = false;     // that menu was opened with a controller
    bool cart_menu = false;       // a cart's menu is open
    bool cable_menu = false;      // the cable menu is open
};
// The page (and the stage) has the keys: no dialog, no Pokédex, no achievements panel that takes them.
bool page_has_keys(const KeyScene& s);
// The focused game gets the keyboard: it is live, the stage is shown with the keys on it, and
// nothing of the app over it uses them (a volume slider, a menu).
bool game_has_keyboard(const KeyScene& s);
// The keyboard goes to the focused game (game_has_keyboard), or to a handheld menu opened with a
// controller on the stage. Controllers may play their games whenever the stage has the keys.
bool keyboard_to_focus(const KeyScene& s);
bool pads_to_games(const KeyScene& s);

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
// The controller button that turns fast-forward on and off for the handheld it plays: the left
// stick pressed in (XInput), button 10 on other controllers. -1 when the player bound that button
// to a Game Boy button.
int fast_button(const Bindings& b, ControllerKind kind);

// --- fast-forward
// Whether a handheld's game may be fast-forwarded now (turning it off is always allowed).
enum class FastOff {
    None,       // it may
    NotRunning, // booting, saving, restarting: nothing happens
    OnCable,    // a link cable is in, or it runs linked on the link core: games on a cable run at 1x
    NotHere,    // a GameCube game, a Nintendo 64 game reading a Transfer Pak cartridge, or no speed
    NoRule,     // it runs without the firewall rule, so without the command interface
};
struct FastSide {
    bool running = false;   // live, running, no turn off or restart asked
    bool on_cable = false;  // a relay cable is in (either end)
    bool link_core = false; // a Game Boy Advance game linked on the link core
    bool gamecube = false;
    bool pak_cart = false;  // a Nintendo 64 game with a cartridge in its Transfer Pak
    bool no_rule = false;   // running without the verified block rule
    int ratio = 1;          // the session's fast-forward speed (1: none)
};
FastOff fast_off(const FastSide& s);

// --- link cable

struct StagePoint {
    double x = 0, y = 0;
};
// A handheld as the cable sees it: its shell (window pixels), the room kept over it, its ports' height.
struct StageShell {
    double x = 0, y = 0, w = 0, h = 0, above = 0, port_y = 0;
};
StageShell stage_shell(double x, double y, const ShellGeometry& g);
// The way a cable runs between handhelds `a` and `b` of `shells`. Side by side (one row): it hangs
// between the ports facing each other; with handhelds between them it goes round those, under them
// (over them, below `top`, when `window_h` leaves no room under them). In two rows it never crosses
// a shell: out of the side of each that has no handheld further out in its row, down a lane beside
// them all, and when those sides differ, across the gap between the rows.
struct CableRoute {
    StagePoint a, b;                // the ports it is plugged into
    bool a_right = true, b_right = false; // which side's port of each
    bool hangs = true;              // hangs between a and b (cable_point); else along `path`
    std::vector<StagePoint> path;   // from a to b, corners rounded
};
CableRoute cable_route(const std::vector<StageShell>& shells, int a, int b, double window_w, double window_h = 0, double top = 0);
// The cable's points from `a`, `run` (0..1) of the way while it is plugged in: the hanging curve
// (`sag`) in `parts` pieces, or the path.
std::vector<StagePoint> cable_points(const CableRoute& r, double sag, double run, int parts);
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

// The largest whole multiple of a `pic_w` x `pic_h` picture that fits the page, centred, in whole
// pixels; with `step` > 1 the multiple is kept a multiple of `step` once `step` fits. `multiple`
// (when given) gets the multiple. When not even one whole picture fits: fit_picture, multiple 0.
ScreenRect whole_picture(double pic_w, double pic_h, double page_w, double page_h, int step = 1, int* multiple = nullptr);

// What a game shown alone draws: its picture's own size and how it is scaled to the page.
enum class SoloSystem { GameBoy, SuperGameBoy, GameBoyAdvance, Nintendo64, GameCube, PokemonMini, DsStacked, DsSide };
struct SoloPicture {
    ScreenRect rect;
    double pic_w = 0, pic_h = 0; // the picture's own size
    int multiple = 0;            // 0: fitted (Fit, a GameCube game, or a page smaller than the picture)
};
// Game Boy 160x144, Super Game Boy 256x224 (its border included), Game Boy Advance 240x160 and
// Nintendo 64 320x240 at a whole multiple with `whole_number` (the Nintendo 64 at an even one once
// it fits, so its 640x480 screens are whole too); a GameCube game is always fitted at 4:3 (Dolphin
// scales its picture to the window, so no multiple is exact). Otherwise as large as fits.
SoloPicture solo_picture(SoloSystem system, bool whole_number, double page_w, double page_h);
const char* solo_system_name(SoloSystem system);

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
