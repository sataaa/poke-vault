// The neutral picture the checks put on a game's screen (--placeholder-games): each console's own
// size, two screens for a DS game, opaque, not one flat colour, and never a dark or black screen.
#pragma once

#include <set>

#include "app/Placeholder.hpp"

namespace placeholder_tests {

namespace ph = pv::app::placeholder;

inline void test_sizes() {
    struct Row {
        const char* platform;
        bool sgb, side;
        int w, h, screens;
    } rows[] = {
        {"gb", false, false, 160, 144, 1},  {"gbc", false, false, 160, 144, 1}, {"gb", true, false, 256, 224, 1},
        {"gbc", true, false, 160, 144, 1},  {"gba", false, false, 240, 160, 1}, {"mini", false, false, 96, 64, 1},
        {"nds", false, false, 256, 384, 2}, {"nds", false, true, 512, 192, 2},  {"n64", false, false, 320, 240, 1},
        {"gc", false, false, 640, 480, 1},  {"other", false, false, 160, 144, 1},
    };
    for (const Row& r : rows) {
        const ph::Size s = ph::size_for(r.platform, r.sgb, r.side);
        CHECK(s.width == r.w && s.height == r.h && s.screens == r.screens);
        CHECK(s.side == (r.screens == 2 && r.side));
    }
}

inline void test_picture() {
    for (const ph::Size& s : {ph::size_for("gb", false, false), ph::size_for("nds", false, false), ph::size_for("nds", false, true),
                              ph::size_for("gc", false, false), ph::size_for("mini", false, false)}) {
        const std::vector<uint8_t> px = ph::picture(s);
        CHECK(px.size() == (size_t)s.width * s.height * 4);
        std::set<uint32_t> colours;
        bool opaque = true, dark = false;
        for (size_t i = 0; i + 3 < px.size(); i += 4) {
            opaque = opaque && px[i + 3] == 255;
            dark = dark || (px[i] < 0x60 && px[i + 1] < 0x60 && px[i + 2] < 0x60);
            colours.insert((uint32_t)px[i] << 16 | (uint32_t)px[i + 1] << 8 | px[i + 2]);
        }
        CHECK(opaque);
        CHECK(!dark);
        CHECK(colours.size() >= 3 && colours.size() <= 4); // two stripes, the button, the play mark
        CHECK(ph::picture(s) == px);                       // the same every time
        // Each screen has its play mark (white) in its middle.
        const int screens = s.screens, sw = s.side ? s.width / screens : s.width, sh = s.side ? s.height : s.height / screens;
        for (int k = 0; k < screens; k++) {
            const int cx = (s.side ? k * sw : 0) + sw / 2, cy = (s.side ? 0 : k * sh) + sh / 2;
            const uint8_t* p = &px[((size_t)cy * s.width + cx) * 4];
            CHECK(p[0] > 0xF0 && p[1] > 0xF0 && p[2] > 0xF0);
        }
    }
}

} // namespace placeholder_tests
