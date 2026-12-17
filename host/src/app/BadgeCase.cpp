#include "BadgeCase.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

#include "InputMap.hpp"
#include "PageLayout.hpp"

namespace pv::app::badges {

namespace {

bool unlocked_shown(const Achievement& a) { return a.unlocked; }

unsigned type_bit(AchType t) {
    switch (t) {
    case AchType::Missable: return kMissable;
    case AchType::Progression: return kProgression;
    case AchType::Win: return kWin;
    default: return 0;
    }
}

bool leap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }
int month_days(int y, int m) {
    static const int d[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return m == 2 && leap(y) ? 29 : d[m - 1];
}

bool parse_day(const std::string& s, int& y, int& m, int& d) {
    if (s.size() < 10 || s[4] != '-' || s[7] != '-') return false;
    for (int i : {0, 1, 2, 3, 5, 6, 8, 9})
        if (!std::isdigit((unsigned char)s[i])) return false;
    y = std::stoi(s.substr(0, 4));
    m = std::stoi(s.substr(5, 2));
    d = std::stoi(s.substr(8, 2));
    return m >= 1 && m <= 12 && d >= 1 && d <= month_days(y, m);
}

char low(char c) { return (char)std::tolower((unsigned char)c); }

} // namespace

const char* sort_id(Sort s) {
    switch (s) {
    case Sort::UnlockedFirst: return "unlocked";
    case Sort::Newest: return "newest";
    case Sort::Points: return "points";
    case Sort::Rarest: return "rarest";
    case Sort::ByType: return "type";
    default: return "set";
    }
}

Sort sort_from_id(const std::string& id) {
    for (int i = 0; i < (int)Sort::Count; i++)
        if (id == sort_id((Sort)i)) return (Sort)i;
    return Sort::SetOrder;
}

bool shown_by(const Achievement& a, Show show, unsigned types) {
    if (show == Show::Missing && a.unlocked) return false;
    if (show == Show::Unlocked && !a.unlocked) return false;
    return types == 0 || (types & type_bit(a.type)) != 0;
}

int type_count(const GameProgress& g, Show show, AchType type) {
    int n = 0;
    for (const Achievement& a : g.achievements) n += a.type == type && shown_by(a, show, 0) ? 1 : 0;
    return n;
}

bool has_types(const GameProgress& g) {
    return std::any_of(g.achievements.begin(), g.achievements.end(), [](const Achievement& a) { return a.type != AchType::Standard; });
}

bool has_rarity(const GameProgress& g) {
    return std::any_of(g.achievements.begin(), g.achievements.end(),
                       [](const Achievement& a) { return (a.rarity >= 0 && a.rarity < 100.0) || (a.rarity_hc >= 0 && a.rarity_hc < 100.0); });
}

std::vector<Sort> sorts_for(const GameProgress& g) {
    std::vector<Sort> out;
    for (int i = 0; i < (int)Sort::Count; i++)
        if ((Sort)i != Sort::Rarest || has_rarity(g)) out.push_back((Sort)i);
    return out;
}

std::string latest_date(const Achievement& a) {
    if (!a.unlocked) return {};
    return std::max(a.unlocked_at, a.hc_at);
}

std::string day_before(const std::string& day) {
    int y, m, d;
    if (!parse_day(day, y, m, d)) return {};
    if (--d == 0) {
        if (--m == 0) m = 12, y--;
        d = month_days(y, m);
    }
    char b[16];
    snprintf(b, sizeof b, "%04d-%02d-%02d", y, m, d);
    return b;
}

std::vector<Entry> list_rows(const GameProgress& g, Show show, unsigned types, Sort sort, const std::string& today) {
    std::vector<int> idx;
    for (int i = 0; i < (int)g.achievements.size(); i++)
        if (shown_by(g.achievements[i], show, types)) idx.push_back(i);
    const auto& A = g.achievements;
    std::vector<Entry> out;
    auto plain = [&] {
        for (int i : idx) out.push_back({i, {}});
    };
    switch (sort) {
    case Sort::UnlockedFirst:
        std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) { return unlocked_shown(A[a]) && !unlocked_shown(A[b]); });
        plain();
        break;
    case Sort::Points:
        std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) { return A[a].points > A[b].points; });
        plain();
        break;
    case Sort::Rarest: {
        auto r = [&](int i) { return A[i].rarity >= 0 ? A[i].rarity : 1000.0; };
        std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) { return r(a) < r(b); });
        plain();
        break;
    }
    case Sort::Newest: {
        // Dated unlocks newest first, then the undated ones (Earlier), then the locked ones.
        auto rank = [&](int i) { return !A[i].unlocked ? 2 : latest_date(A[i]).empty() ? 1 : 0; };
        std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) {
            if (rank(a) != rank(b)) return rank(a) < rank(b);
            if (rank(a) == 0) return latest_date(A[a]) > latest_date(A[b]);
            return false;
        });
        const std::string yesterday = day_before(today);
        std::string last;
        for (int i : idx) {
            std::string key;
            if (rank(i) == 0) {
                const std::string day = latest_date(A[i]).substr(0, 10);
                key = day == today ? "today" : day == yesterday ? "yesterday" : "day:" + day;
            } else if (rank(i) == 1) {
                key = "earlier";
            } else {
                key = "locked";
            }
            if (key != last && key != "locked") out.push_back({-1, key});
            last = key;
            out.push_back({i, {}});
        }
        break;
    }
    case Sort::ByType: {
        for (AchType t : {AchType::Progression, AchType::Win, AchType::Missable, AchType::Standard}) {
            bool header = false;
            for (int i : idx) {
                if (A[i].type != t) continue;
                if (!header) out.push_back({-1, std::string("type:") + cheevos::ach_type_name(t)}), header = true;
                out.push_back({i, {}});
            }
        }
        break;
    }
    default: plain(); break;
    }
    return out;
}

