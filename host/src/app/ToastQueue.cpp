#include "ToastQueue.hpp"

#include <algorithm>

namespace pv::app::toast {

double alpha(const Toast& t) {
    double a = 1.0;
    if (t.t < kFadeIn) a = t.t / kFadeIn;
    if (t.t > t.len - kFadeOut) a = std::min(a, (t.len - t.t) / kFadeOut);
    return std::clamp(a, 0.0, 1.0);
}

uint64_t Queue::show(Toast t) {
    t.id = next_id++;
    t.t = 0;
    t.logged = false;
    // The same note again (a repeated press): it starts over where it is.
    for (Toast& s : shown)
        if (s.kind == t.kind && s.message == t.message && s.detail == t.detail && t.kind != Kind::Undo) {
            s.t = std::min(s.t, kFadeIn);
            s.len = t.len;
            return s.id;
        }
    // A new Undo replaces the Undo; a new cable state replaces the last one (Waiting, then Connected).
    if (t.kind == Kind::Undo || t.kind == Kind::Link)
        for (Toast& s : shown)
            if (s.kind == t.kind) return (s = t).id;
    if ((int)shown.size() < kMaxShown) {
        shown.push_back(t);
        return t.id;
    }
    for (size_t i = 0; i < shown.size(); i++)
        if (shown[i].kind != Kind::Undo) {
            // An unlock pushed out shows again later, first of those waiting.
            if (shown[i].kind == Kind::Unlock) {
                Toast back = shown[i];
                back.t = 0;
                back.cued = -1;
                waiting.push_front(back);
                cap_waiting();
            }
            shown.erase(shown.begin() + (long)i);
            shown.push_back(t);
            return t.id;
        }
    shown.back() = t; // not reached: at most one Undo shows
    return t.id;
}

void Queue::queue_unlock(Toast t, const std::function<std::string(int)>& many_unlocks) {
    t.kind = Kind::Unlock;
    t.count = std::max(1, t.count);
    many = many_unlocks;
    waiting.push_back(t);
    cap_waiting();
}

void Queue::cap_waiting() {
    // A celebration or a summary is never folded: the last two plain unlocks waiting become one.
    auto foldable = [](const Toast& t) { return !t.celebration && !t.summary; };
    while ((int)waiting.size() > kMaxWaiting) {
        int last = -1, before = -1;
        for (int i = (int)waiting.size() - 1; i >= 0 && before < 0; i--)
            if (foldable(waiting[(size_t)i])) (last < 0 ? last : before) = i;
        if (before < 0) return; // nothing left to fold: they all show in turn
        Toast gone = std::move(waiting[(size_t)last]);
        waiting.erase(waiting.begin() + last);
        Toast& into = waiting[(size_t)before];
        into.count += gone.count;
        if (many) into.message = many(into.count);
        into.detail = gone.detail;
        into.description.clear(); // "4 achievements unlocked" names no one achievement
        into.badge.clear(); // several unlocks in one: no one badge
        if (into.subset_name != gone.subset_name) into.subset_kind.clear(), into.subset_name.clear(); // of one subset: its tag stays
        into.of = into.total = 0;
        into.moment = 0;
        into.hardcore = false;
    }
}

std::vector<uint64_t> Queue::step(double dt, int places) {
    std::vector<bool> placed(shown.size());
    for (int i = 0; i < (int)shown.size(); i++) placed[(size_t)i] = i < places;
    return step(dt, placed);
}

std::vector<bool> placed_toasts(const std::vector<Toast>& shown, bool all_fit, bool unlocks_fit) {
    std::vector<bool> v(shown.size(), all_fit);
    if (!all_fit && unlocks_fit)
        for (size_t i = 0; i < shown.size(); i++) v[i] = shown[i].kind == Kind::Unlock && !shown[i].summary;
    return v;
}

std::vector<uint64_t> Queue::step(double dt, const std::vector<bool>& placed) {
    std::vector<uint64_t> ended;
    for (size_t i = 0; i < shown.size(); i++)
        if ((i < placed.size() && placed[i]) || shown[i].kind == Kind::Undo) shown[i].t += dt;
    for (auto it = shown.begin(); it != shown.end();) {
        if (it->t >= it->len) {
            ended.push_back(it->id);
            it = shown.erase(it);
        } else {
            ++it;
        }
    }
    while (!waiting.empty() && (int)shown.size() < kMaxShown) {
        Toast t = std::move(waiting.front());
        waiting.pop_front();
        t.id = next_id++;
        t.t = 0;
        shown.push_back(std::move(t));
    }
    return ended;
}

const Toast* Queue::undo() const {
    for (const Toast& s : shown)
        if (s.kind == Kind::Undo) return &s;
    return nullptr;
}

void Queue::drop(uint64_t id) {
    shown.erase(std::remove_if(shown.begin(), shown.end(), [&](const Toast& s) { return s.id == id; }), shown.end());
}

void Queue::clear_unlocks() {
    waiting.clear();
    held.clear();
    held_folded = 0;
    held_games.clear();
    shown.erase(std::remove_if(shown.begin(), shown.end(), [](const Toast& s) { return s.kind == Kind::Unlock; }), shown.end());
}

int Queue::hold_unlocks() {
    int n = 0;
    for (auto it = shown.begin(); it != shown.end();) {
        if (it->kind == Kind::Unlock && !it->summary) {
            if (!it->kept) { // one shown thin already has its copy held
                n += it->count;
                held.push_back(std::move(*it));
            }
            it = shown.erase(it);
        } else {
            ++it;
        }
    }
    std::deque<Toast> kept; // a summary not shown yet goes on waiting for the stage
    for (Toast& t : waiting) {
        if (t.summary) {
            kept.push_back(std::move(t));
            continue;
        }
        n += t.count;
        held.push_back(std::move(t));
    }
    waiting = std::move(kept);
    cap_held();
    return n;
}

bool Queue::keep_for_stage(Toast& t) {
    if (t.kind != Kind::Unlock || t.summary || t.kept) return false;
    t.kept = true;
    Toast copy = t;
    copy.kept = false;
    held.push_back(std::move(copy));
    cap_held();
    return true;
}

void Queue::cap_held() {
    if ((int)held.size() > kMaxHeld) {
        std::deque<Toast> left;
        for (Toast& t : held) {
            if (t.celebration) {
                left.push_back(std::move(t));
                continue;
            }
            held_folded += t.count;
            if (!t.game.empty() && std::find(held_games.begin(), held_games.end(), t.game) == held_games.end()) held_games.push_back(t.game);
        }
        held = std::move(left);
    }
}

bool hold_wanted(const std::vector<Toast>& shown, bool unlocks_fit) {
    if (unlocks_fit) return false;
    return std::any_of(shown.begin(), shown.end(), [](const Toast& t) { return t.kind == Kind::Unlock && !t.summary; });
}

int Queue::held_count() const {
    int n = held_folded;
    for (const Toast& t : held) n += t.count;
    return n;
}

void Queue::release_held(const std::function<Toast(int)>& summary) {
    if (!holding()) return;
    std::vector<Toast> back;
    if (held.size() == 1 && held_folded == 0) {
        back.push_back(std::move(held.front()));
    } else {
        Toast s = summary(held_count());
        s.kind = Kind::Unlock;
        s.summary = true;
        s.count = held_count();
        back.push_back(std::move(s));
        for (Toast& t : held)
            if (t.celebration) back.push_back(std::move(t));
    }
    held.clear();
    held_folded = 0;
    held_games.clear();
    // One still shown thin gives way to its whole copy.
    shown.erase(std::remove_if(shown.begin(), shown.end(), [](const Toast& t) { return t.kept; }), shown.end());
    for (auto it = back.rbegin(); it != back.rend(); ++it) {
        it->t = 0;
        it->cued = -1;
        it->logged = false;
        waiting.push_front(std::move(*it));
    }
    cap_waiting();
}

std::vector<Box> stack(const std::vector<std::pair<double, double>>& sizes, double cx, double first_y, int dir, double gap,
                       const std::vector<Box>& avoid, const Box& bounds) {
    std::vector<Box> out;
    double y = first_y;
    for (const auto& [w, h] : sizes) {
        const Box b{cx - w / 2, dir > 0 ? y : y - h, w, h};
        const bool inside = b.x >= bounds.x - 1e-6 && b.y >= bounds.y - 1e-6 && b.x + b.w <= bounds.x + bounds.w + 1e-6 &&
                            b.y + b.h <= bounds.y + bounds.h + 1e-6;
        if (!inside || std::any_of(avoid.begin(), avoid.end(), [&](const Box& a) { return a.intersects(b); })) break;
        out.push_back(b);
        y += dir > 0 ? h + gap : -(h + gap);
    }
    return out;
}

std::vector<Level> margin_levels() {
    return {{1.0}, {0.85}, {0.7}, {kMinMarginScale}, {kMinMarginScale, false, true}, {kMinMarginScale, true, true},
            {kMinMarginScale, false, false, false, false, true}};
}

std::vector<Level> stage_levels() {
    return {{1.0}, {1.0, false, false, true}, {1.0, false, true, true}, {1.0, false, true, true, true}};
}

MarginFit margin_fit(const Sizer& size, const Box& page, const Box& picture, double inset, double narrow_inset, double narrow_least,
                     double narrow_most) {
    const double right = picture.x + picture.w, bottom = picture.y + picture.h;
    const Box sides[] = {{page.x, page.y, picture.x - page.x, page.h},
                         {right, page.y, page.x + page.w - right, page.h},
                         {page.x, page.y, page.w, picture.y - page.y},
                         {page.x, bottom, page.w, page.y + page.h - bottom}};
    for (const Level& lv : margin_levels()) {
        MarginFit best;
        for (const Box& b : sides) {
            const double in = lv.narrow || lv.thin ? narrow_inset : inset;
            const Box inner{b.x + in, b.y + in, b.w - 2 * in, b.h - 2 * in};
            if (inner.w <= 0 || inner.h <= 0 || (best.ok && inner.w <= best.inner.w)) continue;
            const double room = lv.narrow || lv.thin ? std::min(inner.w, narrow_most) : inner.w;
            if (lv.narrow && room < narrow_least) continue;
            const auto sizes = size(lv, room);
            const bool fits = !sizes.empty() && std::all_of(sizes.begin(), sizes.end(), [&](const auto& s) {
                return s.first > 0 && s.first <= inner.w + 1e-6 && s.second <= inner.h + 1e-6;
            });
            if (fits) best = {true, lv, inner, room};
        }
        if (best.ok) return best;
    }
    return {};
}

} // namespace pv::app::toast
