// What the signed-in player has unlocked: the unlock lines of RetroArch's log (read as the log
// grows), the requests for a game's list and its unlocks, what their answers mean, the whole
// look at the service with a pretend poster, the view's file (no account name, no token), and on
// Windows the same look against a pretend service on 127.0.0.1 with an answer larger than a
// sign-in's. Nothing here reaches the real service. Included by test_main.cpp.
#pragma once

#include <chrono>
#include <optional>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "app/AchievementProgress.hpp"
#include "app/Catalogue.hpp"
#include "app/TrainerCard.hpp"
#include "fake_account_server.hpp"

namespace achievement_progress_tests {

using namespace pv;
namespace cv = app::cheevos;

// Lines as RetroArch 1.22.2 writes them at log level 1 (rc_client's messages through RARCH_LOG).
inline const char* kSampleLog =
    "[INFO] [RCHEEVOS] Load started, hardcore active\r\n"
    "[INFO] [RCHEEVOS] Identified game: 515 \"Pokemon Red Version | Pokemon Blue Version\" (3d45c1ee9abd5738df46d2bdda8b57dc)\n"
    "[INFO] [RCHEEVOS] Game 515 loaded, hardcore enabled\n"
    "[INFO] [RCHEEVOS] Awarding achievement 4401: Boulder Badge\n"
    "[INFO] [RCHEEVOS] Achievement 4401 awarded, new score: 10\n"
    "[INFO] [RCHEEVOS] Awarding achievement 4402: It's Super Effective: Again!\r\n"
    "[INFO] [RCHEEVOS] Awarding achievement x12: not a number\n"
    "[INFO] [RCHEEVOS] Awarding achievement 0: zero\n"
    "[INFO] [RCHEEVOS] Awarding achievement 77 missing colon\n";

inline void test_unlock_lines() {
    const auto u = cv::unlocks_in_log(kSampleLog);
    CHECK(u.size() == 2);
    if (u.size() == 2) {
        CHECK(u[0].id == 4401 && u[0].title == "Boulder Badge");
        CHECK(u[1].id == 4402 && u[1].title == "It's Super Effective: Again!"); // the first ": " splits; \r dropped
    }
    CHECK(cv::unlocks_in_log("[INFO] [RCHEEVOS] Achievement 4401 awarded, new score: 10\n").empty());
    CHECK(cv::unlocks_in_log("").empty());
    // A control character in a title does not reach the toast or host.log as one.
    const auto c = cv::unlocks_in_log("[RCHEEVOS] Awarding achievement 9: A\tB\n");
    CHECK(c.size() == 1 && c[0].title == "A B");
    // Hardcore as the log says it, line by line (RetroArch can pause it while a game runs).
    bool hc = false;
    const auto h = cv::unlocks_in_log(kSampleLog, &hc);
    CHECK(h.size() == 2 && h[0].hardcore && h[1].hardcore && hc);
    const auto p = cv::unlocks_in_log("[INFO] [RCHEEVOS] Awarding achievement 5: A\n"
                                      "[INFO] [RCHEEVOS] No runtime logic for game, pausing hardcore\n"
                                      "[INFO] [RCHEEVOS] Awarding achievement 6: B\n"
                                      "[INFO] [RCHEEVOS] Hardcore enabled\n"
                                      "[INFO] [RCHEEVOS] Awarding achievement 7: C\n"
                                      "[INFO] [RCHEEVOS] Hardcore disabled\n"
                                      "[INFO] [RCHEEVOS] Awarding achievement 8: D\n", &hc);
    CHECK(p.size() == 4 && p[0].hardcore && !p[1].hardcore && p[2].hardcore && !p[3].hardcore && !hc);
    bool off = true;
    CHECK(cv::unlocks_in_log("[INFO] [RCHEEVOS] Load started, hardcore not active\n[RCHEEVOS] Awarding achievement 9: E\n", &off)[0].hardcore == false);
    CHECK(cv::unlocks_in_log("[INFO] [RCHEEVOS] Game 515 loaded, hardcore disabled\n", &off).empty() && !off);
}

// Titles for one line: cut between characters, never in one; controls become spaces.
inline void test_one_line() {
    const std::string jp = "\xE3\x83\x9D\xE3\x82\xB1\xE3\x83\xA2\xE3\x83\xB3"; // ポケモン, 12 bytes
    CHECK(cv::one_line(jp, 12) == jp);
    CHECK(cv::one_line(jp, 11) == jp.substr(0, 9)); // three characters, not three and a half
    CHECK(cv::one_line(jp, 2).empty());
    std::string long_title;
    for (int i = 0; i < 80; i++) long_title += jp;
    const std::string cut = cv::one_line(long_title, 200);
    CHECK(cut.size() == 198 && cut.size() % 3 == 0);
    const auto u = cv::unlocks_in_log("[RCHEEVOS] Awarding achievement 3: " + long_title + "\n");
    CHECK(u.size() == 1 && u[0].title.size() <= 200 && u[0].title.size() % 3 == 0);
    CHECK(cv::one_line("a\x01" "b\x7F" "c\xC2\x85" "d", 50) == "a b c d");           // C0, DEL, C1 (NEL)
    CHECK(cv::one_line("x\xE2\x80\xAEy\xE2\x81\xA6z", 50) == "x y z");          // RLO, LRI
    CHECK(cv::one_line("ok\xE3\x83", 50) == "ok??");                               // half a character: each byte a ?
}

inline void test_log_tail() {
    const fs::path dir = fresh_dir("ra-tail");
    const fs::path log = dir / "retroarch.log";
    cv::LogTail tail;
    CHECK(tail.read_new(log).empty()); // no file yet
    {
        std::ofstream f(log, std::ios::binary);
        f << "[INFO] first line\n[INFO] [RCHEEVOS] Awarding achievement 12: Hal";
    }
    CHECK(tail.read_new(log) == "[INFO] first line\n"); // only complete lines
    CHECK(tail.read_new(log).empty());
    {
        std::ofstream f(log, std::ios::binary | std::ios::app);
        f << "f a line\n";
    }
    const std::string next = tail.read_new(log);
    CHECK(next == "[INFO] [RCHEEVOS] Awarding achievement 12: Half a line\n");
    CHECK(cv::unlocks_in_log(next).size() == 1);
    // A new, shorter log is read from its start.
    {
        std::ofstream f(log, std::ios::binary);
        f << "[INFO] new\n";
    }
    CHECK(tail.read_new(log) == "[INFO] new\n");
    // The whole sample, line by line as it grows: each unlock once.
    {
        std::ofstream f(log, std::ios::binary);
    }
    cv::LogTail t2;
    std::vector<cv::Unlock> seen;
    const std::string all = kSampleLog;
    for (size_t i = 0; i < all.size(); i += 37) {
        std::ofstream(log, std::ios::binary | std::ios::app) << all.substr(i, 37);
        for (const auto& u : cv::unlocks_in_log(t2.read_new(log))) seen.push_back(u);
    }
    CHECK(seen.size() == 2);
    // A new log as long as the old one: its first bytes differ, read from its start.
    {
        std::ofstream f(log, std::ios::binary);
        f << "[INFO] AAAA\n";
    }
    cv::LogTail t3;
    CHECK(t3.read_new(log) == "[INFO] AAAA\n");
    {
        std::ofstream f(log, std::ios::binary);
        f << "[INFO] BBBB\n[INFO] next\n";
    }
    CHECK(t3.read_new(log) == "[INFO] BBBB\n[INFO] next\n");
    // The last look: a final line without its newline comes too, once.
    {
        std::ofstream f(log, std::ios::binary | std::ios::app);
        f << "[INFO] [RCHEEVOS] Awarding achievement 31: Last";
    }
    CHECK(t3.read_new(log).empty());
    CHECK(t3.read_new(log, true) == "[INFO] [RCHEEVOS] Awarding achievement 31: Last\n");
    CHECK(t3.read_new(log, true).empty());
    // An over-long line is dropped up to its end; the next line is read whole.
    {
        std::ofstream f(log, std::ios::binary);
    }
    cv::LogTail t4;
    CHECK(t4.read_new(log).empty());
    {
        std::ofstream f(log, std::ios::binary | std::ios::app);
        f << "[INFO] " << std::string(70 * 1024, 'x');
    }
    CHECK(t4.read_new(log).empty());
    {
        std::ofstream f(log, std::ios::binary | std::ios::app);
        f << std::string(100, 'y') << " tail of the long line\n[INFO] [RCHEEVOS] Awarding achievement 32: After\n";
    }
    CHECK(t4.read_new(log) == "[INFO] [RCHEEVOS] Awarding achievement 32: After\n");
    // More than one read's worth: read until nothing is left, as at a game's end.
    {
        std::ofstream f(log, std::ios::binary);
        for (int i = 0; i < 30000; i++) f << "[INFO] filler line " << i << " ........................................\n";
        f << "[INFO] [RCHEEVOS] Awarding achievement 33: Deep";
    }
    cv::LogTail t5;
    std::string got;
    for (int i = 0; i < 64; i++) {
        const std::string part = t5.read_new(log, true);
        if (part.empty()) break;
        got += part;
    }
    CHECK(cv::unlocks_in_log(got).size() == 1);
}

inline const char* kSetsAnswer = R"({"Success":true,"GameId":515,"Title":"Pokemon Red Version | Pokemon Blue Version","ConsoleId":4,
"ImageIconUrl":"http://127.0.0.1/x.png","RichPresenceGameId":515,"RichPresencePatch":"",
"Sets":[{"AchievementSetId":1,"GameId":515,"Title":"","Type":"core","ImageIconUrl":"",
"Achievements":[
 {"ID":4401,"Title":"Boulder Badge","Description":"Beat Brock","Flags":3,"Points":10,"MemAddr":"0xH1234=1","BadgeName":"1","Author":"a","Created":1,"Modified":1,"Type":""},
 {"ID":4402,"Title":"Cascade Badge","Description":"Beat Misty","Flags":3,"Points":10,"MemAddr":"0xH1235=1","BadgeName":"2","Author":"a","Created":1,"Modified":1,"Type":"progression"},
 {"ID":4403,"Title":"Unpublished","Description":"x","Flags":5,"Points":5,"MemAddr":"0","BadgeName":"3","Author":"a","Created":1,"Modified":1},
 {"ID":101000001,"Title":"Warning: Unknown Emulator","Description":"Hardcore unlocks cannot be earned","Flags":3,"Points":0,"MemAddr":"0=1","BadgeName":"0","Author":"","Created":1,"Modified":1},
 {"ID":4404,"Title":"Champion","Description":"Beat the Elite Four","Flags":3,"Points":25,"MemAddr":"0xH1236=1","BadgeName":"4","Author":"a","Created":1,"Modified":1}
],"Leaderboards":[]},
{"AchievementSetId":2,"GameId":9999,"Title":"Bonus","Type":"bonus","ImageIconUrl":"",
"Achievements":[{"ID":9001,"Title":"Bonus one","Description":"x","Flags":3,"Points":5,"MemAddr":"0","BadgeName":"5","Author":"a","Created":1,"Modified":1}],
"Leaderboards":[]}]})";

