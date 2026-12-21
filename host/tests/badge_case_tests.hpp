// The achievements panel's rules: the set's types, badges and rarity kept from the service's
// answer, the file's newer version read beside the older one, no unlock dates kept (this run's times apart, the session start), set updates, the
// game's ribbon, the badge frames, the badge picture cache, the list's filters and sorts, the
// panel's sizes, the stage tab and the Ctrl+A rule.
#pragma once

#include "app/BadgeCache.hpp"
#include "app/BadgeCase.hpp"
#include "app/PageLayout.hpp"
#include "app/PlayedLine.hpp"

namespace badge_case_tests {

namespace cv = pv::app::cheevos;
namespace bc = pv::app::badges;

// An answer as the service gives it (names and numbers made up), with the fields the panel keeps.
inline const char* kTypedSet = R"J({"Success":true,"GameId":515,"Title":"Check Red","ConsoleId":4,"Sets":[{"AchievementSetId":1,"Type":"core","Achievements":[
 {"ID":1,"Title":"Boulder Badge","Description":"Beat Brock","Flags":3,"Points":10,"BadgeName":"250336","BadgeURL":"https://media.retroachievements.org/Badge/250336.png","Type":"progression","Rarity":61.2,"RarityHardcore":30.5},
 {"ID":2,"Title":"Cascade Badge","Description":"Beat Misty","Flags":3,"Points":10,"BadgeName":"250337","Type":"progression","Rarity":40.0},
 {"ID":3,"Title":"Champion","Description":"Beat the League","Flags":3,"Points":25,"BadgeName":"250338","Type":"win_condition","Rarity":12.5},
 {"ID":4,"Title":"Mew Under the Truck","Description":"x","Flags":3,"Points":50,"BadgeName":"bad name!","BadgeURL":"javascript:alert(1)","Type":"missable"},
 {"ID":5,"Title":"Bike Ride","Description":"Ride","Flags":3,"Points":5,"BadgeName":7,"Type":""}
]}]})J";

inline cv::GameProgress parsed(const char* answer = kTypedSet) {
    cv::GameProgress g;
    g.game = "pokered";
    g.md5 = "3d45c1ee9abd5738df46d2bdda8b57dc";
    std::string d;
    CHECK(cv::read_sets_reply(200, answer, g, &d) == cv::FetchResult::Ok);
    g.unlocks_known = true;
    return g;
}

inline void test_answer_fields() {
    const cv::GameProgress g = parsed();
    CHECK(g.achievements.size() == 5);
    if (g.achievements.size() != 5) return;
    const auto& a = g.achievements;
    CHECK(a[0].type == cv::AchType::Progression && a[2].type == cv::AchType::Win && a[3].type == cv::AchType::Missable);
    CHECK(a[4].type == cv::AchType::Standard);
    CHECK(a[0].badge == "250336" && a[0].badge_url == "https://media.retroachievements.org/Badge/250336.png");
    CHECK(a[1].badge == "250337" && a[1].badge_url.empty());
    CHECK(a[3].badge.empty() && a[3].badge_url.empty()); // an odd name and address are dropped
    CHECK(a[4].badge == "7");                            // a number as the name
    CHECK(a[0].rarity == 61.2 && a[0].rarity_hc == 30.5 && a[1].rarity == 40.0 && a[1].rarity_hc < 0 && a[3].rarity < 0);
    CHECK(bc::has_rarity(g) && bc::has_types(g));
    // Rarity absent, or all the service's default 100: hidden.
    cv::GameProgress plain = g;
    for (auto& x : plain.achievements) x.rarity = x.rarity_hc = -1, x.type = cv::AchType::Standard;
    CHECK(!bc::has_rarity(plain) && !bc::has_types(plain));
    for (auto& x : plain.achievements) x.rarity = x.rarity_hc = 100.0;
    CHECK(!bc::has_rarity(plain));
    CHECK(bc::sorts_for(plain).size() == 5 && bc::sorts_for(g).size() == 6);
    CHECK(cv::ach_type_of("WIN_CONDITION") == cv::AchType::Win && std::string(cv::ach_type_name(cv::AchType::Missable)) == "missable");
}

// No unlock date is ever written: none of the achievements' entries carries one, and there is no
// list of seen moments. (The file's own "updated" time and a set's "setFetched" day are not unlock dates.)
inline bool file_has_unlock_dates(const fs::path& file) {
    const pv::app::Json root = pv::app::Json::parse(pv::platform::read_text(file));
    if (!root.is_object()) return true;
    if (root["early"].is_array() || root["diary"].is_array()) return true;
    for (const auto& g : root["games"].items())
        for (const auto& a : g["achievements"].items())
            for (const char* key : {"unlockedAt", "unlockedSrc", "hcAt", "at", "when", "date", "seen"})
                if (!a[key].is_null()) return true;
    // Nothing in the whole text looks like a time of day either, but the file's own "updated".
    std::string text = pv::platform::read_text(file);
    const size_t up = text.find("\"updated\"");
    if (up != std::string::npos) text.erase(up, text.find(',', up) - up);
    for (size_t i = 0; i + 5 <= text.size(); i++)
        if (std::isdigit((unsigned char)text[i]) && std::isdigit((unsigned char)text[i + 1]) && text[i + 2] == ':' &&
            std::isdigit((unsigned char)text[i + 3]) && std::isdigit((unsigned char)text[i + 4]))
            return true;
    return false;
}

