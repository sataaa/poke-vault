#include "Catalogue.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <set>
#include <mutex>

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

const std::vector<Runtime>& supported_runtimes() {
    static const std::vector<Runtime> kRuntimes = {
        {"gb", "gambatte"}, {"gba", "mgba"}, {"n64", "mupen64plus_next"}, {"gc", "dolphin"}, {"mini", "pokemini"},
        {"nds", "melondsds"}};
    return kRuntimes;
}

bool supported_runtime(const std::string& system, const std::string& core) {
    for (const Runtime& r : supported_runtimes())
        if (system == r.system && core == r.core) return true;
    return false;
}

const std::vector<std::string>& save_layouts() {
    static const std::vector<std::string> kLayouts = {"gen1",     "goldsilver", "crystal",  "stadium", "n64flash", "rubysapphire",
                                                      "emerald",  "fireredleafgreen", "gamecube", "battery", "tcg", "none",
                                                      "diamondpearl", "platinum", "heartgoldsoulsilver", "blackwhite", "black2white2"};
    return kLayouts;
}

bool known_save_layout(const std::string& key) {
    const auto& all = save_layouts();
    return std::find(all.begin(), all.end(), key) != all.end();
}

namespace {

bool system_known(const std::string& system) {
    for (const Runtime& r : supported_runtimes())
        if (system == r.system) return true;
    return false;
}

// Two disc entries name one disc: the same game ID, and the same revision or either one any.
bool same_disc(const AcceptedDisc& a, const AcceptedDisc& b) {
    return a.disc_id == b.disc_id && (a.revision < 0 || b.revision < 0 || a.revision == b.revision);
}

// Why an entry may not reach the shelf, given the entries kept before it; empty when it may.
std::string entry_problem(const Json& g, const CatalogGame& c, const std::vector<CatalogGame>& kept, const std::string& malformed) {
    if (c.id.empty()) return "it has no id";
    if (!valid_game_id(c.id)) return "its id is not lower-case letters and digits (at most 24)";
    for (const CatalogGame& k : kept)
        if (k.id == c.id) return "an earlier entry has the same id";
    if (!malformed.empty()) return malformed;
    if (!g["system"].is_string() && !g["platform"].is_string()) return "it has no system";
    if (!system_known(c.platform)) return "no runtime plays the system '" + c.platform + "'";
    if (!supported_runtime(c.platform, c.core)) return "no runtime plays the system '" + c.platform + "' on the core '" + c.core + "'";
    if (c.save_layout.empty()) return "it has no save layout";
    if (!known_save_layout(c.save_layout)) return "the save layout '" + c.save_layout + "' is unknown";
    if (c.accepted.empty() && c.discs.empty()) return "it accepts no dump and no disc";
    for (const CatalogGame& k : kept) {
        for (const AcceptedRom& r : c.accepted)
            for (const AcceptedRom& o : k.accepted)
                if (r.rom_sha1 == o.rom_sha1) return "the dump " + r.rom_sha1 + " is already " + k.id + "'s";
        for (const AcceptedDisc& d : c.discs)
            for (const AcceptedDisc& o : k.discs)
                if (same_disc(d, o)) return "the disc " + d.disc_id + " is already " + k.id + "'s";
    }
    return "";
}

} // namespace

const char* not_game_reason_key(NotGameReason r) { return r == NotGameReason::NeedsVoiceUnit ? "voice" : "event"; }

NotGameReason not_game_reason_from(const std::string& key) {
    return key == "voice" ? NotGameReason::NeedsVoiceUnit : NotGameReason::EventCart;
}

std::vector<NotGame> parse_not_games(const std::string& text) {
    std::vector<NotGame> out;
    std::string perr;
    const Json j = Json::parse(text, &perr);
    if (!perr.empty()) return out;
    for (const Json& n : j["notGames"].items()) {
        NotGame g;
        g.label = n["label"].as_string("");
        const std::string reason = n["reason"].as_string("");
        if (reason != "event" && reason != "voice") continue;
        g.reason = not_game_reason_from(reason);
        g.rom_size = (uint64_t)n["romSize"].as_number(0);
        g.rom_sha1 = n["romSha1"].as_string("");
        for (char& ch : g.rom_sha1) ch = (char)std::tolower((unsigned char)ch);
        g.system = n["system"].as_string("");
        g.header = n["header"].as_string("");
        bool sha_ok = g.rom_sha1.size() == 40;
        for (char ch : g.rom_sha1) sha_ok = sha_ok && std::isxdigit((unsigned char)ch);
        if (!sha_ok) g.rom_sha1.clear();
        if (g.rom_sha1.empty() && (g.system.empty() || g.header.empty())) continue;
        out.push_back(std::move(g));
    }
    return out;
}

