#include "TrainerCard.hpp"

#include <algorithm>
#include <cmath>

#include "BadgeCase.hpp"

namespace pv::app::card {

using cheevos::AchType;

bool has_set(const GameProgress* p) { return p && p->ra_id != 0 && !p->achievements.empty() && !(p->failed && !p->unlocks_known); }

Ribbon level_of(const GameProgress& g) { return std::max(g.best, cheevos::ribbon_of(g)); }

std::string latest_in(const GameProgress& g) {
    std::string at;
    for (const Achievement& a : g.achievements) at = std::max(at, badges::latest_date(a));
    return at;
}

std::string days_before(const std::string& day, int n) {
    std::string d = day;
    for (int i = 0; i < n && !d.empty(); i++) d = badges::day_before(d);
    return d;
}

namespace {

std::string day_key(const std::string& day, const std::string& today) {
    if (day == today) return "today";
    if (day == badges::day_before(today)) return "yesterday";
    return "day:" + day;
}

} // namespace

// --- Recent

Recent recent(const std::vector<Owned>& games, const std::string& today, bool earlier_open, size_t max) {
    struct Item {
        std::string at;
        int game, ach;
    };
    std::vector<Item> dated;
    Recent r;
    for (int gi = 0; gi < (int)games.size(); gi++) {
        if (!has_set(games[gi].p)) continue;
        const auto& list = games[gi].p->achievements;
        for (int i = 0; i < (int)list.size(); i++) {
            if (!list[i].unlocked) continue;
            const std::string at = badges::latest_date(list[i]);
            if (at.size() < 10) r.undated++;
            else dated.push_back({at, gi, i});
        }
    }
    std::stable_sort(dated.begin(), dated.end(), [](const Item& a, const Item& b) { return a.at > b.at; });
    if (dated.size() > max) dated.resize(max);
    std::string group;
    for (const Item& it : dated) {
        const std::string key = day_key(it.at.substr(0, 10), today);
        if (key != group) {
            group = key;
            r.rows.push_back({key, -1, -1, {}});
        }
        r.rows.push_back({{}, it.game, it.ach, it.at});
    }
    if (earlier_open && r.undated > 0) {
        r.rows.push_back({"earlier", -1, -1, {}});
        for (int gi = 0; gi < (int)games.size(); gi++) {
            if (!has_set(games[gi].p)) continue;
            const auto& list = games[gi].p->achievements;
            for (int i = 0; i < (int)list.size(); i++)
                if (list[i].unlocked && badges::latest_date(list[i]).size() < 10) r.rows.push_back({{}, gi, i, {}});
        }
    }
    return r;
}

int this_week(const std::vector<Owned>& games, const std::string& today) {
    const std::string from = days_before(today, 6);
    if (from.empty()) return 0;
    int n = 0;
    for (const Owned& o : games) {
        if (!has_set(o.p)) continue;
        for (const Achievement& a : o.p->achievements) {
            const std::string at = badges::latest_date(a);
            if (at.size() >= 10 && at.substr(0, 10) >= from && at.substr(0, 10) <= today) n++;
        }
    }
    return n;
}

// --- Almost there

std::vector<Almost> almost_there(const std::vector<Owned>& games) {
    std::vector<Almost> out;
    for (int gi = 0; gi < (int)games.size(); gi++) {
        const GameProgress* p = games[gi].p;
        if (!has_set(p) || cheevos::ribbon_of(*p) == Ribbon::Mastered) continue;
        Almost a;
        a.game = gi;
        a.total = (int)p->achievements.size();
        a.got = p->unlocked();
        if (a.got * 2 < a.total) continue;
        a.to_master = a.got == a.total;
        for (const Achievement& x : p->achievements)
            if (a.to_master ? !x.hardcore : !x.unlocked) {
                a.left++;
                a.points_left += x.points;
            }
        a.next = badges::next_step(*p);
        out.push_back(a);
    }
    std::stable_sort(out.begin(), out.end(), [](const Almost& a, const Almost& b) {
        if (a.left != b.left) return a.left < b.left;
        return (double)a.got / a.total > (double)b.got / b.total;
    });
    return out;
}

// --- Don't miss

std::vector<MissRow> dont_miss(const std::vector<Owned>& games) {
    struct G {
        int game;
        std::string played;
    };
    std::vector<G> order;
    for (int gi = 0; gi < (int)games.size(); gi++) {
        const GameProgress* p = games[gi].p;
        if (!has_set(p) || p->unlocked() == 0 || cheevos::ribbon_of(*p) != Ribbon::None) continue;
        bool any = false;
        for (const Achievement& a : p->achievements) any = any || (a.type == AchType::Missable && !a.unlocked);
        if (!any) continue;
        order.push_back({gi, std::max(games[gi].played, latest_in(*p))});
    }
    std::stable_sort(order.begin(), order.end(), [](const G& a, const G& b) { return a.played > b.played; });
    std::vector<MissRow> rows;
    for (const G& g : order) {
        rows.push_back({g.game, -1});
        const auto& list = games[g.game].p->achievements;
        for (int i = 0; i < (int)list.size(); i++)
            if (list[i].type == AchType::Missable && !list[i].unlocked) rows.push_back({g.game, i});
    }
    return rows;
}

// --- Hall of Fame

std::vector<Plaque> hall_of_fame(const std::vector<Owned>& games) {
    std::vector<Plaque> out;
    for (int gi = 0; gi < (int)games.size(); gi++) {
        const GameProgress* p = games[gi].p;
        if (!has_set(p)) continue;
        Plaque pl;
        pl.game = gi;
        pl.now = cheevos::ribbon_of(*p);
        pl.level = std::max(p->best, pl.now);
        if (pl.level == Ribbon::None) continue;
        // The day it was reached: the last dated unlock (hardcore for mastery); a re-opened game keeps
        // the day it had then, the last unlock dated before the new ones came.
        for (const Achievement& a : p->achievements) {
            if (!a.unlocked) continue;
            const std::string at = pl.level == Ribbon::Mastered ? a.hc_at : badges::latest_date(a);
            if (at.size() >= 10) pl.at = std::max(pl.at, at);
        }
        if (pl.level > pl.now) {
            for (const Achievement& a : p->achievements) {
                if (pl.level == Ribbon::Mastered) pl.reopened += a.hardcore ? 0 : 1;
                else if (pl.level == Ribbon::Completed) pl.reopened += a.unlocked ? 0 : 1;
                else pl.reopened += !a.unlocked && (a.type == AchType::Progression || a.type == AchType::Win) ? 1 : 0;
            }
            pl.reopened = std::max(pl.reopened, 1);
        }
        out.push_back(pl);
    }
    std::stable_sort(out.begin(), out.end(), [](const Plaque& a, const Plaque& b) {
        if (a.at.empty() != b.at.empty()) return !a.at.empty();
        if (a.at != b.at) return a.at > b.at;
        return a.level > b.level;
    });
    return out;
}

// --- the side column

std::vector<ConsoleTotal> by_console(const std::vector<Owned>& games, const std::vector<std::string>& order) {
    std::vector<ConsoleTotal> out;
    for (const std::string& s : order) out.push_back({s});
    for (const Owned& o : games) {
        auto it = std::find_if(out.begin(), out.end(), [&](const ConsoleTotal& c) { return c.shelf == o.shelf; });
        if (it == out.end()) {
            out.push_back({o.shelf});
            it = out.end() - 1;
        }
        it->games++;
        if (!has_set(o.p)) continue;
        it->got += o.p->unlocked();
        it->total += (int)o.p->achievements.size();
    }
    out.erase(std::remove_if(out.begin(), out.end(), [](const ConsoleTotal& c) { return c.games == 0; }), out.end());
    return out;
}

Totals totals(const std::vector<Owned>& games) {
    Totals t;
    for (const Owned& o : games) {
        if (!has_set(o.p)) continue;
        t.with_set++;
        const int got = o.p->unlocked();
        t.unlocked += got;
        t.started += got > 0 ? 1 : 0;
        for (const Achievement& a : o.p->achievements) {
            if (a.hardcore) t.hardcore_points += a.points;
            else if (a.unlocked) t.softcore_points += a.points;
        }
        const Ribbon r = cheevos::ribbon_of(*o.p);
        t.beaten += r >= Ribbon::Beaten ? 1 : 0;
        t.completed += r >= Ribbon::Completed ? 1 : 0;
        t.mastered += r == Ribbon::Mastered ? 1 : 0;
    }
    return t;
}

Stars stars_of(const std::vector<Owned>& games) {
    Stars s;
    int beaten = 0, with_set = 0, started = 0;
    for (const Owned& o : games) {
        if (!has_set(o.p)) continue;
        with_set++;
        started += o.p->unlocked() > 0 ? 1 : 0;
        const Ribbon l = level_of(*o.p);
        beaten += l >= Ribbon::Beaten ? 1 : 0;
        if (l >= Ribbon::Beaten) s.earned[0] = true;
        if (l >= Ribbon::Completed) s.earned[1] = true;
        if (l == Ribbon::Mastered) s.earned[4] = true;
    }
    s.earned[2] = beaten >= 5;
    s.earned[3] = with_set > 0 && started == with_set;
    for (bool e : s.earned) s.count += e ? 1 : 0;
    return s;
}

Tier tier_of(int stars) { return (Tier)std::clamp(stars, 0, 5); }

const char* tier_name(Tier t) {
    switch (t) {
    case Tier::Bronze: return "bronze";
    case Tier::Copper: return "copper";
    case Tier::Silver: return "silver";
    case Tier::Gold: return "gold";
    case Tier::Black: return "black";
    default: return "plain";
    }
}

// --- Search

std::string fold(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++) {
        const unsigned char c = (unsigned char)s[i];
        if (c == 0xC3 && i + 1 < s.size()) {
            const unsigned char d = (unsigned char)s[i + 1];
            if (d == 0xA9 || d == 0x89 || d == 0xA8 || d == 0x88) { // é É è È
                out += 'e';
                i++;
                continue;
            }
        }
        out += (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : (char)c;
    }
    return out;
}

std::vector<Hit> search(const std::vector<Owned>& games, const std::string& query, size_t max) {
    std::vector<std::string> words;
    {
        const std::string q = fold(query);
        std::string w;
        for (char c : q + " ") {
            if (c == ' ' || c == '\t') {
                if (!w.empty()) words.push_back(w);
                w.clear();
            } else {
                w += c;
            }
        }
    }
    std::vector<Hit> in_title, in_desc;
    if (words.empty()) return {};
    for (int gi = 0; gi < (int)games.size(); gi++) {
        if (!has_set(games[gi].p)) continue;
        const auto& list = games[gi].p->achievements;
        for (int i = 0; i < (int)list.size(); i++) {
            const std::string t = fold(list[i].title), d = fold(list[i].description);
            bool all_title = true, all = true;
            for (const std::string& w : words) {
                const bool ti = t.find(w) != std::string::npos;
                all_title = all_title && ti;
                all = all && (ti || d.find(w) != std::string::npos);
            }
            if (all_title) in_title.push_back({gi, i});
            else if (all) in_desc.push_back({gi, i});
        }
    }
    in_title.insert(in_title.end(), in_desc.begin(), in_desc.end());
    if (in_title.size() > max) in_title.resize(max);
    return in_title;
}

// --- sections

const char* section_id(Section s) {
    switch (s) {
    case Section::Almost: return "almost";
    case Section::DontMiss: return "dont-miss";
    case Section::Hall: return "hall";
    case Section::Search: return "search";
    default: return "recent";
    }
}

Section section_from_id(const std::string& id) {
    for (int i = 0; i < (int)Section::Count; i++)
        if (id == section_id((Section)i)) return (Section)i;
    return Section::Recent;
}

Section step_section(Section s, int dir) {
    const int n = (int)Section::Count;
    return (Section)((((int)s + dir) % n + n) % n);
}

// --- sizes

CardLayout card_layout(double page_w, double top, double bottom, double u) {
    CardLayout l;
    const double inset = std::max(16.0, 32 * u);
    l.x = inset;
    l.y = top + inset;
    l.w = std::max(0.0, page_w - 2 * inset);
    l.h = std::max(0.0, bottom - inset - l.y);
    l.header = std::max(56.0, 84 * u);
    l.side_w = std::clamp(l.w * 0.28, 300.0, 520.0);
    l.chips = std::max(44.0, 64 * u);
    l.badge = std::max(48.0, 56 * u);
    l.row = std::max(l.badge + 16, 80 * u);
    l.two_columns = l.w - l.side_w >= 1100;
    l.tile = std::max(96.0, 128 * u);
    return l;
}

// --- asking about many games

bool ask_for(GameAsk& a, const GameProgress* held, const std::string& today, bool force_set) {
    if (force_set || !held || held->failed || held->md5 != a.md5 || held->set_fetched != today) return true;
    if (held->ra_id == 0) return !held->unlocks_known; // no set for this ROM, known today
    if (held->achievements.empty()) return true;
    a.set = held->achievements;
    a.ra_id = held->ra_id;
    a.title = held->title;
    return true;
}

bool may_have_changed(const GameAsk& a, const GameProgress* held, bool ran_since, bool never_updated) {
    return never_updated || !held || held->md5 != a.md5 || held->failed || ran_since;
}

std::vector<std::string> refresh_order(const std::vector<GameAsk>& asks, const std::vector<GameProgress>& held,
                                       const std::set<std::string>& ran) {
    std::vector<std::string> first, then, rest;
    for (const GameAsk& a : asks) {
        const auto h = std::find_if(held.begin(), held.end(), [&](const GameProgress& g) { return g.game == a.game; });
        if (h == held.end() || h->md5 != a.md5 || h->failed) first.push_back(a.game);
        else if (ran.count(a.game)) then.push_back(a.game);
        else rest.push_back(a.game);
    }
    first.insert(first.end(), then.begin(), then.end());
    first.insert(first.end(), rest.begin(), rest.end());
    return first;
}

std::vector<std::string> open_asks(const std::vector<std::string>& changed, int asked_this_session, int cap) {
    const int room = std::max(0, cap - asked_this_session);
    std::vector<std::string> out(changed.begin(), changed.begin() + std::min<size_t>(changed.size(), (size_t)room));
    return out;
}

void RefreshQueue::start(std::vector<std::string> games, bool all) {
    m_games = std::move(games);
    m_at = 0;
    m_all = all;
    m_stopped = m_cancelled = false;
    m_busy = 0;
    m_timeouts = 0;
    m_stop = FetchResult::Ok;
}

const std::string& RefreshQueue::current() const {
    static const std::string none;
    return active() ? m_games[m_at] : none;
}

RefreshQueue::Step RefreshQueue::answered(FetchResult r) {
    if (!active()) return Step::Stop;
    switch (r) {
    case FetchResult::Busy:
        if (++m_busy >= 2) {
            m_stopped = true;
            m_stop = r;
            return Step::Stop;
        }
        return Step::Again;
    case FetchResult::TimedOut:
        // One slow game moves on; two in a row mean the line is as good as gone (as offline).
        m_busy = 0;
        if (++m_timeouts >= 2) {
            m_stopped = true;
            m_stop = r;
            return Step::Stop;
        }
        m_at++;
        return active() ? Step::Next : Step::Stop;
    case FetchResult::Refused:
    case FetchResult::Offline:
    case FetchResult::Secure:
    case FetchResult::Cancelled:
        m_stopped = true;
        m_stop = r;
        return Step::Stop;
    default:
        m_busy = 0;
        m_timeouts = 0;
        m_at++;
        return active() ? Step::Next : Step::Stop;
    }
}

void RefreshQueue::cancel() {
    if (!active()) return;
    m_stopped = m_cancelled = true;
    m_stop = FetchResult::Cancelled;
}

// --- what the card shows, worked out once per change

namespace {

inline void mix(uint64_t& h, uint64_t v) { h = (h ^ v) * 0x100000001B3ull; }
inline void mix(uint64_t& h, const std::string& s) {
    mix(h, (uint64_t)s.size());
    for (unsigned char c : s) h = (h ^ c) * 0x100000001B3ull;
}

std::vector<std::string> words_of(const std::string& query) {
    std::vector<std::string> words;
    std::string w;
    for (char c : fold(query) + " ") {
        if (c == ' ' || c == '\t') {
            if (!w.empty()) words.push_back(w);
            w.clear();
        } else {
            w += c;
        }
    }
    return words;
}

} // namespace

uint64_t progress_stamp(const std::vector<GameProgress>& held) {
    uint64_t h = 0xCBF29CE484222325ull;
    mix(h, (uint64_t)(uintptr_t)held.data());
    mix(h, (uint64_t)held.size());
    for (const GameProgress& g : held) {
        mix(h, (uint64_t)(uintptr_t)g.achievements.data());
        mix(h, ((uint64_t)g.ra_id << 24) ^ ((uint64_t)g.achievements.size() << 4) ^ ((uint64_t)g.best << 1) ^ (g.failed ? 1u : 0u));
        mix(h, ((uint64_t)g.set_added << 1) ^ (g.unlocks_known ? 1u : 0u));
        mix(h, g.md5);
        for (const Achievement& a : g.achievements) {
            mix(h, (uint64_t)a.unlocked | (uint64_t)a.hardcore << 1 | (uint64_t)a.is_new << 2);
            mix(h, a.unlocked_at);
            mix(h, a.hc_at);
        }
    }
    return h;
}

HeldIndex::HeldIndex(const std::vector<GameProgress>& held) {
    m_by.reserve(held.size());
    for (const GameProgress& g : held) {
        m_by[g.game + '\n' + g.md5] = &g;
        m_game[g.game] = &g;
    }
}

const GameProgress* HeldIndex::find(const std::string& game, const std::string& md5) const {
    const auto it = m_by.find(game + '\n' + md5);
    return it == m_by.end() ? nullptr : it->second;
}

const GameProgress* HeldIndex::find(const std::string& game) const {
    const auto it = m_game.find(game);
    return it == m_game.end() ? nullptr : it->second;
}

const Derived& CardCache::get(const std::vector<Owned>& owned, uint64_t stamp, const std::string& today, bool earlier_open,
                              const std::string& query, const std::vector<std::string>& console_order) {
    const bool lists = !m_ok || stamp != m_stamp;
    if (lists) {
        m_d = Derived{};
        m_d.week = this_week(owned, today);
        m_d.almost = almost_there(owned);
        m_d.miss = dont_miss(owned);
        m_d.hall = hall_of_fame(owned);
        m_d.tot = totals(owned);
        m_d.stars = stars_of(owned);
        m_d.consoles = by_console(owned, console_order);
        m_folded.clear();
        for (int gi = 0; gi < (int)owned.size(); gi++) {
            if (!has_set(owned[gi].p)) continue;
            const auto& list = owned[gi].p->achievements;
            for (int i = 0; i < (int)list.size(); i++) m_folded.push_back({gi, i, fold(list[i].title), fold(list[i].description)});
        }
        m_builds++;
        m_searched = false;
    }
    if (lists || today != m_today || earlier_open != m_earlier) {
        m_d.recent = recent(owned, today, earlier_open);
        if (!lists) m_d.week = this_week(owned, today);
    }
    if (!m_searched || query != m_query) {
        m_d.hits.clear();
        const std::vector<std::string> words = words_of(query);
        if (!words.empty()) {
            std::vector<Hit> in_desc;
            for (const Folded& f : m_folded) {
                bool all_title = true, all = true;
                for (const std::string& w : words) {
                    const bool ti = f.title.find(w) != std::string::npos;
                    all_title = all_title && ti;
                    all = all && (ti || f.desc.find(w) != std::string::npos);
                }
                if (all_title) m_d.hits.push_back({f.game, f.ach});
                else if (all) in_desc.push_back({f.game, f.ach});
            }
            m_d.hits.insert(m_d.hits.end(), in_desc.begin(), in_desc.end());
            if (m_d.hits.size() > 200) m_d.hits.resize(200);
        }
        m_searched = true;
        m_searches++;
    }
    m_ok = true;
    m_stamp = stamp;
    m_today = today;
    m_earlier = earlier_open;
    m_query = query;
    return m_d;
}

} // namespace pv::app::card