inline void test_requests_and_replies() {
    const cv::Account acc{"Red_01", "Tok42"};
    CHECK(cv::sets_form(acc, "3d45c1ee9abd5738df46d2bdda8b57dc") ==
          "r=achievementsets&u=Red_01&t=Tok42&m=3d45c1ee9abd5738df46d2bdda8b57dc&f=3");
    CHECK(cv::unlocks_form(acc, 515, false) == "r=unlocks&u=Red_01&t=Tok42&g=515&h=0");
    CHECK(cv::unlocks_form(acc, 515, true) == "r=unlocks&u=Red_01&t=Tok42&g=515&h=1");
    CHECK(cv::unlocks_form({"A b", "T&k"}, 1, true) == "r=unlocks&u=A%20b&t=T%26k&g=1&h=1");

    cv::GameProgress g;
    std::string detail;
    CHECK(cv::read_sets_reply(200, kSetsAnswer, g, &detail) == cv::FetchResult::Ok);
    CHECK(g.ra_id == 515);
    CHECK(g.title == "Pokemon Red Version | Pokemon Blue Version");
    // Published achievements of the game's own set; no warning entry, no unpublished one; the bonus
    // set is a subset of its own, never in the game's list.
    CHECK(g.achievements.size() == 3);
    CHECK(g.subsets_known && g.subsets.size() == 1 && g.subsets[0].title == "Bonus" && g.subsets[0].achievements.size() == 1);
    if (g.achievements.size() == 3) {
        CHECK(g.achievements[0].id == 4401 && g.achievements[0].title == "Boulder Badge" && g.achievements[0].description == "Beat Brock");
        CHECK(g.achievements[1].id == 4402 && g.achievements[2].id == 4404 && g.achievements[2].points == 25);
    }
    CHECK(g.points() == 45);
    CHECK(detail.find("3 achievements") != std::string::npos);

    cv::GameProgress unknown;
    CHECK(cv::read_sets_reply(404, R"({"Success":false,"Status":404,"Code":"not_found","Error":"Unknown game."})", unknown, &detail) ==
          cv::FetchResult::Ok);
    CHECK(unknown.ra_id == 0 && unknown.achievements.empty());
    CHECK(cv::read_sets_reply(401, R"({"Success":false,"Status":401,"Code":"invalid_credentials","Error":"Invalid user/token combination."})", g,
                              &detail) == cv::FetchResult::Refused);
    CHECK(detail.find("invalid_credentials") != std::string::npos);
    CHECK(cv::read_sets_reply(401, R"({"Success":false,"Code":"expired_token","Error":"The access token has expired. Please log in again."})", g,
                              &detail) == cv::FetchResult::Refused);
    CHECK(cv::read_sets_reply(403, R"({"Success":false,"Code":"access_denied","Error":"Access denied."})", g, &detail) == cv::FetchResult::Server);
    CHECK(cv::read_sets_reply(200, "{\"Success\":true,", g, &detail) == cv::FetchResult::Malformed);
    CHECK(cv::read_sets_reply(500, "<html>oops</html>", g, &detail) == cv::FetchResult::Server);
    CHECK(cv::read_sets_reply(200, R"({"Success":true,"GameId":0,"Sets":[]})", g, &detail) == cv::FetchResult::Malformed);

    std::vector<uint32_t> ids;
    CHECK(cv::read_unlocks_reply(200, R"({"Success":true,"GameID":515,"HardcoreMode":false,"UserUnlocks":[4401,101000001]})", ids, &detail) ==
          cv::FetchResult::Ok);
    CHECK(ids.size() == 2 && ids[0] == 4401);
    CHECK(cv::read_unlocks_reply(200, R"({"Success":true,"UserUnlocks":"x"})", ids, &detail) == cv::FetchResult::Malformed);
    CHECK(cv::read_unlocks_reply(401, R"({"Success":false,"Code":"invalid_credentials","Error":"Invalid user/token combination."})", ids,
                                 &detail) == cv::FetchResult::Refused);
    CHECK(detail.find("Tok42") == std::string::npos);

    // HTTP 401 is a refused sign-in whatever its body says.
    CHECK(cv::read_sets_reply(401, "<html>Unauthorized</html>", g, &detail) == cv::FetchResult::Refused);
    CHECK(cv::read_unlocks_reply(401, R"({"Success":false,"Code":"something_else"})", ids, &detail) == cv::FetchResult::Refused);
    // Flags and ids as strings, the set's type in other letters: read the same.
    cv::GameProgress s2;
    CHECK(cv::read_sets_reply(200, R"({"Success":true,"GameId":"515","Title":"T","Sets":[{"Type":"Core","Achievements":[
        {"ID":"4401","Title":"A","Description":"","Flags":"3","Points":"10"},
        {"ID":"4402","Title":"B","Description":"","Flags":"5","Points":5},
        {"ID":4401,"Title":"A again","Description":"","Flags":3,"Points":10}]}]})", s2, &detail) == cv::FetchResult::Ok);
    CHECK(s2.ra_id == 515 && s2.achievements.size() == 1 && s2.achievements[0].points == 10);
}

