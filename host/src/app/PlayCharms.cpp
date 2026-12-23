#include "PlayCharms.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace pv::app::charms {

namespace {

// rcheevos' own values.
constexpr uint8_t kItemActive = 1, kItemCore = 1;
constexpr uint8_t kTriggerWaiting = 1, kTriggerPrimed = 6;
constexpr uint32_t kUnknownCount = 0xFFFFFFFFu;
constexpr uint32_t kMostItems = 4000;
constexpr int kMostSubsets = 32;

constexpr Build kBuilds[] = {
    // RetroArch 1.22.2, the official Windows build (protocol/runtime.json).
    {"81c11b6f24932bf7918f05eee8928035bff3887335fd2a081507c75e9d94d06a", 0x9567c0, 80, 32, 48, 64, 176, 52, 72, 73, 75, 104, 16, 20, 24, 26},
    // Dolphin 2609b, the official Windows build.
    {"7d686bbe88539a0373ec2f0c29d6a810263ecd23a06ace89df9ed02101f3a2a2", 0x1470498, 80, 32, 48, 64, 176, 52, 72, 73, 75, 104, 16, 20, 24, 26},
};

template <class T>
T at(const uint8_t* p, uint32_t offset) {
    T v;
    std::memcpy(&v, p + offset, sizeof v);
    return v;
}

} // namespace

const Build* known_build(const std::string& sha256) {
    for (const Build& b : kBuilds)
        if (sha256 == b.sha256) return &b;
    return nullptr;
}

Program identify(const std::filesystem::path& program, const std::function<std::string(const std::filesystem::path&)>& sha256,
                 const std::function<uint64_t()>& base) {
    Program p;
    p.build = known_build(sha256(program));
    if (p.build) p.base = base();
    return p;
}

bool read_live(const ReadAt& read, uint64_t base, const Build& b, uint32_t game_id, std::vector<Live>* out) {
    out->clear();
    uint64_t client = 0, game = 0, subset = 0;
    uint32_t id = 0;
    if (!game_id || !read(base + b.client_at, &client, 8) || !client || !read(client, &game, 8) || !game) return false;
    if (!read(game, &id, 4) || id != game_id || !read(game + b.game_subsets, &subset, 8)) return false;
    std::vector<Live> found;
    std::vector<uint8_t> items;
    for (int n = 0; subset; n++) {
        uint32_t count = 0;
        uint64_t list = 0, next = 0;
        if (n >= kMostSubsets || !read(subset + b.subset_count, &count, 4) || !read(subset + b.subset_list, &list, 8) ||
            !read(subset + b.subset_next, &next, 8) || count > kMostItems)
            return false;
        if (count) {
            items.resize((size_t)count * b.item_size);
            if (!list || !read(list, items.data(), items.size())) return false;
        }
        for (uint32_t i = 0; i < count; i++) {
            const uint8_t* item = items.data() + (size_t)i * b.item_size;
            if (item[b.item_category] != kItemCore) continue;
            Live l;
            l.id = at<uint32_t>(item, b.item_id);
            l.active = item[b.item_state] == kItemActive;
            l.unlocked = item[b.item_unlocked] & 3;
            const uint64_t trigger = at<uint64_t>(item, b.item_trigger);
            uint8_t t[64];
            const size_t size = std::max({b.trigger_value + 4, b.trigger_target + 4, b.trigger_state + 1, b.trigger_percent + 1});
            if (l.active && trigger && size <= sizeof t) {
                if (!read(trigger, t, size)) return false;
                l.primed = t[b.trigger_state] == kTriggerPrimed;
                l.percent = t[b.trigger_percent] != 0;
                l.value = at<uint32_t>(t, b.trigger_value);
                // Its count means nothing before the game has started it.
                l.target = t[b.trigger_state] == kTriggerWaiting ? 0 : at<uint32_t>(t, b.trigger_target);
                if (l.value == kUnknownCount) l.value = l.target = 0;
            }
            found.push_back(l);
        }
        subset = next;
    }
    *out = std::move(found);
    return true;
}

