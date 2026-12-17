#include "ShelfMarks.hpp"

#include <algorithm>
#include <cmath>

namespace pv::app::marks {

using cheevos::Achievement;
using cheevos::AchType;

namespace {

bool has_set(const GameProgress* p) { return p && p->ra_id != 0 && !p->achievements.empty(); }

} // namespace

bool beaten_in_hardcore(const GameProgress& g) {
    bool prog = true, any_prog = false, any_win = false, win = false;
    for (const Achievement& a : g.achievements) {
        if (a.type == AchType::Progression) any_prog = true, prog = prog && a.hardcore;
        if (a.type == AchType::Win) any_win = true, win = win || a.hardcore;
    }
    return (any_prog || any_win) && prog && (win || !any_win);
}

Mark mark_of(const GameProgress* p, bool show, bool signed_in) {
    Mark m;
    if (!show || !signed_in) return m;
    if (!has_set(p)) return m;
    const double n = (double)p->achievements.size();
    const int got = p->unlocked(), hc = p->unlocked_hardcore();
    m.hard = hc / n;
    m.soft = (got - hc) / n;
    const Ribbon now = ribbon_of(*p), reached = std::max(now, p->best);
    if (reached >= Ribbon::Completed && now < Ribbon::Completed) {
        m.level = reached;
        m.gap = true;
    } else {
        m.level = now;
    }
    m.gold = m.level == Ribbon::Mastered || (m.level == Ribbon::Beaten && beaten_in_hardcore(*p));
    m.strip = !m.plaque();
    return m;
}

Line line_of(const GameProgress* p, bool show, bool signed_in) {
    Line l;
    if (!show || !signed_in || !has_set(p)) return l;
    l.got = p->unlocked();
    l.hard = p->unlocked_hardcore();
    l.total = (int)p->achievements.size();
    l.points = p->points_unlocked();
    const Ribbon now = ribbon_of(*p);
    if (now >= Ribbon::Completed) {
        l.kind = Line::Kind::Done;
        l.level = now;
        l.gold = now == Ribbon::Mastered;
        // The day it was reached: its last dated unlock (undated ones came before the first look).
        std::string last;
        for (const Achievement& a : p->achievements) {
            const std::string& at = l.gold && !a.hc_at.empty() ? a.hc_at : a.unlocked_at;
            if (at.size() >= 10 && at > last) last = at;
        }
        l.day = last.substr(0, std::min<size_t>(10, last.size()));
        return l;
    }
    l.kind = Line::Kind::Progress;
    l.beaten = now == Ribbon::Beaten;
    l.reopened = p->best >= Ribbon::Completed;
    if (!l.beaten)
        for (const Achievement& a : p->achievements)
            if (a.type == AchType::Progression && !a.unlocked) {
                l.next = a.title;
                break;
            }
    return l;
}

double land_drop(double t, bool animations) {
    if (!animations || t >= kLandTime) return 0;
    if (t <= 0) return 1;
    const double k = t / kLandTime;
    return 1 - k * k; // falls faster as it goes, as a dropped pin does
}

double sweep_at(double t, bool animations) {
    if (!animations || t < 0 || t > kSweepTime) return -1;
    const double k = t / kSweepTime;
    return k * k * (3 - 2 * k);
}

void note_reached(std::map<std::string, Ribbon>& waiting, const std::string& game, Ribbon level) {
    if (game.empty() || level == Ribbon::None) return;
    Ribbon& r = waiting[game];
    r = std::max(r, level);
}

void note_raised(std::map<std::string, Ribbon>& waiting, const std::vector<GameProgress>& before,
                 const std::vector<GameProgress>& after) {
    for (const GameProgress& a : after) {
        const auto b = std::find_if(before.begin(), before.end(), [&](const GameProgress& g) { return g.game == a.game; });
        if (b == before.end() || !b->unlocks_known || b->md5 != a.md5) continue;
        const Ribbon was = std::max(b->best, ribbon_of(*b));
        if (a.best > was) note_reached(waiting, a.game, a.best);
    }
}

} // namespace pv::app::marks
