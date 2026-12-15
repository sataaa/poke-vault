#include "AchievementProgress.hpp"

#include <algorithm>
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

std::vector<GameAsk> progress_asks(const std::vector<InstalledGame>& games, std::vector<std::string>* skipped) {
    std::vector<GameAsk> asks;
    for (const InstalledGame& g : games) {
        if (std::any_of(asks.begin(), asks.end(), [&](const GameAsk& a) { return a.game == g.game.id; })) continue;
        const std::string sha1 = lower(g.source.sha1);
        std::string md5;
        for (const AcceptedRom& a : g.game.accepted)
            if (!a.rom_md5.empty() && lower(a.rom_sha1) == sha1 && !sha1.empty()) md5 = a.rom_md5;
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

FetchResult fetch_result_of(const platform::HttpReply& h, std::string* detail) {
    if (detail) *detail = h.detail;
    if (h.result == platform::HttpResult::Cancelled) return FetchResult::Cancelled;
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
    g.unlocks_known = false;
    std::set<uint32_t> seen;
    for (const Json& set : j["Sets"].items()) {
        // The game's own set; bonus and other sets are not part of its progress here.
        if (lower(set["Type"].as_string("core")) != "core" || !set["Achievements"].is_array()) continue;
        for (const Json& a : set["Achievements"].items()) {
            const uint32_t aid = whole(a["ID"]);
            if (aid == 0 || aid == kClientWarningId || whole(a["Flags"]) != kFlagPublished || !seen.insert(aid).second) continue;
            Achievement x;
            x.id = aid;
            x.title = one_line(a["Title"].as_string(""), 200);
            x.description = one_line(a["Description"].as_string(""), 400);
            x.points = whole(a["Points"]);
            g.achievements.push_back(std::move(x));
        }
    }
    if (detail) *detail = http(status) + ", " + std::to_string(g.achievements.size()) + " achievements";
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
        return f == FetchResult::Refused || f == FetchResult::Offline || f == FetchResult::Secure || f == FetchResult::Cancelled;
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
        FetchResult res = ask(sets_form(a, want.md5), [&](const platform::HttpReply& h, std::string* d) {
            return read_sets_reply(h.status, h.body, g, d);
        }, &detail);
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
                for (Achievement& x : g.achievements) {
                    x.hardcore = hard.count(x.id) > 0;
                    x.unlocked = x.hardcore || soft.count(x.id) > 0;
                }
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
        for (Achievement& a : g.achievements) {
            if (a.id != u.id) continue;
            const bool was_unlocked = a.unlocked, was_hardcore = a.hardcore;
            a.unlocked = true;
            a.hardcore = a.hardcore || u.hardcore;
            if (a.unlocked != was_unlocked || a.hardcore != was_hardcore) {
                a.pending = true;
                return true;
            }
            return false;
        }
    }
    return false;
}

bool merge_progress(std::vector<GameProgress>& held, std::vector<GameProgress> fresh, const std::vector<SeenUnlock>& since) {
    for (GameProgress& f : fresh) {
        auto it = std::find_if(held.begin(), held.end(), [&](const GameProgress& h) { return h.game == f.game; });
        if (f.failed && it != held.end() && it->md5 == f.md5) {
            it->failed = true; // its older list stays, marked
            continue;
        }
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
    root.set("version", 2);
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
        Json as = Json::array();
        for (const Achievement& a : g.achievements) {
            Json x = Json::object();
            x.set("id", (int64_t)a.id);
            x.set("title", a.title);
            x.set("description", a.description);
            x.set("points", (int64_t)a.points);
            x.set("unlocked", a.unlocked);
            x.set("hardcore", a.hardcore);
            x.set("pending", a.pending);
            as.push_back(std::move(x));
        }
        o.set("achievements", std::move(as));
        list.push_back(std::move(o));
    }
    root.set("games", std::move(list));
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    return platform::write_text_atomic(file, root.dump(1), err);
}

std::vector<GameProgress> load_progress(const fs::path& file, const std::string& user, std::string* updated) {
    std::vector<GameProgress> out;
    std::error_code ec;
    if (!fs::is_regular_file(file, ec)) return out;
    std::string err;
    const Json root = Json::parse(platform::read_text(file), &err);
    if (!err.empty() || !root.is_object() || root["version"].as_int(0) != 2 || !root["games"].is_array()) return out;
    // Another account's (or no account's) progress is not this one's: it goes.
    if (user.empty() || root["account"].as_string("") != account_hash(root["salt"].as_string(""), user)) {
        forget_progress(file);
        return out;
    }
    if (updated) *updated = root["updated"].as_string("");
    for (const Json& o : root["games"].items()) {
        GameProgress g;
        g.game = o["game"].as_string("");
        g.md5 = o["md5"].as_string("");
        g.ra_id = whole(o["raId"]);
        g.title = o["title"].as_string("");
        g.unlocks_known = o["unlocksKnown"].as_bool(false);
        g.failed = o["failed"].as_bool(false);
        if (g.game.empty()) continue;
        if (o["achievements"].is_array())
            for (const Json& x : o["achievements"].items()) {
                Achievement a;
                a.id = whole(x["id"]);
                if (a.id == 0) continue;
                a.title = x["title"].as_string("");
                a.description = x["description"].as_string("");
                a.points = whole(x["points"]);
                a.unlocked = x["unlocked"].as_bool(false);
                a.hardcore = x["hardcore"].as_bool(false);
                a.pending = x["pending"].as_bool(false);
                g.achievements.push_back(std::move(a));
            }
        out.push_back(std::move(g));
    }
    return out;
}

bool forget_progress(const fs::path& file) {
    std::error_code ec;
    for (const fs::path& f : {file, fs::path(file).concat(".tmp")}) fs::remove(f, ec);
    return !fs::exists(file, ec) && !fs::exists(fs::path(file).concat(".tmp"), ec);
}

// --- the job -------------------------------------------------------------------------------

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
            return platform::http_post_form(state->url, form, kUserAgent, state->abort, 15000, kAnswerMax);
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

} // namespace pv::app::cheevos
