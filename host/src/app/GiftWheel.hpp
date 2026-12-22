// The event gifts' wheel: one spin a day, for all games together. What it stopped on is written down
// before it turns, so ending the app never gives another try, and the prize stays the player's until
// its save has it: no new spin before that.
#pragma once

#include <cstddef>
#include <filesystem>
#include <string>

namespace pv::app::wheel {

struct State {
    std::string day;  // "YYYY-MM-DD" of the last spin; empty: never
    std::string gift; // what it stopped on (EventGift::id)
    std::string save; // the save it was spun for
};

State parse_state(const std::string& text); // anything unreadable is a wheel never spun
std::string state_text(const State& s);
State load(const std::filesystem::path& file);
bool store(const std::filesystem::path& file, const State& s, std::string* err);

// A new day has come since the last spin. A clock set back gives none.
bool new_day(const State& s, const std::string& today);

// The wheel shows each gift the same number of times, in at least kMinSegments parts.
constexpr int kMinSegments = 8;
int segments(int gifts);

// How far it has turned (in turns, clockwise) `t` seconds into a spin that ends with part `segment` of
// `count` under the pointer at the top. Part 0's middle is there before the first spin.
constexpr double kSpinSeconds = 5.0;
constexpr int kSpinTurns = 6;
double rest_turn(int segment, int count);          // 0 up to 1
double turn_at(double t, double from, int segment, int count);
int under_pointer(double turn, int count);         // the part under the pointer

} // namespace pv::app::wheel
