#pragma once

// Who has the keyboard while the achievements panel is open on the stage, and whether it sits
// beside the games (no scrim, the game keeps the keys) or over the stage (the app has the keys).
// Pure rules: the app feeds them what happened and applies the answer.

namespace pv::app::panelkeys {

struct State {
    bool beside = false; // beside the games
    double w = 0;        // its width beside them
    bool keys = false;   // the panel has the keys (beside: after a press in it)
};

// Where it may go this frame.
struct Place {
    bool open = false;          // asked open
    bool shown = false;         // still drawn (opening or closing)
    bool slots_known = false;   // every handheld's place is known (not while one starts or ends)
    double room = -1;           // the room beside the handhelds (-1: none known, a TV and console)
    double full_w = 0;          // its usual width
    double min_w = 0;           // its least width
    double hysteresis = 0;      // px past the least width to go beside, under it to leave
    bool pressed_recently = false; // a press in it just now (the keys stay with it)
};

enum class Change { None, ToBeside, ToOver };

// Beside or over the stage. While it closes it stays as it was (no scrim flashes over the game);
// once gone it is neither. While a handheld's place is not known the last answer stands. Going
// beside gives the game the keys (unless the panel was just pressed); going over gives them to it.
Change place(State& s, const Place& p);

// A press beside the games: in the panel, it takes the keys; elsewhere it leaves them.
// Returns true when the panel took them.
bool press(State& s, bool in_panel);

// Esc or B with the panel's keys beside the games: the keys go back to the game (the panel stays).
// Returns true when that happened (over the stage, Esc closes it instead: false).
bool esc(State& s);

// A game's own window came to the front (a click on it) while the panel had the keys beside the
// games: the keys go to that game and the app does not take the front back. Returns true then.
bool game_front(State& s);

} // namespace pv::app::panelkeys
