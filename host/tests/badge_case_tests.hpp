// The achievements panel's rules: the set's types, badges and rarity kept from the service's
// answer, the file's newer version read beside the older one, the unlock diary, set updates, the
// game's ribbon, the badge frames, the badge picture cache, the list's filters and sorts, the
// panel's sizes, the stage tab and the Ctrl+A rule.
#pragma once

#include "app/BadgeCache.hpp"
#include "app/BadgeCase.hpp"
#include "app/PageLayout.hpp"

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

inline void test_file_versions() {
    const fs::path dir = fresh_dir("badge_case_file");
    const fs::path file = cv::progress_file(dir);
    std::string err, updated;
    // The older file (version 2) still reads, with no types or diary.
    std::vector<cv::GameProgress> games{parsed()};
    games[0].achievements[0].unlocked = true;
    CHECK(cv::save_progress(file, games, "2026-12-17 10:00", "Red_01", &err));
    std::string text = pv::platform::read_text(file);
    CHECK(text.find("\"version\": 3") != std::string::npos || text.find("\"version\":3") != std::string::npos);
    const size_t at = text.find("\"version\"");
    if (at != std::string::npos) text.replace(text.find('3', at), 1, "2");
    write_file(file, text);
    auto back = cv::load_progress(file, "Red_01", &updated);
    CHECK(back.size() == 1 && back[0].achievements.size() == 5);
    // Every field round-trips.
    games[0].achievements[0].unlocked_at = "2026-12-17 21:04";
    games[0].achievements[0].unlocked_src = cv::DateSource::Seen;
    games[0].achievements[0].hc_at = "2026-12-17 21:05";
    games[0].achievements[1].is_new = true;
    games[0].set_ids = "abc";
    games[0].set_fetched = "2026-12-17";
    games[0].set_added = 2;
    CHECK(cv::save_progress(file, games, "2026-12-17 10:00", "Red_01", &err));
    back = cv::load_progress(file, "Red_01", &updated);
    CHECK(back.size() == 1);
    if (back.size() == 1 && back[0].achievements.size() == 5) {
        const auto& a = back[0].achievements;
        CHECK(a[0].type == cv::AchType::Progression && a[0].badge == "250336" && a[0].badge_url == games[0].achievements[0].badge_url);
        CHECK(a[0].rarity == 61.2 && a[0].rarity_hc == 30.5 && a[1].rarity_hc < 0);
        CHECK(a[0].unlocked_at == "2026-12-17 21:04" && a[0].unlocked_src == cv::DateSource::Seen && a[0].hc_at == "2026-12-17 21:05");
        CHECK(a[1].is_new && !a[0].is_new);
        CHECK(back[0].set_ids == "abc" && back[0].set_fetched == "2026-12-17" && back[0].set_added == 2);
    }
    // A file of a version it does not know is not read.
    text = pv::platform::read_text(file);
    text.replace(text.find('3', text.find("\"version\"")), 1, "9");
    write_file(file, text);
    CHECK(cv::load_progress(file, "Red_01", &updated).empty());
}

inline cv::GameProgress fresh_copy(const cv::GameProgress& g, std::initializer_list<uint32_t> unlocked, std::initializer_list<uint32_t> hard) {
    cv::GameProgress f = g;
    for (auto& a : f.achievements) {
        a.unlocked_at.clear(), a.hc_at.clear(), a.unlocked_src = cv::DateSource::None, a.is_new = false;
        a.hardcore = std::find(hard.begin(), hard.end(), a.id) != hard.end();
        a.unlocked = a.hardcore || std::find(unlocked.begin(), unlocked.end(), a.id) != unlocked.end();
    }
    f.set_fetched = "fresh";
    return f;
}

