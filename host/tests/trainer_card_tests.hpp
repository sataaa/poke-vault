// The Trainer Card: Recent (this session's unlocks, then the games by their last play), Almost there's order, the Don't miss selection,
// the Hall of Fame's levels and its "+n new" after a set update, the totals by console, the
// stars, the search, the card's sizes, and the queue that asks about many games one at a time.
#pragma once

#include <chrono>

#include "app/TrainerCard.hpp"

namespace trainer_card_tests {

namespace cv = pv::app::cheevos;
namespace cd = pv::app::card;
namespace dt = pv::app::dates;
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

// `at` goes into `d` (this run's times), never into the list.
inline void unlock(cv::GameProgress& g, int i, bool hard, const std::string& at = {}, dt::GameDates* d = nullptr) {
    cv::Achievement& a = g.achievements[(size_t)i];
    a.unlocked = true;
    a.hardcore = a.hardcore || hard;
    if (d && !at.empty()) {
        d->at[a.id].soft = at;
        if (hard) d->at[a.id].hard = at;
    }
}

inline std::vector<cd::Owned> owned(const std::vector<cv::GameProgress>& held, const std::string& shelf = "gb") {
    std::vector<cd::Owned> o;
    for (const auto& g : held) o.push_back({g.game, shelf, &g, {}});
    return o;
}

inline void test_recent_grouping() {
    std::vector<cv::GameProgress> held{game("pokered"), game("pokeblue"), game("pokeyellow"), game("pokegold")};
    dt::GameDates red, blue;
    red.from_service = blue.from_service = true;
    // This run began at 21:00: the service's older times are not this session's.
    unlock(held[0], 0, false, "2026-12-17 21:04", &red);
    unlock(held[0], 1, false, "2026-12-16 20:00", &red);
    unlock(held[1], 0, true, "2026-12-17 22:10", &blue);
    unlock(held[1], 1, false, "2023-05-10 09:00", &blue);
    unlock(held[1], 4, false); // no time known
    unlock(held[2], 5, false); // Yellow: unlocks, never played here
    auto games = owned(held);
    games[0].dates = &red;
    games[1].dates = &blue;
    games[0].played = "2026-12-17 21:30";
    games[1].played = "2026-12-17 22:40";
    games[3].played = "2026-12-01 08:00"; // Gold: played, no unlock yet
    cd::Recent r = cd::recent(games, "2026-12-17 21:00");
    CHECK(r.session == 2);
    CHECK(r.rows.size() == 8); // session header, 2 unlocks, played header, 4 games
    CHECK(r.rows[0].group == "session" && r.rows[0].ach == -1);
    CHECK(r.rows[1].game == 1 && r.rows[1].ach == 0 && r.rows[1].at == "2026-12-17 22:10"); // 22:10 before 21:04
    CHECK(r.rows[2].game == 0 && r.rows[2].ach == 0);
    CHECK(r.rows[3].group == "played");
    CHECK(r.rows[4].game == 1 && r.rows[4].ach == -1 && r.rows[4].at == "2026-12-17 22:40"); // by last play
    CHECK(r.rows[5].game == 0 && r.rows[6].game == 3 && r.rows[6].at == "2026-12-01 08:00");
    CHECK(r.rows[7].game == 2 && r.rows[7].at.empty()); // not played here: after, in shelf order
    // At most `max` unlocks of this session.
    CHECK(cd::recent(games, "2026-12-17 21:00", 1).session == 1);
    // No times known in this run: no session part, never a made-up date.
    for (auto& g : games) g.dates = nullptr;
    r = cd::recent(games, "2026-12-17 21:00");
    CHECK(r.session == 0 && r.rows[0].group == "played");
    for (const auto& row : r.rows) CHECK(row.ach == -1);
    CHECK(cd::days_before("2026-03-01", 1) == "2026-02-28" && cd::days_before("2026-01-03", 6) == "2025-12-28");
    // A game with no set, or not read, adds nothing.
    cv::GameProgress none = game("pokegreen");
    none.ra_id = 0;
    unlock(none, 0, false);
    std::vector<cd::Owned> with_none = games;
    with_none.push_back({"pokegreen", "gb", &none, "2026-12-17 23:00"});
    with_none.push_back({"pokesilver", "gb", nullptr, "2026-12-17 23:00"});
    CHECK(cd::recent(with_none, "2026-12-17 21:00").rows.size() == r.rows.size());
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
    unlock(held[0], 0, false);
    for (int i : {0, 1, 2}) unlock(held[2], i, false); // beaten: its missable no longer at risk
    dt::GameDates recent;
    unlock(held[3], 4, false, "2026-12-15 10:00", &recent); // a time known in this run
    unlock(held[4], 3, false); // its missable unlocked: nothing to show
    auto games = owned(held);
    games[3].dates = &recent;
    games[0].played = "2026-12-01 10:00";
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
    dt::GameDates mast, reo;
    mast.from_service = reo.from_service = true;
    for (int i : {0, 1, 2}) unlock(held[0], i, false);
    for (int i = 0; i < 6; i++) unlock(held[1], i, i == 0);
    for (int i = 0; i < 6; i++) unlock(held[2], i, true, "2026-12-14 1" + std::to_string(i) + ":00", &mast);
    for (int i = 0; i < 6; i++) unlock(held[3], i, true, "2026-12-05 10:00", &reo);
    // A set update added two achievements to a mastered game.
    held[3].best = Ribbon::Mastered;
    for (int i = 0; i < 2; i++) {
        cv::Achievement x;
        x.id = (uint32_t)(5000 + i);
        x.title = "New";
        held[3].achievements.push_back(x);
    }
    unlock(held[4], 4, false);
    auto games = owned(held);
    games[2].dates = &mast;
    games[3].dates = &reo;
    games[3].played = "2026-12-17 20:00"; // played more recently than the other mastered game
    const auto hall = cd::hall_of_fame(games);
    CHECK(hall.size() == 4);
    // Mastered first (by last play), then completed, then beaten.
    CHECK(hall[0].game == 3 && hall[0].level == Ribbon::Mastered && hall[0].now == Ribbon::Beaten && hall[0].reopened == 2);
    CHECK(hall[0].at.empty()); // re-opened: the day it was mastered is not shown
    CHECK(hall[1].game == 2 && hall[1].level == Ribbon::Mastered && hall[1].at == "2026-12-14"); // this run's times show it
    CHECK(hall[2].game == 1 && hall[2].level == Ribbon::Completed && hall[2].at.empty()); // no times: no day
    CHECK(hall[3].game == 0 && hall[3].level == Ribbon::Beaten && hall[3].reopened == 0);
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
    CHECK(t.subset_total == 0 && t.subset_unlocked == 0 && t.subset_points == 0);
    // A bonus subset beside Gold's set (three unlocked, one in hardcore): its own line only; the games'
    // counts, points, ribbons and consoles stay as they were.
    cv::Subset bonus;
    bonus.set_id = 70;
    bonus.game_id = 9900;
    bonus.title = "Bonus Run";
    bonus.type = "bonus";
    for (int i = 0; i < 4; i++) {
        cv::Achievement a = held[1].achievements[0];
        a.id = 9100 + (uint32_t)i;
        a.points = 10;
        a.unlocked = i < 3;
        a.hardcore = i == 0;
        bonus.achievements.push_back(a);
    }
    held[1].subsets.push_back(bonus);
    held[1].subsets_known = true;
    const cd::Totals ts = cd::totals(games);
    CHECK(ts.hardcore_points == t.hardcore_points && ts.softcore_points == t.softcore_points && ts.unlocked == t.unlocked);
    CHECK(ts.beaten == t.beaten && ts.completed == t.completed && ts.mastered == t.mastered && ts.with_set == t.with_set &&
          ts.started == t.started);
    CHECK(ts.subset_total == 4 && ts.subset_unlocked == 3 && ts.subset_points == 30);
    const auto cs = cd::by_console(games, {"gb", "gbc", "gba", "n64", "gc"});
    CHECK(cs[1].shelf == "gbc" && cs[1].got == c[1].got && cs[1].total == c[1].total);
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
    cv::GameAsk old{"red", "m"};
    CHECK(cd::ask_for(old, &held, "2026-12-17", false) && old.set.empty()); // kept before subsets were read: the set again
    held.subsets_known = true;
    held.subsets.push_back({70, 9001, "Bonus", "bonus", {}});
    cv::GameAsk a{"red", "m"};
    CHECK(cd::ask_for(a, &held, "2026-12-17", false) && a.set.size() == 6 && a.ra_id == 100 && a.subsets.size() == 1);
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

// This session's unlocks are those at or after the run's start (the PC's own clock, as the times are
// shown in local time); the service's older times are not.
inline void test_days_across_midnight() {
    std::vector<cv::GameProgress> held{game("pokered")};
    dt::GameDates d;
    d.from_service = true;
    unlock(held[0], 0, false, "2026-12-17 23:59", &d);
    unlock(held[0], 1, false, "2026-12-18 00:00", &d);
    unlock(held[0], 4, false, "2026-12-17 23:58", &d); // before the run began
    auto games = owned(held);
    games[0].dates = &d;
    const cd::Recent r = cd::recent(games, "2026-12-17 23:59");
    CHECK(r.session == 2 && r.rows[1].at == "2026-12-18 00:00" && r.rows[2].at == "2026-12-17 23:59");
    CHECK(cd::days_before("2027-01-01", 1) == "2026-12-31" && cd::days_before("2028-03-01", 1) == "2028-02-29");
}

// 150 games of 30 achievements: the card's lists are worked out once per change of the lists, a
// search once per change of the words, and a whole rebuild stays well inside a frame.
inline void test_card_cache_many_games() {
    std::vector<cv::GameProgress> held;
    for (int g = 0; g < 150; g++) {
        held.push_back(game("game" + std::to_string(g), 30));
        held.back().md5 = "m" + std::to_string(g);
        for (int i = 0; i < 30; i += (g % 3) + 1) unlock(held.back(), i, g % 2 == 0);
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
    const cd::Derived& d = cache.get(games, s0, "2026-12-17 21:00", "", order);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    CHECK(ms < 250); // a whole rebuild of 4500 achievements (a frame is 16 ms; this happens only on a change)
    CHECK(cache.builds() == 1 && !d.recent.rows.empty() && !d.almost.empty() && d.consoles.size() == 2 && d.hits.empty());
    for (int i = 0; i < 100; i++) cache.get(games, cd::progress_stamp(held), "2026-12-17 21:00", "", order);
    CHECK(cache.builds() == 1 && cache.search_builds() == 1);
    // Words: only the search runs again, once per change; the same words again cost nothing.
    const auto t1 = std::chrono::steady_clock::now();
    CHECK(cache.get(games, s0, "2026-12-17 21:00", "badge", order).hits.size() == 200); // the cap
    const double search_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
    CHECK(search_ms < 50);
    cache.get(games, s0, "2026-12-17 21:00", "badge", order);
    CHECK(cache.builds() == 1 && cache.search_builds() == 2);
    CHECK(cache.get(games, s0, "2026-12-17 21:00", "Catch MEW", order).hits.size() == 150);
    // Same results as the plain search.
    CHECK(cache.get(games, s0, "2026-12-17 21:00", "cascade", order).hits.size() == cd::search(games, "cascade").size());
    // An unlock changes the stamp: the lists are worked out again.
    unlock(held[3], 1, true);
    const uint64_t s1 = cd::progress_stamp(held);
    CHECK(s1 != s0);
    cache.get(games, s1, "2026-12-17 21:00", "cascade", order);
    CHECK(cache.builds() == 2);
    // A run's times are not in the lists (the caller mixes RunDates::version into the stamp).
    dt::RunDates run;
    const uint64_t v0 = run.version();
    run.seen("game3", 1001, true, false, false, "2026-12-17 23:01");
    CHECK(run.version() != v0 && cd::progress_stamp(held) == s1);
    // Another start of the run re-sorts Recent only.
    const size_t before = cache.get(games, s1, "2026-12-17 22:00", "cascade", order).recent.rows.size();
    CHECK(cache.builds() == 2 && before > 0);
}

} // namespace trainer_card_tests