int jump_to(const std::vector<Entry>& rows, const GameProgress& g, const std::string& prefix, int from, bool again) {
    if (prefix.empty() || rows.empty()) return -1;
    const int n = (int)rows.size();
    for (int k = again ? 1 : 0; k <= n; k++) {
        const int r = ((from < 0 ? 0 : from) + k) % n;
        if (rows[r].index < 0) continue;
        const std::string& title = g.achievements[(size_t)rows[r].index].title;
        if (title.size() < prefix.size()) continue;
        bool ok = true;
        for (size_t c = 0; c < prefix.size() && ok; c++) ok = low(title[c]) == low(prefix[c]);
        if (ok) return r;
    }
    return -1;
}

Ribbon ribbon_of(const GameProgress& g) {
    if (g.achievements.empty()) return Ribbon::None;
    bool all = true, all_hc = true, prog = true, any_prog = false, any_win = false, win = false;
    for (const Achievement& a : g.achievements) {
        all = all && a.unlocked;
        all_hc = all_hc && a.hardcore;
        if (a.type == AchType::Progression) any_prog = true, prog = prog && a.unlocked;
        if (a.type == AchType::Win) any_win = true, win = win || a.unlocked;
    }
    if (all_hc) return Ribbon::Mastered;
    if (all) return Ribbon::Completed;
    if ((any_prog || any_win) && prog && (win || !any_win)) return Ribbon::Beaten;
    return Ribbon::None;
}

int next_step(const GameProgress& g) {
    const Ribbon r = ribbon_of(g);
    if (r != Ribbon::None) return -1;
    for (int i = 0; i < (int)g.achievements.size(); i++)
        if (g.achievements[i].type == AchType::Progression && !g.achievements[i].unlocked) return i;
    return -1;
}

Frame frame_of(const Achievement& a) {
    if (!a.unlocked) return Frame::Locked;
    if (a.pending) return a.hardcore ? Frame::PendingHardcore : Frame::PendingSoftcore;
    return a.hardcore ? Frame::Hardcore : Frame::Softcore;
}

std::string short_date(const std::string& at, bool time) {
    int y, m, d;
    if (!parse_day(at, y, m, d)) return {};
    static const char* months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    std::string out = std::to_string(d) + " " + months[m - 1];
    if (time && at.size() >= 16 && at[10] == ' ' && at[13] == ':') out += " " + at.substr(11, 5);
    return out;
}

PanelLayout panel_layout(double page_w, double top, double bottom, double u, double display) {
    PanelLayout l;
    l.w = std::clamp(page_w * 0.34, 440.0, 600.0);
    if (l.w > page_w * 0.6) l.w = std::max(page_w * 0.6, 320.0); // a very narrow window keeps room for the page
    l.header = std::max(52.0, 78 * u);
    l.progress = std::max(112.0, 168 * u);
    l.control = std::max(34.0, 54 * u);
    l.badge = std::max(48.0, 72 * u);
    l.row = std::max(l.badge + 16, 96 * u);
    l.ring = std::max(80.0, 120 * u);
    l.title_px = page::text_px(kTitleRef, u, display);
    l.desc_px = page::text_px(kDescRef, u, display);
    l.small_px = page::text_px(kSmallRef, u, display);
    l.list = std::max(0.0, bottom - top - l.header - l.progress - 2 * l.control - 8);
    l.chip_words = l.w >= 560;
    return l;
}

TabRect tab_rect(double page_w, double page_h, double u, double display, bool medal_only) {
    (void)page_w;
    if (medal_only) {
        const double band = page::hint_band(u, display);
        const double w = std::max(40.0, 52 * u), h = std::min(band, std::max(34.0, 48 * u));
        return {0, page_h - band + (band - h) / 2, w, h};
    }
    const double w = 58 * u, h = 230 * u;
    return {0, page_h - 30 * u - h, w, h};
}

double hint_left(const TabRect& tab, double u) { return tab.x + tab.w + 16 * u; }

StageRect tab_keep_clear(const TabRect& tab, double u) { return {tab.x, tab.y, tab.w + 8 * u, tab.h}; }

bool tab_fits_stage(const std::vector<ScreenShape>& shapes, int focus, double page_w, double page_h, double top,
                    const StageRect& dock, const StageRect& tab) {
    const std::vector<StageSlot> free = stage_layout(shapes, focus, page_w, page_h, top, dock);
    const std::vector<StageSlot> kept = stage_layout(shapes, focus, page_w, page_h, top, dock, tab);
    if (free.size() != kept.size()) return false;
    for (size_t i = 0; i < free.size(); i++) {
        if (kept[i].picture < free[i].picture) return false;
        // A stage too small for anything lays out without the gutter: then the tab does not fit.
        const StageSlot& k = kept[i];
        if (k.y < tab.y + tab.h && tab.y < k.y + k.h && k.x < tab.x + tab.w) return false;
    }
    return true;
}

bool toggle_key(unsigned shortcuts, bool text_field) {
    return !text_field && (shortcuts & (1u << kHostKeyAchievements)) != 0;
}

} // namespace pv::app::badges
