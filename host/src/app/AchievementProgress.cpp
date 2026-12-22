#include "AchievementProgress.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <random>
#include <set>
#include <thread>

#include "Json.hpp"
#include "../platform/Fs.hpp"
#include "../platform/Sha256.hpp"

namespace pv::app::cheevos {

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

// A whole number the service sent (ids, points, flags), also as a string of digits; `def` else.
uint32_t whole(const Json& j, uint32_t def = 0) {
    double v = -1;
    if (j.is_number()) v = j.as_number();
    else if (j.is_string()) {
        const std::string& s = j.as_string();
        if (s.empty() || s.size() > 10 || !std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; })) return def;
        v = std::stod(s);
    }
    if (!(v >= 0) || v > 4294967295.0 || v != (double)(uint32_t)v) return def;
    return (uint32_t)v;
}

std::string http(int status) { return "HTTP " + std::to_string(status); }

// An answer that says Success: false. Refused when it names the saved sign-in.
FetchResult failure_of(int status, const Json& j, std::string* detail) {
    const std::string code = j["Code"].as_string("");
    if (detail) *detail = http(status) + ", code '" + one_line(code, 40) + "': " + one_line(j["Error"].as_string(""), 200);
    if (code == "invalid_credentials" || code == "expired_token") return FetchResult::Refused;
    return FetchResult::Server;
}

// The body of a request with the account: r=<what>&u=<user>&t=<token>, then `rest` (plain).
std::string account_form(const char* what, const Account& a, const std::string& rest) {
    std::string out;
    out.reserve(16 + std::char_traits<char>::length(what) + 3 * (a.user.size() + a.token.size()) + rest.size());
    out += "r=";
    out += what;
    out += "&u=";
    append_form_value(out, a.user);
    out += "&t=";
    append_form_value(out, a.token);
    out += rest;
    return out;
}

// HTTP 401: the saved sign-in was not accepted, whatever the body says (its code, if any, is noted).
bool refused_status(int status, const std::string& body, std::string* detail) {
    if (status != 401) return false;
    std::string err;
    const Json j = Json::parse(body, &err);
    if (err.empty() && j.is_object() && j["Code"].is_string()) failure_of(status, j, detail);
    else if (detail) *detail = http(status) + ": the saved sign-in was not accepted";
    return true;
}

// Unicode controls that would change how a line reads: bidirectional marks and isolates.
bool bidi_control(uint32_t cp) {
    return cp == 0x061C || cp == 0x200E || cp == 0x200F || (cp >= 0x202A && cp <= 0x202E) || (cp >= 0x2066 && cp <= 0x2069);
}

// The hardcore state a log line states, if any.
int hardcore_said(const std::string& line) {
    const std::string l = lower(line);
    if (l.find("hardcore enabled") != std::string::npos || l.find("hardcore active") != std::string::npos) {
        if (l.find("hardcore not active") != std::string::npos) return 0;
        return 1;
    }
    if (l.find("hardcore disabled") != std::string::npos || l.find("hardcore not active") != std::string::npos ||
        l.find("pausing hardcore") != std::string::npos || l.find("disabling hardcore") != std::string::npos)
        return 0;
    return -1;
}

std::string random_hex(size_t bytes) {
    std::random_device rd;
    static const char* hex = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < bytes; i++) {
        const unsigned b = rd() & 0xFF;
        s += hex[b >> 4];
        s += hex[b & 15];
    }
    return s;
}

std::string account_hash(const std::string& salt, const std::string& user) {
    const std::string text = salt + ":" + lower(user);
    return platform::sha256_hex(text.data(), text.size());
}

} // namespace

std::string one_line(const std::string& s, size_t max) {
    std::string out;
    size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = (unsigned char)s[i];
        size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        uint32_t cp = n == 1 ? c : n == 2 ? (c & 0x1F) : n == 3 ? (c & 0x0F) : (c & 0x07);
        bool ok = n != 0 && i + n <= s.size();
        for (size_t k = 1; ok && k < n; k++) {
            const unsigned char d = (unsigned char)s[i + k];
            if ((d >> 6) != 2) ok = false;
            else cp = (cp << 6) | (d & 0x3F);
        }
        std::string piece;
        if (!ok) {
            piece = "?";
            n = 1;
        } else if (cp < 0x20 || cp == 0x7F || (cp >= 0x80 && cp <= 0x9F) || bidi_control(cp)) {
            piece = " ";
        } else {
            piece = s.substr(i, n);
        }
        if (out.size() + piece.size() > max) break; // never half a character
        out += piece;
        i += n;
    }
    return out;
}

// --- while a game runs ---------------------------------------------------------------------

std::vector<Unlock> unlocks_in_log(const std::string& text, bool* hardcore) {
    static const std::string mark = "[RCHEEVOS] Awarding achievement ";
    std::vector<Unlock> out;
    bool hc = hardcore ? *hardcore : false;
    size_t start = 0;
    while (start < text.size()) {
        size_t eol = text.find('\n', start);
        if (eol == std::string::npos) eol = text.size();
        const std::string line = text.substr(start, eol - start);
        start = eol + 1;
        if (line.find("[RCHEEVOS]") == std::string::npos) continue;
        const size_t at = line.find(mark);
        if (at == std::string::npos) {
            const int said = hardcore_said(line);
            if (said >= 0) hc = said == 1;
            continue;
        }
        size_t i = at + mark.size();
        uint64_t id = 0;
        size_t digits = 0;
        while (i < line.size() && line[i] >= '0' && line[i] <= '9' && digits < 10) id = id * 10 + (uint64_t)(line[i++] - '0'), digits++;
        if (digits == 0 || id == 0 || id > 0xFFFFFFFFu || line.compare(i, 2, ": ") != 0) continue;
        std::string title = line.substr(i + 2);
        while (!title.empty() && (title.back() == '\r' || title.back() == ' ')) title.pop_back();
        out.push_back({(uint32_t)id, one_line(title, 200), hc});
    }
    if (hardcore) *hardcore = hc;
    return out;
}

