#include <cmath>
#include "Achievements.hpp"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

#include "Json.hpp"
#include "RetroArchConfig.hpp"
#include "../platform/Dpapi.hpp"
#include "../platform/Fs.hpp"
#include "../platform/Http.hpp"

namespace pv::app::cheevos {

namespace {

// One scrub at a time: the app's start and Sign out (UI thread) and the sessions (their workers).
std::mutex g_scrub;

// A token as the service gives it (letters and digits); a few more characters are let through.
bool plain_word(const std::string& s, size_t max) {
    if (s.empty() || s.size() > max) return false;
    for (char c : s) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
        if (!ok) return false;
    }
    return true;
}

// "key = value" -> key (trimmed); empty for lines that are not settings.
std::string key_of_line(const std::string& line) {
    const size_t eq = line.find('=');
    if (eq == std::string::npos) return {};
    size_t a = 0, b = eq;
    while (a < b && (line[a] == ' ' || line[a] == '\t')) a++;
    while (b > a && (line[b - 1] == ' ' || line[b - 1] == '\t')) b--;
    return line.substr(a, b - a);
}

std::string value_of_line(const std::string& line) {
    const size_t eq = line.find('=');
    if (eq == std::string::npos) return {};
    std::string v = line.substr(eq + 1);
    while (!v.empty() && (v.back() == '\r' || v.back() == ' ' || v.back() == '\t')) v.pop_back();
    size_t a = 0;
    while (a < v.size() && (v[a] == ' ' || v[a] == '\t')) a++;
    v = v.substr(a);
    if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
    return v;
}

// RetroArch's keys, and Dolphin's (RetroAchievements.ini: Username, ApiToken).
bool secret_key(const std::string& k) {
    return k == "cheevos_username" || k == "cheevos_token" || k == "cheevos_password" || k == "ApiToken" || k == "Username";
}

// Appends `s` form-encoded; `out` must have room (no reallocation).
void append_encoded(std::string& out, const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    for (unsigned char c : s) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back((char)c);
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 15]);
        }
    }
}

// The service's own words, for host.log: one line, short.
std::string one_line(std::string s, size_t max) {
    if (s.size() > max) s.resize(max);
    for (char& c : s)
        if ((unsigned char)c < 0x20 || c == 0x7F) c = ' ';
    return s;
}

std::string lower(std::string s) {
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

bool has_ext(const fs::path& p, std::initializer_list<const char*> exts) {
    const std::string name = lower(platform::path_utf8(p.filename()));
    for (const char* e : exts) {
        const std::string x = e;
        if (name.size() >= x.size() && name.compare(name.size() - x.size(), x.size(), x) == 0) return true;
    }
    return false;
}

// A file that may be a config or a copy of one, and one that may be a log. Dolphin writes a settings
// file through "<name>.ini.xxx": one a killed run left may hold the account.
bool config_like(const fs::path& p) { return has_ext(p, {".cfg", ".cfg.tmp", ".cfg.bak", ".opt", ".bak", ".tmp", ".ini", ".ini.xxx"}); }
bool log_like(const fs::path& p) { return has_ext(p, {".log", ".log.tmp", ".txt"}); }

bool scrub_dir_locked(const fs::path& dir, const std::string& token, bool may_remove, std::string* err) {
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return true;
    bool clean = true;
    auto failed = [&](const fs::path& f, const std::string& why) {
        if (may_remove) {
            std::error_code e2;
            fs::remove(f, e2);
            if (!fs::exists(f, e2)) return;
        }
        clean = false;
        if (err) *err = platform::path_utf8(f) + ": " + why;
    };
    // Listed first: rewriting X.cfg goes through X.cfg.tmp, which then is gone.
    std::vector<fs::path> files;
    for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        std::error_code e2;
        if (it->is_regular_file(e2)) files.push_back(it->path());
    }
    for (const fs::path& f : files) {
        std::error_code e2;
        if (!fs::is_regular_file(f, e2)) continue;
        const bool cfg = config_like(f), log = !token.empty() && log_like(f);
        if (!cfg && !log) continue;
        bool read = false;
        const std::vector<uint8_t> bytes = platform::read_bytes(f, &read);
        if (!read) {
            failed(f, "cannot be read");
            continue;
        }
        std::string text(bytes.begin(), bytes.end());
        std::string out = text;
        if (cfg && config_holds_account(out)) out = scrub_config_text(out);
        if (!token.empty()) out = redact(out, token);
        if (out != text) {
            std::string werr;
            if (!platform::write_text_atomic(f, out, &werr)) failed(f, werr);
        }
        wipe(text);
    }
    if (ec) {
        clean = false;
        if (err) *err = platform::path_utf8(dir) + ": cannot be listed";
    }
    return clean;
}

} // namespace