// What the transport said, before any body is read.
inline void test_transport_results() {
    using R = platform::HttpResult;
    struct Case {
        R result;
        int status;
        bool secure, too_long;
        cv::FetchResult want;
    };
    const Case cases[] = {
        {R::Ok, 200, false, false, cv::FetchResult::Ok},
        {R::NotFound, 404, false, false, cv::FetchResult::Ok}, // the body decides
        {R::HttpError, 401, false, false, cv::FetchResult::Ok},
        {R::Cancelled, 0, false, false, cv::FetchResult::Cancelled},
        {R::Offline, 0, false, false, cv::FetchResult::Offline},
        {R::Unsupported, 0, false, false, cv::FetchResult::Offline},
        {R::Stopped, 0, false, false, cv::FetchResult::Server},
        {R::HttpError, 0, false, false, cv::FetchResult::Server},
        {R::HttpError, 0, true, false, cv::FetchResult::Secure},
        {R::HttpError, 200, false, true, cv::FetchResult::TooLong},
        {R::Cancelled, 200, false, true, cv::FetchResult::Cancelled},
    };
    for (const Case& c : cases) {
        platform::HttpReply h;
        h.result = c.result;
        h.status = c.status;
        h.secure_failure = c.secure;
        h.too_long = c.too_long;
        CHECK(cv::fetch_result_of(h, nullptr) == c.want);
    }
}

// A pretend service as a poster: what it was asked, and canned answers.
struct Canned {
    std::vector<std::string> asked;
    std::string mode = "ok";
    platform::HttpReply operator()(const std::string& form) {
        asked.push_back(form);
        platform::HttpReply h;
        h.result = platform::HttpResult::Ok;
        h.status = 200;
        if (mode == "echo") { // an error that repeats what it was sent
            h.status = 500;
            h.body = R"({"Success":false,"Code":"oops","Error":"bad request: )" + form + R"("})";
            return h;
        }
        if (mode == "secure") {
            h.result = platform::HttpResult::HttpError;
            h.status = 0;
            h.secure_failure = true;
            h.detail = "send: 12175";
            return h;
        }
        if (mode == "red-broken" && form.find("3d45c1ee") != std::string::npos) {
            h.status = 200;
            h.body = "{\"Success\":tru";
            return h;
        }
        if (mode == "offline") {
            h.result = platform::HttpResult::Offline;
            h.status = 0;
            h.detail = "cannot connect";
            return h;
        }
        if (form.find("r=achievementsets") == 0) {
            if (form.find("m=3d45c1ee9abd5738df46d2bdda8b57dc") != std::string::npos) h.body = kSetsAnswer;
            else h.status = 404, h.body = R"({"Success":false,"Status":404,"Code":"not_found","Error":"Unknown game."})";
            return h;
        }
        if (mode == "refused") {
            h.status = 401;
            h.body = R"({"Success":false,"Code":"expired_token","Error":"The access token has expired. Please log in again."})";
            return h;
        }
        const bool hard = form.find("&h=1") != std::string::npos;
        h.body = hard ? R"({"Success":true,"GameID":515,"HardcoreMode":true,"UserUnlocks":[4401]})"
                      : R"({"Success":true,"GameID":515,"HardcoreMode":false,"UserUnlocks":[4401,4402,101000001]})";
        return h;
    }
};

