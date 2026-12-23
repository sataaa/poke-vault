// Moving through the host's own pages with a controller: which buttons mean what, held
// directions that repeat, and which controllers may do it at all.
//
// A game that shares the stage gets the controller from the app (PadFeed.hpp), only while it has
// the keys; the host's pages have the controller the rest of the time. A game that runs alone reads
// its controller itself, in the background too: a press on it reaches that game whatever the host
// does, so the host never uses that controller for its pages.
#pragma once

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <map>
#include <vector>

#include "InputMap.hpp"
#include "Stage.hpp"

namespace pv::app::nav {

// What a press means in the host UI. Buttons are named as they are printed on an
// Xbox-style controller: A confirms, B goes back, LB/RB change tabs, Menu opens the tabs.
// View (the small button left of the guide button) opens the achievements panel; LT/RT page a list.
enum class Button : int { Up, Down, Left, Right, Confirm, Back, TabPrev, TabNext, Menu, Extra, Undo, View, PagePrev, PageNext, Count };
constexpr uint32_t bit(Button b) { return 1u << (int)b; }
constexpr uint32_t kDirections = bit(Button::Up) | bit(Button::Down) | bit(Button::Left) | bit(Button::Right);

// The stick counts as a direction beyond this (and stops counting below kStickRelease). Held
// slanted, it is the direction of its larger axis only.
constexpr double kStickPress = 0.5, kStickRelease = 0.35;

// What an XInput controller holds, by its printed buttons (`held`: XInput button codes).
// Stick: x right-positive, y down-positive, -1..1. `stick` keeps the stick's directions
// between frames, for the release threshold.
// The triggers count as pressed beyond kTriggerPress (LT: PagePrev, RT: PageNext).
constexpr double kTriggerPress = 0.5;
uint32_t from_xinput(const std::vector<int>& held, double x, double y, uint32_t& stick, double lt = 0, double rt = 0);
// A generic controller has no known printed names: its Game Boy A, B and Start buttons as the
// player bound them confirm, go back and open the tabs; the hat or stick moves.
uint32_t from_generic(const Bindings& b, const std::vector<int>& held, double x, double y, uint32_t hat_gb_bits,
                      uint32_t& stick);

// The XInput code of a button (for its printed name), -1 when it has none.
int xinput_code(Button b);
// The generic controller code of a button for these bindings, -1 when unbound.
int generic_code(const Bindings& b, Button b2);

// Presses from what is held: a button counts on the frame it goes down; a held direction
// repeats after kRepeatDelay, every kRepeatRate. When the held directions change without a new
// one (one of two let go), the rest wait kRepeatDelay again.
constexpr double kRepeatDelay = 0.40, kRepeatRate = 0.09;
struct Repeat {
    uint32_t last = 0;    // held in the previous step, apart from what is held back
    uint32_t blocked = 0; // held back until released
    double next = 0;      // when the held directions fire again
    uint32_t step(uint32_t held, double now);
    // What is held now does nothing until it is released (a dialog opened, a controller came back).
    void hold_back() { blocked |= last; }
    void reset(uint32_t held) { blocked |= held, last = 0; }
};

// One controller as the host follows it.
struct PadState {
    Repeat repeat;
    uint32_t stick = 0; // stick directions as last read
    int use = -1;       // (int)Use as last logged, -1: not yet
    bool seen = false;  // read in an earlier frame
};
// Its presses this frame. None on the frame it is first seen (a button held through a plug-in or
// wake-up does nothing until released), none while it is not the host's (what it holds then waits
// for its release too).
uint32_t presses(PadState& p, uint32_t held, bool host, double now);
// Forgets controllers that are no longer connected (`keys`: the connected ones).
template <class State>
void keep_connected(std::map<int, State>& pads, const std::vector<int>& keys) {
    for (auto it = pads.begin(); it != pads.end();)
        it = std::find(keys.begin(), keys.end(), it->first) != keys.end() ? std::next(it) : pads.erase(it);
}

// The Game Boy buttons a dialog that answers like the games (the Transfer Pak picker, the
// Stadium confirm) reads from printed buttons: A confirms (GB A), B goes back (GB B), Menu is
// Start, the directions are the directions.
uint32_t dialog_gb_buttons(uint32_t nav);

// --- the hint bar
// Tabs: Esc or Menu, to the tab pill; ChangeTab: LB/RB, the next tab; ChooseGame: F1-F4 on the stage;
// ToGame: Esc or B on the stage, the keys back to the focused game. (Menu: no longer shown.)
// The achievements panel: Expand (Enter), Show (LB/RB), Sort (X), Refresh (Y), Shelf (Right, docked),
// Achievements (Ctrl+A / View: open or close it), TypeJump (letters: no button).
enum class HintLabel { Play, Choose, Back, Close, Tabs, Menu, Manage, Filter, Undo, Scroll, Shelves, ChangeTab, ChooseGame, ToGame,
                       Expand, Show, Sort, Refresh, Shelf, Achievements, TypeJump, Section, OpenGame, Generation, Category, Count };
const char* hint_label_name(HintLabel l); // for host.log
struct HintItem {
    Button button; // its key (Confirm: Enter, Back and Menu: Esc, Undo: Ctrl+Z, Down: Down, Count: F1-F4, others none) or printed button
    HintLabel label;
};
struct HintPage {
    bool onboarding = false, transfer_pak = false; // no bar (the picker has its own guide)
    bool modal = false;  // a dialog is open
    bool scroll = false; // ... and its keys are on a list that Up/Down scroll
    bool dex = false;    // the Pokédex is open: Enter chooses (a species opens its card), Esc closes
    bool dex_sections = false; // ... with more than one generation: LB/RB (Tab) jump between them
    bool stage = false;  // games run and the stage is shown: no bar while a game has the keys
    bool row = false;    // ... the keys on the top row's shelves: Choose, LB/RB Shelves, Menu (the pages)
    bool host_keys = false; // ... the host has the keys (the tabs, the top row): F1-F4 a game, Esc back to it
    bool shelf = false;  // the shelf: Enter plays
    bool shelves = false; // ... and its keys are on the shelf tabs: Enter shows one, LB/RB change the shelf
    bool boards = false;  // ... or on its boards with shelf tabs above: LB/RB change the shelf there too
    bool manage = false; // X opens the selected cart's saves (a Game Boy cart on the shelf)
    bool undo = false;   // Undo is offered and acts (no dialog open)
    bool frame = false;  // the keys are on the title strip's buttons: Choose, Back, Down to the tabs
    bool badges = false;        // the achievements panel has the keys
    bool badges_docked = false; // ... docked beside the shelf (Right goes to it)
    bool badges_beside = false; // ... open beside the games (Esc gives the game its keys back)
    bool detail_line = false;   // the keys on the selected game's achievements line: Enter opens the panel
    bool card = false;          // the Trainer Card is open: LB/RB (Tab) the sections, Enter opens a game, Esc closes
    bool card_games = false;    // ... with rows that open a game
    bool settings = false;      // the Settings page: LB/RB change its category
    bool settings_pane = false; // ... and the keys are on a category's settings: Esc goes back to the column
    bool saves = false;         // the Saves page with games: letters jump to a game
    bool saves_chips = false;   // ... with chips of two consoles or more: LB/RB change the chip
};
std::vector<HintItem> hint_items(const HintPage& p);
// Tab and Shift+Tab move as the arrows do: across a row of stops (the tabs, the top row, a
// dialog's buttons, the shelf) or down a list (Saves, Settings). None: the page takes Tab itself
// (the setup steps, the achievements view) or a field is being typed in.
enum class TabAxis { None, Across, Down };
// The arrow a Tab press stands for; Button::Count for none.
Button tab_arrow(TabAxis axis, bool shift);

// --- a dialog's buttons along its bottom: Cancel (or Keep), then the action; a dialog may have
// stops of its own before them (a switch), reached with Left or Up.
enum class FooterAnswer { Pending, Cancel, Confirm, Extra };
struct FooterInput {
    bool left = false, right = false, up = false, down = false; // keys or controller, this frame
    bool enter = false;                                         // Enter or A
    bool back = false;                                          // the controller's B (Esc closes every dialog by itself)
    bool click_cancel = false, click_confirm = false;           // a click released on the button
    int scripted = 0;      // a check's answer to a restart dialog: 1 the action, -1 cancel
    double open_for = 0;   // seconds the dialog has shown: Enter held from before it opened does nothing
};
// Focus: 0..extra-1 the dialog's own stops, extra Cancel, extra+1 the action. Extra: Enter on one of
// the dialog's own stops (the focus says which).
FooterAnswer footer_step(int& focus, const FooterInput& in, int extra = 0);
// Where focus opens: on Cancel when the action loses something (a restart, a turn off), else on the action.
int footer_first_focus(bool action_loses, int extra = 0);

// --- the shelves of the cartridge row
// The library page's keys stay on the shelf tabs (-2) only while they are on that page's content
// with tabs to stand on: else they go back to the carts (-1). Other values pass through.
int shelf_detail_focus(int focus, bool on_library_content, bool tabs);
// The selected game's card: its stops from left to right are the achievements line (2, when it
// shows), Manage save (0, a Game Boy cart) and Play (1). Left and Right go along them, Up goes
// back to the carts (-1); a stop that is gone gives way to Play.
constexpr int kDetailLine = 2;
int detail_focus_step(int focus, bool left, bool right, bool up, bool manage, bool line);
// The library selection is moved onto the shown shelf only when that shelf or its carts changed,
// with no dialog open, no game running, no start waiting and no Transfer Pak picker using it.
bool snap_selection_to_shelf(bool shelf_changed, bool selected_shown, bool modal, bool running, bool pending);

// Whose names the bar shows: the keyboard's after a key press, a controller's after its press.
enum class HintDevice { Keys, XInput, Generic };
HintDevice hint_device(HintDevice before, bool key_pressed, bool pad_pressed, ControllerKind pad_kind);
// The bar names each key once. On the keyboard Back and Menu are both Esc: the first of them stays
// ("Esc Back", not "Esc Back · Esc Tabs"). A controller's buttons differ, so its list is kept.
std::vector<HintItem> one_per_key(std::vector<HintItem> items, HintDevice device);

// Whether a controller may move the host UI now.
struct Gate {
    bool window_active = false;      // the host window is the foreground window
    bool capturing = false;          // Settings waits for a button to bind
    bool game_has_pad = false;       // the focused game on a shared stage has the keys, so the controller too
    std::vector<int> runtime_slots;  // the XInput slot of a game that runs alone and reads it itself (-1: none)
    bool generic_connected = false;  // a controller that is not XInput is connected
    std::vector<int> game_pads;      // pad keys a game holds besides its slot (Stadium's controller ports)
    int menu_pad = -1;               // the pad key that drives an open handheld menu
    bool dialog = false;             // an app dialog is open (it covers the games' windows)
};
enum class Use { Host, Game, Off };
// Off: the window is in the background or Settings waits for a button. Host, with the window in
// front: every controller while an app dialog is open, so the one a game holds can answer it (the
// game runtime reads its slot in the background, so that game sees the press too). Else Game: a
// running game reads it (its slot, its own controller or a Stadium port), or may (a generic
// controller while the game runtime runs: its order among RetroArch's controllers is not known).
Use pad_use(const Gate& g, ControllerKind kind, int index, int key);

// Ctrl+Tab (dir +1) and Ctrl+Shift+Tab (-1): the running game after (before) `focus`, round the
// stage; `live`: per handheld, it is booting or running. -1: no other game to go to.
int next_game(const std::vector<bool>& live, int focus, int dir);

// The top bar's stops for Left (dir -1) and Right (+1): the three tabs (0-2), then the RetroAchievements
// mark (kTabStopMark, only while it shows), the profile badge (kTabStopProfile: the Trainer Card),
// then the Pokédex dock (3, only when the collection has the Pokédex), then the restart button of
// the Game Boy Advance on the stage (kTabStopGba, only while it shows). The ends stay where they are.
constexpr int kTabStopMark = 4;
constexpr int kTabStopProfile = 5;
constexpr int kTabStopGba = 6;
int tab_stop(int focus, int dir, bool mark, bool dex = true, bool gba = false);

} // namespace pv::app::nav