void wipe(std::string& s) {
    s.resize(s.capacity()); // within the buffer: no reallocation
    volatile char* p = s.data();
    for (size_t i = 0; i < s.size(); i++) p[i] = 0;
    s.clear();
}

void append_form_value(std::string& out, const std::string& s) { append_encoded(out, s); }

std::string url_encode(const std::string& s) {
    std::string out;
    out.reserve(s.size() * 3);
    append_encoded(out, s);
    return out;
}

std::string login_form(const std::string& user, const std::string& password) {
    std::string out;
    out.reserve(16 + 3 * (user.size() + password.size()));
    out += "r=login2&u=";
    append_encoded(out, user);
    out += "&p=";
    append_encoded(out, password);
    return out;
}

bool name_ok(const std::string& user) {
    if (user.empty() || user.size() > kUserMax) return false;
    for (char c : user)
        if ((unsigned char)c < 0x20 || c == 0x7F || c == '"' || c == '\\') return false;
    return true;
}

int64_t score_of(const Json& v) {
    if (!v.is_number()) return -1;
    const double d = v.as_number(-1);
    return d >= 0 && d < 1e12 && d == std::floor(d) ? (int64_t)d : -1;
}

LoginReply read_login_reply(int status, const std::string& body) {
    LoginReply r;
    std::string err;
    const Json j = Json::parse(body, &err);
    if (!err.empty() || !j.is_object() || !j["Success"].is_bool()) {
        r.result = status == 200 ? LoginResult::Malformed : LoginResult::Server;
        r.detail = "HTTP " + std::to_string(status) + ", " + std::to_string(body.size()) + " bytes that are not the expected answer";
        return r;
    }
    if (!j["Success"].as_bool()) {
        const std::string code = j["Code"].as_string("");
        r.result = code == "invalid_credentials" ? LoginResult::WrongPassword
                   : code == "access_denied"      ? LoginResult::AccessDenied
                                                  : LoginResult::Server;
        // The service's own words name no secret; one short line.
        r.detail = "HTTP " + std::to_string(status) + ", code '" + one_line(code, 40) + "': " + one_line(j["Error"].as_string(""), 200);
        return r;
    }
    const std::string user = j["User"].as_string(""), token = j["Token"].as_string("");
    if (!name_ok(user) || !plain_word(token, kTokenMax)) {
        r.result = LoginResult::Malformed;
        r.detail = "HTTP " + std::to_string(status) + ": the answer has no usable account name or token";
        return r;
    }
    r.result = LoginResult::Ok;
    r.account = {user, token};
    // Optional points totals; only whole numbers that make sense are kept.
    r.account.score = score_of(j["Score"]);
    r.account.softcore_score = score_of(j["SoftcoreScore"]);
    r.detail = "HTTP " + std::to_string(status);
    return r;
}

LoginReply sign_in(const std::string& url, const std::string& user, std::string& password, platform::HttpAbort& abort) {
    std::string form = login_form(user, password);
    wipe(password);
    const platform::HttpReply h = platform::http_post_form(url, form, kUserAgent, abort);
    wipe(form);
    LoginReply r;
    switch (h.result) {
    case platform::HttpResult::Cancelled:
        r.result = LoginResult::Cancelled;
        r.detail = "cancelled";
        return r;
    case platform::HttpResult::Offline:
        r.result = LoginResult::Offline;
        r.detail = h.detail;
        return r;
    case platform::HttpResult::Unsupported:
        r.result = LoginResult::Offline;
        r.detail = h.detail;
        return r;
    default: break;
    }
    if (h.status == 0) { // refused before sending, or no status in the answer
        r.result = LoginResult::Server;
        r.detail = h.detail;
        return r;
    }
    return read_login_reply(h.status, h.body);
}

fs::path account_file(const fs::path& data_root) { return data_root / "retroachievements.dat"; }