bool dump_has_achievements(const InstalledGame& g) {
    if (g.game.gamecube()) return g.ra_state() != DiscRa::NotAccepted;
    if (g.source.sha1.empty()) return true;
    std::string sha1 = g.source.sha1;
    for (char& ch : sha1) ch = (char)std::tolower((unsigned char)ch);
    for (const AcceptedRom& a : g.game.accepted)
        if (a.rom_sha1 == sha1) return !a.rom_md5.empty();
    return true;
}

CatalogueRead read_catalogue(const std::string& text, std::string* err) {
    CatalogueRead read;
    std::vector<CatalogGame>& out = read.games;
    std::string perr;
    Json j = Json::parse(text, &perr);
    if (!perr.empty()) {
        if (err) *err = "games.json: " + perr;
        return read;
    }
    const Json& games = j["games"];
    if (!games.is_array()) {
        if (err) *err = "games.json: no \"games\" array";
        return read;
    }
    int place = 0;
    std::vector<LeftOutGame> cable_notes; // the entry's, kept only when it reaches the shelf
    for (const Json& g : games.items()) {
        place++;
        CatalogGame c;
        std::string malformed; // the first dump or disc row that is no hash or disc ID
        auto hex = [](const std::string& h, size_t n) {
            if (h.size() != n) return false;
            for (char ch : h)
                if (!std::isxdigit((unsigned char)ch)) return false;
            return true;
        };
        c.id = g["id"].as_string("");
        c.title = g["title"].as_string(c.id);
        c.short_name = g["short"].as_string("");
        c.platform = g["system"].as_string(g["platform"].as_string(""));
        c.core = g["core"].as_string("");
        c.save_layout = g["save"].as_string("");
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
            if (hex(r.rom_sha1, 40)) c.accepted.push_back(std::move(r));
            else if (malformed.empty()) malformed = "the dump '" + r.label + "' has no valid SHA-1 (40 hex digits): '" + r.rom_sha1 + "'";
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
            else if (malformed.empty()) malformed = "the disc '" + d.label + "' has no valid disc ID (6 characters): '" + d.disc_id + "'";
        }
        for (const Json& t : g["gbaPortGames"].items())
            if (t.is_string()) c.gba_port_games.push_back(t.as_string());
        for (const Json& t : g["transferPakGames"].items())
            if (t.is_string()) c.transfer_pak_games.push_back(t.as_string());
        c.own_save_size = (uint64_t)g["ownSaveSize"].as_number(0);
        c.header = g["header"].as_string("");
        c.player_patched = g["playerPatched"].is_bool() && g["playerPatched"].as_bool();
        c.super_game_boy = g["superGameBoy"].is_bool() && g["superGameBoy"].as_bool();
        // The cable: a Game Boy cable on a Game Boy game, a Game Boy Advance cable on a Game Boy
        // Advance game. Any other value, or a cable on another system, is none (with a note).
        if (g["cable"].is_string()) {
            const std::string cable = g["cable"].as_string();
            const std::string group = g["cableGroup"].as_string(cable);
            if (cable == "gb" && c.platform == "gb") c.cable = LinkCable::GameBoy;
            else if (cable == "gba" && c.platform == "gba") c.cable = LinkCable::GameBoyAdvance;
            else cable_notes.push_back({c.id, "its cable '" + cable + "' does not fit its system '" + c.platform + "': it has none"});
            if (c.cable != LinkCable::None && !valid_game_id(group)) {
                c.cable = LinkCable::None;
                cable_notes.push_back({c.id, "its cable group '" + group + "' is not a name of letters and digits: it has none"});
            }
            if (c.cable != LinkCable::None) c.cable_group = group;
        } else if (g.has("cable")) {
            cable_notes.push_back({c.id, "its cable is not a name (\"gb\" or \"gba\"): it has none"});
        }
        if (g.has("cableGroup") && !g["cable"].is_string())
            cable_notes.push_back({c.id, "it has a cable group but no cable: the group is not used"});
        const std::string why = entry_problem(g, c, out, malformed);
        if (!why.empty()) {
            read.left_out.push_back({c.id.empty() ? "#" + std::to_string(place) : c.id, why});
            cable_notes.clear();
            continue;
        }
        for (LeftOutGame& n : cable_notes) read.notes.push_back(std::move(n));
        cable_notes.clear();
        out.push_back(std::move(c));
    }
    // A port takes only games that are on the shelf too: a game it names that is missing or was left
    // out is dropped from that port's list, with a note. The entry itself stays (no game of this
    // version needs a port to play).
    for (CatalogGame& c : out)
        for (auto* list : {&c.gba_port_games, &c.transfer_pak_games}) {
            const char* port = list == &c.gba_port_games ? "Game Boy Advance port" : "Transfer Pak";
            for (auto it = list->begin(); it != list->end();) {
                bool found = false;
                for (const CatalogGame& o : out) found = found || o.id == *it;
                if (found) {
                    ++it;
                    continue;
                }
                read.notes.push_back({c.id, std::string("its ") + port + " no longer takes '" + *it + "', which is not in the catalogue"});
                it = list->erase(it);
            }
        }
    // The cable groups whose games also link with a second copy of themselves.
    if (j["cableGroups"].is_object()) {
        for (const auto& [group, v] : j["cableGroups"].members()) {
            if (!(v["selfLink"].is_bool() && v["selfLink"].as_bool())) continue;
            bool used = false;
            for (CatalogGame& c : out) {
                if (c.cable_group != group) continue;
                used = true;
                if (c.cable == LinkCable::GameBoy) c.self_link = true;
                else read.notes.push_back({c.id, "its cable group '" + group + "' links a game with itself only on the Game Boy cable: it does not"});
            }
            if (!used) read.notes.push_back({group, "the cable group '" + group + "' has no game: its selfLink is not used"});
        }
    }
    // Each game's look, with its console's plastic where the game's own is not known.
    const std::vector<ConsoleInfo> consoles = parse_consoles(text);
    const auto looks = parse_looks(text);
    for (CatalogGame& c : out) {
        for (const auto& [id, look] : looks)
            if (id == c.id) c.look = look;
        bool known = false;
        for (const ConsoleInfo& k : consoles) known = known || k.id == shelf_of(c);
        if (!known) read.notes.push_back({c.id, "the console '" + shelf_of(c) + "' has no shelf of its own: drawn as a Game Boy cartridge"});
        const ConsoleInfo con = console_info(consoles, shelf_of(c));
        c.form = con.form;
        if (c.look.shell.empty() && !c.look.disc_face.empty()) c.look.shell = c.look.disc_face;
        if (c.look.shell.empty()) c.look.shell = con.shell, c.look.clear = con.clear;
    }
    if (err) err->clear();
    return read;
}

