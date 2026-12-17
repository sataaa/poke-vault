// The Trainer Card: the recent unlocks by day, Almost there's order, the Don't miss selection,
// the Hall of Fame's levels and its "+n new" after a set update, the totals by console, the
// stars, the search, the card's sizes, and the queue that asks about many games one at a time.
#pragma once

#include <chrono>

#include "app/TrainerCard.hpp"

namespace trainer_card_tests {

namespace cv = pv::app::cheevos;
namespace cd = pv::app::card;
using cv::Ribbon;

// `n` achievements: two progression, a win condition, a missable, the rest plain.
inline cv::GameProgress game(const std::string& id, int n = 6) {
    cv::GameProgress g;
    g.game = id;
    g.md5 = "md5-" + id;
    g.ra_id = 100;
    g.unlocks_known = true;
    for (int i = 0; i < n; i++) {
        cv::Achievement a;
        a.id = (uint32_t)(1000 + i);
        a.title = i == 0 ? "Boulder Badge" : i == 1 ? "Cascade Badge" : i == 2 ? "Champion" : i == 3 ? "Catch Mew" : "Extra " + std::to_string(i);
        a.description = i == 3 ? "Catch the Pokémon under the truck" : "Plain";
        a.points = (uint32_t)(5 * (i + 1));
        a.type = i < 2 ? cv::AchType::Progression : i == 2 ? cv::AchType::Win : i == 3 ? cv::AchType::Missable : cv::AchType::Standard;
        g.achievements.push_back(a);
    }
    return g;
}

inline void unlock(cv::GameProgress& g, int i, bool hard, const std::string& at = {}) {
    cv::Achievement& a = g.achievements[(size_t)i];
    a.unlocked = true;
    a.hardcore = a.hardcore || hard;
    if (!at.empty()) a.unlocked_at = at;
    if (hard && !at.empty()) a.hc_at = at;
}

inline std::vector<cd::Owned> owned(const std::vector<cv::GameProgress>& held, const std::string& shelf = "gb") {
    std::vector<cd::Owned> o;
    for (const auto& g : held) o.push_back({g.game, shelf, &g, {}});
    return o;
}

inline void test_recent_grouping() {
    std::vector<cv::GameProgress> held{game("pokered"), game("pokeblue")};
    unlock(held[0], 0, false, "2026-12-17 21:04");
    unlock(held[0], 1, false, "2026-12-16 20:00");
    unlock(held[1], 0, true, "2026-12-17 22:10");
    unlock(held[1], 1, false, "2026-12-10 09:00");
    unlock(held[1], 4, false); // undated: before the diary
    unlock(held[0], 5, false);
    const auto games = owned(held);
    cd::Recent r = cd::recent(games, "2026-12-17", false);
    CHECK(r.undated == 2);
    CHECK(r.rows.size() == 7); // today (2), yesterday (1), 10 Dec (1): 3 headers + 4 unlocks
    CHECK(r.rows[0].group == "today" && r.rows[0].ach == -1);
    CHECK(r.rows[1].game == 1 && r.rows[1].ach == 0); // 22:10 before 21:04
    CHECK(r.rows[2].game == 0 && r.rows[2].ach == 0);
    CHECK(r.rows[3].group == "yesterday");
    CHECK(r.rows[5].group == "day:2026-12-10");
    // The footer opened: the undated ones follow under Earlier, in shelf order.
    r = cd::recent(games, "2026-12-17", true);
    CHECK(r.rows.size() == 10 && r.rows[7].group == "earlier" && r.rows[8].game == 0 && r.rows[9].game == 1);
    // At most `max` dated unlocks.
    CHECK(cd::recent(games, "2026-12-17", false, 1).rows.size() == 2);
    // This week: the last seven days, today included (10 Dec is eight days back).
    CHECK(cd::this_week(games, "2026-12-17") == 3);
    CHECK(cd::this_week(games, "2026-12-16") == 2); // 16 Dec and the 10th; tomorrow's do not count
    CHECK(cd::days_before("2026-03-01", 1) == "2026-02-28" && cd::days_before("2026-01-03", 6) == "2025-12-28");
    // A game with no set, or not read, adds nothing.
    cv::GameProgress none = game("pokegreen");
    none.ra_id = 0;
    unlock(none, 0, false, "2026-12-17 10:00");
    std::vector<cd::Owned> with_none = games;
    with_none.push_back({"pokegreen", "gb", &none, {}});
    with_none.push_back({"pokeyellow", "gb", nullptr, {}});
    CHECK(cd::recent(with_none, "2026-12-17", false).rows.size() == 7);
}

inline void test_almost_there_order() {
    std::vector<cv::GameProgress> held{game("a", 10), game("b", 10), game("c", 10), game("d", 4), game("e", 10)};
    for (int i = 0; i < 6; i++) unlock(held[0], i, false); // 6/10: 4 left
    for (int i = 0; i < 8; i++) unlock(held[1], i, false); // 8/10: 2 left
    for (int i = 0; i < 4; i++) unlock(held[2], i, false); // 4/10: under half, not shown
    for (int i = 0; i < 4; i++) unlock(held[3], i, true);  // mastered: not shown
    for (int i = 0; i < 10; i++) unlock(held[4], i, i < 7); // completed, 3 left to master
    const auto games = owned(held);
    const auto a = cd::almost_there(games);
    CHECK(a.size() == 3);
    CHECK(a[0].game == 1 && a[0].left == 2 && !a[0].to_master && a[0].points_left == 45 + 50);
    CHECK(a[1].game == 4 && a[1].left == 3 && a[1].to_master);
    CHECK(a[2].game == 0 && a[2].left == 4 && a[2].next == -1); // beaten: no next step
    // Exactly half counts; the next progression step comes along.
    std::vector<cv::GameProgress> half{game("h", 4)};
    unlock(half[0], 2, false);
    unlock(half[0], 3, false);
    const auto h = cd::almost_there(owned(half));
    CHECK(h.size() == 1 && h[0].next == 0);
}

inline void test_dont_miss_selection() {
    std::vector<cv::GameProgress> held{game("started"), game("untouched"), game("beaten"), game("recent"), game("got-it")};
    unlock(held[0], 0, false, "2026-12-01 10:00");
    for (int i : {0, 1, 2}) unlock(held[2], i, false, "2026-12-02 10:00"); // beaten: its missable no longer at risk
    unlock(held[3], 4, false, "2026-12-15 10:00");
    unlock(held[4], 3, false, "2026-12-16 10:00"); // its missable unlocked: nothing to show
    auto games = owned(held);
    auto rows = cd::dont_miss(games);
    CHECK(rows.size() == 4);
    CHECK(rows[0].game == 3 && rows[0].ach == -1 && rows[1].ach == 3); // played most recently first
    CHECK(rows[2].game == 0 && rows[3].ach == 3);
    // The save's last play counts as played too.
    games[0].played = "2026-12-17 08:00";
    rows = cd::dont_miss(games);
    CHECK(rows[0].game == 0);
}

inline void test_hall_of_fame() {
    std::vector<cv::GameProgress> held{game("beat"), game("comp"), game("mast"), game("reopened"), game("none")};
    for (int i : {0, 1, 2}) unlock(held[0], i, false, "2026-12-10 10:00");
    for (int i = 0; i < 6; i++) unlock(held[1], i, i == 0, "2026-12-12 10:00");
    for (int i = 0; i < 6; i++) unlock(held[2], i, true, "2026-12-14 1" + std::to_string(i) + ":00");
    for (int i = 0; i < 6; i++) unlock(held[3], i, true, "2026-12-05 10:00");
    // A set update added two achievements to a mastered game.
    held[3].best = Ribbon::Mastered;
    for (int i = 0; i < 2; i++) {
        cv::Achievement x;
        x.id = (uint32_t)(5000 + i);
        x.title = "New";
        held[3].achievements.push_back(x);
    }
    unlock(held[4], 4, false);
    const auto hall = cd::hall_of_fame(owned(held));
    CHECK(hall.size() == 4);
    CHECK(hall[0].game == 2 && hall[0].level == Ribbon::Mastered && hall[0].at == "2026-12-14 15:00");
    CHECK(hall[1].game == 1 && hall[1].level == Ribbon::Completed);
    CHECK(hall[2].game == 0 && hall[2].level == Ribbon::Beaten && hall[2].reopened == 0);
    CHECK(hall[3].game == 3 && hall[3].level == Ribbon::Mastered && hall[3].now == Ribbon::Beaten && hall[3].reopened == 2);
    CHECK(hall[3].at == "2026-12-05 10:00"); // the day it was mastered, before the update
}

inline void test_by_console_and_totals() {
    std::vector<cv::GameProgress> held{game("red"), game("gold"), game("ruby", 10)};
    for (int i = 0; i < 3; i++) unlock(held[0], i, true);
    unlock(held[1], 0, false);
    std::vector<cd::Owned> games{{"red", "gb", &held[0], {}}, {"gold", "gbc", &held[1], {}}, {"ruby", "gba", &held[2], {}},
                                 {"stadium", "n64", nullptr, {}}, {"blue", "gb", nullptr, {}}};
    const auto c = cd::by_console(games, {"gb", "gbc", "gba", "n64", "gc"});
    CHECK(c.size() == 4); // no GameCube game owned: no row
    CHECK(c[0].shelf == "gb" && c[0].games == 2 && c[0].got == 3 && c[0].total == 6 && c[0].percent() == 50);
    CHECK(c[1].shelf == "gbc" && c[1].percent() == 16);
    CHECK(c[2].shelf == "gba" && c[2].got == 0 && c[2].total == 10);
    CHECK(c[3].shelf == "n64" && c[3].total == 0 && c[3].percent() == 0);
    // A console not in the order comes after, as met.
    std::vector<cd::Owned> odd{{"x", "nds", nullptr, {}}};
    CHECK(cd::by_console(odd, {"gb"}).size() == 1);
    const cd::Totals t = cd::totals(games);
    CHECK(t.hardcore_points == 5 + 10 + 15 && t.softcore_points == 5 && t.unlocked == 4);
    CHECK(t.beaten == 1 && t.completed == 0 && t.mastered == 0 && t.with_set == 3 && t.started == 2);
}

inline void test_stars() {
    std::vector<cv::GameProgress> held;
    for (int k = 0; k < 6; k++) held.push_back(game("g" + std::to_string(k)));
    auto games = owned(held);
    cd::Stars s = cd::stars_of(games);
    CHECK(s.count == 0 && cd::tier_of(s.count) == cd::Tier::Plain);
    for (int i : {0, 1, 2}) unlock(held[0], i, false);
    s = cd::stars_of(games);
    CHECK(s.count == 1 && s.earned[0] && cd::tier_of(1) == cd::Tier::Bronze);
    for (int i = 0; i < 6; i++) unlock(held[1], i, false); // completed
    s = cd::stars_of(games);
    CHECK(s.count == 2 && s.earned[1] && !s.earned[4]);
    for (int k = 2; k < 5; k++)
        for (int i : {0, 1, 2}) unlock(held[k], i, false); // five beaten
    s = cd::stars_of(games);
    CHECK(s.earned[2] && !s.earned[3]);
    unlock(held[5], 5, false); // every game with a set has an unlock
    s = cd::stars_of(games);
    CHECK(s.earned[3] && s.count == 4 && cd::tier_of(4) == cd::Tier::Gold);
    for (int i = 0; i < 6; i++) unlock(held[1], i, true); // mastered
    s = cd::stars_of(games);
    CHECK(s.count == 5 && s.earned[4] && std::string(cd::tier_name(cd::tier_of(5))) == "black");
    // A mastery kept from before a set update still counts.
    std::vector<cv::GameProgress> one{game("m")};
    one[0].best = Ribbon::Mastered;
    CHECK(cd::stars_of(owned(one)).earned[4]);
    // No games at all: star 4 is not earned for nothing.
    CHECK(cd::stars_of({}).count == 0);
}

inline void test_search() {
    std::vector<cv::GameProgress> held{game("red"), game("blue")};
    held[1].achievements[0].title = "Mew at last";
    const auto games = owned(held);
    auto hits = cd::search(games, "mew");
    // Title matches first (Blue's "Mew at last", both "Catch Mew"), none in descriptions only.
    CHECK(hits.size() == 3);
    CHECK(hits[0].game == 0 && hits[0].ach == 3);
    CHECK(hits[1].game == 1 && hits[1].ach == 0);
    hits = cd::search(games, "POKEMON truck");
    CHECK(hits.size() == 2 && hits[0].ach == 3); // in the description; é matched by e; every word
    CHECK(cd::search(games, "  ").empty() && cd::search(games, "zzz").empty());
    CHECK(cd::search(games, "badge", 1).size() == 1);
    CHECK(cd::fold("Pok\xC3\xA9MON") == "pokemon");
}

inline void test_sections_and_layout() {
    CHECK(cd::step_section(cd::Section::Recent, -1) == cd::Section::Search);
    CHECK(cd::step_section(cd::Section::Search, 1) == cd::Section::Recent);
    CHECK(cd::section_from_id("hall") == cd::Section::Hall && cd::section_from_id("x") == cd::Section::Recent);
    for (int i = 0; i < (int)cd::Section::Count; i++) CHECK(cd::section_from_id(cd::section_id((cd::Section)i)) == (cd::Section)i);
    // 1280x720 (u 0.667, hint band 48): one column, badges at their floor, a list of at least five rows.
    cd::CardLayout l = cd::card_layout(1280, 0, 720 - 48, 1280.0 / 1920);
    CHECK(!l.two_columns && l.badge >= 48 && l.side_w >= 300 && l.side_w <= 400);
    CHECK(l.x + l.w <= 1280 && l.y + l.h <= 720 - 48);
    CHECK((l.h - l.header - l.chips) / l.row >= 5);
    // 1920x1080: two columns of cards.
    l = cd::card_layout(1920, 0, 1080 - 72, 1.0);
    CHECK(l.two_columns && l.side_w <= 520);
}

inline void test_refresh_queue() {
    // The order: never read (or failed) first, then those played since, then the rest, each in shelf order.
    std::vector<cv::GameAsk> asks{{"a", "1"}, {"b", "2"}, {"c", "3"}, {"d", "4"}, {"e", "5"}};
    std::vector<cv::GameProgress> held(4);
    held[0].game = "a", held[0].md5 = "1";
    held[1].game = "b", held[1].md5 = "2", held[1].failed = true;
    held[2].game = "c", held[2].md5 = "old";
    held[3].game = "d", held[3].md5 = "4";
    const auto order = cd::refresh_order(asks, held, {"d"});
    CHECK((order == std::vector<std::string>{"b", "c", "e", "d", "a"}));
    // One at a time, in order; a game that failed moves on.
    cd::RefreshQueue q;
    CHECK(!q.active() && q.current().empty());
    q.start(order, true);
    CHECK(q.active() && q.current() == "b" && q.position() == 1 && q.total() == 5);
    CHECK(q.answered(cv::FetchResult::Ok) == cd::RefreshQueue::Step::Next && q.current() == "c" && q.done() == 1);
    CHECK(q.answered(cv::FetchResult::Server) == cd::RefreshQueue::Step::Next && q.current() == "e");
    // Asked to slow down: the same game again once (the shared pause waits), twice stops.
    CHECK(q.answered(cv::FetchResult::Busy) == cd::RefreshQueue::Step::Again && q.current() == "e");
    CHECK(q.answered(cv::FetchResult::Ok) == cd::RefreshQueue::Step::Next && q.current() == "d");
    CHECK(q.answered(cv::FetchResult::Busy) == cd::RefreshQueue::Step::Again);
    CHECK(q.answered(cv::FetchResult::Busy) == cd::RefreshQueue::Step::Stop && !q.active() && q.stopped_by() == cv::FetchResult::Busy);
    // A look that timed out moves on; two in a row stop it, as offline does; one between answers does not.
    q.start({"a", "b", "c", "d"}, true);
    CHECK(q.answered(cv::FetchResult::TimedOut) == cd::RefreshQueue::Step::Next && q.current() == "b");
    CHECK(q.answered(cv::FetchResult::Ok) == cd::RefreshQueue::Step::Next && q.current() == "c");
    CHECK(q.answered(cv::FetchResult::TimedOut) == cd::RefreshQueue::Step::Next && q.current() == "d");
    CHECK(q.answered(cv::FetchResult::TimedOut) == cd::RefreshQueue::Step::Stop && !q.active() && q.stopped_by() == cv::FetchResult::TimedOut);
    q.start({"a", "b", "c"}, true); // a new start forgets the count
    CHECK(q.answered(cv::FetchResult::TimedOut) == cd::RefreshQueue::Step::Next && q.active());
    // Offline, refused and a failed secure connection stop it.
    for (cv::FetchResult r : {cv::FetchResult::Offline, cv::FetchResult::Refused, cv::FetchResult::Secure}) {
        q.start({"a", "b"}, false);
        CHECK(q.answered(r) == cd::RefreshQueue::Step::Stop && !q.active());
    }
    // Cancel: stops at once, nothing more is asked.
    q.start({"a", "b", "c"}, true);
    q.answered(cv::FetchResult::Ok);
    q.cancel();
    CHECK(!q.active() && q.cancelled() && q.current().empty() && q.done() == 1);
    // The end: the last answer stops it.
    q.start({"a"}, true);
    CHECK(q.answered(cv::FetchResult::Ok) == cd::RefreshQueue::Step::Stop && !q.active() && !q.cancelled());
    // The limit: what the card asks on opening never passes the session's cap.
    std::vector<std::string> changed;
    for (int i = 0; i < 40; i++) changed.push_back("g" + std::to_string(i));
    CHECK(cd::open_asks(changed, 0).size() == (size_t)cd::kOpenAskCap);
    CHECK(cd::open_asks(changed, cd::kOpenAskCap - 3).size() == 3);
    CHECK(cd::open_asks(changed, cd::kOpenAskCap + 5).empty());
    CHECK(cd::open_asks({"a"}, 0).size() == 1);
}

inline void test_asks() {
    // Sets at most once a day: a set read today asks only the unlocks; forced, the set too.
    cv::GameProgress held = game("red");
    held.md5 = "m";
    held.set_fetched = "2026-12-17";
    cv::GameAsk a{"red", "m"};
    CHECK(cd::ask_for(a, &held, "2026-12-17", false) && a.set.size() == 6 && a.ra_id == 100);
    cv::GameAsk b{"red", "m"};
    CHECK(cd::ask_for(b, &held, "2026-12-18", false) && b.set.empty()); // read yesterday: the set again
    cv::GameAsk c{"red", "m"};
    CHECK(cd::ask_for(c, &held, "2026-12-17", true) && c.set.empty());
    cv::GameAsk d{"red", "other"};
    CHECK(cd::ask_for(d, &held, "2026-12-17", false) && d.set.empty()); // another ROM
    // No set for this ROM, known today: nothing asked (unless forced).
    held.ra_id = 0;
    held.achievements.clear();
    cv::GameAsk e{"red", "m"};
    CHECK(!cd::ask_for(e, &held, "2026-12-17", false) && cd::ask_for(e, &held, "2026-12-17", true));
    CHECK(cd::ask_for(e, nullptr, "2026-12-17", false));
    // May have changed: never read, another ROM, failed, ran since, or nothing read yet.
    cv::GameProgress h = game("red");
    h.md5 = "m";
    CHECK(!cd::may_have_changed({"red", "m"}, &h, false, false));
    CHECK(cd::may_have_changed({"red", "m"}, &h, true, false) && cd::may_have_changed({"red", "m"}, nullptr, false, false));
    CHECK(cd::may_have_changed({"red", "x"}, &h, false, false) && cd::may_have_changed({"red", "m"}, &h, false, true));
    h.failed = true;
    CHECK(cd::may_have_changed({"red", "m"}, &h, false, false));
}

// The diary's dates are the PC's own clock (local time, as the app saw or noticed each unlock; the
// service's answers carry no dates), and today is the same clock: days turn at local midnight.
inline void test_days_across_midnight() {
    std::vector<cv::GameProgress> held{game("pokered")};
    unlock(held[0], 0, false, "2026-12-17 23:59");
    unlock(held[0], 1, false, "2026-12-18 00:00");
    unlock(held[0], 4, false, "2026-12-11 23:59"); // seven days before the 18th: out of the week
    unlock(held[0], 5, false, "2026-12-12 00:01"); // six days before: in it
    const auto games = owned(held);
    const cd::Recent r = cd::recent(games, "2026-12-18", false);
    CHECK(r.rows.size() == 8);
    CHECK(r.rows[0].group == "today" && r.rows[1].at == "2026-12-18 00:00");
    CHECK(r.rows[2].group == "yesterday" && r.rows[3].at == "2026-12-17 23:59");
    CHECK(r.rows[4].group == "day:2026-12-12" && r.rows[6].group == "day:2026-12-11");
    CHECK(cd::this_week(games, "2026-12-18") == 3);
    // A minute earlier (still the 17th): the 00:00 unlock is tomorrow's and not counted yet.
    CHECK(cd::this_week(games, "2026-12-17") == 3); // 17th 23:59, 12th, 11th; not the 18th
    CHECK(cd::recent(games, "2026-12-17", false).rows[0].group == "day:2026-12-18");
    // Across a year and a month end.
    CHECK(cd::days_before("2027-01-01", 1) == "2026-12-31" && cd::days_before("2028-03-01", 1) == "2028-02-29");
}

// 150 games of 30 achievements: the card's lists are worked out once per change of the lists, a
// search once per change of the words, and a whole rebuild stays well inside a frame.
inline void test_card_cache_many_games() {
    std::vector<cv::GameProgress> held;
    for (int g = 0; g < 150; g++) {
        held.push_back(game("game" + std::to_string(g), 30));
        held.back().md5 = "m" + std::to_string(g);
        for (int i = 0; i < 30; i += (g % 3) + 1) unlock(held.back(), i, g % 2 == 0, i % 4 ? "2026-12-1" + std::to_string(i % 8) + " 10:00" : "");
    }
    held.push_back(game("other", 6));
    held.back().md5 = "x";
    // The index finds each game's list by id and hash.
    const cd::HeldIndex ix(held);
    CHECK(ix.find("game7", "m7") == &held[7] && !ix.find("game7", "other") && ix.find("other") == &held[150] && !ix.find("nope"));
    std::vector<cd::Owned> games;
    for (int g = 0; g < 150; g++) games.push_back({"game" + std::to_string(g), g % 2 ? "gb" : "gba", ix.find("game" + std::to_string(g), "m" + std::to_string(g)), {}});
    const std::vector<std::string> order{"gb", "gba"};
    cd::CardCache cache;
    const uint64_t s0 = cd::progress_stamp(held);
    CHECK(s0 == cd::progress_stamp(held));
    const auto t0 = std::chrono::steady_clock::now();
    const cd::Derived& d = cache.get(games, s0, "2026-12-17", false, "", order);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    CHECK(ms < 250); // a whole rebuild of 4500 achievements (a frame is 16 ms; this happens only on a change)
    CHECK(cache.builds() == 1 && !d.recent.rows.empty() && !d.almost.empty() && d.consoles.size() == 2 && d.hits.empty());
    for (int i = 0; i < 100; i++) cache.get(games, cd::progress_stamp(held), "2026-12-17", false, "", order);
    CHECK(cache.builds() == 1 && cache.search_builds() == 1);
    // Words: only the search runs again, once per change; the same words again cost nothing.
    const auto t1 = std::chrono::steady_clock::now();
    CHECK(cache.get(games, s0, "2026-12-17", false, "badge", order).hits.size() == 200); // the cap
    const double search_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
    CHECK(search_ms < 50);
    cache.get(games, s0, "2026-12-17", false, "badge", order);
    CHECK(cache.builds() == 1 && cache.search_builds() == 2);
    CHECK(cache.get(games, s0, "2026-12-17", false, "Catch MEW", order).hits.size() == 150);
    // Same results as the plain search.
    CHECK(cache.get(games, s0, "2026-12-17", false, "cascade", order).hits.size() == cd::search(games, "cascade").size());
    // An unlock (or its date) changes the stamp: the lists are worked out again.
    unlock(held[3], 1, true, "2026-12-17 23:00");
    const uint64_t s1 = cd::progress_stamp(held);
    CHECK(s1 != s0);
    cache.get(games, s1, "2026-12-17", false, "cascade", order);
    CHECK(cache.builds() == 2);
    held[3].achievements[1].unlocked_at = "2026-12-17 23:01";
    CHECK(cd::progress_stamp(held) != s1);
    // The day turning or Earlier opening re-sorts Recent only.
    const size_t before = cache.get(games, s1, "2026-12-17", true, "cascade", order).recent.rows.size();
    CHECK(cache.builds() == 2 && before > 0);
}

} // namespace trainer_card_tests