inline void test_file_versions() {
    const fs::path dir = fresh_dir("badge_case_file");
    const fs::path file = cv::progress_file(dir);
    std::string err, updated;
    std::vector<cv::GameProgress> games{parsed()};
    games[0].achievements[0].unlocked = true;
    CHECK(cv::save_progress(file, games, "2026-12-17 10:00", "Red_01", &err));
    std::string text = pv::platform::read_text(file);
    CHECK(text.find("\"version\": 4") != std::string::npos || text.find("\"version\":4") != std::string::npos);
    bool older = true;
    auto back = cv::load_progress(file, "Red_01", &updated, &older);
    CHECK(back.size() == 1 && back[0].achievements.size() == 5 && !older);
    // Every field round-trips.
    games[0].achievements[1].is_new = true;
    games[0].set_ids = "abc";
    games[0].set_fetched = "2026-12-17";
    games[0].set_added = 2;
    games[0].best = cv::Ribbon::Beaten;
    CHECK(cv::save_progress(file, games, "2026-12-17 10:00", "Red_01", &err));
    CHECK(!file_has_unlock_dates(file));
    back = cv::load_progress(file, "Red_01", &updated);
    CHECK(back.size() == 1);
    if (back.size() == 1 && back[0].achievements.size() == 5) {
        const auto& a = back[0].achievements;
        CHECK(a[0].type == cv::AchType::Progression && a[0].badge == "250336" && a[0].badge_url == games[0].achievements[0].badge_url);
        CHECK(a[0].rarity == 61.2 && a[0].rarity_hc == 30.5 && a[1].rarity_hc < 0);
        CHECK(a[1].is_new && !a[0].is_new && a[0].unlocked);
        CHECK(back[0].set_ids == "abc" && back[0].set_fetched == "2026-12-17" && back[0].set_added == 2 && back[0].best == cv::Ribbon::Beaten);
    }
    // A file of a version it does not know (a newer app's) is not read, and is kept aside, never
    // written over: one copy, the latest.
    text = pv::platform::read_text(file);
    text.replace(text.find('4', text.find("\"version\"")), 1, "9");
    write_file(file, text);
    {
        bool aside = false, held = false;
        CHECK(cv::load_progress(file, "Red_01", &updated, nullptr, &aside, &held).empty());
        CHECK(aside && !held && !fs::exists(file));
        const fs::path bad = cv::progress_set_aside(file);
        CHECK(pv::platform::read_text(bad) == text);
        // Written again afterwards: the copy stays as it was.
        CHECK(cv::save_progress(file, back, "2026-12-17 10:00", "Red_01", nullptr));
        CHECK(pv::platform::read_text(bad) == text);
        // A broken file later replaces that copy (one copy, not a pile).
        write_file(file, "{\"version\":4,\"games\":[");
        aside = false;
        CHECK(cv::load_progress(file, "Red_01", &updated, nullptr, &aside, &held).empty());
        CHECK(aside && !held && pv::platform::read_text(bad) == "{\"version\":4,\"games\":[");
        int copies = 0;
        for (const auto& e : fs::directory_iterator(file.parent_path()))
            if (e.path().filename().string().find(".bad") != std::string::npos) copies++;
        CHECK(copies == 1);
        // Sign out takes the copy too.
        CHECK(cv::forget_progress(file) && !fs::exists(bad));
    }
}

// An older file (versions 2 and 3) with the unlock diary loads, its dates dropped; written again,
// none is left.
inline void test_older_file_with_diary() {
    const fs::path dir = fresh_dir("badge_case_old_diary");
    const fs::path file = cv::progress_file(dir);
    std::string err, updated;
    std::vector<cv::GameProgress> games{parsed()};
    games[0].achievements[0].unlocked = games[0].achievements[0].hardcore = true;
    games[0].achievements[2].unlocked = true;
    CHECK(cv::save_progress(file, games, "2026-12-17 10:00", "Red_01", &err));
    // The same file as version 3 wrote it: dates on two unlocks and a seen moment kept for later.
    pv::app::Json root = pv::app::Json::parse(pv::platform::read_text(file));
    for (int v : {3, 2}) {
        pv::app::Json old = root;
        old.set("version", v);
        pv::app::Json list = pv::app::Json::array();
        for (const auto& g : old["games"].items()) {
            pv::app::Json gg = g;
            pv::app::Json as = pv::app::Json::array();
            int k = 0;
            for (const auto& a : g["achievements"].items()) {
                pv::app::Json x = a;
                if (k == 0) x.set("unlockedAt", "2026-12-17 21:04"), x.set("unlockedSrc", "seen"), x.set("hcAt", "2026-12-17 21:05");
                if (k == 2) x.set("unlockedAt", "2026-12-18 09:00"), x.set("unlockedSrc", "noticed");
                as.push_back(x);
                k++;
            }
            gg.set("achievements", as);
            list.push_back(gg);
        }
        old.set("games", list);
        pv::app::Json early = pv::app::Json::array();
        pv::app::Json e = pv::app::Json::object();
        e.set("game", "pokered"), e.set("id", (int64_t)4), e.set("hardcore", false), e.set("at", "2026-12-17 22:00");
        early.push_back(e);
        old.set("early", early);
        write_file(file, old.dump(1));
        CHECK(file_has_unlock_dates(file));
        bool older = false;
        auto back = cv::load_progress(file, "Red_01", &updated, &older);
        CHECK(older && back.size() == 1 && back[0].achievements.size() == 5);
        if (back.size() == 1 && back[0].achievements.size() == 5) {
            CHECK(back[0].achievements[0].unlocked && back[0].achievements[0].hardcore && back[0].achievements[2].unlocked);
            CHECK(!back[0].achievements[3].unlocked); // the kept moment does not unlock anything
        }
        // Written again (as the app does at once): no date left.
        CHECK(cv::save_progress(file, back, updated, "Red_01", &err));
        CHECK(!file_has_unlock_dates(file));
        bool again = true;
        cv::load_progress(file, "Red_01", &updated, &again);
        CHECK(!again);
    }
}

inline cv::GameProgress fresh_copy(const cv::GameProgress& g, std::initializer_list<uint32_t> unlocked, std::initializer_list<uint32_t> hard) {
    cv::GameProgress f = g;
    for (auto& a : f.achievements) {
        a.is_new = false;
        a.hardcore = std::find(hard.begin(), hard.end(), a.id) != hard.end();
        a.unlocked = a.hardcore || std::find(unlocked.begin(), unlocked.end(), a.id) != unlocked.end();
    }
    f.set_fetched = "fresh";
    return f;
}

