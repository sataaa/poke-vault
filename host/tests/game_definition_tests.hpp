// The game definitions of games.json: the ids that may never change (saves, backups and
// gamedata/<id> folders are named after them), how each shipped game plays and keeps its save,
// and the checks an entry has to pass before it reaches the shelf. Included by test_main.cpp.
#pragma once

// The ids of the shipped games. Removing or renaming one loses its saves.
static const char* const kShippedGameIds[] = {
    "pokered",      "pokeblue",     "pokeyellow",  "pokegold",     "pokesilver",   "pokecrystal",
    "pokeruby",     "pokesapphire", "pokeemerald", "pokefirered",  "pokeleafgreen", "pokestadium",
    "pokestadium2", "pokecolosseum", "pokexd",     "pokeboxrs",
    "poketcg",      "poketcg2",     "pokepinball", "pokepuzzlechallenge", "pokepinballrs", "pokemdred",
    "pokesnap",     "pokepuzzleleague", "pokechannel", "pokepartymini", "pokepinballmini", "pokepuzzlemini",
    "pokepuzzlemini2", "pokezanycards", "poketetrismini", "pokeracemini", "pokepichubros", "poketogepi",
    "pokesodateyasan",
};

// The ids kept for the games still to come (their shelf looks are already in games.json). A game
// that joins the catalogue keeps its id: it moves from here to the list above.
static const char* const kReservedGameIds[] = {
    "pokediamond",   "pokepearl",           "pokeplatinum",   "pokeheartgold",  "pokesoulsilver",
    "pokeblack",       "pokewhite",     "pokeblack2",          "pokewhite2",     "pokedash",       "pokemdblue",
    "pokeranger",      "pokemdtime",    "pokemddarkness",      "pokerangersoa",  "poketrozei",     "pokemdsky",
    "pokerangergs",    "pokeconquest",  "pokeasobikata",
};

// The ids: every shipped game is still in the catalogue under its id, every reserved id is free
// or became a game, and every shelf look belongs to one of them.
inline void test_frozen_game_ids() {
    const std::string text = platform::read_text(games_json_path);
    std::string err;
    const auto catalog = app::parse_games_json(text, &err);
    CHECK(err.empty());
    std::set<std::string> ids;
    for (const auto& g : catalog) ids.insert(g.id);
    std::set<std::string> known;
    for (const char* id : kShippedGameIds) {
        CHECK_MSG(ids.count(id), std::string("a shipped game is gone from the catalogue: ") + id);
        CHECK_MSG(known.insert(id).second, std::string("listed twice: ") + id);
    }
    CHECK(ids.size() == catalog.size()); // no id twice in the catalogue
    for (const char* id : kReservedGameIds) {
        CHECK_MSG(known.insert(id).second, std::string("listed twice: ") + id);
        CHECK_MSG(app::valid_game_id(id), id);
    }
    // A reserved id stays in the data (its look, or its game): dropping one would free it for another game.
    const auto looks = app::parse_looks(text);
    for (const char* id : kReservedGameIds) {
        bool there = ids.count(id) > 0;
        for (const auto& [lid, look] : looks) there = there || lid == id;
        CHECK_MSG(there, std::string("a reserved id is gone from games.json: ") + id);
    }
    // A catalogue game not in either list is a new game: it must be added to the shipped list.
    for (const std::string& id : ids) CHECK_MSG(known.count(id), "a game with an id not frozen yet: " + id);
    // Every look is a game's or a reserved id's: a look under any other key is a mistake in the data.
    for (const auto& [id, look] : app::parse_looks(text)) CHECK_MSG(known.count(id), "a look for an unknown id: " + id);
    for (const char* id : kShippedGameIds) {
        bool has_look = false;
        for (const auto& [lid, look] : app::parse_looks(text)) has_look = has_look || lid == id;
        CHECK_MSG(has_look, std::string("no look: ") + id);
    }
}

