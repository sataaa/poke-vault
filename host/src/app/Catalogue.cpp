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
        for (const Json& t : g["transferPakGames"].items())
            if (t.is_string()) c.transfer_pak_games.push_back(t.as_string());
        c.own_save_size = (uint64_t)g["ownSaveSize"].as_number(0);
        c.super_game_boy = g["superGameBoy"].is_bool() && g["superGameBoy"].as_bool();
        if (c.id.empty() || c.accepted.empty()) continue;
        out.push_back(std::move(c));
    }
    if (err) err->clear();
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