std::vector<CatalogGame> parse_games_json(const std::string& text, std::string* err) { return read_catalogue(text, err).games; }

namespace {
std::mutex g_cables_mutex;
std::map<std::string, std::pair<LinkCable, std::string>> g_cables; // the cable and its group, by game id
std::set<std::string> g_self_link;                                 // the games that link with a copy of themselves
} // namespace

void use_link_cables(const std::vector<CatalogGame>& games) {
    std::map<std::string, std::pair<LinkCable, std::string>> cables;
    std::set<std::string> self;
    for (const CatalogGame& g : games) {
        if (g.cable != LinkCable::None) cables[g.id] = {g.cable, g.cable_group};
        if (g.cable == LinkCable::GameBoy && g.self_link) self.insert(g.id);
    }
    std::lock_guard<std::mutex> lock(g_cables_mutex);
    g_cables = std::move(cables);
    g_self_link = std::move(self);
}

bool link_self(const std::string& game_id) {
    std::lock_guard<std::mutex> lock(g_cables_mutex);
    return g_self_link.count(game_id) > 0;
}

LinkCable link_cable_of(const std::string& game_id) {
    std::lock_guard<std::mutex> lock(g_cables_mutex);
    const auto it = g_cables.find(game_id);
    return it == g_cables.end() ? LinkCable::None : it->second.first;
}

