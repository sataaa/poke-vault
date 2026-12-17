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
        into.badge.clear(); // several unlocks in one: no one badge
        into.of = into.total = 0;
        into.moment = 0;
        into.hardcore = false;
    }
}

std::vector<uint64_t> Queue::step(double dt, int places) {
    std::vector<uint64_t> ended;
    for (int i = 0; i < (int)shown.size(); i++)
        if (i < places || shown[i].kind == Kind::Undo) shown[i].t += dt;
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
            n += it->count;
            held.push_back(std::move(*it));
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
    return n;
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

Margin fullscreen_margin(const std::vector<std::pair<double, double>>& sizes, const Box& page, const Box& picture, double margin) {
    if (sizes.empty()) return {};
    double w0 = 0, h0 = 0;
    for (const auto& [w, h] : sizes) w0 = std::max(w0, w), h0 = std::max(h0, h);
    if (w0 <= 0 || h0 <= 0) return {};
    const double right = picture.x + picture.w, bottom = picture.y + picture.h;
    const Box sides[] = {{page.x, page.y, page.w, picture.y - page.y},
                         {page.x, bottom, page.w, page.y + page.h - bottom},
                         {page.x, page.y, picture.x - page.x, page.h},
                         {right, page.y, page.x + page.w - right, page.h}};
    Margin best;
    for (const Box& b : sides) {
        const double k = std::min({1.0, (b.w - 2 * margin) / w0, (b.h - 2 * margin) / h0});
        if (k > best.scale) best = {k, {b.x + margin, b.y + margin, b.w - 2 * margin, b.h - 2 * margin}};
    }
    if (best.scale < kMinMarginScale) return {};
    return best;
}

} // namespace pv::app::toast