// How every shipped game plays and keeps its save: unchanged by the game definitions.
inline void test_shipped_game_routes() {
    struct Row {
        const char* id;
        const char* system;
        const char* core;
        const char* shelf;
        app::SaveFormat format;
        const char* ext;
        bool own_save; // in gamedata/<id>, not the saves folder
        const char* solo;   // the core it starts on alone (mGBA installed)
        const char* linked; // the core it starts on for its cable or link; none: it takes no cable
        app::LaunchWarning warned; // told before that cable or link, signed in, the save not read
        const char* work;   // the extension of its working copy in a session folder
    };
    using F = app::SaveFormat;
    using W = app::LaunchWarning;
    static const Row kRows[] = {
        {"pokered", "gb", "gambatte", "gb", F::Gen1, ".sav", false, "mgba", "gambatte", W::None, ".srm"},
        {"pokeblue", "gb", "gambatte", "gb", F::Gen1, ".sav", false, "mgba", "gambatte", W::CatchTradeBlocks, ".srm"},
        {"pokeyellow", "gb", "gambatte", "gb", F::Gen1, ".sav", false, "gambatte", "gambatte", W::None, ".srm"},
        {"pokegold", "gb", "gambatte", "gbc", F::GoldSilver, ".sav", false, "gambatte", "gambatte", W::None, ".srm"},
        {"pokesilver", "gb", "gambatte", "gbc", F::GoldSilver, ".sav", false, "gambatte", "gambatte", W::CatchTradeBlocks, ".srm"},
        {"pokecrystal", "gb", "gambatte", "gbc", F::Crystal, ".sav", false, "gambatte", "gambatte", W::None, ".srm"},
        {"pokeruby", "gba", "mgba", "gba", F::RubySapphire, ".sav", false, "mgba", "gpsp", W::CatchNotCounted, ".srm"},
        {"pokesapphire", "gba", "mgba", "gba", F::RubySapphire, ".sav", false, "mgba", "gpsp", W::None, ".srm"},
        {"pokeemerald", "gba", "mgba", "gba", F::Emerald, ".sav", false, "mgba", "gpsp", W::CatchNotCounted, ".srm"},
        {"pokefirered", "gba", "mgba", "gba", F::FireRedLeafGreen, ".sav", false, "mgba", "gpsp", W::CatchNotCounted, ".srm"},
        {"pokeleafgreen", "gba", "mgba", "gba", F::FireRedLeafGreen, ".sav", false, "mgba", "gpsp", W::CatchTradeBlocks, ".srm"},
        {"pokestadium", "n64", "mupen64plus_next", "n64", F::Stadium, ".sav", true, "mupen64plus_next", nullptr, W::None, ".srm"},
        {"pokestadium2", "n64", "mupen64plus_next", "n64", F::Stadium, ".sav", true, "mupen64plus_next", nullptr, W::None, ".srm"},
        {"pokecolosseum", "gc", "dolphin", "gc", F::GameCube, ".gci", true, "dolphin", nullptr, W::None, ".gci"},
        {"pokexd", "gc", "dolphin", "gc", F::GameCube, ".gci", true, "dolphin", nullptr, W::None, ".gci"},
        {"pokeboxrs", "gc", "dolphin", "gc", F::GameCube, ".gci", true, "dolphin", nullptr, W::None, ".gci"},
        {"poketcg", "gb", "gambatte", "gbc", F::Battery, ".sav", false, "gambatte", "gambatte", W::None, ".srm"},
        {"poketcg2", "gb", "gambatte", "gbc", F::Battery, ".sav", false, "gambatte", "gambatte", W::None, ".srm"},
        {"pokepinball", "gb", "gambatte", "gbc", F::Battery, ".sav", false, "gambatte", nullptr, W::None, ".srm"},
        {"pokepuzzlechallenge", "gb", "gambatte", "gbc", F::Battery, ".sav", false, "gambatte", nullptr, W::None, ".srm"},
        {"pokepinballrs", "gba", "mgba", "gba", F::Battery, ".sav", false, "mgba", nullptr, W::None, ".srm"},
        {"pokemdred", "gba", "mgba", "gba", F::Battery, ".sav", false, "mgba", nullptr, W::None, ".srm"},
        {"pokesnap", "n64", "mupen64plus_next", "n64", F::Stadium, ".sav", true, "mupen64plus_next", nullptr, W::None, ".srm"},
        {"pokepuzzleleague", "n64", "mupen64plus_next", "n64", F::Stadium, ".sav", true, "mupen64plus_next", nullptr, W::None, ".srm"},
        {"pokechannel", "gc", "dolphin", "gc", F::GameCube, ".gci", true, "dolphin", nullptr, W::None, ".gci"},
        {"pokepartymini", "mini", "pokemini", "mini", F::Battery, ".sav", false, "pokemini", nullptr, W::None, ".eep"},
        {"pokepinballmini", "mini", "pokemini", "mini", F::Battery, ".sav", false, "pokemini", nullptr, W::None, ".eep"},
        {"pokepuzzlemini", "mini", "pokemini", "mini", F::Battery, ".sav", false, "pokemini", nullptr, W::None, ".eep"},
        {"pokepuzzlemini2", "mini", "pokemini", "mini", F::Battery, ".sav", false, "pokemini", nullptr, W::None, ".eep"},
        {"pokezanycards", "mini", "pokemini", "mini", F::Battery, ".sav", false, "pokemini", nullptr, W::None, ".eep"},
        {"poketetrismini", "mini", "pokemini", "mini", F::Battery, ".sav", false, "pokemini", nullptr, W::None, ".eep"},
        {"pokeracemini", "mini", "pokemini", "mini", F::Battery, ".sav", false, "pokemini", nullptr, W::None, ".eep"},
        {"pokepichubros", "mini", "pokemini", "mini", F::Battery, ".sav", false, "pokemini", nullptr, W::None, ".eep"},
        {"poketogepi", "mini", "pokemini", "mini", F::Battery, ".sav", false, "pokemini", nullptr, W::None, ".eep"},
        {"pokesodateyasan", "mini", "pokemini", "mini", F::Battery, ".sav", false, "pokemini", nullptr, W::None, ".eep"},
        {"pokediamond", "nds", "melondsds", "nds", F::Battery, ".sav", false, "melondsds", nullptr, W::None, ".srm"},
        {"pokepearl", "nds", "melondsds", "nds", F::Battery, ".sav", false, "melondsds", nullptr, W::None, ".srm"},
        {"pokeplatinum", "nds", "melondsds", "nds", F::Battery, ".sav", false, "melondsds", nullptr, W::None, ".srm"},
        {"pokeheartgold", "nds", "melondsds", "nds", F::Battery, ".sav", false, "melondsds", nullptr, W::None, ".srm"},
        {"pokesoulsilver", "nds", "melondsds", "nds", F::Battery, ".sav", false, "melondsds", nullptr, W::None, ".srm"},
        {"pokeblack", "nds", "melondsds", "nds", F::Battery, ".sav", false, "melondsds", nullptr, W::None, ".srm"},
        {"pokewhite", "nds", "melondsds", "nds", F::Battery, ".sav", false, "melondsds", nullptr, W::None, ".srm"},
        {"pokeblack2", "nds", "melondsds", "nds", F::Battery, ".sav", false, "melondsds", nullptr, W::None, ".srm"},
        {"pokewhite2", "nds", "melondsds", "nds", F::Battery, ".sav", false, "melondsds", nullptr, W::None, ".srm"},
        {"pokeranger", "nds", "melondsds", "nds", F::Battery, ".sav", false, "melondsds", nullptr, W::None, ".srm"},
        {"pokerangersoa", "nds", "melondsds", "nds", F::Battery, ".sav", false, "melondsds", nullptr, W::None, ".srm"},
        {"pokerangergs", "nds", "melondsds", "nds", F::Battery, ".sav", false, "melondsds", nullptr, W::None, ".srm"},
        {"pokemdblue", "nds", "melondsds", "nds", F::Battery, ".sav", false, "melondsds", nullptr, W::None, ".srm"},
        {"pokemdtime", "nds", "melondsds", "nds", F::Battery, ".sav", false, "melondsds", nullptr, W::None, ".srm"},
        {"pokemddarkness", "nds", "melondsds", "nds", F::Battery, ".sav", false, "melondsds", nullptr, W::None, ".srm"},
        {"pokemdsky", "nds", "melondsds", "nds", F::Battery, ".sav", false, "melondsds", nullptr, W::None, ".srm"},
        {"pokedash", "nds", "melondsds", "nds", F::Battery, ".sav", false, "melondsds", nullptr, W::None, ".srm"},
        {"poketrozei", "nds", "melondsds", "nds", F::Battery, ".sav", false, "melondsds", nullptr, W::None, ".srm"},
        {"pokeconquest", "nds", "melondsds", "nds", F::Battery, ".sav", false, "melondsds", nullptr, W::None, ".srm"},
        {"pokeasobikata", "nds", "melondsds", "nds", F::Battery, ".sav", false, "melondsds", nullptr, W::None, ".srm"},
    };
    std::string err;
    const auto catalog = app::parse_games_json(platform::read_text(games_json_path), &err);
    CHECK(err.empty() && catalog.size() == std::size(kRows));
    const fs::path dir = fresh_dir("shipped-routes");
    app::SaveLibrary lib(app::DataPaths{dir});
    lib.load(&err);
    std::vector<app::InstalledGame> carts;
    for (const auto& g : catalog) carts.push_back(app::InstalledGame{.game = g});
    lib.set_installed(carts);
    for (const Row& r : kRows) {
        const app::CatalogGame* g = nullptr;
        for (const auto& c : catalog)
            if (c.id == r.id) g = &c;
        CHECK_MSG(g != nullptr, r.id);
        if (!g) continue;
        CHECK_MSG(g->platform == r.system && g->core == r.core && app::shelf_of(*g) == r.shelf, r.id);
        CHECK_MSG(app::format_for_game(r.id) == r.format, r.id);
        CHECK_MSG(app::has_session_layout(r.id), r.id);
        CHECK_MSG(app::has_own_save(r.id) == r.own_save, r.id);
        CHECK_MSG(app::play_route(g->platform, g->core, app::has_session_layout(r.id), true) == app::PlayRoute::Runtime, r.id);
        CHECK_MSG(app::play_route(g->platform, g->core, app::has_session_layout(r.id), false) == app::PlayRoute::None, r.id);
        // The cartridge's first save: named after the game, in its folder, with its extension.
        const std::string save = lib.cartridge_save(r.id);
        CHECK_MSG(save == r.id, r.id);
        const auto rec = lib.record(save);
        CHECK_MSG(rec && rec->file == std::string(r.id) + r.ext, r.id);
        const fs::path where = lib.canonical_path(save).parent_path();
        CHECK_MSG(where == (r.own_save ? dir / "gamedata" / r.id : dir / "saves"), r.id);
        // Red and Blue only may start as a Super Game Boy; the cable keeps them on Gambatte.
        CHECK_MSG(g->super_game_boy == (std::string(r.id) == "pokered" || std::string(r.id) == "pokeblue"), r.id);
        // Alone, then on its cable or link: the core, and what a signed-in player is told first.
        app::LaunchSettings set;
        set.sgb_allowed = true;
        set.signed_in = true;
        const app::LaunchPlan solo = app::plan_launch(*g, {}, set);
        CHECK_MSG(solo.core == r.solo && solo.warning == W::None, r.id);
        CHECK_MSG((g->cable != app::LinkCable::None) == (r.linked != nullptr), r.id);
        if (r.linked) {
            app::LaunchRequest q;
            q.mode = app::link_mode(g->cable);
            if (g->cable == app::LinkCable::GameBoyAdvance) q.role = app::NetplayRole::Client;
            const app::LaunchPlan linked = app::plan_launch(*g, q, set);
            CHECK_MSG(linked.core == r.linked && linked.warning == r.warned, r.id);
        }
        // Its working copy in a session folder (a made-up content name in a temporary root): the
        // game runtime's save file, or the GameCube memory card file in Dolphin's own folders.
        const fs::path session = dir / "session" / r.id;
        const fs::path work = std::string(r.core) == "dolphin"
                                  ? app::dolphin::memcard_dir(session / "User") / (std::string(r.id) + ".gci")
                                  : app::session_save_file(session, fs::path("content.bin"), solo.core);
        CHECK_MSG(work.extension() == r.work, r.id);
        CHECK_MSG(work.parent_path() == (std::string(r.core) == "dolphin" ? session / "User" / "GC" / "memcard" : session / "saves"), r.id);
    }
    // The cartridges each port takes: Stadium the Gen 1 games, Stadium 2 the Gen 1 and 2 games, the
    // GameCube games but Channel the five Game Boy Advance games.
    for (const auto& g : catalog) {
        if (g.id == "pokestadium") CHECK(g.transfer_pak_games == (std::vector<std::string>{"pokered", "pokeblue", "pokeyellow"}));
        if (g.id == "pokestadium2") CHECK(g.transfer_pak_games.size() == 6);
        if (g.gamecube() && g.id != "pokechannel")
            CHECK_MSG(g.gba_port_games == (std::vector<std::string>{"pokeruby", "pokesapphire", "pokeemerald", "pokefirered", "pokeleafgreen"}), g.id);
    }
}

