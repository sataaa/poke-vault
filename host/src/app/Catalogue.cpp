#include "Catalogue.hpp"

#include <algorithm>
#include <cctype>

#include "Json.hpp"

namespace pv::app {

namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') a++;
    while (b > a && (unsigned char)s[b - 1] <= ' ') b--;
    return s.substr(a, b - a);
}

} // namespace

std::vector<CatalogGame> parse_games_json(const std::string& text, std::string* err) {
    std::vector<CatalogGame> out;
    std::string perr;
    Json j = Json::parse(text, &perr);
    if (!perr.empty()) {
        if (err) *err = "games.json: " + perr;
        return out;
    }
    const Json& games = j["games"];
    if (!games.is_array()) {
        if (err) *err = "games.json: no \"games\" array";
        return out;
    }
    for (const Json& g : games.items()) {
        CatalogGame c;
        c.id = g["id"].as_string();
        c.title = g["title"].as_string(c.id);
        c.platform = g["system"].as_string(g["platform"].as_string("gb"));
        c.core = g["core"].as_string("");
        c.console = g["console"].as_string("");
        for (const Json& a : g["accepted"].items()) {
            AcceptedRom r;
            r.label = a["label"].as_string("");
            r.zip_sha256 = a["zipSha256"].as_string("");
            r.rom_size = (uint64_t)a["romSize"].as_number(0);
            r.rom_sha1 = a["romSha1"].as_string("");
            for (char& ch : r.rom_sha1) ch = (char)std::tolower((unsigned char)ch);
            r.rom_md5 = a["romMd5"].as_string("");
            for (char& ch : r.rom_md5) ch = (char)std::tolower((unsigned char)ch);
            if (r.rom_md5.size() != 32) r.rom_md5.clear();
            for (char& ch : r.zip_sha256) ch = (char)std::tolower((unsigned char)ch);
            if (r.rom_sha1.size() == 40) c.accepted.push_back(std::move(r));
        }
        for (const Json& a : g["discs"].items()) {
            AcceptedDisc d;
            d.label = a["label"].as_string("");
            d.disc_id = a["discId"].as_string("");
            d.revision = a["revision"].is_number() ? a["revision"].as_int(-1) : -1;
            d.ra_hash = a["raHash"].as_string("");
            for (char& ch : d.ra_hash) ch = (char)std::tolower((unsigned char)ch);
            if (d.ra_hash.size() != 32) d.ra_hash.clear();
            d.ra_game = a["raGame"].as_int(0);
            if (d.disc_id.size() == 6) c.discs.push_back(std::move(d));
        }
        for (const Json& t : g["gbaPortGames"].items())
            if (t.is_string()) c.gba_port_games.push_back(t.as_string());
        for (const Json& t : g["transferPakGames"].items())
            if (t.is_string()) c.transfer_pak_games.push_back(t.as_string());
        c.own_save_size = (uint64_t)g["ownSaveSize"].as_number(0);
        c.super_game_boy = g["superGameBoy"].is_bool() && g["superGameBoy"].as_bool();
        if (c.id.empty() || (c.accepted.empty() && c.discs.empty())) continue;
        out.push_back(std::move(c));
    }
    if (err) err->clear();
    return out;
}

GbaBios parse_gba_bios(const std::string& games_json) {
    GbaBios b;
    std::string perr;
    const Json j = Json::parse(games_json, &perr);
    if (!perr.empty()) return b;
    b.size = (uint64_t)j["gbaBios"]["size"].as_number(0);
    b.sha1 = j["gbaBios"]["sha1"].as_string("");
    for (char& ch : b.sha1) ch = (char)std::tolower((unsigned char)ch);
    if (b.sha1.size() != 40) b = GbaBios{};
    return b;
}

const CatalogGame* game_by_disc(const std::vector<CatalogGame>& catalog, const std::string& disc_id, int revision,
                                const AcceptedDisc** disc) {
    // The game ID decides the game; the revision only picks the closest entry (achievements follow the hash).
    for (int pass = 0; pass < 2; pass++)
        for (const CatalogGame& g : catalog)
            for (const AcceptedDisc& d : g.discs)
                if (d.disc_id == disc_id && (pass == 1 || d.revision < 0 || d.revision == revision)) {
                    if (disc) *disc = &d;
                    return &g;
                }
    return nullptr;
}

DiscRa disc_ra_state(const CatalogGame& game, const std::string& ra_hash) {
    if (ra_hash.empty()) return DiscRa::Unknown;
    return disc_ra_accepted(game, ra_hash) ? DiscRa::Accepted : DiscRa::NotAccepted;
}

bool disc_ra_accepted(const CatalogGame& game, const std::string& ra_hash) {
    if (ra_hash.empty()) return false;
    for (const AcceptedDisc& d : game.discs)
        if (d.ra_hash == ra_hash) return true;
    return false;
}

namespace {
constexpr const char* kShelfIds[kShelfCount] = {"all", "gb", "gbc", "gba", "n64", "gc"};
} // namespace

Shelf shelf_of(const CatalogGame& game) {
    const Shelf s = shelf_from_id(game.console.empty() ? game.platform : game.console);
    return s == Shelf::All ? Shelf::GameBoy : s; // a system without a shelf of its own: with the Game Boy
}

const char* shelf_id(Shelf s) {
    const int i = (int)s;
    return i >= 0 && i < kShelfCount ? kShelfIds[i] : kShelfIds[0];
}

Shelf shelf_from_id(const std::string& id) {
    for (int i = 0; i < kShelfCount; i++)
        if (id == kShelfIds[i]) return (Shelf)i;
    return Shelf::All;
}

std::vector<Shelf> shelf_tabs(const std::vector<InstalledGame>& games) {
    bool owned[kShelfCount] = {};
    int consoles = 0;
    for (const InstalledGame& g : games) {
        const int s = (int)shelf_of(g.game);
        if (!owned[s]) owned[s] = true, consoles++;
    }
    if (consoles < 2) return {};
    std::vector<Shelf> tabs{Shelf::All};
    for (int i = 1; i < kShelfCount; i++)
        if (owned[i]) tabs.push_back((Shelf)i);
    return tabs;
}

Shelf shown_shelf(Shelf chosen, const std::vector<Shelf>& tabs) {
    for (Shelf s : tabs)
        if (s == chosen) return chosen;
    return Shelf::All;
}

std::vector<int> shelf_games(const std::vector<InstalledGame>& games, Shelf shelf) {
    std::vector<int> out;
    for (size_t i = 0; i < games.size(); i++)
        if (shelf == Shelf::All || shelf_of(games[i].game) == shelf) out.push_back((int)i);
    return out;
}

CartLabel cart_label(const std::string& title) {
    std::string t = title;
    size_t colon = t.find(':');
    if (colon != std::string::npos) t = trim(t.substr(0, colon));
    size_t sp = t.find(' ');
    if (sp == std::string::npos) return {"", t};
    std::string first = t.substr(0, sp);
    std::string rest = trim(t.substr(sp + 1));
    const std::string suffix = " Version";
    if (rest.size() > suffix.size() && rest.compare(rest.size() - suffix.size(), suffix.size(), suffix) == 0)
        rest = rest.substr(0, rest.size() - suffix.size());
    return {first, rest};
}

} // namespace pv::app