std::vector<Gained> gained(const std::vector<Live>& was, const std::vector<Live>& now) {
    std::vector<Gained> out;
    std::map<uint32_t, uint8_t> had;
    for (const Live& l : was) had[l.id] = l.unlocked;
    for (const Live& l : now) {
        const auto it = had.find(l.id);
        if (it == had.end()) continue;
        if (const int fresh = l.unlocked & ~it->second) out.push_back({l.id, (fresh & 2) != 0});
    }
    return out;
}

bool worth_showing(uint32_t was, uint32_t now, uint32_t target, bool percent) {
    if (!target || now <= was || now > target) return false;
    if (was == 0 && now > 1 && !percent) return false; // a save was loaded
    if (percent || target > 1000) {
        const uint64_t a = (uint64_t)was * 100 / target, b = (uint64_t)now * 100 / target;
        return b > a && b - a <= 5;
    }
    return now - was <= 5;
}

bool Charm::words() const { return kind != Kind::Primed || t < kWords; }

void Tracker::clear() {
    m_seen.clear();
    m_charms.clear();
}

Charm* Tracker::find(uint32_t id) {
    for (Charm& c : m_charms)
        if (c.id == id && c.out < 0) return &c;
    return nullptr;
}

void Tracker::step(double dt) {
    m_now += dt;
    for (Charm& c : m_charms) {
        c.age += dt;
        c.t += dt;
        if (c.out >= 0) c.out += dt;
        else if ((c.kind == Kind::Counting && c.t >= kCount) || (c.kind == Kind::Over && c.t >= kOver)) c.out = 0;
    }
    std::erase_if(m_charms, [](const Charm& c) { return c.out >= kGone; });
}

void Tracker::look(const std::vector<Live>& now) {
    if (now.empty()) {
        m_seen.clear();
        for (Charm& c : m_charms)
            if (c.out < 0) c.out = 0;
        return;
    }
    // A state that lasts less than this is not told (some challenges flicker as menus open).
    constexpr double kSteady = 0.25;
    // A save that loads moves many counts at once, some of them by one: any that leaps says so, and what
    // rises just before or after is not told. So a rise waits this long for one.
    constexpr double kRise = 0.4, kLoading = 1.5;
    for (const Live& l : now) {
        const auto it = m_seen.find(l.id);
        if (it == m_seen.end() || !l.active || !l.target || l.percent || l.target > 1000 || l.value <= it->second.value) continue;
        if ((it->second.value == 0 && l.value > 1) || l.value - it->second.value > 5) m_loaded_at = m_now;
    }
    const bool loading = m_now - m_loaded_at < kLoading;
    for (const Live& l : now) {
        const auto [it, first] = m_seen.try_emplace(l.id);
        Seen& s = it->second;
        Charm* c = find(l.id);
        const bool primed = l.active && l.primed;
        if (primed) {
            s.off_at = -1;
            if (s.primed_at < 0) s.primed_at = m_now;
            if (c && c->kind == Kind::Over) {
                c->kind = Kind::Primed;
                c->t = 0;
            } else if (!c && m_now - s.primed_at >= kSteady) {
                m_charms.push_back({l.id, Kind::Primed});
                c = &m_charms.back();
            }
        } else {
            s.primed_at = -1;
            if (c && !l.active) c->out = 0; // unlocked: its toast says so
            else if (c && c->kind == Kind::Primed) {
                if (s.off_at < 0) s.off_at = m_now;
                if (m_now - s.off_at >= kSteady) {
                    s.off_at = -1;
                    if (c->age < 1.5) c->out = 0; // it had hardly shown
                    else {
                        c->kind = Kind::Over;
                        c->t = 0;
                    }
                }
            }
        }
        if (loading || !l.active) s.rose_at = -1;
        else if (!first && s.rose_at < 0 && worth_showing(s.value, l.value, l.target, l.percent)) s.rose_at = m_now;
        if (s.rose_at >= 0 && (c || m_now - s.rose_at >= kRise)) {
            s.rose_at = -1;
            if (!c || c->out >= 0) {
                m_charms.push_back({l.id, Kind::Counting});
                c = &m_charms.back();
            }
            c->t = 0;
            c->value = l.value;
            c->target = l.target;
            c->percent = l.percent;
        }
        s.value = l.value;
    }
}