inline void test_fetch_progress() {
    const cv::Account acc{"Red_01", "Tok42"};
    const std::vector<cv::GameAsk> games{{"pokered", "3d45c1ee9abd5738df46d2bdda8b57dc"}, {"pokeblue", "50927e843568814f7ed45ec4f944bd8b"}};
    Canned svc;
    auto r = cv::fetch_progress([&](const std::string& f) { return svc(f); }, acc, games);
    CHECK(r.result == cv::FetchResult::Ok);
    CHECK(r.games.size() == 2);
    CHECK(svc.asked.size() == 4); // Red: set, casual and hardcore unlocks; Blue: its set only (unknown here)
    if (r.games.size() == 2) {
        const cv::GameProgress& red = r.games[0];
        CHECK(red.game == "pokered" && red.ra_id == 515 && red.unlocks_known);
        CHECK(red.unlocked() == 2 && red.unlocked_hardcore() == 1);
        CHECK(red.points_unlocked() == 20);
        if (red.achievements.size() == 3) {
            CHECK(red.achievements[0].unlocked && red.achievements[0].hardcore);
            CHECK(red.achievements[1].unlocked && !red.achievements[1].hardcore);
            CHECK(!red.achievements[2].unlocked);
        }
        CHECK(r.games[1].game == "pokeblue" && r.games[1].ra_id == 0 && r.games[1].achievements.empty());
    }
    svc = Canned{};
    svc.mode = "refused";
    r = cv::fetch_progress([&](const std::string& f) { return svc(f); }, acc, games);
    CHECK(r.result == cv::FetchResult::Refused);
    CHECK(r.games.empty());
    CHECK(r.detail.find("Tok42") == std::string::npos);
    svc = Canned{};
    svc.mode = "offline";
    r = cv::fetch_progress([&](const std::string& f) { return svc(f); }, acc, games);
    CHECK(r.result == cv::FetchResult::Offline);
    CHECK(svc.asked.size() == 1); // stops at the first failure
    // Nothing to ask: nothing asked.
    svc = Canned{};
    r = cv::fetch_progress([&](const std::string& f) { return svc(f); }, acc, {});
    CHECK(r.result == cv::FetchResult::Ok && r.games.empty() && svc.asked.empty());
    // One game answered badly: marked, and the others are still asked.
    svc = Canned{};
    svc.mode = "red-broken";
    r = cv::fetch_progress([&](const std::string& f) { return svc(f); }, acc, games);
    CHECK(r.result == cv::FetchResult::Ok && r.games.size() == 2);
    CHECK(svc.asked.size() == 2);
    if (r.games.size() == 2) CHECK(r.games[0].failed && !r.games[0].unlocks_known && !r.games[1].failed);
    CHECK(r.game_failure == cv::FetchResult::Malformed);
    // A failed secure connection ends the look, with its own result.
    svc = Canned{};
    svc.mode = "secure";
    r = cv::fetch_progress([&](const std::string& f) { return svc(f); }, acc, games);
    CHECK(r.result == cv::FetchResult::Secure && svc.asked.size() == 1);
    // Out of time: no more asked.
    svc = Canned{};
    int looks = 0;
    r = cv::fetch_progress([&](const std::string& f) { return svc(f); }, acc, games, [&] { return ++looks > 1; });
    CHECK(r.result == cv::FetchResult::TimedOut && r.games.size() == 1 && svc.asked.size() == 3);
    // An error that repeats the request: the token never reaches the detail (host.log).
    svc = Canned{};
    svc.mode = "echo";
    r = cv::fetch_progress([&](const std::string& f) { return svc(f); }, acc, games);
    CHECK(r.detail.find("Tok42") == std::string::npos);
    CHECK(!r.detail.empty());
}

// A set list as the service gives it for a game with two bonus subsets (made-up names and ids, the
// shape of a real answer: the core set's Title is null, each subset has its own GameId and set id).
inline const char* kSubsetsAnswer = R"({"Success":true,"GameId":515,"Title":"Pokemon Red Version","ConsoleId":4,"ImageIconUrl":"",
"RichPresenceGameId":515,"RichPresencePatch":"","Warning":"The server does not recognize this client.",
"Sets":[{"Title":null,"Type":"core","AchievementSetId":1,"GameId":515,"ImageIconUrl":"","Achievements":[
 {"ID":4401,"Title":"Boulder Badge","Description":"Beat Brock","Flags":3,"Points":10,"BadgeName":"1","Type":"progression"},
 {"ID":4402,"Title":"Champion","Description":"Beat the Elite Four","Flags":3,"Points":25,"BadgeName":"2","Type":"win_condition"},
 {"ID":101000001,"Title":"Warning: Unknown Emulator","Description":"x","Flags":3,"Points":0,"BadgeName":"0"}],"Leaderboards":[]},
 {"Title":"Long Walk Challenge Showcase","Type":"bonus","AchievementSetId":70,"GameId":9001,"ImageIconUrl":"","Achievements":[
 {"ID":9101,"Title":"First step","Description":"Walk","Flags":3,"Points":5,"BadgeName":"9","Type":null},
 {"ID":9102,"Title":"Second step","Description":"Walk on","Flags":3,"Points":10,"BadgeName":"10"},
 {"ID":101000001,"Title":"Warning","Description":"x","Flags":3,"Points":0,"BadgeName":"0"},
 {"ID":9103,"Title":"Draft","Description":"x","Flags":5,"Points":1,"BadgeName":"11"}],"Leaderboards":[]},
 {"Title":"Odd Things","Type":"bonus","AchievementSetId":71,"GameId":9002,"ImageIconUrl":"","Achievements":[
 {"ID":9201,"Title":"Odd one","Description":"x","Flags":3,"Points":3,"BadgeName":"12"}],"Leaderboards":[]},
 {"Title":"Empty","Type":"specialty","AchievementSetId":72,"GameId":9003,"Achievements":[]}]})";

