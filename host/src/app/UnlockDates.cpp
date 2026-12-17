#include "UnlockDates.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>

namespace pv::app::dates {

using cheevos::Achievement;
using cheevos::AchType;
using cheevos::GameProgress;
using cheevos::Ribbon;

const Times* GameDates::of(uint32_t id) const {
    const auto it = at.find(id);
    return it == at.end() ? nullptr : &it->second;
}

const GameDates* RunDates::of(const std::string& game) const {
    const auto it = m_games.find(game);
    return it == m_games.end() ? nullptr : &it->second;
}

void RunDates::set_service(const std::string& game, const SessionTimes& t) {
    if (!t.dated || game.empty()) return;
    GameDates& g = m_games[game];
    std::map<uint32_t, Times> fresh;
    for (const auto& u : t.softcore)
        if (std::string s = local_time(u.when); !s.empty()) fresh[u.id].soft = s;
    for (const auto& u : t.hardcore)
        if (std::string s = local_time(u.when); !s.empty()) {
            Times& x = fresh[u.id];
            x.hard = s;
            if (x.soft.empty() || s < x.soft) x.soft = s; // a hardcore unlock is an unlock too
        }
    // A moment seen in this run that the service does not list yet stays.
    for (const auto& [id, old] : g.at) {
        Times& x = fresh[id];
        if (x.soft.empty()) x.soft = old.soft;
        if (x.hard.empty()) x.hard = old.hard;
    }
    for (auto it = fresh.begin(); it != fresh.end();)
        it = it->second.soft.empty() && it->second.hard.empty() ? fresh.erase(it) : std::next(it);
    g.at = std::move(fresh);
    g.from_service = true;
    m_version++;
}

bool RunDates::seen(const std::string& game, uint32_t id, bool hardcore, bool was_unlocked, bool was_hardcore, const std::string& now) {
    if (game.empty() || id == 0 || now.empty()) return false;
    Times& x = m_games[game].at[id];
    bool changed = false;
    if (!was_unlocked && x.soft.empty()) x.soft = now, changed = true;
    if (hardcore && !was_hardcore && x.hard.empty()) x.hard = now, changed = true;
    if (changed) m_version++;
    return changed;
}

void RunDates::clear() {
    m_games.clear();
    m_version++;
}

std::string local_time(int64_t unix_seconds) {
    if (unix_seconds <= 0 || unix_seconds > 32503680000LL) return {};
    const std::time_t t = (std::time_t)unix_seconds;
    std::tm tm{};
#ifdef _WIN32
    if (localtime_s(&tm, &t) != 0) return {};
#else
    if (!localtime_r(&t, &tm)) return {};
#endif
    char b[32];
    snprintf(b, sizeof b, "%04d-%02d-%02d %02d:%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min);
    return b;
}

std::string latest(const Achievement& a, const GameDates* d) {
    if (!a.unlocked || !d) return {};
    const Times* t = d->of(a.id);
    if (!t) return {};
    return a.hardcore ? std::max(t->soft, t->hard) : t->soft;
}

bool has_dates(const GameDates* d) { return d && d->from_service; }

std::string reached_day(const GameProgress& g, Ribbon level, const GameDates* d) {
    if (!d || level == Ribbon::None || cheevos::ribbon_of(g) < level) return {};
    // When each counted unlock was made: its first unlock (either mode), or its hardcore unlock for mastery.
    auto first = [&](const Achievement& a) -> std::string {
        const Times* t = d->of(a.id);
        if (!t) return {};
        if (t->soft.empty()) return t->hard;
        if (t->hard.empty()) return t->soft;
        return std::min(t->soft, t->hard);
    };
    std::string at;
    if (level == Ribbon::Mastered || level == Ribbon::Completed) {
        for (const Achievement& a : g.achievements) {
            const Times* t = d->of(a.id);
            const std::string w = level == Ribbon::Mastered ? (t ? t->hard : std::string()) : first(a);
            if (w.size() < 10) return {};
            at = std::max(at, w);
        }
    } else {
        // Beaten: the last progression step, and the first win (the game was beaten by then).
        std::string steps, win;
        bool any_win = false;
        for (const Achievement& a : g.achievements) {
            if (a.type == AchType::Progression) {
                const std::string w = first(a);
                if (w.size() < 10) return {};
                steps = std::max(steps, w);
            } else if (a.type == AchType::Win && a.unlocked) {
                const std::string w = first(a);
                if (w.size() < 10) return {}; // which win came first is not known
                win = any_win ? std::min(win, w) : w;
                any_win = true;
            }
        }
        at = std::max(steps, win);
    }
    return at.size() >= 10 ? at.substr(0, 10) : std::string();
}

bool may_ask(const StartedGame& s, const std::string* current_user, bool refused) {
    if (!current_user || current_user->empty() || s.started_user != *current_user) return false;
    return !refused && !s.game.empty() && s.ra_id != 0 && s.session_account && s.running && !s.asked;
}

} // namespace pv::app::dates
