#include "Stage.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace pv::app {

ScreenRect picture_size(ScreenShape shape, double p) {
    switch (shape) {
    case ScreenShape::GameBoyAdvance: return {0, 0, std::round(240 * p), std::round(160 * p)};
    case ScreenShape::SuperGameBoy: return {0, 0, std::round(256 * p), std::round(224 * p)};
    case ScreenShape::PokemonMini: return {0, 0, std::round(96 * p), std::round(64 * p)};
    case ScreenShape::DsStacked: return {0, 0, std::round(256 * p), std::round(384 * p)};
    case ScreenShape::DsSide: return {0, 0, std::round(512 * p), std::round(192 * p)};
    default: return {0, 0, std::round(160 * p), std::round(144 * p)};
    }
}

ShellGeometry shell_geometry(ScreenShape shape, double p) {
    const ScreenRect pic = picture_size(shape, std::max(1.0, p)); // never a collapsed shell (no picture yet)
    ShellGeometry g;
    double left = 0, top = 0; // the picture's place in the shell
    if (shape == ScreenShape::GameBoyAdvance) {
        // Wide: 12 units of lens around the picture and of body over and under it, 96-unit wings.
        const double u = g.unit = pic.h / 320;
        left = std::round(108 * u);
        top = std::round(24 * u);
        g.w = 2 * left + pic.w;
        g.h = std::round(pic.h + 48 * u);
    } else if (shape == ScreenShape::DsStacked) {
        // A clamshell, open: the lens round both screens, the D-pad and the buttons on wings beside
        // the bottom screen (120 units each), 24 over and under them (1 unit at 2x).
        const double u = g.unit = pic.h / 768;
        left = std::round(120 * u);
        top = std::round(24 * u);
        g.w = 2 * left + pic.w;
        g.h = std::round(pic.h + 48 * u);
    } else if (shape == ScreenShape::DsSide) {
        // Both screens side by side in a wide body, the D-pad and the buttons in a band under them.
        const double u = g.unit = pic.h / 384;
        left = std::round(24 * u);
        top = std::round(24 * u);
        g.w = 2 * left + pic.w;
        g.h = std::round(pic.h + 136 * u);
    } else if (shape == ScreenShape::PokemonMini) {
        // A small body, wider than tall as the real one: 12 units of lens, 36 of body at the
        // sides, 28 over it (the power button on the top edge), the controls in 112 under it.
        const double u = g.unit = pic.h / 192;
        left = std::round(48 * u);
        top = std::round(40 * u);
        g.w = 2 * left + pic.w;
        g.h = std::round(pic.h + 164 * u);
    } else {
        // Upright: 12 units of lens, 10 of body at the sides, 8 over it, the controls in 104 under it.
        const double u = g.unit = pic.h / 432;
        left = std::round(22 * u);
        top = std::round(20 * u);
        g.w = 2 * left + pic.w;
        g.h = std::round(pic.h + 136 * u);
    }
    const double u = g.unit;
    g.screen = {left, top, pic.w, pic.h};
    const double m = std::round(12 * u);
    g.lens = {left - m, top - m, pic.w + 2 * m, pic.h + 2 * m};
    g.above = std::round(40 * u);
    g.port_left = 0; // on the shell's edges
    g.port_right = g.w;
    g.port_y = 60 * u;
    g.speaker_r = 22 * u;
    g.speaker_x = g.w - 24 * u;
    g.speaker_y = -18 * u;
    return g;
}

ScreenRect handheld_screen_rect(double sx, double sy, double p, ScreenShape shape) {
    const ShellGeometry g = shell_geometry(shape, p);
    return {std::round(sx + g.screen.x), std::round(sy + g.screen.y), g.screen.w, g.screen.h};
}

ScreenRect fit_picture(double pic_w, double pic_h, double page_w, double page_h) {
    if (pic_w <= 0 || pic_h <= 0 || page_w <= 0 || page_h <= 0) return {};
    const double k = std::min(page_w / pic_w, page_h / pic_h);
    const double w = std::min(page_w, std::round(pic_w * k)), h = std::min(page_h, std::round(pic_h * k));
    return {std::floor((page_w - w) / 2), std::floor((page_h - h) / 2), w, h};
}

ScreenRect whole_picture(double pic_w, double pic_h, double page_w, double page_h, int step, int* multiple) {
    if (multiple) *multiple = 0;
    if (pic_w <= 0 || pic_h <= 0 || page_w <= 0 || page_h <= 0) return {};
    int n = (int)std::floor(std::min(std::floor(page_w) / pic_w, std::floor(page_h) / pic_h));
    if (n < 1) return fit_picture(pic_w, pic_h, page_w, page_h);
    if (step > 1 && n >= step) n -= n % step;
    if (multiple) *multiple = n;
    const double w = pic_w * n, h = pic_h * n;
    return {std::floor((page_w - w) / 2), std::floor((page_h - h) / 2), w, h};
}