// Subsets: read beside the game's own set, never counted with it; their unlocks come in the game's
// own lists; an unlock in the log finds its subset; kept in the view's file.
inline void test_subsets() {
    cv::GameProgress g;
    std::string detail;
    CHECK(cv::read_sets_reply(200, kSubsetsAnswer, g, &detail) == cv::FetchResult::Ok);
    CHECK(g.ra_id == 515 && g.achievements.size() == 2 && g.points() == 35);
    CHECK(g.subsets.size() == 2); // the empty one is left out
    if (g.subsets.size() == 2) {
        CHECK(g.subsets[0].title == "Long Walk Challenge Showcase" && g.subsets[0].type == "bonus");
        CHECK(g.subsets[0].set_id == 70 && g.subsets[0].game_id == 9001);
        CHECK(g.subsets[0].achievements.size() == 2 && g.subsets[0].points() == 15); // no warning entry, no draft
        CHECK(g.subsets[1].title == "Odd Things" && g.subsets[1].achievements.size() == 1);
    }
    CHECK(detail.find("subset 'Odd Things'") != std::string::npos);
    CHECK(std::string(cv::subset_kind_word("bonus")) == "Bonus" && std::string(cv::subset_kind_word("CHALLENGE")) == "Challenge" &&
          std::string(cv::subset_kind_word("x")) == "Subset");
    // A subset with no title of its own is named by its kind.
    cv::GameProgress untitled;
    CHECK(cv::read_sets_reply(200, R"({"Success":true,"GameId":5,"Sets":[{"Type":"core","Achievements":[{"ID":1,"Flags":3,"Points":1}]},
        {"Type":"challenge","Title":null,"Achievements":[{"ID":2,"Flags":3,"Points":1}]}]})", untitled, &detail) == cv::FetchResult::Ok);
    CHECK(untitled.subsets.size() == 1 && untitled.subsets[0].title == "Challenge");
    // An exclusive set loaded alone (no core set): it stands for the game's own list.
    cv::GameProgress alone;
    CHECK(cv::read_sets_reply(200, R"({"Success":true,"GameId":6,"Sets":[{"Type":"exclusive","Title":"Solo","Achievements":[{"ID":3,"Flags":3,"Points":1}]}]})",
                              alone, &detail) == cv::FetchResult::Ok);
    CHECK(alone.achievements.size() == 1 && alone.subsets.empty());

    // The look: the game's unlock lists carry the subsets' unlocks; no request more.
    const cv::Account acc{"Red_01", "Tok42"};
    std::vector<std::string> asked;
    auto post = [&](const std::string& form) {
        asked.push_back(form.substr(0, form.find('&')));
        platform::HttpReply h;
        h.result = platform::HttpResult::Ok;
        h.status = 200;
        if (form.rfind("r=achievementsets", 0) == 0) h.body = kSubsetsAnswer;
        else if (form.find("&h=1") != std::string::npos) h.body = R"({"Success":true,"UserUnlocks":[4401,9102]})";
        else h.body = R"({"Success":true,"UserUnlocks":[4401,9101,9102,101000001]})";
        return h;
    };
    auto r = cv::fetch_progress(post, acc, {{"pokered", "3d45c1ee9abd5738df46d2bdda8b57dc"}});
    CHECK(r.result == cv::FetchResult::Ok && r.games.size() == 1 && asked.size() == 3);
    if (r.games.size() != 1 || r.games[0].subsets.size() != 2) return;
    cv::GameProgress red = r.games[0];
    // The game's own count, points and ribbon leave the subsets out.
    CHECK(red.unlocked() == 1 && red.unlocked_hardcore() == 1 && red.achievements.size() == 2 && red.points_unlocked() == 10);
    CHECK(cv::ribbon_of(red) == cv::Ribbon::None);
    CHECK(red.subsets[0].unlocked() == 2 && red.subsets[0].unlocked_hardcore() == 1 && red.subsets[0].points_unlocked() == 15);
    CHECK(red.subsets[1].unlocked() == 0);
    const cv::SubsetTotals tot = cv::subset_totals(red);
    CHECK(tot.sets == 2 && tot.unlocked == 2 && tot.total == 3 && tot.points_unlocked == 15 && tot.points == 18);
    // Every subset done does not complete the game.
    for (auto& sub : red.subsets)
        for (auto& a : sub.achievements) a.unlocked = a.hardcore = true;
    CHECK(cv::ribbon_of(red) == cv::Ribbon::None && red.unlocked() == 1);
    red = r.games[0];

    // An id to its set: the toasts' subset tag.
    CHECK(cv::subset_of(red, 4401) == nullptr);
    CHECK(cv::subset_of(red, 9201) == &red.subsets[1]);
    CHECK(cv::subset_of(red, 12345) == nullptr && cv::find_achievement(red, 12345) == nullptr);
    CHECK(cv::find_achievement(red, 9201) && cv::find_achievement(red, 9201)->title == "Odd one");

    // An unlock in the log: the subset's achievement turns pending; the game's count stays.
    std::vector<cv::GameProgress> held{red};
    CHECK(cv::apply_unlock(held, "pokered", {9201, "Odd one", false}));
    CHECK(held[0].subsets[1].achievements[0].unlocked && held[0].subsets[1].achievements[0].pending);
    CHECK(held[0].unlocked() == 1 && held[0].best == cv::Ribbon::None);
    CHECK(!cv::apply_unlock(held, "pokered", {9201, "Odd one", false})); // the same again

    // Merged: a subset seen for the first time marks nothing new; a new id in a held subset is new.
    std::vector<cv::GameProgress> view{r.games[0]};
    view[0].subsets.clear();
    view[0].set_ids = cv::set_ids_hash(view[0].achievements);
    cv::GameProgress again = r.games[0];
    cv::merge_progress(view, {again}, {}, "2026-12-18 10:00");
    CHECK(view[0].subsets.size() == 2 && view[0].set_added == 0);
    for (const auto& sub : view[0].subsets)
        for (const auto& a : sub.achievements) CHECK(!a.is_new);
    cv::GameProgress grown = r.games[0];
    cv::Achievement extra;
    extra.id = 9104;
    extra.title = "Third step";
    grown.subsets[0].achievements.push_back(extra);
    cv::merge_progress(view, {grown}, {}, "2026-12-18 10:05");
    CHECK(view[0].set_added == 0 && view[0].subsets[0].achievements.back().is_new && !view[0].subsets[0].achievements[0].is_new);

    // Kept in the view's file and read back; a file from before subsets reads with them not known.
    const fs::path dir = fs::temp_directory_path() / "pv-subsets-test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const fs::path file = cv::progress_file(dir);
    std::string err;
    CHECK(cv::save_progress(file, held, "2026-12-18 10:00", "Red_01", &err));
    std::string updated;
    auto back = cv::load_progress(file, "Red_01", &updated);
    CHECK(back.size() == 1);
    if (back.size() == 1) {
        CHECK(back[0].subsets_known && back[0].subsets.size() == 2 && back[0].achievements.size() == 2);
        if (back[0].subsets.size() == 2) {
            CHECK(back[0].subsets[1].title == "Odd Things" && back[0].subsets[1].set_id == 71 && back[0].subsets[1].game_id == 9002);
            CHECK(back[0].subsets[1].type == "bonus" && back[0].subsets[1].achievements[0].pending);
        }
        CHECK(platform::read_text(file).find("Tok42") == std::string::npos);
    }
    held[0].subsets_known = false;
    held[0].subsets.clear();
    CHECK(cv::save_progress(file, held, "2026-12-18 10:00", "Red_01", &err));
    CHECK(platform::read_text(file).find("\"subsets\"") == std::string::npos);
    back = cv::load_progress(file, "Red_01", &updated);
    CHECK(back.size() == 1 && !back[0].subsets_known);
    fs::remove_all(dir);

    // Seen in the panel: the NEW tags go from the subsets' rows as from the game's own.
    {
        cv::GameProgress g;
        g.game = "pokered";
        g.ra_id = 724;
        cv::Achievement a;
        a.id = 1;
        a.is_new = true;
        g.achievements.push_back(a);
        cv::Subset sub;
        sub.title = "Bonus Run";
        cv::Achievement b;
        b.id = 2;
        b.is_new = true;
        sub.achievements.push_back(b);
        b.id = 3;
        b.is_new = false;
        sub.achievements.push_back(b);
        g.subsets.push_back(sub);
        g.set_added = 1;
        CHECK(cv::mark_seen(g));
        CHECK(!g.achievements[0].is_new && !g.subsets[0].achievements[0].is_new && !g.subsets[0].achievements[1].is_new && g.set_added == 0);
        CHECK(!cv::mark_seen(g)); // nothing left to see
        g.subsets[0].achievements[1].is_new = true; // only a subset's row new: still cleared
        CHECK(cv::mark_seen(g) && !g.subsets[0].achievements[1].is_new);
    }
    // Subsets chosen on the site: the set lists it may change are read again at the next ask.
    {
        CHECK(cv::sets_changed_by(cv::kSettingsPageUrl) == std::optional<uint32_t>(0u));
        CHECK(cv::sets_changed_by(cv::game_page_url(724)) == std::optional<uint32_t>(724u));
        CHECK(!cv::sets_changed_by("https://retroachievements.org/createaccount.php"));
        CHECK(!cv::sets_changed_by("https://retroachievements.org/game/"));
        CHECK(!cv::sets_changed_by("https://retroachievements.org/game/12x"));
        CHECK(!cv::sets_changed_by("https://retroachievements.org/game/0"));
        CHECK(!cv::sets_changed_by("https://retroachievements.org/game/99999999999"));
        std::vector<cv::GameProgress> h(3);
        h[0].game = "pokered", h[0].ra_id = 724, h[0].set_fetched = "2026-12-19";
        h[1].game = "pokeblue", h[1].ra_id = 1234, h[1].set_fetched = "2026-12-19";
        h[2].game = "pokeyellow", h[2].ra_id = 724, h[2].set_fetched = ""; // not read yet
        CHECK(cv::forget_set_day(h, 724) == 1 && h[0].set_fetched.empty() && h[1].set_fetched == "2026-12-19");
        cv::GameAsk ask;
        ask.md5 = h[0].md5;
        CHECK(app::card::ask_for(ask, &h[0], "2026-12-19", false) && ask.set.empty()); // the set asked again
        CHECK(cv::forget_set_day(h, 0) == 1 && h[1].set_fetched.empty());
    }
}

