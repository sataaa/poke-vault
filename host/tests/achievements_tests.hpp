// The RetroAchievements account: the sign-in request and what its answers mean, the account
// file (encrypted for the Windows user; never written in plain text), the session config with
// the account (exactly four settings differ, no test pad, nothing that breaks hardcore), the
// scrubbing of session configs (after the start, at the end, after a crash), the test tools'
// refusal, the pretend-service gate, and on Windows the whole sign-in against a pretend service
// on 127.0.0.1 (wrong password, no connection, server errors, broken answers). Nothing here
// reaches the real service. Included by test_main.cpp.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "app/Achievements.hpp"
#include "app/Config.hpp"
#include "app/Onboarding.hpp"
#include "app/RetroArchConfig.hpp"
#include "platform/Http.hpp"
#include "platform/Log.hpp"
#include "platform/Dpapi.hpp"
#include "platform/RetroArchCommands.hpp"
#include "fake_account_server.hpp"

namespace achievements_tests {

using namespace pv;
namespace cv = app::cheevos;

inline std::string file_text(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

inline app::RetroArchSession session() {
    app::RetroArchSession s;
    s.runtime = "C:\\PV\\retroarch";
    s.dir = "C:\\PV\\data\\sessions\\pokered-1";
    s.core = "gambatte";
    s.command_port = 53124;
    s.keys = {0x58, 0x5A, 0x08, 0x0D, 0x27, 0x25, 0x26, 0x28};
    return s;
}

inline void test_request_and_replies() {
    CHECK(cv::url_encode("aZ09-_.~") == "aZ09-_.~");
    CHECK(cv::url_encode("a b&c=d%é") == "a%20b%26c%3Dd%25%C3%A9");
    CHECK(cv::login_form("Red", "p&ss word") == "r=login2&u=Red&p=p%26ss%20word");
    // Only the service's https address; never plain http.
    CHECK(std::string(cv::kLoginUrl).rfind("https://retroachievements.org/", 0) == 0);
    // The whole buffer is cleared, not only its first bytes.
    std::string secret(40, 'x');
    secret.resize(3);
    const char* buf = secret.data();
    cv::wipe(secret);
    CHECK(secret.empty());
    bool zero = true;
    for (int i = 0; i < 40; i++) zero &= buf[i] == 0;
    CHECK(zero);
    // Names: the service's (letters and digits) and older ones, but nothing that breaks a config line.
    for (const char* n : {"Red01", "Scott", "old_name", "old.name-2", "Old Name"}) CHECK(cv::name_ok(n));
    for (const std::string n : {std::string(), std::string("a\"b"), std::string("a\\b"), std::string("a\nb"), std::string("a\rb"),
                                std::string(1, '\0'), std::string(65, 'a')})
        CHECK(!cv::name_ok(n));

    const std::string ok_body = R"({"Success":true,"User":"Red_01","Token":"AbC123xyz","Score":5,"SoftcoreScore":1,"Messages":0})";
    auto ok = cv::read_login_reply(200, ok_body);
    CHECK(ok.result == cv::LoginResult::Ok);
    CHECK(ok.account.user == "Red_01");
    CHECK(ok.account.token == "AbC123xyz");
    CHECK(ok.detail.find("AbC123xyz") == std::string::npos);
    // The site's points totals are kept when given (and not when absent or odd).
    CHECK(ok.account.score == 5 && ok.account.softcore_score == 1);
    {
        const auto none = cv::read_login_reply(200, R"({"Success":true,"User":"Red","Token":"abc"})");
        CHECK(none.account.score == -1 && none.account.softcore_score == -1);
        const auto odd = cv::read_login_reply(200, R"({"Success":true,"User":"Red","Token":"abc","Score":-4,"SoftcoreScore":"9"})");
        CHECK(odd.result == cv::LoginResult::Ok && odd.account.score == -1 && odd.account.softcore_score == -1);
        // The same rule reads the account file back: a damaged total is not known, never a huge or negative one.
        for (const char* bad : {"-1", "1e12", "1e300", "3.5", "\"12\"", "null", "true"})
            CHECK(cv::score_of(pv::app::Json::parse(bad)) == -1);
        CHECK(cv::score_of(pv::app::Json::parse("0")) == 0 && cv::score_of(pv::app::Json::parse("4880")) == 4880 &&
              cv::score_of(pv::app::Json::parse("999999999999")) == 999999999999LL);
    }

    const std::string wrong_body = R"({"Success":false,"Error":"Invalid User/Password combination. Please try again","Code":"invalid_credentials","Status":401})";
    auto wrong = cv::read_login_reply(401, wrong_body);
    CHECK(wrong.result == cv::LoginResult::WrongPassword);
    // The service's words go to host.log on one line.
    const std::string two_lines = "{\"Success\":false,\"Error\":\"bad\\r\\nforged line\",\"Code\":\"x\\ny\"}";
    const auto sanitised = cv::read_login_reply(401, two_lines);
    CHECK(sanitised.detail.find('\n') == std::string::npos);
    CHECK(sanitised.detail.find('\r') == std::string::npos);
    CHECK(sanitised.detail.find("forged line") != std::string::npos);
    const std::vector<std::pair<std::pair<int, std::string>, cv::LoginResult>> cases = {
        {{403, R"({"Success":false,"Error":"Access denied.","Code":"access_denied"})"}, cv::LoginResult::AccessDenied},
        {{200, R"({"Success":true,"User":"Old Name","Token":"abc"})"}, cv::LoginResult::Ok},
        {{401, R"({"Success":false,"Error":"The access token has expired.","Code":"expired_token"})"}, cv::LoginResult::Server},
        {{200, R"({"Success":false})"}, cv::LoginResult::Server},
        {{500, "<html>Internal Server Error</html>"}, cv::LoginResult::Server},
        {{503, ""}, cv::LoginResult::Server},
        {{200, "{\"Success\":tru"}, cv::LoginResult::Malformed},
        {{200, "not json"}, cv::LoginResult::Malformed},
        {{200, R"({"Success":true,"User":"Red"})"}, cv::LoginResult::Malformed},
        // A token or name that could break out of a config value is never taken.
        {{200, R"({"Success":true,"User":"Red","Token":"a\"b"})"}, cv::LoginResult::Malformed},
        {{200, R"({"Success":true,"User":"Red\r\nx","Token":"abc"})"}, cv::LoginResult::Malformed},
        {{200, R"({"Success":true,"User":"Red","Token":"abc def"})"}, cv::LoginResult::Malformed},
        {{200, R"({"Success":true,"User":"","Token":"abc"})"}, cv::LoginResult::Malformed},
    };
    for (const auto& [in, want] : cases) {
        const bool same = cv::read_login_reply(in.first, in.second).result == want;
        CHECK(same);
        if (!same) printf("  reply %d %s\n", in.first, in.second.c_str());
    }
}

inline void test_session_config() {
    const app::RetroArchSession off = session();
    app::RetroArchSession on = off;
    on.account = app::SessionAccount{"Red_01", "TokenMarker42", true};
    const app::Settings a = app::retroarch_settings(off), b = app::retroarch_settings(on);
    // Exactly the four settings differ; everything else is the same, in the same order.
    std::map<std::string, std::string> ma(a.begin(), a.end()), mb(b.begin(), b.end());
    std::set<std::string> differ;
    for (const auto& [k, v] : mb)
        if (!ma.count(k) || ma[k] != v) differ.insert(k);
    for (const auto& [k, v] : ma)
        if (!mb.count(k)) differ.insert(k);
    CHECK((differ == std::set<std::string>{"cheevos_enable", "cheevos_username", "cheevos_token", "cheevos_hardcore_mode_enable"}));
    CHECK(mb["cheevos_enable"] == "true");
    CHECK(mb["cheevos_hardcore_mode_enable"] == "true");
    CHECK(mb["cheevos_username"] == "Red_01");
    CHECK(mb["cheevos_token"] == "TokenMarker42");
    CHECK(b.size() == a.size() + 2);
    on.account->hardcore = false;
    std::map<std::string, std::string> casual;
    for (const auto& kv : app::retroarch_settings(on)) casual.insert(kv);
    CHECK(casual["cheevos_hardcore_mode_enable"] == "false");
    CHECK(casual["cheevos_enable"] == "true");

    // Nothing that breaks hardcore, with or without the account, core options included.
    CHECK(app::hardcore_conflicts(a).empty());
    CHECK(app::hardcore_conflicts(b).empty());
    CHECK(app::hardcore_conflicts(app::core_option_settings(on)).empty());
    app::RetroArchSession n64 = on;
    n64.core = "mupen64plus_next";
    n64.transfer_pak = true;
    CHECK(app::hardcore_conflicts(app::core_option_settings(n64)).empty());
    CHECK(cv::config_carries_account(app::retroarch_cfg(on), "Red_01", "TokenMarker42"));
    CHECK(!cv::config_carries_account(app::retroarch_cfg(on), "Red_01", "OtherToken"));
    CHECK(!cv::config_carries_account(app::retroarch_cfg(off), "Red_01", "TokenMarker42"));

    // An inert account (the checks'): name and token written, achievements off.
    app::RetroArchSession inert = off;
    inert.muted = true;
    inert.test_pad_port = 53125;
    inert.account = app::SessionAccount{"Red_01", "TokenMarker42", true, true};
    std::map<std::string, std::string> mi;
    for (const auto& kv : app::retroarch_settings(inert)) mi.insert(kv);
    CHECK(mi["cheevos_enable"] == "false");
    CHECK(mi["cheevos_hardcore_mode_enable"] == "false");
    CHECK(mi["cheevos_token"] == "TokenMarker42");
    CHECK(cv::config_holds_account(app::retroarch_cfg(inert)));
    CHECK(!cv::config_achievements_on(app::retroarch_cfg(inert)));
    CHECK(!cv::config_carries_account(app::retroarch_cfg(inert), "Red_01", "TokenMarker42"));
    // The config a session folder holds before RetroArch starts: achievements off and no account,
    // whatever account the session plays with; no command or pad port either.
    app::RetroArchSession ported = on;
    ported.command_port = 53591;
    ported.test_pad_port = 53592;
    for (const app::RetroArchSession& s : {on, inert, ported}) {
        const std::string early = app::retroarch_cfg_before_start(s);
        CHECK(!cv::config_achievements_on(early));
        CHECK(!cv::config_holds_account(early));
        CHECK(early.find("TokenMarker42") == std::string::npos);
        CHECK(early.find("cheevos_enable = \"false\"") != std::string::npos);
        CHECK(early.find("network_cmd_enable = \"false\"") != std::string::npos);
        CHECK(early.find("network_cmd_port") == std::string::npos);
        CHECK(early.find("network_remote_base_port") == std::string::npos);
    }
    app::RetroArchSession plain = off;
    plain.command_port = 0;
    CHECK(app::retroarch_cfg_before_start(plain) == app::retroarch_cfg(plain)); // without an account or ports: the same text
    // A value that would break out of its quotes is never written.
    CHECK(app::config_value_ok("Red_01"));
    CHECK(!app::config_value_ok("a\"b"));
    CHECK(!app::config_value_ok("a\\b"));
    CHECK(!app::config_value_ok("a\nb"));
    CHECK(!app::config_value_ok(""));
    app::RetroArchSession broken = on;
    broken.account->user = "Red\"\ncheevos_test_unofficial = \"true";
    const std::string broken_cfg = app::retroarch_cfg(broken);
    CHECK(!cv::config_holds_account(broken_cfg));
    CHECK(broken_cfg.find("cheevos_test_unofficial = \"true") == std::string::npos);
    // A muted check with its pad ports still gets no network pad once the account is there.
    app::RetroArchSession test = on;
    test.muted = true;
    test.test_pad_port = 53125;
    const app::Settings t = app::retroarch_settings(test);
    std::map<std::string, std::string> mt(t.begin(), t.end());
    CHECK(mt["network_remote_enable"] == "false");
    CHECK(mt["network_remote_enable_user_p1"] == "false");
    CHECK(!mt.count("network_remote_base_port"));
    CHECK(app::hardcore_conflicts(t).empty());
    test.account.reset();
    CHECK(!app::hardcore_conflicts(app::retroarch_settings(test)).empty()); // the test pad is a conflict
    // The rule sees each forbidden value.
    for (const auto& kv : std::vector<std::pair<std::string, std::string>>{
             {"video_frame_delay", "4"}, {"video_swap_interval", "2"}, {"video_black_frame_insertion", "1"},
             {"rewind_enable", "true"}, {"savestate_auto_load", "true"},
             {"run_ahead_enabled", "true"}, {"network_remote_enable", "true"}, {"slowmotion_ratio", "3.0"}}) {
        app::Settings bad = b;
        for (auto& [k, v] : bad)
            if (k == kv.first) v = kv.second;
        bool seen = false;
        for (const auto& k : app::hardcore_conflicts(bad)) seen |= k == kv.first;
        CHECK(seen);
    }
    // Fast-forward is no conflict (RetroAchievements permits it in hardcore): a session with the
    // account and a fast-forward speed keeps achievements on.
    {
        app::Settings fast = b;
        for (auto& [k, v] : fast)
            if (k == "fastforward_ratio") v = "8.000000";
        CHECK(app::hardcore_conflicts(fast).empty());
        app::RetroArchSession with = on;
        with.fast_ratio = 8;
        CHECK(app::hardcore_conflicts(app::retroarch_settings(with)).empty());
        CHECK(app::config_value(app::retroarch_cfg(with), "fastforward_ratio") == "8.000000");
    }
    CHECK(cv::session_gets_account(true, false));
    CHECK(!cv::session_gets_account(true, true)); // muted runs never play with the account
    CHECK(!cv::session_gets_account(false, false));
    // The top row's mark: shown only while signed in; a refused token shows the warning.
    CHECK(cv::sign_in_mark(true, false, false) == cv::SignInMark::SignedIn);
    CHECK(cv::sign_in_mark(true, true, false) == cv::SignInMark::Refused);
    CHECK(cv::sign_in_mark(false, false, false) == cv::SignInMark::None);
    CHECK(cv::sign_in_mark(false, true, false) == cv::SignInMark::None);
    CHECK(cv::sign_in_mark(true, false, true) == cv::SignInMark::None && cv::sign_in_mark(true, true, true) == cv::SignInMark::None);
}

inline void test_scrub_and_tools() {
    app::RetroArchSession on = session();
    on.account = app::SessionAccount{"Red_01", "TokenMarker42", true};
    const std::string cfg = app::retroarch_cfg(on), off = app::retroarch_cfg(session());
    CHECK(cv::config_holds_account(cfg));
    CHECK(cv::config_achievements_on(cfg));
    CHECK(!cv::config_holds_account(off));
    CHECK(!cv::config_achievements_on(off));
    const std::string clean = cv::scrub_config_text(cfg + "cheevos_password = \"pw\"\r\n");
    CHECK(clean.find("TokenMarker42") == std::string::npos);
    CHECK(clean.find("Red_01") == std::string::npos);
    CHECK(clean.find("cheevos_password") == std::string::npos);
    CHECK(!cv::config_holds_account(clean));
    CHECK(cv::config_achievements_on(clean)); // still marked: the tools stay away
    CHECK(cv::scrub_config_text(off) == off);
    // The test tools: never a session with achievements, never without its config, never with
    // another session's config (the command port names the session).
    namespace ra = platform::retroarch;
    CHECK(!ra::tools_may_attach(cfg, 53124));
    CHECK(!ra::tools_may_attach(clean, 53124));
    CHECK(ra::tools_may_attach(off, 53124));
    CHECK(!ra::tools_may_attach(off, 53125)); // a stale config of an earlier session
    CHECK(!ra::tools_may_attach(off, 0));
    CHECK(!ra::tools_may_attach("", 53124));
    CHECK(!ra::tools_may_attach("cheevos_enable=\"true\"\nnetwork_cmd_port = \"53124\"\n", 53124));
    CHECK(ra::tools_may_attach("cheevos_enable_x = \"true\"\ncheevos_enable = \"false\"\nnetwork_cmd_port = \"53124\"\r\n", 53124));

    // The sessions folder after a crash: a live-named folder and a kept one hold the account, in
    // the config, its .tmp and .bak, an override and the kept folder's log.
    const fs::path sessions = g_tmp_root / "ra-sessions";
    std::error_code ec;
    fs::remove_all(sessions, ec);
    for (const char* d : {"pokered-1", "pokeblue-1-20261214-010203", "pokegold-1", "pokeyellow-1", "empty"})
        fs::create_directories(sessions / d);
    auto put = [](const fs::path& f, const std::string& text) {
        std::error_code e;
        fs::create_directories(f.parent_path(), e);
        std::ofstream(f, std::ios::binary) << text;
    };
    put(sessions / "pokered-1" / "retroarch.cfg", cfg);
    put(sessions / "pokered-1" / "retroarch.cfg.tmp", cfg);
    put(sessions / "pokered-1" / "retroarch.cfg.bak", cfg);
    put(sessions / "pokered-1" / "config" / "Gambatte" / "Gambatte.cfg", cfg);
    put(sessions / "pokeblue-1-20261214-010203" / "retroarch.cfg", cfg);
    put(sessions / "pokeblue-1-20261214-010203" / "logs" / "retroarch.log", "[INFO] token TokenMarker42 seen\n");
    put(sessions / "pokegold-1" / "retroarch.cfg", off);
    put(sessions / "pokegold-1" / "notes.dat", "TokenMarker42"); // neither a config nor a log: left alone
    put(sessions / "pokeyellow-1" / "retroarch.cfg", cfg);       // a game that is starting: skipped
    CHECK(cv::scrub_all_session_dirs(sessions, "TokenMarker42", {"pokeyellow-1"}, nullptr) == 2);
    for (const fs::path f : {sessions / "pokered-1" / "retroarch.cfg", sessions / "pokered-1" / "retroarch.cfg.tmp",
                             sessions / "pokered-1" / "retroarch.cfg.bak", sessions / "pokered-1" / "config" / "Gambatte" / "Gambatte.cfg",
                             sessions / "pokeblue-1-20261214-010203" / "retroarch.cfg"}) {
        // Rewritten without the account, or gone (a .tmp is used up by the rewrite of its config).
        const std::string t = file_text(f);
        CHECK(fs::exists(f) == !t.empty());
        CHECK(t.find("TokenMarker42") == std::string::npos);
        CHECK(!cv::config_holds_account(t));
    }
    CHECK(!file_text(sessions / "pokered-1" / "retroarch.cfg").empty());
    CHECK(file_text(sessions / "pokeblue-1-20261214-010203" / "logs" / "retroarch.log") == "[INFO] token [hidden] seen\n");
    CHECK(file_text(sessions / "pokegold-1" / "retroarch.cfg") == off);
    CHECK(file_text(sessions / "pokegold-1" / "notes.dat") == "TokenMarker42");
    CHECK(file_text(sessions / "pokeyellow-1" / "retroarch.cfg") == cfg);
    CHECK(cv::scrub_all_session_dirs(sessions, "TokenMarker42", {"pokeyellow-1"}, nullptr) == 0);
    CHECK(cv::scrub_all_session_dirs(g_tmp_root / "no-such-folder", "", {}, nullptr) == 0);
    CHECK(cv::scrub_session_dir(sessions / "empty", "", false, nullptr));
    CHECK(cv::scrub_session_dir(sessions / "pokeyellow-1", "", false, nullptr));
    CHECK(!cv::config_holds_account(file_text(sessions / "pokeyellow-1" / "retroarch.cfg")));

    // RetroArch's log kept for Details: the token replaced.
    put(sessions / "pokered-1" / "logs" / "retroarch.log", "a TokenMarker42 b\n");
    CHECK(cv::keep_session_log(sessions / "pokered-1" / "logs" / "retroarch.log", sessions / "kept" / "pokered-1-retroarch.log",
                               "TokenMarker42", nullptr));
    CHECK(file_text(sessions / "kept" / "pokered-1-retroarch.log") == "a [hidden] b\n");
    CHECK(!cv::keep_session_log(sessions / "no-such.log", sessions / "kept" / "x.log", "TokenMarker42", nullptr));

    // A config that cannot be read is a failure, never "clean"; removed only once the game has ended.
    const fs::path locked = sessions / "pokegreen-1" / "retroarch.cfg";
    put(locked, cfg);
    bool can_lock = false;
#ifdef _WIN32
    const HANDLE hold = CreateFileW(locked.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    can_lock = hold != INVALID_HANDLE_VALUE;
#else
    fs::permissions(locked, fs::perms::none, ec);
    can_lock = geteuid() != 0;
#endif
    if (can_lock) {
        std::string err;
        CHECK(!cv::scrub_session_dir(locked.parent_path(), "", false, &err));
        CHECK(!err.empty());
        CHECK(fs::exists(locked));
#ifdef _WIN32
        CHECK(!cv::scrub_session_dir(locked.parent_path(), "", true, &err)); // still held: still a failure
        CloseHandle(hold);
#else
        CHECK(cv::scrub_session_dir(locked.parent_path(), "", true, &err)); // removed: nothing left
        CHECK(!fs::exists(locked));
#endif
    }
    fs::remove_all(sessions / "pokegreen-1", ec);

    // RetroArch's word that the service refused the token: the service's own texts (RAWeb's
    // LoginAction: invalid_credentials from a token, expired_token).
    CHECK(cv::login_refused_in_log("[INFO] [RCHEEVOS] RetroAchievements login failed: Invalid user/token combination.\n"));
    CHECK(cv::login_refused_in_log("x\n[INFO] [RCHEEVOS] RetroAchievements login failed: The access token has expired. Please log in again.\n"));
    CHECK(!cv::login_refused_in_log("[INFO] [RCHEEVOS] RetroAchievements login failed: Failed to connect\n"));
    CHECK(!cv::login_refused_in_log("[INFO] [RCHEEVOS] Unable to communicate with RetroAchievements server\n"));
    CHECK(!cv::login_refused_in_log(""));

    CHECK(cv::redact("login token=TokenMarker42 ok TokenMarker42", "TokenMarker42") == "login token=[hidden] ok [hidden]");
    CHECK(cv::redact("abc", "") == "abc");

    // The pretend service: only plain http on 127.0.0.1, only muted runs on their own data.
    CHECK(cv::test_server_allowed("http://127.0.0.1:5123/dorequest.php", true, true));
    CHECK(cv::test_server_allowed("http://127.0.0.1:5123", true, true));
    CHECK(!cv::test_server_allowed("http://127.0.0.1:5123/dorequest.php", false, true));
    CHECK(!cv::test_server_allowed("http://127.0.0.1:5123/dorequest.php", true, false));
    CHECK(!cv::test_server_allowed("https://retroachievements.org/dorequest.php", true, true));
    CHECK(!cv::test_server_allowed("http://127.0.0.1.evil.example:80/", true, true));
    CHECK(!cv::test_server_allowed("http://127.0.0.10:80/", true, true));
    CHECK(!cv::test_server_allowed("http://localhost:80/", true, true));
    CHECK(!cv::test_server_allowed("http://192.168.1.2:80/", true, true));
    CHECK(!cv::test_server_allowed("http://127.0.0.1:/", true, true));
    CHECK(!cv::test_server_allowed("", true, true));
}

inline void test_account_file() {
    const fs::path root = g_tmp_root / "ra-account";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root);
    const fs::path file = cv::account_file(root);
    CHECK(file.filename() == "retroachievements.dat");
    std::string err;
    CHECK(!cv::load_account(file, &err)); // none yet
    const cv::Account acc{"Red_01", "TokenMarker42"};
#ifdef _WIN32
    CHECK(cv::save_account(file, acc, &err));
    const std::string raw = file_text(file);
    CHECK(!raw.empty());
    CHECK(raw.find("TokenMarker42") == std::string::npos);
    CHECK(raw.find("Red_01") == std::string::npos);
    auto back = cv::load_account(file, &err);
    CHECK(back && back->user == "Red_01" && back->token == "TokenMarker42");
    CHECK(back && back->score == -1 && back->softcore_score == -1); // none given: none kept
    {
        cv::Account scored = acc;
        scored.score = 4880;
        scored.softcore_score = 310;
        CHECK(cv::save_account(file, scored, &err));
        auto with = cv::load_account(file, &err);
        CHECK(with && with->score == 4880 && with->softcore_score == 310);
    }
    // Another Windows user's file (or a damaged one) is not an account.
    std::string broken = raw;
    broken[broken.size() / 2] ^= 0x5A;
    std::ofstream(file, std::ios::binary) << broken;
    err.clear();
    CHECK(!cv::load_account(file, &err));
    CHECK(!err.empty());
    CHECK(cv::save_account(file, acc, &err));
    std::vector<uint8_t> plain{1, 2, 3}, sealed, again;
    CHECK(platform::protect_for_user(plain, &sealed) && platform::unprotect_for_user(sealed, &again) && again == plain);
#else
    // No store for secrets here: nothing is written, never in plain text.
    CHECK(!cv::save_account(file, acc, &err));
    CHECK(!fs::exists(file));
#endif
    CHECK(!cv::save_account(file, cv::Account{"Red", "bad token"}, &err));
    CHECK(cv::forget_account(file, &err));
    CHECK(!fs::exists(file));
    CHECK(!fs::exists(fs::path(file).concat(".tmp")));
    CHECK(cv::forget_account(file, &err)); // nothing there: still nothing left
    CHECK(!cv::load_account(file, &err));
    std::vector<uint8_t> w{9, 9};
    platform::wipe(w);
    CHECK(w.empty());
}

// Hardcore is the default (a first start and an older config file); casual is kept.
// The note after a sign-in that subsets load with the game: once (kept in the config), only after a
// sign-in that worked; the pages it and the panel open on the site (the game's own id).
inline void test_subsets_note() {
    CHECK(cv::subsets_note_due(true, false));
    CHECK(!cv::subsets_note_due(true, true));
    CHECK(!cv::subsets_note_due(false, false));
    CHECK(std::string(cv::kSettingsPageUrl) == "https://retroachievements.org/settings");
    CHECK(cv::game_page_url(724) == "https://retroachievements.org/game/724");
    const fs::path d = fresh_dir("subsets-note");
    std::string err;
    app::Config c;
    c.profile_name = "Ash";
    CHECK(!c.subsets_note_shown);
    CHECK(app::save_config(d / "config.json", c, &err));
    app::Config back;
    CHECK(app::load_config(d / "config.json", &back, &err) && !back.subsets_note_shown);
    c.subsets_note_shown = true; // shown once: kept, so the next sign-in does not show it again
    CHECK(app::save_config(d / "config.json", c, &err));
    CHECK(app::load_config(d / "config.json", &back, &err) && back.subsets_note_shown && !cv::subsets_note_due(true, back.subsets_note_shown));
}

// The first run's steps: the RetroAchievements step after the ROMs folder, then the firewall; its
// sign-in optional (Skip always there until signed in), and Next once the account is there.
inline void test_onboarding_steps() {
    namespace ob = app::onboard;
    CHECK(ob::kSteps == 5);
    CHECK(ob::step_at(0) == ob::Step::Name && ob::step_at(1) == ob::Step::Runtime && ob::step_at(2) == ob::Step::Roms &&
          ob::step_at(3) == ob::Step::Achievements && ob::step_at(4) == ob::Step::Firewall);
    CHECK(ob::step_at(-3) == ob::Step::Name && ob::step_at(9) == ob::Step::Firewall);
    for (int i = 0; i < ob::kSteps; i++) CHECK(ob::index_of(ob::step_at(i)) == i);
    CHECK(ob::next_step(ob::index_of(ob::Step::Roms)) == ob::index_of(ob::Step::Achievements));
    CHECK(ob::next_step(ob::index_of(ob::Step::Achievements)) == ob::index_of(ob::Step::Firewall));
    CHECK(ob::next_step(ob::index_of(ob::Step::Firewall)) == -1); // the last: the steps are done
    CHECK(ob::back_step(ob::index_of(ob::Step::Achievements)) == ob::index_of(ob::Step::Roms));
    CHECK(ob::back_step(ob::index_of(ob::Step::Firewall)) == ob::index_of(ob::Step::Achievements));
    CHECK(ob::back_step(0) == 0);
    CHECK(ob::start_step(false, "setup-achievements") == 0); // no profile: the name first, whatever is asked
    CHECK(ob::start_step(true, "") == ob::index_of(ob::Step::Runtime));
    CHECK(ob::start_step(true, "setup-runtime") == ob::index_of(ob::Step::Runtime));
    CHECK(ob::start_step(true, "setup-achievements") == ob::index_of(ob::Step::Achievements));
    CHECK(ob::start_step(true, "setup-firewall") == ob::index_of(ob::Step::Firewall));
    CHECK(ob::start_step(true, "setup-firewall-continue") == ob::index_of(ob::Step::Firewall));
    CHECK(ob::opens_setup("setup-achievements") && ob::opens_setup("setup-firewall-continue") && !ob::opens_setup("settings"));

    using V = ob::RaView;
    using P = ob::RaPress;
    using A = ob::RaAction;
    CHECK(ob::ra_view(false, false, false) == V::Pitch);
    CHECK(ob::ra_view(false, true, false) == V::SigningIn && ob::ra_view(false, true, true) == V::SigningIn);
    CHECK(ob::ra_view(false, false, true) == V::Failed);
    CHECK(ob::ra_view(true, false, true) == V::SignedIn && ob::ra_view(true, true, false) == V::SignedIn);
    for (V v : {V::Pitch, V::SigningIn, V::Failed}) {
        CHECK(ob::ra_primary(v) == ob::RaPrimary::SignIn);
        CHECK(ob::ra_skip_shown(v));
        CHECK(ob::ra_action(v, P::Skip) == A::Leave); // never blocks the first run, offline or not
    }
    CHECK(ob::ra_primary(V::SignedIn) == ob::RaPrimary::Next && !ob::ra_skip_shown(V::SignedIn));
    CHECK(ob::ra_action(V::Pitch, P::Primary) == A::OpenSignIn);
    CHECK(ob::ra_action(V::Failed, P::Primary) == A::OpenSignIn); // try again
    CHECK(ob::ra_action(V::SigningIn, P::Primary) == A::None);
    CHECK(ob::ra_action(V::SignedIn, P::Primary) == A::Leave);
    CHECK(ob::ra_action(V::Pitch, P::CreateAccount) == A::OpenCreatePage && ob::ra_action(V::Failed, P::CreateAccount) == A::OpenCreatePage);
    CHECK(ob::ra_action(V::SignedIn, P::CreateAccount) == A::None && ob::ra_action(V::SignedIn, P::Skip) == A::None);
    CHECK(std::string(ob::kCreateAccountUrl) == "https://retroachievements.org/createaccount.php");
}

inline void test_hardcore_setting() {
    const fs::path d = g_tmp_root / "ra-config";
    std::error_code ec;
    fs::remove_all(d, ec);
    fs::create_directories(d);
    app::Config fresh;
    CHECK(fresh.achievements_hardcore);
    std::string err;
    app::Config c;
    CHECK(!app::load_config(d / "config.json", &c, &err)); // first start: no file
    CHECK(c.achievements_hardcore);
    std::ofstream(d / "config.json", std::ios::binary) << "{\"profileName\":\"Red\",\"theme\":\"pokeball\"}";
    app::Config legacy;
    legacy.achievements_hardcore = false;
    CHECK(app::load_config(d / "config.json", &legacy, &err));
    CHECK(legacy.achievements_hardcore);
    app::Config casual;
    casual.profile_name = "Red";
    casual.achievements_hardcore = false;
    CHECK(app::save_config(d / "config.json", casual, &err));
    app::Config back;
    CHECK(app::load_config(d / "config.json", &back, &err));
    CHECK(!back.achievements_hardcore);
    back.achievements_hardcore = true;
    CHECK(app::save_config(d / "config.json", back, &err));
    app::Config again;
    again.achievements_hardcore = false;
    CHECK(app::load_config(d / "config.json", &again, &err));
    CHECK(again.achievements_hardcore);
}

#ifdef _WIN32
// The whole sign-in against the pretend service on 127.0.0.1.
inline void test_sign_in_loopback() {
    const std::string password_marker = "Pw-Marker&7x !";
    std::string mode = "ok";
    fake_account::Server server([&](const fake_account::Request& r) -> fake_account::Answer {
        if (mode == "ok") return {200, R"({"Success":true,"User":"Red_01","Token":"TokenMarker42","Score":0})"};
        if (mode == "wrong") return {401, R"({"Success":false,"Error":"Invalid User/Password combination. Please try again","Code":"invalid_credentials"})"};
        if (mode == "500") return {500, "<html>oops</html>", "text/html"};
        if (mode == "malformed") return {200, "{\"Success\":true,\"User\":"};
        return {200, "{}"};
    });
    const uint16_t port = server.start();
    CHECK(port != 0);
    platform::HttpAbort none;

    std::string pw = password_marker;
    auto r = cv::sign_in(server.url(), "Red_01", pw, none);
    CHECK(r.result == cv::LoginResult::Ok);
    CHECK(r.account.token == "TokenMarker42");
    CHECK(pw.empty()); // cleared once the request was built
    CHECK(r.detail.find(password_marker) == std::string::npos);
    const auto reqs = server.requests();
    CHECK(reqs.size() == 1);
    if (!reqs.empty()) {
        CHECK(reqs[0].method == "POST");
        CHECK(reqs[0].path == "/dorequest.php");
        CHECK(reqs[0].user_agent == cv::kUserAgent);
        CHECK(reqs[0].content_type.find("application/x-www-form-urlencoded") == 0);
        CHECK(reqs[0].body == cv::login_form("Red_01", password_marker)); // the password only in the body
    }

    mode = "wrong";
    pw = password_marker;
    r = cv::sign_in(server.url(), "Red_01", pw, none);
    CHECK(r.result == cv::LoginResult::WrongPassword);
    CHECK(r.account.token.empty());
    mode = "500";
    pw = password_marker;
    CHECK(cv::sign_in(server.url(), "Red_01", pw, none).result == cv::LoginResult::Server);
    mode = "malformed";
    pw = password_marker;
    CHECK(cv::sign_in(server.url(), "Red_01", pw, none).result == cv::LoginResult::Malformed);

    // A redirect is never followed: the second place hears nothing.
    fake_account::Server elsewhere([&](const fake_account::Request&) -> fake_account::Answer {
        return {200, R"({"Success":true,"User":"Red_01","Token":"Elsewhere1"})"};
    });
    const uint16_t other = elsewhere.start();
    CHECK(other != 0);
    mode = "redirect";
    fake_account::Server mover([&](const fake_account::Request&) -> fake_account::Answer {
        fake_account::Answer a{307, "", "text/plain"};
        a.location = elsewhere.url();
        return a;
    });
    CHECK(mover.start() != 0);
    pw = password_marker;
    platform::HttpAbort none2;
    const platform::HttpReply moved = platform::http_post_form(mover.url(), cv::login_form("Red_01", "x"), cv::kUserAgent, none2);
    CHECK(moved.result != platform::HttpResult::Ok);
    CHECK(moved.status == 307);
    CHECK(cv::sign_in(mover.url(), "Red_01", pw, none).result != cv::LoginResult::Ok);
    CHECK(elsewhere.requests().empty());
    mover.stop();
    elsewhere.stop();

    // Plain http goes nowhere but this PC.
    platform::HttpAbort none3;
    const platform::HttpReply plain = platform::http_post_form("http://retroachievements.invalid/dorequest.php", "r=x", cv::kUserAgent, none3);
    CHECK(plain.result == platform::HttpResult::HttpError);
    CHECK(plain.status == 0);
    CHECK(plain.detail.find("not https") != std::string::npos);

    // The job: on its own thread, done once the answer came; the caller's password cleared.
    mode = "ok";
    {
        std::string typed = password_marker;
        cv::LoginJob job(server.url(), "Red_01", typed);
        CHECK(typed.empty());
        for (int i = 0; i < 300 && !job.done(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        CHECK(job.done());
        CHECK(job.reply().result == cv::LoginResult::Ok);
    }
    server.stop();

    // A service that takes the request and never answers: Cancel closes the request at once.
    std::atomic<bool> release{false};
    fake_account::Server silent([&](const fake_account::Request&) -> fake_account::Answer {
        for (int i = 0; i < 400 && !release; i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        return {200, "{}"};
    });
    CHECK(silent.start() != 0);
    {
        platform::HttpAbort abort;
        std::thread stopper([&] {
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            abort.abort();
        });
        pw = password_marker;
        const auto t1 = std::chrono::steady_clock::now();
        const auto cancelled = cv::sign_in(silent.url(), "Red_01", pw, abort);
        const auto waited = std::chrono::steady_clock::now() - t1;
        stopper.join();
        CHECK(cancelled.result == cv::LoginResult::Cancelled);
        CHECK(waited < std::chrono::milliseconds(1500));
        CHECK(pw.empty());
    }
    {
        // The job dropped while it waits: the destructor does not wait either.
        std::string typed = password_marker;
        const auto t2 = std::chrono::steady_clock::now();
        {
            cv::LoginJob job(silent.url(), "Red_01", typed);
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
        CHECK(std::chrono::steady_clock::now() - t2 < std::chrono::milliseconds(1000));
    }
    release = true;
    silent.stop();

    // No connection: the port is closed now.
    pw = password_marker;
    const auto t0 = std::chrono::steady_clock::now();
    r = cv::sign_in("http://127.0.0.1:" + std::to_string(port) + "/dorequest.php", "Red_01", pw, none);
    CHECK(r.result == cv::LoginResult::Offline);
    CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(10));
    // Cancelled before sending.
    platform::HttpAbort early;
    early.abort();
    pw = password_marker;
    CHECK(cv::sign_in("http://127.0.0.1:" + std::to_string(port) + "/dorequest.php", "Red_01", pw, early).result ==
          cv::LoginResult::Cancelled);
    // Nothing of the password reached the test's log.
    CHECK(file_text(platform::log_path()).find("Pw-Marker") == std::string::npos);
}
#endif

} // namespace achievements_tests