inline void test_diary() {
    const cv::GameProgress base = parsed();
    std::vector<cv::GameProgress> held;
    // A game's first look stamps nothing (years-old unlocks are not today's).
    cv::merge_progress(held, {fresh_copy(base, {1, 2}, {})}, {}, "2026-12-17 20:00");
    CHECK(held.size() == 1 && held[0].achievements[0].unlocked && held[0].achievements[0].unlocked_at.empty());
    CHECK(held[0].set_fetched == "2026-12-17" && !held[0].set_ids.empty() && held[0].set_added == 0);
    for (const auto& a : held[0].achievements) CHECK(!a.is_new && a.unlocked_src == cv::DateSource::None);
    // Seen in a game's log: dated as it happened.
    CHECK(cv::apply_unlock(held, "pokered", {3, "Champion", false}, "2026-12-17 21:04"));
    CHECK(held[0].achievements[2].unlocked_at == "2026-12-17 21:04" && held[0].achievements[2].unlocked_src == cv::DateSource::Seen);
    CHECK(held[0].achievements[2].hc_at.empty());
    // Hardcore later: its own date; the first stays.
    CHECK(cv::apply_unlock(held, "pokered", {3, "Champion", true}, "2026-12-17 22:00"));
    CHECK(held[0].achievements[2].unlocked_at == "2026-12-17 21:04" && held[0].achievements[2].hc_at == "2026-12-17 22:00");
    // The next look: the seen one keeps its date; one earned elsewhere is noticed now.
    cv::merge_progress(held, {fresh_copy(base, {1, 2, 3, 5}, {3})}, {}, "2026-12-18 09:00");
    const auto& a = held[0].achievements;
    CHECK(a[2].unlocked_at == "2026-12-17 21:04" && a[2].unlocked_src == cv::DateSource::Seen && a[2].hc_at == "2026-12-17 22:00");
    CHECK(a[4].unlocked_at == "2026-12-18 09:00" && a[4].unlocked_src == cv::DateSource::Noticed);
    CHECK(a[0].unlocked_at.empty() && a[1].unlocked_at.empty()); // undated: Earlier
    CHECK(held[0].set_fetched == "2026-12-18");
    // Upgraded to hardcore elsewhere: its hardcore date is noticed, its first stays undated.
    cv::merge_progress(held, {fresh_copy(base, {1, 2, 3, 5}, {1, 3})}, {}, "2026-12-18 10:00");
    CHECK(held[0].achievements[0].hc_at == "2026-12-18 10:00" && held[0].achievements[0].unlocked_at.empty());
    // A failed look keeps the diary.
    cv::GameProgress broken;
    broken.game = "pokered";
    broken.md5 = base.md5;
    broken.failed = true;
    cv::merge_progress(held, {broken}, {}, "2026-12-18 11:00");
    CHECK(held[0].achievements[4].unlocked_src == cv::DateSource::Noticed && held[0].failed);
    // Another ROM of the game is a first look: nothing carries over.
    cv::GameProgress other = fresh_copy(base, {1, 2, 3, 4, 5}, {});
    other.md5 = "00000000000000000000000000000000";
    cv::merge_progress(held, {other}, {}, "2026-12-18 12:00");
    for (const auto& x : held[0].achievements) CHECK(x.unlocked_at.empty() && !x.is_new);
    // A cache reset (nothing held): a first look again.
    held.clear();
    cv::merge_progress(held, {fresh_copy(base, {1, 2, 3, 4, 5}, {})}, {}, "2026-12-19 08:00");
    for (const auto& x : held[0].achievements) CHECK(x.unlocked_at.empty());
    // Unlocks only (the set was read today): the list held is asked for its unlocks.
    held.clear();
    cv::merge_progress(held, {fresh_copy(base, {1}, {})}, {}, "2026-12-19 08:00");
    cv::GameProgress unlocks_only = fresh_copy(base, {1, 2}, {});
    unlocks_only.set_fetched.clear();
    cv::merge_progress(held, {unlocks_only}, {}, "2026-12-19 09:00");
    CHECK(held[0].set_fetched == "2026-12-19" && held[0].achievements[1].unlocked_src == cv::DateSource::Noticed);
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
    held[1].achievements[0].unlocked_at = "2026-12-19 21:40";
    cv::merge_progress(held, {fresh_copy(base, {1, 3}, {})}, {}, "2026-12-20 10:00");
    CHECK(held.size() == 2 && held[1].game == "pokeblue" && held[1].unlocked() == 2 && held[1].achievements[0].unlocked_at == "2026-12-19 21:40");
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
    CHECK(cv::apply_unlock(held, "pokered", {2, "Cascade Badge", false}, "2026-12-17 21:04"));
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
    CHECK(c.unlocked && !c.pending && c.unlocked_at == "2026-12-17 21:04" && c.unlocked_src == cv::DateSource::Seen);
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

// An unlock seen before the game's first look: its moment waits in the diary for the list.
inline void test_early_seen() {
    const cv::GameProgress base = parsed();
    std::vector<cv::GameProgress> held;
    std::vector<cv::EarlySeen> early;
    CHECK(!cv::apply_unlock(held, "pokered", {2, "Cascade Badge", false}, "2026-12-17 21:04"));
    CHECK(cv::keep_early(early, held, "pokered", {2, "Cascade Badge", false}, "2026-12-17 21:04") && early.size() == 1);
    CHECK(cv::keep_early(early, held, "pokered", {2, "Cascade Badge", true}, "2026-12-17 21:06") && early.size() == 1);
    CHECK(early[0].hardcore && early[0].at == "2026-12-17 21:04");
    // Kept in the file.
    const fs::path dir = fresh_dir("badge_early");
    std::string err;
    CHECK(cv::save_progress(dir / "achievements.json", held, "u", "Red_01", &err, &early));
    std::vector<cv::EarlySeen> back;
    cv::load_progress(dir / "achievements.json", "Red_01", nullptr, &back);
    CHECK(back.size() == 1 && back[0].game == "pokered" && back[0].id == 2 && back[0].hardcore && back[0].at == "2026-12-17 21:04");
    // The first look comes: the moment dates the unlock (seen), and goes.
    cv::merge_progress(held, {fresh_copy(base, {2}, {2})}, {}, "2026-12-17 21:10");
    CHECK(held[0].achievements[1].unlocked_at.empty());
    CHECK(cv::apply_early(early, held, "2026-12-17 21:10"));
    const cv::Achievement& c = held[0].achievements[1];
    CHECK(c.unlocked_at == "2026-12-17 21:04" && c.unlocked_src == cv::DateSource::Seen && c.hc_at == "2026-12-17 21:04" && early.empty());
    for (size_t i = 0; i < held[0].achievements.size(); i++)
        if (i != 1) CHECK(held[0].achievements[i].unlocked_at.empty());
    // A list held: apply_unlock dates it, nothing is kept.
    CHECK(!cv::keep_early(early, held, "pokered", {3, "Champion", false}, "2026-12-17 22:00") && early.empty());
    // Not counted by the service yet: kept for the day, then dropped.
    early.push_back({"pokered", 3, false, "2026-12-17 22:00"});
    CHECK(!cv::apply_early(early, held, "2026-12-17 22:05") && early.size() == 1);
    CHECK(!cv::apply_early(early, held, "2026-12-18 08:00") && early.empty());
    // An id the list does not have goes; a game with no list yet waits for the day.
    early.push_back({"pokered", 77, false, "2026-12-18 08:00"});
    early.push_back({"pokeblue", 9, false, "2026-12-18 08:00"});
    cv::apply_early(early, held, "2026-12-18 08:01");
    CHECK(early.size() == 1 && early[0].game == "pokeblue");
}

inline cv::GameProgress listed() {
    cv::GameProgress g = parsed();
    auto& a = g.achievements;
    a[0].unlocked = true;                                         // undated
    a[1].unlocked = true, a[1].unlocked_at = "2026-12-17 21:04";  // today
    a[2].unlocked = a[2].hardcore = true, a[2].unlocked_at = "2026-12-16 08:00", a[2].hc_at = "2026-12-16 09:00"; // yesterday
    a[4].unlocked = true, a[4].unlocked_at = "2026-12-14 10:00";  // an earlier day
    return g;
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
    // Newest first: by day (the later of the two dates), then Earlier, then the locked ones.
    CHECK(order(bc::list_rows(g, bc::Show::All, 0, bc::Sort::Newest, today)) ==
          "[today] 1 [yesterday] 2 [day:2026-12-14] 4 [earlier] 0 3");
    CHECK(order(bc::list_rows(g, bc::Show::All, 0, bc::Sort::ByType, today)) ==
          "[type:progression] 0 1 [type:win_condition] 2 [type:missable] 3 [type:] 4");
    CHECK(bc::day_before("2026-03-01") == "2026-02-28" && bc::day_before("2024-03-01") == "2024-02-29" &&
          bc::day_before("2027-01-01") == "2026-12-31" && bc::day_before("x").empty());
    CHECK(bc::short_date("2026-12-17 21:04", true) == "17 Dec 21:04" && bc::short_date("2026-12-07 21:04", false) == "7 Dec" &&
          bc::short_date("", true).empty());
    CHECK(bc::sort_from_id(bc::sort_id(bc::Sort::Newest)) == bc::Sort::Newest && bc::sort_from_id("x") == bc::Sort::SetOrder);
    // Type to jump: the next title with those letters, round the list; a longer prefix stays.
    const auto rows = bc::list_rows(g, bc::Show::All, 0, bc::Sort::SetOrder, today);
    CHECK(bc::jump_to(rows, g, "c", 0, true) == 1);
    CHECK(bc::jump_to(rows, g, "c", 1, true) == 2);
    CHECK(bc::jump_to(rows, g, "c", 2, true) == 1);
    CHECK(bc::jump_to(rows, g, "ch", 1, false) == 2);
    CHECK(bc::jump_to(rows, g, "CA", 1, false) == 1);
    CHECK(bc::jump_to(rows, g, "z", 0, true) == -1);
    const auto grouped = bc::list_rows(g, bc::Show::All, 0, bc::Sort::Newest, today);
    CHECK(bc::jump_to(grouped, g, "b", 0, true) == 5); // Bike Ride (headers skipped)
    CHECK(bc::jump_to(grouped, g, "b", 5, true) == 7); // then Boulder, under Earlier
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
