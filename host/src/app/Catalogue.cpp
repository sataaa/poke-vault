#include "Catalogue.hpp"

#include <algorithm>
#include <cctype>

#include "../platform/Fs.hpp"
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
        c.exe = g["exe"].as_string("");
        c.rom_file = g["romFile"].as_string("");
        if (c.exe.empty() != c.rom_file.empty()) c.exe.clear(), c.rom_file.clear(); // a build needs both
        for (const Json& a : g["accepted"].items()) {
            AcceptedRom r;
            r.label = a["label"].as_string("");
            r.zip_sha256 = a["zipSha256"].as_string("");
            r.rom_size = (uint64_t)a["romSize"].as_number(0);
            r.rom_sha1 = a["romSha1"].as_string("");
            for (char& ch : r.rom_sha1) ch = (char)std::tolower((unsigned char)ch);
            for (char& ch : r.zip_sha256) ch = (char)std::tolower((unsigned char)ch);
            if (r.rom_sha1.size() == 40) c.accepted.push_back(std::move(r));
        }
        for (const Json& t : g["transferPakGames"].items())
            if (t.is_string()) c.transfer_pak_games.push_back(t.as_string());
        c.own_save_size = (uint64_t)g["ownSaveSize"].as_number(0);
        if (c.id.empty() || c.accepted.empty()) continue;
        out.push_back(std::move(c));
    }
    if (err) err->clear();
    return out;
}

std::map<std::string, std::string> parse_build_info(const std::string& text) {
    std::map<std::string, std::string> kv;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        std::string line = trim(text.substr(pos, nl - pos));
        pos = nl + 1;
        if (line.empty() || line[0] == '#') continue;
        // Split on spaces that start a new "key=" token, so values may not hold spaces
        // but a line may carry several pairs ("vcpkg=... msvc=14.44 spoke=ON").
        size_t i = 0;
        while (i < line.size()) {
            while (i < line.size() && line[i] == ' ') i++;
            size_t end = line.find(' ', i);
            if (end == std::string::npos) end = line.size();
            std::string tok = line.substr(i, end - i);
            size_t eq = tok.find('=');
            if (eq != std::string::npos && eq > 0) kv[tok.substr(0, eq)] = tok.substr(eq + 1);
            i = end;
        }
    }
    return kv;
}

ScanResult scan_install_root(const fs::path& root, const std::vector<CatalogGame>& catalog) {
    ScanResult r;
    std::error_code ec;
    if (!fs::is_directory(root, ec)) return r;
    std::map<std::string, InstalledGame> found;
    for (auto it = fs::directory_iterator(root, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        if (!it->is_directory(ec)) continue;
        std::string name = platform::path_utf8(it->path().filename());
        auto cat = std::find_if(catalog.begin(), catalog.end(), [&](const CatalogGame& g) { return g.id == name; });
        if (cat == catalog.end() || cat->exe.empty()) {
            r.skipped.push_back(name + (cat == catalog.end() ? ": not a game id from games.json" : ": this game has no build"));
            continue;
        }
        fs::path info_path = it->path() / "BUILD-INFO.txt";
        if (!fs::is_regular_file(info_path, ec)) {
            r.skipped.push_back(name + ": no BUILD-INFO.txt");
            continue;
        }
        auto info = parse_build_info(platform::read_text(info_path));
        auto gid = info.find("gameId");
        if (gid == info.end() || gid->second != name) {
            r.skipped.push_back(name + ": BUILD-INFO.txt does not name gameId=" + name);
            continue;
        }
        fs::path exe = it->path() / platform::path_from_utf8(cat->exe);
        if (!fs::is_regular_file(exe, ec)) {
            r.skipped.push_back(name + ": " + cat->exe + " is missing");
            continue;
        }
        // The install step puts the player's ROM next to the exe; without it the game cannot boot.
        fs::path rom = it->path() / platform::path_from_utf8(cat->rom_file);
        if (!fs::is_regular_file(rom, ec)) {
            r.skipped.push_back(name + ": " + cat->rom_file + " is missing (build and install the game again)");
            continue;
        }
        InstalledGame g;
        g.game = *cat;
        g.install_dir = it->path();
        g.exe = exe;
        g.rom = rom;
        g.build_info = std::move(info);
        found[name] = std::move(g);
    }
    for (const CatalogGame& c : catalog) {
        auto f = found.find(c.id);
        if (f != found.end()) {
            r.games.push_back(std::move(f->second));
            found.erase(f); // a duplicate id in the catalogue must not add a moved-from entry
        }
    }
    std::sort(r.skipped.begin(), r.skipped.end());
    return r;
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
