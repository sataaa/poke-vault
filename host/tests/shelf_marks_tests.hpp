// The shelf's achievement marks: the strip's shares (hardcore, softcore, none), the mark each game
// gets (pin, plaque, their metal), the gap notch once a set update re-opens a game (kept in the
// file), the line on the selected game's card, the Settings switch, the card's stops, and the
// landing and light over time.
#pragma once

#include "app/Config.hpp"
#include "app/HostNav.hpp"
#include "app/ShelfMarks.hpp"

namespace shelf_marks_tests {

namespace cv = pv::app::cheevos;
namespace mk = pv::app::marks;
using cv::Ribbon;

// Four achievements: two progression, a win condition, one other.
inline cv::GameProgress game() {
    cv::GameProgress g;
    g.game = "pokered";
    g.md5 = "3d45c1ee9abd5738df46d2bdda8b57dc";
    g.ra_id = 515;
    g.unlocks_known = true;
    const cv::AchType types[4] = {cv::AchType::Progression, cv::AchType::Progression, cv::AchType::Win, cv::AchType::Standard};
    for (uint32_t i = 0; i < 4; i++) {
        cv::Achievement a;
        a.id = 100 + i;
        a.title = "Badge " + std::to_string(i);
        a.points = 10 * (i + 1);
        a.type = types[i];
        g.achievements.push_back(a);
    }
    return g;
}

inline void unlock(cv::GameProgress& g, uint32_t id, bool hard) {
    for (cv::Achievement& a : g.achievements)
        if (a.id == id) {
            a.unlocked = true;
            a.hardcore = a.hardcore || hard;
        }
}

inline bool near(double a, double b) { return a > b - 1e-9 && a < b + 1e-9; }

inline void test_strip_shares() {
    cv::GameProgress g = game();
    mk::Mark m = mk::mark_of(&g, true, true);
    CHECK(m.strip && near(m.hard, 0) && near(m.soft, 0) && m.level == Ribbon::None);
    unlock(g, 103, false);
    unlock(g, 100, true);
    m = mk::mark_of(&g, true, true);
    CHECK(m.strip && near(m.hard, 0.25) && near(m.soft, 0.25)); // gold quarter, silver quarter
    // A softcore unlock earned again in hardcore moves from the silver part to the gold.
    unlock(g, 103, true);
    m = mk::mark_of(&g, true, true);
    CHECK(near(m.hard, 0.5) && near(m.soft, 0));
    // No set for this ROM, or no list kept yet: nothing.
    cv::GameProgress none = game();
    none.ra_id = 0;
    none.achievements.clear();
    CHECK(!mk::mark_of(&none, true, true).strip);
    CHECK(!mk::mark_of(nullptr, true, true).strip);
    // Signed out (or never signed in): nothing, a list left over neither.
    m = mk::mark_of(&g, true, false);
    CHECK(!m.strip && m.level == Ribbon::None);
    CHECK(!mk::mark_of(nullptr, true, false).strip);
    // The switch off: nothing at all.
    m = mk::mark_of(&g, false, true);
    CHECK(!m.strip && m.level == Ribbon::None);
}

inline void test_levels() {
    cv::GameProgress g = game();
    unlock(g, 100, false);
    unlock(g, 101, true);
    CHECK(mk::mark_of(&g, true, true).level == Ribbon::None);
    unlock(g, 102, false); // every progression and the win: beaten, a silver pin (one in softcore)
    mk::Mark m = mk::mark_of(&g, true, true);
    CHECK(m.pin() && !m.plaque() && !m.gold && m.strip);
    CHECK(!mk::beaten_in_hardcore(g));
    unlock(g, 100, true);
    unlock(g, 102, true); // all of them in hardcore: a gold pin
    m = mk::mark_of(&g, true, true);
    CHECK(m.pin() && m.gold);
    unlock(g, 103, false); // everything, one in softcore: completed, a silver plaque in the strip's place
    m = mk::mark_of(&g, true, true);
    CHECK(m.level == Ribbon::Completed && m.plaque() && !m.gold && !m.strip && !m.gap);
    unlock(g, 103, true); // everything in hardcore: mastered, gold
    m = mk::mark_of(&g, true, true);
    CHECK(m.level == Ribbon::Mastered && m.plaque() && m.gold && !m.strip);
    // A set with neither progression nor win is never beaten: no pin until it is complete.
    cv::GameProgress plain = game();
    for (cv::Achievement& a : plain.achievements) a.type = cv::AchType::Standard;
    unlock(plain, 100, true);
    CHECK(mk::mark_of(&plain, true, true).level == Ribbon::None);
}

inline void test_set_update_notch() {
    // Mastered, then the service's set gains an achievement: the game is open again, its plaque
    // keeps its metal with a gap notch, and the furthest it came is kept in the file.
    cv::GameProgress g = game();
    for (uint32_t id = 100; id < 104; id++) unlock(g, id, true);
    std::vector<cv::GameProgress> held;
    CHECK(!cv::merge_progress(held, {g}, {}, "2026-12-14 20:00"));
    CHECK(held.size() == 1 && held[0].best == Ribbon::Mastered);
    cv::GameProgress fresh = g;
    cv::Achievement extra;
    extra.id = 104;
    extra.title = "New one";
    extra.points = 5;
    fresh.achievements.push_back(extra);
    cv::merge_progress(held, {fresh}, {}, "2026-12-17 21:00");
    CHECK(held[0].set_added == 1 && cv::ribbon_of(held[0]) == Ribbon::Beaten && held[0].best == Ribbon::Mastered);
    mk::Mark m = mk::mark_of(&held[0], true, true);
    CHECK(m.level == Ribbon::Mastered && m.gap && m.gold && !m.strip);
    // The panel showing the new one (the NEW marks cleared) does not take the notch away.
    held[0].set_added = 0;
    for (cv::Achievement& a : held[0].achievements) a.is_new = false;
    CHECK(mk::mark_of(&held[0], true, true).gap);
    // Kept in achievements.json, read back with it; a file from before the field: as it is now.
    const fs::path root = fresh_dir("shelf-marks");
    const fs::path file = cv::progress_file(root);
    std::string err;
    CHECK(cv::save_progress(file, held, "2026-12-17 21:00", "Red_01", &err));
    const auto back = cv::load_progress(file, "Red_01", nullptr);
    CHECK(back.size() == 1 && back[0].best == Ribbon::Mastered && mk::mark_of(&back[0], true, true).gap);
    // The new one unlocked in hardcore: mastered again, no notch.
    unlock(held[0], 104, true);
    m = mk::mark_of(&held[0], true, true);
    CHECK(m.level == Ribbon::Mastered && !m.gap);
    // Another ROM of the game starts from nothing.
    cv::GameProgress other = game();
    other.md5 = "ffffffffffffffffffffffffffffffff";
    cv::merge_progress(held, {other}, {}, "2026-12-17 21:00");
    CHECK(held[0].best == Ribbon::None);
    // A game only beaten before the update keeps no mark of it (only plaques keep a notch).
    cv::GameProgress b = game();
    unlock(b, 100, true);
    unlock(b, 101, true);
    unlock(b, 102, true);
    std::vector<cv::GameProgress> hb;
    cv::merge_progress(hb, {b}, {}, "2026-12-14 20:00");
    cv::GameProgress more = b;
    cv::Achievement step;
    step.id = 105;
    step.type = cv::AchType::Progression;
    more.achievements.push_back(step);
    cv::merge_progress(hb, {more}, {}, "2026-12-17 21:00");
    m = mk::mark_of(&hb[0], true, true);
    CHECK(hb[0].best == Ribbon::Beaten && m.level == Ribbon::None && !m.gap && m.strip);
}

inline void test_card_line() {
    namespace dt = pv::app::dates;
    cv::GameProgress g = game();
    unlock(g, 100, true);
    unlock(g, 103, false);
    mk::Line l = mk::line_of(&g, true, true);
    CHECK(l.kind == mk::Line::Kind::Progress && l.got == 2 && l.total == 4 && l.hard == 1 && l.points == 50);
    CHECK(l.next == "Badge 1" && !l.beaten && !l.reopened);
    unlock(g, 101, false);
    unlock(g, 102, false);
    // No times known in this run: "Completed" with no day (nothing is kept, nothing made up).
    l = mk::line_of(&g, true, true);
    CHECK(l.kind == mk::Line::Kind::Done && l.level == Ribbon::Completed && !l.gold && l.day.empty());
    // The service's times for this run: the day of the last unlock.
    dt::GameDates d;
    d.from_service = true;
    d.at[100] = {"2026-12-15 10:00", "2026-12-15 10:00"};
    d.at[101] = {"2026-12-14 10:00", ""};
    d.at[102] = {"2026-12-14 11:00", ""};
    d.at[103] = {"2026-12-16 11:00", ""};
    l = mk::line_of(&g, true, true, &d);
    CHECK(l.kind == mk::Line::Kind::Done && l.level == Ribbon::Completed && l.day == "2026-12-16");
    // One unlock without a time: the day is not known.
    d.at.erase(101);
    CHECK(mk::line_of(&g, true, true, &d).day.empty());
    d.at[101] = {"2026-12-14 10:00", ""};
    // Mastered: the day of the last hardcore unlock, only when every one has its hardcore time.
    for (uint32_t id = 100; id < 104; id++) unlock(g, id, true);
    l = mk::line_of(&g, true, true, &d);
    CHECK(l.kind == mk::Line::Kind::Done && l.level == Ribbon::Mastered && l.gold && l.day.empty());
    for (uint32_t id = 100; id < 104; id++) d.at[id].hard = "2026-12-17 0" + std::to_string(id - 100) + ":00";
    d.at[102].hard = "2026-12-17 21:04";
    l = mk::line_of(&g, true, true, &d);
    CHECK(l.kind == mk::Line::Kind::Done && l.level == Ribbon::Mastered && l.gold && l.day == "2026-12-17");
    // Unlocked before (no times this run): no day made up.
    cv::GameProgress u = game();
    for (uint32_t id = 100; id < 104; id++) unlock(u, id, true);
    l = mk::line_of(&u, true, true);
    CHECK(l.kind == mk::Line::Kind::Done && l.day.empty());
    // Beaten: no next step; the pin's word instead.
    cv::GameProgress b = game();
    unlock(b, 100, false);
    unlock(b, 101, false);
    unlock(b, 102, false);
    l = mk::line_of(&b, true, true);
    CHECK(l.kind == mk::Line::Kind::Progress && l.beaten && l.next.empty());
    // A mastered game re-opened by a set update: progress again, marked re-opened.
    b.best = Ribbon::Mastered;
    CHECK(mk::line_of(&b, true, true).reopened);
    // None: the switch off, signed out, no set.
    CHECK(mk::line_of(&g, false, true).kind == mk::Line::Kind::None);
    CHECK(mk::line_of(&g, true, false).kind == mk::Line::Kind::None);
    CHECK(mk::line_of(nullptr, true, true).kind == mk::Line::Kind::None);
}

inline void test_switch_in_config() {
    const fs::path d = fresh_dir("shelf-marks-config");
    std::string err;
    pv::app::Config c;
    c.profile_name = "Ash";
    CHECK(c.achievements_on_shelf); // on by default
    c.achievements_on_shelf = false;
    CHECK(c.achievement_charms);
    c.achievement_charms = false;
    CHECK(pv::app::save_config(d / "config.json", c, &err));
    pv::app::Config back;
    CHECK(pv::app::load_config(d / "config.json", &back, &err) && !back.achievements_on_shelf && !back.achievement_charms);
    {
        std::ofstream(d / "old.json") << R"({"profileName":"Ash"})";
    }
    CHECK(pv::app::load_config(d / "old.json", &back, &err) && back.achievements_on_shelf && back.achievement_charms);
}

inline void test_card_stops() {
    namespace nav = pv::app::nav;
    constexpr int L = nav::kDetailLine;
    // Line, Manage save, Play from left to right.
    CHECK(nav::detail_focus_step(1, true, false, false, true, true) == 0);
    CHECK(nav::detail_focus_step(0, true, false, false, true, true) == L);
    CHECK(nav::detail_focus_step(L, true, false, false, true, true) == L);
    CHECK(nav::detail_focus_step(L, false, true, false, true, true) == 0);
    CHECK(nav::detail_focus_step(0, false, true, false, true, true) == 1);
    CHECK(nav::detail_focus_step(1, false, true, false, true, true) == 1);
    // No Manage save (not a Game Boy cart): the line beside Play.
    CHECK(nav::detail_focus_step(1, true, false, false, false, true) == L);
    CHECK(nav::detail_focus_step(L, false, true, false, false, true) == 1);
    CHECK(nav::detail_focus_step(0, false, false, false, false, true) == 1);
    // No line (no set, signed out, the switch off): as before.
    CHECK(nav::detail_focus_step(0, true, false, false, true, false) == 0);
    CHECK(nav::detail_focus_step(L, false, false, false, true, false) == 1);
    CHECK(nav::detail_focus_step(1, true, false, false, false, false) == 1);
    // The card has no line: no input from any stop ever lands on it (one rule, `has_line`, for both).
    for (int f = -1; f <= 2; f++)
        for (int k = 0; k < 16; k++)
            for (int manage = 0; manage < 2; manage++)
                CHECK(nav::detail_focus_step(f < 0 ? 1 : f, k & 1, k & 2, k & 4, manage, false) != L);
    CHECK(!mk::has_line(mk::line_of(nullptr, true, true)) && !mk::has_line(mk::Line{}));
    // Up: back to the carts.
    CHECK(nav::detail_focus_step(L, false, false, true, true, true) == -1);
    // The hint: Enter opens the achievements there.
    nav::HintPage p;
    p.shelf = true;
    CHECK(nav::hint_items(p)[0].label == nav::HintLabel::Play);
    p.detail_line = true;
    CHECK(nav::hint_items(p)[0].label == nav::HintLabel::Achievements);
}

inline void test_motion() {
    CHECK(near(mk::land_drop(0, true), 1) && near(mk::land_drop(mk::kLandTime, true), 0));
    CHECK(mk::land_drop(0.1, true) > mk::land_drop(0.2, true) && mk::land_drop(0.2, true) > 0);
    CHECK(near(mk::land_drop(0, false), 0)); // Animations off: on the board at once
    CHECK(near(mk::sweep_at(0, true), 0) && near(mk::sweep_at(mk::kSweepTime, true), 1));
    CHECK(mk::sweep_at(0.12, true) > 0.3 && mk::sweep_at(0.12, true) < 0.7);
    CHECK(mk::sweep_at(-0.01, true) < 0 && mk::sweep_at(0.25, true) < 0);
    CHECK(mk::sweep_at(0.1, false) < 0); // none with Animations off
    // The moments wait for the Library: the highest per game.
    std::map<std::string, Ribbon> waiting;
    mk::note_reached(waiting, "pokered", Ribbon::Beaten);
    mk::note_reached(waiting, "pokered", Ribbon::Mastered);
    mk::note_reached(waiting, "pokered", Ribbon::Completed);
    mk::note_reached(waiting, "pokeblue", Ribbon::None);
    CHECK(waiting.size() == 1 && waiting["pokered"] == Ribbon::Mastered);
}

// A live unlock masters the game (best raised at once), then a set update re-opens it: the plaque
// keeps a notch, `best` kept.
inline void test_live_mastery_then_update() {
    cv::GameProgress g = game();
    for (uint32_t id = 100; id < 103; id++) unlock(g, id, true);
    std::vector<cv::GameProgress> held;
    cv::merge_progress(held, {g}, {}, "2026-12-14 20:00");
    CHECK(held[0].best == Ribbon::Beaten);
    cv::Unlock u;
    u.id = 103;
    u.hardcore = true;
    CHECK(cv::apply_unlock(held, "pokered", u));
    CHECK(held[0].best == Ribbon::Mastered);
    // The service's next answer has a new achievement and has not seen the unlock yet: still kept.
    cv::GameProgress fresh = g;
    cv::Achievement extra;
    extra.id = 104;
    fresh.achievements.push_back(extra);
    cv::merge_progress(held, {fresh}, {}, "2026-12-17 21:10");
    CHECK(held[0].best == Ribbon::Mastered);
    mk::Mark m = mk::mark_of(&held[0], true, true);
    CHECK(m.level == Ribbon::Mastered && m.gap && m.gold);
}

// A look that first finds a higher level (from another device) lands it once; a first look none.
inline void test_refresh_lands_once() {
    std::map<std::string, Ribbon> waiting;
    cv::GameProgress g = game();
    std::vector<cv::GameProgress> held;
    cv::GameProgress done = g;
    for (uint32_t id = 100; id < 104; id++) unlock(done, id, true);
    // First look already mastered: nothing lands.
    std::vector<cv::GameProgress> before = held;
    cv::merge_progress(held, {done}, {}, "2026-12-14 20:00");
    mk::note_raised(waiting, before, held);
    CHECK(waiting.empty());
    // Another game known untouched, then found beaten elsewhere: lands; the same answer again: no more.
    cv::GameProgress other = game();
    other.game = "pokeblue";
    other.md5 = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    cv::merge_progress(held, {other}, {}, "2026-12-14 20:00");
    cv::GameProgress beaten = other;
    for (uint32_t id = 100; id < 103; id++) unlock(beaten, id, false);
    before = held;
    cv::merge_progress(held, {beaten}, {}, "2026-12-17 21:00");
    mk::note_raised(waiting, before, held);
    CHECK(waiting.size() == 1 && waiting["pokeblue"] == Ribbon::Beaten);
    waiting.clear();
    before = held;
    cv::merge_progress(held, {beaten}, {}, "2026-12-17 22:00");
    mk::note_raised(waiting, before, held);
    CHECK(waiting.empty());
}

} // namespace shelf_marks_tests