bool link_partner_exists(const std::string& game_id) {
    std::lock_guard<std::mutex> lock(g_cables_mutex);
    const auto self = g_cables.find(game_id);
    if (self == g_cables.end()) return false;
    for (const auto& [id, cable] : g_cables)
        if (id != game_id && cable == self->second) return true;
    return false;
}

std::string link_group_of(const std::string& game_id) {
    std::lock_guard<std::mutex> lock(g_cables_mutex);
    const auto it = g_cables.find(game_id);
    return it == g_cables.end() ? std::string() : it->second.second;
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

DsBios parse_ds_bios(const std::string& games_json) {
    DsBios b;
    std::string perr;
    const Json j = Json::parse(games_json, &perr);
    if (!perr.empty()) return b;
    auto half = [&](const char* key) {
        BiosDump d;
        d.size = (uint64_t)j["dsBios"][key]["size"].as_number(0);
        d.sha1 = j["dsBios"][key]["sha1"].as_string("");
        for (char& ch : d.sha1) ch = (char)std::tolower((unsigned char)ch);
        return d.known() ? d : BiosDump{};
    };
    b.arm7 = half("arm7");
    b.arm9 = half("arm9");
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

bool valid_game_id(const std::string& id) {
    if (id.empty() || id.size() > 24) return false;
    for (char ch : id)
        if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9'))) return false;
    return true;
}

bool valid_hex_colour(const std::string& s) {
    if (s.size() != 7 || s[0] != '#') return false;
    for (size_t i = 1; i < 7; i++)
        if (!std::isxdigit((unsigned char)s[i])) return false;
    return true;
}

namespace {

// Used when games.json has no "consoles" (an older file): the consoles of this version.
std::vector<ConsoleInfo> builtin_consoles() {
    return {{"gb", "Game Boy", "GB", "gb", "#B9B6BC", false},
            {"gbc", "Game Boy Color", "GBC", "gb", "#3B3842", true},
            {"gba", "Game Boy Advance", "GBA", "gba", "#8C8794", false},
            {"n64", "Nintendo 64", "N64", "n64", "#85858A", false},
            {"gc", "GameCube", "GC", "disc", "#E6E8EC", false}};
}

std::string colour_or_empty(const Json& j) {
    const std::string s = j.as_string("");
    return valid_hex_colour(s) ? s : "";
}

} // namespace

std::vector<ConsoleInfo> parse_consoles(const std::string& text) {
    std::string perr;
    const Json j = Json::parse(text, &perr);
    std::vector<ConsoleInfo> out;
    if (perr.empty())
        for (const Json& c : j["consoles"].items()) {
            ConsoleInfo k;
            k.id = clean_shelf_id(c["id"].as_string(""));
            if (k.id == kShelfAll) continue;
            k.name = c["name"].as_string(k.id);
            k.short_name = c["short"].as_string(k.name);
            k.form = c["form"].as_string("gb");
            k.shell = colour_or_empty(c["shell"]);
            if (k.shell.empty()) k.shell = "#B9B6BC";
            k.clear = c["clear"].is_bool() && c["clear"].as_bool();
            bool seen = false;
            for (const ConsoleInfo& o : out) seen = seen || o.id == k.id;
            if (!seen) out.push_back(std::move(k));
        }
    return out.empty() ? builtin_consoles() : out;
}

std::vector<std::pair<std::string, GameLook>> parse_looks(const std::string& text) {
    std::string perr;
    const Json j = Json::parse(text, &perr);
    std::vector<std::pair<std::string, GameLook>> out;
    if (!perr.empty() || !j["looks"].is_object()) return out;
    for (const auto& [id, l] : j["looks"].members()) {
        GameLook k;
        k.shell = colour_or_empty(l["shell"]);
        k.back = colour_or_empty(l["back"]);
        k.band = colour_or_empty(l["band"]);
        k.clear = l["clear"].is_bool() && l["clear"].as_bool();
        k.release = l["release"].as_string("");
        k.main_series = l["series"].as_string("") == "main";
        // Fractions outside 0..1, a band that runs backwards or a colour that is no colour: dropped.
        auto fraction = [](const Json& v) { return v.is_number() && v.as_number(-1) >= 0 && v.as_number(-1) <= 1; };
        for (const Json& b : l["label"].items()) {
            LookBand band{colour_or_empty(b["colour"]), b["from"].as_number(-1), b["to"].as_number(-1)};
            if (!band.colour.empty() && fraction(b["from"]) && fraction(b["to"]) && band.from < band.to) k.label.push_back(band);
        }
        auto box = [&](const Json& b) {
            LookBox x{colour_or_empty(b["colour"]), b["cx"].as_number(0.5), b["cy"].as_number(0.5), b["w"].as_number(0), b["h"].as_number(0)};
            if (x.colour.empty() || !fraction(b["cx"]) || !fraction(b["cy"]) || !fraction(b["w"]) || !fraction(b["h"])) return LookBox{};
            return x;
        };
        k.title = box(l["title"]);
        k.mascot = box(l["mascot"]);
        k.strip = colour_or_empty(l["strip"]);
        k.disc_face = colour_or_empty(l["disc"]["face"]);
        k.disc_hub = colour_or_empty(l["disc"]["hub"]);
        k.disc_logo = colour_or_empty(l["disc"]["logo"]);
        k.case_colour = colour_or_empty(l["case"]);
        k.name = l["name"].as_string("");
        k.short_name = l["short"].as_string("");
        k.console = l["console"].as_string("");
        k.confidence = l["confidence"].as_string("");
        out.emplace_back(id, std::move(k));
    }
    return out;
}

std::string main_label_colour(const GameLook& look) {
    const LookBand* best = nullptr;
    for (const LookBand& b : look.label)
        if (!best || b.to - b.from > best->to - best->from + 1e-9) best = &b;
    return best ? best->colour : "";
}

namespace {

double channel(double c) { return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }

double hex_luminance(const std::string& h) {
    const auto v = [&](size_t at) { return channel(std::stoi(h.substr(at, 2), nullptr, 16) / 255.0); };
    return 0.2126 * v(1) + 0.7152 * v(3) + 0.0722 * v(5);
}

} // namespace

double colour_contrast(const std::string& a, const std::string& b) {
    if (!valid_hex_colour(a) || !valid_hex_colour(b)) return 1;
    const double la = hex_luminance(a), lb = hex_luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

std::vector<std::string> colours_under_title(const GameLook& look) {
    std::vector<std::string> out;
    const LookBox& t = look.title;
    const double cy = t.colour.empty() ? 0.5 : t.cy, h = t.colour.empty() ? 1 : t.h;
    const double cx = t.colour.empty() ? 0.5 : t.cx, w = t.colour.empty() ? 1 : t.w;
    for (const LookBand& b : look.label)
        if (b.to > cy - h / 4 && b.from < cy + h / 4) out.push_back(b.colour);
    const LookBox& m = look.mascot;
    if (!m.colour.empty() && std::abs(m.cx - cx) < (m.w + w) / 2 && std::abs(m.cy - cy) < (m.h + h) / 2) out.push_back(m.colour);
    return out;
}

TitleInk title_ink(const GameLook& look) {
    std::vector<std::string> under = colours_under_title(look);
    auto worst = [&](const std::string& ink) {
        double c = 21;
        for (const std::string& u : under) c = std::min(c, colour_contrast(ink, u));
        return c;
    };
    auto pick = [&](const std::string& plate) {
        if (!look.title.colour.empty() && worst(look.title.colour) >= 3) return TitleInk{look.title.colour, worst(look.title.colour) < 4.5, plate};
        std::string ink = worst(kLabelInkDark) >= worst(kLabelInkLight) ? kLabelInkDark : kLabelInkLight;
        // Dark letters on a mid-tone label (Red's, Blue's, Gold's) are printed deeper when that
        // reaches 4.5:1, with no edge: a light edge round letters this small blurs them.
        if (ink == kLabelInkDark && worst(ink) < 4.5 && worst(kLabelInkDeep) >= 4.5) ink = kLabelInkDeep;
        return TitleInk{ink, worst(ink) < 4.5, plate};
    };
    TitleInk ink = pick("");
    if (worst(ink.colour) >= 3 || under.empty()) return ink;
    // The band under the middle of the title becomes its plate.
    const double cy = look.title.colour.empty() ? 0.5 : look.title.cy;
    std::string plate = look.label.empty() ? "" : look.label.front().colour;
    for (const LookBand& b : look.label)
        if (cy >= b.from && cy <= b.to) plate = b.colour;
    under = {plate};
    return pick(plate);
}

ConsoleInfo console_info(const std::vector<ConsoleInfo>& consoles, const std::string& id) {
    for (const ConsoleInfo& c : consoles)
        if (c.id == id) return c;
    // A console this version does not know: its id for a name, drawn as a Game Boy cartridge.
    std::string upper = id;
    for (char& ch : upper) ch = (char)std::toupper((unsigned char)ch);
    return ConsoleInfo{id, upper, upper, "gb", "#B9B6BC", false};
}

Shelf shelf_of(const CatalogGame& game) { return clean_shelf_id(game.console.empty() ? game.platform : game.console); }

Shelf clean_shelf_id(const std::string& id) {
    if (id.empty() || id.size() > 24) return kShelfAll;
    for (char ch : id)
        if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_')) return kShelfAll;
    return id;
}

namespace {
// The place of a console on the shelf: its place in `consoles`, else after them as first met.
int console_rank(const std::vector<ConsoleInfo>& consoles, const std::vector<InstalledGame>& games, const Shelf& s) {
    for (size_t k = 0; k < consoles.size(); k++)
        if (consoles[k].id == s) return (int)k;
    std::vector<Shelf> others;
    for (const InstalledGame& g : games) {
        const Shelf o = shelf_of(g.game);
        bool known = false;
        for (const ConsoleInfo& c : consoles) known = known || c.id == o;
        if (!known && std::find(others.begin(), others.end(), o) == others.end()) others.push_back(o);
    }
    const auto it = std::find(others.begin(), others.end(), s);
    return (int)consoles.size() + (int)(it - others.begin());
}
} // namespace

std::vector<Shelf> shelf_tabs(const std::vector<InstalledGame>& games, const std::vector<ConsoleInfo>& consoles) {
    std::vector<std::pair<int, Shelf>> owned;
    for (const InstalledGame& g : games) {
        const Shelf s = shelf_of(g.game);
        bool seen = false;
        for (const auto& o : owned) seen = seen || o.second == s;
        if (!seen) owned.emplace_back(console_rank(consoles, games, s), s);
    }
    if (owned.size() < 2) return {};
    std::stable_sort(owned.begin(), owned.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<Shelf> tabs{kShelfAll};
    for (const auto& o : owned) tabs.push_back(o.second);
    return tabs;
}

Shelf shown_shelf(const Shelf& chosen, const std::vector<Shelf>& tabs) {
    for (const Shelf& s : tabs)
        if (s == chosen) return chosen;
    return kShelfAll;
}

std::vector<int> shelf_games(const std::vector<InstalledGame>& games, const Shelf& shelf, const std::vector<ConsoleInfo>& consoles) {
    struct Key {
        int rank;
        bool side;
        std::string release;
        int index;
    };
    std::vector<Key> keys;
    for (size_t i = 0; i < games.size(); i++) {
        const Shelf s = shelf_of(games[i].game);
        if (shelf != kShelfAll && s != shelf) continue;
        const GameLook& l = games[i].game.look;
        // A game without a release date goes last among its kind.
        keys.push_back(Key{console_rank(consoles, games, s), !l.main_series, l.release.empty() ? "9999" : l.release, (int)i});
    }
    std::stable_sort(keys.begin(), keys.end(), [](const Key& a, const Key& b) {
        if (a.rank != b.rank) return a.rank < b.rank;
        if (a.side != b.side) return !a.side;
        if (a.release != b.release) return a.release < b.release;
        return a.index < b.index;
    });
    std::vector<int> out;
    for (const Key& k : keys) out.push_back(k.index);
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
