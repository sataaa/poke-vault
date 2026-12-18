#pragma once

// The neutral picture a check puts on a game's screen instead of a game (--placeholder-games):
// soft diagonal stripes with a play mark in the middle of each screen, at the console's own
// resolution. No game runs and nothing of any game is shown. Pure functions.

#include <cstdint>
#include <string>
#include <vector>

namespace pv::app::placeholder {

struct Size {
    int width = 0, height = 0;
    int screens = 1;     // a Nintendo DS has two
    bool side = false;   // its two screens side by side (else one above the other)
};

// The picture size a game of `platform` gives (gb, gbc, gba, mini, nds, n64, gc), as a Super Game
// Boy (256x224 with its border) or a DS side by side when asked.
Size size_for(const std::string& platform, bool super_game_boy, bool ds_side);

// width x height RGBA, row by row: the pattern for `s`.
std::vector<uint8_t> picture(const Size& s);

} // namespace pv::app::placeholder