// The answer of a look merged with what the view holds and the unlocks seen meanwhile.
inline void test_merge_progress() {
    const cv::Account acc{"Red_01", "Tok42"};
    Canned svc;
    auto first = cv::fetch_progress([&](const std::string& f) { return svc(f); }, acc,
                                    {{"pokered", "3d45c1ee9abd5738df46d2bdda8b57dc"}, {"pokeblue", "50927e843568814f7ed45ec4f944bd8b"}});
    std::vector<cv::GameProgress> held = first.games;
    // While the next look is on its way, Champion unlocks in the game: pending.
    CHECK(cv::apply_unlock(held, "pokered", {4404, "Champion", false}));
    CHECK(held[0].achievements[2].pending && held[0].unlocked() == 3);
    // The look (begun before) says nothing of it: the unlock is applied again on top.
    auto fresh = cv::fetch_progress([&](const std::string& f) { return svc(f); }, acc, {{"pokered", "3d45c1ee9abd5738df46d2bdda8b57dc"}});
    const std::vector<cv::SeenUnlock> since{{"pokered", {4404, "Champion", false}}};
    CHECK(cv::merge_progress(held, fresh.games, since));
    CHECK(held.size() == 2 && held[0].unlocked() == 3 && held[0].achievements[2].pending);
    CHECK(held[1].game == "pokeblue"); // not asked: as it was
    // A later look that knows it: confirmed, nothing pending.
    fresh.games[0].achievements[2].unlocked = true;
    CHECK(!cv::merge_progress(held, fresh.games, {}));
    CHECK(held[0].unlocked() == 3 && !held[0].achievements[2].pending);
    // A game that failed keeps its older list, marked.
    cv::GameProgress broken;
    broken.game = "pokered";
    broken.md5 = "3d45c1ee9abd5738df46d2bdda8b57dc";
    broken.failed = true;
    cv::merge_progress(held, {broken}, {});
    CHECK(held[0].failed && held[0].achievements.size() == 3);
}