// No look and no unlock dates anything: the lists hold no time; this run's times live apart, in memory.
inline void test_diary() {
    const cv::GameProgress base = parsed();
    std::vector<cv::GameProgress> held;
    cv::merge_progress(held, {fresh_copy(base, {1, 2}, {})}, {}, "2026-12-17 20:00");
    CHECK(held.size() == 1 && held[0].achievements[0].unlocked);
    CHECK(held[0].set_fetched == "2026-12-17" && !held[0].set_ids.empty() && held[0].set_added == 0);
    for (const auto& a : held[0].achievements) CHECK(!a.is_new);
    // Seen in a game's log: pending until the service is asked; its time goes to the run's store only.
    pv::app::dates::RunDates run;
    CHECK(cv::apply_unlock(held, "pokered", {3, "Champion", false}));
    CHECK(run.seen("pokered", 3, false, false, false, "2026-12-17 21:04"));
    CHECK(held[0].achievements[2].pending);
    // Hardcore later: its own time; the first stays.
    CHECK(cv::apply_unlock(held, "pokered", {3, "Champion", true}));
    CHECK(run.seen("pokered", 3, true, true, false, "2026-12-17 22:00"));
    CHECK(!run.seen("pokered", 3, true, true, true, "2026-12-17 23:00")); // the same again: nothing
    const auto* d = run.of("pokered");
    CHECK(d && d->of(3) && d->of(3)->soft == "2026-12-17 21:04" && d->of(3)->hard == "2026-12-17 22:00" && !d->from_service);
    CHECK(pv::app::dates::latest(held[0].achievements[2], d) == "2026-12-17 22:00");
    CHECK(pv::app::dates::latest(held[0].achievements[0], d).empty()); // unlocked before: no time known
    // A look later: one earned elsewhere is not given a made-up time.
    cv::merge_progress(held, {fresh_copy(base, {1, 2, 3, 5}, {3})}, {}, "2026-12-18 09:00");
    CHECK(held[0].achievements[4].unlocked && pv::app::dates::latest(held[0].achievements[4], run.of("pokered")).empty());
    CHECK(held[0].set_fetched == "2026-12-18");
    // Saved: no date in the file.
    const fs::path dir = fresh_dir("badge_case_no_diary");
    std::string err;
    CHECK(cv::save_progress(cv::progress_file(dir), held, "2026-12-18 09:00", "Red_01", &err));
    CHECK(!file_has_unlock_dates(cv::progress_file(dir)));
    // Unlocks only (the set was read today): the list held is asked for its unlocks.
    held.clear();
    cv::merge_progress(held, {fresh_copy(base, {1}, {})}, {}, "2026-12-19 08:00");
    cv::GameProgress unlocks_only = fresh_copy(base, {1, 2}, {});
    unlocks_only.set_fetched.clear();
    cv::merge_progress(held, {unlocks_only}, {}, "2026-12-19 09:00");
    CHECK(held[0].set_fetched == "2026-12-19" && held[0].achievements[1].unlocked);
}

inline void test_set_update() {
    const cv::GameProgress base = parsed();
    std::vector<cv::GameProgress> held;
    cv::GameProgress first = fresh_copy(base, {1}, {});
    first.achievements.resize(3);
    cv::merge_progress(held, {first}, {}, "2026-12-17 20:00");
    CHECK(held[0].set_added == 0);
    // Two ids appear: they are new; the ring counts them.
    cv::merge_progress(held, {fresh_copy(base, {1}, {})}, {}, "2026-12-18 20:00");
    CHECK(held[0].set_added == 2 && held[0].achievements[3].is_new && held[0].achievements[4].is_new && !held[0].achievements[0].is_new);
    CHECK(held[0].achievements.size() == 5);
    // Seen in the panel (the UI clears it): stays seen; the count stays while the set is the same.
    held[0].achievements[3].is_new = false;
    cv::merge_progress(held, {fresh_copy(base, {1}, {})}, {}, "2026-12-18 21:00");
    CHECK(!held[0].achievements[3].is_new && held[0].achievements[4].is_new && held[0].set_added == 2);
    // One removed: gone (its unlock no longer counts), no new ones.
    cv::GameProgress fewer = fresh_copy(base, {1}, {});
    fewer.achievements.erase(fewer.achievements.begin() + 1);
    cv::merge_progress(held, {fewer}, {}, "2026-12-19 21:00");
    CHECK(held[0].achievements.size() == 4 && held[0].set_added == 0);
    CHECK(cv::set_ids_hash(fewer.achievements) != cv::set_ids_hash(base.achievements));
    // A look at one game (the panel asks about the game it shows) leaves the other games as they were.
    cv::GameProgress other = fresh_copy(base, {1, 2}, {1});
    other.game = "pokeblue";
    other.md5 = "other";
    held.push_back(other);
    cv::merge_progress(held, {other}, {}, "2026-12-19 21:30");
    held[1].achievements[0].is_new = true;
    cv::merge_progress(held, {fresh_copy(base, {1, 3}, {})}, {}, "2026-12-20 10:00");
    CHECK(held.size() == 2 && held[1].game == "pokeblue" && held[1].unlocked() == 2 && held[1].achievements[0].is_new);
}

inline void test_ribbon_and_frames() {
    cv::GameProgress g = parsed();
    auto set = [&](std::initializer_list<int> soft, std::initializer_list<int> hard) {
        for (auto& a : g.achievements) a.unlocked = a.hardcore = false;
        for (int i : soft) g.achievements[i].unlocked = true;
        for (int i : hard) g.achievements[i].unlocked = g.achievements[i].hardcore = true;
    };
    set({}, {});
    CHECK(bc::ribbon_of(g) == bc::Ribbon::None && bc::next_step(g) == 0);
    set({0}, {});
    CHECK(bc::ribbon_of(g) == bc::Ribbon::None && bc::next_step(g) == 1);
    set({0, 1}, {});
    CHECK(bc::ribbon_of(g) == bc::Ribbon::None && bc::next_step(g) == -1); // every step done, the win not yet
    set({0, 1, 2}, {});
    CHECK(bc::ribbon_of(g) == bc::Ribbon::Beaten && bc::next_step(g) == -1);
    set({0, 1, 2, 3, 4}, {});
    CHECK(bc::ribbon_of(g) == bc::Ribbon::Completed);
    set({0}, {1, 2, 3, 4});
    CHECK(bc::ribbon_of(g) == bc::Ribbon::Completed);
    set({}, {0, 1, 2, 3, 4});
    CHECK(bc::ribbon_of(g) == bc::Ribbon::Mastered);
    // No types: never beaten, only completed or mastered.
    for (auto& a : g.achievements) a.type = cv::AchType::Standard;
    set({0, 1, 2}, {});
    CHECK(bc::ribbon_of(g) == bc::Ribbon::None && bc::next_step(g) == -1);
    // Progression but no win condition: every progression is beaten.
    g.achievements[0].type = cv::AchType::Progression;
    set({0}, {});
    CHECK(bc::ribbon_of(g) == bc::Ribbon::Beaten);
    cv::GameProgress empty;
    CHECK(bc::ribbon_of(empty) == bc::Ribbon::None);

    cv::Achievement a;
    CHECK(bc::frame_of(a) == bc::Frame::Locked);
    a.unlocked = true;
    CHECK(bc::frame_of(a) == bc::Frame::Softcore);
    a.hardcore = true;
    CHECK(bc::frame_of(a) == bc::Frame::Hardcore);
    a.pending = true;
    CHECK(bc::frame_of(a) == bc::Frame::PendingHardcore);
    a.hardcore = false;
    CHECK(bc::frame_of(a) == bc::Frame::PendingSoftcore);
}

