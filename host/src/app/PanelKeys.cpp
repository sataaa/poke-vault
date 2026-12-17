#include "PanelKeys.hpp"

#include <algorithm>

namespace pv::app::panelkeys {

Change place(State& s, const Place& p) {
    if (!p.open) {
        if (!p.shown) s = State{};
        else s.keys = false; // closing: as it was, the keys back to the page
        return Change::None;
    }
    if (!p.slots_known) return Change::None;
    const double need = s.beside ? p.min_w - p.hysteresis : p.min_w + p.hysteresis;
    const bool fits = p.room > 0 && p.room >= need;
    const double w = fits ? std::min(p.full_w, p.room) : 0;
    if (fits == s.beside) {
        s.w = w;
        return Change::None;
    }
    s.beside = fits;
    s.w = w;
    if (fits) {
        if (!p.pressed_recently) s.keys = false;
        return Change::ToBeside;
    }
    s.keys = true;
    return Change::ToOver;
}

bool press(State& s, bool in_panel) {
    if (!s.beside) return false;
    const bool took = in_panel && !s.keys;
    s.keys = in_panel;
    return took;
}

bool esc(State& s) {
    if (!s.beside || !s.keys) return false;
    s.keys = false;
    return true;
}

bool game_front(State& s) {
    if (!s.beside || !s.keys) return false;
    s.keys = false;
    return true;
}

} // namespace pv::app::panelkeys
