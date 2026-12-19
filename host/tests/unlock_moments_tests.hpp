// Unlock moments: the moment each unlock gets (plain, hardcore, upgraded, beaten, completed,
// mastered), its toast's length, its picture over time, its sounds (and none with sounds off),
// Animations off, the toasts held while one game fills the screen and summed up back on the
// stage, celebrations never folded, and where the panel may open beside a game.
#pragma once

#include "app/HostNav.hpp"
#include "app/InputMap.hpp"
#include "app/PanelKeys.hpp"
#include "app/ToastQueue.hpp"
#include "app/UnlockMoments.hpp"

namespace unlock_moments_tests {

namespace cv = pv::app::cheevos;
namespace bc = pv::app::badges;
namespace mo = pv::app::moments;
using mo::Moment;

// Five achievements: two progression, a win condition, two others.
inline cv::GameProgress game() {
    cv::GameProgress g;
    g.game = "pokered";
    g.ra_id = 515;
    g.unlocks_known = true;
    const cv::AchType types[5] = {cv::AchType::Progression, cv::AchType::Progression, cv::AchType::Win, cv::AchType::Standard,
                                  cv::AchType::Missable};
    for (uint32_t i = 0; i < 5; i++) {
        cv::Achievement a;
        a.id = 100 + i;
        a.title = "A" + std::to_string(i);
        a.points = 10;
        a.type = types[i];
        g.achievements.push_back(a);
    }
    return g;
}

// The moment of unlocking `id` in `hard` on `g` (the list updated as the app does).
inline Moment unlock(cv::GameProgress& g, uint32_t id, bool hard) {
    const mo::Before b = mo::before_unlock(&g, id);
    std::vector<cv::GameProgress> list{g};
    cv::Unlock u;
    u.id = id;
    u.hardcore = hard;
    cv::apply_unlock(list, g.game, u);
    g = list[0];
    return mo::moment_of(b, hard, bc::ribbon_of(g));
}

inline void test_moment_of() {
    cv::GameProgress g = game();
    CHECK(unlock(g, 103, false) == Moment::Plain);
    cv::GameProgress h = game();
    CHECK(unlock(h, 104, true) == Moment::Hardcore);
    CHECK(unlock(g, 103, true) == Moment::Upgrade);   // softcore before, now hardcore
    CHECK(unlock(g, 103, true) == Moment::Hardcore);  // the same again: no upgrade
    CHECK(unlock(g, 103, false) == Moment::Plain);    // softcore again on a hardcore one: plain
    CHECK(unlock(g, 100, false) == Moment::Plain);
    CHECK(unlock(g, 101, false) == Moment::Plain);    // every step, the win not yet
    CHECK(unlock(g, 102, false) == Moment::Beaten);   // the win: beaten (it beats the softcore mode)
    // The last one in softcore: completed.
    cv::GameProgress c = game();
    for (uint32_t id : {100u, 101u, 102u, 103u}) unlock(c, id, true);
    CHECK(unlock(c, 104, false) == Moment::Completed);
    // Its upgrade to hardcore makes every one hardcore: mastered (over the upgrade).
    CHECK(unlock(c, 104, true) == Moment::Mastered);
    // All in hardcore with the last one: mastered, never beaten nor completed.
    cv::GameProgress m = game();
    for (uint32_t id : {100u, 101u, 103u, 104u}) unlock(m, id, true);
    CHECK(unlock(m, 102, true) == Moment::Mastered);
    // A game whose list is not held, or an id it does not list: the mode alone.
    CHECK(mo::moment_of(mo::before_unlock(nullptr, 1), true, bc::Ribbon::Mastered) == Moment::Hardcore);
    CHECK(mo::moment_of(mo::before_unlock(&g, 999), false, bc::Ribbon::Beaten) == Moment::Plain);
    CHECK(!mo::before_unlock(&g, 999).listed && mo::before_unlock(&g, 100).listed);
    // Beaten already: another win is no new moment.
    mo::Before b;
    b.listed = true;
    b.ribbon = bc::Ribbon::Beaten;
    CHECK(mo::moment_of(b, false, bc::Ribbon::Beaten) == Moment::Plain);
    CHECK(mo::celebrates(Moment::Beaten) && mo::celebrates(Moment::Mastered) && !mo::celebrates(Moment::Upgrade));
    CHECK(std::string(mo::moment_name(Moment::Mastered)) == "mastered");
}

// A subset's unlock: found in the list (its upgrade is one), and never a moment of the game: its ribbon
// does not move by it.
inline void test_subset_moments() {
    cv::GameProgress g = game();
    cv::Subset sub;
    sub.set_id = 70;
    sub.title = "Professor Oak Challenge";
    sub.type = "bonus";
    for (uint32_t i = 0; i < 2; i++) {
        cv::Achievement a;
        a.id = 900 + i;
        a.points = 5;
        sub.achievements.push_back(a);
    }
    g.subsets.push_back(sub);
    CHECK(mo::before_unlock(&g, 900).listed);
    CHECK(unlock(g, 900, false) == Moment::Plain);
    CHECK(unlock(g, 900, true) == Moment::Upgrade);
    CHECK(unlock(g, 901, true) == Moment::Hardcore); // the whole subset done: no celebration
    CHECK(bc::ribbon_of(g) == bc::Ribbon::None && g.unlocked() == 0);
    // The game mastered already: a subset's unlock is plain, the ribbon as it was.
    cv::GameProgress m = game();
    for (uint32_t id : {100u, 101u, 102u, 103u, 104u}) unlock(m, id, true);
    m.subsets.push_back(sub);
    CHECK(unlock(m, 901, true) == Moment::Hardcore && bc::ribbon_of(m) == bc::Ribbon::Mastered);
}

inline void test_lengths() {
    CHECK(mo::toast_length(Moment::Plain, 0) == 4.0 && mo::toast_length(Moment::Hardcore, 1) == 4.0);
    CHECK(mo::toast_length(Moment::Plain, 2) == 3.0); // two or more waiting: 3 s each
    CHECK(mo::toast_length(Moment::Upgrade, 0) == 3.0 && mo::toast_length(Moment::Beaten, 0) == 5.0);
    CHECK(mo::toast_length(Moment::Mastered, 3) == 6.0 && mo::toast_length(Moment::Completed, 0) == 6.0);
}

inline bool near(double a, double b) { return std::abs(a - b) < 1e-6; }

inline void test_look_over_time() {
    // The unlock: grey with its padlock for 120 ms, then it turns over (240 ms) into colour as its frame draws on.
    mo::Look l = mo::look_at(Moment::Plain, false, 0, true);
    CHECK(l.colour == 0 && l.frame == 0 && l.flip == 1 && l.gold == 0 && l.sweep < 0 && l.bar < 1e-6);
    CHECK(mo::phase_name(Moment::Plain, false, 0, true) == "grey");
    l = mo::look_at(Moment::Plain, false, 0.12, true);
    CHECK(l.colour == 0 && near(l.flip, 1) && l.frame == 0);
    CHECK(mo::phase_name(Moment::Plain, false, 0.12, true) == "turning");
    l = mo::look_at(Moment::Plain, false, 0.24, true); // half way: edge on, the colour side coming round
    CHECK(l.flip < 0.01 && l.colour == 1);
    l = mo::look_at(Moment::Plain, false, 0.30, true);
    CHECK(l.flip > 0.3 && l.flip < 1 && l.frame > 0 && l.frame < 1);
    l = mo::look_at(Moment::Plain, false, 0.36, true);
    CHECK(l.colour == 1 && l.frame == 1 && l.flip == 1 && l.sweep < 0);
    CHECK(mo::look_at(Moment::Plain, false, 0.3, true).bar > 0 && mo::look_at(Moment::Plain, false, 0.6, true).bar == 1);
    CHECK(mo::phase_name(Moment::Plain, false, 1.0, true) == "still");
    // Hardcore: gold, and a light once across the frame after the turn.
    l = mo::look_at(Moment::Hardcore, true, 0.46, true);
    CHECK(l.gold == 1 && l.sweep > 0.4 && l.sweep < 0.6);
    CHECK(mo::look_at(Moment::Hardcore, true, 0.57, true).sweep < 0);
    CHECK(mo::phase_name(Moment::Hardcore, true, 0.4, true) == "sweep");
    // Upgraded: in colour all along, the silver frame turns gold.
    l = mo::look_at(Moment::Upgrade, true, 0, true);
    CHECK(l.colour == 1 && l.frame == 1 && l.gold == 0);
    l = mo::look_at(Moment::Upgrade, true, 0.24, true);
    CHECK(near(l.gold, 0.5) && l.flip == 1);
    CHECK(mo::look_at(Moment::Upgrade, true, 0.4, true).gold == 1);
    // Beaten: after the turn the second line changes and the pin drops in.
    l = mo::look_at(Moment::Beaten, false, 0.3, true);
    CHECK(l.line == 0 && l.pin < 0);
    l = mo::look_at(Moment::Beaten, false, 0.48, true);
    CHECK(l.line == 1 && l.pin > 0 && l.pin < 1);
    CHECK(mo::look_at(Moment::Beaten, false, 0.7, true).pin == 1);
    // Mastered at 0, 480 and 1400 ms: grey; the ball in the badge's place starting to wobble; shut, the stars spent.
    l = mo::look_at(Moment::Mastered, true, 0, true);
    CHECK(l.ball == 0 && l.colour == 0);
    l = mo::look_at(Moment::Mastered, true, 0.40, true); // the badge turns once more
    CHECK(l.ball == 0 && l.flip < 1);
    l = mo::look_at(Moment::Mastered, true, 0.48, true);
    CHECK(l.ball == 1 && l.ball_turn == 1 && !l.shut && near(l.tilt, 0) && l.line == 1);
    CHECK(mo::phase_name(Moment::Mastered, true, 0.48, true) == "wobble");
    double most = 0;
    int sides = 0;
    for (double t = 0.48; t < 0.96; t += 0.01) {
        const double tilt = mo::look_at(Moment::Mastered, true, t, true).tilt;
        if (std::abs(tilt) > most) most = std::abs(tilt);
        sides |= tilt > 0.05 ? 1 : tilt < -0.05 ? 2 : 0;
    }
    CHECK(most > 0.2 && most < 0.4 && sides == 3); // three wobbles, both ways, never far
    l = mo::look_at(Moment::Mastered, true, 1.0, true);
    CHECK(l.shut && l.stars > 0 && l.stars < 0.2 && near(l.tilt, 0));
    l = mo::look_at(Moment::Mastered, true, 1.4, true);
    CHECK(l.shut && l.stars < 0);
    CHECK(mo::motion_end(Moment::Mastered, true, true) <= 1.4 + 1e-9 && mo::motion_end(Moment::Mastered, true, true) > 1.3);
    CHECK(mo::phase_name(Moment::Mastered, true, 1.2, true) == "stars");
    CHECK(mo::phase_name(Moment::Completed, false, 1.5, true) == "still");
    CHECK(mo::look_at(Moment::Completed, false, 0.7, true).ball == 1); // completed: the same catch
}

inline void test_animations_off() {
    // No turn, light, wobble or burst: one 80 ms fade to the end.
    for (Moment m : {Moment::Plain, Moment::Hardcore, Moment::Upgrade, Moment::Beaten, Moment::Completed, Moment::Mastered}) {
        for (double t : {0.0, 0.04, 0.08, 0.5, 1.0}) {
            const mo::Look l = mo::look_at(m, m != Moment::Plain, t, false);
            CHECK(l.flip == 1 && l.sweep < 0 && l.tilt == 0 && l.stars < 0 && l.ball_turn == 1 && l.bar == 1);
        }
        CHECK(mo::motion_end(m, true, false) == mo::kOffFade);
    }
    CHECK(near(mo::look_at(Moment::Plain, false, 0.04, false).colour, 0.5));
    CHECK(mo::look_at(Moment::Plain, false, 0.08, false).colour == 1);
    CHECK(near(mo::look_at(Moment::Upgrade, true, 0.04, false).gold, 0.5));
    CHECK(mo::look_at(Moment::Mastered, true, 0, false).ball == 1 && mo::look_at(Moment::Mastered, true, 0, false).shut);
    CHECK(mo::look_at(Moment::Beaten, false, 0, false).pin == 1);
    CHECK(mo::phase_name(Moment::Plain, false, 0.02, false) == "fade" && mo::phase_name(Moment::Plain, false, 0.1, false) == "still");
}

inline void test_cues() {
    using mo::Cue;
    // An unlock: one chime as it shows.
    auto all = [](Moment m, bool anim, bool sounds) { return mo::cues_between(m, false, anim, sounds, -1, 10); };
    CHECK((all(Moment::Plain, true, true) == std::vector<Cue>{Cue::Chime}));
    CHECK((all(Moment::Upgrade, true, true) == std::vector<Cue>{Cue::Tick, Cue::Chime}));
    CHECK((all(Moment::Beaten, true, true) == std::vector<Cue>{Cue::Chime, Cue::Seat}));
    CHECK((all(Moment::Mastered, true, true) == std::vector<Cue>{Cue::Chime, Cue::Seat}));
    // The seat click when the ball shuts, not before.
    CHECK((mo::cues_between(Moment::Mastered, true, true, true, -1, 0.5) == std::vector<Cue>{Cue::Chime}));
    CHECK(mo::cues_between(Moment::Mastered, true, true, true, 0.5, 0.9).empty());
    CHECK((mo::cues_between(Moment::Mastered, true, true, true, 0.9, 1.0) == std::vector<Cue>{Cue::Seat}));
    CHECK(mo::cues_between(Moment::Mastered, true, true, true, 1.0, 2.0).empty()); // each once
    CHECK((mo::cues_between(Moment::Beaten, false, true, true, 0.5, 0.61) == std::vector<Cue>{Cue::Seat}));
    // Animations off: the same sounds, the second one as the fade ends.
    CHECK((mo::cues_between(Moment::Mastered, true, false, true, 0, 0.08) == std::vector<Cue>{Cue::Seat}));
    // UI sounds off or a muted run: silent.
    for (Moment m : {Moment::Plain, Moment::Upgrade, Moment::Beaten, Moment::Mastered}) {
        CHECK(all(m, true, false).empty());
        CHECK(all(m, false, false).empty());
    }
}

inline void test_beside() {
    using pv::app::StageRect;
    const StageRect panel{0, 124, 600, 900};
    // One Game Boy at 1920: the panel stays clear of it, beside.
    CHECK(mo::beside_fits(panel, {StageRect{644, 150, 698, 900}}, 16));
    // A wide Super Game Boy, or a second handheld on the left: it would touch, so it opens over the stage.
    CHECK(!mo::beside_fits(panel, {StageRect{575, 150, 836, 900}}, 16));
    CHECK(!mo::beside_fits(panel, {StageRect{297, 150, 1392, 900}}, 16));
    CHECK(!mo::beside_fits(panel, {StageRect{1000, 150, 400, 400}, StageRect{100, 150, 400, 400}}, 16));
    // Within the gap counts as touching.
    CHECK(!mo::beside_fits(panel, {StageRect{610, 150, 400, 400}}, 16));
    CHECK(mo::beside_fits(panel, {StageRect{616, 150, 400, 400}}, 16));
    // No handhelds known (a TV and console): never beside.
    CHECK(!mo::beside_fits(panel, {}, 16));
    // Narrowed to fit: a Game Boy at x 611 on a maximised page leaves 595 px of the 600.
    CHECK(mo::beside_width(panel, {StageRect{611, 205, 698, 757}}, 16, 440) == 595);
    CHECK(mo::beside_width(panel, {StageRect{644, 150, 698, 900}}, 16, 440) == 600);
    CHECK(mo::beside_width(panel, {StageRect{297, 150, 1392, 900}}, 16, 440) == 0);
    CHECK(mo::beside_width(panel, {}, 16, 440) == 0);
    // A handheld above or below the panel's band does not narrow it.
    CHECK(mo::beside_width({0, 124, 600, 300}, {StageRect{100, 500, 400, 300}}, 16, 440) == 600);
    // The hint bar beside the games names Esc (B): back to the game.
    namespace nav = pv::app::nav;
    nav::HintPage p;
    p.badges = true;
    p.badges_beside = true;
    const auto h = nav::hint_items(p);
    bool to_game = false;
    for (const auto& i : h) to_game = to_game || (i.button == nav::Button::Back && i.label == nav::HintLabel::ToGame);
    CHECK(to_game);
    p.badges_beside = false;
    for (const auto& i : nav::hint_items(p)) CHECK(i.label != nav::HintLabel::ToGame);
}

inline void test_fullscreen_hold_and_summary() {
    using pv::app::toast::Kind;
    using pv::app::toast::Queue;
    using pv::app::toast::Toast;
    auto many = [](int n) { return std::to_string(n) + " unlocked"; };
    auto unlock_toast = [](const std::string& m, bool celebration) {
        Toast t{0, Kind::Unlock, m, "Red", 4.0};
        t.celebration = celebration;
        t.moment = celebration ? (int)Moment::Mastered : 0;
        return t;
    };
    auto summary = [](int n) {
        Toast s;
        s.message = std::to_string(n) + " while in fullscreen";
        s.len = 5;
        return s;
    };
    {
        // One game fills the screen with no margin: the unlocks are held, never shown, never aged.
        Queue q;
        q.queue_unlock(unlock_toast("a", false), many);
        q.queue_unlock(unlock_toast("b", false), many);
        q.queue_unlock(unlock_toast("c", true), many);
        q.step(0.1, 0); // two move to the places (none can show)
        CHECK(q.hold_unlocks() == 3 && q.held_count() == 3 && q.shown.empty() && q.waiting.empty());
        q.queue_unlock(unlock_toast("d", false), many);
        q.step(0.1, 0);
        CHECK(q.hold_unlocks() == 1 && q.held_count() == 4);
        // Back on the stage: one summary for the four, then the celebration, waiting their turn.
        q.release_held(summary);
        CHECK(q.held.empty() && q.waiting.size() == 2);
        CHECK(q.waiting[0].summary && q.waiting[0].count == 4 && q.waiting[0].message == "4 while in fullscreen" && q.waiting[0].kind == Kind::Unlock);
        CHECK(q.waiting[1].message == "c" && q.waiting[1].celebration);
        q.step(0.1, 2);
        CHECK(q.shown.size() == 2 && q.shown[0].summary && q.shown[1].message == "c");
    }
    {
        // A single held unlock shows as it was, its whole moment.
        Queue q;
        q.queue_unlock(unlock_toast("only", false), many);
        q.step(0.5, 0);
        CHECK(q.hold_unlocks() == 1);
        q.release_held(summary);
        CHECK(q.waiting.size() == 1 && !q.waiting[0].summary && q.waiting[0].message == "only" && q.waiting[0].t == 0 && q.waiting[0].cued < 0);
    }
    {
        // A summary waiting is not held again (it waits for the stage); nothing held: nothing released.
        Queue q;
        q.release_held(summary);
        CHECK(q.waiting.empty());
        Toast s = summary(3);
        s.kind = Kind::Unlock;
        s.summary = true;
        q.waiting.push_back(s);
        CHECK(q.hold_unlocks() == 0 && q.waiting.size() == 1);
        // Signed out: the held ones go too.
        q.queue_unlock(unlock_toast("x", false), many);
        q.hold_unlocks();
        CHECK(q.held_count() == 1);
        q.clear_unlocks();
        CHECK(q.held.empty() && q.waiting.empty());
    }
    {
        // Many at once: plain unlocks fold into "N unlocked"; a celebration is never folded.
        Queue q;
        q.queue_unlock(unlock_toast("m", true), many);
        for (const char* m : {"1", "2", "3", "4", "5"}) q.queue_unlock(unlock_toast(m, false), many);
        CHECK(q.waiting.size() == 3 && q.waiting[0].message == "m" && q.waiting[0].celebration);
        CHECK(q.waiting[2].count == 4 && q.waiting[2].message == "4 unlocked" && q.waiting[2].badge.empty());
        // Celebrations alone past the limit: they all wait their turn.
        Queue c;
        for (const char* m : {"a", "b", "c", "d"}) c.queue_unlock(unlock_toast(m, true), many);
        CHECK(c.waiting.size() == 4);
    }
}

// Past kMaxHeld toasts held, only the count (and the games) of the plain ones is kept; the
// celebrations stay; back on the stage the summary counts them all.
inline void test_held_bounded() {
    namespace tq = pv::app::toast;
    tq::Queue q;
    for (int i = 0; i < 30; i++) {
        tq::Toast t{0, tq::Kind::Unlock, "u", "d", 4};
        t.game = i % 2 ? "pokered" : "pokeblue";
        t.celebration = i == 7;
        q.waiting.push_back(t);
        q.hold_unlocks();
    }
    CHECK(q.held_count() == 30);
    CHECK((int)q.held.size() <= tq::kMaxHeld);
    CHECK(q.held.size() >= 1 && q.held.front().celebration); // the celebration is kept
    CHECK(q.held_games.size() == 2);
    q.release_held([](int n) { return tq::Toast{0, tq::Kind::Unlock, std::to_string(n), "", 6}; });
    CHECK(!q.holding() && q.held_folded == 0);
    CHECK(q.waiting.size() == 2 && q.waiting.front().summary && q.waiting.front().count == 30 && q.waiting[1].celebration);
    // All folded and no celebration: the count is not lost.
    tq::Queue r;
    for (int i = 0; i < 21; i++) {
        r.waiting.push_back(tq::Toast{0, tq::Kind::Unlock, "u", "d", 4});
        r.hold_unlocks();
    }
    CHECK(r.held.empty() && r.holding() && r.held_count() == 21);
    r.release_held([](int n) { return tq::Toast{0, tq::Kind::Unlock, std::to_string(n), "", 6}; });
    CHECK(r.waiting.size() == 1 && r.waiting.front().summary && r.waiting.front().count == 21);
    // Only an unlock that finds no room holds the unlocks; a link or Undo toast never does.
    std::vector<tq::Toast> shown{tq::Toast{0, tq::Kind::Link, "cable", "", 4}};
    CHECK(!tq::hold_wanted(shown, false));
    shown.push_back(tq::Toast{0, tq::Kind::Unlock, "u", "", 4});
    CHECK(tq::hold_wanted(shown, false) && !tq::hold_wanted(shown, true));
    shown.back().summary = true;
    CHECK(!tq::hold_wanted(shown, false));
}

// The panel's keys and place on the stage: beside the games or over them, a press, Esc, a click
// on a game's own window, and closing.
inline void test_panel_keys() {
    namespace pk = pv::app::panelkeys;
    pk::Place p;
    p.open = p.shown = p.slots_known = true;
    p.full_w = 600;
    p.min_w = 440;
    p.hysteresis = 16;
    p.room = 595;
    pk::State s{false, 0, true}; // opened: the panel's keys
    CHECK(pk::place(s, p) == pk::Change::ToBeside && s.beside && s.w == 595 && !s.keys);
    // Hysteresis: in at 456 or more, out under 424.
    p.room = 430;
    CHECK(pk::place(s, p) == pk::Change::None && s.beside && s.w == 430);
    p.room = 420;
    CHECK(pk::place(s, p) == pk::Change::ToOver && !s.beside && s.keys);
    p.room = 450;
    CHECK(pk::place(s, p) == pk::Change::None && !s.beside);
    p.room = 460;
    CHECK(pk::place(s, p) == pk::Change::ToBeside && s.beside);
    // A handheld starting: its place not known, the last answer stands (no flapping).
    p.slots_known = false;
    p.room = -1;
    CHECK(pk::place(s, p) == pk::Change::None && s.beside && s.w == 460);
    p.slots_known = true;
    // A press in the panel: its keys; beside it: the page's; Esc: back to the game.
    p.room = 595;
    CHECK(pk::press(s, true) && s.keys);
    CHECK(pk::place(s, p) == pk::Change::None && s.keys); // a frame later the keys stay with it
    CHECK(pk::esc(s) && !s.keys);
    CHECK(!pk::esc(s)); // the game has them: Esc is the game's
    CHECK(pk::press(s, true) && s.keys);
    CHECK(!pk::press(s, false) && !s.keys);
    // A click on a game's own window takes the keys from the panel.
    pk::press(s, true);
    CHECK(pk::game_front(s) && !s.keys);
    CHECK(!pk::game_front(s));
    // Going beside again right after a press in it: the keys stay with it.
    pk::State t{false, 0, true};
    p.pressed_recently = true;
    CHECK(pk::place(t, p) == pk::Change::ToBeside && t.keys);
    p.pressed_recently = false;
    // Over the stage nothing of this applies (Esc closes it there).
    pk::State o{false, 0, true};
    CHECK(!pk::press(o, false) && o.keys && !pk::esc(o) && !pk::game_front(o));
    // Closing beside the games: it stays beside (no scrim) until it has gone, then neither.
    p.open = false;
    CHECK(pk::place(s, p) == pk::Change::None && s.beside && s.w == 595 && !s.keys);
    p.shown = false;
    pk::place(s, p);
    CHECK(!s.beside && s.w == 0 && !s.keys);
    // A TV and console: never beside.
    p.open = p.shown = true;
    p.room = -1;
    pk::State tv{false, 0, true};
    CHECK(pk::place(tv, p) == pk::Change::None && !tv.beside && tv.keys);
}

// Esc pressed in the app's window, then a game comes to the front while it is still held (Esc
// gave it the keys): its repeats reach neither the game nor the app as a new press.
inline void test_esc_repeat_after_hand_over() {
    using namespace pv::app;
    unsigned held = 0, pressed = 0;
    HostKeyEvent e;
    e.vk = vk::Escape;
    e.down = true;
    e.host_in_front = true;
    CHECK(route_host_key(e, held, pressed) == HostKeyRoute::Pass && pressed == 0);
    e.host_in_front = false;
    e.game_in_front = true;
    CHECK(route_host_key(e, held, pressed) == HostKeyRoute::Take && pressed == 0); // a repeat
    e.down = false;
    CHECK(route_host_key(e, held, pressed) == HostKeyRoute::Pass && pressed == 0); // its release
    e.down = true; // a new Esc in the game: the app's, as before
    CHECK(route_host_key(e, held, pressed) == HostKeyRoute::Take && pressed == (1u << kHostKeyEsc));
    // Ctrl+A from the game beside the panel still reaches the app (it closes the panel).
    held = pressed = 0;
    HostKeyEvent a;
    a.vk = vk::A;
    a.down = a.ctrl = a.game_in_front = true;
    CHECK(route_host_key(a, held, pressed) == HostKeyRoute::Take && pressed == (1u << kHostKeyAchievements));
}

} // namespace unlock_moments_tests