bool save_account(const fs::path& file, const Account& a, std::string* err) {
    if (!name_ok(a.user) || !plain_word(a.token, kTokenMax)) {
        if (err) *err = "not an account";
        return false;
    }
    Json j = Json::object();
    j.set("user", a.user);
    j.set("token", a.token);
    if (a.score >= 0) j.set("score", a.score);
    if (a.softcore_score >= 0) j.set("softcoreScore", a.softcore_score);
    std::string text = j.dump(0);
    std::vector<uint8_t> plain(text.begin(), text.end()), sealed;
    wipe(text);
    const bool ok = platform::protect_for_user(plain, &sealed);
    platform::wipe(plain);
    if (!ok) {
        if (err) *err = "the token cannot be encrypted for this Windows user";
        return false;
    }
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    return platform::write_file_atomic(file, sealed.data(), sealed.size(), err);
}

std::optional<Account> load_account(const fs::path& file, std::string* err) {
    std::error_code ec;
    if (!fs::is_regular_file(file, ec)) return std::nullopt;
    bool read = false;
    const std::vector<uint8_t> sealed = platform::read_bytes(file, &read);
    std::vector<uint8_t> plain;
    if (!read || !platform::unprotect_for_user(sealed, &plain)) {
        if (err) *err = "the account file cannot be read by this Windows user";
        return std::nullopt;
    }
    std::string text(plain.begin(), plain.end());
    platform::wipe(plain);
    std::string perr;
    const Json j = Json::parse(text, &perr);
    wipe(text);
    Account a{j["user"].as_string(""), j["token"].as_string("")};
    a.score = score_of(j["score"]);
    a.softcore_score = score_of(j["softcoreScore"]);
    if (!perr.empty() || !name_ok(a.user) || !plain_word(a.token, kTokenMax)) {
        if (err) *err = "the account file holds no account";
        return std::nullopt;
    }
    return a;
}

bool forget_account(const fs::path& file, std::string* err) {
    std::error_code ec;
    for (const fs::path& f : {file, fs::path(file).concat(".tmp")}) {
        if (!fs::exists(f, ec)) continue;
        const auto size = fs::file_size(f, ec);
        if (!ec && size > 0) {
            std::ofstream out(f, std::ios::binary | std::ios::in | std::ios::out);
            const std::string zeros((size_t)size, '\0');
            out.write(zeros.data(), (std::streamsize)zeros.size());
            out.flush();
        }
        fs::remove(f, ec);
    }
    const bool gone = !fs::exists(file, ec);
    if (!gone && err) *err = "the account file could not be removed";
    return gone;
}

SignInMark sign_in_mark(bool signed_in, bool refused, bool signing_out) {
    if (!signed_in || signing_out) return SignInMark::None;
    return refused ? SignInMark::Refused : SignInMark::SignedIn;
}

std::string game_page_url(uint32_t ra_id) { return "https://retroachievements.org/game/" + std::to_string(ra_id); }

bool subsets_note_due(bool signed_in, bool shown) { return signed_in && !shown; }

bool session_gets_account(bool signed_in, bool muted) { return signed_in && !muted; }

bool config_achievements_on(const std::string& cfg) {
    std::istringstream in(cfg);
    std::string line;
    bool on = false;
    while (std::getline(in, line))
        if (key_of_line(line) == "cheevos_enable") on = value_of_line(line) == "true";
    return on;
}

bool config_holds_account(const std::string& cfg) {
    std::istringstream in(cfg);
    std::string line;
    while (std::getline(in, line)) {
        const std::string k = key_of_line(line);
        if (secret_key(k) && !value_of_line(line).empty()) return true;
    }
    return false;
}

std::string scrub_config_text(const std::string& cfg) {
    std::istringstream in(cfg);
    std::string line, out;
    while (std::getline(in, line)) {
        const std::string k = key_of_line(line);
        if (secret_key(k)) continue;
        out += line + "\n";
    }
    return out;
}

bool config_carries_account(const std::string& cfg, const std::string& user, const std::string& token) {
    std::istringstream in(cfg);
    std::string line;
    bool on = false, hardcore = false, name = false, tok = false;
    while (std::getline(in, line)) {
        const std::string k = key_of_line(line), v = value_of_line(line);
        if (k == "cheevos_enable") on = v == "true";
        if (k == "cheevos_hardcore_mode_enable") hardcore = v == "true" || v == "false";
        if (k == "cheevos_username") name = v == user;
        if (k == "cheevos_token") tok = v == token;
    }
    return on && hardcore && name && tok;
}