GameLoaded game_loaded_in_log(const std::string& text) {
    static const std::string mark = "[RCHEEVOS] Game ";
    GameLoaded out;
    size_t start = 0;
    while (start < text.size()) {
        size_t eol = text.find('\n', start);
        if (eol == std::string::npos) eol = text.size();
        const std::string line = text.substr(start, eol - start);
        start = eol + 1;
        const size_t at = line.find(mark);
        if (at == std::string::npos) continue;
        size_t i = at + mark.size();
        uint64_t id = 0;
        size_t digits = 0;
        while (i < line.size() && line[i] >= '0' && line[i] <= '9' && digits < 10) id = id * 10 + (uint64_t)(line[i++] - '0'), digits++;
        if (digits == 0 || id == 0 || id > 0xFFFFFFFFu || line.compare(i, 9, " loaded, ") != 0) continue;
        out.ra_id = (uint32_t)id;
        out.hardcore = hardcore_said(line.substr(i)) == 1;
        break; // the first one counts (as across chunks)
    }
    return out;
}

std::string LogTail::read_new(const fs::path& file, bool last) {
    static constexpr size_t kHead = 64, kLineMax = 1u << 16;
    std::ifstream in(file, std::ios::binary);
    if (!in) return {};
    in.seekg(0, std::ios::end);
    const std::streamoff size = in.tellg();
    if (size < 0) return {};
    // A new log: shorter than what was read, or beginning with other bytes.
    std::string head(std::min<size_t>(kHead, (size_t)size), '\0');
    in.seekg(0);
    in.read(head.data(), (std::streamsize)head.size());
    head.resize((size_t)in.gcount());
    const bool other = (uint64_t)size < m_offset || head.compare(0, m_head.size(), m_head) != 0 || head.size() < m_head.size();
    if (other) {
        m_offset = 0;
        m_partial.clear();
        m_skip = false;
    }
    m_head = head;
    const uint64_t want = std::min<uint64_t>((uint64_t)size - m_offset, 1u << 20);
    std::string piece((size_t)want, '\0');
    if (want > 0) {
        in.clear();
        in.seekg((std::streamoff)m_offset);
        in.read(piece.data(), (std::streamsize)want);
        piece.resize((size_t)in.gcount());
    }
    m_offset += piece.size();
    if (m_skip) { // the rest of an over-long line
        const size_t nl = piece.find('\n');
        if (nl == std::string::npos) return {};
        piece.erase(0, nl + 1);
        m_skip = false;
    }
    m_partial += piece;
    const size_t cut = m_partial.rfind('\n');
    std::string lines;
    if (cut != std::string::npos) {
        lines = m_partial.substr(0, cut + 1);
        m_partial.erase(0, cut + 1);
    }
    if (m_partial.size() > kLineMax) { // no line is that long: dropped up to its end
        m_partial.clear();
        m_skip = true;
    }
    // The writer has ended and everything is read: its last line, even without a newline.
    if (last && m_offset == (uint64_t)size && !m_partial.empty() && !m_skip) {
        lines += m_partial + "\n";
        m_partial.clear();
    }
    return lines;
}

// --- the service's lists -------------------------------------------------------------------

AchType ach_type_of(const std::string& s) {
    const std::string l = lower(s);
    if (l == "progression") return AchType::Progression;
    if (l == "win_condition" || l == "win") return AchType::Win;
    if (l == "missable") return AchType::Missable;
    return AchType::Standard;
}

const char* ach_type_name(AchType t) {
    switch (t) {
    case AchType::Progression: return "progression";
    case AchType::Win: return "win_condition";
    case AchType::Missable: return "missable";
    default: return "";
    }
}

std::string set_ids_hash(const std::vector<Achievement>& list) {
    std::string text;
    for (const Achievement& a : list) text += std::to_string(a.id) + ",";
    return platform::sha256_hex(text.data(), text.size()).substr(0, 16);
}

int GameProgress::unlocked() const {
    int n = 0;
    for (const Achievement& a : achievements) n += a.unlocked ? 1 : 0;
    return n;
}

int GameProgress::unlocked_hardcore() const {
    int n = 0;
    for (const Achievement& a : achievements) n += a.hardcore ? 1 : 0;
    return n;
}

uint32_t GameProgress::points() const {
    uint32_t n = 0;
    for (const Achievement& a : achievements) n += a.points;
    return n;
}

