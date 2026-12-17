// How each game starts: the core, the Super Game Boy, the cable or link it may take, its link port,
// whether a restart gives it a cable, and the warnings before a link or a Game Boy Advance in port 2.
// One table over the shipped games and a plain Game Boy game with no cable. Included by
// test_main.cpp after game_definition_tests.hpp.
#pragma once

#include "app/Gen3Link.hpp"
#include "app/LaunchPlan.hpp"
#include "app/LinkRules.hpp"
#include "app/SessionPolicy.hpp"

namespace launch_plan_tests {

using namespace pv;

// One row: a game, how it is asked to start, and what it starts as.
struct Row {
    const char* id;
    bool cable;            // started for the Game Boy cable (a cart started connected, a restart onto Gambatte)
    bool sgb_allowed;      // mGBA installed and no check asked for Gambatte
    app::NetplayRole link; // a Game Boy Advance link start (host or client), None otherwise
    // What it starts as.
    const char* core;
    bool super_game_boy;
    bool from_sgb;       // on Gambatte only for the cable: an unplug offers the way back
    bool link_port;      // a port on the Game Boy cable relay (with a relay)
    bool cable_possible; // a cable can be plugged in once it runs under a verified block rule
    bool hardcore;       // a player who wants hardcore gets it
};

using app::NetplayRole;
constexpr NetplayRole kNone = NetplayRole::None, kHost = NetplayRole::Host, kClient = NetplayRole::Client;

// clang-format off
inline const Row kRows[] = {
    // id              cable  sgb    link    core        sgb    from   port   cable  hardcore
    // Red and Blue: a Super Game Boy alone; on Gambatte for the cable (and back on unplug).
    {"pokered",        false, true,  kNone,  "mgba",     true,  false, false, true,  true},
    {"pokered",        true,  true,  kNone,  "gambatte", false, true,  true,  false, true},
    {"pokered",        false, false, kNone,  "gambatte", false, false, true,  false, true},
    {"pokered",        true,  false, kNone,  "gambatte", false, false, true,  false, true},
    {"pokeblue",       false, true,  kNone,  "mgba",     true,  false, false, true,  true},
    {"pokeblue",       true,  true,  kNone,  "gambatte", false, true,  true,  false, true},
    // Yellow, Gold, Silver, Crystal: always Gambatte, always a port.
    {"pokeyellow",     false, true,  kNone,  "gambatte", false, false, true,  false, true},
    {"pokeyellow",     true,  true,  kNone,  "gambatte", false, false, true,  false, true},
    {"pokegold",       false, true,  kNone,  "gambatte", false, false, true,  false, true},
    {"pokegold",       true,  true,  kNone,  "gambatte", false, false, true,  false, true},
    {"pokesilver",     true,  true,  kNone,  "gambatte", false, false, true,  false, true},
    {"pokecrystal",    false, true,  kNone,  "gambatte", false, false, true,  false, true},
    {"pokecrystal",    true,  true,  kNone,  "gambatte", false, false, true,  false, true},
    // Gen 3: mGBA alone (a link restarts it on gpSP); gpSP when linked, never hardcore; back on mGBA after.
    {"pokeruby",       false, true,  kNone,  "mgba",     false, false, false, true,  true},
    {"pokeruby",       false, true,  kHost,  "gpsp",     false, false, false, false, false},
    {"pokesapphire",   false, true,  kClient,"gpsp",     false, false, false, false, false},
    {"pokeemerald",    false, false, kNone,  "mgba",     false, false, false, true,  true},
    {"pokefirered",    false, true,  kHost,  "gpsp",     false, false, false, false, false},
    {"pokeleafgreen",  false, true,  kClient,"gpsp",     false, false, false, false, false},
    {"pokeleafgreen",  false, true,  kNone,  "mgba",     false, false, false, true,  true},
    // No cable: Stadium, the GameCube games.
    {"pokestadium",    false, true,  kNone,  "mupen64plus_next", false, false, false, false, true},
    {"pokestadium2",   true,  true,  kNone,  "mupen64plus_next", false, false, false, false, true},
    {"pokecolosseum",  false, true,  kNone,  "dolphin",  false, false, false, false, true},
    {"pokeboxrs",      false, true,  kNone,  "dolphin",  false, false, false, false, true},
};
// clang-format on

inline const app::CatalogGame* shipped(const std::vector<app::CatalogGame>& games, const std::string& id) {
    for (const app::CatalogGame& g : games)
        if (g.id == id) return &g;
    return nullptr;
}

// What a start gives today, from the rules the app calls one by one.
struct Started {
    std::string core;
    bool super_game_boy = false, from_sgb = false, link_port = false, cable_possible = false, hardcore = false;
};
inline Started start_of(const app::CatalogGame& g, bool cable, bool sgb_allowed, NetplayRole link) {
    Started s;
    const bool linked = link != NetplayRole::None && app::gen3_link_game(g.id);
    const app::CoreChoice choice = linked ? app::CoreChoice{app::kLinkCore, false} : app::core_for_start(g, cable, sgb_allowed);
    s.core = choice.core;
    s.super_game_boy = choice.super_game_boy;
    s.from_sgb = link == NetplayRole::None && app::on_gambatte_for_cable(g, cable, sgb_allowed);
    s.link_port = !choice.super_game_boy && app::runtime_link_game(g.id); // the old rule, with a relay
    s.cable_possible = (choice.super_game_boy && app::runtime_link_game(g.id)) ||
                       (app::gen3_link_game(g.id) && !app::is_link_core(choice.core));
    s.hardcore = app::session_hardcore(true, linked);
    return s;
}

// What its launch plan gives.
inline app::LaunchRequest request_of(bool cable, NetplayRole link) {
    return app::launch_request(cable, link != NetplayRole::None, link);
}
inline Started planned(const app::CatalogGame& g, bool cable, bool sgb_allowed, NetplayRole link) {
    app::LaunchSettings set;
    set.sgb_allowed = sgb_allowed;
    const app::LaunchPlan p = app::plan_launch(g, request_of(cable, link), set);
    Started s;
    s.core = p.core;
    s.super_game_boy = p.super_game_boy;
    s.from_sgb = p.from_sgb;
    s.link_port = p.link_port;
    s.cable_possible = p.cable_after_restart;
    s.hardcore = app::session_hardcore(true, p.on_link_core);
    CHECK(p.netplay == (p.core == "gpsp" ? link : NetplayRole::None));
    CHECK(p.cable == g.cable && p.warning == app::LaunchWarning::None); // signed out: nothing to tell
    return s;
}

inline void check_row(const Row& r, const Started& s) {
    const std::string what = std::string(r.id) + (r.cable ? " cable" : "") + (r.sgb_allowed ? " sgb" : "") +
                             (r.link == kHost ? " host" : r.link == kClient ? " client" : "");
    CHECK_MSG(s.core == r.core, what + ": " + s.core);
    CHECK_MSG(s.super_game_boy == r.super_game_boy, what);
    CHECK_MSG(s.from_sgb == r.from_sgb, what);
    CHECK_MSG(s.link_port == r.link_port, what);
    CHECK_MSG(s.cable_possible == r.cable_possible, what);
    CHECK_MSG(s.hardcore == r.hardcore, what);
}

inline void test_launch_table() {
    g_test = "launch table";
    const auto games = app::parse_games_json(platform::read_text(games_json_path), nullptr);
    for (const Row& r : kRows) {
        const app::CatalogGame* g = shipped(games, r.id);
        CHECK_MSG(g != nullptr, r.id);
        if (!g) continue;
        check_row(r, start_of(*g, r.cable, r.sgb_allowed, r.link));
        check_row(r, planned(*g, r.cable, r.sgb_allowed, r.link));
    }
    // A plain Game Boy game with no cable: its own core, no port, never a Super Game Boy.
    const auto plain = app::read_catalogue(std::string("{\"games\": [") + definition_entry("pokeplain") + "]}", nullptr);
    CHECK(plain.games.size() == 1);
    if (plain.games.size() == 1) {
        const GameDefinitionsFor these(plain.games);
        for (bool cable : {false, true}) {
            for (const Started& s : {start_of(plain.games[0], cable, true, kNone), planned(plain.games[0], cable, true, kNone)})
                CHECK(s.core == "gambatte" && !s.super_game_boy && !s.from_sgb && !s.link_port && !s.cable_possible && s.hardcore);
        }
        CHECK(plain.games[0].cable == app::LinkCable::None && !app::runtime_link_game("pokeplain"));
        CHECK(!app::linkable({1, "pokeplain", true}));
    }
    // The Pokémon Box warning: Ruby or Sapphire in port 2 without the National Pokédex (or unread),
    // signed in only.
    struct Box {
        const char* gc;
        const char* gba;
        int national;
        bool signed_in, warned;
    };
    const Box boxes[] = {
        {"pokeboxrs", "pokeruby", -1, true, true},      {"pokeboxrs", "pokeruby", 0, true, true},
        {"pokeboxrs", "pokesapphire", -1, true, true},  {"pokeboxrs", "pokeruby", 1, true, false},
        {"pokeboxrs", "pokeruby", -1, false, false},    {"pokeboxrs", "pokesapphire", 0, false, false},
        {"pokeboxrs", "pokeemerald", 0, true, false},   {"pokeboxrs", "pokefirered", -1, true, false},
        {"pokecolosseum", "pokeruby", 0, true, false},  {"pokexd", "pokesapphire", -1, true, false},
    };
    for (const Box& b : boxes) {
        const std::string what = std::string(b.gc) + " " + b.gba + " " + std::to_string(b.national);
        CHECK_MSG(app::box_national_dex_warning(b.gc, b.gba, b.national, b.signed_in) == b.warned, what);
        // The plan of the GameCube game with that cartridge in port 2 tells the same.
        const app::CatalogGame* gc = shipped(games, b.gc);
        CHECK_MSG(gc != nullptr, what);
        if (!gc) continue;
        app::LaunchRequest q;
        q.mode = app::LaunchMode::GbaPort;
        q.port_game = b.gba;
        app::LaunchSettings set;
        set.signed_in = b.signed_in;
        app::LaunchSave save;
        save.national = b.national;
        const app::LaunchPlan p = app::plan_launch(*gc, q, set, save);
        CHECK_MSG((p.warning == app::LaunchWarning::BoxNationalDex) == b.warned, what);
        CHECK_MSG(p.core == "dolphin" && !p.link_port && p.cable == app::LinkCable::None, what);
        // Alone, it tells nothing.
        CHECK_MSG(app::plan_launch(*gc, {}, set, save).warning == app::LaunchWarning::None, what);
    }
    // Before a link, signed in: Blue, Silver and LeafGreen always; FireRed, Ruby, Emerald near their
    // target (or unread); nothing signed out.
    using app::CatchWarning;
    CHECK(app::catch_em_all_warning("pokeblue", 10, true) == CatchWarning::TradeBlocks);
    CHECK(app::catch_em_all_warning("pokeleafgreen", -1, true) == CatchWarning::TradeBlocks);
    CHECK(app::catch_em_all_warning("pokefirered", 165, true) == CatchWarning::NotCounted);
    CHECK(app::catch_em_all_warning("pokefirered", 164, true) == CatchWarning::None);
    CHECK(app::catch_em_all_warning("pokeemerald", -1, true) == CatchWarning::NotCounted);
    CHECK(app::catch_em_all_warning("pokered", 150, true) == CatchWarning::None);
    CHECK(app::catch_em_all_warning("pokeblue", 10, false) == CatchWarning::None);
    // The plan on the cable tells the same, signed in, for the game on its own cable; alone, nothing.
    struct Catch {
        const char* id;
        int owned;
        bool signed_in;
        app::LaunchWarning warned;
    };
    using W = app::LaunchWarning;
    const Catch catches[] = {
        {"pokeblue", 10, true, W::CatchTradeBlocks},   {"pokesilver", -1, true, W::CatchTradeBlocks},
        {"pokeleafgreen", 0, true, W::CatchTradeBlocks}, {"pokefirered", 165, true, W::CatchNotCounted},
        {"pokefirered", 164, true, W::None},             {"pokeruby", -1, true, W::CatchNotCounted},
        {"pokeemerald", 207, true, W::CatchNotCounted},  {"pokered", 150, true, W::None},
        {"pokecrystal", -1, true, W::None},              {"pokeblue", 10, false, W::None},
        {"pokeemerald", -1, false, W::None},
    };
    for (const Catch& c : catches) {
        const app::CatalogGame* g = shipped(games, c.id);
        CHECK_MSG(g != nullptr, c.id);
        if (!g) continue;
        app::LaunchSettings set;
        set.signed_in = c.signed_in;
        set.sgb_allowed = true;
        app::LaunchSave save;
        save.owned = c.owned;
        app::LaunchRequest q;
        q.mode = app::link_mode(g->cable);
        if (g->cable == app::LinkCable::GameBoyAdvance) q.role = NetplayRole::Client;
        CHECK_MSG(app::plan_launch(*g, q, set, save).warning == c.warned, c.id);
        CHECK_MSG(app::plan_launch(*g, {}, set, save).warning == W::None, c.id);
    }
    // Red and Blue on mGBA restart onto Gambatte for a cable; Yellow and Gen 2 never restart.
    app::CableSide red, gold;
    red.game = 1, red.id = "pokered", red.live = true, red.super_game_boy = true, red.cable_possible = true;
    gold.game = 2, gold.id = "pokegold", gold.live = true, gold.has_port = true;
    const app::RelinkPlan p = app::plan_relink(red, gold);
    CHECK(!p.refused && p.restart == std::vector<uint64_t>{1});
    // The link families: Game Boy with Game Boy, Game Boy Advance with Game Boy Advance.
    CHECK(app::same_link_family("pokered", "pokecrystal") && app::same_link_family("pokeyellow", "pokegold"));
    CHECK(app::same_link_family("pokeruby", "pokeleafgreen") && !app::same_link_family("pokered", "pokeruby"));
    CHECK(!app::same_link_family("pokered", "pokestadium") && !app::same_link_family("pokeboxrs", "pokeruby"));
    CHECK(!app::same_link_family("pokestadium", "pokestadium2") && !app::same_link_family("", ""));
}

// The catalogue's cables are the lists the app had before: the Game Boy cable for Red, Blue,
// Yellow, Gold, Silver and Crystal, the Game Boy Advance cable for the five Gen 3 games, none for
// the others; every Game Boy game with a cable in one group, every Game Boy Advance game in another.
inline void test_catalogue_cables() {
    g_test = "catalogue cables";
    const auto games = app::parse_games_json(platform::read_text(games_json_path), nullptr);
    const std::vector<std::string> gb = {"pokered", "pokeblue", "pokeyellow", "pokegold", "pokesilver", "pokecrystal", "poketcg", "poketcg2"};
    const std::vector<std::string> gba = {"pokeruby", "pokesapphire", "pokeemerald", "pokefirered", "pokeleafgreen"};
    auto in = [](const std::vector<std::string>& v, const std::string& id) { return std::find(v.begin(), v.end(), id) != v.end(); };
    CHECK(games.size() == 35);
    for (const app::CatalogGame& g : games) {
        const app::LinkCable want = in(gb, g.id) ? app::LinkCable::GameBoy : in(gba, g.id) ? app::LinkCable::GameBoyAdvance : app::LinkCable::None;
        CHECK_MSG(g.cable == want, g.id);
        CHECK_MSG(app::link_cable_of(g.id) == want, g.id);
        CHECK_MSG(app::runtime_link_game(g.id) == in(gb, g.id) && app::gen3_link_game(g.id) == in(gba, g.id), g.id);
        // The trading card games link only with their own: TCG with TCG, TCG 2 with TCG 2.
        const std::string group = g.id == "poketcg" || g.id == "poketcg2"     ? g.id
                                  : want == app::LinkCable::GameBoy        ? "gb"
                                  : want == app::LinkCable::GameBoyAdvance ? "gba"
                                                                           : "";
        CHECK_MSG(g.cable_group == group, g.id);
        // The Super Game Boy: the catalogue's flag and the Red and Blue rule agree for every shipped game.
        CHECK_MSG(g.super_game_boy == app::super_game_boy_game(g.id), g.id);
    }
    for (const std::string& a : gb)
        for (const std::string& b : gba) CHECK_MSG(!app::same_link_family(a, b) && !app::same_link_family(b, a), a + " " + b);

    // A cable that does not fit the system, an unknown cable or a bad group: the game stays, with no
    // cable and a note. A group of its own links only with that group.
    const auto read = app::read_catalogue(
        std::string("{\"games\": [") + definition_entry("pokeone", "\"cable\": \"gb\"") + ", " +
            definition_entry("poketwo", "\"cable\": \"gb\"") + ", " +
            definition_entry("pokecards", "\"cable\": \"gb\", \"cableGroup\": \"cards\"") + ", " +
            definition_entry("pokecards2", "\"cable\": \"gb\", \"cableGroup\": \"cards\"") + ", " +
            definition_entry("pokewrong", "\"cable\": \"gba\"") + ", " +
            definition_entry("pokeodd", "\"cable\": \"infrared\"") + ", " +
            definition_entry("pokebadgroup", "\"cable\": \"gb\", \"cableGroup\": \"Bad Group\"") + ", " +
            definition_entry("pokeadvance", "\"cable\": \"gba\"", "", "\"system\": \"gba\", \"core\": \"mgba\"", "\"save\": \"battery\"") + ", " +
            definition_entry("pokenumber", "\"cable\": 1") + ", " +
            definition_entry("pokegrouponly", "\"cableGroup\": \"cards\"") +
            "]}",
        nullptr);
    CHECK(read.games.size() == 10 && read.left_out.empty());
    auto cable_of = [&](const std::string& id) {
        for (const app::CatalogGame& g : read.games)
            if (g.id == id) return g.cable;
        return app::LinkCable::None;
    };
    auto noted = [&](const std::string& id) {
        for (const app::LeftOutGame& n : read.notes)
            if (n.id == id) return true;
        return false;
    };
    CHECK(cable_of("pokeone") == app::LinkCable::GameBoy && cable_of("pokecards") == app::LinkCable::GameBoy);
    CHECK(cable_of("pokeadvance") == app::LinkCable::GameBoyAdvance);
    CHECK(cable_of("pokewrong") == app::LinkCable::None && noted("pokewrong"));
    CHECK(cable_of("pokeodd") == app::LinkCable::None && noted("pokeodd"));
    CHECK(cable_of("pokebadgroup") == app::LinkCable::None && noted("pokebadgroup"));
    CHECK(!noted("pokeone") && !noted("pokecards") && !noted("pokeadvance"));
    // A cable that is no name, and a group without a cable: none, with a note.
    CHECK(cable_of("pokenumber") == app::LinkCable::None && noted("pokenumber"));
    CHECK(cable_of("pokegrouponly") == app::LinkCable::None && noted("pokegrouponly"));
    {
        const GameDefinitionsFor these(read.games);
        CHECK(app::same_link_family("pokeone", "poketwo") && app::same_link_family("pokecards", "pokecards2"));
        CHECK(!app::same_link_family("pokeone", "pokecards") && !app::same_link_family("pokecards", "pokeadvance"));
        CHECK(!app::same_link_family("pokeone", "pokewrong") && !app::linkable({1, "pokeodd", true}));
        CHECK(app::runtime_link_game("pokecards") && app::gen3_link_game("pokeadvance") && !app::gen3_link_game("pokewrong"));
        // A cart of one group never starts connected to a game of another.
        const app::LinkGame focused{7, "pokeone", true};
        CHECK(app::start_connected_refusal("poketwo", &focused, {}, false) == app::LinkRefusal::None);
        CHECK(app::start_connected_refusal("pokecards", &focused, {}, false) == app::LinkRefusal::OtherFamily);
        // Its plan: a port on Gambatte, and no Super Game Boy (not Red or Blue).
        for (const app::CatalogGame& g : read.games)
            if (g.id == "pokecards") {
                app::LaunchSettings set;
                set.sgb_allowed = true;
                const app::LaunchPlan p = app::plan_launch(g, {}, set);
                CHECK(p.core == "gambatte" && p.link_port && !p.super_game_boy && p.cable == app::LinkCable::GameBoy);
            }
    }
    // Back to the shipped games.
    CHECK(app::runtime_link_game("pokered") && !app::runtime_link_game("pokeone"));
}

// The dialogs and the starts agree. Who restarts for the Game Boy cable (plan_relink, and whether
// a cart started connected asks first) is exactly the game whose plan on the cable left the Super
// Game Boy for it; the Game Boy Advance start plan's roles are the plans' parts on gpSP; and a
// start, which reads no save, differs from the dialog's plan only in its warning.
inline void test_confirmation_and_start_agree() {
    g_test = "confirmation and start agree";
    const auto games = app::parse_games_json(platform::read_text(games_json_path), nullptr);
    CHECK(games.size() == 35);
    app::CableSide yellow; // a partner on Gambatte with its port
    yellow.game = 99, yellow.id = "pokeyellow", yellow.live = true, yellow.has_port = true;
    for (bool sgb_allowed : {false, true})
        for (bool signed_in : {false, true}) {
            app::LaunchSettings set;
            set.sgb_allowed = sgb_allowed;
            set.signed_in = signed_in;
            for (const app::CatalogGame& g : games) {
                const std::string what = g.id + (sgb_allowed ? " sgb" : "") + (signed_in ? " signed in" : "");
                const app::LaunchPlan solo = app::plan_launch(g, request_of(false, kNone), set);
                const app::LaunchPlan cable = app::plan_launch(g, request_of(true, kNone), set);
                if (g.cable == app::LinkCable::GameBoy) {
                    // Running alone, as its solo plan started it.
                    app::CableSide side;
                    side.game = 1, side.id = g.id, side.live = true, side.super_game_boy = solo.super_game_boy;
                    side.has_port = solo.link_port, side.cable_possible = solo.cable_after_restart;
                    CHECK_MSG(app::can_take_cable(side), what);
                    // A partner of its own group: Yellow (Gold for Yellow itself: a game whose group does not
                    // link it with itself never joins a copy of itself), or another copy of a trading card game.
                    app::CableSide partner = yellow;
                    if (g.cable_group != "gb") partner.id = g.id;
                    else if (g.id == yellow.id) partner.id = "pokegold";
                    const app::RelinkPlan p = app::plan_relink(side, partner);
                    const bool restarts = std::find(p.restart.begin(), p.restart.end(), 1u) != p.restart.end();
                    CHECK_MSG(!p.refused && restarts == cable.from_sgb && p.plug_now == !cable.from_sgb, what);
                    CHECK_MSG(app::start_connected_asks_first(side) == cable.from_sgb, what);
                    // The restart starts it as its cable plan: on Gambatte with a port.
                    CHECK_MSG(cable.core == "gambatte" && cable.link_port && !cable.super_game_boy, what);
                }
                if (g.cable == app::LinkCable::GameBoyAdvance) {
                    // A partner running alone on mGBA under a verified block rule takes a link.
                    app::Gen3Side partner;
                    partner.game = 2, partner.id = g.id, partner.live = true, partner.commands = solo.cable_after_restart;
                    for (const app::CatalogGame& cart : games) {
                        if (cart.cable != app::LinkCable::GameBoyAdvance) continue;
                        const app::Gen3StartPlan sp = app::plan_gen3_start(cart.id, partner, true);
                        CHECK_MSG(sp.refusal == app::Gen3Refusal::None, what + " " + cart.id);
                        const app::LaunchPlan host = app::plan_launch(cart, request_of(false, sp.cart), set);
                        const app::LaunchPlan client = app::plan_launch(g, request_of(false, sp.partner), set);
                        CHECK_MSG(host.core == "gpsp" && host.netplay == NetplayRole::Host && host.on_link_core, what + " " + cart.id);
                        CHECK_MSG(client.core == "gpsp" && client.netplay == NetplayRole::Client && client.on_link_core, what);
                    }
                    // Back on mGBA after the link: its solo plan, hardcore possible again.
                    CHECK_MSG(solo.core == "mgba" && !solo.on_link_core && solo.cable_after_restart, what);
                }
                // The start reads no save; the dialog does. Only the warning may differ.
                for (const app::LaunchRequest& q : {request_of(false, kNone), request_of(true, kNone), request_of(false, kHost),
                                                    app::LaunchRequest{app::LaunchMode::GbaPort, NetplayRole::None, "pokeruby"}}) {
                    for (int owned : {-1, 0, 200}) {
                        app::LaunchSave facts;
                        facts.owned = owned;
                        facts.national = owned < 0 ? -1 : 0;
                        app::LaunchPlan asked = app::plan_launch(g, q, set, facts), started = app::plan_launch(g, q, set);
                        asked.warning = started.warning = app::LaunchWarning::None;
                        CHECK_MSG(asked == started, what);
                    }
                }
            }
        }
    // A link start with no part (its link gone before the restart): mGBA, as alone.
    if (const app::CatalogGame* ruby = shipped(games, "pokeruby")) {
        app::LaunchSettings set;
        const app::LaunchPlan gone = app::plan_launch(*ruby, app::launch_request(false, true, NetplayRole::None), set);
        CHECK(gone.core == "mgba" && !gone.on_link_core && gone.netplay == NetplayRole::None);
    }
}

} // namespace launch_plan_tests
