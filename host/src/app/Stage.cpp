#include "Stage.hpp"

#include <algorithm>
#include <cmath>

namespace pv::app {

namespace {

constexpr double kShellW3 = 580, kShellH3 = 712; // shell at 3x
constexpr double kGap = 200;                      // between handhelds, per 1080 px of height
constexpr double kMinGap = 16;                    // below this the focused handheld drops to 2x
constexpr double kEdge = 16;                      // kept free at the window edges when tight

int unit(int window_h) { return std::max(1, window_h / 1080); }

std::vector<StageSlot> place(const std::vector<int>& scales, double window_w, int window_h) {
    const int n = (int)scales.size();
    std::vector<StageSlot> out(n);
    double total = 0;
    for (int i = 0; i < n; i++) {
        out[i].scale = scales[i];
        out[i].w = shell_width(scales[i]);
        total += out[i].w;
    }
    // Equal spaces between the handhelds and at both edges, at most kGap between them.
    double gap = std::min(kGap * unit(window_h), (window_w - total) / (n + 1));
    if (gap < kMinGap && n > 1) gap = (window_w - 2 * kEdge - total) / (n - 1); // may be negative: overlap
    const double span = total + gap * (n - 1);
    double x = std::round((window_w - span) / 2);
    for (int i = 0; i < n; i++) {
        out[i].x = std::round(x);
        x += out[i].w + gap;
    }
    return out;
}

} // namespace

bool can_start_another(int running) { return running < kMaxHandhelds; }

int focus_after_start(int count_after) { return count_after > 0 ? count_after - 1 : -1; }

int focus_after_stop(int focus, int removed, int count_after) {
    if (count_after <= 0) return -1;
    if (focus < 0) return -1;
    if (removed < focus) return focus - 1;
    if (removed > focus) return std::min(focus, count_after - 1);
    return std::min(removed > 0 ? removed - 1 : 0, count_after - 1);
}

int nearest_live(const std::vector<bool>& live, int from) {
    const int n = (int)live.size();
    if (from >= 0 && from < n && live[from]) return from;
    if (from < 0 || from >= n) from = std::clamp(from, 0, std::max(0, n - 1));
    for (int d = 1; d < n; d++) {
        if (from - d >= 0 && live[from - d]) return from - d;
        if (from + d < n && live[from + d]) return from + d;
    }
    return -1;
}

int focus_for_fkey(int key, int count, int focus) {
    if (key >= 0 && key < count && key < kMaxHandhelds) return key;
    return focus;
}

int handheld_scale(int count, int index, int focus, int window_h) {
    const int u = unit(window_h);
    if (window_h < kShortWindowHeight) return 2;
    if (count <= 2) return 3 * u;
    return index == focus ? 3 * u : 2 * u;
}

double shell_width(int scale) { return std::round(kShellW3 * scale / 3.0); }
double shell_height(int scale) { return std::round(kShellH3 * scale / 3.0); }

std::vector<StageSlot> stage_layout(int count, int focus, double window_w, int window_h) {
    if (count <= 0) return {};
    std::vector<int> scales(count);
    for (int i = 0; i < count; i++) scales[i] = handheld_scale(count, i, focus, window_h);
    auto slots = place(scales, window_w, window_h);
    const int smallest = *std::min_element(scales.begin(), scales.end());
    const int largest = *std::max_element(scales.begin(), scales.end());
    if (largest > smallest && slots[1].x - (slots[0].x + slots[0].w) < kMinGap) {
        std::fill(scales.begin(), scales.end(), smallest); // the focused one drops to 2x too
        slots = place(scales, window_w, window_h);
    }
    return slots;
}

int pad_key(ControllerKind kind, int index) {
    if (index < 0) return -1;
    return (kind == ControllerKind::XInput ? 0 : 1000) + index;
}

std::vector<int> surviving_assignments(const std::vector<int>& assigned, const std::vector<int>& connected) {
    std::vector<int> out = assigned;
    for (int& key : out)
        if (key >= 0 && std::find(connected.begin(), connected.end(), key) == connected.end()) key = -1;
    return out;
}

std::vector<uint32_t> route_input(const InputRouting& r) {
    const int n = (int)r.live.size();
    std::vector<uint32_t> out(n, 0);
    if (!r.window_active) return out;
    auto assigned_somewhere = [&](int key) {
        for (int i = 0; i < n && i < (int)r.assigned.size(); i++)
            if (r.assigned[i] == key) return true;
        return false;
    };
    if (r.keyboard_to_focus && r.focus >= 0 && r.focus < n && r.live[r.focus]) {
        uint32_t m = r.keyboard;
        for (const auto& p : r.pads) {
            if (p.key < 0 || assigned_somewhere(p.key)) continue;
            if (r.settings_pad >= 0 && p.key != r.settings_pad) continue;
            m |= p.mask;
        }
        out[r.focus] |= m;
    }
    if (r.pads_to_games) {
        for (int i = 0; i < n && i < (int)r.assigned.size(); i++) {
            if (!r.live[i] || r.assigned[i] < 0) continue;
            for (const auto& p : r.pads)
                if (p.key == r.assigned[i]) out[i] |= p.mask;
        }
    }
    return out;
}

bool is_audible(int index, int focus, bool powering_off) { return index >= 0 && index == focus && !powering_off; }

double fade_toward(double level, double target, double dt, double seconds) {
    if (seconds <= 0) return target;
    const double step = dt / seconds;
    if (std::abs(target - level) <= step) return target;
    return level + (target > level ? step : -step);
}

int faded_volume(double level, int game_volume) {
    return (int)std::lround(std::clamp(level, 0.0, 1.0) * std::clamp(game_volume, 0, 100));
}

} // namespace pv::app