// Sets the games of the process (their save layouts and cables) for one test, and the shipped ones
// back after it; the test runner restores them after every test as well.
struct GameDefinitionsFor {
    explicit GameDefinitionsFor(const std::vector<app::CatalogGame>& games) { app::use_game_definitions(games); }
    ~GameDefinitionsFor() { app::use_game_definitions(app::parse_games_json(platform::read_text(games_json_path), nullptr)); }
};

// One games.json entry for the checks: a Game Boy game on Gambatte with a plain save and one dump.
static std::string definition_entry(const std::string& id, const std::string& extra = "", const std::string& sha1 = "",
                                    const std::string& system = "\"system\": \"gb\", \"core\": \"gambatte\"",
                                    const std::string& save = "\"save\": \"battery\"") {
    std::string hash = sha1;
    if (hash.empty()) hash = platform::sha1_hex((const uint8_t*)id.data(), id.size());
    std::string e = "{\"id\": \"" + id + "\", \"title\": \"Pok\xC3\xA9mon " + id + "\"";
    if (!system.empty()) e += ", " + system;
    if (!save.empty()) e += ", " + save;
    if (!extra.empty()) e += ", " + extra;
    return e + ", \"accepted\": [{\"romSize\": 1048576, \"romSha1\": \"" + hash + "\"}]}";
}