inline void test_badge_cache() {
    CHECK(bc::badge_key("250336") == "250336" && bc::badge_key("a_b-1") == "a_b-1");
    CHECK(bc::badge_key("").empty() && bc::badge_key("../x").empty() && bc::badge_key("a b").empty() && bc::badge_key(std::string(33, '1')).empty());
    cv::Achievement a;
    a.badge = "250336";
    CHECK(bc::badge_url(a, false) == "https://media.retroachievements.org/Badge/250336.png");
    a.badge_url = "https://media.retroachievements.org/Badge/250336.png";
    CHECK(bc::badge_url(a, false) == a.badge_url);
    a.badge_url = "https://elsewhere.example/x.png"; // another host: built from the name
    CHECK(bc::badge_url(a, false) == "https://media.retroachievements.org/Badge/250336.png");
    a.badge_url = "http://127.0.0.1:5000/Badge/250336.png"; // the checks' pretend service only
    CHECK(bc::badge_url(a, true) == a.badge_url && bc::badge_url(a, false) != a.badge_url);
    a.badge.clear();
    a.badge_url.clear();
    CHECK(bc::badge_url(a, false).empty());
    // Nothing is fetched while signed out, refused or with achievements off.
    CHECK(bc::may_fetch(true, false, true) && !bc::may_fetch(false, false, true) && !bc::may_fetch(true, true, true) &&
          !bc::may_fetch(true, false, false));
    // An unlock toast's badge is fetched first, ahead of the panel's; each picture once; none without its address.
    {
        const auto w = bc::merge_wants({{"9014", "http://127.0.0.1:1/Badge/9014.png"}, {"", "x"}, {"9015", ""}},
                                       {{"9001", "u1"}, {"9014", "again"}, {"9002", "u2"}});
        CHECK(w.size() == 3 && w[0].first == "9014" && w[0].second == "http://127.0.0.1:1/Badge/9014.png" && w[1].first == "9001" && w[2].first == "9002");
        CHECK(bc::merge_wants({}, {}).empty());
    }

    const fs::path dir = fresh_dir("badge_cache");
    const std::string png = std::string("\x89PNG\r\n\x1a\n", 8) + std::string(992, 'x'); // 1000 bytes
    bc::Cache cache(dir / "badges", 3500);
    CHECK(!cache.has("1"));
    CHECK(cache.store("1", png) && cache.store("2", png) && cache.store("3", png));
    CHECK(cache.has("1") && cache.has("2") && cache.has("3") && cache.size() == 3000);
    // The least used goes first: 1 was used last, so 2 goes when 4 comes.
    const auto now = fs::file_time_type::clock::now();
    std::error_code ec;
    fs::last_write_time(cache.file_of("1"), now - std::chrono::seconds(10), ec);
    fs::last_write_time(cache.file_of("2"), now - std::chrono::seconds(30), ec);
    fs::last_write_time(cache.file_of("3"), now - std::chrono::seconds(20), ec);
    CHECK(cache.store("4", png));
    CHECK(cache.has("1") && !cache.has("2") && cache.has("3") && cache.has("4") && cache.size() <= 3500);
    cache.touch("3");
    fs::last_write_time(cache.file_of("1"), now - std::chrono::seconds(50), ec);
    CHECK(cache.store("5", png));
    CHECK(!cache.has("1") && cache.has("3"));
    // A picture larger than the cap is still kept alone (the one just stored stays).
    bc::Cache tiny(dir / "tiny", 500);
    CHECK(tiny.store("9", png) && tiny.has("9"));
    // A damaged file: removed, fetched again once only.
    write_file(cache.file_of("6"), "not a picture");
    CHECK(!cache.has("6"));
    CHECK(cache.damaged("6") && !fs::exists(cache.file_of("6")));
    CHECK(!cache.damaged("6"));
    CHECK(cache.forget_all() && !fs::exists(dir / "badges"));

    // The worker: one at a time, stored, the failures said once and not asked again.
    std::atomic<int> asked{0};
    bc::Fetcher f(dir / "fetched", [&](const std::string& url, const std::atomic<bool>&) {
        asked++;
        bc::Fetched r;
        if (url.find("bad") != std::string::npos) {
            r.offline = true;
            return r;
        }
        r.ok = true;
        r.status = 200;
        r.bytes = png;
        return r;
    }, 0);
    f.want({{"10", "https://media.retroachievements.org/Badge/10.png"}, {"11", "https://x/bad"}, {"12", "https://x/bad"}});
    for (int i = 0; i < 400 && (asked < 2 || !f.idle()); i++) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    const auto done = f.take_done();
    CHECK(done.size() == 1 && done[0] == "10");
    CHECK(bc::Cache(dir / "fetched").has("10"));
    // The first offline answer rests the queue: 12 is not tried (each would wait out its timeout).
    CHECK(asked == 2 && f.offline());
    const std::string note = f.take_failure_note();
    CHECK(note.find("offline") != std::string::npos && f.take_failure_note().empty());
    f.want({{"10", "u"}, {"11", "https://x/bad"}}); // stored and failed ones are not asked again
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(asked == 2);
    // Refresh (or the service reached again): the failed ones are asked again.
    f.forget_failures();
    CHECK(!f.offline());
    f.want({{"11", "https://x/bad"}});
    for (int i = 0; i < 400 && asked < 3; i++) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    CHECK(asked == 3);
    // A picture that does not decode is a placeholder for the run: not fetched again.
    f.forget_failures();
    f.fail("13");
    f.want({{"13", "https://media.retroachievements.org/Badge/13.png"}});
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(asked == 3);

    // Sign out drops the worker mid-fetch: the picture it was getting is never stored after.
    std::atomic<bool> entered{false};
    {
        bc::Fetcher g(dir / "race", [&](const std::string&, const std::atomic<bool>& cancel) {
            entered = true;
            for (int i = 0; i < 2000 && !cancel; i++) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            bc::Fetched r;
            r.ok = true;
            r.status = 200;
            r.bytes = png;
            return r;
        }, 0);
        g.want({{"20", "https://media.retroachievements.org/Badge/20.png"}});
        for (int i = 0; i < 400 && !entered; i++) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        CHECK(entered.load());
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(80));
    CHECK(!fs::exists(dir / "race" / "20.png"));
}

// The set read today: only its unlocks are asked, and a log's unlock it held is no longer pending.
inline void test_unlocks_only() {
    const cv::GameProgress base = parsed();
    const cv::Account acc{"Red_01", "Tok42"};
    std::vector<cv::GameProgress> held;
    cv::merge_progress(held, {fresh_copy(base, {1}, {})}, {}, "2026-12-17 20:00");
    CHECK(cv::apply_unlock(held, "pokered", {2, "Cascade Badge", false}));
    CHECK(held[0].achievements[1].pending);
    cv::GameAsk ask{"pokered", base.md5};
    ask.set = held[0].achievements;
    ask.ra_id = held[0].ra_id;
    ask.title = held[0].title;
    int sets = 0, unlocks = 0;
    auto post = [&](const std::string& form) {
        pv::platform::HttpReply h;
        h.result = pv::platform::HttpResult::Ok;
        h.status = 200;
        if (form.find("r=achievementsets") == 0) sets++;
        else unlocks++;
        h.body = form.find("&h=1") != std::string::npos ? R"({"Success":true,"GameID":515,"HardcoreMode":true,"UserUnlocks":[]})"
                                                        : R"({"Success":true,"GameID":515,"HardcoreMode":false,"UserUnlocks":[1,2]})";
        return h;
    };
    auto r = cv::fetch_progress(post, acc, {ask});
    CHECK(r.result == cv::FetchResult::Ok && sets == 0 && unlocks == 2 && r.games.size() == 1);
    cv::merge_progress(held, std::move(r.games), {}, "2026-12-17 21:10");
    const cv::Achievement& c = held[0].achievements[1];
    CHECK(c.unlocked && !c.pending);
    for (const auto& a : held[0].achievements) CHECK(!a.pending);
}

