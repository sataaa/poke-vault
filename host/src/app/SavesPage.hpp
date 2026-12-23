// The Saves page's list of games, as it grows: the library's console chips over it (All and each
// console with games that hold saves), a header before each console's games under All, and
// type-to-jump. Pure rules, no drawing.
#pragma once

#include <string>
#include <vector>

#include "Catalogue.hpp"
#include "SaveLibrary.hpp"

namespace pv::app::savespage {

// The games with saves on the page: cartridges (Game Boy, Game Boy Advance, Pokémon mini, DS, and
// the Nintendo 64 games with their one save) and GameCube discs (their memory card file), in shelf order.
std::vector<int> listed(const std::vector<InstalledGame>& games, const std::vector<ConsoleInfo>& consoles);
// The chips: All, then each console with a listed game, in shelf order. None with one console.
std::vector<Shelf> chips(const std::vector<InstalledGame>& games, const std::vector<int>& listed);
// The chip shown: the chosen one while it has a chip, else All.
Shelf shown_chip(const Shelf& chosen, const std::vector<Shelf>& chips);
// LB (dir -1) and RB (+1): the chip before (after) the one shown, round the row; All when there are none.
Shelf step_chip(const Shelf& shown, const std::vector<Shelf>& chips, int dir);
// The chip to show for `game`: the one shown when the game is under it, else All.
Shelf chip_for(const Shelf& shown, const std::vector<InstalledGame>& games, int game);

// Reference px of a game's row, the room between rows, and a console's header.
constexpr double kCartH = 128, kGap = 12, kHeaderH = 46;
struct Row {
    bool header = false;
    Shelf console; // the header's console, or the game's
    int game = -1; // a game's row: its index in the games
    double y = 0, h = 0;
};
struct List {
    std::vector<Row> rows;
    double height = 0; // from the first row's top to the last row's bottom
};
// The rows under `chip`: the listed games of that console (all of them under All), and under All
// with games of two consoles or more a header before each console's first game.
List lay_out(const std::vector<InstalledGame>& games, const std::vector<int>& listed, const Shelf& chip);
// The games in the list, top to bottom.
std::vector<int> games_of(const List& l);
// The row of `game` (-1: not in the list).
int row_of(const List& l, int game);
// The game `dir` games up (-1) or down (+1) from `game`, headers skipped; -1 past either end.
int step(const List& l, int game, int dir);
// The span to keep in view for `game`: its row, with its console's header when it is the first
// game under it (so the header shows with it). {0, 0} when it is not listed.
std::pair<double, double> view_span(const List& l, int game);

// A name as typed on a keyboard: accented Latin letters folded to plain ones (é to e), any other
// letter outside ASCII left out.
std::string fold_ascii(const std::string& utf8);
// Type to jump: the next game after `from` (round the list) whose name starts with `prefix`
// (ASCII letters and digits, case ignored); `from` itself counts when `again` is false (or `from` is not
// in the list), so a longer prefix stays on the game while it still matches. `names[i]` is game i's name. -1: none.
int jump_to(const List& l, const std::vector<std::string>& names, const std::string& prefix, int from, bool again);

// What a move of the saves folder says when it is over, whatever the words.
enum class MoveSaid {
    Busy,       // refused: a game is on
    SameFolder, // nothing to do
    NotMoved,   // all as it was
    NotUndone,  // the saves are where they were, but files stayed in the new folder: `rows`
    Moved,      // with the files renamed for it in `rows`, and `old_left` originals that stayed
};
struct MoveReport {
    MoveSaid said = MoveSaid::NotMoved;
    struct Row {
        std::string file, was; // file names; `was` empty: a copy of a save
    };
    std::vector<Row> rows;
    int more = 0;     // rows left out
    int old_left = 0;
};
// `ok`: what SaveLibrary::move_saves returned. A notice has room for `most` rows of what could not be
// undone (the last one then says how many more); the files renamed for a move are all listed.
MoveReport move_report(bool ok, const SavesMove& move, int most = 3);

} // namespace pv::app::savespage