uint32_t GameProgress::points_unlocked() const {
    uint32_t n = 0;
    for (const Achievement& a : achievements) n += a.unlocked ? a.points : 0;
    return n;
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

int Subset::unlocked() const {
    int n = 0;
    for (const Achievement& a : achievements) n += a.unlocked ? 1 : 0;
    return n;
}

int Subset::unlocked_hardcore() const {
    int n = 0;
    for (const Achievement& a : achievements) n += a.hardcore ? 1 : 0;
    return n;
}

uint32_t Subset::points() const {
    uint32_t n = 0;
    for (const Achievement& a : achievements) n += a.points;
    return n;
}

uint32_t Subset::points_unlocked() const {
    uint32_t n = 0;
    for (const Achievement& a : achievements) n += a.unlocked ? a.points : 0;
    return n;
}

const Subset* subset_of(const GameProgress& g, uint32_t id) {
    for (const Subset& s : g.subsets)
        for (const Achievement& a : s.achievements)
            if (a.id == id) return &s;
    return nullptr;
}

Achievement* find_achievement(GameProgress& g, uint32_t id) {
    for (Achievement& a : g.achievements)
        if (a.id == id) return &a;
    for (Subset& s : g.subsets)
        for (Achievement& a : s.achievements)
            if (a.id == id) return &a;
    return nullptr;
}

const Achievement* find_achievement(const GameProgress& g, uint32_t id) { return find_achievement(const_cast<GameProgress&>(g), id); }

const char* subset_kind_word(const std::string& type) {
    const std::string t = lower(type);
    if (t == "bonus") return "Bonus";
    if (t == "challenge") return "Challenge";
    if (t == "specialty") return "Specialty";
    if (t == "exclusive") return "Exclusive";
    return "Subset";
}

bool mark_seen(GameProgress& g) {
    bool changed = false;
    for (Achievement& a : g.achievements)
        if (a.is_new) a.is_new = false, changed = true;
    for (Subset& s : g.subsets)
        for (Achievement& a : s.achievements)
            if (a.is_new) a.is_new = false, changed = true;
    if (g.set_added > 0) g.set_added = 0, changed = true;
    return changed;
}

int forget_set_day(std::vector<GameProgress>& held, uint32_t ra_id) {
    int n = 0;
    for (GameProgress& g : held)
        if ((ra_id == 0 || g.ra_id == ra_id) && !g.set_fetched.empty()) g.set_fetched.clear(), n++;
    return n;
}

std::optional<uint32_t> sets_changed_by(const std::string& url) {
    if (url == kSettingsPageUrl) return 0u;
    const std::string game = "https://retroachievements.org/game/";
    if (url.rfind(game, 0) != 0 || url.size() == game.size()) return std::nullopt;
    uint32_t id = 0;
    for (size_t i = game.size(); i < url.size(); i++) {
        if (url[i] < '0' || url[i] > '9' || id > 400000000u) return std::nullopt;
        id = id * 10 + (uint32_t)(url[i] - '0');
    }
    if (id == 0) return std::nullopt;
    return id;
}

SubsetTotals subset_totals(const GameProgress& g) {
    SubsetTotals t;
    for (const Subset& s : g.subsets) {
        if (s.achievements.empty()) continue;
        t.sets++;
        t.unlocked += s.unlocked();
        t.total += (int)s.achievements.size();
        t.points_unlocked += s.points_unlocked();
        t.points += s.points();
    }
    return t;
}

const char* ribbon_name(Ribbon r) {
    switch (r) {
    case Ribbon::Beaten: return "beaten";
    case Ribbon::Completed: return "completed";
    case Ribbon::Mastered: return "mastered";
    default: return "";
    }
}

Ribbon ribbon_from_name(const std::string& s) {
    if (s == "beaten") return Ribbon::Beaten;
    if (s == "completed") return Ribbon::Completed;
    if (s == "mastered") return Ribbon::Mastered;
    return Ribbon::None;
}

std::vector<GameAsk> progress_asks(const std::vector<InstalledGame>& games, std::vector<std::string>* skipped) {
    std::vector<GameAsk> asks;
    for (const InstalledGame& g : games) {
        if (std::any_of(asks.begin(), asks.end(), [&](const GameAsk& a) { return a.game == g.game.id; })) continue;
        const std::string sha1 = lower(g.source.sha1);
        std::string md5;
        for (const AcceptedRom& a : g.game.accepted)
            if (!a.rom_md5.empty() && lower(a.rom_sha1) == sha1 && !sha1.empty()) md5 = a.rom_md5;
        // A GameCube disc goes by the hash RetroAchievements knows it by.
        if (md5.empty() && g.ra_accepted()) md5 = lower(g.ra_hash);
        if (md5.empty()) {
            if (skipped && std::find(skipped->begin(), skipped->end(), g.game.id) == skipped->end()) skipped->push_back(g.game.id);
            continue;
        }
        asks.push_back({g.game.id, md5});
    }
    return asks;
}

std::string sets_form(const Account& a, const std::string& md5) {
    // f=3: published achievements only.
    return account_form("achievementsets", a, "&m=" + url_encode(md5) + "&f=3");
}

std::string unlocks_form(const Account& a, uint32_t ra_id, bool hardcore) {
    return account_form("unlocks", a, "&g=" + std::to_string(ra_id) + "&h=" + (hardcore ? "1" : "0"));
}

std::string start_session_form(const Account& a, uint32_t ra_id, bool hardcore, const std::string& md5) {
    std::string rest = "&g=" + std::to_string(ra_id) + "&h=" + (hardcore ? "1" : "0");
    if (!md5.empty()) rest += "&m=" + url_encode(md5);
    return account_form("startsession", a, rest);
}

FetchResult fetch_result_of(const platform::HttpReply& h, std::string* detail) {
    if (detail) *detail = h.detail;
    if (h.result == platform::HttpResult::Cancelled) return FetchResult::Cancelled;
    if (h.status == 429) {
        if (detail) *detail = "HTTP 429: the service asked to slow down";
        return FetchResult::Busy;
    }
    if (h.too_long) return FetchResult::TooLong;
    if (h.secure_failure) return FetchResult::Secure;
    if (h.result == platform::HttpResult::Offline || h.result == platform::HttpResult::Unsupported) return FetchResult::Offline;
    if (h.status == 0) return FetchResult::Server; // refused before sending, or no status
    return FetchResult::Ok;                          // the body decides
}

FetchResult read_sets_reply(int status, const std::string& body, GameProgress& g, std::string* detail) {
    if (refused_status(status, body, detail)) return FetchResult::Refused;
    std::string err;
    const Json j = Json::parse(body, &err);
    if (!err.empty() || !j.is_object() || !j["Success"].is_bool()) {
        if (detail) *detail = http(status) + ", " + std::to_string(body.size()) + " bytes that are not the expected answer";
        return status == 200 ? FetchResult::Malformed : FetchResult::Server;
    }
    if (!j["Success"].as_bool()) {
        if (j["Code"].as_string("") == "not_found" || status == 404) { // no set for this ROM
            g.ra_id = 0;
            g.achievements.clear();
            g.unlocks_known = true;
            if (detail) *detail = http(status) + ": no set for this ROM";
            return FetchResult::Ok;
        }
        return failure_of(status, j, detail);
    }
    const uint32_t id = whole(j["GameId"]);
    if (id == 0 || !j["Sets"].is_array()) {
        if (detail) *detail = http(status) + ": no game id or no sets";
        return FetchResult::Malformed;
    }
    g.ra_id = id;
    g.title = one_line(j["Title"].as_string(""), 200);
    g.achievements.clear();
    g.subsets.clear();
    g.subsets_known = true;
    g.unlocks_known = false;
    std::set<uint32_t> seen;
    // The published achievements of one set (each id once across every set).
    auto read_list = [&](const Json& set) {
        std::vector<Achievement> list;
        for (const Json& a : set["Achievements"].items()) {
            const uint32_t aid = whole(a["ID"]);
            if (aid == 0 || aid == kClientWarningId || whole(a["Flags"]) != kFlagPublished || !seen.insert(aid).second) continue;
            Achievement x;
            x.id = aid;
            x.title = one_line(a["Title"].as_string(""), 200);
            x.description = one_line(a["Description"].as_string(""), 400);
            x.points = whole(a["Points"]);
            x.type = ach_type_of(a["Type"].as_string(""));
            // The badge's name is its picture's key: digits (and "_lock"-free); anything else is dropped.
            const std::string badge = a["BadgeName"].is_number() ? std::to_string(whole(a["BadgeName"])) : a["BadgeName"].as_string("");
            if (!badge.empty() && badge.size() <= 32 &&
                std::all_of(badge.begin(), badge.end(), [](char c) { return std::isalnum((unsigned char)c) || c == '_' || c == '-'; }))
                x.badge = badge;
            const std::string url = a["BadgeURL"].as_string("");
            if (url.size() <= 300 && (url.rfind("https://", 0) == 0 || url.rfind("http://127.0.0.1:", 0) == 0) &&
                url.find_first_of(" \"\\<>") == std::string::npos)
                x.badge_url = url;
            auto pct = [](const Json& v) { return v.is_number() && v.as_number() >= 0 && v.as_number() <= 100 ? v.as_number() : -1.0; };
            x.rarity = pct(a["Rarity"]);
            x.rarity_hc = pct(a["RarityHardcore"]);
            list.push_back(std::move(x));
        }
        return list;
    };
    // The game's own set ("core"); every other set the service sent is a subset of its own, never
    // part of the game's progress. The service leaves out the sets the account chose not to load.
    // With no core set (an exclusive set loads alone), the first set stands for the game's own.
    bool core = false;
    for (const Json& set : j["Sets"].items())
        core = core || (lower(set["Type"].as_string("core")) == "core" && set["Achievements"].is_array());
    bool first = true;
    for (const Json& set : j["Sets"].items()) {
        if (!set["Achievements"].is_array()) continue;
        const std::string type = lower(set["Type"].as_string("core"));
        if (type == "core" || (!core && first)) {
            first = false;
            if (type == "core" || g.achievements.empty()) {
                std::vector<Achievement> list = read_list(set);
                g.achievements.insert(g.achievements.end(), std::make_move_iterator(list.begin()), std::make_move_iterator(list.end()));
                continue;
            }
        }
        first = false;
        Subset sub;
        sub.set_id = whole(set["AchievementSetId"]);
        sub.game_id = whole(set["GameId"]);
        sub.title = one_line(set["Title"].as_string(""), 120);
        sub.type = one_line(type, 20);
        if (sub.title.empty()) sub.title = subset_kind_word(type);
        sub.achievements = read_list(set);
        if (!sub.achievements.empty()) g.subsets.push_back(std::move(sub));
    }
    if (detail) {
        *detail = http(status) + ", " + std::to_string(g.achievements.size()) + " achievements";
        for (const Subset& sub : g.subsets)
            *detail += "; subset '" + sub.title + "' (" + sub.type + ", " + std::to_string(sub.achievements.size()) + ")";
    }
    return FetchResult::Ok;
}

FetchResult read_unlocks_reply(int status, const std::string& body, std::vector<uint32_t>& ids, std::string* detail) {
    ids.clear();
    if (refused_status(status, body, detail)) return FetchResult::Refused;
    std::string err;
    const Json j = Json::parse(body, &err);
    if (!err.empty() || !j.is_object() || !j["Success"].is_bool()) {
        if (detail) *detail = http(status) + ", " + std::to_string(body.size()) + " bytes that are not the expected answer";
        return status == 200 ? FetchResult::Malformed : FetchResult::Server;
    }
    if (!j["Success"].as_bool()) return failure_of(status, j, detail);
    if (!j["UserUnlocks"].is_array()) {
        if (detail) *detail = http(status) + ": no unlock list";
        return FetchResult::Malformed;
    }
    for (const Json& v : j["UserUnlocks"].items())
        if (const uint32_t id = whole(v); id != 0) ids.push_back(id);
    if (detail) *detail = http(status);
    return FetchResult::Ok;
}

FetchResult read_start_session_reply(int status, const std::string& body, SessionTimes& out, std::string* detail) {
    out = SessionTimes{};
    if (refused_status(status, body, detail)) return FetchResult::Refused;
    std::string err;
    const Json j = Json::parse(body, &err);
    if (!err.empty() || !j.is_object() || !j["Success"].is_bool()) {
        if (detail) *detail = http(status) + ", " + std::to_string(body.size()) + " bytes that are not the expected answer";
        return status == 200 ? FetchResult::Malformed : FetchResult::Server;
    }
    if (!j["Success"].as_bool()) return failure_of(status, j, detail);
    // 2012-01-01 to 2100-01-01: anything else is not a time of an unlock.
    constexpr int64_t kFirst = 1325376000, kLast = 4102444800;
    auto read = [&](const Json& list, std::vector<TimedUnlock>& to) {
        if (!list.is_array()) return false;
        for (const Json& v : list.items()) {
            const uint32_t id = whole(v["ID"]);
            const double when = v["When"].is_number() ? v["When"].as_number() : -1;
            if (id == kClientWarningId) { out.dropped_warning++; continue; }
            if (id == 0) { out.dropped_id++; continue; }
            if (!(when >= (double)kFirst && when < (double)kLast)) { out.dropped_time++; continue; }
            to.push_back({id, (int64_t)when});
        }
        return true;
    };
    const bool soft = read(j["Unlocks"], out.softcore), hard = read(j["HardcoreUnlocks"], out.hardcore);
    out.dated = soft || hard;
    if (detail)
        *detail = http(status) + (out.dated ? ", " + std::to_string(out.softcore.size()) + " softcore and " + std::to_string(out.hardcore.size()) +
                                                  " hardcore unlock time(s)"
                                            : ": no unlock lists in the answer");
    if (detail && (out.dropped_warning || out.dropped_id || out.dropped_time))
        *detail += "; left out: " + std::to_string(out.dropped_warning) + " warning entry, " + std::to_string(out.dropped_id) +
                   " without an id, " + std::to_string(out.dropped_time) + " with a time out of range";
    return FetchResult::Ok;
}

SessionTimesReply fetch_session_times(const Poster& post, const Account& a, uint32_t ra_id, bool hardcore, const std::string& md5) {
    SessionTimesReply r;
    std::string form = start_session_form(a, ra_id, hardcore, md5);
    const platform::HttpReply h = post(form);
    wipe(form);
    std::string detail;
    r.result = fetch_result_of(h, &detail);
    if (r.result == FetchResult::Ok) r.result = read_start_session_reply(h.status, h.body, r.times, &detail);
    r.detail = redact(redact(detail, a.token), a.user);
    return r;
}

ProgressReply fetch_progress(const Poster& post, const Account& a, const std::vector<GameAsk>& games,
                             const std::function<bool()>& out_of_time) {
    ProgressReply r;
    std::string notes;
    auto ask = [&](std::string form, const std::function<FetchResult(const platform::HttpReply&, std::string*)>& read, std::string* detail) {
        const platform::HttpReply h = post(form);
        wipe(form);
        FetchResult res = fetch_result_of(h, detail);
        if (res == FetchResult::Ok) res = read(h, detail);
        return res;
    };
    // These end the whole look; any other failure is the one game's.
    auto ends_look = [](FetchResult f) {
        return f == FetchResult::Refused || f == FetchResult::Offline || f == FetchResult::Secure || f == FetchResult::Cancelled ||
               f == FetchResult::Busy;
    };
    auto finish = [&](FetchResult res, const std::string& why) {
        r.result = res;
        r.detail = redact(why, a.token);
        return r;
    };
    int failed = 0;
    for (const GameAsk& want : games) {
        if (out_of_time && out_of_time()) return finish(FetchResult::TimedOut, "the look took too long; " + std::to_string(r.games.size()) + " game(s) read");
        GameProgress g;
        g.game = want.game;
        g.md5 = want.md5;
        std::string detail;
        FetchResult res = FetchResult::Ok;
        if (!want.set.empty() && want.ra_id != 0) { // the set was read today: its unlocks only
            g.ra_id = want.ra_id;
            g.title = want.title;
            g.achievements = want.set;
            g.subsets = want.subsets;
            g.subsets_known = true;
            g.set_ids = "";
        } else {
            res = ask(sets_form(a, want.md5), [&](const platform::HttpReply& h, std::string* d) {
                return read_sets_reply(h.status, h.body, g, d);
            }, &detail);
            if (res == FetchResult::Ok) g.set_fetched = "fresh";
        }
        if (res == FetchResult::Ok && g.ra_id != 0 && !g.achievements.empty()) {
            std::vector<uint32_t> casual, hardcore;
            for (bool hc : {false, true}) {
                res = ask(unlocks_form(a, g.ra_id, hc), [&](const platform::HttpReply& h, std::string* d) {
                    return read_unlocks_reply(h.status, h.body, hc ? hardcore : casual, d);
                }, &detail);
                if (res != FetchResult::Ok) break;
            }
            if (res == FetchResult::Ok) {
                const std::set<uint32_t> soft(casual.begin(), casual.end()), hard(hardcore.begin(), hardcore.end());
                // The game's unlock lists hold its subsets' unlocks too.
                auto mark = [&](std::vector<Achievement>& list) {
                    for (Achievement& x : list) {
                        x.hardcore = hard.count(x.id) > 0;
                        x.unlocked = x.hardcore || soft.count(x.id) > 0;
                        x.pending = false; // the service has spoken (a held list may carry a log's unlock)
                    }
                };
                mark(g.achievements);
                for (Subset& sub : g.subsets) mark(sub.achievements);
            }
        }
        if (res == FetchResult::Ok) {
            g.unlocks_known = true;
        } else {
            if (ends_look(res)) return finish(res, want.game + ": " + detail);
            g = GameProgress{};
            g.game = want.game;
            g.md5 = want.md5;
            g.failed = true;
            if (failed++ == 0) r.game_failure = res;
            notes += "; " + want.game + ": " + detail;
        }
        r.games.push_back(std::move(g));
    }
    return finish(FetchResult::Ok, std::to_string(r.games.size()) + " game(s), " + std::to_string(failed) + " not read" + notes);
}

bool apply_unlock(std::vector<GameProgress>& games, const std::string& game, const Unlock& u) {
    for (GameProgress& g : games) {
        if (g.game != game) continue;
        Achievement* a = find_achievement(g, u.id); // in the game's own set or a subset
        if (!a) continue;
        const bool was_unlocked = a->unlocked, was_hardcore = a->hardcore;
        a->unlocked = true;
        a->hardcore = a->hardcore || u.hardcore;
        if (a->unlocked != was_unlocked || a->hardcore != was_hardcore) {
            a->pending = true;
            g.best = std::max(g.best, ribbon_of(g)); // the furthest it has come, seen as it happened
            return true;
        }
        return false;
    }
    return false;
}

bool merge_progress(std::vector<GameProgress>& held, std::vector<GameProgress> fresh, const std::vector<SeenUnlock>& since,
                    const std::string& now) {
    const std::string today = now.substr(0, 10);
    for (GameProgress& f : fresh) {
        auto it = std::find_if(held.begin(), held.end(), [&](const GameProgress& h) { return h.game == f.game; });
        if (f.failed && it != held.end() && it->md5 == f.md5) {
            it->failed = true; // its older list stays, marked
            continue;
        }
        const bool fresh_set = f.set_fetched == "fresh";
        if (fresh_set) f.set_fetched = today;
        if (!f.failed && f.ra_id != 0) f.set_ids = set_ids_hash(f.achievements);
        // The same ROM seen before: the set's day and the NEW tags carry over, new ids are a set update
        // (only when its unlocks were known: a first look marks nothing new).
        const bool same = it != held.end() && it->md5 == f.md5 && it->ra_id == f.ra_id && it->ra_id != 0;
        if (same) {
            if (!fresh_set) f.set_fetched = it->set_fetched;
            const bool known = it->unlocks_known && !it->achievements.empty();
            int added = 0;
            for (Achievement& a : f.achievements) {
                const auto old = std::find_if(it->achievements.begin(), it->achievements.end(), [&](const Achievement& o) { return o.id == a.id; });
                if (old == it->achievements.end()) {
                    if (known) a.is_new = true, added++;
                    continue;
                }
                a.is_new = old->is_new;
            }
            f.set_added = added > 0 ? added : (it->set_ids == f.set_ids ? it->set_added : 0);
            // A subset's achievements are new only when that subset was held before (a subset seen for
            // the first time, or a list kept before subsets were read, marks nothing new; set_added
            // stays the game's own set's).
            for (Subset& sub : f.subsets) {
                const auto was = std::find_if(it->subsets.begin(), it->subsets.end(), [&](const Subset& o) { return o.set_id == sub.set_id; });
                if (was == it->subsets.end()) continue;
                for (Achievement& a : sub.achievements) {
                    const auto old = std::find_if(was->achievements.begin(), was->achievements.end(), [&](const Achievement& o) { return o.id == a.id; });
                    if (old == was->achievements.end()) a.is_new = known;
                    else a.is_new = old->is_new;
                }
            }
        }
        // The furthest it has come carries over for the same ROM (a set update lowers the ribbon, not this).
        if (!f.failed) f.best = std::max({same ? it->best : Ribbon::None, same ? ribbon_of(*it) : Ribbon::None, ribbon_of(f)});
        if (it != held.end()) *it = std::move(f);
        else held.push_back(std::move(f));
    }
    bool again = false;
    for (const SeenUnlock& s : since) again = apply_unlock(held, s.game, s.unlock) || again;
    return again;
}

// --- the view's file -----------------------------------------------------------------------

fs::path progress_file(const fs::path& data_root) { return data_root / "achievements.json"; }

bool save_progress(const fs::path& file, const std::vector<GameProgress>& games, const std::string& updated,
                   const std::string& user, std::string* err) {
    Json root = Json::object();
    root.set("version", kProgressVersion);
    const std::string salt = random_hex(16);
    root.set("salt", salt);
    root.set("account", account_hash(salt, user));
    root.set("updated", updated);
    Json list = Json::array();
    for (const GameProgress& g : games) {
        Json o = Json::object();
        o.set("game", g.game);
        o.set("md5", g.md5);
        o.set("raId", (int64_t)g.ra_id);
        o.set("title", g.title);
        o.set("unlocksKnown", g.unlocks_known);
        o.set("failed", g.failed);
        o.set("setIds", g.set_ids);
        o.set("setFetched", g.set_fetched);
        o.set("setAdded", (int64_t)g.set_added);
        if (g.best != Ribbon::None) o.set("best", ribbon_name(g.best));
        auto list_of = [](const std::vector<Achievement>& list) {
        Json as = Json::array();
        for (const Achievement& a : list) {
            Json x = Json::object();
            x.set("id", (int64_t)a.id);
            x.set("title", a.title);
            x.set("description", a.description);
            x.set("points", (int64_t)a.points);
            x.set("unlocked", a.unlocked);
            x.set("hardcore", a.hardcore);
            x.set("pending", a.pending);
            if (a.type != AchType::Standard) x.set("type", ach_type_name(a.type));
            if (!a.badge.empty()) x.set("badge", a.badge);
            if (!a.badge_url.empty()) x.set("badgeUrl", a.badge_url);
            if (a.rarity >= 0) x.set("rarity", a.rarity);
            if (a.rarity_hc >= 0) x.set("rarityHc", a.rarity_hc);
            if (a.is_new) x.set("new", true);
            as.push_back(std::move(x));
        }
        return as;
        };
        o.set("achievements", list_of(g.achievements));
        if (g.subsets_known) {
            Json subs = Json::array();
            for (const Subset& sub : g.subsets) {
                Json x = Json::object();
                x.set("setId", (int64_t)sub.set_id);
                x.set("gameId", (int64_t)sub.game_id);
                x.set("title", sub.title);
                x.set("type", sub.type);
                x.set("achievements", list_of(sub.achievements));
                subs.push_back(std::move(x));
            }
            o.set("subsets", std::move(subs));
        }
        list.push_back(std::move(o));
    }
    root.set("games", std::move(list));
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    return platform::write_text_atomic(file, root.dump(1), err);
}

fs::path progress_set_aside(const fs::path& file) { return fs::path(file).concat(".bad"); }

std::vector<GameProgress> load_progress(const fs::path& file, const std::string& user, std::string* updated,
                                        bool* older, bool* set_aside, bool* held) {
    std::vector<GameProgress> out;
    std::error_code ec;
    if (!fs::is_regular_file(file, ec)) return out;
    std::string err;
    const Json root = Json::parse(platform::read_text(file), &err);
    if (!err.empty() || !root.is_object() || root["version"].as_int(0) < 2 || root["version"].as_int(0) > kProgressVersion || !root["games"].is_array()) {
        // Not readable here: kept aside (one copy), never written over.
        const fs::path bad = progress_set_aside(file);
        fs::remove(bad, ec);
        ec.clear();
        fs::rename(file, bad, ec);
        if (!ec && !fs::exists(file, ec)) {
            if (set_aside) *set_aside = true;
        } else if (held) {
            *held = true;
        }
        return out;
    }
    // Another account's (or no account's) progress is not this one's: it goes.
    if (user.empty() || root["account"].as_string("") != account_hash(root["salt"].as_string(""), user)) {
        forget_progress(file);
        return out;
    }
    if (updated) *updated = root["updated"].as_string("");
    // Versions 2 and 3 kept unlock dates (unlockedAt, unlockedSrc, hcAt and the early moments): they
    // are not read, and go when the file is written again.
    if (older) *older = root["version"].as_int(0) < kProgressVersion;
    for (const Json& o : root["games"].items()) {
        GameProgress g;
        g.game = o["game"].as_string("");
        g.md5 = o["md5"].as_string("");
        g.ra_id = whole(o["raId"]);
        g.title = o["title"].as_string("");
        g.unlocks_known = o["unlocksKnown"].as_bool(false);
        g.failed = o["failed"].as_bool(false);
        g.set_ids = o["setIds"].as_string("");
        g.set_fetched = o["setFetched"].as_string("");
        g.set_added = (int)whole(o["setAdded"]);
        if (g.game.empty()) continue;
        auto read_list = [](const Json& from, std::vector<Achievement>& to) {
            if (!from.is_array()) return;
            for (const Json& x : from.items()) {
                Achievement a;
                a.id = whole(x["id"]);
                if (a.id == 0) continue;
                a.title = x["title"].as_string("");
                a.description = x["description"].as_string("");
                a.points = whole(x["points"]);
                a.unlocked = x["unlocked"].as_bool(false);
                a.hardcore = x["hardcore"].as_bool(false);
                a.pending = x["pending"].as_bool(false);
                a.type = ach_type_of(x["type"].as_string(""));
                a.badge = x["badge"].as_string("");
                a.badge_url = x["badgeUrl"].as_string("");
                a.rarity = x["rarity"].is_number() ? x["rarity"].as_number() : -1;
                a.rarity_hc = x["rarityHc"].is_number() ? x["rarityHc"].as_number() : -1;
                a.is_new = x["new"].as_bool(false);
                to.push_back(std::move(a));
            }
        };
        read_list(o["achievements"], g.achievements);
        // Lists kept before subsets were read have no "subsets": their set is asked again.
        g.subsets_known = o["subsets"].is_array();
        for (const Json& x : o["subsets"].items()) {
            Subset sub;
            sub.set_id = whole(x["setId"]);
            sub.game_id = whole(x["gameId"]);
            sub.title = x["title"].as_string("");
            sub.type = x["type"].as_string("");
            read_list(x["achievements"], sub.achievements);
            if (!sub.achievements.empty()) g.subsets.push_back(std::move(sub));
        }
        g.best = std::max(ribbon_from_name(o["best"].as_string("")), ribbon_of(g)); // files before it: as it is now
        out.push_back(std::move(g));
    }
    return out;
}

bool forget_progress(const fs::path& file) {
    std::error_code ec;
    const fs::path tmp = fs::path(file).concat(".tmp"), bad = progress_set_aside(file);
    for (const fs::path& f : {file, tmp, bad}) fs::remove(f, ec);
    return !fs::exists(file, ec) && !fs::exists(tmp, ec) && !fs::exists(bad, ec);
}

// --- the job -------------------------------------------------------------------------------

namespace {
std::mutex g_gap_mutex;                                 // one request at a time app-wide
std::chrono::steady_clock::time_point g_last_request{};
std::mutex g_pause_mutex;
std::chrono::steady_clock::time_point g_pause_until{};  // after a 429
} // namespace

void pause_requests(int seconds) {
    std::lock_guard<std::mutex> lock(g_pause_mutex);
    g_pause_until = std::chrono::steady_clock::now() + std::chrono::seconds(std::max(0, seconds));
}

int busy_pause_seconds(const platform::HttpReply& h) {
    if (h.status != 429) return 0;
    return h.retry_after >= 1 && h.retry_after <= 3600 ? h.retry_after : kBusyPauseSeconds;
}

double request_pause_left() {
    std::lock_guard<std::mutex> lock(g_pause_mutex);
    const double s = std::chrono::duration<double>(g_pause_until - std::chrono::steady_clock::now()).count();
    return s > 0 ? s : 0;
}

void request_gap(const platform::HttpAbort& abort, int gap_ms) {
    // One request at a time app-wide, at least `gap_ms` apart, and none while the service asked to slow down.
    std::unique_lock<std::mutex> lock(g_gap_mutex);
    std::chrono::steady_clock::time_point pause;
    {
        std::lock_guard<std::mutex> p(g_pause_mutex);
        pause = g_pause_until;
    }
    const auto due = std::max(g_last_request + std::chrono::milliseconds(gap_ms), pause);
    while (std::chrono::steady_clock::now() < due && !abort.aborted()) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    g_last_request = std::chrono::steady_clock::now();
}

struct ProgressJob::State {
    std::string url;
    Account account;
    std::vector<GameAsk> games;
    int limit_ms = 90000;
    platform::HttpAbort abort;
    std::atomic<bool> done{false};
    std::mutex mutex;
    ProgressReply reply;
    ~State() { wipe(account.token); }
};

ProgressJob::ProgressJob(std::string url, const Account& account, std::vector<GameAsk> games, int limit_ms)
    : m_state(std::make_shared<State>()) {
    m_state->url = std::move(url);
    m_state->account.user = account.user;
    m_state->account.token.reserve(account.token.size() + 1);
    m_state->account.token.append(account.token.data(), account.token.size());
    m_state->games = std::move(games);
    m_state->limit_ms = limit_ms;
    std::thread([state = m_state]() {
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(state->limit_ms);
        const Poster post = [&](const std::string& form) {
            request_gap(state->abort);
            platform::HttpReply h = platform::http_post_form(state->url, form, kUserAgent, state->abort, 15000, kAnswerMax);
            if (const int pause = busy_pause_seconds(h); pause > 0) pause_requests(pause);
            return h;
        };
        ProgressReply r = fetch_progress(post, state->account, state->games, [&] { return std::chrono::steady_clock::now() > until; });
        if (state->abort.aborted()) r.result = FetchResult::Cancelled;
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            state->reply = std::move(r);
        }
        state->done = true;
    }).detach();
}