SoloPicture solo_picture(SoloSystem system, bool whole_number, double page_w, double page_h) {
    SoloPicture p;
    int step = 1;
    switch (system) {
    case SoloSystem::GameBoy: p.pic_w = 160, p.pic_h = 144; break;
    case SoloSystem::SuperGameBoy: p.pic_w = 256, p.pic_h = 224; break;
    case SoloSystem::GameBoyAdvance: p.pic_w = 240, p.pic_h = 160; break;
    case SoloSystem::Nintendo64: p.pic_w = 320, p.pic_h = 240, step = 2; break;
    case SoloSystem::GameCube: p.pic_w = 640, p.pic_h = 480, whole_number = false; break;
    case SoloSystem::PokemonMini: p.pic_w = 96, p.pic_h = 64; break;
    case SoloSystem::DsStacked: p.pic_w = 256, p.pic_h = 384; break;
    case SoloSystem::DsSide: p.pic_w = 512, p.pic_h = 192; break;
    }
    p.rect = whole_number ? whole_picture(p.pic_w, p.pic_h, page_w, page_h, step, &p.multiple)
                          : fit_picture(p.pic_w, p.pic_h, page_w, page_h);
    return p;
}

const char* solo_system_name(SoloSystem system) {
    switch (system) {
    case SoloSystem::GameBoy: return "Game Boy";
    case SoloSystem::SuperGameBoy: return "Super Game Boy";
    case SoloSystem::GameBoyAdvance: return "Game Boy Advance";
    case SoloSystem::Nintendo64: return "Nintendo 64";
    case SoloSystem::GameCube: return "GameCube";
    case SoloSystem::PokemonMini: return "Pokémon mini";
    case SoloSystem::DsStacked: return "Nintendo DS (stacked)";
    case SoloSystem::DsSide: return "Nintendo DS (side by side)";
    }
    return "?";
}

ScreenShape ds_shape(DsArrangement a, double page_w, double page_h, double top) {
    if (a == DsArrangement::Stacked) return ScreenShape::DsStacked;
    if (a == DsArrangement::SideBySide) return ScreenShape::DsSide;
    const std::vector<StageSlot> slots = stage_layout({ScreenShape::DsStacked}, 0, page_w, page_h, top);
    return !slots.empty() && slots[0].picture >= 2 ? ScreenShape::DsStacked : ScreenShape::DsSide;
}

const char* ds_arrangement_key(DsArrangement a) {
    switch (a) {
    case DsArrangement::Stacked: return "stacked";
    case DsArrangement::SideBySide: return "side";
    default: return "auto";
    }
}

DsArrangement ds_arrangement_from(const std::string& key) {
    if (key == "stacked") return DsArrangement::Stacked;
    if (key == "side") return DsArrangement::SideBySide;
    return DsArrangement::Auto;
}

int mini_most_multiple(double window_h) { return std::max(4, (int)(6 * window_h / 1080)); }

bool solo_can_show(bool live, bool restarting, bool restart_pending, bool turn_off_asked) {
    return live && !restarting && !restart_pending && !turn_off_asked;
}

int solo_focus(int shown, int wanted, const std::vector<bool>& showable) {
    if (shown < 0) return wanted;
    return wanted >= 0 && wanted < (int)showable.size() && showable[wanted] ? wanted : shown;
}

int solo_after(int shown, int focus, bool page_free, const std::vector<bool>& showable) {
    const int n = (int)showable.size();
    if (!page_free || shown < 0 || shown >= n || !showable[shown]) return -1;
    return focus >= 0 && focus < n && showable[focus] ? focus : shown;
}

