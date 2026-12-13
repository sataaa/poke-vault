// Whether a picture of a game window holds the game's first frame. Before the game has
// presented anything, a picture of its window is all black (nothing drawn yet) or all
// white (the window class's background).
#pragma once

#include <cstddef>
#include <cstdint>

namespace pv::platform {

// `bgra` holds `pixels` pixels as 0xAARRGGBB; alpha is ignored.
inline bool is_first_frame(const uint32_t* bgra, size_t pixels) {
    if (pixels == 0) return false;
    size_t black = 0, white = 0;
    for (size_t i = 0; i < pixels; i++) {
        const uint32_t c = bgra[i] & 0xFFFFFFu;
        black += c == 0;
        white += c == 0xFFFFFFu;
    }
    return black != pixels && white != pixels;
}

} // namespace pv::platform