ProgressJob::~ProgressJob() { m_state->abort.abort(); }

bool ProgressJob::done() const { return m_state->done.load(); }

ProgressReply ProgressJob::reply() const {
    std::lock_guard<std::mutex> lock(m_state->mutex);
    return m_state->reply;
}

struct SessionTimesJob::State {
    std::string url, md5;
    Account account;
    uint32_t ra_id = 0;
    bool hardcore = false;
    int limit_ms = 20000;
    platform::HttpAbort abort;
    std::atomic<bool> done{false};
    std::mutex mutex;
    SessionTimesReply reply;
    ~State() { wipe(account.token); }
};

SessionTimesJob::SessionTimesJob(std::string url, const Account& account, uint32_t ra_id, bool hardcore, std::string md5, int limit_ms)
    : m_state(std::make_shared<State>()) {
    m_state->url = std::move(url);
    m_state->md5 = std::move(md5);
    m_state->account.user = account.user;
    m_state->account.token.reserve(account.token.size() + 1);
    m_state->account.token.append(account.token.data(), account.token.size());
    m_state->ra_id = ra_id;
    m_state->hardcore = hardcore;
    m_state->limit_ms = limit_ms;
    std::thread([state = m_state]() {
        const Poster post = [&](const std::string& form) {
            request_gap(state->abort);
            platform::HttpReply h = platform::http_post_form(state->url, form, kUserAgent, state->abort, state->limit_ms, kAnswerMax);
            if (const int pause = busy_pause_seconds(h); pause > 0) pause_requests(pause);
            return h;
        };
        SessionTimesReply r = fetch_session_times(post, state->account, state->ra_id, state->hardcore, state->md5);
        if (state->abort.aborted()) r.result = FetchResult::Cancelled;
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            state->reply = std::move(r);
        }
        state->done = true;
    }).detach();
}

SessionTimesJob::~SessionTimesJob() { m_state->abort.abort(); }

bool SessionTimesJob::done() const { return m_state->done.load(); }

SessionTimesReply SessionTimesJob::reply() const {
    std::lock_guard<std::mutex> lock(m_state->mutex);
    return m_state->reply;
}

} // namespace pv::app::cheevos