// HTTP 429: the look ends without a game counted as failed, and every request waits a shared pause.
inline void test_busy() {
    const cv::Account acc{"Red_01", "Tok42"};
    const std::vector<cv::GameAsk> games{{"pokered", "3d45c1ee9abd5738df46d2bdda8b57dc"}, {"pokeblue", "50927e843568814f7ed45ec4f944bd8b"}};
    int asked = 0;
    auto post = [&](const std::string& form) {
        asked++;
        pv::platform::HttpReply h;
        h.result = pv::platform::HttpResult::Ok;
        h.status = 200;
        if (form.find("50927e84") != std::string::npos) { // Blue's set: slow down
            h.result = pv::platform::HttpResult::HttpError;
            h.status = 429;
            h.retry_after = 7;
            return h;
        }
        h.body = form.find("r=achievementsets") == 0 ? kTypedSet : R"({"Success":true,"GameID":515,"UserUnlocks":[1]})";
        return h;
    };
    auto r = cv::fetch_progress(post, acc, games);
    CHECK(r.result == cv::FetchResult::Busy && asked == 4);
    CHECK(r.games.size() == 1 && !r.games[0].failed && r.games[0].game == "pokered");
    CHECK(r.detail.find("429") != std::string::npos && r.detail.find("Tok42") == std::string::npos);
    pv::platform::HttpReply h;
    h.status = 429;
    CHECK(cv::busy_pause_seconds(h) == cv::kBusyPauseSeconds);
    h.retry_after = 7;
    CHECK(cv::busy_pause_seconds(h) == 7);
    h.retry_after = 99999;
    CHECK(cv::busy_pause_seconds(h) == cv::kBusyPauseSeconds);
    h.status = 200;
    CHECK(cv::busy_pause_seconds(h) == 0);
    cv::pause_requests(30);
    CHECK(cv::request_pause_left() > 25);
    cv::pause_requests(0);
    CHECK(cv::request_pause_left() == 0);
}

// The service's session start: its form (the account in the body only), its answer's times, and
// the store that holds them for this run.
inline void test_session_times() {
    const cv::Account acc{"Red_01", "Tok42"};
    const std::string form = cv::start_session_form(acc, 724, false, "3d45c1ee9abd5738df46d2bdda8b57dc");
    CHECK(form == "r=startsession&u=Red_01&t=Tok42&g=724&h=0&m=3d45c1ee9abd5738df46d2bdda8b57dc");
    CHECK(cv::start_session_form(acc, 724, true, "").find("&h=1") != std::string::npos);
    cv::SessionTimes t;
    std::string detail;
    // As the service answers (rcheevos reads "Unlocks" and "HardcoreUnlocks", each {ID, When}).
    const std::string body = R"({"Success":true,"HardcoreUnlocks":[{"ID":4401,"When":1734460000}],)"
                             R"("Unlocks":[{"ID":4402,"When":1734470000},{"ID":101000001,"When":1734470000},{"ID":0,"When":1},{"ID":4403,"When":12}],"ServerNow":1734480000})";
    CHECK(cv::read_start_session_reply(200, body, t, &detail) == cv::FetchResult::Ok);
    CHECK(t.dated && t.hardcore.size() == 1 && t.softcore.size() == 1 && t.softcore[0].id == 4402 && t.softcore[0].when == 1734470000);
    CHECK(detail.find("Tok42") == std::string::npos && detail.find("Red_01") == std::string::npos);
    // What was left out, by reason, counts only (no ids or times in the line).
    CHECK(t.dropped_warning == 1 && t.dropped_id == 1 && t.dropped_time == 1);
    CHECK(detail.find("left out: 1 warning entry, 1 without an id, 1 with a time out of range") != std::string::npos);
    CHECK(detail.find("101000001") == std::string::npos && detail.find("1734470000") == std::string::npos);
    // No lists: no dates (the app then shows none).
    CHECK(cv::read_start_session_reply(200, R"({"Success":true})", t, &detail) == cv::FetchResult::Ok && !t.dated);
    CHECK(cv::read_start_session_reply(401, R"({"Success":false,"Code":"invalid_credentials"})", t, &detail) == cv::FetchResult::Refused);
    CHECK(cv::read_start_session_reply(200, R"({"Success":false,"Code":"expired_token","Error":"x"})", t, &detail) == cv::FetchResult::Refused);
    CHECK(cv::read_start_session_reply(200, "<html>", t, &detail) == cv::FetchResult::Malformed);
    // One request, the account never in the detail.
    int posts = 0;
    std::string sent;
    auto post = [&](const std::string& f) {
        posts++;
        sent = f;
        pv::platform::HttpReply h;
        h.result = pv::platform::HttpResult::Ok;
        h.status = 200;
        h.body = body;
        return h;
    };
    const cv::SessionTimesReply r = cv::fetch_session_times(post, acc, 724, false, "");
    CHECK(posts == 1 && sent.rfind("r=startsession&", 0) == 0 && r.result == cv::FetchResult::Ok && r.times.dated);
    // Held for this run: the service's times, a seen moment it does not list yet kept.
    pv::app::dates::RunDates run;
    run.seen("pokered", 4404, false, false, false, "2030-01-01 10:00");
    run.set_service("pokered", r.times);
    const auto* d = run.of("pokered");
    CHECK(d && d->from_service && d->of(4401) && d->of(4402) && d->of(4404) && d->of(4404)->soft == "2030-01-01 10:00");
    CHECK(d->of(4401)->hard == pv::app::dates::local_time(1734460000) && d->of(4401)->soft == d->of(4401)->hard);
    CHECK(pv::app::dates::local_time(1734460000).size() == 16 && pv::app::dates::local_time(0).empty());
    // An answer without times changes nothing.
    const uint64_t v = run.version();
    run.set_service("pokeblue", cv::SessionTimes{});
    CHECK(!run.of("pokeblue") && run.version() == v);
    run.clear();
    CHECK(!run.of("pokered"));
}