bool scrub_session_dir(const fs::path& dir, const std::string& token, bool may_remove, std::string* err) {
    std::lock_guard<std::mutex> lock(g_scrub);
    return scrub_dir_locked(dir, token, may_remove, err);
}

int scrub_all_session_dirs(const fs::path& sessions, const std::string& token, const std::vector<std::string>& skip,
                           std::string* err) {
    std::lock_guard<std::mutex> lock(g_scrub);
    std::error_code ec;
    if (!fs::is_directory(sessions, ec)) return 0;
    int n = 0;
    for (auto it = fs::directory_iterator(sessions, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        if (!it->is_directory(ec)) continue;
        const std::string name = platform::path_utf8(it->path().filename());
        bool live = false;
        for (const std::string& s : skip) live |= s == name;
        if (live) continue;
        // Counted when a config held the account, scrubbed or not.
        bool held = false;
        std::error_code e2;
        for (auto f = fs::recursive_directory_iterator(it->path(), e2); !e2 && f != fs::recursive_directory_iterator(); f.increment(e2)) {
            std::error_code e3;
            if (f->is_regular_file(e3) && config_like(f->path()) && config_holds_account(platform::read_text(f->path()))) held = true;
        }
        std::string e;
        if (!scrub_dir_locked(it->path(), token, true, &e) && err) *err = e;
        if (held) n++;
    }
    return n;
}

bool keep_session_log(const fs::path& log, const fs::path& copy, const std::string& token, std::string* err) {
    bool read = false;
    const std::vector<uint8_t> bytes = platform::read_bytes(log, &read);
    if (!read) {
        if (err) *err = "cannot read " + platform::path_utf8(log);
        return false;
    }
    std::error_code ec;
    fs::create_directories(copy.parent_path(), ec);
    return platform::write_text_atomic(copy, redact(std::string(bytes.begin(), bytes.end()), token), err);
}

std::string redact(std::string text, const std::string& secret) {
    if (secret.empty()) return text;
    for (size_t at = text.find(secret); at != std::string::npos; at = text.find(secret, at + 8))
        text.replace(at, secret.size(), "[hidden]");
    return text;
}

bool login_refused_in_log(const std::string& log) {
    // RetroArch: "[RCHEEVOS] RetroAchievements login failed: <the service's words>". The words of
    // a refused token name it ("Invalid user/token combination.", "The access token has
    // expired."); a failed connection does not.
    static const std::string mark = "RetroAchievements login failed: ";
    for (size_t at = log.find(mark); at != std::string::npos; at = log.find(mark, at + 1)) {
        const size_t end = log.find('\n', at);
        const std::string words = lower(log.substr(at + mark.size(), end == std::string::npos ? std::string::npos : end - at - mark.size()));
        if (words.find("token") != std::string::npos) return true;
    }
    return false;
}

bool test_server_allowed(const std::string& url, bool muted, bool own_data_dir) {
    const std::string prefix = "http://127.0.0.1:";
    if (!muted || !own_data_dir || url.rfind(prefix, 0) != 0) return false;
    size_t i = prefix.size(), digits = 0;
    while (i < url.size() && url[i] >= '0' && url[i] <= '9') i++, digits++;
    return digits >= 1 && digits <= 5 && (i == url.size() || url[i] == '/');
}

struct LoginJob::State {
    std::string url, user, password;
    platform::HttpAbort abort;
    std::atomic<bool> done{false};
    std::mutex mutex;
    LoginReply reply;
    ~State() {
        wipe(password);
        wipe(reply.account.token);
    }
};

LoginJob::LoginJob(std::string url, std::string user, std::string& password) : m_state(std::make_shared<State>()) {
    m_state->url = std::move(url);
    m_state->user = std::move(user);
    // One copy, into a buffer that has room for it; the caller's is cleared at once.
    m_state->password.reserve(password.size() + 1);
    m_state->password.append(password.data(), password.size());
    wipe(password);
    std::thread([state = m_state]() {
        LoginReply r = sign_in(state->url, state->user, state->password, state->abort);
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            state->reply = std::move(r);
        }
        state->done = true;
    }).detach();
}

LoginJob::~LoginJob() { m_state->abort.abort(); }

bool LoginJob::done() const { return m_state->done.load(); }

LoginReply LoginJob::reply() const {
    std::lock_guard<std::mutex> lock(m_state->mutex);
    return m_state->reply;
}

} // namespace pv::app::cheevos
