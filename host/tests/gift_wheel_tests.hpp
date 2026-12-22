// The event gifts' wheel: a spin a day, what is kept of it, and where it stops. Included by test_main.cpp.
#pragma once

#include "app/GiftWheel.hpp"

namespace gift_wheel_tests {

inline void test_gift_wheel() {
    namespace w = pv::app::wheel;
    // Never spun, the same day, the next, and a clock set back.
    CHECK(w::new_day({}, "2026-12-21"));
    const w::State s{"2026-12-21", "gen2-celebi", "pokegold-2"};
    CHECK(!w::new_day(s, "2026-12-21") && w::new_day(s, "2026-12-22") && w::new_day(s, "2027-01-01"));
    CHECK(!w::new_day(s, "2026-12-20") && !w::new_day(s, "") && !w::new_day({}, "soon"));
    // Kept in its file; anything unreadable is a wheel never spun.
    const auto dir = fresh_dir("gift-wheel");
    std::string err;
    CHECK(w::load(dir / "none.json").day.empty());
    CHECK(w::store(dir / "wheel.json", s, &err));
    const w::State back = w::load(dir / "wheel.json");
    CHECK(back.day == s.day && back.gift == s.gift && back.save == s.save);
    CHECK(w::parse_state("{").day.empty() && w::parse_state("{\"day\":\"yesterday\",\"gift\":\"a\",\"save\":\"b\"}").gift.empty());
    const w::State half = w::parse_state("{\"day\":\"2026-12-21\",\"gift\":\"a\"}");
    CHECK(half.day == "2026-12-21" && half.gift.empty() && half.save.empty());
    // Every gift as often as the others, in enough parts.
    CHECK(w::segments(0) == 0 && w::segments(1) == 8 && w::segments(2) == 8 && w::segments(3) == 9 && w::segments(8) == 8 && w::segments(30) == 30);
    // It stops with the right part under the pointer, wherever it started, and never turns back.
    for (int count : {8, 9, 30})
        for (int seg = 0; seg < count; seg++) {
            CHECK(w::under_pointer(w::rest_turn(seg, count), count) == seg);
            for (double from : {0.0, 0.37, 0.99}) {
                CHECK(std::abs(w::turn_at(0, from, seg, count) - from) < 1e-9);
                CHECK(w::under_pointer(w::turn_at(w::kSpinSeconds, from, seg, count), count) == seg);
                CHECK(w::turn_at(99, from, seg, count) == w::turn_at(w::kSpinSeconds, from, seg, count));
                double last = from;
                bool on = true;
                for (int i = 1; i <= 50; i++) {
                    const double t = w::turn_at(w::kSpinSeconds * i / 50, from, seg, count);
                    on = on && t >= last;
                    last = t;
                }
                CHECK(on);
            }
        }
}

} // namespace gift_wheel_tests