// Every entry is checked before it reaches the shelf: the bad ones are left out with their reason,
// and get no save.
inline void test_game_definition_checks() {
    // The registered layouts: each but "none" is a save format; a key that is no layout is none.
    for (const std::string& key : app::save_layouts())
        CHECK_MSG((app::layout_format(key) == app::SaveFormat::Unknown) == (key == "none"), key);
    CHECK(app::layout_format("gen9") == app::SaveFormat::Unknown && !app::known_save_layout("gen9"));
    CHECK(app::layout_format("battery") == app::SaveFormat::Battery);
    // The runtimes: one row per system and its core.
    CHECK(app::supported_runtimes().size() == 6);
    CHECK(app::supported_runtime("gb", "gambatte") && app::supported_runtime("gba", "mgba") &&
          app::supported_runtime("n64", "mupen64plus_next") && app::supported_runtime("gc", "dolphin") &&
          app::supported_runtime("mini", "pokemini"));
    CHECK(!app::supported_runtime("gb", "mgba") && !app::supported_runtime("gbc", "gambatte") && !app::supported_runtime("mini", "gambatte") &&
          !app::supported_runtime("nds", "melonds"));
    CHECK(app::layout_format("n64flash") == app::SaveFormat::Stadium);
    // The ids: lower-case letters and digits, at most 24 (the hyphen is the saves' "<id>-<n>").
    CHECK(app::valid_game_id("pokered") && app::valid_game_id("pokeblack2") && app::valid_game_id(std::string(24, 'a')));
    CHECK(!app::valid_game_id("") && !app::valid_game_id("poke-red") && !app::valid_game_id("PokeRed") &&
          !app::valid_game_id("poke_red") && !app::valid_game_id(std::string(25, 'a')));

    const std::string shared = std::string(40, 'a');
    const std::string text = std::string("{\"games\": [") +
        definition_entry("pokeplain") + ", " +
        definition_entry("pokeplain") + ", " +                                                      // the same id again
        definition_entry("pokewii", "", "", "\"system\": \"wii\", \"core\": \"dolphin\"") + ", " +  // unknown system
        definition_entry("pokemgb", "", "", "\"system\": \"gb\", \"core\": \"mgba\"") + ", " +      // no such pair
        definition_entry("pokenosystem", "", "", "\"core\": \"gambatte\"") + ", " +                 // no system: no Game Boy by default
        definition_entry("pokegen9", "", "", "\"system\": \"gb\", \"core\": \"gambatte\"", "\"save\": \"gen9\"") + ", " +
        definition_entry("pokenosave", "", "", "\"system\": \"gb\", \"core\": \"gambatte\"", "") + ", " +
        definition_entry("poke-hyphen") + ", " +
        definition_entry("PokeUpper") + ", " +
        definition_entry(std::string(25, 'p')) + ", " +
        definition_entry("pokefirst", "", shared) + ", " +
        definition_entry("pokesecond", "", shared) + ", " +                                         // the same dump
        definition_entry("pokeport", "\"transferPakGames\": [\"pokeplain\", \"pokemissing\"]", "", "\"system\": \"n64\", \"core\": \"mupen64plus_next\"", "\"save\": \"stadium\"") + ", " +
        definition_entry("pokegc", "\"gbaPortGames\": [\"pokesecond\"]", "", "\"system\": \"gc\", \"core\": \"dolphin\"", "\"save\": \"gamecube\"") + ", " +
        "{\"title\": \"no id\", \"system\": \"gb\", \"core\": \"gambatte\", \"save\": \"battery\", \"accepted\": [{\"romSize\": 1, \"romSha1\": \"" + std::string(40, 'b') + "\"}]}, " +
        "{\"id\": \"pokenodump\", \"system\": \"gb\", \"core\": \"gambatte\", \"save\": \"battery\", \"accepted\": []}, " +
        "{\"id\": \"pokedisc1\", \"system\": \"gc\", \"core\": \"dolphin\", \"save\": \"gamecube\", \"discs\": [{\"discId\": \"GXXE01\", \"revision\": 0}]}, " +
        "{\"id\": \"pokedisc2\", \"system\": \"gc\", \"core\": \"dolphin\", \"save\": \"gamecube\", \"discs\": [{\"discId\": \"GXXE01\"}]}, " +
        "{\"id\": \"pokedisc3\", \"system\": \"gc\", \"core\": \"dolphin\", \"save\": \"gamecube\", \"discs\": [{\"discId\": \"GXXE01\", \"revision\": 1}]}, " +
        // A game kept on the shelf, never played: a made-up shelf's game of a console still to come.
        definition_entry("pokeshelfonly", "\"console\": \"mini\"", "", "\"system\": \"gb\", \"core\": \"gambatte\"", "\"save\": \"none\"") + ", " +
        definition_entry("pokeodd", "\"console\": \"vb\"") + ", " +
        definition_entry("pokewii") + ", " +                                                         // the earlier one failed: this one counts
        definition_entry("pokebadhash", "", "not-a-hash") + ", " +
        "{\"id\": \"pokebaddisc\", \"system\": \"gc\", \"core\": \"dolphin\", \"save\": \"gamecube\", \"discs\": [{\"label\": \"Box\", \"discId\": \"GXX\"}]}" +
        "], \"consoles\": [{\"id\": \"gb\", \"form\": \"gb\"}, {\"id\": \"mini\", \"form\": \"mini\"}, {\"id\": \"n64\", \"form\": \"n64\"}, {\"id\": \"gc\", \"form\": \"disc\"}]}";
    std::string err;
    const app::CatalogueRead read = app::read_catalogue(text, &err);
    CHECK(err.empty());
    std::vector<std::string> kept;
    for (const auto& g : read.games) kept.push_back(g.id);
    CHECK_MSG(kept == (std::vector<std::string>{"pokeplain", "pokefirst", "pokeport", "pokegc", "pokedisc1", "pokedisc3", "pokeshelfonly",
                                                "pokeodd", "pokewii"}),
              [&] { std::string s; for (const auto& k : kept) s += k + " "; return s; }());
    auto reason = [&](const std::string& id) {
        for (const auto& l : read.left_out)
            if (l.id == id) return l.reason;
        return std::string();
    };
    CHECK_MSG(reason("pokeplain") == "an earlier entry has the same id", reason("pokeplain"));
    CHECK_MSG(reason("pokewii").find("system 'wii'") != std::string::npos, reason("pokewii"));
    CHECK_MSG(reason("pokemgb").find("core 'mgba'") != std::string::npos, reason("pokemgb"));
    CHECK_MSG(reason("pokenosystem") == "it has no system", reason("pokenosystem"));
    CHECK_MSG(reason("pokegen9").find("save layout 'gen9' is unknown") != std::string::npos, reason("pokegen9"));
    CHECK_MSG(reason("pokenosave") == "it has no save layout", reason("pokenosave"));
    for (const std::string& id : std::vector<std::string>{"poke-hyphen", "PokeUpper", std::string(25, 'p')})
        CHECK_MSG(reason(id).find("lower-case letters and digits") != std::string::npos, id);
    CHECK_MSG(reason("pokesecond").find("already pokefirst's") != std::string::npos, reason("pokesecond"));
    // A port naming a game that is missing or was left out drops it; the game with the port stays.
    auto port_of = [&](const std::string& id) {
        for (const auto& g : read.games)
            if (g.id == id) return g.gba_port_games.empty() ? g.transfer_pak_games : g.gba_port_games;
        return std::vector<std::string>{"?"};
    };
    CHECK(port_of("pokeport") == (std::vector<std::string>{"pokeplain"}) && port_of("pokegc").empty());
    CHECK(reason("pokeport").empty() && reason("pokegc").empty());
    CHECK_MSG(reason("pokebadhash").find("no valid SHA-1") != std::string::npos, reason("pokebadhash"));
    CHECK_MSG(reason("pokebaddisc").find("no valid disc ID") != std::string::npos, reason("pokebaddisc"));
    CHECK_MSG(reason("#15") == "it has no id", reason("#15"));
    CHECK_MSG(reason("pokenodump") == "it accepts no dump and no disc", reason("pokenodump"));
    CHECK_MSG(reason("pokedisc2").find("already pokedisc1's") != std::string::npos, reason("pokedisc2")); // any revision
    CHECK(read.left_out.size() == 15);
    // Notes: the ports' games dropped, a console the shelf has no board for (kept).
    CHECK(read.notes.size() == 3);
    auto note = [&](const std::string& id) {
        for (const auto& l : read.notes)
            if (l.id == id) return l.reason;
        return std::string();
    };
    CHECK_MSG(note("pokeport").find("'pokemissing'") != std::string::npos, note("pokeport"));
    CHECK_MSG(note("pokegc").find("'pokesecond'") != std::string::npos, note("pokegc"));
    CHECK_MSG(note("pokeodd").find("'vb'") != std::string::npos, note("pokeodd"));
    CHECK(app::parse_games_json(text, nullptr).size() == read.games.size());

    // Only the checked games reach the library: none of the others gets a save, even when a cartridge
    // of it is handed over.
    const GameDefinitionsFor these(read.games);
    const fs::path dir = fresh_dir("definition-checks");
    app::SaveLibrary lib(app::DataPaths{dir});
    lib.load(&err);
    std::vector<app::InstalledGame> carts;
    for (const auto& g : read.games) carts.push_back(app::InstalledGame{.game = g});
    for (const char* id : {"pokemgb", "pokegen9", "pokesecond", "pokebadhash"}) carts.push_back(fake_game(id));
    lib.set_installed(carts);
    for (const char* id : {"pokemgb", "pokegen9", "pokesecond", "pokebadhash", "pokeshelfonly"}) {
        CHECK_MSG(lib.cartridge_save(id).empty() && !lib.record(id), id);
        CHECK_MSG(app::format_for_game(id) == app::SaveFormat::Unknown && !app::has_session_layout(id), id);
    }
    // The game kept on the shelf only does not play.
    CHECK(app::play_route("gb", "gambatte", app::has_session_layout("pokeshelfonly"), true) == app::PlayRoute::None);
    CHECK(lib.cartridge_save("pokeplain") == "pokeplain" && lib.cartridge_save("pokedisc1") == "pokedisc1");
    CHECK(lib.record("pokedisc1")->file == "pokedisc1.gci");
}

