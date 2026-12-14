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
    // At the minimum width four 2x pictures fit edge-to-edge. The shell
    // margins may overlap or hang off the edge to keep the pictures intact.
    double pictures = 0;
    for (int scale : scales) pictures += 160 * scale;
    if (n > 1 && pictures <= window_w && gap < -(total - pictures) / n) {
        const double picture_gap = (window_w - pictures) / (n - 1);
        double left = 0;
        for (int i = 0; i < n; ++i) {
            out[i].x = std::round(left) - std::round(50.0 * scales[i] / 3);
            left += 160 * scales[i] + picture_gap;
        }
        return out;
    }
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

FkeyAction fkey_action(int key, int count, int focus, bool at_games) {
    const int target = focus_for_fkey(key, count, -1);
    if (target < 0) return FkeyAction::None;
    return target == focus && at_games ? FkeyAction::ToggleMenu : FkeyAction::Focus;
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

StartAction start_action(bool is_n64, const RunningGames& r) {
    if (r.this_one) return StartAction::Focus;
    if (r.start_pending) return StartAction::Wait;
    if (is_n64 && r.handhelds > 0) return StartAction::ConfirmStadium;
    if (!is_n64 && r.stadium) return StartAction::ReplaceStadium;
    if (r.leaving) return StartAction::StartWhenEmpty;
    return is_n64 || can_start_another(r.handhelds) ? StartAction::Start : StartAction::Full;
}

StageRect volume_panel(StageRect shell, const std::vector<StageRect>& screens, int selected,
                       double width, double height, double ui_scale) {
    if (selected < 0 || selected >= (int)screens.size()) return {};
    const auto& picture = screens[selected];
    const double w = 144 * ui_scale, h = 225 * ui_scale, margin = 8 * ui_scale;
    const double top = 124 * ui_scale, y_limit = height - h - margin;
    if (y_limit < top || width < w + 2 * margin) return {};
    const double y = std::clamp(shell.y, top, y_limit);
    const auto fits = [&](const StageRect& r) {
        if (r.x < margin || r.x + r.w > width - margin || r.y < top || r.y + r.h > height - margin) return false;
        return std::none_of(screens.begin(), screens.end(), [&](const StageRect& other) {
            return r.x < other.x + other.w && other.x < r.x + r.w &&
                   r.y < other.y + other.h && other.y < r.y + r.h;
        });
    };
    const double below = picture.y + picture.h + margin;
    const double inset = std::clamp(shell.x + (shell.w - w) / 2, margin, width - w - margin);
    for (const auto& r : {StageRect{shell.x + shell.w + margin, y, w, h}, StageRect{shell.x - margin - w, y, w, h},
                          StageRect{inset, below, w, std::min(h, height - below - margin)}}) {
        if (r.h >= 118 * ui_scale && fits(r)) return r;
    }
    return {};
}

TvLayout tv_layout(double window_w, int window_h, double top) {
    // At scale 1, in pixels: an 800 x 600 screen in a 28 px frame on 12 px feet, and
    // a 400 x 150 console with 40 px of its cartridge showing above it.
    constexpr double kFrame = 28, kFeet = 12, kTvW = 800 + 2 * kFrame, kTvH = 600 + 2 * kFrame;
    constexpr double kConsoleW = 400, kConsoleH = 150, kPeek = 40, kCartW = 200, kGap = 18;
    TvLayout t;
    t.scale = window_h < kShortWindowHeight ? 0.8 : std::max(1.0, window_h / 1080.0);
    t.scale = std::min(t.scale, 0.96 * window_w / kTvW); // a tall, narrow window
    const double k = t.scale;
    const double left = window_h - top - (kTvH + kFeet) * k;
    // The console and three equal spaces share what the TV leaves.
    t.console_scale = std::clamp((left - 3 * 8 * k) / (kConsoleH + kPeek), 0.3 * k, k);
    const double c = t.console_scale;
    const double gap = std::min(kGap * 2 * k, std::max(0.0, (left - (kConsoleH + kPeek) * c) / 3));
    const double used = (kTvH + kFeet) * k + (kConsoleH + kPeek) * c + gap;
    const double y = std::round(top + std::max(0.0, (window_h - top - used) / 2));
    const double tv_w = std::round(kTvW * k), tv_h = std::round(kTvH * k);
    t.tv = {std::round((window_w - tv_w) / 2), y, tv_w, tv_h};
    t.screen = {t.tv.x + std::round(kFrame * k), y + std::round(kFrame * k), std::round(800 * k), std::round(600 * k)};
    const double console_y = std::round(y + (kTvH + kFeet) * k + gap + kPeek * c);
    t.console = {std::round((window_w - kConsoleW * c) / 2), console_y, std::round(kConsoleW * c), std::round(kConsoleH * c)};
    t.cart = {std::round((window_w - kCartW * c) / 2), std::round(console_y - kPeek * c), std::round(kCartW * c),
              std::round(kPeek * c)};
    return t;
}

PortPads assign_ports(const PortPads& previous, const std::vector<int>& connected, int settings_pad) {
    auto is_connected = [&](int key) { return std::find(connected.begin(), connected.end(), key) != connected.end(); };
    PortPads out = previous;
    for (int& key : out)
        if (key >= 0 && !is_connected(key)) key = -1;
    auto place = [&](int key) {
        if (std::find(out.begin(), out.end(), key) != out.end()) return;
        const auto free = std::find(out.begin(), out.end(), -1);
        if (free != out.end()) *free = key;
    };
    if (settings_pad >= 0 && is_connected(settings_pad) && out[0] != settings_pad) {
        const int other = out[0];
        std::replace(out.begin(), out.end(), settings_pad, -1);
        out[0] = settings_pad;
        if (other >= 0) place(other);
    }
    for (int key : connected) place(key);
    return out;
}

platform::pad::Ports route_ports(const PortRouting& r) {
    platform::pad::Ports out = platform::pad::initial_ports();
    for (size_t i = 0; i < out.size(); i++)
        if (r.ports[i] >= 0) out[i].plugged = true;
    if (!r.window_active) return out;
    for (size_t i = 0; i < out.size() && r.pads; i++)
        for (const auto& [key, state] : r.controllers)
            if (key >= 0 && key == r.ports[i] && key != r.menu_pad) out[i] = n64_merge(out[i], state);
    if (r.keyboard && r.menu_pad < 0) out[0] = n64_merge(out[0], r.keys);
    return out;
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

int pad_game(const InputRouting& r, int key) {
    const int n = (int)r.live.size();
    if (key < 0 || key == r.menu_pad) return -1;
    auto fed = [&](int i) { return i >= 0 && i < n && r.live[i] && (r.fed.empty() || (i < (int)r.fed.size() && r.fed[i])); };
    for (int i = 0; i < n && i < (int)r.assigned.size(); i++)
        if (r.assigned[i] == key) return r.pads_to_games && fed(i) ? i : -1; // its own handheld only
    // Unassigned: the Settings controller (or any, with none chosen) follows the keyboard to the focus.
    if (!r.keyboard_to_focus || (r.settings_pad >= 0 && key != r.settings_pad)) return -1;
    return fed(r.focus) ? r.focus : -1;
}

std::vector<uint32_t> route_input(const InputRouting& r) {
    const int n = (int)r.live.size();
    std::vector<uint32_t> out(n, 0);
    if (!r.window_active) return out;
    const bool focus_fed = r.focus >= 0 && r.focus < n && r.live[r.focus] &&
                           (r.fed.empty() || (r.focus < (int)r.fed.size() && r.fed[r.focus]));
    if (r.keyboard_to_focus && focus_fed && r.menu_pad < 0) out[r.focus] |= r.keyboard;
    for (const auto& p : r.pads)
        if (const int i = pad_game(r, p.key); i >= 0) out[i] |= p.mask;
    return out;
}

int pad_target(const InputRouting& r, int pad) {
    if (pad < 0) return -1;
    const int n = (int)r.live.size();
    for (int i = 0; i < n && i < (int)r.assigned.size(); i++)
        if (r.assigned[i] == pad) return r.live[i] ? i : -1;
    if (r.settings_pad >= 0 && pad != r.settings_pad) return -1;
    return r.focus >= 0 && r.focus < n && r.live[r.focus] ? r.focus : -1;
}

int menu_button(const Bindings& b, ControllerKind kind) {
    const int code = kind == ControllerKind::XInput ? xi::RThumb : 11;
    const auto& bound = b.pad(kind);
    return std::find(bound.begin(), bound.end(), code) == bound.end() ? code : -1;
}

uint32_t without_hidden(uint32_t& hidden, uint32_t held) {
    hidden &= held;
    return held & ~hidden;
}

CableEnds cable_ends(double ax, double ay, double ka, double bx, double by, double kb) {
    // Port centres on the 3x shell: 579 (right side) and 1 (left side), 130 from the top.
    constexpr double kRight = 579, kLeft = 1, kPortY = 130;
    CableEnds e;
    e.a_is_left = ax <= bx;
    e.a = {ax + (e.a_is_left ? kRight : kLeft) * ka / 3.0, ay + kPortY * ka / 3.0};
    e.b = {bx + (e.a_is_left ? kLeft : kRight) * kb / 3.0, by + kPortY * kb / 3.0};
    return e;
}

StagePoint cable_point(StagePoint p, StagePoint q, double sag, double t) {
    // A cubic curve; its middle hangs `sag` below the line between the ends.
    const double drop = sag * 4.0 / 3.0, s = 1.0 - t;
    const double dx = (q.x - p.x) * 0.22;
    const double c0 = s * s * s, c1 = 3 * s * s * t, c2 = 3 * s * t * t, c3 = t * t * t;
    return {c0 * p.x + c1 * (p.x + dx) + c2 * (q.x - dx) + c3 * q.x,
            c0 * p.y + c1 * (p.y + drop) + c2 * (q.y + drop) + c3 * q.y};
}

double distance_to_segment(StagePoint p, StagePoint a, StagePoint b) {
    const double dx = b.x - a.x, dy = b.y - a.y, len2 = dx * dx + dy * dy;
    const double t = len2 > 0 ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / len2, 0.0, 1.0) : 0.0;
    return std::hypot(p.x - (a.x + t * dx), p.y - (a.y + t * dy));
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

GameGain game_gain(double focus_fade, int app_volume, bool force_mute) {
    if (force_mute) return {0, true};
    const int volume = faded_volume(focus_fade, app_volume);
    return {volume, volume == 0};
}

int free_controller_slot(const std::vector<int>& taken) {
    for (int slot = 0; slot < kMaxHandhelds; ++slot)
        if (std::find(taken.begin(), taken.end(), slot) == taken.end()) return slot;
    return -1;
}

bool keys_were_with_game(bool before, const ForegroundState& s, bool host_pick) {
    if (!s.keyboard) return before;
    if (s.focused_foreground || s.pending) return true;
    if (host_pick) return false;
    return before;
}

// Never because a game merely "has the keyboard": a click on the host's own window activates
// it, and handing the foreground back right away would swallow that click (and every next one).
ForegroundAction foreground_action(const ForegroundState& s) {
    if (!s.keyboard || s.covered) return s.game_foreground ? ForegroundAction::ToHost : ForegroundAction::None;
    if (s.focused_foreground) return ForegroundAction::None;
    // Another program has it, or the game cannot take it yet.
    if (!(s.host_foreground || s.game_foreground) || !s.window_shown) return ForegroundAction::None;
    return s.pending || s.overlay_closed ? ForegroundAction::ToGame : ForegroundAction::None;
}

CartDrop cart_drop(bool on_stage, int over_handheld, bool can_start, bool can_connect) {
    if (!on_stage || !can_start) return CartDrop::FlyBack;
    if (over_handheld >= 0) return can_connect ? CartDrop::StartConnected : CartDrop::FlyBack;
    return CartDrop::StartAlone;
}

} // namespace pv::app
