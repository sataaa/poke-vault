// The library shelf: the games of the shown shelf stood on boards, each console's games together
// under All (consoles with few games share a board, each named), wrapped onto more boards when a
// console's games do not fit across. Where a board is crowded the games that do not fit face-out
// stand as spines; the selected one is always face-out. As many boards show as the height gives;
// the rest scroll. Pure rules, no drawing.
#pragma once

#include <string>
#include <vector>

#include "Catalogue.hpp"

namespace pv::app::shelf {

// Reference px: the room between two games standing face-out, between two spines, between two
// consoles sharing a board, and from one board to the next at full size.
constexpr double kGap = 30;
constexpr double kSpineGap = 6;
constexpr double kConsoleGap = 64;
constexpr double kPitch = 210;
// Boards in view: as many as the height gives, each at least kRowMinPx screen pixels high (the
// games then stand about as large on any screen), at least 1, at most 8.
constexpr double kRowMinPx = 140;
constexpr int kMinRows = 1, kMaxRows = 8;
int rows_for_height(double available_px);
// The height of each board in view when `rows` share `available` (the boards fill the height).
double pitch_for(double available, int rows);
// The boards in view for `available` reference px at UI scale `u`: as many as the screen height
// gives (rows_for_height), but never so many that a board falls under kPitchFloor reference px,
// so rows * pitch_for(available, rows) never passes `available`.
constexpr double kPitchFloor = 150;
int rows_in_view(double available, double u);
// How large the games stand on a board of `pitch` whose plank takes `board` of it (the selected
// game's lift above them): 1 at full size, never under 0.6.
double item_scale(double pitch, double board);

struct Size {
    double w = 0, h = 0;
};
// The size of a game standing face-out on the shelf, by its form ("gb", "gba", "n64", "disc",
// "ds", "mini"); an unknown form stands as a Game Boy cartridge.
Size item_size(const std::string& form);
// ... and standing as a spine (its end towards the player, as on a real shelf).
Size spine_size(const std::string& form);
Size scaled(Size s, double k);

struct Item {
    int game = -1;       // index into the cartridges
    std::string console; // its shelf
    Size face, spine;
    double label_w = 0; // the width its console's name takes on the board's edge
};
struct Placed {
    int game = -1;
    double x = 0; // from the board's left end
    Size size;
    bool face = false; // face-out (else a spine)
};
// One console's games on a board (a board holds one, or several short ones side by side).
struct Part {
    std::string console;
    bool first = false; // its console's first games (it carries the console's name)
    double x = 0;       // from the board's left end
    int count = 0;
};
struct Board {
    std::string console; // the console of its first games
    bool first = false;  // ... and whether they are that console's first
    bool spines = false; // some of its games stand as spines (not all fit face-out)
    std::vector<Placed> items;
    std::vector<Part> parts;
};
struct Layout {
    std::vector<Board> boards;
};

// Lays the items (in shelf order) onto boards `width` wide: a new board wherever the next spine
// would pass the right end (room is kept for one game face-out), and at each new console when
// `by_console`. A board whose games all fit face-out shows them so; on the others as many as fit
// stand face-out, a run of them round `open` (the selected game, always face-out), and the rest
// as spines. With `by_console`, consoles whose games all stand face-out share a board while they
// fit across it (kConsoleGap apart, each at least its label wide). Every board holds at least one
// item, however narrow the width.
Layout lay_out(const std::vector<Item>& items, bool by_console, double width, int open = -1);

// The board a game stands on, -1: not on the shelf.
int board_of(const Layout& l, int game);
// The game on the next board up (dir -1) or down (+1) nearest below the middle of `game`;
// -1 when there is no board there.
int game_beside_vertically(const Layout& l, int game, int dir);
// `boards` boards up (dir -1) or down (+1), stopping at the first or last board; `game` itself
// when there is none that way.
int game_boards_away(const Layout& l, int game, int dir, int boards);
// The first or last game of the board `game` stands on.
int board_first(const Layout& l, int game);
int board_last(const Layout& l, int game);
// The game first or last in shelf order.
int first_game(const Layout& l);
int last_game(const Layout& l);

// The scroll offset (reference px, 0 = first board at the top) that keeps `board` in view, from
// `at`, with `rows` boards of `pitch` on screen.
double follow_board(double at, int board, int boards, int rows, double pitch = kPitch);
// The furthest the boards scroll.
double max_scroll(int boards, int rows, double pitch = kPitch);


} // namespace pv::app::shelf