// A supported game with no link and no Pokédex starts on the plain battery layout: its save, of any
// size, is stored and comes back with the same bytes.
inline void test_plain_battery_save() {
    const auto read = app::read_catalogue(std::string("{\"games\": [") + definition_entry("pokeplain") + "]}", nullptr);
    CHECK(read.games.size() == 1 && read.left_out.empty());
    if (read.games.size() != 1) return;
    const GameDefinitionsFor these(read.games);
    const app::CatalogGame& game = read.games[0];
    CHECK(game.save_layout == "battery" && app::format_for_game("pokeplain") == app::SaveFormat::Battery);
    CHECK(app::has_session_layout("pokeplain") && !app::has_own_save("pokeplain"));
    CHECK(app::play_route(game.platform, game.core, app::has_session_layout(game.id), true) == app::PlayRoute::Runtime);
    CHECK(!app::runtime_link_game("pokeplain")); // no cable
    const app::DataPaths paths{fresh_dir("plain-battery")};
    std::string err;
    app::SaveLibrary lib(paths);
    lib.load(&err);
    lib.set_installed({app::InstalledGame{.game = game}});
    const std::string sid = lib.cartridge_save("pokeplain");
    CHECK(sid == "pokeplain" && lib.canonical_path(sid) == paths.saves() / "pokeplain.sav");
    // A size no Game Boy save has, with bytes no checksum makes sense of.
    std::string bytes;
    for (int i = 0; i < 8192 + 3; i++) bytes += (char)(i * 37 + 11);
    const fs::path working = paths.sessions() / "pokeplain-1" / "saves" / "pokeplain.srm";
    {
        app::SessionSaves session(lib, "pokeplain-1", {app::SaveUse{sid, working, 0}});
        CHECK(session.open() == app::SessionSaves::Open::Ok);
        CHECK(!fs::exists(working)); // no save yet: the game starts fresh
        write_file(working, bytes);
        CHECK(session.changed());
        const app::CommitResult r = session.commit();
        CHECK_MSG(r.ok, r.error);
        session.close();
    }
    CHECK(platform::read_text(lib.canonical_path(sid)) == bytes);
    CHECK(lib.has_save_data(sid));
    // Reopened (in a new library, as at the next start): the working copy is the same bytes, and a
    // session that changed nothing stores the same bytes again.
    app::SaveLibrary again(paths);
    again.load(&err);
    again.set_installed({app::InstalledGame{.game = game}});
    CHECK(again.cartridge_save("pokeplain") == sid);
    {
        app::SessionSaves session(again, "pokeplain-2", {app::SaveUse{sid, working, 0}});
        CHECK(session.open() == app::SessionSaves::Open::Ok);
        CHECK(platform::read_text(working) == bytes);
        CHECK(!session.changed());
        CHECK(session.commit().ok);
        session.close();
    }
    CHECK(platform::read_text(again.canonical_path(sid)) == bytes);
}