// When the session start may go: only for a game the player started in this run, after RetroArch's
// own session start, while it runs with the account, once a session, while signed in.
inline void test_session_times_plan() {
    namespace dt = pv::app::dates;
    // RetroArch's line after its own session start.
    const std::string log = "[INFO] [RCHEEVOS] Starting session for game 724\n[INFO] [RCHEEVOS] 359/359 memory addresses valid\n"
                            "[INFO] [RCHEEVOS] Game 724 loaded, hardcore disabled\n[INFO] [RCHEEVOS] You have 3 of 93 achievements unlocked\n";
    cv::GameLoaded g = cv::game_loaded_in_log(log);
    CHECK(g.ra_id == 724 && !g.hardcore);
    CHECK(cv::game_loaded_in_log("[INFO] [RCHEEVOS] Game 515 loaded, hardcore enabled\n").hardcore);
    CHECK(cv::game_loaded_in_log("[INFO] [RCHEEVOS] Starting session for game 724\n").ra_id == 0); // its own start, not yet loaded
    CHECK(cv::game_loaded_in_log("[INFO] [RCHEEVOS] Unloading game 724\n").ra_id == 0);
    CHECK(cv::game_loaded_in_log("[INFO] [Core] Game 724 loaded, hardcore enabled\n").ra_id == 0);
    // Two in one chunk: the first counts, as across chunks.
    {
        const cv::GameLoaded two = cv::game_loaded_in_log("[INFO] [RCHEEVOS] Game 724 loaded, hardcore disabled\n"
                                                          "[INFO] [RCHEEVOS] Game 515 loaded, hardcore enabled\n");
        CHECK(two.ra_id == 724 && !two.hardcore);
    }
    const std::string me = "player", other = "someone";
    dt::StartedGame s{"pokered", 724, false, true, true, false, me};
    CHECK(dt::may_ask(s, &me, false));
    CHECK(!dt::may_ask(s, nullptr, false)); // signed out
    CHECK(!dt::may_ask(s, &me, true));      // the saved sign-in refused
    CHECK(!dt::may_ask(s, &other, false));  // another account signed in since the game started
    {
        dt::StartedGame x = s;
        x.started_user.clear(); // the account it started with is not known
        CHECK(!dt::may_ask(x, &me, false));
    }
    auto with = [&](auto f) {
        dt::StartedGame x = s;
        f(x);
        return dt::may_ask(x, &me, false);
    };
    CHECK(!with([](dt::StartedGame& x) { x.ra_id = 0; }));             // RetroArch has not started its session yet
    CHECK(!with([](dt::StartedGame& x) { x.session_account = false; })); // started without the account (or achievements off)
    CHECK(!with([](dt::StartedGame& x) { x.running = false; }));        // ended or ending
    CHECK(!with([](dt::StartedGame& x) { x.asked = true; }));           // once a session
    CHECK(!with([](dt::StartedGame& x) { x.game.clear(); }));
    // The plan over a run: games looked at, browsed in the panel or on the card are never sessions,
    // so only the started one is asked, once.
    struct Hh {
        dt::StartedGame s;
    };
    std::vector<Hh> games{{{"pokered", 0, false, true, true, false, me}}, {{"pokeblue", 0, false, false, true, false, me}}};
    int asked = 0;
    std::vector<std::string> who;
    auto frame = [&] {
        for (auto& h : games) {
            if (h.s.asked || h.s.ra_id == 0) continue;
            if (dt::may_ask(h.s, &me, false)) asked++, who.push_back(h.s.game);
            h.s.asked = true; // once a session, whatever the answer
        }
    };
    frame();
    CHECK(asked == 0); // nobody's session started yet
    games[0].s.ra_id = 724;
    frame();
    frame();
    games[1].s.ra_id = 0; // Blue runs without the account: RetroArch never says it loaded
    frame();
    CHECK(asked == 1 && who.size() == 1 && who[0] == "pokered");
    // Signed in as another account while a game runs: the running games are marked asked at the
    // change, and a game whose session loads afterwards still carries the old account: nothing goes.
    std::vector<Hh> later{{{"pokeyellow", 0, false, true, true, false, me}}};
    for (auto& h : later) h.s.asked = true; // the account changed
    later[0].s.ra_id = 1234;
    int later_asked = 0;
    for (auto& h : later)
        if (!h.s.asked && dt::may_ask(h.s, &other, false)) later_asked++;
    CHECK(later_asked == 0);
    later[0].s.asked = false;
    CHECK(!dt::may_ask(later[0].s, &other, false));
}

inline cv::GameProgress listed() {
    cv::GameProgress g = parsed();
    auto& a = g.achievements;
    a[0].unlocked = true;
    a[1].unlocked = true;
    a[2].unlocked = a[2].hardcore = true;
    a[4].unlocked = true;
    return g;
}

// The times this run knows for listed(): from the service, but none for the first unlock.
inline pv::app::dates::GameDates listed_dates() {
    pv::app::dates::GameDates d;
    d.from_service = true;
    d.at[2] = {"2026-12-17 21:04", ""};                 // today
    d.at[3] = {"2026-12-16 08:00", "2026-12-16 09:00"}; // yesterday
    d.at[5] = {"2026-12-14 10:00", ""};                 // an earlier day
    return d;
}

inline std::string order(const std::vector<bc::Entry>& rows) {
    std::string s;
    for (const auto& e : rows) s += (s.empty() ? "" : " ") + (e.index < 0 ? "[" + e.group + "]" : std::to_string(e.index));
    return s;
}