// The games the view asks about: by the ROM's SHA-1 (case ignored); the rest are left out.
inline void test_progress_asks() {
    app::CatalogGame red;
    red.id = "pokered";
    app::AcceptedRom a;
    a.rom_sha1 = "ea9bcae617fdf159b045185467ae58b2e4a48b9a";
    a.rom_md5 = "3d45c1ee9abd5738df46d2bdda8b57dc";
    red.accepted.push_back(a);
    app::CatalogGame odd = red;
    odd.id = "pokeodd";
    odd.accepted[0].rom_md5.clear();
    std::vector<app::InstalledGame> shelf(4);
    shelf[0].game = red;
    shelf[0].source.sha1 = "EA9BCAE617FDF159B045185467AE58B2E4A48B9A"; // upper case still matches
    shelf[1].game = red;                                               // the same game again: once
    shelf[1].source.sha1 = a.rom_sha1;
    shelf[2].game = odd; // no hash in the catalogue
    shelf[2].source.sha1 = a.rom_sha1;
    shelf[3].game = red;
    shelf[3].game.id = "pokeother";
    shelf[3].source.sha1 = "0000000000000000000000000000000000000000"; // not an accepted dump
    std::vector<std::string> skipped;
    const auto asks = cv::progress_asks(shelf, &skipped);
    CHECK(asks.size() == 1 && asks[0].game == "pokered" && asks[0].md5 == a.rom_md5);
    CHECK((skipped == std::vector<std::string>{"pokeodd", "pokeother"}));
    // A GameCube disc goes by its own hash, once it is known and is one the service accepts.
    app::CatalogGame cube;
    cube.id = "pokecube";
    app::AcceptedDisc d;
    d.ra_hash = "d38a3d49467f2271f8106ba340fc5b56";
    cube.discs.push_back(d);
    std::vector<app::InstalledGame> discs(1);
    discs[0].game = cube;
    CHECK(cv::progress_asks(discs, nullptr).empty());
    discs[0].ra_hash = "00000000000000000000000000000000";
    CHECK(cv::progress_asks(discs, nullptr).empty());
    discs[0].ra_hash = d.ra_hash;
    const auto of_disc = cv::progress_asks(discs, nullptr);
    CHECK(of_disc.size() == 1 && of_disc[0].game == "pokecube" && of_disc[0].md5 == d.ra_hash);
}

inline void test_progress_file() {
    const fs::path root = fresh_dir("ra-progress");
    const fs::path file = cv::progress_file(root);
    CHECK(file.filename() == "achievements.json");
    std::string updated = "x";
    CHECK(cv::load_progress(file, "Red_01", &updated).empty()); // none yet
    Canned svc;
    const cv::Account acc{"Red_01", "Tok42"};
    auto r = cv::fetch_progress([&](const std::string& f) { return svc(f); }, acc, {{"pokered", "3d45c1ee9abd5738df46d2bdda8b57dc"}});
    std::string err;
    CHECK(cv::save_progress(file, r.games, "2026-12-14 21:03", "Red_01", &err));
    const std::string raw = platform::read_text(file);
    CHECK(raw.find("Boulder Badge") != std::string::npos);
    CHECK(raw.find("Tok42") == std::string::npos);  // no token
    CHECK(raw.find("Red_01") == std::string::npos); // no account name
    CHECK(raw.find("MemAddr") == std::string::npos && raw.find("0xH1234") == std::string::npos); // nothing the view does not show
    auto back = cv::load_progress(file, "red_01", &updated); // the name's case does not matter
    CHECK(updated == "2026-12-14 21:03");
    CHECK(back.size() == 1);
    if (back.size() == 1) {
        CHECK(back[0].game == "pokered" && back[0].ra_id == 515 && back[0].unlocks_known);
        CHECK(back[0].unlocked() == 2 && back[0].unlocked_hardcore() == 1 && back[0].points() == 45);
        // A live unlock: marked once; the same again changes nothing; another game's is not there.
        CHECK(cv::apply_unlock(back, "pokered", {4404, "Champion", true}));
        CHECK(!cv::apply_unlock(back, "pokered", {4404, "Champion", true}));
        CHECK(cv::apply_unlock(back, "pokered", {4402, "Cascade Badge", true})); // casual before, hardcore now
        CHECK(!cv::apply_unlock(back, "pokeblue", {4401, "x", false}));
        CHECK(!cv::apply_unlock(back, "pokered", {12345, "not in the list", false}));
        CHECK(back[0].unlocked() == 3 && back[0].unlocked_hardcore() == 3);
    }
    // Another account's file is not read, and goes.
    CHECK(cv::save_progress(file, r.games, "2026-12-14 21:03", "Red_01", &err));
    CHECK(cv::load_progress(file, "Blue_02", nullptr).empty());
    CHECK(!fs::exists(file));
    CHECK(cv::save_progress(file, r.games, "2026-12-14 21:03", "Red_01", &err));
    CHECK(cv::load_progress(file, "", nullptr).empty()); // signed out
    CHECK(!fs::exists(file));
    // Two games, a pending unlock and a failed game, there and back.
    {
        Canned two;
        auto r2 = cv::fetch_progress([&](const std::string& f) { return two(f); }, acc,
                                     {{"pokered", "3d45c1ee9abd5738df46d2bdda8b57dc"}, {"pokeblue", "50927e843568814f7ed45ec4f944bd8b"}});
        CHECK(cv::apply_unlock(r2.games, "pokered", {4404, "Champion", true}));
        r2.games[1].failed = true;
        CHECK(cv::save_progress(file, r2.games, "u", "Red_01", &err));
        const auto b2 = cv::load_progress(file, "Red_01", nullptr);
        CHECK(b2.size() == 2);
        if (b2.size() == 2) {
            CHECK(b2[0].game == "pokered" && b2[0].achievements.size() == 3 && b2[0].achievements[2].pending && b2[0].achievements[2].hardcore);
            CHECK(!b2[0].achievements[0].pending && !b2[0].failed);
            CHECK(b2[1].game == "pokeblue" && b2[1].ra_id == 0 && b2[1].failed && b2[1].md5 == "50927e843568814f7ed45ec4f944bd8b");
        }
    }
    // Broken file: nothing, no crash.
    write_file(file, "{\"version\":2,\"games\":[{\"game\":\"pokered\",\"achievements\":[{\"id\":\"x\"}]}]");
    CHECK(cv::load_progress(file, "Red_01", nullptr).empty());
    write_file(file, "{\"version\":1,\"games\":[]}");
    CHECK(cv::load_progress(file, "Red_01", nullptr).empty());
    CHECK(cv::forget_progress(file));
    CHECK(!fs::exists(file));
    CHECK(cv::forget_progress(file)); // nothing there: still true
    write_file(fs::path(file).concat(".tmp"), "left over");
    CHECK(cv::forget_progress(file));
    CHECK(!fs::exists(fs::path(file).concat(".tmp")));

    // The catalogue carries each accepted ROM's hash at RetroAchievements (the whole file's MD5).
    std::string cerr;
    const auto games = app::parse_games_json(platform::read_text(games_json_path), &cerr);
    CHECK(cerr.empty());
    // Every cartridge game has a dump RetroAchievements accepts, but Togepi (no set there); the
    // dumps it does not accept (Stadium's Rev A and B, Togepi's) play with achievements off.
    std::vector<std::string> without;
    for (const auto& gm : games) {
        int with_md5 = 0;
        for (const auto& a : gm.accepted) {
            with_md5 += a.rom_md5.size() == 32 ? 1 : 0;
            if (a.rom_md5.empty()) without.push_back(a.label);
        }
        // Explorers of Time (DS) has no set at RetroAchievements either.
        if (!gm.gamecube()) CHECK_MSG((with_md5 > 0) == (gm.id != "poketogepi" && gm.id != "pokemdtime"), gm.id); // discs: their own hash (disc tests)
    }
    CHECK((without == std::vector<std::string>{"Pokemon Stadium (USA) (Rev A)", "Pokemon Stadium (USA) (Rev B)",
                                                "Togepi no Daibouken (Japan) (En) (translation)",
                                                "Pokemon Mystery Dungeon - Explorers of Time (Europe) (En,Fr,De,Es,It)"}));
    if (!games.empty() && !games[0].accepted.empty()) CHECK(games[0].accepted[0].rom_md5 == "3d45c1ee9abd5738df46d2bdda8b57dc");
    // Read in lower case; a hash of another length is none.
    std::string text = platform::read_text(games_json_path);
    const std::string red_md5 = "3d45c1ee9abd5738df46d2bdda8b57dc";
    const size_t at = text.find(red_md5);
    CHECK(at != std::string::npos);
    if (at != std::string::npos) {
        std::string upper = text;
        upper.replace(at, red_md5.size(), "3D45C1EE9ABD5738DF46D2BDDA8B57DC");
        const auto u = app::parse_games_json(upper, nullptr);
        CHECK(!u.empty() && !u[0].accepted.empty() && u[0].accepted[0].rom_md5 == red_md5);
        std::string shorter = text;
        shorter.replace(at, red_md5.size(), "3d45c1ee");
        const auto s2 = app::parse_games_json(shorter, nullptr);
        CHECK(!s2.empty() && !s2[0].accepted.empty() && s2[0].accepted[0].rom_md5.empty());
    }
}

