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
                back.announced = false;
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
    while ((int)waiting.size() > kMaxWaiting) {
        Toast last = std::move(waiting.back());
        waiting.pop_back();
        Toast& into = waiting.back();
        into.count += last.count;
        if (many) into.message = many(into.count);
        into.detail = last.detail;
        into.badge.clear(); // several unlocks in one: no one badge
        into.of = into.total = 0;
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
    shown.erase(std::remove_if(shown.begin(), shown.end(), [](const Toast& s) { return s.kind == Kind::Unlock; }), shown.end());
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
