// The RetroAchievements account. Off until the player signs in. The password is typed in the
// app, sent once over HTTPS for a token, and cleared from the app's buffers after use; only the
// token (and the account name) is kept, encrypted for the Windows user, in the data folder. The
// token reaches RetroArch only through the config of a starting session, which is scrubbed as
// soon as the game runs, when it ends, and at the next start after a crash. Nothing here writes a
// log line with a secret.
#pragma once

#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "../platform/Http.hpp"
#include "Json.hpp"

namespace pv::app {

namespace fs = std::filesystem;

namespace cheevos {

// The service's request address (rcheevos' "dorequest" endpoint).
inline constexpr const char* kLoginUrl = "https://retroachievements.org/dorequest.php";
// The app's own name and version, sent with the sign-in (the service asks every client for its own).
inline constexpr const char* kUserAgent = "PokeVault/1.0 (Windows)";
inline constexpr size_t kUserMax = 64, kPasswordMax = 256, kTokenMax = 128;

struct Account {
    std::string user;  // as the service spells it
    std::string token; // the service's token for this account
    // The site's points totals, as the sign-in answered (every game the account played, not only the
    // shelf's): kept from the sign-in, -1 when not given.
    int64_t score = -1, softcore_score = -1;
    bool valid() const { return !user.empty() && !token.empty(); }
};

// Overwrites the whole buffer (capacity included), then empties it.
void wipe(std::string& s);

// Form encoding (RFC 3986 unreserved characters kept, the rest %XX).
std::string url_encode(const std::string& s);
// Appends `s` form-encoded; `out` must have room for it (no reallocation, so no copy of a secret
// is left behind in freed memory).
void append_form_value(std::string& out, const std::string& s);
// The sign-in request's body: r=login2&u=<user>&p=<password>, built in one buffer that never
// grows (no copies of the password are left behind in freed memory).
std::string login_form(const std::string& user, const std::string& password);

// An account name the config can hold: no quote, backslash or control character. The service
// gives new names 4 to 20 ASCII letters and digits; older names are let through when safe.
bool name_ok(const std::string& user);

enum class LoginResult {
    Ok,
    WrongPassword, // the service said the name and password do not match
    AccessDenied,  // the service refused this account (not a wrong password)
    Offline,       // no connection
    Server,        // the service answered with an error of its own
    Malformed,     // an answer that is not the expected JSON
    Cancelled,
    NotStored,     // signed in, but the token could not be kept
};

struct LoginReply {
    LoginResult result = LoginResult::Malformed;
    Account account;
    std::string detail; // technical text for host.log: never the password or the token
};

// What a reply means: the HTTP status and body as the service sent them.
LoginReply read_login_reply(int http_status, const std::string& body);
// A points total as kept: a whole number from 0 below 1e12, else -1 (not known).
int64_t score_of(const Json& v);

// The account file: <data>\retroachievements.dat, a DPAPI blob of {"user","token"}.
fs::path account_file(const fs::path& data_root);
bool save_account(const fs::path& file, const Account& a, std::string* err);
// Nothing when there is no file; an error when it cannot be read back (another Windows user's).
std::optional<Account> load_account(const fs::path& file, std::string* err);
// Overwrites the file, then removes it. True when no file is left.
bool forget_account(const fs::path& file, std::string* err);

// RetroAchievements' pages the app opens in the browser (never asked by the app itself): the account's
// settings, where subsets are turned on or off for every game, and a game's page, whose Subset
// Configuration button picks them for that game (by the game's own id, never a subset's).
inline constexpr const char* kSettingsPageUrl = "https://retroachievements.org/settings";
std::string game_page_url(uint32_t ra_id);
// The note after a sign-in in the app that subsets load with the game: once (`shown` is kept in the
// config), and only for a sign-in that worked.
bool subsets_note_due(bool signed_in, bool shown);

// Whether a session gets the account: never in an unattended (muted) run.
bool session_gets_account(bool signed_in, bool muted);

// The small mark in the top row while achievements are on (an account is signed in): the sign-in
// works, or the service refused the saved token (expired or no longer valid) and it is to be signed
// in again. None while signed out or signing out. Known from the app's own sign-in and what the
// games and the achievements view were told; never a request of its own.
enum class SignInMark { None, SignedIn, Refused };
SignInMark sign_in_mark(bool signed_in, bool refused, bool signing_out);

// Session configs: whether one has achievements on or holds an account, and the same text
// without the account (name, token and password lines dropped). Achievements stay marked on, so
// the test tools still see that the session is not theirs to drive.
bool config_achievements_on(const std::string& cfg);
bool config_holds_account(const std::string& cfg);
std::string scrub_config_text(const std::string& cfg);
// Whether `cfg` gives RetroArch this account: achievements on and the name and token there.
bool config_carries_account(const std::string& cfg, const std::string& user, const std::string& token);

// Every file in a session folder that may hold the account: each config (.cfg and its .tmp or
// .bak, the overrides under config\) loses the account lines, and with `token` known every log
// has it replaced. A file that cannot be read or rewritten is a failure; with `may_remove` (the
// game has ended) such a file is removed instead. One scrub at a time in the whole app. True
// when nothing of the account is left.
bool scrub_session_dir(const fs::path& dir, const std::string& token, bool may_remove, std::string* err);
// Every session folder under `sessions` (kept ones included) but those named in `skip` (games
// that are starting or running scrub their own). Returns how many held the account.
int scrub_all_session_dirs(const fs::path& sessions, const std::string& token, const std::vector<std::string>& skip,
                           std::string* err);
// RetroArch's log of a session kept for Details, with the token replaced.
bool keep_session_log(const fs::path& log, const fs::path& copy, const std::string& token, std::string* err);
// `text` with every occurrence of `secret` replaced (empty secrets change nothing).
std::string redact(std::string text, const std::string& secret);
// Whether RetroArch's log says the service refused the token (expired or no longer valid).
bool login_refused_in_log(const std::string& log);

// A sign-in address other than the service's: only a plain http://127.0.0.1:<port>/... on this
// PC, and only for muted runs on their own data folder (the checks' pretend service).
bool test_server_allowed(const std::string& url, bool muted, bool own_data_dir);

// One sign-in at a time, on a thread of its own. The password is taken from the caller's buffer
// (which is cleared) and cleared again once the request is built. Dropping the job closes its
// request at once: the app never waits on the network, and the thread ends within moments.
class LoginJob {
public:
    LoginJob(std::string url, std::string user, std::string& password);
    ~LoginJob();
    LoginJob(const LoginJob&) = delete;
    LoginJob& operator=(const LoginJob&) = delete;
    bool done() const;
    LoginReply reply() const; // once done()

private:
    struct State;
    std::shared_ptr<State> m_state;
};

// The whole sign-in, for the job and the tests: POST, then read the reply.
// `password` is cleared before the request goes out.
LoginReply sign_in(const std::string& url, const std::string& user, std::string& password, platform::HttpAbort& abort);

} // namespace cheevos

} // namespace pv::app