std::vector<size_t> Tracker::shown(int* more) const {
    std::vector<size_t> order;
    for (int pass = 0; pass < 2; pass++)
        for (size_t i = m_charms.size(); i-- > 0;)
            if ((m_charms[i].kind == Kind::Primed) == (pass == 1)) order.push_back(i);
    int left = 0;
    for (size_t k = kMostShown; k < order.size(); k++) left += m_charms[order[k]].out < 0;
    if (more) *more = left;
    if (order.size() > (size_t)kMostShown) order.resize(kMostShown);
    std::sort(order.begin(), order.end());
    return order;
}

StageRect hang(const Wish& wish, const StageRect& anchor, double hang_y, bool fullscreen, const StageRect& page,
               const std::vector<StageRect>& avoid, double gap) {
    const double w = wish.w, h = wish.h;
    const double low = h - wish.shorter, bottom = anchor.y + anchor.h;
    auto free = [&](double x, double y) {
        const double tall = !fullscreen && y >= bottom ? low : h;
        if (x < page.x || y < page.y || x + w > page.x + page.w || y + tall > page.y + page.h) return false;
        return std::none_of(avoid.begin(), avoid.end(), [&](const StageRect& a) {
            return a.w > 0 && x < a.x + a.w + gap && a.x < x + w + gap && y < a.y + a.h + gap && a.y < y + tall + gap;
        });
    };
    if (w <= 0 || h <= 0 || anchor.w <= 0) return {};
    // Where it was, by its cord (its middle).
    if (wish.was.w > 0) {
        const double x = std::round(wish.was.x + wish.was.w / 2 - w / 2);
        if (free(x, wish.was.y)) return {x, wish.was.y, w, !fullscreen && wish.was.y >= bottom ? low : h};
    }
    const double step = std::max(2.0, gap / 2), right = anchor.x + anchor.w;
    for (int side = 0; side < 2; side++) {
        const bool on_right = wish.right_first == (side == 0);
        if (fullscreen) {
            // The middle of the margin first, then outward; lower down when the top is taken.
            const double a = on_right ? right : page.x, b = on_right ? page.x + page.w : anchor.x;
            const double mid = (a + b - w) / 2;
            for (double y = page.y; y + h <= page.y + page.h / 2; y += std::max(step, h / 2))
                for (double d = 0; d <= (b - a) / 2; d += step)
                    for (const double x : {mid - d, mid + d})
                        if (x >= a + gap && x + w <= b - gap && free(x, y)) return {std::round(x), y, w, h};
        } else {
            const double reach = std::max(2.2 * w, 260.0);
            for (double d = gap * 2; d <= reach; d += step) {
                const double x = on_right ? right + d : anchor.x - d - w;
                if (free(x, hang_y)) return {std::round(x), hang_y, w, h};
            }
        }
    }
    if (fullscreen) return {};
    // Lower down along its sides, then under it.
    for (double y = hang_y + step; y + h <= bottom; y += step)
        for (const bool on_right : {wish.right_first, !wish.right_first}) {
            const double x = on_right ? right + gap * 2 : anchor.x - gap * 2 - w;
            if (free(x, y)) return {std::round(x), std::round(y), w, h};
        }
    const double under = bottom + gap;
    for (double d = 0; d + w <= anchor.w; d += step) {
        const double x = wish.right_first ? right - w - d : anchor.x + d;
        if (free(x, under)) return {std::round(x), under, w, low};
    }
    return {};
}

bool ListAsk::due(bool missing, bool busy, double now) {
    if (!missing || busy || m_tries >= kTries || (m_tries > 0 && now < m_next)) return false;
    m_tries++;
    m_next = now + kAgain;
    return true;
}

} // namespace pv::app::charms