namespace {

constexpr double kShellGap = 200; // most between handhelds, per 1080 px of height
constexpr double kMinGap = 16; // least between handhelds, and from the window's sides

int unit(double window_h) { return std::max(1, (int)window_h / 1080); }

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

namespace {

// One way of placing them: which handhelds share a row (two rows at most, two per row then).
struct Arrangement {
    int rows = 1;
    std::array<std::array<int, kMaxHandhelds>, 2> row{}; // handheld indices
    std::array<int, 2> count{};
};

// Lexicographic score, larger is better.
using Score = std::array<double, 2 + kMaxHandhelds + 4>;

} // namespace

std::vector<StageSlot> stage_layout(const std::vector<ScreenShape>& shapes, int focus, double window_w, double window_h,
                                    double top, StageRect keep_clear, StageRect keep_clear_left) {
    const int n = std::min((int)shapes.size(), kMaxHandhelds);
    if (n <= 0) return {};
    const double stage_h = window_h - top;
    std::vector<Arrangement> arrangements;
    {
        Arrangement one;
        for (int i = 0; i < n; i++) one.row[0][one.count[0]++] = i;
        arrangements.push_back(one);
        // Two rows in start order (2+1, 2+2); then, with three or four, the other way of pairing them
        // (1 over 2+3; 1 and 3 over 2 and 4), for when a large picture only fits beside small ones.
        auto two = [&](std::initializer_list<int> upper, std::initializer_list<int> lower) {
            Arrangement a;
            a.rows = 2;
            for (int i : upper) a.row[0][a.count[0]++] = i;
            for (int i : lower) a.row[1][a.count[1]++] = i;
            arrangements.push_back(a);
        };
        if (n == 2) two({0}, {1});
        if (n == 3) two({0, 1}, {2}), two({0}, {1, 2});
        if (n == 4) two({0, 1}, {2, 3}), two({0, 2}, {1, 3});
    }
    // Every shell each one could have, up to the largest that fits alone.
    constexpr int kMost = 16;
    std::array<std::array<ShellGeometry, kMost + 1>, kMaxHandhelds> table;
    std::array<int, kMaxHandhelds> most{}, floors{};
    std::array<std::array<double, kMost + 1>, kMaxHandhelds> size{}; // the picture's size: sqrt(area)
    for (int i = 0; i < n; i++) {
        most[i] = 1;
        for (int p = 1; p <= kMost; p++) {
            table[i][p] = shell_geometry(shapes[i], p);
            size[i][p] = std::sqrt(table[i][p].screen.w * table[i][p].screen.h);
            if (shapes[i] == ScreenShape::PokemonMini && p > mini_most_multiple(window_h)) continue;
            if (p > 1 && (table[i][p].w + 2 * kMinGap <= window_w && table[i][p].h + table[i][p].above <= stage_h)) most[i] = p;
        }
        floors[i] = shapes[i] == ScreenShape::GameBoy ? handheld_scale(n, i, focus, (int)window_h) : 1; // its size on main
    }

    // Places them; false when they do not fit. A row beside `keep_clear` (its height band meets it)
    // has only the width left of it. Handhelds and rows 16 px apart.
    std::array<int, kMaxHandhelds> pictures{};
    auto place = [&](const Arrangement& a, std::vector<StageSlot>* out) {
        std::array<double, 2> tall{};
        double height = kMinGap * (a.rows - 1);
        for (int r = 0; r < a.rows; r++) {
            for (int k = 0; k < a.count[r]; k++) {
                const ShellGeometry& g = table[a.row[r][k]][pictures[a.row[r][k]]];
                tall[r] = std::max(tall[r], g.h + g.above);
            }
            height += tall[r];
        }
        if (height > stage_h) return false;
        double y = top + (stage_h - height) / 2;
        for (int r = 0; r < a.rows; r++) {
            const bool beside = keep_clear.w > 0 && y < keep_clear.y + keep_clear.h && keep_clear.y < y + tall[r];
            const bool beside_left =
                keep_clear_left.w > 0 && y < keep_clear_left.y + keep_clear_left.h && keep_clear_left.y < y + tall[r];
            const double left = beside_left ? keep_clear_left.x + keep_clear_left.w : 0.0;
            const double room = (beside ? keep_clear.x : window_w) - left;
            double width = 0;
            for (int k = 0; k < a.count[r]; k++) width += table[a.row[r][k]][pictures[a.row[r][k]]].w;
            if (width + kMinGap * (a.count[r] + 1) > room) return false;
            if (out) {
                const double gap = std::max(kMinGap, std::min(kShellGap * unit(window_h), (room - width) / (a.count[r] + 1)));
                double x = left + std::round((room - width - gap * (a.count[r] - 1)) / 2);
                for (int k = 0; k < a.count[r]; k++) {
                    const int i = a.row[r][k];
                    const ShellGeometry& g = table[i][pictures[i]];
                    StageSlot& s = (*out)[i];
                    s.picture = pictures[i];
                    s.w = g.w;
                    s.h = g.h;
                    s.x = std::round(x);
                    s.y = std::round(y + (tall[r] - g.h - g.above) / 2 + g.above);
                    s.row = r;
                    x += g.w + gap;
                }
            }
            y += tall[r] + kMinGap;
        }
        return true;
    };

    // The score: as few Game Boys below their size on main as can be; the smallest picture as large
    // as can be, then the next smallest and so on (two: as even as can be, then the larger one); the
    // focused one as large as can be; the larger pictures nearest it; one row rather than two; the
    // first arrangement of equals.
    auto score_of = [&](const std::array<int, kMaxHandhelds>& pics, int arrangement) {
        Score sc{};
        std::array<double, kMaxHandhelds> sizes{}, sizes_unsorted{};
        double below = 0;
        for (int i = 0; i < n; i++) {
            if (pics[i] < floors[i]) below++;
            sizes[i] = sizes_unsorted[i] = size[i][pics[i]];
        }
        std::sort(sizes.begin(), sizes.begin() + n);
        int k = 0;
        sc[k++] = -below;
        if (n == 2) {
            sc[k++] = sizes[0];
            sc[k++] = -(sizes[1] - sizes[0]);
            sc[k++] = sizes[1];
        } else {
            for (int i = 0; i < n; i++) sc[k++] = sizes[i];
        }
        sc[k++] = focus >= 0 && focus < n ? size[focus][pics[focus]] : 0;
        double far = 0; // the larger pictures beside the focused one
        for (int i = 0; i < n; i++) far += std::abs(i - (focus >= 0 ? focus : n - 1)) * sizes_unsorted[i];
        sc[k++] = -far;
        sc[k++] = arrangement >= 0 ? -(double)arrangements[arrangement].rows : 0;
        sc[k++] = -(double)arrangement;
        for (; k < (int)sc.size(); k++) sc[k] = -1e9;
        return sc;
    };
    // Whether the best one could still be beaten with the first `fixed` chosen and the rest at their
    // largest (the leading parts of the score only grow with the sizes).
    auto could_beat = [&](const Score& best, int fixed) {
        std::array<int, kMaxHandhelds> hope = pictures;
        for (int i = fixed; i < n; i++) hope[i] = most[i];
        const Score h = score_of(hope, -1);
        // n == 2: only the floor and the smallest size grow surely with the sizes.
        const int parts = 1 + (n == 2 ? 1 : n);
        for (int k = 0; k < parts; k++) {
            if (h[k] != best[k]) return h[k] > best[k];
        }
        return true;
    };
    Score best{};
    std::array<int, kMaxHandhelds> best_pictures{};
    int best_arrangement = -1;
    auto walk = [&](auto&& self, int i) -> void {
        if (best_arrangement >= 0 && !could_beat(best, i)) return;
        if (i == n) {
            for (int a = 0; a < (int)arrangements.size(); a++) {
                if (!place(arrangements[a], nullptr)) continue;
                const Score sc = score_of(pictures, a);
                if (best_arrangement < 0 || sc > best) best = sc, best_pictures = pictures, best_arrangement = a;
            }
            return;
        }
        for (int p = most[i]; p >= 1; p--) { // largest first: the best is found early, the rest cut off
            pictures[i] = p;
            self(self, i + 1);
        }
    };
    walk(walk, 0);

    std::vector<StageSlot> out(n);
    if (best_arrangement < 0) { // nothing fits (a tiny window): the smallest, in one row, as it may
        keep_clear = {};
        keep_clear_left = {};
        pictures.fill(1);
        if (!place(arrangements[0], &out)) {
            double x = kMinGap;
            for (int i = 0; i < n; i++) {
                const ShellGeometry& g = table[i][1];
                out[i] = {1, x, top + g.above, g.w, g.h, 0};
                x += g.w + kMinGap;
            }
        }
        return out;
    }
    pictures = best_pictures;
    place(arrangements[best_arrangement], &out);
    return out;
}

StartAction start_action(bool is_n64, const RunningGames& r) {
    if (r.this_one) return StartAction::Focus;
    if (r.start_pending) return StartAction::Wait;
    if (is_n64 && r.handhelds > 0) return StartAction::ConfirmStadium;
    if (!is_n64 && r.stadium) return StartAction::ReplaceStadium;
    if (r.leaving) return StartAction::StartWhenEmpty;
    return is_n64 || can_start_another(r.handhelds) ? StartAction::Start : StartAction::Full;
}

StageRect volume_panel(StageRect shell, const std::vector<StageRect>& screens, int selected, double width, double height,
                       double ui_scale, const std::vector<StageRect>& shells, StageRect keep_clear) {
    if (selected < 0 || selected >= (int)screens.size()) return {};
    const auto& picture = screens[selected];
    const double w = 144 * ui_scale, h = 225 * ui_scale, margin = 8 * ui_scale;
    const double top = 124 * ui_scale, y_limit = height - h - margin;
    if (y_limit < top || width < w + 2 * margin) return {};
    const double y = std::clamp(shell.y, top, y_limit);
    const auto meet = [](const StageRect& r, const StageRect& o) {
        return o.w > 0 && r.x < o.x + o.w && o.x < r.x + r.w && r.y < o.y + o.h && o.y < r.y + r.h;
    };
    // Clear of every game picture, of the Pokédex dock and of every other handheld (its own shell may
    // hold it, under its picture).
    const auto fits = [&](const StageRect& r) {
        if (r.x < margin || r.x + r.w > width - margin || r.y < top || r.y + r.h > height - margin) return false;
        if (meet(r, keep_clear)) return false;
        for (size_t i = 0; i < shells.size(); i++)
            if ((int)i != selected && meet(r, shells[i])) return false;
        return std::none_of(screens.begin(), screens.end(), [&](const StageRect& o) { return meet(r, o); });
    };
    const double below = picture.y + picture.h + margin;
    const double inset = std::clamp(shell.x + (shell.w - w) / 2, margin, width - w - margin);
    for (const auto& r : {StageRect{shell.x + shell.w + margin, y, w, h}, StageRect{shell.x - margin - w, y, w, h},
                          StageRect{inset, below, w, std::min(h, height - below - margin)}}) {
        if (r.h >= 118 * ui_scale && fits(r)) return r;
    }
    // A crowded stage: the free place nearest the speaker badge (the shell's top-right corner), beside
    // or between the handhelds, as short as 118 px per 1080 when it must.
    std::vector<double> xs{shell.x + shell.w + margin, shell.x - margin - w, inset, margin, width - margin - w};
    std::vector<double> ys{y, below, top};
    for (const auto& list : {&screens, &shells})
        for (const auto& o : *list) {
            xs.push_back(o.x + o.w + margin);
            xs.push_back(o.x - margin - w);
            ys.push_back(o.y + o.h + margin);
            ys.push_back(o.y - margin - h);
        }
    const double bx = shell.x + shell.w, by = shell.y;
    StageRect best{};
    double nearest = 0;
    for (double cx : xs)
        for (double cy : ys) {
            if (cy < top) continue;
            const StageRect r{cx, cy, w, std::min(h, height - margin - cy)};
            if (r.h < 118 * ui_scale || !fits(r)) continue;
            const double d = std::hypot(r.x + r.w / 2 - bx, r.y - by);
            if (!best.w || d < nearest) best = r, nearest = d;
        }
    return best;
}

bool legend_band_fits(const std::vector<ScreenShape>& shapes, int focus, double window_w, double window_h, double top, double band_h,
                      StageRect keep_clear, StageRect keep_clear_left) {
    if (shapes.empty() || band_h <= 0) return false;
    const std::vector<StageSlot> free = stage_layout(shapes, focus, window_w, window_h, top, keep_clear, keep_clear_left);
    const std::vector<StageSlot> kept = stage_layout(shapes, focus, window_w, window_h - band_h, top, keep_clear, keep_clear_left);
    if (free.size() != kept.size()) return false;
    for (size_t i = 0; i < free.size(); i++) {
        if (kept[i].picture < free[i].picture) return false;
        if (kept[i].y + kept[i].h > window_h - band_h + 0.5) return false; // a stage too small lays out anyway
    }
    return true;
}

StageRect legend_spot(double w, double h, double anchor_x, const StageRect& band, const std::vector<StageRect>& avoid, double gap) {
    if (w <= 0 || h <= 0 || w > band.w || h > band.h) return {};
    const double y = band.y + (band.h - h) / 2;
    auto clear = [&](double x) {
        if (x < band.x - 0.01 || x + w > band.x + band.w + 0.01) return false;
        for (const StageRect& a : avoid) {
            if (a.w <= 0 || a.h <= 0) continue;
            if (x < a.x + a.w + gap && a.x - gap < x + w && y < a.y + a.h && a.y < y + h) return false;
        }
        return true;
    };
    std::vector<double> xs{std::clamp(std::round(anchor_x - w / 2), band.x, band.x + band.w - w)};
    for (const StageRect& a : avoid) {
        xs.push_back(std::round(a.x + a.w + gap));
        xs.push_back(std::round(a.x - gap - w));
    }
    xs.push_back(band.x);
    xs.push_back(band.x + band.w - w);
    double best = 0;
    bool found = false;
    for (double x : xs) {
        if (!clear(x)) continue;
        const double d = std::abs(x + w / 2 - anchor_x);
        if (!found || d < std::abs(best + w / 2 - anchor_x)) best = x, found = true;
    }
    if (!found) return {};
    return {best, std::round(y), w, h};
}

StageRect dialog_card_rect(double width, double wanted, double page_w, double page_h, double margin, double least) {
    const double h = std::max(least, std::min(wanted, page_h - 2 * margin));
    return {page_w / 2 - width / 2, std::max(0.0, page_h / 2 - h / 2), width, h};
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

StageRect gba_beside_tv(const TvLayout& l, double window_w, int window_h, double margin) {
    constexpr double kW = 240, kH = 160;
    auto fit = [&](double x, double y, double w, double h) -> StageRect {
        const int n = (int)std::floor(std::min(w / kW, h / kH));
        if (n < 1) return {};
        return {std::round(x + (w - kW * n) / 2), std::round(y + (h - kH * n) / 2), kW * n, kH * n};
    };
    // Beside the TV, on its right, as tall as the TV.
    const double right_x = l.tv.x + l.tv.w + margin;
    StageRect r = fit(right_x, l.tv.y, window_w - right_x - margin, l.tv.h);
    if (r.w > 0) return r;
    // Below the TV, beside the console.
    const double below_y = l.tv.y + l.tv.h + margin;
    const double right_of_console = l.console.x + l.console.w + margin;
    r = fit(right_of_console, below_y, window_w - right_of_console - margin, window_h - below_y - margin);
    if (r.w > 0) return r;
    // Over the TV's lower right corner.
    const double w = std::round(l.screen.w / 4), h = std::round(w * kH / kW);
    return {l.screen.x + l.screen.w - w - margin, l.screen.y + l.screen.h - h - margin, w, h};
}

GbaShellPlace gba_shell_place(const StageRect& s, const TvLayout& l, double page_w, double page_h, double min_button) {
    GbaShellPlace out;
    if (s.w <= 0 || s.h <= 0) return out;
    const double k = s.w / 240;
    // The area it may use.
    double bx = 0, by = 0, bw = page_w, bh = page_h;
    const bool on_tv = s.x >= l.screen.x && s.x + s.w <= l.screen.x + l.screen.w && s.y >= l.screen.y && s.y + s.h <= l.screen.y + l.screen.h;
    if (on_tv) {
        bx = l.screen.x, by = l.screen.y, bw = l.screen.w, bh = l.screen.h;
    } else if (s.x >= l.tv.x + l.tv.w) {
        bx = l.tv.x + l.tv.w;
        bw = page_w - bx;
    } else if (s.y >= l.tv.y + l.tv.h) {
        by = l.tv.y + l.tv.h;
        bh = page_h - by;
    }
    auto room = [](double want, double have) { return std::max(0.0, std::min(want, have)); };
    const double top = room(24 * k, s.y - by), bottom = room(24 * k, by + bh - (s.y + s.h));
    const double left = room(6 * k, s.x - bx), right = room(6 * k, bx + bw - (s.x + s.w));
    out.body = {s.x - left, s.y - top, s.w + left + right, s.h + top + bottom};
    // The label above the shell, as tall as about 24k, when that fits in the area.
    const double half = 12 * k;
    const double y = s.y - 36 * k;
    out.label = !on_tv && y - half >= by && y + half <= out.body.y + 2 * k;
    out.label_x = s.x + s.w / 2;
    out.label_y = y;
    // The restart button, at the right end of the label, its bottom a little above the shell.
    const double d = std::round(std::clamp(min_button, 20 * k, 26 * k));
    const double body_r = out.body.x + out.body.w;
    if (out.label) {
        const double cy = std::max(by + d / 2, std::min(y, out.body.y - k - d / 2));
        out.button = {std::round(body_r - d), std::round(cy - d / 2), d, d};
        const double reach = std::min(out.label_x - out.body.x, out.button.x - 6 * k - out.label_x); // each side of its centre
        out.label_room = std::max(0.0, 2 * reach);
        return out;
    }
    // No label: in the shell's taller band (inside the shell), else left of the shell at its top.
    const double band = std::max(top, bottom);
    if (band >= 12 * k) {
        const double bd = std::min(d, std::round(band - 2 * k));
        const double cy = top >= bottom ? s.y - top / 2 : s.y + s.h + bottom / 2;
        out.button = {std::round(body_r - right - 4 * k - bd), std::round(cy - bd / 2), bd, bd};
    } else {
        out.button = {std::round(std::max(bx, out.body.x - 4 * k - d)), out.body.y, d, d};
    }
    return out;
}

StageRect gba_in_solo(const StageRect& tv, double page_w, double page_h, double margin) {
    constexpr double kW = 240, kH = 160;
    const double side = page_w - (tv.x + tv.w);
    const int n = (int)std::floor(std::min((side - 2 * margin) / kW, (page_h / 2 - margin) / kH));
    if (n >= 1) return {page_w - margin - kW * n, page_h - margin - kH * n, kW * n, kH * n};
    // Narrower black (a 16:9 page): as large as it fits there, from half size up.
    if (side - 2 * margin >= kW / 2) {
        const double w = std::floor(side - 2 * margin), h = std::round(w * kH / kW);
        return {page_w - margin - w, page_h - margin - h, w, h};
    }
    const double w = std::round(tv.w / 4), h = std::round(w * kH / kW);
    return {tv.x + tv.w - w - margin, tv.y + tv.h - h - margin, w, h};
}

StageRect pad_beside_tv(const TvLayout& l, double w, double h, double margin, double bottom, double least, double most) {
    if (w <= 0 || h <= 0) return {};
    const double room_w = l.tv.x - 2 * margin;
    const double top = l.tv.y, room_h = std::min(l.tv.y + l.tv.h, bottom) - top;
    const double k = std::min({room_w / w, room_h / h, most});
    if (k < least || k <= 0) return {};
    const double pw = std::floor(w * k), ph = std::floor(h * k);
    const double y = std::clamp(std::round(l.screen.y + (l.screen.h - ph) / 2), top, top + room_h - ph);
    return {std::round(margin + (room_w - pw) / 2), y, pw, ph};
}

StageRect card_page(double w, double h, double top, double margin, double hint_band) {
    return {margin, top, std::max(0.0, w - 2 * margin), std::max(0.0, h - hint_band - top)};
}

StageRect card_beside(const StageRect& body, double w, double h, const StageRect& page, double gap,
                      const std::vector<StageRect>& avoid, const std::vector<StageRect>& rather_not, bool under_first) {
    if (w <= 0 || h <= 0 || w > page.w || h > page.h) return {};
    auto meets = [](const StageRect& a, const StageRect& b) {
        return b.w > 0 && b.h > 0 && a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
    };
    const double cx = std::clamp(std::round(body.x + (body.w - w) / 2), page.x, page.x + page.w - w);
    const double cy = std::clamp(std::round(body.y + (body.h - h) / 2), page.y, page.y + page.h - h);
    const StageRect right{body.x + body.w + gap, cy, w, h}, left{body.x - gap - w, cy, w, h};
    const StageRect under{cx, body.y + body.h + gap, w, h}, over{cx, body.y - gap - h, w, h};
    const std::array<StageRect, 4> order = under_first ? std::array<StageRect, 4>{under, over, right, left}
                                                       : std::array<StageRect, 4>{right, left, under, over};
    auto ok = [&](const StageRect& r, bool strict) {
        if (r.x < page.x || r.y < page.y || r.x + r.w > page.x + page.w || r.y + r.h > page.y + page.h) return false;
        if (std::any_of(avoid.begin(), avoid.end(), [&](const StageRect& o) { return meets(r, o); })) return false;
        return !strict || std::none_of(rather_not.begin(), rather_not.end(), [&](const StageRect& o) { return meets(r, o); });
    };
    for (const bool strict : {true, false})
        for (const StageRect& r : order)
            if (ok(r, strict)) return {std::round(r.x), std::round(r.y), r.w, r.h};
    return {};
}

StageRect free_spot(double w, double h, const StageRect& page, const StageRect& near_to, const std::vector<StageRect>& avoid) {
    constexpr double kStep = 8;
    const double mx = near_to.x + near_to.w / 2, my = near_to.y + near_to.h / 2;
    StageRect best{};
    double least = -1;
    for (double y = page.y; y + h <= page.y + page.h; y += kStep)
        for (double x = page.x; x + w <= page.x + page.w; x += kStep) {
            const double far = std::hypot(x + w / 2 - mx, y + h / 2 - my);
            if (least >= 0 && far >= least) continue;
            if (std::any_of(avoid.begin(), avoid.end(), [&](const StageRect& o) {
                    return o.w > 0 && o.h > 0 && x < o.x + o.w && o.x < x + w && y < o.y + o.h && o.y < y + h;
                }))
                continue;
            best = {x, y, w, h};
            least = far;
        }
    return best;
}

PortPads stadium_ports(int runtime_slot) {
    PortPads out{-1, -1, -1, -1};
    if (runtime_slot >= 0) out[0] = pad_key(ControllerKind::XInput, runtime_slot);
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

bool page_has_keys(const KeyScene& s) { return !s.dialog && !s.dex_open && !(s.bc_open && (s.bc_keys || s.bc_overlay)); }

bool game_has_keyboard(const KeyScene& s) {
    return s.focus_live && s.library && s.content && page_has_keys(s) && !s.volume_open && !s.menu_open && !s.cart_menu &&
           !s.cable_menu;
}

bool keyboard_to_focus(const KeyScene& s) {
    const bool pad_menu = s.menu_open && s.menu_by_pad && s.library && s.content && page_has_keys(s);
    return game_has_keyboard(s) || pad_menu;
}

bool pads_to_games(const KeyScene& s) { return s.library && page_has_keys(s); }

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

int fast_button(const Bindings& b, ControllerKind kind) {
    const int code = kind == ControllerKind::XInput ? xi::LThumb : 10;
    const auto& bound = b.pad(kind);
    return std::find(bound.begin(), bound.end(), code) == bound.end() ? code : -1;
}

FastOff fast_off(const FastSide& s) {
    if (!s.running) return FastOff::NotRunning;
    if (s.on_cable || s.link_core) return FastOff::OnCable;
    if (s.gamecube || s.pak_cart) return FastOff::NotHere;
    if (s.no_rule) return FastOff::NoRule;
    if (s.ratio <= 1) return FastOff::NotHere;
    return FastOff::None;
}

StageShell stage_shell(double x, double y, const ShellGeometry& g) {
    return {x, y, g.w, g.h, g.above, g.port_y};
}

namespace {
// The path's corners rounded (a short curve from a little before each corner to a little after it).
std::vector<StagePoint> rounded_path(const std::vector<StagePoint>& line) {
    std::vector<StagePoint> path;
    path.push_back(line.front());
    for (size_t i = 1; i + 1 < line.size(); i++) {
        const StagePoint p = line[i - 1], c = line[i], q = line[i + 1];
        const double lp = std::hypot(c.x - p.x, c.y - p.y), lq = std::hypot(q.x - c.x, q.y - c.y);
        const double rad = std::min({12.0, lp / 2, lq / 2});
        const StagePoint from{c.x + (p.x - c.x) * (lp > 0 ? rad / lp : 0), c.y + (p.y - c.y) * (lp > 0 ? rad / lp : 0)};
        const StagePoint to{c.x + (q.x - c.x) * (lq > 0 ? rad / lq : 0), c.y + (q.y - c.y) * (lq > 0 ? rad / lq : 0)};
        for (int k = 0; k <= 6; k++) {
            const double t = k / 6.0, s1 = 1 - t;
            path.push_back({s1 * s1 * from.x + 2 * s1 * t * c.x + t * t * to.x, s1 * s1 * from.y + 2 * s1 * t * c.y + t * t * to.y});
        }
    }
    path.push_back(line.back());
    return path;
}
} // namespace

CableRoute cable_route(const std::vector<StageShell>& shells, int a, int b, double window_w, double window_h, double top) {
    CableRoute r;
    if (a < 0 || b < 0 || a >= (int)shells.size() || b >= (int)shells.size() || a == b) return r;
    const StageShell &A = shells[a], &B = shells[b];
    auto port = [](const StageShell& s, bool right) { return StagePoint{right ? s.x + s.w : s.x, s.y + s.port_y}; };
    auto same_row = [](const StageShell& p, const StageShell& q) { return p.y < q.y + q.h && q.y < p.y + p.h; };
    if (same_row(A, B)) { // side by side: the ports facing each other, the cable hanging between
        r.a_right = A.x <= B.x;
        r.b_right = !r.a_right;
        r.a = port(A, r.a_right);
        r.b = port(B, r.b_right);
        // Handhelds between the two: round them, out into the gap beside each end, under them all
        // (over them when the window has no room below), never behind them.
        const StageShell &L = r.a_right ? A : B, &R = r.a_right ? B : A;
        double below = -1e9, over = 1e9, first = R.x, last = L.x + L.w;
        bool between = false;
        for (int j = 0; j < (int)shells.size(); j++) {
            const StageShell& s = shells[j];
            if (j == a || j == b || !same_row(s, L) || s.x + s.w <= L.x + L.w || s.x >= R.x) continue;
            between = true;
            below = std::max(below, s.y + s.h);
            over = std::min(over, s.y - s.above);
            first = std::min(first, s.x);
            last = std::max(last, s.x + s.w);
        }
        if (!between) return r;
        const double lane_l = (L.x + L.w + std::max(L.x + L.w, first)) / 2, lane_r = (std::min(R.x, last) + R.x) / 2;
        const double margin = 12;
        double y = below + margin;
        if (window_h > 0 && y > window_h - 2) {
            y = over - margin;
            if (y < top + 2) return r; // no room either way: it hangs as before
        }
        r.hangs = false;
        const double la = r.a_right ? lane_l : lane_r, lb = r.a_right ? lane_r : lane_l;
        r.path = rounded_path({r.a, {la, r.a.y}, {la, y}, {lb, y}, {lb, r.b.y}, r.b});
        return r;
    }
    // In two rows: out of their outer sides (no handheld further out in their row) and down a lane
    // beside every handheld; when they have no outer side in common, across the gap between the rows.
    r.hangs = false;
    auto outer = [&](int i, bool right) {
        for (int j = 0; j < (int)shells.size(); j++)
            if (j != i && same_row(shells[i], shells[j]) && (right ? shells[j].x > shells[i].x : shells[j].x < shells[i].x))
                return false;
        return true;
    };
    double left = 1e9, right = -1e9;
    for (const auto& s : shells) left = std::min(left, s.x), right = std::max(right, s.x + s.w);
    const double lane_left = left - std::clamp(left / 2, 0.0, 10.0);
    const double lane_right = right + std::clamp((window_w - right) / 2, 0.0, 10.0);
    const bool both_left = outer(a, false) && outer(b, false), both_right = outer(a, true) && outer(b, true);
    std::vector<StagePoint> line;
    if (both_left || both_right) {
        bool use_right = both_right;
        if (both_left && both_right) // the shorter way
            use_right = (lane_right - A.x - A.w) + (lane_right - B.x - B.w) < (A.x - lane_left) + (B.x - lane_left);
        const double lane = use_right ? lane_right : lane_left;
        r.a_right = r.b_right = use_right;
        r.a = port(A, use_right);
        r.b = port(B, use_right);
        line = {r.a, {lane, r.a.y}, {lane, r.b.y}, r.b};
    } else {
        r.a_right = !outer(a, false);
        r.b_right = !r.a_right;
        r.a = port(A, r.a_right);
        r.b = port(B, r.b_right);
        // The gap between the rows: under the upper row's shells, over the lower row's (and the room over them).
        const StageShell& upper = A.y < B.y ? A : B;
        double upper_bottom = -1e9, lower_top = 1e9;
        for (const auto& s : shells) {
            if (same_row(s, upper)) upper_bottom = std::max(upper_bottom, s.y + s.h);
            else lower_top = std::min(lower_top, s.y - s.above);
        }
        const double gap = (upper_bottom + lower_top) / 2;
        const double la = r.a_right ? lane_right : lane_left, lb = r.b_right ? lane_right : lane_left;
        line = {r.a, {la, r.a.y}, {la, gap}, {lb, gap}, {lb, r.b.y}, r.b};
    }
    r.path = rounded_path(line);
    return r;
}

std::vector<StagePoint> cable_points(const CableRoute& r, double sag, double run, int parts) {
    std::vector<StagePoint> out;
    run = std::clamp(run, 0.0, 1.0);
    if (r.hangs) {
        const StagePoint end{r.a.x + (r.b.x - r.a.x) * run, r.a.y + (r.b.y - r.a.y) * run};
        for (int i = 0; i <= parts; i++) out.push_back(cable_point(r.a, end, sag, (double)i / parts));
        return out;
    }
    // Along the path, as far as `run` of its length (it is plugged in from `a`), in short steps.
    double length = 0;
    for (size_t i = 1; i < r.path.size(); i++) length += std::hypot(r.path[i].x - r.path[i - 1].x, r.path[i].y - r.path[i - 1].y);
    const double want = length * run, step = std::max(1.0, length / std::max(1, parts));
    double done = 0;
    out.push_back(r.path.front());
    for (size_t i = 1; i < r.path.size() && done < want; i++) {
        const StagePoint p = r.path[i - 1], q = r.path[i];
        const double len = std::hypot(q.x - p.x, q.y - p.y);
        if (len <= 0) continue;
        const double take = std::min(len, want - done);
        const int pieces = std::max(1, (int)std::ceil(take / step));
        for (int k = 1; k <= pieces; k++) {
            const double t = take / len * k / pieces;
            out.push_back({p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t});
        }
        done += take;
    }
    if (out.size() < 2) out.push_back(r.path.front());
    return out;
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

AloneWords alone_words(const std::string& starting_platform, const std::vector<std::string>& running_platforms) {
    AloneWords w;
    bool game_boys = true;
    for (const auto& p : running_platforms) game_boys = game_boys && (p == "gb" || p == "gba");
    if (starting_platform != "n64" || !game_boys) return w;
    w.game_boy_note = true;
    w.lead = running_platforms.size() == 1   ? AloneLead::OneGameBoy
             : running_platforms.size() == 2 ? AloneLead::TwoGameBoys
             : running_platforms.empty()     ? AloneLead::Names
                                             : AloneLead::AllGameBoys;
    return w;
}

std::string join_names(const std::vector<std::string>& names, const std::string& comma, const std::string& last) {
    std::string out;
    for (size_t i = 0; i < names.size(); i++) {
        if (i > 0) out += i + 1 == names.size() ? last : comma;
        out += names[i];
    }
    return out;
}

} // namespace pv::app
