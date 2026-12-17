// Two copies of one game at once: session ids, the copy a start takes, the second copy's save
// picker, the cable between two copies (only for a cable group that links a game with itself),
// achievements in the first copy only, the four-game limit counting copies, and both copies
// storing their saves at the same moment. Included by test_main.cpp after the shipped catalogue
// is in use.
#pragma once

#include <thread>
#include <tuple>

#include "app/GameCopies.hpp"
#include "app/LinkRules.hpp"
#include "app/RetroArchConfig.hpp"
#include "app/SessionSaves.hpp"
#include "app/Stage.hpp"

namespace game_copies_tests {

using namespace pv;
namespace copies = app::copies;

inline void test_session_ids_and_copies() {
    CHECK(copies::session_id("poketcg", 1) == "poketcg");
    CHECK(copies::session_id("poketcg", 2) == "poketcg#2");
    CHECK(copies::session_id("poketcg", 2) != copies::session_id("poketcg", 1));
    CHECK(copies::session_id("poketcg2", 1) != copies::session_id("poketcg", 2)); // never another game's
    for (const auto& [id, game, copy] : std::vector<std::tuple<std::string, std::string, int>>{
             {"poketcg", "poketcg", 1}, {"poketcg#2", "poketcg", 2}, {"poketcg2#2", "poketcg2", 2}, {"poketcg#", "poketcg", 1},
             {"poketcg#x", "poketcg", 1}, {"", "", 1}}) {
        CHECK_MSG(copies::game_of_session(id) == game && copies::copy_of_session(id) == copy, id);
    }
    CHECK(copies::copy_of_session(copies::session_id("poketcg2", 2)) == 2);
    // The lowest copy free: the first, the second, then none; a first copy that ended is taken again.
    CHECK(copies::next_copy({}) == 1);
    CHECK(copies::next_copy({1}) == 2);
    CHECK(copies::next_copy({1, 2}) == 0);
    CHECK(copies::next_copy({2}) == 1);
    // Offered only for a group that links a game with itself, one copy running, room left.
    CHECK(copies::second_copy_offered(true, true, 1, false, false));
    CHECK(!copies::second_copy_offered(false, true, 1, false, false)); // Red: no second copy
    CHECK(!copies::second_copy_offered(true, false, 1, false, false)); // a TV game runs alone
    CHECK(!copies::second_copy_offered(true, true, 2, false, false));  // two already
    CHECK(!copies::second_copy_offered(true, true, 1, true, false));   // four games on the stage
    CHECK(!copies::second_copy_offered(true, true, 1, false, true));   // another start waits
}

// The limit of four counts each copy as one game on the stage.
inline void test_four_games_count_copies() {
    // TCG, its second copy and Red: three handhelds, a fourth may start (a second copy of Red never).
    CHECK(app::can_start_another(3));
    CHECK(copies::second_copy_offered(app::link_self("poketcg"), true, 1, !app::can_start_another(2), false));
    // TCG, Red, Blue and Gold: four, so no second copy of TCG.
    CHECK(!app::can_start_another(4));
    CHECK(!copies::second_copy_offered(app::link_self("poketcg"), true, 1, !app::can_start_another(4), false));
    // Two copies of TCG and two of TCG 2 are four games.
    std::vector<int> tcg = {1}, tcg2 = {1};
    tcg.push_back(copies::next_copy(tcg));
    tcg2.push_back(copies::next_copy(tcg2));
    CHECK(tcg == std::vector<int>({1, 2}) && tcg2 == std::vector<int>({1, 2}));
    CHECK(!app::can_start_another((int)(tcg.size() + tcg2.size())));
}

// The picker: a new empty save first, every save of the game, the one in use refused.
inline void test_save_picker_refuses_save_in_use() {
    const app::DataPaths paths{fresh_dir("copies-picker")};
    std::string err, second, third;
    app::SaveLibrary lib(paths);
    lib.load(&err);
    lib.set_installed({fake_game("poketcg")});
    const std::string first = lib.cartridge_save("poketcg");
    CHECK(lib.create_save("poketcg", &second, &err) == app::SaveEdit::Ok); // now in the cartridge
    CHECK(lib.cartridge_save("poketcg") == second);
    // A new save for the second copy goes into no cartridge: the first copy's stays there.
    CHECK(lib.create_loose_save("poketcg", &third, &err) == app::SaveEdit::Ok);
    CHECK(lib.cartridge_save("poketcg") == second && third != second && third != first);
    // The first copy runs on the cartridge's save.
    const fs::path working = paths.sessions() / "poketcg-1" / "saves" / "tcg.sav";
    CHECK(lib.acquire(second, "poketcg-1", working));
    const auto rows = copies::save_choices(lib.saves_for_game("poketcg"), lib.cartridge_save("poketcg"),
                                           [&](const std::string& id) { return lib.is_locked(id); });
    CHECK(rows.size() == 4);
    if (rows.size() != 4) return;
    CHECK(rows[0].save_id.empty() && copies::can_pick(rows, 0)); // a new empty save
    for (int i = 1; i < 4; i++) {
        const bool in_use = rows[(size_t)i].save_id == second;
        CHECK_MSG(rows[(size_t)i].in_use == in_use && copies::can_pick(rows, i) == !in_use, rows[(size_t)i].save_id);
        CHECK(rows[(size_t)i].in_cartridge == (rows[(size_t)i].save_id == second));
    }
    CHECK(!copies::can_pick(rows, 9) && !copies::can_pick(rows, -1));
    // It opens on the new empty save, never on a save with a game in it.
    CHECK(copies::first_choice(rows) == 0);
    const auto only = copies::save_choices({*lib.record(second)}, second, [](const std::string&) { return true; });
    CHECK(copies::first_choice(only) == 0 && !copies::can_pick(only, 1));
    // And the library itself never lets a second session take it.
    CHECK(!lib.acquire(second, "poketcg-2", paths.sessions() / "poketcg-2" / "saves" / "tcg.sav"));
    lib.release(second);
}

// The picker open while the saves change: a save deleted meanwhile leaves its rows, and the pick
// falls back to the new empty save; a pick still there and free is kept.
inline void test_picker_drops_deleted_save() {
    const app::DataPaths paths{fresh_dir("copies-refresh")};
    std::string err, loose, extra;
    app::SaveLibrary lib(paths);
    lib.load(&err);
    lib.set_installed({fake_game("poketcg")});
    const std::string first = lib.cartridge_save("poketcg");
    CHECK(lib.create_loose_save("poketcg", &loose, &err) == app::SaveEdit::Ok);
    auto read = [&] {
        return copies::save_choices(lib.saves_for_game("poketcg"), lib.cartridge_save("poketcg"),
                                    [&](const std::string& id) { return lib.is_locked(id); });
    };
    const auto rows = read();
    int picked = -1;
    for (int i = 0; i < (int)rows.size(); i++)
        if (rows[(size_t)i].save_id == loose) picked = i;
    CHECK(picked > 0);
    const uint64_t rev = lib.revision();
    CHECK(lib.delete_save(loose, &err) == app::SaveEdit::Ok);
    CHECK(lib.revision() != rev); // what tells the open picker to read its rows again
    const auto fresh = read();
    for (const auto& r : fresh) CHECK_MSG(r.save_id != loose, r.save_id);
    CHECK(fresh.size() + 1 == rows.size());
    CHECK(copies::keep_choice(rows, picked, fresh) == 0);
    // Another save made meanwhile: the pick of the first save is kept, on its new row.
    int at_first = -1;
    for (int i = 0; i < (int)fresh.size(); i++)
        if (fresh[(size_t)i].save_id == first) at_first = i;
    CHECK(lib.create_loose_save("poketcg", &extra, &err) == app::SaveEdit::Ok);
    const auto more = read();
    const int kept = copies::keep_choice(fresh, at_first, more);
    CHECK(kept > 0 && more[(size_t)kept].save_id == first);
    // ... unless a running game took it meanwhile: back to the new empty save.
    CHECK(lib.acquire(first, "poketcg-1", paths.sessions() / "poketcg-1" / "saves" / "tcg.sav"));
    CHECK(copies::keep_choice(fresh, at_first, read()) == 0);
    lib.release(first);
    CHECK(copies::keep_choice(fresh, 0, more) == 0 && copies::keep_choice(fresh, 99, more) == 0);
}

// A new save made for a second copy that then fails to start is taken back without a trace; a save
// that holds data, is in use or in the cartridge never is.
inline void test_failed_start_takes_its_new_save_back() {
    const app::DataPaths paths{fresh_dir("copies-discard")};
    std::string err, made, played;
    app::SaveLibrary lib(paths);
    lib.load(&err);
    lib.set_installed({fake_game("poketcg")});
    const std::string first = lib.cartridge_save("poketcg");
    const size_t before = lib.saves_for_game("poketcg").size();
    CHECK(lib.create_loose_save("poketcg", &made, &err) == app::SaveEdit::Ok);
    CHECK(lib.saves_for_game("poketcg").size() == before + 1);
    CHECK(lib.discard_new_save(made, &err) == app::SaveEdit::Ok);
    CHECK(lib.saves_for_game("poketcg").size() == before);
    CHECK(lib.deleted_saves("poketcg").empty()); // not even a deleted entry
    CHECK(!lib.record(made) || lib.record(made)->deleted);
    CHECK(lib.discard_new_save(made, &err) == app::SaveEdit::NoSuchSave);
    // And so after the next start too.
    {
        app::SaveLibrary again(paths);
        again.load(&err);
        again.set_installed({fake_game("poketcg")});
        CHECK(again.saves_for_game("poketcg").size() == before && !again.record(made));
    }
    // Never a save with a game in it, one in use, or the cartridge's.
    CHECK(lib.create_loose_save("poketcg", &played, &err) == app::SaveEdit::Ok);
    write_file(lib.canonical_path(played), std::string(8192, 'A'));
    CHECK(lib.discard_new_save(played, &err) != app::SaveEdit::Ok && lib.record(played));
    CHECK(lib.discard_new_save(first, &err) == app::SaveEdit::InCartridge);
    std::string fresh;
    CHECK(lib.create_loose_save("poketcg", &fresh, &err) == app::SaveEdit::Ok);
    CHECK(lib.acquire(fresh, "poketcg-2", paths.sessions() / "poketcg-2" / "saves" / "tcg.sav"));
    CHECK(lib.discard_new_save(fresh, &err) == app::SaveEdit::Locked);
    lib.release(fresh);
}

// A copy starting again (for the cable, or back from it) stays the same copy on the same save.
inline void test_restart_keeps_copy_and_save() {
    const copies::Start r2 = copies::restart_of(2, "poketcg-2");
    CHECK(r2.copy == 2 && r2.save_id == "poketcg-2");
    CHECK(copies::save_to_play(&r2, "poketcg") == "poketcg-2"); // never the cartridge's
    CHECK(copies::account_for_copy(r2.copy, app::SessionAccount{"player", "token", false, false}) == std::nullopt);
    // Even with the first copy gone meanwhile (a new start would be copy 1), the restart stays copy 2.
    CHECK(copies::next_copy({2}) == 1 && copies::restart_of(2, "poketcg-2").copy == 2);
    const copies::Start r1 = copies::restart_of(1, "poketcg");
    CHECK(r1.copy == 1 && copies::save_to_play(&r1, "poketcg-3") == "poketcg"); // the save it played, not the cartridge's now
    CHECK(copies::save_to_play(nullptr, "poketcg") == "poketcg");     // a plain start: the cartridge's
    const copies::Start none{2, ""};
    CHECK(copies::save_to_play(&none, "poketcg") == "poketcg");
    CHECK(copies::restart_of(0, "x").copy == 1);
}

// The cable between two copies: only where the catalogue says the group links a game with itself.
inline void test_self_link_cable_rule() {
    CHECK(app::link_self("poketcg") && app::link_self("poketcg2"));
    for (const char* id : {"pokered", "pokeblue", "pokegold", "pokeruby", "pokepinball", "pokestadium"})
        CHECK_MSG(!app::link_self(id), id);
    CHECK(app::same_link_family("poketcg", "poketcg") && app::same_link_family("poketcg2", "poketcg2"));
    CHECK(!app::same_link_family("poketcg", "poketcg2")); // two groups
    CHECK(!app::same_link_family("pokered", "pokered") && !app::same_link_family("pokeruby", "pokeruby"));
    CHECK(app::same_link_family("pokered", "pokeblue")); // the others as before
    // Start connected to the focused copy.
    const app::LinkGame tcg{1, "poketcg", true}, red{2, "pokered", true};
    CHECK(app::start_connected_refusal("poketcg", &tcg, {}, false) == app::LinkRefusal::None);
    CHECK(app::start_connected_refusal("poketcg", &tcg, {}, true) == app::LinkRefusal::Cap);
    CHECK(app::start_connected_refusal("pokered", &red, {}, false) == app::LinkRefusal::SameGame);
    CHECK(app::start_connected_refusal("poketcg2", &tcg, {}, false) == app::LinkRefusal::OtherFamily);
    CHECK(app::start_connected_refusal("pokered", &tcg, {}, false) == app::LinkRefusal::OtherFamily);
    // Connect between two running copies: each is the other's partner, never Red's.
    const app::LinkGame tcg_b{3, "poketcg", true}, red_b{4, "pokered", true};
    using Ids = std::vector<uint64_t>;
    CHECK(app::link_partners({tcg, red, tcg_b}, {}, 1) == Ids{3});
    CHECK(app::link_partners({tcg, red, tcg_b}, {}, 3) == Ids{1});
    CHECK(app::link_partners({red, red_b}, {}, 2).empty()); // two Reds never (no second copy is offered either)
    app::Cable c;
    c.id = 7, c.a = 1, c.b = 3;
    CHECK(app::link_partners({tcg, tcg_b}, {c}, 1).empty());
    // Both on Gambatte with their ports: the cable plugs in at once.
    app::CableSide a{1, "poketcg", true, false, true}, b{3, "poketcg", true, false, true};
    const app::RelinkPlan p = app::plan_relink(a, b);
    CHECK(!p.refused && p.plug_now && p.restart.empty());
    app::CableSide r1{2, "pokered", true, false, true}, r2{4, "pokered", true, false, true};
    CHECK(app::plan_relink(r1, r2).refused);
    CHECK(app::plan_relink(a, a).refused); // never a handheld to itself
    // The catalogue's flag: a Game Boy group only; one naming no game is noted.
    const std::string entry = "{\"id\": \"%s\", \"system\": \"%s\", \"core\": \"%s\", \"save\": \"battery\", "
                              "\"cable\": \"%s\", \"cableGroup\": \"%s\", \"accepted\": [{\"romSize\": 1, \"romSha1\": \"%s\"}]}";
    auto make = [&](const char* id, const char* sys, const char* core, const char* cable, const char* group, char hash) {
        char b[512];
        snprintf(b, sizeof b, entry.c_str(), id, sys, core, cable, group, std::string(40, hash).c_str());
        return std::string(b);
    };
    const auto read = app::read_catalogue("{\"games\": [" + make("pokecards", "gb", "gambatte", "gb", "cards", 'a') + ", " +
                                              make("pokeadv", "gba", "mgba", "gba", "adv", 'b') + ", " +
                                              make("pokeplainlink", "gb", "gambatte", "gb", "gb", 'c') +
                                              "], \"cableGroups\": {\"cards\": {\"selfLink\": true}, \"adv\": {\"selfLink\": true}, "
                                              "\"nobody\": {\"selfLink\": true}, \"gb\": {\"selfLink\": false}}}",
                                          nullptr);
    CHECK(read.games.size() == 3);
    for (const auto& g : read.games) CHECK_MSG(g.self_link == (g.id == "pokecards"), g.id);
    int adv_note = 0, nobody_note = 0;
    for (const auto& n : read.notes) {
        adv_note += n.id == "pokeadv";
        nobody_note += n.id == "nobody";
    }
    CHECK(adv_note == 1 && nobody_note == 1);
}

// Achievements count in the first copy only: the account signed in goes to the first copy's
// config, and the second copy's has them off (the same calls the start makes).
inline void test_achievements_off_in_second_copy() {
    CHECK(copies::copy_gets_account(1));
    CHECK(!copies::copy_gets_account(2));
    const app::SessionAccount player{"player", "token", false, false};
    auto config_of = [&](int copy) {
        const fs::path dir = fresh_dir(copy == 1 ? "copies-cheevos-1" : "copies-cheevos-2");
        app::RetroArchSession s;
        s.dir = dir;
        s.runtime = dir / "rt";
        s.core = "gambatte";
        s.command_port = 55400;
        s.link_port = (uint16_t)(56399 + copy);
        s.account = copies::account_for_copy(copy, player);
        return std::make_pair(app::retroarch_cfg(s), app::core_options_cfg(s));
    };
    const auto [one, one_core] = config_of(1);
    CHECK(one.find("cheevos_enable = \"true\"") != std::string::npos);
    CHECK(one.find("cheevos_username = \"player\"") != std::string::npos);
    const auto [two, two_core] = config_of(2);
    CHECK(two.find("cheevos_enable = \"false\"") != std::string::npos);
    CHECK(two.find("cheevos_username") == std::string::npos && two.find("cheevos_token") == std::string::npos);
    // Signed out: neither copy has them.
    CHECK(!copies::account_for_copy(1, std::nullopt) && !copies::account_for_copy(2, std::nullopt));
    // Its link port is its own, as for any game on the cable.
    CHECK(two_core.find("gambatte_gb_link_network_port = \"56401\"") != std::string::npos);
    CHECK(one_core.find("gambatte_gb_link_network_port = \"56400\"") != std::string::npos);
}

// Both copies end at once: each stores its own save, neither touches the other's.
inline void test_both_copies_store_their_own_saves() {
    const app::DataPaths paths{fresh_dir("copies-store")};
    std::string err, other;
    app::SaveLibrary lib(paths);
    lib.load(&err);
    lib.set_installed({fake_game("poketcg")});
    const std::string first = lib.cartridge_save("poketcg");
    CHECK(lib.create_loose_save("poketcg", &other, &err) == app::SaveEdit::Ok);
    write_file(lib.canonical_path(first), std::string(8192, 'A'));
    const fs::path w1 = paths.sessions() / "poketcg-1" / "saves" / "tcg.sav";
    const fs::path w2 = paths.sessions() / "poketcg-2" / "saves" / "tcg.sav";
    CHECK(w1 != w2);
    for (int round = 0; round < 3; round++) {
        app::SessionSaves one(lib, "poketcg-1", {app::SaveUse{first, w1, 0}});
        app::SessionSaves two(lib, "poketcg-2", {app::SaveUse{other, w2, 0}});
        CHECK(one.open() == app::SessionSaves::Open::Ok);
        CHECK(two.open() == app::SessionSaves::Open::Ok);
        // Neither may take the other's save while it runs.
        app::SessionSaves third(lib, "poketcg-3", {app::SaveUse{other, paths.sessions() / "poketcg-3" / "x.sav", 0}});
        CHECK(third.open() == app::SessionSaves::Open::InUse);
        third.close();
        const std::string a(8192, (char)('a' + round)), b(8192 + round, (char)('n' + round));
        write_file(w1, a);
        write_file(w2, b);
        app::CommitResult r1, r2;
        std::thread t1([&] { r1 = one.commit(); });
        std::thread t2([&] { r2 = two.commit(); });
        t1.join();
        t2.join();
        CHECK_MSG(r1.ok, r1.error);
        CHECK_MSG(r2.ok, r2.error);
        one.close();
        two.close();
        CHECK(platform::read_text(lib.canonical_path(first)) == a);
        CHECK(platform::read_text(lib.canonical_path(other)) == b);
        CHECK(!lib.is_locked(first) && !lib.is_locked(other));
    }
    // As the library has them at the next start.
    app::SaveLibrary again(paths);
    again.load(&err);
    again.set_installed({fake_game("poketcg")});
    CHECK(platform::read_text(again.canonical_path(first)) == std::string(8192, 'c'));
    CHECK(platform::read_text(again.canonical_path(other)) == std::string(8192 + 2, 'p'));
    CHECK(again.cartridge_save("poketcg") == first);
}

} // namespace game_copies_tests
