#include "ShelfLayout.hpp"

#include <algorithm>
#include <cmath>

namespace pv::app::shelf {

int rows_for_height(double available_px) {
    if (!(available_px > 0)) return kMinRows;
    return std::clamp((int)std::floor(available_px / kRowMinPx), kMinRows, kMaxRows);
}

double pitch_for(double available, int rows) { return available > 0 ? available / std::max(1, rows) : kPitch; }

int rows_in_view(double available, double u) {
    const int by_floor = available > 0 ? (int)std::floor(available / kPitchFloor) : 1;
    return std::clamp(std::min(rows_for_height(available * u), by_floor), kMinRows, kMaxRows);
}

double item_scale(double pitch, double board) {
    // The tallest game (a Game Boy cartridge) with the selected one's lift (20) above it.
    return std::clamp((pitch - board - 20) / item_size("gb").h, 0.6, 1.0);
}

Size item_size(const std::string& form) {
    if (form == "gba") return {170, 101}; // landscape, 1.68 : 1
    if (form == "n64") return {180, 120}; // 1.5 : 1
    if (form == "disc") return {150, 150}; // the case (0.72 : 1), with the disc half out of it
    if (form == "ds") return {112, 118}; // 0.95 : 1
    if (form == "mini") return {96, 90};
    return {132, 152}; // "gb" and anything new
}

// A spine is the cartridge stood on its end: as tall as the cartridge is long (a Game Boy
// Advance cartridge stands on its short side, so its spine is as tall as a Game Boy's).
Size spine_size(const std::string& form) {
    const Size face = item_size(form);
    if (form == "gba") return {36, 150};
    if (form == "n64") return {44, face.h};
    if (form == "disc") return {38, face.h};
    if (form == "ds" || form == "mini") return {32, face.h};
    return {40, face.h};
}

Size scaled(Size s, double k) { return Size{s.w * k, s.h * k}; }

namespace {

// The width of `its` with the games of [w0, w0 + faces) face-out and the others as spines.
double row_width(const std::vector<const Item*>& its, size_t w0, size_t faces) {
    double x = 0;
    for (size_t k = 0; k < its.size(); k++) {
        const bool face = k >= w0 && k < w0 + faces;
        if (k > 0) {
            const bool was_face = k - 1 >= w0 && k - 1 < w0 + faces;
            x += !face && !was_face ? kSpineGap : kGap;
        }
        x += face ? its[k]->face.w : its[k]->spine.w;
    }
    return x;
}

// Places a board's items from x 0: all face-out when they fit; else as many face-out as fit, a
// run round `open` (or from the left end), the rest as spines.
void place(Board& b, const std::vector<const Item*>& its, double width, int open) {
    const size_t n = its.size();
    size_t oi = n;
    for (size_t k = 0; k < n; k++)
        if (its[k]->game == open) oi = k;
    size_t faces = n, w0 = 0;
    auto window = [&](size_t f) { // the run of `f` faces, round the open game
        if (oi == n || f == 0) return (size_t)0;
        const size_t half = (f - 1) / 2;
        return std::min(oi > half ? oi - half : 0, n - f);
    };
    for (;; faces--) {
        w0 = window(faces);
        if (row_width(its, w0, faces) <= width + 1e-9 || faces == 0 || (faces == 1 && oi != n)) break;
    }
    b.spines = faces < n;
    b.items.clear();
    double x = 0;
    for (size_t k = 0; k < n; k++) {
        const Item& it = *its[k];
        const bool face = k >= w0 && k < w0 + faces;
        if (k > 0) {
            const bool was_face = b.items.back().face;
            x += !face && !was_face ? kSpineGap : kGap;
        }
        b.items.push_back(Placed{it.game, x, face ? it.face : it.spine, face});
        x += b.items.back().size.w;
    }
}

double used(const Board& b) { return b.items.empty() ? 0 : b.items.back().x + b.items.back().size.w; }

} // namespace

Layout lay_out(const std::vector<Item>& items, bool by_console, double width, int open) {
    // Room kept on every board for one game face-out between spines.
    double reserve = 0;
    for (const Item& it : items) reserve = std::max(reserve, it.face.w - it.spine.w + 2 * (kGap - kSpineGap));
    std::vector<std::vector<const Item*>> groups;
    std::vector<std::string> consoles;
    std::vector<bool> firsts;
    std::string console;
    double x = 0;
    for (const Item& it : items) {
        const bool new_console = groups.empty() || (by_console && it.console != console);
        const bool full = !groups.empty() && !groups.back().empty() && x + kSpineGap + it.spine.w > width - reserve;
        if (new_console || full) {
            groups.emplace_back();
            consoles.push_back(it.console);
            firsts.push_back(new_console);
            x = -kSpineGap;
        }
        console = it.console;
        groups.back().push_back(&it);
        x += kSpineGap + it.spine.w;
    }
    Layout l;
    for (size_t g = 0; g < groups.size(); g++) {
        Board b;
        b.console = consoles[g];
        b.first = firsts[g];
        place(b, groups[g], width, open);
        const double label = groups[g].front()->label_w;
        const double room = std::max(used(b), label);
        // A short console joins the board before it while both stand face-out and it fits across.
        if (by_console && !l.boards.empty() && !b.spines && !l.boards.back().spines) {
            Board& prev = l.boards.back();
            const Part& last = prev.parts.back();
            const double prev_end = std::max(used(prev), last.x + groups[g - 1].front()->label_w);
            const double at = prev_end + kConsoleGap;
            if (at + room <= width + 1e-9) {
                for (Placed p : b.items) {
                    p.x += at;
                    prev.items.push_back(p);
                }
                prev.parts.push_back(Part{b.console, b.first, at, (int)b.items.size()});
                continue;
            }
        }
        b.parts.push_back(Part{b.console, b.first, 0, (int)b.items.size()});
        l.boards.push_back(std::move(b));
    }
    return l;
}

int board_of(const Layout& l, int game) {
    for (size_t b = 0; b < l.boards.size(); b++)
        for (const Placed& p : l.boards[b].items)
            if (p.game == game) return (int)b;
    return -1;
}

int game_beside_vertically(const Layout& l, int game, int dir) {
    const int b = board_of(l, game);
    const int to = b + (dir < 0 ? -1 : 1);
    if (b < 0 || to < 0 || to >= (int)l.boards.size()) return -1;
    double mid = 0;
    for (const Placed& p : l.boards[b].items)
        if (p.game == game) mid = p.x + p.size.w / 2;
    int best = -1;
    double best_d = 0;
    for (const Placed& p : l.boards[to].items) {
        const double d = std::abs(p.x + p.size.w / 2 - mid);
        if (best < 0 || d < best_d - 1e-9) best = p.game, best_d = d;
    }
    return best;
}

int game_boards_away(const Layout& l, int game, int dir, int boards) {
    int at = game;
    for (int k = 0; k < boards; k++) {
        const int next = game_beside_vertically(l, at, dir);
        if (next < 0) break;
        at = next;
    }
    return at;
}

int board_first(const Layout& l, int game) {
    const int b = board_of(l, game);
    return b < 0 ? -1 : l.boards[(size_t)b].items.front().game;
}

int board_last(const Layout& l, int game) {
    const int b = board_of(l, game);
    return b < 0 ? -1 : l.boards[(size_t)b].items.back().game;
}

int first_game(const Layout& l) {
    for (const Board& b : l.boards)
        if (!b.items.empty()) return b.items.front().game;
    return -1;
}

int last_game(const Layout& l) {
    for (auto b = l.boards.rbegin(); b != l.boards.rend(); ++b)
        if (!b->items.empty()) return b->items.back().game;
    return -1;
}

double max_scroll(int boards, int rows, double pitch) { return std::max(0, boards - std::max(1, rows)) * pitch; }

double follow_board(double at, int board, int boards, int rows, double pitch) {
    rows = std::max(1, rows);
    if (board < 0) return std::clamp(at, 0.0, max_scroll(boards, rows, pitch));
    const double top = board * pitch, bottom = top + pitch;
    double to = at;
    if (top < to) to = top;
    if (bottom > to + rows * pitch) to = bottom - rows * pitch;
    return std::clamp(to, 0.0, max_scroll(boards, rows, pitch));
}

} // namespace pv::app::shelf