inline void test_filters_and_sorts() {
    const cv::GameProgress g = listed();
    const std::string today = "2026-12-17";
    CHECK(order(bc::list_rows(g, bc::Show::All, 0, bc::Sort::SetOrder, today)) == "0 1 2 3 4");
    CHECK(order(bc::list_rows(g, bc::Show::Missing, 0, bc::Sort::SetOrder, today)) == "3");
    CHECK(order(bc::list_rows(g, bc::Show::Unlocked, 0, bc::Sort::SetOrder, today)) == "0 1 2 4");
    CHECK(order(bc::list_rows(g, bc::Show::All, bc::kProgression, bc::Sort::SetOrder, today)) == "0 1");
    CHECK(order(bc::list_rows(g, bc::Show::Missing, bc::kMissable, bc::Sort::SetOrder, today)) == "3"); // missables still to get
    CHECK(order(bc::list_rows(g, bc::Show::Unlocked, bc::kMissable, bc::Sort::SetOrder, today)).empty());
    CHECK(order(bc::list_rows(g, bc::Show::All, bc::kWin | bc::kMissable, bc::Sort::SetOrder, today)) == "2 3");
    CHECK(bc::type_count(g, bc::Show::All, cv::AchType::Progression) == 2 && bc::type_count(g, bc::Show::Missing, cv::AchType::Missable) == 1);
    CHECK(order(bc::list_rows(g, bc::Show::All, 0, bc::Sort::UnlockedFirst, today)) == "0 1 2 4 3");
    CHECK(order(bc::list_rows(g, bc::Show::All, 0, bc::Sort::Points, today)) == "3 2 0 1 4");
    CHECK(order(bc::list_rows(g, bc::Show::All, 0, bc::Sort::Rarest, today)) == "2 1 0 3 4");
    // Newest first: by day (the later of the two times), then those without a time, then the locked ones.
    const auto d = listed_dates();
    CHECK(order(bc::list_rows(g, bc::Show::All, 0, bc::Sort::Newest, today, &d)) ==
          "[today] 1 [yesterday] 2 [day:2026-12-14] 4 [nodate] 0 3");
    // Without the service's times in this run: Unlocked first, no day groups (never a made-up order).
    CHECK(order(bc::list_rows(g, bc::Show::All, 0, bc::Sort::Newest, today)) == "0 1 2 4 3");
    pv::app::dates::GameDates seen_only = d;
    seen_only.from_service = false; // only moments seen in this run
    CHECK(order(bc::list_rows(g, bc::Show::All, 0, bc::Sort::Newest, today, &seen_only)) == "0 1 2 4 3");
    CHECK(!bc::sort_enabled(bc::Sort::Newest, nullptr) && !bc::sort_enabled(bc::Sort::Newest, &seen_only) && bc::sort_enabled(bc::Sort::Newest, &d));
    CHECK(bc::sort_enabled(bc::Sort::Points, nullptr));
    CHECK(bc::sort_in_use(bc::Sort::Newest, g, nullptr) == bc::Sort::UnlockedFirst && bc::sort_in_use(bc::Sort::Newest, g, &d) == bc::Sort::Newest);
    CHECK(bc::sort_in_use(bc::Sort::Points, g, nullptr) == bc::Sort::Points);
    CHECK(order(bc::list_rows(g, bc::Show::All, 0, bc::Sort::ByType, today)) ==
          "[type:progression] 0 1 [type:win_condition] 2 [type:missable] 3 [type:] 4");
    CHECK(bc::day_before("2026-03-01") == "2026-02-28" && bc::day_before("2024-03-01") == "2024-02-29" &&
          bc::day_before("2027-01-01") == "2026-12-31" && bc::day_before("x").empty());
    CHECK(bc::short_date("2026-12-17 21:04", true) == "17 Dec 21:04" && bc::short_date("2026-12-07 21:04", false) == "7 Dec" &&
          bc::short_date("", true).empty());
    CHECK(bc::sort_from_id(bc::sort_id(bc::Sort::Newest)) == bc::Sort::Newest && bc::sort_from_id("x") == bc::Sort::UnlockedFirst);
    // The default is Unlocked first; "set" is what older versions wrote without a choice.
    CHECK(bc::sort_from_id(pv::app::Config{}.achievements_sort) == bc::Sort::UnlockedFirst);
    CHECK(bc::sort_from_id("set") == bc::Sort::UnlockedFirst && bc::sort_from_id(bc::sort_id(bc::Sort::SetOrder)) == bc::Sort::SetOrder);
    // Type to jump: the next title with those letters, round the list; a longer prefix stays.
    const auto rows = bc::list_rows(g, bc::Show::All, 0, bc::Sort::SetOrder, today);
    CHECK(bc::jump_to(rows, g, "c", 0, true) == 1);
    CHECK(bc::jump_to(rows, g, "c", 1, true) == 2);
    CHECK(bc::jump_to(rows, g, "c", 2, true) == 1);
    CHECK(bc::jump_to(rows, g, "ch", 1, false) == 2);
    CHECK(bc::jump_to(rows, g, "CA", 1, false) == 1);
    CHECK(bc::jump_to(rows, g, "z", 0, true) == -1);
    const auto grouped = bc::list_rows(g, bc::Show::All, 0, bc::Sort::Newest, today, &d);
    CHECK(bc::jump_to(grouped, g, "b", 0, true) == 5); // Bike Ride (headers skipped)
    CHECK(bc::jump_to(grouped, g, "b", 5, true) == 7); // then Boulder, with no time known
}

// A save's last play in the panel's day words, and its play time in hours and minutes.
inline void test_played_line() {
    namespace pl = pv::app::played;
    const std::string today = "2026-12-18";
    pl::When w = pl::when("2026-12-18 18:12", today);
    CHECK(w.day == pl::Day::Today && w.text == "18:12");
    w = pl::when("2026-12-17 09:02", today);
    CHECK(w.day == pl::Day::Yesterday && w.text == "09:02");
    w = pl::when("2026-12-16 23:59", today);
    CHECK(w.day == pl::Day::Date && w.text == "16 Dec");
    w = pl::when("2026-01-02 10:00", today); // this year
    CHECK(w.day == pl::Day::Date && w.text == "2 Jan");
    w = pl::when("2025-11-30 10:00", today); // over a year
    CHECK(w.day == pl::Day::Date && w.text == "30 Nov 2025");
    w = pl::when("2026-12-31 20:00", "2027-01-01"); // yesterday across the year
    CHECK(w.day == pl::Day::Yesterday && w.text == "20:00");
    w = pl::when("2026-12-30 20:00", "2027-01-01"); // last year, two days ago: its year
    CHECK(w.day == pl::Day::Date && w.text == "30 Dec 2026");
    w = pl::when("2026-12-18", today); // no time stored
    CHECK(w.day == pl::Day::Today && w.text.empty());
    CHECK(pl::when("", today).day == pl::Day::None && pl::when("yesterday", today).day == pl::Day::None);
    const std::string hm = "{}h {}m", m = "{}m";
    CHECK(pl::time(18, 12, hm, m) == "18h 12m");
    CHECK(pl::time(0, 0, hm, m) == "0m");
    CHECK(pl::time(0, 45, hm, m) == "45m");
    CHECK(pl::time(12, 0, hm, m) == "12h 0m");
    CHECK(pl::time(255, 59, hm, m) == "255h 59m"); // over 100 hours (a Game Boy save's most)
    CHECK(pl::time(999, 5, hm, m) == "999h 5m");
    CHECK(pl::time(1, 75, hm, m) == "2h 15m" && pl::time(-1, -3, hm, m) == "0m");
}