// Saves of games the catalogue does not have (games.json unreadable, or their entry left out) stay
// as they are: their records and files are kept, and come back as before with the game.
inline void test_saves_of_undefined_games_stay() {
    namespace n64 = app::n64;
    const app::DataPaths paths{fresh_dir("undefined-games")};
    std::string err;
    std::map<std::string, std::vector<uint8_t>> bytes;
    std::map<std::string, fs::path> where;
    {
        app::SaveLibrary lib(paths);
        lib.load(&err);
        lib.set_installed({fake_game("pokestadium"), fake_game("pokecolosseum"), fake_game("pokegold")});
        for (const char* id : {"pokestadium", "pokecolosseum", "pokegold"}) {
            std::vector<uint8_t> b(std::string(id) == "pokecolosseum" ? 64 + 0x2000 : std::string(id) == "pokestadium" ? n64::kFlashSize : 0x8000 + 48);
            for (size_t i = 0; i < b.size(); i++) b[i] = (uint8_t)(i * 7 + id[4]);
            write_bytes(lib.canonical_path(id), b);
            bytes[id] = b;
            where[id] = lib.canonical_path(id);
        }
    }
    const std::string library_before = platform::read_text(paths.library());
    {
        const GameDefinitionsFor none(std::vector<app::CatalogGame>{});
        app::SaveLibrary lib(paths);
        CHECK(lib.load(&err).empty()); // nothing set aside
        for (const char* id : {"pokestadium", "pokecolosseum", "pokegold"}) {
            CHECK_MSG(lib.record(id) && lib.record(id)->game_id == id, id);
            CHECK_MSG(platform::read_bytes(where[id]) == bytes[id], id);
        }
        // No shelf for them now: nothing is written for them.
        lib.set_installed({});
        for (const char* id : {"pokestadium", "pokecolosseum", "pokegold"}) {
            CHECK_MSG(lib.record(id).has_value(), id);
            CHECK_MSG(platform::read_bytes(where[id]) == bytes[id], id);
            // Still where they are, by the layout their record keeps.
            CHECK_MSG(!lib.record(id)->layout.empty() && lib.canonical_path(id) == where[id], id);
        }
        CHECK(lib.record("pokestadium")->layout == "stadium" && lib.record("pokecolosseum")->layout == "gamecube");
        CHECK(platform::read_text(paths.library()).find("\"layout\": \"stadium\"") != std::string::npos);
        // Every edit is refused with the reason; the saves stay listed and untouched.
        const fs::path out = paths.root / "out.bin";
        for (const char* id : {"pokestadium", "pokecolosseum", "pokegold"}) {
            std::string why;
            CHECK_MSG(lib.export_save(id, out, &why) == app::SaveEdit::WrongGame && why.find("not in the catalogue") != std::string::npos, id);
            why.clear();
            CHECK_MSG(lib.delete_save(id, &why) == app::SaveEdit::WrongGame && why.find("not in the catalogue") != std::string::npos, id);
            CHECK_MSG(lib.create_save(id, nullptr, &why) == app::SaveEdit::WrongGame, id);
            CHECK_MSG(lib.import_save(id, where["pokegold"], nullptr, &why) == app::SaveEdit::WrongGame, id);
            CHECK_MSG(lib.restore_backup(id, where[id], &why) == app::SaveEdit::WrongGame, id);
            CHECK_MSG(lib.record(id) && !lib.record(id)->deleted && platform::read_bytes(where[id]) == bytes[id], id);
        }
        CHECK(lib.import_own_save("pokecolosseum", where["pokecolosseum"], {"GC6E01"}, nullptr) == app::SaveEdit::WrongGame);
        CHECK(!fs::exists(out) && !fs::exists(paths.saves() / "pokestadium.sav"));
    }
    // A library.json from before the layout was kept: the save is found where its file is.
    {
        std::string text = platform::read_text(paths.library());
        for (size_t at; (at = text.find("\"layout\"")) != std::string::npos;) {
            const size_t from = text.rfind(',', at), to = text.find('"', text.find('"', text.find(':', at)) + 1);
            text.erase(from, to + 1 - from);
        }
        CHECK(text.find("layout") == std::string::npos);
        write_file(paths.library(), text);
        const GameDefinitionsFor none(std::vector<app::CatalogGame>{});
        app::SaveLibrary lib(paths);
        CHECK(lib.load(&err).empty() && err.empty());
        for (const char* id : {"pokestadium", "pokecolosseum", "pokegold"})
            CHECK_MSG(lib.record(id) && lib.record(id)->layout.empty() && lib.canonical_path(id) == where[id], id);
    }
    // The games back: the same saves, in the same places.
    app::SaveLibrary again(paths);
    CHECK(again.load(&err).empty());
    again.set_installed({fake_game("pokestadium"), fake_game("pokecolosseum"), fake_game("pokegold")});
    for (const char* id : {"pokestadium", "pokecolosseum", "pokegold"}) {
        CHECK_MSG(again.cartridge_save(id) == id && again.canonical_path(id) == where[id], id);
        CHECK_MSG(platform::read_bytes(where[id]) == bytes[id], id);
    }
    CHECK(where["pokestadium"].parent_path() == paths.gamedata("pokestadium"));
    // And every edit works again.
    for (const char* id : {"pokestadium", "pokecolosseum", "pokegold"}) {
        CHECK_MSG(again.export_save(id, paths.root / (std::string(id) + "-out.bin"), &err) == app::SaveEdit::Ok, id);
        CHECK_MSG(again.record(id)->layout == app::layout_of_game(id), id);
    }

    // A store the app was in the middle of when it ended (Stadium's save and its Transfer Pak
    // cartridge's), for a game that is gone at the next start: nothing is stored (where a save
    // belongs is not known then), the copies are set aside.
    std::vector<uint8_t> newer = bytes["pokestadium"], red = make_sram(kRed, 1, 1, 1, 1), lab;
    again.set_installed({fake_game("pokestadium"), fake_game("pokered")});
    write_bytes(again.canonical_path("pokered"), red);
    const fs::path sdir = paths.sessions() / "pokestadium-1";
    const std::vector<app::SaveUse> uses = {{"pokestadium", sdir / "saves" / "pokestadium.srm", 0},
                                            {"pokered", n64::stage_plan(sdir, "pokestadium").cart_save, 1}};
    {
        app::SessionSaves s(again, "pokestadium-1", uses);
        CHECK(s.open() == app::SessionSaves::Open::Ok);
        newer[0x100] ^= 0x42;
        write_bytes(uses[0].working, n64::srm_from_flash(newer));
        lab = red;
        lab[0x4123] ^= 0x10;
        write_bytes(uses[1].working, lab);
        const fs::path crashed = paths.root / "crashed.json";
        int calls = 0;
        CHECK(again.commit_all(uses, [&](const fs::path& target, std::string* e) {
                       if (++calls == 2) fs::copy_file(paths.library(), crashed); // one of two replaced
                       return platform::replace_with_temporary(target, e);
                   }).ok);
        // As the app left it: library.json says "storing", Stadium's save new, Red's still old.
        write_bytes(again.canonical_path("pokered"), red);
        write_bytes(where["pokestadium"], bytes["pokestadium"]);
        fs::copy_file(crashed, paths.library(), fs::copy_options::overwrite_existing);
    }
    CHECK(platform::read_text(paths.library()).find("\"storing\"") != std::string::npos);
    {
        // Stadium's entry left out, Red's still there.
        std::vector<app::CatalogGame> without;
        for (const auto& g : app::parse_games_json(platform::read_text(games_json_path), nullptr))
            if (g.id != "pokestadium") without.push_back(g);
        const GameDefinitionsFor left_out(without);
        app::SaveLibrary lib(paths);
        const auto aside = lib.load(&err);
        CHECK(aside.size() == 2);
        CHECK(platform::read_bytes(where["pokestadium"]) == bytes["pokestadium"]);
        CHECK(!fs::exists(paths.saves() / "pokestadium.sav"));
        CHECK(platform::read_bytes(paths.saves() / "pokered.sav") == red);
    }
}