#ifdef _WIN32
// The job against a pretend service on 127.0.0.1: an answer larger than a sign-in's limit, the
// app's User-Agent, the token only in the body, and a job dropped while it waits.
inline void test_progress_loopback() {
    std::string big = kSetsAnswer;
    // About 300 KiB of logic, as a large set's answer carries.
    const std::string filler(300 * 1024, 'A');
    big.replace(big.find("\"0xH1234=1\""), 11, "\"" + filler + "\"");
    std::atomic<bool> hang{false};
    fake_account::Server server([&](const fake_account::Request& r) -> fake_account::Answer {
        while (hang.load()) std::this_thread::sleep_for(std::chrono::milliseconds(20));
        if (r.body.find("r=achievementsets") == 0) return {200, big};
        return {200, r.body.find("&h=1") != std::string::npos ? R"({"Success":true,"UserUnlocks":[4401]})"
                                                              : R"({"Success":true,"UserUnlocks":[4401,4402]})"};
    });
    CHECK(server.start() != 0);
    const cv::Account acc{"Red_01", "TokMarker77"};
    {
        cv::ProgressJob job(server.url(), acc, {{"pokered", "3d45c1ee9abd5738df46d2bdda8b57dc"}});
        const auto t0 = std::chrono::steady_clock::now();
        while (!job.done() && std::chrono::steady_clock::now() - t0 < std::chrono::seconds(10))
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        CHECK(job.done());
        const auto r = job.reply();
        CHECK(r.result == cv::FetchResult::Ok);
        CHECK(r.games.size() == 1 && r.games[0].unlocked() == 2 && r.games[0].achievements.size() == 3);
        CHECK(r.detail.find("TokMarker77") == std::string::npos);
    }
    const auto reqs = server.requests();
    CHECK(reqs.size() == 3);
    for (const auto& q : reqs) {
        CHECK(q.method == "POST" && q.path == "/dorequest.php");
        CHECK(q.user_agent == cv::kUserAgent);
        CHECK(q.body.find("&t=TokMarker77") != std::string::npos); // the token only in the body
    }
    // The same answer is too long for a sign-in's limit.
    platform::HttpAbort none;
    const auto small = platform::http_post_form(server.url(), cv::sets_form(acc, "3d45c1ee9abd5738df46d2bdda8b57dc"), cv::kUserAgent, none);
    CHECK(small.result != platform::HttpResult::Ok && small.too_long && small.body.empty());
    CHECK(cv::fetch_result_of(small, nullptr) == cv::FetchResult::TooLong);
    // Dropped while the service does not answer: the destructor does not wait.
    hang = true;
    const auto t1 = std::chrono::steady_clock::now();
    {
        cv::ProgressJob job(server.url(), acc, {{"pokered", "3d45c1ee9abd5738df46d2bdda8b57dc"}});
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    CHECK(std::chrono::steady_clock::now() - t1 < std::chrono::milliseconds(1000));
    hang = false;
    server.stop();
}
#endif

} // namespace achievement_progress_tests