inline void test_layout() {
    using pv::app::page::content_bottom;
    for (auto [w, h] : {std::pair<double, double>{1280, 688}, {1366, 736}, {1920, 1048}}) {
        const double u = std::clamp(std::min(w / 1920.0, h / 1080.0), 2.0 / 3.0, 3.0);
        const bc::PanelLayout l = bc::panel_layout(w, 72 * u, content_bottom(h, u, 1.0, true), u, 1.0);
        CHECK(l.w >= 440 && l.w <= 600);
        CHECK(l.badge >= 48 && l.row >= l.badge + 16);
        CHECK(l.title_px >= 14 && l.desc_px >= 12 && l.small_px >= 12);
        CHECK(l.control >= 32);
        CHECK_MSG(l.list >= 5 * l.row, std::to_string(w) + "x" + std::to_string(h) + ": " + std::to_string(l.list / l.row) + " rows");
        if (w == 1280) CHECK(l.w == 440 && l.header == 52 && l.progress == 112 && l.badge == 48 && l.row == 64 && !l.chip_words);
        if (w == 1920) CHECK(l.w == 600 && l.badge >= 64 && l.chip_words);
    }
    // 150 % display: text grows with the floor.
    const bc::PanelLayout big = bc::panel_layout(1280, 48, 650, 2.0 / 3.0, 1.5);
    CHECK(big.title_px >= 21 && big.desc_px >= 18);
}

inline void test_stage_tab() {
    using pv::app::ScreenShape;
    // No handheld loses a size step with the tab's gutter; where one would, the tab is a medal only.
    int full = 0, medal = 0;
    for (auto [w, h] : {std::pair<double, double>{1280, 688}, {1366, 736}, {1920, 1048}}) {
        const double u = std::clamp(std::min(w / 1920.0, h / 1080.0), 2.0 / 3.0, 3.0);
        const double dw = 58 * u, dh = 230 * u;
        const pv::app::StageRect dock{w - dw - 8 * u, h - 30 * u - dh, dw + 8 * u, dh};
        const bc::TabRect tab = bc::tab_rect(w, h, u, 1.0, false);
        CHECK(tab.x == 0 && std::abs(tab.y - dock.y) < 0.01 && std::abs(tab.h - dock.h) < 0.01);
        const pv::app::StageRect clear = bc::tab_keep_clear(tab, u);
        const ScreenShape shapes[] = {ScreenShape::GameBoy, ScreenShape::SuperGameBoy, ScreenShape::GameBoyAdvance};
        for (int n = 1; n <= 4; n++) {
            std::vector<int> pick(n, 0);
            while (true) {
                std::vector<ScreenShape> s;
                for (int k : pick) s.push_back(shapes[k]);
                for (int focus = 0; focus < n; focus++) {
                    const bool fits = bc::tab_fits_stage(s, focus, w, h, 124 * u, dock, clear);
                    (fits ? full : medal)++;
                    // The layout the app draws: with the gutter only when it fits; never smaller than without.
                    const auto free = pv::app::stage_layout(s, focus, w, h, 124 * u, dock);
                    const auto drawn = pv::app::stage_layout(s, focus, w, h, 124 * u, dock, fits ? clear : pv::app::StageRect{});
                    for (size_t i = 0; i < free.size(); i++) CHECK(drawn[i].picture >= free[i].picture);
                    if (fits)
                        for (const auto& slot : drawn)
                            if (slot.y < clear.y + clear.h && clear.y < slot.y + slot.h) CHECK(slot.x >= clear.x + clear.w);
                }
                int k = 0;
                while (k < n && ++pick[k] == 3) pick[k++] = 0;
                if (k == n) break;
            }
        }
        // One Game Boy at 1920x1080 keeps the whole tab.
        CHECK(bc::tab_fits_stage({ScreenShape::GameBoy}, 0, w, h, 124 * u, dock, clear) || w < 1900);
    }
    CHECK(full > 0);
    printf("    stage tab: full %d, medal only %d (layouts tried)\n", full, medal);
    // The hint bar starts right of the tab; the medal sits in the hint band.
    const double u = 2.0 / 3.0;
    const bc::TabRect t = bc::tab_rect(1280, 688, u, 1.0, false), m = bc::tab_rect(1280, 688, u, 1.0, true);
    CHECK(std::abs(bc::hint_left(t, u) - (58 * u + 16 * u)) < 0.01);
    CHECK(bc::hint_left(m, u) == m.w + 16 * u && m.w >= 40);
    const double band = pv::app::page::hint_band(u, 1.0);
    CHECK(m.y >= 688 - band - 0.01 && m.y + m.h <= 688 + 0.01);
}

inline void test_keys() {
    using namespace pv::app;
    CHECK(host_shortcut(vk::A, KeyMods{true, false, false, false}) == kHostKeyAchievements);
    CHECK(host_shortcut(vk::A, KeyMods{false, false, false, false}) == -1); // plain A is the game's
    CHECK(host_shortcut(vk::A, KeyMods{true, true, false, false}) == -1);
    CHECK(host_watches_key(vk::A));
    const unsigned ctrl_a = 1u << kHostKeyAchievements;
    CHECK(bc::toggle_key(ctrl_a, false) && !bc::toggle_key(ctrl_a, true) && !bc::toggle_key(0, false));
    // Taken from a game window in front, release included.
    unsigned held = 0, pressed = 0;
    HostKeyEvent e;
    e.vk = vk::A;
    e.down = true;
    e.ctrl = true;
    e.game_in_front = true;
    CHECK(route_host_key(e, held, pressed) == HostKeyRoute::Take && pressed == ctrl_a);
    e.down = false;
    e.ctrl = false;
    CHECK(route_host_key(e, held, pressed) == HostKeyRoute::Take);
    e.down = true; // a plain A afterwards goes to the game
    pressed = 0;
    CHECK(route_host_key(e, held, pressed) == HostKeyRoute::Pass && pressed == 0);
    // The pad: View, and the triggers page.
    uint32_t stick = 0;
    CHECK(nav::from_xinput({xi::Back}, 0, 0, stick) == nav::bit(nav::Button::View));
    CHECK(nav::from_xinput({}, 0, 0, stick, 0.9, 0.1) == nav::bit(nav::Button::PagePrev));
    CHECK(nav::from_xinput({}, 0, 0, stick, 0, 0.6) == nav::bit(nav::Button::PageNext));
    // The hint bar while the panel has the keys.
    nav::HintPage p;
    p.badges = true;
    p.badges_docked = true;
    const auto h = nav::hint_items(p);
    CHECK(h.size() == 7 && h[0].label == nav::HintLabel::Expand && h[4].label == nav::HintLabel::Shelf &&
          h.back().label == nav::HintLabel::Refresh);
    p.badges_docked = false;
    p.undo = true;
    const auto h2 = nav::hint_items(p);
    CHECK(h2.size() == 6 && h2.back().label == nav::HintLabel::Undo);
}

} // namespace badge_case_tests
