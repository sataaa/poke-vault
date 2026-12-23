#include "SavesPage.hpp"

#include "../platform/Fs.hpp"

#include <algorithm>

namespace pv::app::savespage {

std::vector<int> listed(const std::vector<InstalledGame>& games, const std::vector<ConsoleInfo>& consoles) {
    std::vector<int> out;
    for (int i : shelf_games(games, kShelfAll, consoles))
        if (games[(size_t)i].game.handheld() || games[(size_t)i].game.n64() || games[(size_t)i].game.gamecube()) out.push_back(i);
    return out;
}

std::vector<Shelf> chips(const std::vector<InstalledGame>& games, const std::vector<int>& listed) {
    std::vector<Shelf> out;
    for (int i : listed) {
        const Shelf s = shelf_of(games[(size_t)i].game);
        if (std::find(out.begin(), out.end(), s) == out.end()) out.push_back(s);
    }
    if (out.size() < 2) return {};
    out.insert(out.begin(), kShelfAll);
    return out;
}

Shelf shown_chip(const Shelf& chosen, const std::vector<Shelf>& chips) {
    return std::find(chips.begin(), chips.end(), chosen) != chips.end() ? chosen : kShelfAll;
}

Shelf step_chip(const Shelf& shown, const std::vector<Shelf>& chips, int dir) {
    if (chips.empty()) return kShelfAll;
    const auto at = std::find(chips.begin(), chips.end(), shown);
    const int k = at == chips.end() ? 0 : (int)(at - chips.begin());
    const int n = (int)chips.size();
    return chips[(size_t)(((k + dir) % n + n) % n)];
}

Shelf chip_for(const Shelf& shown, const std::vector<InstalledGame>& games, int game) {
    if (game < 0 || game >= (int)games.size() || shown == kShelfAll) return shown;
    return shelf_of(games[(size_t)game].game) == shown ? shown : kShelfAll;
}

List lay_out(const std::vector<InstalledGame>& games, const std::vector<int>& listed, const Shelf& chip) {
    List l;
    std::vector<int> shown;
    for (int i : listed)
        if (chip == kShelfAll || shelf_of(games[(size_t)i].game) == chip) shown.push_back(i);
    bool consoles = false;
    for (int i : shown) consoles = consoles || shelf_of(games[(size_t)i].game) != shelf_of(games[(size_t)shown.front()].game);
    const bool headers = chip == kShelfAll && consoles;
    double y = 0;
    Shelf last;
    for (int i : shown) {
        const Shelf s = shelf_of(games[(size_t)i].game);
        if (headers && s != last) {
            if (!l.rows.empty()) y += kGap; // a little more room before a new console
            l.rows.push_back(Row{true, s, -1, y, kHeaderH});
            y += kHeaderH;
        }
        last = s;
        l.rows.push_back(Row{false, s, i, y, kCartH});
        y += kCartH + kGap;
    }
    l.height = l.rows.empty() ? 0 : l.rows.back().y + l.rows.back().h;
    return l;
}

std::vector<int> games_of(const List& l) {
    std::vector<int> out;
    for (const Row& r : l.rows)
        if (!r.header) out.push_back(r.game);
    return out;
}

int row_of(const List& l, int game) {
    for (size_t k = 0; k < l.rows.size(); k++)
        if (!l.rows[k].header && l.rows[k].game == game) return (int)k;
    return -1;
}

int step(const List& l, int game, int dir) {
    const std::vector<int> g = games_of(l);
    const auto it = std::find(g.begin(), g.end(), game);
    if (it == g.end()) return g.empty() ? -1 : g.front();
    const int at = (int)(it - g.begin()) + (dir < 0 ? -1 : 1);
    return at < 0 || at >= (int)g.size() ? -1 : g[(size_t)at];
}

std::pair<double, double> view_span(const List& l, int game) {
    const int r = row_of(l, game);
    if (r < 0) return {0, 0};
    const Row& row = l.rows[(size_t)r];
    const double top = r > 0 && l.rows[(size_t)r - 1].header ? l.rows[(size_t)r - 1].y : row.y;
    return {top, row.y + row.h};
}

namespace {
char low(char c) { return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c; }
} // namespace

std::string fold_ascii(const std::string& utf8) {
    // Latin-1 letters from U+00C0 to U+00FF, by their second UTF-8 byte (0x80 to 0xBF after 0xC3).
    static const char kC3[] = "AAAAAAACEEEEIIII" "DNOOOOOxOUUUUYTs" "aaaaaaaceeeeiiii" "dnooooo/ouuuuyty";
    std::string out;
    out.reserve(utf8.size());
    for (size_t i = 0; i < utf8.size();) {
        const unsigned char c = (unsigned char)utf8[i];
        if (c < 0x80) {
            out.push_back((char)c);
            i++;
            continue;
        }
        size_t len = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
        if (c == 0xC3 && i + 1 < utf8.size()) {
            const unsigned char d = (unsigned char)utf8[i + 1];
            if (d >= 0x80 && d <= 0xBF) out.push_back(kC3[d - 0x80]);
        }
        // Any other letter outside ASCII is left out.
        i += std::min(len, utf8.size() - i);
    }
    return out;
}

int jump_to(const List& l, const std::vector<std::string>& names, const std::string& prefix, int from, bool again) {
    const std::vector<int> g = games_of(l);
    if (prefix.empty() || g.empty()) return -1;
    const int n = (int)g.size();
    int start = -1;
    for (int k = 0; k < n; k++)
        if (g[(size_t)k] == from) start = k;
    // `from` not in the list: the search starts at the first game, which counts.
    const bool skip_from = again && start >= 0;
    if (start < 0) start = 0;
    for (int k = skip_from ? 1 : 0; k <= n; k++) {
        const int game = g[(size_t)((start + k) % n)];
        if (game < 0 || game >= (int)names.size()) continue;
        const std::string& name = names[(size_t)game];
        if (name.size() < prefix.size()) continue;
        bool ok = true;
        for (size_t c = 0; c < prefix.size() && ok; c++) ok = low(name[c]) == low(prefix[c]);
        if (ok) return game;
    }
    return -1;
}

MoveReport move_report(bool ok, const SavesMove& move, int most) {
    MoveReport r;
    auto name = [](const std::filesystem::path& p) { return platform::path_utf8(p.filename()); };
    if (!ok) {
        r.said = move.busy ? MoveSaid::Busy : move.undone() ? MoveSaid::NotMoved : MoveSaid::NotUndone;
        if (r.said != MoveSaid::NotUndone) return r;
        // The player's own files under another name first.
        for (const SavesMove::Renamed& f : move.still_renamed) r.rows.push_back({name(f.file), name(f.was)});
        for (const auto& f : move.copies_left) r.rows.push_back({name(f), {}});
        if ((int)r.rows.size() > most) {
            r.more = (int)r.rows.size() - (most - 1);
            r.rows.resize((size_t)(most - 1));
        }
        return r;
    }
    r.said = move.same_folder ? MoveSaid::SameFolder : MoveSaid::Moved;
    for (const auto& f : move.backups) r.rows.push_back({name(f), {}});
    r.old_left = (int)move.left_behind.size();
    return r;
}

} // namespace pv::app::savespage
