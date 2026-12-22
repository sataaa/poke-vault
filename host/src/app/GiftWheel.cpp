#include "GiftWheel.hpp"

#include <algorithm>
#include <cmath>

#include "../platform/Fs.hpp"
#include "Json.hpp"

namespace pv::app::wheel {

namespace {
bool day_ok(const std::string& d) {
    if (d.size() != 10) return false;
    for (size_t i = 0; i < d.size(); i++)
        if (i == 4 || i == 7 ? d[i] != '-' : d[i] < '0' || d[i] > '9') return false;
    return true;
}
} // namespace

State parse_state(const std::string& text) {
    std::string err;
    const Json j = Json::parse(text, &err);
    State s;
    if (!err.empty()) return s;
    s.day = j["day"].as_string("");
    if (!day_ok(s.day)) return {};
    s.gift = j["gift"].as_string("");
    s.save = j["save"].as_string("");
    if (s.gift.empty() || s.save.empty()) s.gift.clear(), s.save.clear();
    return s;
}

std::string state_text(const State& s) {
    Json j = Json::object();
    j.set("day", s.day);
    j.set("gift", s.gift);
    j.set("save", s.save);
    return j.dump();
}

State load(const std::filesystem::path& file) { return parse_state(platform::read_text(file)); }

bool store(const std::filesystem::path& file, const State& s, std::string* err) {
    return platform::write_text_atomic(file, state_text(s), err);
}

bool new_day(const State& s, const std::string& today) { return day_ok(today) && today > s.day; }

int segments(int gifts) {
    if (gifts <= 0) return 0;
    return gifts * ((kMinSegments + gifts - 1) / gifts);
}

double rest_turn(int segment, int count) {
    if (count <= 0) return 0;
    const double turn = 1.0 - (double)segment / count;
    return turn >= 1.0 ? 0.0 : turn;
}

double turn_at(double t, double from, int segment, int count) {
    const double start = from - std::floor(from);
    const double end = kSpinTurns + rest_turn(segment, count);
    const double x = std::clamp(t / kSpinSeconds, 0.0, 1.0);
    return start + (end - start) * (1.0 - std::pow(1.0 - x, 3.0)); // fast at once, then slower and slower
}

int under_pointer(double turn, int count) {
    if (count <= 0) return -1;
    const double back = std::ceil(turn) - turn; // clockwise turns bring earlier parts to the top
    return (int)std::floor(back * count + 0.5) % count;
}

} // namespace pv::app::wheel
