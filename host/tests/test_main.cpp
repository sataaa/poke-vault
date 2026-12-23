// Unit tests for the host logic that does not need a window: catalogue
// parsing, the save library (commit, quarantine, many saves per game,
// backups), Gen 1 and Gen 2 save reading, the Gen 2 clock, the end-of-session save rules, config
// loading, input mapping, the running-games stage rules, the Nintendo 64
// rules (its save, ports, TV and starts), the Transfer Pak (its saves stored all or
// none, the picker, controllers in a dialog), the link cables, pixel conversion, and the
// Pokédex (owned species across saves, decoding pictures from a ROM), and the game runtime
// setup (pins, SHA-256, download, resume, check, repair, update; see runtime_tests.hpp), and the
// firewall rule (what the rules mean, the helper's arguments, the step with a pretended prompt;
// firewall_tests.hpp, which never changes a rule), and the interaction layer (activate on release,
// motion tokens, Animations off, spring, fades, page cross-fade; interaction_tests.hpp) and the shared
// scroller (drag, glide, rubber band, catch, wheel, keys, thumb; scroll_tests.hpp), and the ROMs
// folder (hashes, zips, the scan and its watch; rom_tests.hpp), and the game runtime session (the
// generated RetroArch config against tests/golden, which way each game plays; retroarch_tests.hpp).
//
//   host_tests <path to protocol/games.json> [folder of real Gen 1 .sav files] [""]
//              [folder holding the pinned runtime archives] [work folder for installing them]
//              [the player's ROMs folder, only read] [--list] [--only NAME]...
//
// --list prints the names of the tests and runs none. --only runs one test, or with the first words
// of names (badge_case for badge_case_layout and the others) all of those; it can be given again for
// more. Without it every test runs.
//
// The first optional folder adds checks against real saves (every *.sav in it must
// be a valid Gen 1 save). The third argument is not used any more; pass "". Pass "" to
// leave out any folder: the tests that need it are then reported as skipped, with the reason. A
// folder that is given but cannot be used fails them. None of these files are part of the repository.
//
// Builds with MSVC (tools/host-build) and with g++ on Linux (tools/coverage/coverage.sh).

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

#include "app/Achievements.hpp"
#include "app/Catalogue.hpp"
#include "app/ShelfLayout.hpp"
#include "app/Config.hpp"
#include "app/DexPictures.hpp"
#include "app/N64Stage.hpp"
#include "platform/Sha1.hpp"
#include "app/Gen1Save.hpp"
#include "app/Gen2Save.hpp"
#include "app/InputMap.hpp"
#include "app/LaunchPlan.hpp"
#include "app/Json.hpp"
#include "app/LinkRules.hpp"
#include "app/Pokedex.hpp"
#include "app/SaveLibrary.hpp"
#include "app/SessionPolicy.hpp"
#include "app/SessionSaves.hpp"
#include "app/Stage.hpp"
#include "app/TransferPak.hpp"
#include "platform/Fs.hpp"
#include "platform/GameEnvironment.hpp"
#include "platform/Log.hpp"
#include "platform/PadBits.hpp"
#include "platform/PixelConvert.hpp"
#include "support.hpp"

using namespace pv;

#if defined(_WIN32)
static const char* const kPlatform = "Windows";
#elif defined(__linux__)
static const char* const kPlatform = "Linux";
#else
static const char* const kPlatform = "another system";
#endif

static std::string games_json_path;
static std::string reference_saves_dir;

// --- catalogue --------------------------------------------------------------

static void test_games_json() {
    std::string err;
    auto games = app::parse_games_json(platform::read_text(games_json_path), &err);
    CHECK(err.empty());
    CHECK(games.size() == 55);
    if (games.size() >= 16) {
        CHECK(games[0].id == "pokered");
        CHECK(games[0].title == "Pok\xC3\xA9mon Red Version");
        CHECK(games[0].platform == "gb");
        CHECK(games[2].id == "pokeyellow");
        CHECK(games[3].id == "pokegold");
        CHECK(games[4].id == "pokesilver");
        CHECK(games[5].id == "pokecrystal");
        CHECK(games[5].platform == "gb");
        // The Game Boy Advance games: mGBA, one accepted US dump each (16 MiB), between the Game
        // Boy and the Nintendo 64 games.
        const char* gba[] = {"pokeruby", "pokesapphire", "pokeemerald", "pokefirered", "pokeleafgreen"};
        for (int i = 0; i < 5; i++) {
            CHECK(games[6 + i].id == gba[i]);
            CHECK(games[6 + i].platform == "gba" && games[6 + i].core == "mgba");
            CHECK(games[6 + i].gba() && games[6 + i].handheld() && !games[6 + i].n64());
            CHECK(games[6 + i].accepted.size() == 1 && games[6 + i].accepted[0].rom_size == 16u << 20);
            CHECK(games[6 + i].accepted[0].rom_md5.size() == 32 && games[6 + i].transfer_pak_games.empty());
        }
        CHECK(games[6].accepted[0].label.find("(Rev 2)") != std::string::npos);  // Ruby
        CHECK(games[9].accepted[0].label.find("(Rev 1)") != std::string::npos);  // FireRed
        CHECK(games[8].accepted[0].rom_sha1 == "f3ae088181bf583e55daf962a92bb46f4f1d07b7"); // Emerald
        CHECK(games[0].handheld() && !games[0].gba() && !games[0].n64());
        CHECK(games[11].id == "pokestadium");
        CHECK(games[11].platform == "n64" && games[11].n64() && !games[11].handheld());
        CHECK(games[11].core == "mupen64plus_next" && games[0].core == "gambatte");
        CHECK(games[11].transfer_pak_games.size() == 3 && games[11].own_save_size == 0x20000);
        CHECK(games[12].id == "pokestadium2" && games[12].platform == "n64");
        CHECK(games[12].transfer_pak_games.size() == 6 && games[12].accepted.size() == 1);
        CHECK(games[12].accepted[0].rom_sha1 == "d8343e69a7dc63b869cf6361d87cde64444281d3");
        for (const auto& g : games)
            if (!g.gamecube()) CHECK(!g.accepted.empty() && g.accepted[0].rom_sha1.size() == 40 && g.accepted[0].rom_size > 0);
        // The GameCube games: Dolphin, told by their discs' game IDs, the Game Boy Advance in port 2
        // taking the five Gen 3 games.
        const char* gc[] = {"pokecolosseum", "pokexd", "pokeboxrs"};
        for (int i = 0; i < 3; i++) {
            CHECK(games[13 + i].id == gc[i]);
            CHECK(games[13 + i].gamecube() && games[13 + i].tv() && !games[13 + i].handheld() && !games[13 + i].n64());
            CHECK(games[13 + i].core == "dolphin" && games[13 + i].accepted.empty() && games[13 + i].discs.size() == 2);
            CHECK(games[13 + i].gba_port_games.size() == 5 && games[13 + i].transfer_pak_games.empty());
        }
        CHECK(games[11].tv() && !games[0].tv());
        // Super Game Boy colours: Red and Blue only, still Gambatte in the catalogue (the cable's core).
        for (const auto& g : games)
            CHECK(g.super_game_boy == (g.id == "pokered" || g.id == "pokeblue"));
        CHECK(games[1].id == "pokeblue" && games[1].core == "gambatte");
    }
    app::parse_games_json("{ not json", &err);
    CHECK(!err.empty());
    auto none = app::parse_games_json("{\"games\": [{\"id\": \"x\"}]}", &err);
    CHECK(none.empty()); // no system, no save layout, no accepted dump: left out
    // An older catalogue's build keys ("exe", "romFile", "protocolVersion") are ignored.
    auto old = app::parse_games_json(
        "{\"protocolVersion\": 2, \"games\": [{\"id\": \"pokered\", \"system\": \"gb\", \"core\": \"gambatte\", \"save\": \"gen1\", "
        "\"exe\": \"pokered.exe\", \"romFile\": \"pokered.gb\", \"accepted\": [{\"romSize\": 1048576, "
        "\"romSha1\": \"ea9bcae617fdf159b045185467ae58b2e4a48b9a\"}]}]}",
        &err);
    CHECK(err.empty() && old.size() == 1 && old[0].id == "pokered" && old[0].core == "gambatte");
}

static void test_cart_label() {
    auto l = app::cart_label("Pok\xC3\xA9mon Yellow Version: Special Pikachu Edition");
    CHECK(l.kicker == "Pok\xC3\xA9mon");
    CHECK(l.name == "Yellow");
    l = app::cart_label("Pok\xC3\xA9mon Red Version");
    CHECK(l.name == "Red");
    CHECK(app::cart_label("Pok\xC3\xA9mon Stadium").name == "Stadium");
    CHECK(app::cart_label("Pok\xC3\xA9mon Gold Version").name == "Gold");
    CHECK(app::cart_label("Pok\xC3\xA9mon Crystal Version").name == "Crystal");
}

// How each game looks on the shelf (games.json "looks"): every game has its real shell colour and
// its label colour as valid hex, a release date and a series; rows wait there for the games to come.
// Each looks entry's "source", by id.
static std::vector<std::pair<std::string, std::string>> root_looks_sources(const std::string& text) {
    std::vector<std::pair<std::string, std::string>> out;
    std::string err;
    const app::Json root = app::Json::parse(text, &err);
    for (const auto& [id, l] : root["looks"].members()) out.emplace_back(id, l["source"].as_string(""));
    return out;
}

static void test_shelf_looks() {
    std::string err;
    const std::string text = platform::read_text(games_json_path);
    const auto catalog = app::parse_games_json(text, &err);
    const auto looks = app::parse_looks(text);
    CHECK(err.empty() && !catalog.empty());
    auto row = [&](const std::string& id) -> const app::GameLook* {
        for (const auto& [lid, l] : looks)
            if (lid == id) return &l;
        return nullptr;
    };
    auto date = [](const std::string& d) {
        if (d.size() != 10 || d[4] != '-' || d[7] != '-') return false;
        for (size_t i = 0; i < d.size(); i++)
            if (i != 4 && i != 7 && !std::isdigit((unsigned char)d[i])) return false;
        return true;
    };
    for (const auto& g : catalog) {
        const app::GameLook* l = row(g.id);
        CHECK_MSG(l != nullptr, g.id);
        if (!l) continue;
        // The parsed game always has a shell (its own, or its console's for a disc of unknown face).
        CHECK_MSG(app::valid_hex_colour(g.look.shell), g.id);
        CHECK_MSG(app::valid_hex_colour(l->band), g.id);
        CHECK_MSG(date(l->release), g.id);
        if (!g.gamecube()) CHECK_MSG(app::valid_hex_colour(l->shell), g.id); // a cartridge's own colour is known
    }
    // Every row's colours are hex or empty (a game still to come), and its date valid.
    for (const auto& [id, l] : looks) {
        CHECK_MSG(date(l.release), id);
        for (const std::string* c : {&l.shell, &l.back, &l.band}) CHECK_MSG(c->empty() || app::valid_hex_colour(*c), id);
    }
    // Bad values are dropped, not kept.
    CHECK(!app::valid_hex_colour("#12345") && !app::valid_hex_colour("123456") && !app::valid_hex_colour("#12345G"));
    CHECK(app::valid_hex_colour("#a1B2c3"));
    const auto odd = app::parse_looks("{\"looks\":{\"x\":{\"shell\":\"red\",\"band\":\"#FF0000\"}}}");
    CHECK(odd.size() == 1 && odd[0].second.shell.empty() && odd[0].second.band == "#FF0000");
    // The facts behind the colours: the translucent shells, Stadium 2's two halves, the main series.
    auto look = [&](const std::string& id) {
        for (const auto& g : catalog)
            if (g.id == id) return g.look;
        return app::GameLook{};
    };
    for (const char* id : {"pokecrystal", "pokeruby", "pokesapphire", "pokeemerald"}) CHECK_MSG(look(id).clear, id);
    // FireRed and LeafGreen are frosted: drawn opaque.
    for (const char* id : {"pokered", "pokeblue", "pokeyellow", "pokegold", "pokesilver", "pokestadium", "pokestadium2", "pokefirered", "pokeleafgreen"})
        CHECK_MSG(!look(id).clear, id);
    CHECK(look("pokestadium2").back.empty() && look("pokestadium2").shell == "#AD974A");
    // The labels from the photos: bands, title, mascot block; DS cards dark grey with white strips.
    CHECK(look("pokered").label.size() == 2 && look("pokered").title.colour == "#D6C53A" && !look("pokered").mascot.colour.empty());
    CHECK(app::main_label_colour(look("pokered")) == "#C07A4C" && app::main_label_colour(app::GameLook{}).empty());
    for (const auto& [id, l] : looks)
        if (l.console == "nds") {
            CHECK_MSG(l.shell == "#2E2E30" || l.shell == "#1E1C1C", id);
            CHECK_MSG(l.label.size() >= 3 && l.label.front().colour == "#F2F2F0" && l.label.back().colour == "#F2F2F0", id);
        }
    CHECK(row("pokemddarkness") && row("pokemddarkness")->label[1].colour == "#C83020");
    CHECK(row("pokemdsky") && row("pokemdsky")->label[1].colour == "#58A845");
    CHECK(row("pokepinball") && row("pokepinball")->shell == "#303341" && row("poketcg") && row("poketcg")->shell == "#1B1F22");
    CHECK(look("pokecrystal").shell == "#628E9E");
    // Every looks entry as written is valid: colours are hex, fractions 0..1, bands run downwards,
    // and so none was dropped on reading; each carries how sure it is and its source.
    {
        std::string jerr;
        const app::Json root = app::Json::parse(text, &jerr);
        CHECK(jerr.empty());
        int entries = 0;
        auto frac = [](const app::Json& v) { return v.is_number() && v.as_number(-1) >= 0 && v.as_number(-1) <= 1; };
        for (const auto& [id, l] : root["looks"].members()) {
            entries++;
            for (const char* key : {"shell", "back", "band", "strip", "case"})
                CHECK_MSG(!l[key].is_string() || l[key].as_string().empty() || app::valid_hex_colour(l[key].as_string()), id + " " + key);
            for (const app::Json& b : l["label"].items())
                CHECK_MSG(app::valid_hex_colour(b["colour"].as_string()) && frac(b["from"]) && frac(b["to"]) && b["from"].as_number() < b["to"].as_number(), id);
            for (const char* key : {"title", "mascot"}) {
                if (!l[key].is_object()) continue;
                CHECK_MSG(app::valid_hex_colour(l[key]["colour"].as_string()), id + " " + key);
                for (const char* f : {"cx", "cy", "w", "h"}) CHECK_MSG(frac(l[key][f]), id + " " + key + " " + f);
            }
            if (l["disc"].is_object())
                for (const char* key : {"face", "hub", "logo"}) CHECK_MSG(app::valid_hex_colour(l["disc"][key].as_string()), id + " disc");
            const app::GameLook* parsed = row(id);
            CHECK_MSG(parsed && parsed->label.size() == l["label"].items().size(), id);
            if (!l["label"].items().empty()) {
                CHECK_MSG(!l["confidence"].as_string().empty() && !l["short"].as_string().empty(), id);
                // A source photo for all but the one with none (its colours are a guess, said so).
                CHECK_MSG(!l["source"].as_string().empty() || l["confidence"].as_string() == "very low", id);
                CHECK_MSG(!l["console"].as_string().empty() && !l["name"].as_string().empty(), id);
            }
        }
        CHECK(entries >= 55);
    }
    // Every label's title stands out: its ink at 3:1 at least against every band under the middle of
    // its box and the mascot block where the box overlaps it (or against its plate where it has one),
    // with an outline under 4.5:1.
    for (const auto& [id, l] : looks) {
        if (l.label.empty()) continue;
        const app::TitleInk ink = app::title_ink(l);
        const std::vector<std::string> under = ink.plate.empty() ? app::colours_under_title(l) : std::vector<std::string>{ink.plate};
        CHECK_MSG(!under.empty() && app::valid_hex_colour(ink.colour), id);
        double worst = 21;
        for (const std::string& u : under) worst = std::min(worst, app::colour_contrast(ink.colour, u));
        CHECK_MSG(worst >= 3, id + " " + std::to_string(worst));
        CHECK_MSG(ink.outline == (worst < 4.5), id);
    }
    // The data's own title colour where it stands out; dark or light ink where it does not.
    CHECK(std::abs(app::colour_contrast("#FFFFFF", "#000000") - 21) < 1e-9 && app::colour_contrast("#FFF", "#000000") == 1);
    CHECK(app::title_ink(look("pokeyellow")).colour != "#E2C627"); // yellow on yellow: 1.03
    CHECK(row("poketcg") && app::title_ink(*row("poketcg")).colour == "#F5DB51"); // yellow on navy
    // Red, Blue and Gold: dark letters on a mid-tone label, printed deeper with no edge.
    for (const char* id : {"pokered", "pokeblue", "pokegold", "pokecrystal"}) {
        const app::TitleInk ink = app::title_ink(look(id));
        CHECK_MSG(ink.colour == app::kLabelInkDeep && !ink.outline && ink.plate.empty(), id);
    }
    {
        app::GameLook two; // a light band with a dark block over the title: a plate
        two.label = {{"#F0F0F0", 0, 1}};
        two.title = {"#F0F0F0", 0.5, 0.5, 0.8, 0.4};
        two.mascot = {"#101010", 0.5, 0.5, 0.4, 0.4};
        const app::TitleInk ink = app::title_ink(two);
        CHECK(ink.plate == "#F0F0F0" && ink.colour == app::kLabelInkDark);
    }
    // Sources are short citations in the tracked data (the addresses live in the notes).
    for (const auto& [id, l] : root_looks_sources(text)) CHECK_MSG(l.find("http") == std::string::npos, id);
    CHECK(look("pokered").main_series && look("pokeemerald").main_series && !look("pokestadium").main_series && !look("pokexd").main_series);
    // A disc's face from its look.
    CHECK(look("pokecolosseum").shell == look("pokecolosseum").disc_face && look("pokecolosseum").disc_face == "#171810");
    // Rows for the games still to come, so that adding one adds its game only.
    for (const char* id : {"pokepinball", "poketcg", "poketcg2", "pokepuzzlechallenge", "pokepinballrs", "pokemdred", "pokesnap",
                           "pokepuzzleleague", "pokechannel", "pokepartymini", "pokediamond", "pokeheartgold", "pokeblack2", "pokeconquest"})
        CHECK_MSG(row(id) != nullptr, id);
    CHECK(looks.size() >= 45);
}

// The library shelf laid out on boards: a board per console on All, wrapped boards on one console,
// spines on crowded boards with the selected game face-out, readable with 2 games and with 60, a
// new console (Nintendo DS) with no rule of its own, rows from the height, and the keys.
static void test_shelf_layout() {
    namespace sh = app::shelf;
    const double width = 1320;
    auto items = [](const std::vector<std::pair<std::string, std::string>>& console_form) {
        std::vector<sh::Item> out;
        for (size_t i = 0; i < console_form.size(); i++)
            out.push_back(sh::Item{(int)i, console_form[i].first, sh::item_size(console_form[i].second), sh::spine_size(console_form[i].second)});
        return out;
    };
    // Sizes: every form fits a board with the selected game's lift; face-out readable (90 px across);
    // a spine holds the name at the 12 px floor at the smallest scale (2/3: 18 reference px).
    for (const char* f : {"gb", "gba", "n64", "disc", "ds", "mini", "something-new"}) {
        const sh::Size s = sh::item_size(f), sp = sh::spine_size(f);
        CHECK_MSG(s.h + 20 + 36 <= sh::kPitch && s.w >= 90 && s.h >= 80, f);
        // A spine stands as tall as the cartridge is long: never shorter than its face, never taller than a Game Boy's.
        CHECK_MSG(sp.h >= s.h && sp.h <= sh::item_size("gb").h && sp.w < s.w && sp.w * 0.68 >= 18 * 1.2, f);
    }
    CHECK(sh::item_size("something-new").w == sh::item_size("gb").w);
    CHECK(sh::spine_size("gba").h > sh::item_size("gba").h);
    // Rows from the screen height: one at least, eight at most, each at least kRowMinPx; the boards
    // share the whole height; the games stand smaller on a low board, never under 0.6.
    CHECK(sh::rows_for_height(0) == 1 && sh::rows_for_height(-5) == 1 && sh::rows_for_height(sh::kRowMinPx - 1) == 1);
    CHECK(sh::rows_for_height(332) == 2 && sh::rows_for_height(444) == 3 && sh::rows_for_height(604) == 4);
    CHECK(sh::rows_for_height(5000) == 8);
    // The boards never pass the height they are given, at any UI scale (u 1 to 3: up to 4K and
    // past it), and never fall under kPitchFloor where the height allows one.
    for (double u : {1.0, 1.2, 2.0, 3.0})
        for (double avail : {120.0, 300.0, 478.0, 574.0, 906.0, 1500.0}) {
            const int rows = sh::rows_in_view(avail, u);
            const double pitch = sh::pitch_for(avail, rows);
            CHECK_MSG(rows >= 1 && rows * pitch <= avail + 1e-9, std::to_string(u) + " " + std::to_string(avail));
            if (avail >= sh::kPitchFloor) CHECK_MSG(pitch >= sh::kPitchFloor - 1e-9, std::to_string(u) + " " + std::to_string(avail));
        }
    CHECK(sh::rows_in_view(478, 2.0) == 3 && sh::rows_in_view(498, 0.667) == 2 && sh::rows_in_view(477, 0.955) == 3);
    CHECK(sh::rows_in_view(906, 0.667) == 4 && sh::rows_in_view(574, 3.0) == 3);
    CHECK(std::abs(sh::pitch_for(574, 3) - 574 / 3.0) < 1e-9 && sh::pitch_for(0, 2) == sh::kPitch);
    CHECK(sh::item_scale(sh::kPitch, 38) == 1.0 && sh::item_scale(300, 40) == 1.0 && sh::item_scale(100, 60) == 0.6);
    CHECK(std::abs(sh::item_scale(574 / 3.0, 49) - (574 / 3.0 - 69) / 152) < 1e-9);
    CHECK(sh::scaled(sh::Size{100, 50}, 0.5).w == 50 && sh::scaled(sh::Size{100, 50}, 0.5).h == 25);
    // Two games: one board, both face-out, nothing to scroll.
    const auto two = sh::lay_out(items({{"gb", "gb"}, {"gb", "gb"}}), true, width, 0);
    CHECK(two.boards.size() == 1 && two.boards[0].items.size() == 2 && two.boards[0].first && !two.boards[0].spines);
    CHECK(two.boards[0].parts.size() == 1 && two.boards[0].parts[0].first && two.boards[0].parts[0].count == 2);
    CHECK(two.boards[0].items[0].face && two.boards[0].items[1].face);
    CHECK(two.boards[0].items[0].x == 0 && two.boards[0].items[1].x == sh::item_size("gb").w + sh::kGap);
    CHECK(sh::max_scroll(1, 2) == 0 && sh::max_scroll(2, 2) == 0 && sh::max_scroll(3, 2) == sh::kPitch && sh::max_scroll(3, 1) == 2 * sh::kPitch);
    // The sixteen of today on All: each console's games together, all face-out; short consoles
    // share a board, each part named.
    std::vector<std::pair<std::string, std::string>> today;
    for (int i = 0; i < 3; i++) today.push_back({"gb", "gb"});
    for (int i = 0; i < 3; i++) today.push_back({"gbc", "gb"});
    for (int i = 0; i < 5; i++) today.push_back({"gba", "gba"});
    for (int i = 0; i < 2; i++) today.push_back({"n64", "n64"});
    for (int i = 0; i < 3; i++) today.push_back({"gc", "disc"});
    const auto all = sh::lay_out(items(today), true, width, 0);
    std::vector<std::string> order;
    for (const auto& b : all.boards) {
        std::string row;
        for (const auto& part : b.parts) row += (row.empty() ? "" : "+") + part.console + ":" + std::to_string(part.count) + (part.first ? "" : "~");
        order.push_back(row + (b.spines ? "s" : ""));
    }
    CHECK((order == std::vector<std::string>{"gb:3+gbc:3", "gba:5", "n64:2+gc:3"}));
    CHECK(all.boards[0].parts[1].x == 3 * 132 + 2 * sh::kGap + sh::kConsoleGap && all.boards[0].items[3].x == all.boards[0].parts[1].x);
    // A console's name wider than its games keeps the next console further along, or off the board.
    auto labelled = items(today);
    for (auto& it : labelled) it.label_w = it.console == "gb" ? 600 : 0;
    CHECK(sh::lay_out(labelled, true, width, 0).boards[0].parts[1].x == 600 + sh::kConsoleGap);
    for (auto& it : labelled) it.label_w = it.console == "gbc" ? 900 : 0;
    CHECK(sh::lay_out(labelled, true, width, 0).boards[0].parts.size() == 1);
    // The same on one board (no board per console): too many to stand face-out, so as many face-out
    // as fit, a run round the selected one, the rest spines.
    const auto mixed = sh::lay_out(items(today), false, width, 7);
    CHECK(mixed.boards.size() == 1 && mixed.boards[0].spines && mixed.boards[0].parts.size() == 1);
    int faces = 0, runs = 0;
    for (size_t k = 0; k < mixed.boards[0].items.size(); k++) {
        faces += mixed.boards[0].items[k].face ? 1 : 0;
        runs += mixed.boards[0].items[k].face && (k == 0 || !mixed.boards[0].items[k - 1].face) ? 1 : 0;
    }
    CHECK(faces > 1 && runs == 1 && mixed.boards[0].items[7].face && mixed.boards[0].items[7].size.w == sh::item_size("gba").w);
    CHECK(mixed.boards[0].items.back().x + mixed.boards[0].items.back().size.w <= width);
    // The selection moving keeps every game on its board.
    for (int open = -1; open < 16; open++) {
        const auto l = sh::lay_out(items(today), false, 700, open);
        std::vector<int> where;
        for (int g = 0; g < 16; g++) where.push_back(sh::board_of(l, g));
        CHECK(where == [&] {
            std::vector<int> w;
            const auto l0 = sh::lay_out(items(today), false, 700, -1);
            for (int g = 0; g < 16; g++) w.push_back(sh::board_of(l0, g));
            return w;
        }());
    }
    // Sixty: every board within the width (the selected one face-out anywhere), every game placed once.
    std::vector<std::pair<std::string, std::string>> sixty;
    const std::vector<std::pair<std::string, std::string>> kinds{{"gb", "gb"}, {"gbc", "gb"}, {"gba", "gba"}, {"mini", "mini"},
                                                                 {"nds", "ds"}, {"n64", "n64"}, {"gc", "disc"}};
    for (int i = 0; i < 60; i++) sixty.push_back(kinds[(size_t)(i * 7 / 60)]);
    for (bool by_console : {true, false})
        for (int open : {-1, 0, 30, 59}) {
            const auto l = sh::lay_out(items(sixty), by_console, width, open);
            int placed = 0;
            for (const auto& b : l.boards) {
                CHECK(!b.items.empty());
                const auto& last = b.items.back();
                CHECK(last.x + last.size.w <= width + 1e-9);
                for (size_t k = 1; k < b.items.size(); k++) CHECK(b.items[k].x >= b.items[k - 1].x + b.items[k - 1].size.w + sh::kSpineGap - 1e-9);
                for (const auto& p : b.items) CHECK(p.face || b.spines);
                for (const auto& p : b.items)
                    if (p.game == open) CHECK(p.face);
                placed += (int)b.items.size();
            }
            CHECK(placed == 60);
            if (by_console) {
                // Every console named once; nine or so games each, some boards shared.
                int firsts = 0;
                for (const auto& b : l.boards)
                    for (const auto& part : b.parts) firsts += part.first ? 1 : 0;
                CHECK(firsts == 7 && l.boards.size() <= 7);
            } else {
                CHECK(l.boards.size() <= 3); // spines: twenty and more games on a board
            }
        }
    // A new console (here the DS) lays out with no rule of its own: its own board on All.
    const auto ds = sh::lay_out(items({{"gb", "gb"}, {"nds", "ds"}, {"nds", "ds"}}), true, width);
    CHECK(ds.boards.size() == 1 && ds.boards[0].parts.size() == 2 && ds.boards[0].parts[1].console == "nds" && ds.boards[0].parts[1].count == 2);
    // A width narrower than one game still places it.
    const auto narrow = sh::lay_out(items({{"gb", "gb"}, {"gb", "gb"}}), true, 50);
    CHECK(narrow.boards.size() == 2);
    // A board narrower than one face: one game a board; the selected one stands face-out (it is
    // never turned to a spine), the others as spines, each at the board's left end.
    for (int open : {-1, 0, 1, 2}) {
        const auto l = sh::lay_out(items({{"gb", "gb"}, {"gb", "gb"}, {"gb", "gb"}}), true, 100, open);
        CHECK(l.boards.size() == 3);
        for (int b = 0; b < 3 && b < (int)l.boards.size(); b++) {
            const auto& p = l.boards[(size_t)b].items;
            CHECK(p.size() == 1 && p[0].game == b && p[0].x == 0);
            CHECK(p[0].face == (b == open) && l.boards[(size_t)b].spines == (b != open));
            CHECK(p[0].size.w == (b == open ? sh::item_size("gb").w : sh::spine_size("gb").w));
        }
    }
    // Keys: Up/Down to the game nearest above or below, none past the ends; Home/End: this board's
    // ends; PageUp/PageDown: a screenful of boards, stopping at the ends.
    CHECK(sh::board_of(all, 0) == 0 && sh::board_of(all, 3) == 0 && sh::board_of(all, 6) == 1 && sh::board_of(all, 15) == 2 && sh::board_of(all, 99) == -1);
    CHECK(sh::game_beside_vertically(all, 0, -1) == -1 && sh::game_beside_vertically(all, 15, +1) == -1);
    CHECK(sh::game_beside_vertically(all, 0, +1) == 6);
    CHECK(sh::game_beside_vertically(all, 2, +1) == 8);
    CHECK(sh::game_beside_vertically(all, 10, +1) == 15); // the last GBA game (far right): the nearest disc
    CHECK(sh::game_beside_vertically(all, 13, -1) == 8);
    CHECK(sh::board_first(all, 8) == 6 && sh::board_last(all, 8) == 10 && sh::board_first(all, 4) == 0 && sh::board_last(all, 1) == 5);
    CHECK(sh::board_first(all, 99) == -1);
    CHECK(sh::game_boards_away(all, 0, +1, 2) == 11 && sh::game_boards_away(all, 0, +1, 9) == 11 && sh::game_boards_away(all, 0, -1, 2) == 0);
    CHECK(sh::first_game(all) == 0 && sh::last_game(all) == 15 && sh::first_game(sh::Layout{}) == -1);
    // Scrolling: the selected board comes into view, `rows` at a time.
    CHECK(sh::follow_board(0, 0, 5, 2) == 0 && sh::follow_board(0, 1, 5, 2) == 0);
    CHECK(sh::follow_board(0, 2, 5, 2) == sh::kPitch);
    CHECK(sh::follow_board(0, 4, 5, 2) == 3 * sh::kPitch);
    CHECK(sh::follow_board(3 * sh::kPitch, 1, 5, 2) == sh::kPitch);
    CHECK(sh::follow_board(0, 4, 5, 3) == 2 * sh::kPitch && sh::follow_board(0, 1, 5, 1) == sh::kPitch);
    CHECK(sh::follow_board(900, -1, 5, 2) == 3 * sh::kPitch && sh::follow_board(50, 0, 1, 2) == 0);
    CHECK(sh::follow_board(0, 4, 5, 2, 250) == 750 && sh::max_scroll(5, 3, 190) == 380);
}

// The shelves of the cartridge row: the consoles of the catalogue's games, the tabs shown, the
// fallback to All, the order on a shelf, and the choice kept in config.json.
static void test_shelves() {
    using app::Shelf;
    std::string err;
    const std::string text = platform::read_text(games_json_path);
    const auto catalog = app::parse_games_json(text, &err);
    const auto consoles = app::parse_consoles(text);
    CHECK(err.empty());
    auto shelf = [&](const std::string& id) {
        for (const auto& g : catalog)
            if (g.id == id) return app::shelf_of(g);
        return Shelf("none");
    };
    // Each game on its console's shelf: the Super Game Boy carts with the Game Boy, Gold, Silver and
    // Crystal on the Game Boy Color (still on Gambatte, as Game Boy games), the discs on the GameCube.
    for (const char* id : {"pokered", "pokeblue", "pokeyellow"}) CHECK(shelf(id) == "gb");
    for (const char* id : {"pokegold", "pokesilver", "pokecrystal"}) CHECK(shelf(id) == "gbc");
    for (const char* id : {"pokeruby", "pokesapphire", "pokeemerald", "pokefirered", "pokeleafgreen"}) CHECK(shelf(id) == "gba");
    for (const char* id : {"pokestadium", "pokestadium2"}) CHECK(shelf(id) == "n64");
    for (const char* id : {"pokecolosseum", "pokexd", "pokeboxrs"}) CHECK(shelf(id) == "gc");
    for (const auto& g : catalog) {
        if (g.id == "pokegold" || g.id == "pokesilver" || g.id == "pokecrystal") CHECK(g.platform == "gb" && g.handheld() && g.console == "gbc");
        if (g.id == "pokered") CHECK(g.console.empty() && g.short_name.empty() && g.look.short_name == "Red"); // small labels: its look's
        if (g.id == "pokeboxrs") CHECK(g.short_name == "Box"); // games.json "short": the name on small labels and spines
        if (g.id == "pokecolosseum") CHECK(g.short_name == "Colo");
    }
    // The consoles, in shelf order, from games.json: names, short names and how their games are drawn.
    std::vector<std::string> ids;
    for (const auto& c : consoles) ids.push_back(c.id);
    CHECK((ids == std::vector<std::string>{"gb", "gbc", "gba", "mini", "nds", "n64", "gc"}));
    CHECK(app::console_info(consoles, "gba").name == "Game Boy Advance" && app::console_info(consoles, "gba").short_name == "GBA");
    CHECK(app::console_info(consoles, "gc").form == "disc" && app::console_info(consoles, "n64").form == "n64");
    CHECK(app::console_info(consoles, "nds").form == "ds" && app::console_info(consoles, "mini").form == "mini");
    for (const auto& g : catalog) {
        if (g.gamecube()) CHECK(g.form == "disc");
        else if (g.n64()) CHECK(g.form == "n64");
        else if (g.gba()) CHECK(g.form == "gba");
        else if (g.mini()) CHECK(g.form == "mini");
        else if (g.ds()) CHECK(g.form == "ds");
        else CHECK(g.form == "gb");
    }
    // Without "consoles" (an older games.json): this version's five.
    CHECK(app::parse_consoles("{\"games\":[]}").size() == 5 && app::parse_consoles("").front().id == "gb");
    // A console this version does not know: its id for a name, drawn as a Game Boy cartridge.
    CHECK(app::console_info(consoles, "pokewalker").name == "POKEWALKER" && app::console_info(consoles, "pokewalker").form == "gb");
    // "console" wins over the system; an odd id is no shelf (All).
    app::CatalogGame odd;
    odd.platform = "nes";
    CHECK(app::shelf_of(odd) == "nes");
    odd.platform = "gb", odd.console = "gbc";
    CHECK(app::shelf_of(odd) == "gbc");
    CHECK(app::clean_shelf_id("") == "all" && app::clean_shelf_id("GBA") == "all" && app::clean_shelf_id("g b") == "all");
    CHECK(app::clean_shelf_id("nds") == "nds" && app::clean_shelf_id(std::string(40, 'x')) == "all");

    auto carts = [&](std::vector<std::string> ids) {
        std::vector<app::InstalledGame> out;
        for (const auto& id : ids)
            for (const auto& g : catalog)
                if (g.id == id) out.push_back(app::InstalledGame{.game = g});
        return out;
    };
    // No cartridges, or one console only: no tabs, everything shown.
    CHECK(app::shelf_tabs({}, consoles).empty());
    const auto gb_only = carts({"pokered", "pokeblue", "pokeyellow"});
    CHECK(app::shelf_tabs(gb_only, consoles).empty());
    CHECK(app::shown_shelf("gb", app::shelf_tabs(gb_only, consoles)) == "all");
    CHECK((app::shelf_games(gb_only, "all", consoles) == std::vector<int>{0, 1, 2}));
    // Every console: All first, then the consoles in the order of games.json, whatever the order of the carts.
    const auto every = carts({"pokecolosseum", "pokered", "pokestadium", "pokegold", "pokefirered", "pokeblue", "pokecrystal"});
    CHECK((app::shelf_tabs(every, consoles) == std::vector<Shelf>{"all", "gb", "gbc", "gba", "n64", "gc"}));
    // On All the games stand by console: Red, Blue | Gold, Crystal | FireRed | Stadium | Colosseum.
    CHECK((app::shelf_games(every, "all", consoles) == std::vector<int>{1, 5, 3, 6, 4, 2, 0}));
    CHECK((app::shelf_games(every, "gb", consoles) == std::vector<int>{1, 5}));
    CHECK((app::shelf_games(every, "gbc", consoles) == std::vector<int>{3, 6}));
    CHECK((app::shelf_games(every, "gba", consoles) == std::vector<int>{4}));
    CHECK((app::shelf_games(every, "n64", consoles) == std::vector<int>{2}));
    CHECK((app::shelf_games(every, "gc", consoles) == std::vector<int>{0}));
    // On a shelf: the main series first, by release, then the other games by release.
    const auto gba = carts({"pokeemerald", "pokeleafgreen", "pokesapphire", "pokefirered", "pokeruby"});
    // Sapphire and Ruby (one day: in the order of the cartridges, which is the catalogue's in the app), LeafGreen, FireRed, Emerald
    CHECK((app::shelf_games(gba, "gba", consoles) == std::vector<int>{2, 4, 1, 3, 0}));
    const auto gc = carts({"pokexd", "pokeboxrs", "pokecolosseum"});
    CHECK((app::shelf_games(gc, "gc", consoles) == std::vector<int>{2, 1, 0})); // Colosseum, Box, XD
    const auto gbs = carts({"pokeyellow", "pokecrystal", "pokesilver", "pokegold", "pokeblue", "pokered"});
    CHECK((app::shelf_games(gbs, "all", consoles) == std::vector<int>{4, 5, 0, 2, 3, 1})); // Blue, Red, Yellow | Silver, Gold, Crystal
    auto spin = carts({"pokestadium2", "pokered", "pokestadium"});
    spin[1].game.console = "n64"; // a main-series game on the same console stands before the spin-offs
    CHECK((app::shelf_games(spin, "n64", consoles) == std::vector<int>{1, 2, 0}));
    // A console not in games.json gets a shelf after the known ones.
    auto newer = carts({"pokered", "pokeruby"});
    newer.push_back(app::InstalledGame{.game = newer[0].game});
    newer[2].game.id = "pokewalkerdemo", newer[2].game.console = "pokewalker";
    CHECK((app::shelf_tabs(newer, consoles) == std::vector<Shelf>{"all", "gb", "gba", "pokewalker"}));
    CHECK((app::shelf_games(newer, "all", consoles) == std::vector<int>{0, 1, 2}));
    // Only the consoles owned: Game Boy, Game Boy Advance and GameCube.
    const auto some = carts({"pokeyellow", "pokeruby", "pokexd"});
    const auto some_tabs = app::shelf_tabs(some, consoles);
    CHECK((some_tabs == std::vector<Shelf>{"all", "gb", "gba", "gc"}));
    CHECK(app::shelf_games(some, "n64", consoles).empty());
    // The shown shelf: the chosen one while it has carts, else All.
    CHECK(app::shown_shelf("gba", some_tabs) == "gba");
    CHECK(app::shown_shelf("n64", some_tabs) == "all");
    CHECK(app::shown_shelf("all", some_tabs) == "all");
    // A folder with the GameCube discs gone: the GameCube shelf falls back to All, and comes back
    // with the discs (the choice itself is not overwritten).
    const auto no_discs = carts({"pokeyellow", "pokeruby"});
    CHECK(app::shown_shelf("gc", app::shelf_tabs(no_discs, consoles)) == "all");
    CHECK(app::shown_shelf("gc", some_tabs) == "gc");
    // A greyed cart (its folder missing) still counts.
    auto missing = carts({"pokered", "pokeruby"});
    missing[1].folder_missing = true;
    CHECK(app::shelf_tabs(missing, consoles).size() == 3);

    // The choice kept in config.json across restarts; All by default and for anything unknown.
    const fs::path d = g_tmp_root / "shelves";
    fs::create_directories(d);
    app::Config c;
    c.profile_name = "Ash";
    CHECK(c.shelf == "all");
    c.shelf = "gba";
    CHECK(app::save_config(d / "config.json", c, &err));
    app::Config back;
    CHECK(app::load_config(d / "config.json", &back, &err) && back.shelf == "gba");
    CHECK(app::Json::parse(platform::read_text(d / "config.json"), &err)["shelf"].as_string() == "gba");
    write_file(d / "old.json", "{\"version\":1,\"profileName\":\"Ash\"}");
    CHECK(app::load_config(d / "old.json", &back, &err) && back.shelf == "all");
    write_file(d / "odd.json", "{\"version\":1,\"profileName\":\"Ash\",\"shelf\":\"Game Boy\"}");
    CHECK(app::load_config(d / "odd.json", &back, &err) && back.shelf == "all");
    // A console this version may not know yet (a newer games.json) is kept: it shows once its games do.
    write_file(d / "nds.json", "{\"version\":1,\"profileName\":\"Ash\",\"shelf\":\"nds\"}");
    CHECK(app::load_config(d / "nds.json", &back, &err) && back.shelf == "nds");
    write_file(d / "num.json", "{\"version\":1,\"profileName\":\"Ash\",\"shelf\":3}");
    CHECK(app::load_config(d / "num.json", &back, &err) && back.shelf == "all");
}

// --- saves ------------------------------------------------------------------

static app::InstalledGame fake_game(const std::string& id) {
    app::InstalledGame g;
    g.game.id = id;
    return g;
}

static void test_save_commit() {
    app::DataPaths paths{fresh_dir("data1")};
    app::SaveLibrary lib(paths);
    std::string err;
    CHECK(lib.load(&err).empty());
    lib.set_installed({fake_game("pokered")});
    std::string sid = lib.cartridge_save("pokered");
    CHECK(sid == "pokered");
    fs::path canonical = lib.canonical_path(sid);
    CHECK(canonical == paths.saves() / "pokered.sav");

    // No save yet: the working copy is absent, so the game starts fresh.
    fs::path working = paths.sessions() / "pokered-1" / "pokered.sav";
    write_file(working, "stale");
    CHECK(lib.prepare_working_copy(sid, working, &err));
    CHECK(!fs::exists(working));
    CHECK(!lib.has_save_data(sid));

    // Lock: one holder at a time.
    CHECK(lib.acquire(sid, "pokered-1", working));
    CHECK(!lib.acquire(sid, "pokered-2", working));
    CHECK(lib.is_locked(sid));

    // The game wrote its save; commit replaces the canonical file atomically.
    std::string data(0x8000, '\x5A');
    write_file(working, data);
    CHECK(lib.commit(sid, working, &err));
    CHECK(platform::read_text(canonical) == data);
    CHECK(!fs::exists(fs::path(canonical.string() + ".tmp")));
    CHECK(lib.record(sid)->last_played.size() == 16);
    CHECK(!lib.differs_from_canonical(sid, working));

    // A second commit overwrites in place.
    std::string data2(0x8000, '\x21');
    write_file(working, data2);
    CHECK(lib.differs_from_canonical(sid, working));
    CHECK(lib.commit(sid, working, &err));
    CHECK(platform::read_text(canonical) == data2);
    lib.release(sid);
    CHECK(!lib.is_locked(sid));

    // Next session gets a copy of the committed save.
    fs::path working2 = paths.sessions() / "pokered-1" / "pokered.sav";
    CHECK(lib.prepare_working_copy(sid, working2, &err));
    CHECK(platform::read_text(working2) == data2);

    // The index survives a reload.
    app::SaveLibrary again(paths);
    CHECK(again.load(&err).empty());
    CHECK(again.cartridge_save("pokered") == "pokered");
    CHECK(again.has_save_data("pokered"));

    // Committing a session in which the game never saved leaves the canonical save alone.
    fs::remove(working2);
    CHECK(lib.commit(sid, working2, &err));
    CHECK(platform::read_text(canonical) == data2);
}

static void test_quarantine() {
    app::DataPaths paths{fresh_dir("data2")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({fake_game("pokeblue")});
    std::string sid = lib.cartridge_save("pokeblue");
    write_file(lib.canonical_path(sid), "CANONICAL");
    fs::path working = paths.sessions() / "pokeblue-1" / "pokeblue.sav";
    CHECK(lib.prepare_working_copy(sid, working, &err));
    CHECK(lib.acquire(sid, "pokeblue-1", working));
    write_file(working, "HALF-WRITTEN");

    // Crash: the working copy is set aside, never committed.
    fs::path q = lib.quarantine(sid, "pokeblue-1", working, &err);
    lib.release(sid);
    CHECK(!q.empty());
    CHECK(platform::read_text(q) == "HALF-WRITTEN");
    CHECK(q.parent_path().parent_path() == paths.quarantine());
    CHECK(fs::exists(q.parent_path() / "INFO.txt"));
    CHECK(!fs::exists(working));
    CHECK(platform::read_text(lib.canonical_path(sid)) == "CANONICAL");

    // Nothing to keep: no quarantine folder.
    CHECK(lib.quarantine(sid, "pokeblue-1", working, &err).empty());
}

static void test_stale_lock_after_host_crash() {
    app::DataPaths paths{fresh_dir("data3")};
    fs::path working = paths.sessions() / "pokered-1" / "pokered.sav";
    {
        app::SaveLibrary lib(paths);
        std::string err;
        lib.load(&err);
        lib.set_installed({fake_game("pokered")});
        write_file(lib.canonical_path("pokered"), "OLD");
        CHECK(lib.acquire("pokered", "pokered-1", working));
        write_file(working, "IN-PROGRESS");
        // The host "dies" here: the lock stays in library.json.
    }
    app::SaveLibrary lib(paths);
    std::string err;
    auto q = lib.load(&err);
    CHECK(q.size() == 1);
    if (q.size() == 1) CHECK(platform::read_text(q[0]) == "IN-PROGRESS");
    CHECK(!lib.is_locked("pokered"));
    CHECK(platform::read_text(lib.canonical_path("pokered")) == "OLD");
    // And the lock is gone from disk too.
    app::SaveLibrary lib2(paths);
    CHECK(lib2.load(&err).empty());
}

static void test_orphan_runtime_save() {
    app::DataPaths paths{fresh_dir("orphan")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({fake_game("pokered")});
    const auto slot = paths.sessions() / "pokered-1";
    const auto save = slot / "saves" / "Red Version.SrM";
    write_file(lib.canonical_path("pokered"), "OLD");
    write_file(save, "NEW");
    write_file(paths.quarantine(), "blocked");
    CHECK(!app::clear_session_slot(lib, "pokered", "pokered-1", &err));
    CHECK(platform::read_text(save) == "NEW");
    fs::remove(paths.quarantine());
    CHECK(app::clear_session_slot(lib, "pokered", "pokered-1", &err));
    CHECK(!fs::exists(slot));
    auto copies = lib.list_quarantined("pokered");
    CHECK(copies.size() == 1);
    if (!copies.empty()) CHECK(platform::read_text(copies.front().file) == "NEW");
    CHECK(platform::read_text(lib.canonical_path("pokered")) == "OLD");
}

static void test_leftover_sessions_at_start() {
    // A killed run left two slots: one with a copy the stale lock missed, one with only its config.
    app::DataPaths paths{fresh_dir("leftover-sessions")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({fake_game("pokered"), fake_game("pokeblue"), fake_game("pokecolosseum")});
    write_file(lib.canonical_path("pokered"), "OLD");
    write_file(paths.sessions() / "pokered-1" / "saves" / "Red Version.srm", "NEW");
    write_file(paths.sessions() / "pokeblue-2" / "retroarch.cfg", "cfg");
    write_file(paths.sessions() / "notes" / "keep.txt", "not a slot");
    CHECK(app::clear_leftover_sessions(lib) == 2);
    CHECK(!fs::exists(paths.sessions() / "pokered-1"));
    CHECK(!fs::exists(paths.sessions() / "pokeblue-2"));
    CHECK(fs::exists(paths.sessions() / "notes" / "keep.txt"));
    auto copies = lib.list_quarantined("pokered");
    CHECK(copies.size() == 1);
    if (!copies.empty()) CHECK(platform::read_text(copies.front().file) == "NEW");
    CHECK(platform::read_text(lib.canonical_path("pokered")) == "OLD");
    CHECK(app::clear_leftover_sessions(lib) == 0);

    // Names: only <game>-<number> is a slot; a game id may hold dashes of its own.
    for (const char* name : {"a-", "-1", "a-1b"}) write_file(paths.sessions() / name / "f.txt", "x");
    write_file(paths.sessions() / "a-b-3" / "retroarch.cfg", "cfg");
    CHECK(app::clear_leftover_sessions(lib) == 1);
    CHECK(!fs::exists(paths.sessions() / "a-b-3"));
    for (const char* name : {"a-", "-1", "a-1b"}) CHECK(fs::exists(paths.sessions() / name / "f.txt"));

    // Every file the game runtime left is set aside, not only its known saves: an unknown one, one in
    // a folder of its own, a clock without its .srm. A clock beside its .srm goes with it.
    write_file(paths.sessions() / "pokered-3" / "saves" / "odd.bin", "ODD");
    write_file(paths.sessions() / "pokered-3" / "saves" / "core" / "Red.fla", "FLA");
    write_file(paths.sessions() / "pokered-3" / "saves" / "Lone.rtc", "RTC");
    write_file(paths.sessions() / "pokered-3" / "saves" / "Pair.srm", "PAIR");
    write_file(paths.sessions() / "pokered-3" / "saves" / "Pair.rtc", "CLOCK");
    CHECK(app::clear_leftover_sessions(lib) == 1);
    CHECK(!fs::exists(paths.sessions() / "pokered-3"));
    std::set<std::string> kept;
    for (const auto& q : lib.list_quarantined("pokered")) kept.insert(platform::read_text(q.file));
    CHECK(kept.count("ODD") && kept.count("FLA") && kept.count("RTC") && kept.count("PAIR") && !kept.count("CLOCK"));
    const size_t aside = lib.list_quarantined("pokered").size();

    // Dolphin's GameCube folder: every file but the console's own settings.
    write_file(paths.sessions() / "pokecolosseum-1" / "User" / "GC" / "memcard" / "Card A.raw", "CARD");
    write_file(paths.sessions() / "pokecolosseum-1" / "User" / "GC" / "SRAM.raw", "IPL");
    CHECK(app::clear_leftover_sessions(lib) == 1);
    std::set<std::string> gc;
    for (const auto& q : lib.list_quarantined("pokecolosseum")) gc.insert(platform::read_text(q.file));
    CHECK(gc.count("CARD") && !gc.count("IPL"));

    // A copy already set aside (a start before could not remove its folder) is not set aside twice.
    write_file(paths.sessions() / "pokered-4" / "saves" / "again.bin", "ODD");
    CHECK(app::clear_leftover_sessions(lib) == 1);
    CHECK(lib.list_quarantined("pokered").size() == aside);

    // A copy that cannot be set aside keeps its folder, file and all.
    write_file(paths.sessions() / "pokered-5" / "saves" / "Red.srm", "LATE");
    fs::remove_all(paths.quarantine());
    write_file(paths.quarantine(), "blocked");
    CHECK(app::clear_leftover_sessions(lib) == 0);
    CHECK(platform::read_text(paths.sessions() / "pokered-5" / "saves" / "Red.srm") == "LATE");
    fs::remove(paths.quarantine());
    CHECK(app::clear_leftover_sessions(lib) == 1);
}

// A killed GameCube run left its folder with the account in Dolphin's settings (and in Dolphin's
// half-written copy of them): after the start's scrub and clearing, no file under the sessions
// folder holds the token, whether the folder went or had to stay.
static void test_leftover_session_account() {
    app::DataPaths paths{fresh_dir("leftover-account")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({fake_game("pokecolosseum"), fake_game("pokexd")});
    const std::string ini = "[Achievements]\nEnabled = True\nUsername = Ash\nApiToken = MadeUpToken77\n";
    for (const char* slot : {"pokecolosseum-0", "pokexd-1"}) {
        write_file(paths.sessions() / slot / "User" / "Config" / "RetroAchievements.ini", ini);
        write_file(paths.sessions() / slot / "User" / "Config" / "RetroAchievements.ini.xxx", ini);
    }
    // pokexd-1 cannot be cleared: a copy of its own that cannot be set aside keeps the folder.
    write_file(paths.sessions() / "pokexd-1" / "User" / "GC" / "memcard" / "01-GXXE-x.gci", "CARD");
    write_file(paths.quarantine(), "blocked");
    // As the app starts: the scrub (signed out, so the token is not known), then the clearing.
    app::cheevos::scrub_all_session_dirs(paths.sessions(), "", {}, &err);
    CHECK(app::clear_leftover_sessions(lib) == 1);
    CHECK(!fs::exists(paths.sessions() / "pokecolosseum-0"));
    CHECK(fs::exists(paths.sessions() / "pokexd-1" / "User" / "GC" / "memcard" / "01-GXXE-x.gci"));
    std::error_code ec;
    int files = 0;
    for (auto it = fs::recursive_directory_iterator(paths.sessions(), ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file()) continue;
        files++;
        CHECK(platform::read_text(it->path()).find("MadeUpToken77") == std::string::npos);
    }
    CHECK(files == 3);
    fs::remove(paths.quarantine());
}

static void test_move_saves() {
    app::DataPaths paths{fresh_dir("data-move")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({fake_game("pokered"), fake_game("pokeblue"), fake_game("pokeyellow")});
    write_file(lib.canonical_path("pokered"), "RED");
    write_file(lib.canonical_path("pokeblue"), "BLUE");
    // pokeyellow has no save yet.

    // The new folder already holds a Red save and a Yellow save of its own.
    fs::path to = g_tmp_root / "moved-saves" / "inner";
    std::error_code ec;
    fs::remove_all(to.parent_path(), ec);
    write_file(to / "pokered.sav", "OTHER-RED");
    write_file(to / "pokeyellow.sav", "OTHER-YELLOW");
    write_file(to / "notes.txt", "keep me");

    // Storing the choice fails: everything is put back.
    app::SavesMove mv;
    CHECK(!lib.move_saves(to, [] { return false; }, &mv, &err));
    CHECK(lib.saves_folder() == paths.saves());
    CHECK(platform::read_text(paths.saves() / "pokered.sav") == "RED");
    CHECK(platform::read_text(to / "pokered.sav") == "OTHER-RED");
    CHECK(platform::read_text(to / "pokeyellow.sav") == "OTHER-YELLOW");
    CHECK(!fs::exists(to / "pokeblue.sav"));
    CHECK(!fs::exists(to / "pokered.sav.moving"));

    // Refused while a game holds a save.
    CHECK(lib.acquire("pokered", "pokered-1", paths.sessions() / "x.sav"));
    CHECK(!lib.move_saves(to, nullptr, &mv, &err));
    CHECK(mv.busy);
    lib.release("pokered");

    // A relative path is refused.
    CHECK(!lib.move_saves(fs::path("relative") / "dir", nullptr, &mv, &err));

    // The real move.
    bool stored = false;
    CHECK(lib.move_saves(to, [&] { return stored = true; }, &mv, &err));
    CHECK(stored);
    CHECK(mv.moved == 2);
    CHECK(mv.backups.size() == 2);
    CHECK(mv.left_behind.empty());
    CHECK(lib.saves_folder() == to.lexically_normal());
    CHECK(lib.canonical_path("pokered") == to.lexically_normal() / "pokered.sav");
    CHECK(platform::read_text(to / "pokered.sav") == "RED");
    CHECK(platform::read_text(to / "pokeblue.sav") == "BLUE");
    CHECK(!fs::exists(to / "pokeyellow.sav")); // Yellow still starts fresh
    CHECK(!lib.has_save_data("pokeyellow"));
    CHECK(!fs::exists(paths.default_saves() / "pokered.sav"));
    CHECK(!fs::exists(paths.default_saves() / "pokeblue.sav"));
    CHECK(platform::read_text(to / "notes.txt") == "keep me");
    std::vector<std::string> backup_text;
    for (const auto& b : mv.backups) {
        CHECK(b.parent_path() == to.lexically_normal());
        CHECK(b.filename().string().find(".backup-") != std::string::npos);
        CHECK(b.extension() == ".sav");
        backup_text.push_back(platform::read_text(b));
    }
    std::sort(backup_text.begin(), backup_text.end());
    CHECK(backup_text == (std::vector<std::string>{"OTHER-RED", "OTHER-YELLOW"}));

    // Commits now land in the new folder.
    fs::path working = paths.sessions() / "pokered-1" / "pokered.sav";
    write_file(working, "RED-2");
    CHECK(lib.commit("pokered", working, &err));
    CHECK(platform::read_text(to / "pokered.sav") == "RED-2");

    // Moving to the folder it is already in does nothing.
    CHECK(lib.move_saves(to / "." , nullptr, &mv, &err));
    CHECK(mv.same_folder);
    CHECK(mv.moved == 0);
}


// --- Gen 1 saves and the save library ---------------------------------------

// A synthetic Gen 1 SRAM image with a good checksum.
static std::vector<uint8_t> make_sram(const std::vector<uint8_t>& name, uint8_t badges, int h, int m, int sec,
                                      uint8_t filler = 0) {
    std::vector<uint8_t> d(app::gen1::kSramSize, filler);
    for (size_t i = 0; i < app::gen1::kPlayerNameLength; i++) d[app::gen1::kPlayerName + i] = 0x50;
    for (size_t i = 0; i < name.size(); i++) d[app::gen1::kPlayerName + i] = name[i];
    d[app::gen1::kBadges] = badges;
    d[app::gen1::kPlayHours] = (uint8_t)h;
    d[app::gen1::kPlayMinutes] = (uint8_t)m;
    d[app::gen1::kPlaySeconds] = (uint8_t)sec;
    d[app::gen1::kChecksum] = app::gen1::checksum(d.data());
    return d;
}
static const std::vector<uint8_t> kRed = {0x91, 0x84, 0x83};                    // "RED"
static const std::vector<uint8_t> kAsh = {0x80, 0xB2, 0xA7, 0xF7, 0xFF};        // "Ash19"

static std::string str(const std::vector<uint8_t>& v) { return std::string(v.begin(), v.end()); }

static void write_bytes(const fs::path& p, const std::vector<uint8_t>& v) { write_file(p, str(v)); }

static void test_gen1_parser() {
    using namespace app::gen1;
    std::vector<uint8_t> d = make_sram(kRed, 0x07, 12, 40, 5);
    CHECK(check(d) == Check::Ok);
    Info info;
    CHECK(parse(d, &info));
    CHECK(info.name == "RED");
    CHECK(info.badges == 3);
    CHECK(info.hours == 12 && info.minutes == 40 && info.seconds == 5);

    CHECK(parse(make_sram(kAsh, 0xFF, 255, 59, 59), &info));
    CHECK(info.name == "Ash19");
    CHECK(info.badges == 8);
    CHECK(info.hours == 255);

    // The name stops at 0x50 and never reads past 11 bytes.
    std::vector<uint8_t> full(11, 0x80);
    CHECK(decode_name(full.data(), 11) == "AAAAAAAAAAA");

    // One changed byte in the checked range breaks the checksum; a byte outside it does not.
    std::vector<uint8_t> bad = d;
    bad[0x3000] ^= 1;
    CHECK(check(bad) == Check::BadChecksum);
    CHECK(!parse(bad, &info));
    std::vector<uint8_t> outside = d;
    outside[0x0100] ^= 1;
    CHECK(check(outside) == Check::Ok);
    // Wrong sizes.
    CHECK(check(std::vector<uint8_t>(0x8000 - 1, 0)) == Check::WrongSize);
    CHECK(check(std::vector<uint8_t>(0x8030, 0)) == Check::WrongSize);
    CHECK(check({}) == Check::WrongSize);
    // A blank (all 0xFF) cartridge RAM is not a save.
    CHECK(check(std::vector<uint8_t>(0x8000, 0xFF)) == Check::BadChecksum);
}

static void test_gen1_reference_saves() {
    if (reference_saves_dir.empty()) SKIP("no folder of real saves given");
    std::error_code ec;
    int n = 0;
    CHECK_MSG(fs::is_directory(reference_saves_dir, ec), reference_saves_dir);
    for (const auto& e : fs::directory_iterator(reference_saves_dir, ec)) {
        if (e.path().extension() != ".sav") continue;
        bool ok = false;
        auto data = platform::read_bytes(e.path(), &ok);
        app::gen1::Info info;
        CHECK(ok && app::gen1::parse(data, &info));
        CHECK(!info.name.empty());
        n++;
        if (e.path().filename() == "red_viridian_pc_pokedex.sav") {
            CHECK(info.name == "RED");
            CHECK(info.hours == 0 && info.minutes == 17);
            CHECK(info.badges == 0);
        }
    }
    CHECK(!ec);
    CHECK(n > 0);
    printf("     %d reference save(s) read from %s\n", n, reference_saves_dir.c_str());
}


// Literal offsets and a precomputed checksum, so a wrong constant cannot hide behind itself.
static void test_gen1_known_answer() {
    std::vector<uint8_t> d(0x8000, 0);
    d[0x2598] = 0x91; // R
    d[0x2599] = 0x84; // E
    d[0x259A] = 0x83; // D
    d[0x259B] = 0x50; // end
    d[0x2602] = 0x07; // three badges
    d[0x2CED] = 12;   // hours
    d[0x2CEF] = 40;   // minutes
    d[0x2CF0] = 5;    // seconds
    d[0x3523] = 0xD7; // ~(0x91+0x84+0x83+0x50+0x07+12+40+5) & 0xFF
    app::gen1::Info info;
    CHECK(app::gen1::check(d) == app::gen1::Check::Ok);
    CHECK(app::gen1::parse(d, &info));
    CHECK(info.name == "RED" && info.badges == 3 && info.hours == 12 && info.minutes == 40 && info.seconds == 5);
    d[0x3523] = 0xD6;
    CHECK(app::gen1::check(d) == app::gen1::Check::BadChecksum);
}

static void test_gen1_charset_and_blank() {
    using app::gen1::decode_name;
    const uint8_t punct[] = {0x9A, 0x9B, 0x9C, 0x9D, 0x9E, 0x9F, 0xE0, 0xF3, 0xF4, 0x7F, 0x50};
    CHECK(decode_name(punct, sizeof punct) == "():;[]'/, ");
    const uint8_t sym[] = {0xE1, 0xE2, 0xF1, 0x50};
    CHECK(decode_name(sym, sizeof sym) == "PKMN\xC3\x97");
    const uint8_t mixed[] = {0x80, 0xA0, 0xF6, 0xFF, 0xE3, 0xE6, 0xE7, 0xE8, 0xEF, 0xF5, 0x50};
    CHECK(decode_name(mixed, sizeof mixed) == "Aa09-?!.\xE2\x99\x82\xE2\x99\x80");

    // Blank cartridge RAM is "no save yet", not an unreadable one.
    CHECK(app::gen1::is_blank(std::vector<uint8_t>(0x8000, 0xFF)));
    CHECK(app::gen1::is_blank(std::vector<uint8_t>(0x8000, 0x00)));
    CHECK(!app::gen1::is_blank(make_sram(kRed, 0, 0, 0, 0)));
    fs::path d = fresh_dir("blank");
    write_bytes(d / "ff.sav", std::vector<uint8_t>(0x8000, 0xFF));
    write_bytes(d / "zero.sav", std::vector<uint8_t>(0x8000, 0x00));
    write_bytes(d / "junk.sav", std::vector<uint8_t>(0x8000, 0x12));
    std::vector<uint8_t> damaged = make_sram(kRed, 0, 0, 0, 0);
    damaged[0x2700] ^= 1;
    write_bytes(d / "damaged.sav", damaged);
    CHECK(!app::summarize_file(d / "ff.sav").has_data);
    CHECK(!app::summarize_file(d / "zero.sav").has_data);
    CHECK(!app::summarize_file(d / "junk.sav").has_data);
    auto dm = app::summarize_file(d / "damaged.sav");
    CHECK(dm.has_data && !dm.valid);
}

// --- Gen 2 saves and their clock ---------------------------------------------

// Literal offsets, so a wrong constant in the parser cannot hide behind itself.
// Play time 258:07:09, all 8 Johto badges and 3 Kanto ones, name "GOLD".
static std::vector<uint8_t> make_gen2(bool crystal, uint8_t filler = 0) {
    std::vector<uint8_t> d(0x8000, filler);
    const uint8_t name[11] = {0x86, 0x8E, 0x8B, 0x83, 0x50, 0, 0, 0, 0, 0, 0};
    std::copy(name, name + 11, d.begin() + 0x200B);
    const size_t time = crystal ? 0x2052 : 0x2053, badges = crystal ? 0x23E5 : 0x23E4;
    d[time] = 1; // 1 * 256 + 2 hours
    d[time + 1] = 2;
    d[time + 2] = 7;
    d[time + 3] = 9;
    d[badges] = 0xFF;
    d[badges + 1] = 0x07;
    unsigned sum = 0;
    for (size_t i = 0x2009; i <= (crystal ? 0x2B82u : 0x2D68u); i++) sum += d[i];
    const size_t at = crystal ? 0x2D0D : 0x2D69;
    d[at] = (uint8_t)sum;
    d[at + 1] = (uint8_t)(sum >> 8);
    d[0x2008] = 0x63;
    d[at + 2] = 0x7F;
    return d;
}

// Engine clock file: 5 d 4 h 3 min 2 s, latched a second earlier, saved at 0x6B104FD4.
static std::vector<uint8_t> engine_clock(uint8_t seconds = 2) {
    return {'C', 'T', 'R', 'G', 1, 0, 0, 0, 0xD4, 0x4F, 0x10, 0x6B, 0, 0, 0, 0, 0, 0, 0, 0,
            0,   0,   0,   0,   seconds, 3, 4, 5, 0x81, (uint8_t)(seconds - 1), 3, 4, 5, 0x81, 0, 0, 0, 0, 0, 0};
}
// The same clock as emulators append it.
static std::vector<uint8_t> clock_block(uint8_t seconds = 2) {
    return {seconds, 0, 0, 0, 3, 0, 0, 0, 4, 0, 0, 0, 5, 0, 0, 0, 0x81, 0, 0, 0, (uint8_t)(seconds - 1), 0, 0, 0,
            3, 0, 0, 0, 4, 0, 0, 0, 5, 0, 0, 0, 0x81, 0, 0, 0, 0xD4, 0x4F, 0x10, 0x6B, 0, 0, 0, 0};
}
static std::vector<uint8_t> operator+(std::vector<uint8_t> a, const std::vector<uint8_t>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}
// Gambatte's clock file: a signed 64-bit little-endian time base.
static void write_le(std::vector<uint8_t>& rtc, int64_t base) {
    rtc.assign(8, 0);
    for (int i = 0; i < 8; i++) rtc[i] = (uint8_t)((uint64_t)base >> (8 * i));
}
static void write_le_file(const fs::path& p, int64_t base) {
    std::vector<uint8_t> v;
    write_le(v, base);
    write_bytes(p, v);
}

static void test_gen2_known_answer() {
    // "GOLD" in Gold: sum of 0x86+0x8E+0x8B+0x83+0x50 + 0+1+24 = 0x028B, as a real save would store it.
    std::vector<uint8_t> d(0x8000, 0);
    const uint8_t name[5] = {0x86, 0x8E, 0x8B, 0x83, 0x50};
    std::copy(name, name + 5, d.begin() + 0x200B);
    d[0x2055] = 1;
    d[0x2056] = 24;
    d[0x2D69] = 0x8B;
    d[0x2D6A] = 0x02;
    d[0x2008] = 99;
    d[0x2D6B] = 127;
    app::gen1::Info info;
    CHECK(app::gen2::detect(d) == app::gen2::Layout::GoldSilver);
    CHECK(app::gen2::parse(d, &info));
    CHECK(info.name == "GOLD" && info.badges == 0 && info.hours == 0 && info.minutes == 1 && info.seconds == 24);
}

static void test_gen2_formats() {
    using app::SaveFormat;
    for (bool crystal : {false, true}) {
        const std::vector<uint8_t> good = make_gen2(crystal);
        const SaveFormat want = crystal ? SaveFormat::Crystal : SaveFormat::GoldSilver;
        CHECK(app::detect_format(good) == want);
        CHECK(app::detect_format(make_gen2(crystal, 0xFF)) == want);
        CHECK(app::detect_format(good + clock_block()) == want);
        app::gen1::Info info;
        CHECK(app::gen2::parse(good, &info));
        CHECK(info.name == "GOLD" && info.badges == 11);
        CHECK(info.hours == 258 && info.minutes == 7 && info.seconds == 9);
        // The checksum covers both ends of its range and nothing after it; both check bytes count.
        const size_t last = crystal ? 0x2B82 : 0x2D68, sum = crystal ? 0x2D0D : 0x2D69;
        for (size_t at : {(size_t)0x2008, (size_t)0x2009, last, sum, sum + 1, sum + 2}) {
            std::vector<uint8_t> bad = good;
            bad[at] ^= 1;
            CHECK(app::gen2::detect(bad) == app::gen2::Layout::None);
            CHECK(!app::gen2::parse(bad, &info));
        }
        std::vector<uint8_t> outside = good;
        outside[sum + 3] ^= 1;
        outside[0x2007] ^= 1;
        CHECK(app::detect_format(outside) == want);
        // Gen 1's one-byte checksum fits a Gen 2 save by chance once in 256: still Gen 2.
        std::vector<uint8_t> both = good;
        both[app::gen1::kChecksum] = app::gen1::checksum(both.data());
        CHECK(app::gen1::check(both) == app::gen1::Check::Ok);
        CHECK(app::detect_format(both) == want);
    }
    CHECK(app::detect_format(make_sram(kRed, 1, 2, 3, 4)) == SaveFormat::Gen1);
    for (size_t n : {(size_t)0, (size_t)0x7FFF, (size_t)0x8001, (size_t)0x8000 + 47, (size_t)0x10000}) {
        std::vector<uint8_t> d = make_gen2(false);
        d.resize(n, 0);
        CHECK(app::detect_format(d) == SaveFormat::Unknown);
    }
    CHECK(app::format_for_game("pokeyellow") == SaveFormat::Gen1);
    CHECK(app::format_for_game("pokesilver") == SaveFormat::GoldSilver);
    CHECK(app::format_for_game("pokecrystal") == SaveFormat::Crystal);
    CHECK(app::format_for_game("pokestadium") == SaveFormat::Stadium);
    CHECK(app::format_for_game("other") == SaveFormat::Unknown);
    CHECK(app::has_own_save("pokestadium") && !app::has_own_save("pokered"));
}

static void test_gen2_clock_conversion() {
    using namespace app::gen2;
    std::vector<uint8_t> out, sram, block;
    // The engine clock file of the earlier recompiled games, still found in old data folders.
    CHECK(block_from_engine(engine_clock(), &out) && out == clock_block());
    // The engine's own cycle count and latch state have no place in the block.
    std::vector<uint8_t> running = engine_clock();
    running[16] = 0x2C;
    running[34] = 1;
    CHECK(block_from_engine(running, &out) && out == clock_block());
    // A time past 2^32 survives.
    std::vector<uint8_t> late = engine_clock();
    late[12] = 1;
    std::vector<uint8_t> want = clock_block();
    want[44] = 1;
    CHECK(block_from_engine(late, &block) && block == want);

    // Not a clock file: wrong size, magic or version.
    std::vector<uint8_t> bad = engine_clock();
    bad.pop_back();
    CHECK(!block_from_engine(bad, &out));
    bad = engine_clock();
    bad[0] = 'X';
    CHECK(!block_from_engine(bad, &out));
    bad = engine_clock();
    bad[4] = 2;
    CHECK(!block_from_engine(bad, &out));
    CHECK(!block_from_engine({}, &out));

    // Splitting: no block, 48 bytes, and 44 bytes widened to 48.
    const std::vector<uint8_t> d = make_gen2(false);
    CHECK(split(d, &sram, &block) && sram == d && block.empty());
    CHECK(split(d + clock_block(), &sram, &block) && sram == d && block == clock_block());
    std::vector<uint8_t> short_block = clock_block();
    short_block.resize(44);
    CHECK(split(d + short_block, &sram, &block) && sram == d && block == clock_block());
    CHECK(!split(std::vector<uint8_t>(0x8000 + 40, 0), &sram, &block));
    CHECK(!split(std::vector<uint8_t>(100, 0), &sram, &block));
}

// Gambatte's clock file: the conversion both ways, with the vectors the session layout is defined by.
static void test_gambatte_clock_conversion() {
    using namespace app::gen2;
    const int64_t now = 1800000000;
    auto base_of = [](const std::vector<uint8_t>& rtc) {
        int64_t v = 0;
        for (int i = 0; i < 8; i++) v |= (int64_t)rtc[i] << (8 * i);
        return v;
    };
    auto hms = [](int64_t d, int64_t h, int64_t m, int64_t s) { return d * kDay + h * 3600 + m * 60 + s; };
    std::vector<uint8_t> rtc, block;
    BlockClock c;

    // Saved at day 3 10:00:00 two hours ago: the game sees 12:00:00, and it comes back as that.
    const std::vector<uint8_t> ten = make_block(hms(3, 10, 0, 0), false, (uint64_t)(now - 7200));
    CHECK(read_block(ten, &c) && c.seconds == hms(3, 10, 0, 0) && !c.halted && !c.carry && c.timestamp == (uint64_t)(now - 7200));
    CHECK(ten[8] == 10 && ten[28] == 10 && ten[12] == 3 && ten[32] == 3); // both register sets
    CHECK(gambatte_from_block(ten, now, &rtc) && rtc.size() == kGambatteClockSize);
    CHECK(base_of(rtc) == now - hms(3, 12, 0, 0));
    CHECK(block_from_gambatte(rtc, now, &block) && read_block(block, &c));
    CHECK(c.seconds == hms(3, 12, 0, 0) && !c.halted && !c.carry && c.timestamp == (uint64_t)now);
    CHECK(block[0] == 0 && block[4] == 0 && block[8] == 12 && block[12] == 3 && block[16] == 0);
    // Played for 61 s: the block says so.
    CHECK(block_from_gambatte(rtc, now + 61, &block) && read_block(block, &c) && c.seconds == hms(3, 12, 1, 1));

    // Halted: the clock did not run while the game was off; the halt itself is not kept.
    std::vector<uint8_t> halted = ten;
    halted[16] |= 0x40;
    CHECK(gambatte_from_block(halted, now, &rtc) && base_of(rtc) == now - hms(3, 10, 0, 0));
    CHECK(block_from_gambatte(rtc, now, &block) && read_block(block, &c) && !c.halted && c.seconds == hms(3, 10, 0, 0));

    // Day carry: 512 days more, so the game sees it; back, the carry is set again and the days wrap.
    const std::vector<uint8_t> carry = make_block(hms(5 + 512, 0, 0, 0), false, (uint64_t)now);
    CHECK(carry[16] == 0x80 && carry[12] == 5);
    CHECK(gambatte_from_block(carry, now, &rtc) && base_of(rtc) == now - hms(517, 0, 0, 0));
    CHECK(block_from_gambatte(rtc, now, &block) && block == carry);
    // A clock 600 days old: day 88, carry set. Day 511 is the last day without it.
    write_le(rtc, now - hms(600, 0, 0, 0));
    CHECK(block_from_gambatte(rtc, now, &block) && block[12] == 88 && block[16] == 0x80);
    write_le(rtc, now - hms(511, 23, 59, 59));
    CHECK(block_from_gambatte(rtc, now, &block) && block[12] == 0xFF && block[16] == 0x01 && block[8] == 23);
    write_le(rtc, now - hms(512, 0, 0, 0));
    CHECK(block_from_gambatte(rtc, now, &block) && block[12] == 0 && block[16] == 0x80);
    // The emulators' block with day high bit and carry set (day 261).
    CHECK(gambatte_from_block(clock_block(), 0x6B104FD4, &rtc) && base_of(rtc) == 0x6B104FD4 - hms(261 + 512, 4, 3, 2));

    // A timestamp of 0, or older than 2^40 s: not advanced; the largest u64 is in the future.
    for (uint64_t stamp : {(uint64_t)0, (uint64_t)(now - ((int64_t)1 << 40) - 1), ~(uint64_t)0, (uint64_t)1 << 63})
        CHECK(gambatte_from_block(make_block(hms(1, 2, 3, 4), false, stamp), now, &rtc) && base_of(rtc) == now - hms(1, 2, 3, 4));
    // A timestamp just within 2^40 s still counts.
    CHECK(gambatte_from_block(make_block(0, false, (uint64_t)(now - 1000)), now, &rtc) && base_of(rtc) == now - 1000);
    // Extreme bases: valid blocks, no overflow.
    write_le(rtc, 0);
    CHECK(block_from_gambatte(rtc, now, &block) && read_block(block, &c) && c.seconds == now % (512 * kDay) &&
          c.carry && c.timestamp == (uint64_t)now);
    write_le(rtc, INT64_MIN);
    CHECK(block_from_gambatte(rtc, now, &block) && read_block(block, &c) && c.carry && c.timestamp == (uint64_t)now);
    write_le(rtc, INT64_MAX);
    CHECK(block_from_gambatte(rtc, now, &block) && read_block(block, &c) && c.seconds == 0);
    // A timestamp in the future: not advanced. A base after now: the clock reads 0.
    CHECK(gambatte_from_block(make_block(hms(1, 2, 3, 4), false, (uint64_t)(now + 999)), now, &rtc) &&
          base_of(rtc) == now - hms(1, 2, 3, 4));
    write_le(rtc, now + 50);
    CHECK(block_from_gambatte(rtc, now, &block) && read_block(block, &c) && c.seconds == 0);
    // Registers out of range count as the cartridge would read their bits.
    std::vector<uint8_t> odd = make_block(0, false, (uint64_t)now);
    odd[0] = 0xFF; // 63 s
    CHECK(gambatte_from_block(odd, now, &rtc) && base_of(rtc) == now - 63);

    // The 44-byte form (a u32 time) is widened on import and converts the same.
    std::vector<uint8_t> short_block = ten, sram, widened;
    short_block.resize(kShortClockBlockSize);
    const std::vector<uint8_t> d = make_gen2(false);
    CHECK(split(d + short_block, &sram, &widened) && sram == d && widened == ten);
    CHECK(gambatte_from_block(widened, now, &rtc) && base_of(rtc) == now - hms(3, 12, 0, 0));

    // Either clock file a session leaves; nothing else is one.
    CHECK(block_from_clock_file(engine_clock(), now, &block) && block == clock_block());
    write_le(rtc, now - 10);
    CHECK(block_from_clock_file(rtc, now, &block) && read_block(block, &c) && c.seconds == 10);
    CHECK(!block_from_clock_file({1, 2, 3}, now, &block));
    CHECK(!block_from_clock_file({}, now, &block));
    CHECK(!block_from_gambatte(engine_clock(), now, &block));
    CHECK(!gambatte_from_block({}, now, &rtc));
    CHECK(!read_block(std::vector<uint8_t>(44, 0), &c));
}

// A Gold session in the game runtime: the library's block becomes Gambatte's clock file and back.
static void test_gambatte_session_round_trip() {
    app::DataPaths paths{fresh_dir("lib-gambatte-session")};
    app::SaveLibrary lib(paths);
    std::string err, id;
    int64_t now = 1800000000;
    lib.set_unix_clock([&] { return now; });
    lib.load(&err);
    lib.set_installed({fake_game("pokegold")});
    const std::string sid = lib.cartridge_save("pokegold");
    const fs::path canonical = lib.canonical_path(sid);
    const fs::path working = paths.sessions() / "pokegold-1" / "saves" / "Pokemon - Gold Version.srm";
    const fs::path rtc = app::rtc_companion(working);
    CHECK(rtc.filename() == "Pokemon - Gold Version.rtc");
    const std::vector<uint8_t> sram = make_gen2(false, 7);
    const std::vector<uint8_t> ten = app::gen2::make_block(3 * 86400 + 10 * 3600, false, (uint64_t)(now - 7200));
    write_bytes(canonical, sram + ten);
    const std::vector<app::SaveUse> uses = {app::SaveUse{sid, working, 0}};

    // Start: the save RAM byte for byte, and the clock two hours on.
    app::SessionSaves first(lib, "pokegold-1", uses);
    CHECK(first.open() == app::SessionSaves::Open::Ok);
    CHECK(platform::read_bytes(working) == sram);
    CHECK(platform::read_bytes(rtc).size() == 8);
    CHECK(!first.changed());
    // No play, quit an hour later: the same save RAM, the clock an hour further.
    now += 3600;
    CHECK(first.commit().ok);
    first.close();
    std::vector<uint8_t> stored = platform::read_bytes(canonical), back, block;
    CHECK(app::gen2::split(stored, &back, &block) && back == sram);
    app::gen2::BlockClock c;
    CHECK(app::gen2::read_block(block, &c) && c.seconds == 3 * 86400 + 13 * 3600 && c.timestamp == (uint64_t)now);

    // A clock without a block yet: none is written, and the game's own clock is kept at the end.
    write_bytes(canonical, sram);
    fs::remove_all(working.parent_path());
    CHECK(lib.prepare_working_copy(sid, working, &err));
    CHECK(platform::read_bytes(working) == sram && !fs::exists(rtc));
    write_le_file(rtc, now - 42);
    CHECK(lib.commit_all(uses).ok);
    stored = platform::read_bytes(canonical);
    CHECK(stored.size() == 0x8000 + 48 && app::gen2::split(stored, &back, &block) && back == sram);
    CHECK(app::gen2::read_block(block, &c) && c.seconds == 42);

    // A working copy an older version left with the engine's clock file is still stored with its clock.
    write_bytes(working, sram);
    write_bytes(rtc, engine_clock());
    CHECK(lib.commit_all(uses).ok);
    stored = platform::read_bytes(canonical);
    CHECK(app::gen2::split(stored, &back, &block) && back == sram && block == clock_block());

    // A crash: the pair is set aside, and recovering it rebuilds the block at that time.
    write_bytes(working, sram);
    write_le_file(rtc, now - 100);
    const fs::path q = lib.quarantine(sid, "pokegold-1", working, &err);
    CHECK(!q.empty() && fs::exists(app::rtc_companion(q)));
    now += 5;
    CHECK(lib.recover_quarantined(q.parent_path(), &id, &err) == app::SaveEdit::Ok);
    stored = platform::read_bytes(lib.canonical_path(id));
    CHECK(app::gen2::split(stored, &back, &block) && back == sram);
    CHECK(app::gen2::read_block(block, &c) && c.seconds == 105 && c.timestamp == (uint64_t)now);
}

static void test_gen2_summary() {
    fs::path d = fresh_dir("gen2-summary");
    for (bool crystal : {false, true})
        for (bool clock : {false, true}) {
            write_bytes(d / "s.sav", clock ? make_gen2(crystal) + clock_block() : make_gen2(crystal));
            auto s = app::summarize_file(d / "s.sav");
            CHECK(s.has_data && s.valid && s.info.name == "GOLD" && s.info.badges == 11);
            CHECK(s.info.hours == 258 && s.info.minutes == 7);
        }
    // Played but never saved: blank, or only scratch space used. The clock does not make it a save.
    std::vector<uint8_t> scratch(0x8000, 0);
    for (size_t i = 0; i < 0x188; i++) scratch[i] = (uint8_t)i;
    scratch[0x2D6D] = 0x80;
    for (const auto& v : {std::vector<uint8_t>(0x8000, 0), std::vector<uint8_t>(0x8000, 0xFF), scratch}) {
        write_bytes(d / "s.sav", v + clock_block());
        CHECK(!app::summarize_file(d / "s.sav").has_data);
        write_bytes(d / "s.sav", v);
        CHECK(!app::summarize_file(d / "s.sav").has_data);
    }
    // One 0xFF scratch byte, as Gold leaves it, makes Gen 1's checksum fit by chance: still not a save.
    scratch[0x2D6D] = 0xFF;
    CHECK(app::gen1::check(scratch) == app::gen1::Check::Ok);
    CHECK(app::detect_format(scratch) == app::SaveFormat::Unknown);
    for (const auto& v : {scratch, scratch + clock_block()}) {
        write_bytes(d / "s.sav", v);
        CHECK(!app::summarize_file(d / "s.sav").has_data);
    }
    // Damaged: there, but unreadable.
    std::vector<uint8_t> damaged = make_gen2(false);
    damaged[0x2100] ^= 1;
    write_bytes(d / "s.sav", damaged + clock_block());
    auto s = app::summarize_file(d / "s.sav");
    CHECK(s.has_data && !s.valid);
    // A Gen 1 save has no clock block.
    write_bytes(d / "s.sav", make_sram(kRed, 0, 1, 0, 0) + clock_block());
    CHECK(!app::summarize_file(d / "s.sav").valid);
}

static void test_gen2_import() {
    using app::SaveEdit;
    app::DataPaths paths{fresh_dir("lib-gen2-import")};
    app::SaveLibrary lib(paths);
    std::string err, id;
    lib.load(&err);
    const std::vector<std::string> ids = {"pokered", "pokegold", "pokesilver", "pokecrystal"};
    std::vector<app::InstalledGame> games;
    for (const auto& g : ids) games.push_back(fake_game(g));
    lib.set_installed(games);
    const fs::path in = fresh_dir("gen2-import-files");
    const std::vector<uint8_t> gold = make_gen2(false), crystal = make_gen2(true), red = make_sram(kRed, 0, 1, 0, 0);
    std::vector<uint8_t> short_block = clock_block();
    short_block.resize(44);
    write_bytes(in / "gold.sav", gold);
    write_bytes(in / "gold44.sav", gold + short_block);
    write_bytes(in / "gold48.sav", gold + clock_block());
    write_bytes(in / "crystal48.sav", crystal + clock_block());
    write_bytes(in / "red.sav", red);
    write_bytes(in / "red48.sav", red + clock_block());
    write_bytes(in / "odd.sav", gold + std::vector<uint8_t>(40, 0));
    std::vector<uint8_t> bad = gold;
    bad[0x2100] ^= 1;
    write_bytes(in / "bad.sav", bad + clock_block());

    // Refused: nothing is created and the cartridge keeps its save.
    const struct {
        const char *game, *file;
        SaveEdit want;
    } refused[] = {
        {"pokegold", "red.sav", SaveEdit::WrongGame},       {"pokecrystal", "gold.sav", SaveEdit::WrongGame},
        {"pokecrystal", "gold48.sav", SaveEdit::WrongGame}, {"pokegold", "crystal48.sav", SaveEdit::WrongGame},
        {"pokered", "gold.sav", SaveEdit::WrongGame},       {"pokered", "gold48.sav", SaveEdit::WrongGame},
        {"pokered", "red48.sav", SaveEdit::WrongSize},      {"pokegold", "odd.sav", SaveEdit::WrongSize},
        {"pokegold", "bad.sav", SaveEdit::BadChecksum},
    };
    for (const auto& c : refused) {
        CHECK(lib.import_save(c.game, in / c.file, &id, &err) == c.want);
        CHECK(lib.saves_for_game(c.game).size() == 1);
        CHECK(lib.cartridge_save(c.game) == c.game);
    }

    // Imported: the stored file has no block or the 48-byte one.
    const struct {
        const char *game, *file;
        std::vector<uint8_t> want;
    } accepted[] = {
        {"pokegold", "gold.sav", gold},
        {"pokegold", "gold44.sav", gold + clock_block()},
        {"pokesilver", "gold48.sav", gold + clock_block()},
        {"pokecrystal", "crystal48.sav", crystal + clock_block()},
        {"pokered", "red.sav", red},
    };
    for (const auto& c : accepted) {
        CHECK(lib.import_save(c.game, in / c.file, &id, &err) == SaveEdit::Ok);
        CHECK(lib.cartridge_save(c.game) == id);
        CHECK(platform::read_bytes(lib.canonical_path(id)) == c.want);
        CHECK(lib.summarize(id).valid);
    }
}

static void test_gen2_session_round_trip() {
    app::DataPaths paths{fresh_dir("lib-gen2-session")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({fake_game("pokegold"), fake_game("pokered")});
    const std::string sid = lib.cartridge_save("pokegold");
    const fs::path canonical = lib.canonical_path(sid);
    const fs::path working = paths.sessions() / "pokegold-1" / "pokegold.sav";
    const fs::path rtc = paths.sessions() / "pokegold-1" / "pokegold.rtc";
    CHECK(app::rtc_companion(working) == rtc);
    const std::vector<uint8_t> first = make_gen2(false), second = make_gen2(false, 1);

    // No clock yet: the session starts without one, and a stale .rtc goes.
    write_bytes(canonical, first);
    write_file(rtc, "stale clock");
    CHECK(lib.prepare_working_copy(sid, working, &err));
    CHECK(platform::read_bytes(working) == first);
    CHECK(!fs::exists(rtc));

    // The game wrote its save and clock: one file in the library.
    write_bytes(working, second);
    write_bytes(rtc, engine_clock());
    CHECK(lib.differs_from_canonical(sid, working));
    CHECK(lib.commit(sid, working, &err));
    CHECK(platform::read_bytes(canonical) == second + clock_block());
    CHECK(platform::read_bytes(canonical).size() == 32816);
    CHECK(!fs::exists(paths.saves() / "pokegold.rtc"));
    CHECK(!lib.differs_from_canonical(sid, working)); // the clock is not part of the comparison
    // A second commit of the same session (after EXIT) replaces the block, it does not add one.
    write_bytes(rtc, engine_clock(9));
    CHECK(lib.commit(sid, working, &err));
    CHECK(platform::read_bytes(canonical) == second + clock_block(9));

    // The next session gets both parts back.
    fs::remove_all(working.parent_path());
    CHECK(lib.prepare_working_copy(sid, working, &err));
    CHECK(platform::read_bytes(working) == second);
    CHECK(platform::read_bytes(rtc).size() == 8); // the core's own clock file
    CHECK(!lib.differs_from_canonical(sid, working));
    CHECK(lib.commit(sid, working, &err));
    std::vector<uint8_t> back, block;
    app::gen2::BlockClock clock;
    CHECK(app::gen2::split(platform::read_bytes(canonical), &back, &block) && back == second && app::gen2::read_block(block, &clock));

    // A clock file that is not one, or none at all: saved without a block.
    write_file(rtc, "garbage");
    CHECK(lib.commit(sid, working, &err));
    CHECK(platform::read_bytes(canonical) == second);
    write_bytes(rtc, engine_clock());
    CHECK(lib.commit(sid, working, &err));
    fs::remove(rtc);
    CHECK(lib.commit(sid, working, &err));
    CHECK(platform::read_bytes(canonical) == second);

    // Gen 1 saves never get a block.
    const fs::path red = paths.sessions() / "pokered-1" / "pokered.sav";
    write_bytes(red, make_sram(kRed, 0, 1, 0, 0));
    write_bytes(app::rtc_companion(red), engine_clock());
    CHECK(lib.commit("pokered", red, &err));
    CHECK(platform::read_bytes(lib.canonical_path("pokered")).size() == 0x8000);
}

static void test_gen2_clock_in_backups() {
    app::DataPaths paths{fresh_dir("lib-gen2-backups")};
    app::SaveLibrary lib(paths);
    std::string err, other, back;
    lib.load(&err);
    lib.set_installed({fake_game("pokecrystal")});
    const std::vector<uint8_t> a = make_gen2(true) + clock_block(5), b = make_gen2(true) + clock_block(6);
    const fs::path canonical = lib.canonical_path("pokecrystal");
    write_bytes(canonical, a);
    CHECK(lib.backup_before_session("pokecrystal", &err));
    write_bytes(canonical, b);
    const auto backups = lib.list_backups("pokecrystal");
    CHECK(backups.size() == 1);
    if (backups.empty()) return;
    CHECK(app::summarize_file(backups[0].path).valid);
    CHECK(lib.restore_backup("pokecrystal", backups[0].path, &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(canonical) == a);
    const fs::path out = fresh_dir("gen2-export") / "crystal.sav";
    CHECK(lib.export_save("pokecrystal", out, &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(out) == a);
    // Deleted and brought back, clock included.
    CHECK(lib.create_save("pokecrystal", &other, &err) == app::SaveEdit::Ok);
    CHECK(lib.delete_save("pokecrystal", &err) == app::SaveEdit::Ok);
    CHECK(lib.restore_deleted("pokecrystal", lib.list_backups("pokecrystal").front().path, &back, &err) ==
          app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(back)) == a);
    // So does moving the saves folder: one file per save.
    const fs::path to = g_tmp_root / "moved-saves-gen2";
    std::error_code ec;
    fs::remove_all(to, ec);
    app::SavesMove mv;
    CHECK(lib.move_saves(to, nullptr, &mv, &err));
    CHECK(platform::read_bytes(to / (back + ".sav")) == a);
}

// Sessions without a save change only the clock: they must not push out older progress.
static void test_gen2_backup_rotation() {
    app::DataPaths paths{fresh_dir("lib-gen2-rotation")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({fake_game("pokegold")});
    const fs::path canonical = lib.canonical_path("pokegold");
    const std::vector<uint8_t> older = make_gen2(false), newer = make_gen2(false, 1);
    write_bytes(canonical, older + clock_block());
    CHECK(lib.backup_before_session("pokegold", &err));
    for (int i = 1; i <= 12; i++) {
        write_bytes(canonical, newer + clock_block((uint8_t)i));
        CHECK(lib.backup_before_session("pokegold", &err));
    }
    auto backups = lib.list_backups("pokegold");
    CHECK(backups.size() == 2);
    if (backups.size() != 2) return;
    CHECK(platform::read_bytes(backups[0].path) == newer + clock_block(12)); // with the latest clock
    CHECK(platform::read_bytes(backups[1].path) == older + clock_block());
    // A copy without a clock never takes the clock out of a backup.
    write_bytes(canonical, newer);
    CHECK(lib.backup_before_session("pokegold", &err));
    CHECK(platform::read_bytes(lib.list_backups("pokegold")[0].path) == newer + clock_block(12));
}

// Backups from before the clock was part of the save are bare 32 KiB files.
static void test_gen2_restore_old_backup() {
    app::DataPaths paths{fresh_dir("lib-gen2-old-backup")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({fake_game("pokegold")});
    const fs::path canonical = lib.canonical_path("pokegold");
    const std::vector<uint8_t> older = make_gen2(false), newer = make_gen2(false, 1);
    write_bytes(canonical, older);
    CHECK(lib.backup_before_session("pokegold", &err));
    write_bytes(canonical, newer + clock_block());
    const fs::path bare = lib.list_backups("pokegold")[0].path;
    CHECK(lib.restore_backup("pokegold", bare, &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(canonical) == older + clock_block());
    CHECK(platform::read_bytes(bare) == older);
}

// The old clock file goes only once its clock is in the save.
static void test_gen2_fold_write_failure() {
    app::DataPaths paths{fresh_dir("lib-gen2-fold-fail")};
    std::string err;
    {
        app::SaveLibrary lib(paths);
        lib.load(&err);
        lib.set_installed({fake_game("pokegold")});
    }
    const fs::path sav = paths.saves() / "pokegold.sav", rtc = paths.saves() / "pokegold.rtc";
    const fs::path in_the_way = paths.saves() / "pokegold.sav.tmp";
    write_bytes(sav, make_gen2(false));
    write_bytes(rtc, engine_clock());
    fs::create_directories(in_the_way);
    {
        app::SaveLibrary lib(paths);
        lib.load(&err);
        CHECK(platform::read_bytes(sav) == make_gen2(false));
        CHECK(platform::read_bytes(rtc) == engine_clock());
    }
    fs::remove_all(in_the_way);
    app::SaveLibrary lib(paths);
    lib.load(&err);
    CHECK(platform::read_bytes(sav) == make_gen2(false) + clock_block());
    CHECK(!fs::exists(rtc));
}

static void test_gen2_set_aside() {
    app::DataPaths paths{fresh_dir("lib-gen2-aside")};
    app::SaveLibrary lib(paths);
    std::string err, id;
    lib.load(&err);
    lib.set_installed({fake_game("pokegold")});
    const std::vector<uint8_t> kept = make_gen2(false) + clock_block(), crash = make_gen2(false, 3);
    write_bytes(lib.canonical_path("pokegold"), kept);
    const fs::path working = paths.sessions() / "pokegold-1" / "pokegold.sav";
    const fs::path rtc = app::rtc_companion(working);

    // The working pair is set aside as it is; the canonical save is untouched.
    auto set_aside = [&](const std::vector<uint8_t>& clock) {
        write_bytes(working, crash);
        write_bytes(rtc, clock);
        const fs::path q = lib.quarantine("pokegold", "pokegold-1", working, &err);
        CHECK(!q.empty() && !fs::exists(working) && !fs::exists(rtc));
        CHECK(platform::read_bytes(q) == crash);
        CHECK(platform::read_bytes(app::rtc_companion(q)) == clock);
        CHECK(platform::read_bytes(lib.canonical_path("pokegold")) == kept);
        return q.parent_path();
    };
    // Recovering it makes one library file again.
    fs::path dir = set_aside(engine_clock(7));
    CHECK(lib.recover_quarantined(dir, &id, &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(id)) == crash + clock_block(7));
    CHECK(!fs::exists(app::rtc_companion(lib.canonical_path(id))));
    CHECK(!fs::exists(dir));
    // A damaged clock does not stop the save from coming back.
    dir = set_aside({1, 2, 3});
    CHECK(lib.recover_quarantined(dir, &id, &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(id)) == crash);
}

static void test_gen2_old_clock_files() {
    app::DataPaths paths{fresh_dir("lib-gen2-old")};
    std::string err, second;
    {
        app::SaveLibrary lib(paths);
        lib.load(&err);
        lib.set_installed({fake_game("pokegold"), fake_game("pokesilver"), fake_game("pokecrystal"), fake_game("pokered")});
        CHECK(lib.create_save("pokegold", &second, &err) == app::SaveEdit::Ok);
    }
    const fs::path s = paths.saves();
    const std::vector<uint8_t> gold = make_gen2(false), crystal = make_gen2(true), red = make_sram(kRed, 0, 1, 0, 0);
    std::vector<uint8_t> bad_magic = engine_clock();
    bad_magic[0] = 'X';
    write_bytes(s / "pokegold.sav", gold); // folded
    write_bytes(s / "pokegold.rtc", engine_clock());
    write_bytes(s / (second + ".sav"), gold); // not a clock: wrong size
    write_file(s / (second + ".rtc"), "CLOCK");
    write_bytes(s / "pokecrystal.sav", crystal); // not a clock: wrong magic
    write_bytes(s / "pokecrystal.rtc", bad_magic);
    write_bytes(s / "pokesilver.sav", gold + clock_block()); // an earlier fold stopped before removing the .rtc
    write_bytes(s / "pokesilver.rtc", engine_clock());
    write_bytes(s / "pokered.sav", red); // no clock in Gen 1
    write_bytes(s / "pokered.rtc", engine_clock());

    app::SaveLibrary lib(paths);
    lib.load(&err);
    CHECK(platform::read_bytes(s / "pokegold.sav") == gold + clock_block());
    CHECK(!fs::exists(s / "pokegold.rtc"));
    // One that cannot be folded in is moved aside once, into old-clock-files, never deleted.
    auto aside = [&] {
        std::vector<std::string> out;
        std::error_code ec;
        for (auto e = fs::directory_iterator(paths.root / "old-clock-files", ec); !ec && e != fs::directory_iterator(); e.increment(ec))
            out.push_back(platform::read_text(e->path()));
        std::sort(out.begin(), out.end());
        return out;
    };
    const std::string bad_text(bad_magic.begin(), bad_magic.end());
    CHECK(platform::read_bytes(s / (second + ".sav")) == gold);
    CHECK(!fs::exists(s / (second + ".rtc")));
    CHECK(platform::read_bytes(s / "pokecrystal.sav") == crystal);
    CHECK(!fs::exists(s / "pokecrystal.rtc"));
    CHECK((aside() == std::vector<std::string>{"CLOCK", bad_text}));
    CHECK(platform::read_bytes(s / "pokesilver.sav") == gold + clock_block());
    CHECK(!fs::exists(s / "pokesilver.rtc"));
    CHECK(platform::read_bytes(s / "pokered.sav") == red);
    CHECK(fs::exists(s / "pokered.rtc"));

    // A leftover .rtc never replaces the clock a save already has.
    write_bytes(s / "pokegold.rtc", engine_clock(30));
    app::SaveLibrary again(paths);
    again.load(&err);
    CHECK(platform::read_bytes(s / "pokegold.sav") == gold + clock_block());
    CHECK(!fs::exists(s / "pokegold.rtc"));
    const std::vector<uint8_t> e30 = engine_clock(30);
    const std::vector<std::string> now = aside();
    CHECK(now.size() == 3 && std::count(now.begin(), now.end(), std::string(e30.begin(), e30.end())) == 1);
    // Nothing more to do at the next start.
    app::SaveLibrary third(paths);
    third.load(&err);
    CHECK(aside().size() == 3 && platform::read_bytes(s / "pokegold.sav") == gold + clock_block());
}

static void test_revision_changes() {
    app::DataPaths paths{fresh_dir("lib-revision")};
    app::SaveLibrary lib(paths);
    std::string err, b, id;
    lib.load(&err);
    lib.set_installed({fake_game("pokered")});
    write_bytes(lib.canonical_path("pokered"), make_sram(kRed, 0, 1, 0, 0));
    CHECK(lib.create_save("pokered", &b, &err) == app::SaveEdit::Ok);
    uint64_t r = lib.revision();
    auto changed = [&]() {
        const bool c = lib.revision() != r;
        r = lib.revision();
        return c;
    };
    CHECK(lib.swap("pokered", "pokered") == app::SaveEdit::Ok);
    CHECK(changed());
    CHECK(lib.backup_before_session("pokered", &err));
    changed();
    write_bytes(lib.canonical_path("pokered"), make_sram(kRed, 0, 2, 0, 0));
    CHECK(lib.restore_backup("pokered", lib.list_backups("pokered").front().path, &err) == app::SaveEdit::Ok);
    CHECK(changed());
    fs::path working = paths.sessions() / "pokered-1" / "pokered.sav";
    write_bytes(working, make_sram(kRed, 0, 3, 0, 0));
    CHECK(lib.commit("pokered", working, &err));
    CHECK(changed());
    CHECK(lib.delete_save(b, &err) == app::SaveEdit::Ok);
    CHECK(changed());
    fs::path q = lib.quarantine("pokered", "pokered-1", working, &err);
    CHECK(!q.empty());
    changed();
    CHECK(lib.recover_quarantined(q.parent_path(), &id, &err) == app::SaveEdit::Ok);
    CHECK(changed());
    app::SavesMove mv;
    CHECK(lib.move_saves(g_tmp_root / "revision-moved", nullptr, &mv, &err));
    CHECK(changed());
}

static void test_cartridge_repair_on_load() {
    // A cartridge pointing at a deleted save, another at another game's save.
    app::DataPaths paths{fresh_dir("lib-repair")};
    write_file(paths.library(),
               "{\"version\":1,\"installed\":[],\"saves\":["
               "{\"id\":\"pokered\",\"gameId\":\"pokered\",\"file\":\"pokered.sav\",\"lastPlayed\":\"\","
               "\"deleted\":true,\"deletedAt\":\"2026-12-01 10:00\"},"
               "{\"id\":\"pokered-2\",\"gameId\":\"pokered\",\"file\":\"pokered-2.sav\",\"lastPlayed\":\"\"}],"
               "\"cartridges\":{\"pokered\":\"pokered\",\"pokeblue\":\"pokered-2\"},\"locks\":{}}");
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({fake_game("pokered"), fake_game("pokeblue")});
    const std::string red = lib.cartridge_save("pokered"), blue = lib.cartridge_save("pokeblue");
    CHECK(red != "pokered" && !red.empty());
    CHECK(red == "pokered-3");
    CHECK(lib.record(red) && !lib.record(red)->deleted && lib.record(red)->game_id == "pokered");
    CHECK(blue == "pokeblue");
    CHECK(lib.record(blue) && lib.record(blue)->game_id == "pokeblue");
    CHECK(lib.acquire(red, "pokered-1", paths.sessions() / "a.sav"));
    CHECK(lib.acquire(blue, "pokeblue-1", paths.sessions() / "b.sav"));
    CHECK(lib.record("pokered")->deleted); // the deleted record is kept
}

static void test_ids_skip_leftovers_and_sort() {
    app::DataPaths paths{fresh_dir("lib-ids")};
    app::SaveLibrary lib(paths);
    std::string err, id;
    lib.load(&err);
    lib.set_installed({fake_game("pokered")});
    // Files from an earlier library: their names are never reused.
    write_file(paths.saves() / "pokered-2.sav", "OLD");
    fs::create_directories(paths.saves() / "backups" / "pokered-3");
    CHECK(lib.create_save("pokered", &id, &err) == app::SaveEdit::Ok);
    CHECK(id == "pokered-4");
    CHECK(!lib.has_save_data(id));
    CHECK(platform::read_text(paths.saves() / "pokered-2.sav") == "OLD");
    // Natural order: pokered-10 after pokered-9.
    for (int i = 0; i < 8; i++) CHECK(lib.create_save("pokered", &id, &err) == app::SaveEdit::Ok);
    CHECK(id == "pokered-12");
    auto list = lib.saves_for_game("pokered");
    CHECK(list.size() == 10);
    std::vector<std::string> ids;
    for (const auto& r : list) ids.push_back(r.id);
    CHECK(ids == (std::vector<std::string>{"pokered", "pokered-4", "pokered-5", "pokered-6", "pokered-7", "pokered-8",
                                           "pokered-9", "pokered-10", "pokered-11", "pokered-12"}));
    auto pos = [&](const std::string& s) { return std::find(ids.begin(), ids.end(), s) - ids.begin(); };
    CHECK(pos("pokered-9") < pos("pokered-10"));
}

static void test_persist_failure_undoes() {
    app::DataPaths paths{fresh_dir("lib-persist-fail")};
    app::SaveLibrary lib(paths);
    std::string err, b, id;
    lib.load(&err);
    lib.set_installed({fake_game("pokered")});
    write_bytes(lib.canonical_path("pokered"), make_sram(kRed, 0, 1, 0, 0));
    CHECK(lib.create_save("pokered", &b, &err) == app::SaveEdit::Ok); // b in the cartridge
    // library.json can no longer be written: its temporary name is taken by a folder.
    fs::path tmp = paths.library();
    tmp += ".tmp";
    fs::create_directories(tmp);

    CHECK(lib.swap("pokered", "pokered") == app::SaveEdit::WriteFailed);
    CHECK(lib.cartridge_save("pokered") == b);
    CHECK(lib.create_save("pokered", &id, &err) == app::SaveEdit::WriteFailed);
    CHECK(lib.saves_for_game("pokered").size() == 2);
    CHECK(lib.cartridge_save("pokered") == b);
    fs::path in = g_tmp_root / "persist-import.sav";
    write_bytes(in, make_sram(kAsh, 0, 0, 1, 0));
    CHECK(lib.import_save("pokered", in, &id, &err) == app::SaveEdit::WriteFailed);
    CHECK(lib.saves_for_game("pokered").size() == 2);
    CHECK(!fs::exists(paths.saves() / "pokered-3.sav")); // the imported copy was taken back
    CHECK(lib.delete_save("pokered", &err) == app::SaveEdit::WriteFailed);
    CHECK(fs::exists(lib.canonical_path("pokered"))); // the file stays
    CHECK(!lib.record("pokered")->deleted);
    // What is on disk still says the same.
    app::SaveLibrary disk(paths);
    disk.load(&err);
    CHECK(disk.cartridge_save("pokered") == b);
    CHECK(disk.saves_for_game("pokered").size() == 2);

    fs::remove_all(tmp);
    CHECK(lib.delete_save("pokered", &err) == app::SaveEdit::Ok);
    CHECK(!fs::exists(paths.saves() / "pokered.sav"));
}

static void test_set_aside_prefers_sav() {
    app::DataPaths paths{fresh_dir("lib-setaside-sav")};
    app::SaveLibrary lib(paths);
    std::string err, id;
    lib.load(&err);
    lib.set_installed({fake_game("pokered")});
    const fs::path dir = paths.quarantine() / "pokered-1-20261201-120000";
    const std::vector<uint8_t> copy = make_sram(kRed, 0, 4, 0, 0);
    write_file(dir / "aaa.txt", "not the save");
    write_bytes(dir / "pokered.sav", copy);
    write_file(dir / "zzz.log", "not the save either");
    write_file(dir / "INFO.txt", "save=pokered\ninstance=pokered-1\nquarantined=2026-12-01 12:00\n");
    auto qs = lib.list_quarantined("pokered");
    CHECK(qs.size() == 1);
    if (!qs.empty()) CHECK(qs[0].file.filename() == "pokered.sav");
    CHECK(lib.recover_quarantined(dir, &id, &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(id)) == copy);
}

static void test_save_ids_and_swap() {
    app::DataPaths paths{fresh_dir("lib-swap")};
    app::SaveLibrary lib(paths);
    std::string err, b, c;
    lib.load(&err);
    lib.set_installed({fake_game("pokered"), fake_game("pokeblue")});
    const std::string a = lib.cartridge_save("pokered");
    write_bytes(lib.canonical_path(a), make_sram(kRed, 1, 1, 2, 3));
    const uint64_t rev = lib.revision();

    // New saves get <gameId>-<n> ids and go straight into the cartridge.
    CHECK(lib.create_save("pokered", &b, &err) == app::SaveEdit::Ok);
    CHECK(b == "pokered-2");
    CHECK(lib.revision() != rev);
    CHECK(lib.cartridge_save("pokered") == b);
    CHECK(lib.canonical_path(b) == paths.saves() / "pokered-2.sav");
    CHECK(!lib.has_save_data(b)); // empty: the game starts fresh
    CHECK(!lib.summarize(b).has_data);
    CHECK(lib.record(b)->game_id == "pokered");
    CHECK(lib.create_save("pokered", &c, &err) == app::SaveEdit::Ok);
    CHECK(c == "pokered-3");
    // The save that was in the cartridge stays listed.
    auto list = lib.saves_for_game("pokered");
    CHECK(list.size() == 3);
    if (list.size() == 3) CHECK(list[0].id == a && list[1].id == b && list[2].id == c);
    CHECK(lib.saves_for_game("pokeblue").size() == 1);

    // Swap is a pointer change: no file moves.
    CHECK(lib.swap("pokered", a) == app::SaveEdit::Ok);
    CHECK(lib.cartridge_save("pokered") == a);
    CHECK(lib.summarize(a).valid && lib.summarize(a).info.name == "RED");
    // A save never goes into another game's cartridge.
    CHECK(lib.swap("pokeblue", b) == app::SaveEdit::WrongGame);
    CHECK(lib.swap("pokered", "nope") == app::SaveEdit::NoSuchSave);

    // Refused while either save is held by a running game.
    CHECK(lib.acquire(a, "pokered-1", paths.sessions() / "w.sav"));
    CHECK(lib.swap("pokered", b) == app::SaveEdit::Locked);
    std::string d;
    CHECK(lib.create_save("pokered", &d, &err) == app::SaveEdit::Locked);
    CHECK(lib.saves_for_game("pokered").size() == 3); // nothing created
    lib.release(a);
    CHECK(lib.acquire(b, "pokered-1", paths.sessions() / "w.sav"));
    CHECK(lib.swap("pokered", b) == app::SaveEdit::Locked);
    CHECK(lib.cartridge_save("pokered") == a);
    lib.release(b);
    CHECK(lib.swap("pokered", b) == app::SaveEdit::Ok);

    // The index survives a reload.
    app::SaveLibrary again(paths);
    again.load(&err);
    CHECK(again.cartridge_save("pokered") == b);
    CHECK(again.saves_for_game("pokered").size() == 3);
    CHECK(again.record(c)->created.size() == 16);
}

static void test_import_export() {
    app::DataPaths paths{fresh_dir("lib-import")};
    app::SaveLibrary lib(paths);
    std::string err, id;
    lib.load(&err);
    lib.set_installed({fake_game("pokered")});
    fs::path in = g_tmp_root / "import-files";

    // Wrong size, bad checksum, missing file: nothing created.
    write_file(in / "short.sav", std::string(1000, 'x'));
    CHECK(lib.import_save("pokered", in / "short.sav", &id, &err) == app::SaveEdit::WrongSize);
    std::vector<uint8_t> bad = make_sram(kRed, 0, 0, 1, 0);
    bad[0x2700] ^= 0x10;
    write_bytes(in / "bad.sav", bad);
    CHECK(lib.import_save("pokered", in / "bad.sav", &id, &err) == app::SaveEdit::BadChecksum);
    CHECK(lib.import_save("pokered", in / "missing.sav", &id, &err) == app::SaveEdit::Unreadable);
    CHECK(lib.saves_for_game("pokered").size() == 1);
    CHECK(lib.cartridge_save("pokered") == "pokered");

    // A good save becomes a new save in the cartridge, byte for byte.
    std::vector<uint8_t> good = make_sram(kAsh, 0x03, 0, 17, 9);
    write_bytes(in / "emulator red.sav", good);
    CHECK(lib.import_save("pokered", in / "emulator red.sav", &id, &err) == app::SaveEdit::Ok);
    CHECK(lib.cartridge_save("pokered") == id);
    CHECK(lib.record(id)->imported_from == "emulator red.sav");
    CHECK(platform::read_bytes(lib.canonical_path(id)) == good);
    auto sum = lib.summarize(id);
    CHECK(sum.valid && sum.info.name == "Ash19" && sum.info.badges == 2 && sum.info.minutes == 17);
    CHECK(lib.saves_for_game("pokered").size() == 2);

    // Import while the cartridge's save is in use: refused, nothing created.
    CHECK(lib.acquire(id, "pokered-1", paths.sessions() / "w.sav"));
    std::string id2;
    CHECK(lib.import_save("pokered", in / "emulator red.sav", &id2, &err) == app::SaveEdit::Locked);
    CHECK(lib.saves_for_game("pokered").size() == 2);

    // Export is read-only: allowed while in use, and the file equals the canonical bytes.
    fs::path out = g_tmp_root / "export-files" / "red.sav";
    CHECK(lib.export_save(id, out, &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(out) == good);
    lib.release(id);
    // A save with no data has nothing to export.
    CHECK(lib.export_save("pokered", out, &err) == app::SaveEdit::NoData);
    CHECK(platform::read_bytes(out) == good);
    // Write failure is reported (the target is a folder).
    fs::create_directories(g_tmp_root / "export-files" / "adir.sav");
    CHECK(lib.export_save(id, g_tmp_root / "export-files" / "adir.sav", &err) == app::SaveEdit::WriteFailed);
}

static void test_backups() {
    app::DataPaths paths{fresh_dir("lib-backups")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({fake_game("pokered")});
    const std::string sid = lib.cartridge_save("pokered");

    // No save yet: nothing to back up, and that is fine.
    CHECK(lib.backup_before_session(sid, &err));
    CHECK(lib.list_backups(sid).empty());

    // 11 sessions, each ending with a different save: exactly 10 backups, oldest dropped.
    std::vector<std::vector<uint8_t>> versions;
    for (int i = 0; i < 11; i++) {
        versions.push_back(make_sram(kRed, 0, 0, i, 0));
        write_bytes(lib.canonical_path(sid), versions.back());
        CHECK(lib.backup_before_session(sid, &err));
    }
    auto list = lib.list_backups(sid);
    CHECK((int)list.size() == app::SaveLibrary::kBackupsKept);
    if (list.size() == 10) {
        CHECK(platform::read_bytes(list.front().path) == versions[10]); // newest first
        CHECK(platform::read_bytes(list.back().path) == versions[1]);   // versions[0] dropped
        CHECK(list.front().path.parent_path() == paths.saves() / "backups" / sid);
        CHECK(list.front().when.size() == 19);
    }
    // Identical to the newest backup: skipped.
    CHECK(lib.backup_before_session(sid, &err));
    CHECK(lib.list_backups(sid).size() == 10);
    CHECK(platform::read_bytes(lib.list_backups(sid).front().path) == versions[10]);

    // Restore the oldest backup: canonical equals it, and the replaced save is the newest backup.
    write_bytes(lib.canonical_path(sid), make_sram(kAsh, 0, 9, 9, 9));
    const std::vector<uint8_t> replaced = platform::read_bytes(lib.canonical_path(sid));
    const fs::path oldest = lib.list_backups(sid).back().path;
    CHECK(lib.restore_backup(sid, oldest, &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(sid)) == versions[1]); // read before it was rotated out
    list = lib.list_backups(sid);
    CHECK(list.size() == 10);
    if (!list.empty()) CHECK(platform::read_bytes(list.front().path) == replaced);
    // ...so the restore can be undone.
    CHECK(lib.restore_backup(sid, list.front().path, &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(sid)) == replaced);

    // Refused while the save is in use.
    CHECK(lib.acquire(sid, "pokered-1", paths.sessions() / "w.sav"));
    CHECK(lib.restore_backup(sid, list.back().path, &err) == app::SaveEdit::Locked);
    CHECK(platform::read_bytes(lib.canonical_path(sid)) == replaced);
    lib.release(sid);
    CHECK(lib.restore_backup(sid, paths.saves() / "nope.sav", &err) == app::SaveEdit::Unreadable);

    // Files in the backups folder that are not backups are never touched.
    write_file(lib.backups_dir(sid) / "notes.txt", "mine");
    for (int i = 0; i < 3; i++) {
        write_bytes(lib.canonical_path(sid), make_sram(kRed, 0, 1, i, 1));
        CHECK(lib.backup_before_session(sid, &err));
    }
    CHECK(lib.list_backups(sid).size() == 10);
    CHECK(platform::read_text(lib.backups_dir(sid) / "notes.txt") == "mine");
}

static void test_backup_failure_does_not_block() {
    app::DataPaths paths{fresh_dir("lib-backup-fail")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({fake_game("pokered")});
    const std::string sid = lib.cartridge_save("pokered");
    const std::vector<uint8_t> bytes = make_sram(kRed, 0, 1, 2, 3);
    write_bytes(lib.canonical_path(sid), bytes);
    // A plain file where the backups folder should be: the backup cannot be written.
    write_file(lib.backups_dir(sid), "in the way");

    // The session order: acquire, back up (fails, reported), then the working copy as usual.
    const fs::path working = paths.sessions() / "pokered-1" / "pokered.sav";
    CHECK(lib.acquire(sid, "pokered-1", working));
    err.clear();
    CHECK(!lib.backup_before_session(sid, &err));
    CHECK(!err.empty());
    std::string perr;
    CHECK(lib.prepare_working_copy(sid, working, &perr));
    CHECK(platform::read_bytes(working) == bytes);
    CHECK(platform::read_bytes(lib.canonical_path(sid)) == bytes);
    lib.release(sid);
}

static void test_recover_quarantined() {
    app::DataPaths paths{fresh_dir("lib-recover")};
    app::SaveLibrary lib(paths);
    std::string err, id;
    lib.load(&err);
    lib.set_installed({fake_game("pokered"), fake_game("pokeblue")});
    write_bytes(lib.canonical_path("pokered"), make_sram(kRed, 0, 1, 0, 0));
    const std::vector<uint8_t> crash = make_sram(kRed, 1, 2, 0, 0);
    fs::path working = paths.sessions() / "pokered-1" / "pokered.sav";
    write_bytes(working, crash);
    fs::path q = lib.quarantine("pokered", "pokered-1", working, &err);
    CHECK(!q.empty());

    auto qs = lib.list_quarantined("pokered");
    CHECK(qs.size() == 1);
    CHECK(lib.list_quarantined("pokeblue").empty());
    if (qs.size() == 1) {
        CHECK(qs[0].save_id == "pokered");
        CHECK(qs[0].when.size() == 16);
        // Keep as a new save: a normal save of that game, never overwriting.
        CHECK(lib.recover_quarantined(qs[0].dir, &id, &err) == app::SaveEdit::Ok);
        CHECK(id == "pokered-2");
        CHECK(platform::read_bytes(lib.canonical_path(id)) == crash);
        CHECK(lib.summarize("pokered").info.hours == 1); // the old save is untouched
        CHECK(lib.cartridge_save("pokered") == "pokered");
        CHECK(!fs::exists(qs[0].dir)); // recovered copies leave quarantine/
        CHECK(lib.list_quarantined("pokered").empty());
    }

    // An unreadable (empty) copy: message, nothing created.
    fs::path broken = paths.quarantine() / "pokeblue-1-20260101-000000";
    write_file(broken / "pokeblue.sav", "");
    write_file(broken / "INFO.txt", "save=pokeblue\ninstance=pokeblue-1\nquarantined=2026-01-01 00:00\n");
    CHECK(lib.list_quarantined("pokeblue").size() == 1);
    CHECK(lib.recover_quarantined(broken, &id, &err) == app::SaveEdit::Unreadable);
    CHECK(lib.saves_for_game("pokeblue").size() == 1);
    CHECK(fs::exists(broken));
}

static void test_delete_save() {
    app::DataPaths paths{fresh_dir("lib-delete")};
    app::SaveLibrary lib(paths);
    std::string err, b, back;
    lib.load(&err);
    lib.set_installed({fake_game("pokered")});
    const std::vector<uint8_t> a_bytes = make_sram(kRed, 0, 3, 0, 0);
    write_bytes(lib.canonical_path("pokered"), a_bytes);
    CHECK(lib.create_save("pokered", &b, &err) == app::SaveEdit::Ok); // b is in the cartridge now

    // In a cartridge or locked: refused.
    CHECK(lib.delete_save(b, &err) == app::SaveEdit::InCartridge);
    CHECK(lib.acquire("pokered", "pokered-1", paths.sessions() / "w.sav"));
    CHECK(lib.delete_save("pokered", &err) == app::SaveEdit::Locked);
    lib.release("pokered");

    // Not in a cartridge, not locked: gone from the list, its bytes kept as its newest backup.
    CHECK(lib.delete_save("pokered", &err) == app::SaveEdit::Ok);
    CHECK(!fs::exists(paths.saves() / "pokered.sav"));
    auto list = lib.saves_for_game("pokered");
    CHECK(list.size() == 1 && list[0].id == b);
    auto backups = lib.list_backups("pokered");
    CHECK(backups.size() == 1);
    if (!backups.empty()) CHECK(platform::read_bytes(backups[0].path) == a_bytes);
    CHECK(lib.delete_save("pokered", &err) == app::SaveEdit::NoSuchSave);
    CHECK(!lib.acquire("pokered", "pokered-1", paths.sessions() / "w.sav"));

    // Listed under "Deleted saves" and restorable as a new save.
    auto deleted = lib.deleted_saves("pokered");
    CHECK(deleted.size() == 1 && deleted[0].id == "pokered" && deleted[0].deleted_at.size() == 16);
    if (!backups.empty()) {
        CHECK(lib.restore_deleted("pokered", backups[0].path, &back, &err) == app::SaveEdit::Ok);
        CHECK(back == "pokered-3");
        CHECK(platform::read_bytes(lib.canonical_path(back)) == a_bytes);
    }
    // A new save never reuses a deleted save's id; a reload keeps it deleted.
    app::SaveLibrary again(paths);
    again.load(&err);
    CHECK(again.record("pokered")->deleted);
    CHECK(again.saves_for_game("pokered").size() == 2);
    CHECK(again.deleted_saves("pokered").size() == 1);
    again.set_installed({fake_game("pokered")}); // the cartridge keeps its save
    CHECK(again.cartridge_save("pokered") == b);

    // An empty save deleted with no backups is simply gone.
    std::string e;
    CHECK(lib.create_save("pokered", &e, &err) == app::SaveEdit::Ok);
    CHECK(lib.swap("pokered", b) == app::SaveEdit::Ok);
    CHECK(lib.delete_save(e, &err) == app::SaveEdit::Ok);
    CHECK(lib.deleted_saves("pokered").size() == 1);
}

static void test_old_library_json() {
    // A library.json written before saves could be many per game.
    app::DataPaths paths{fresh_dir("lib-old")};
    write_file(paths.library(),
               "{\n  \"version\": 1,\n  \"installed\": [{\"id\": \"pokered\"}],\n"
               "  \"saves\": [{\"id\": \"pokered\", \"gameId\": \"pokered\", \"file\": \"pokered.sav\", "
               "\"lastPlayed\": \"2026-11-30 21:00\"}],\n"
               "  \"cartridges\": {\"pokered\": \"pokered\"},\n  \"locks\": {}\n}\n");
    const std::vector<uint8_t> bytes = make_sram(kRed, 0x01, 4, 5, 6);
    write_bytes(paths.saves() / "pokered.sav", bytes);
    app::SaveLibrary lib(paths);
    std::string err;
    CHECK(lib.load(&err).empty());
    CHECK(err.empty());
    lib.set_installed({fake_game("pokered")});
    CHECK(lib.cartridge_save("pokered") == "pokered");
    auto rec = lib.record("pokered");
    CHECK(rec && rec->file == "pokered.sav" && rec->last_played == "2026-11-30 21:00" && !rec->deleted);
    CHECK(platform::read_bytes(lib.canonical_path("pokered")) == bytes);
    CHECK(lib.summarize("pokered").info.badges == 1);
    CHECK(lib.saves_for_game("pokered").size() == 1);
    // And it is written back in a form that loads the same.
    app::SaveLibrary again(paths);
    again.load(&err);
    CHECK(again.record("pokered")->last_played == "2026-11-30 21:00");
}

// A data folder left by the app's earlier recompiled games: its config, its library with a clock
// file beside a Gen 2 save, a stale lock whose copy has the engine's clock, and a save whose game
// has no ROM. All of it still loads.
static void test_old_data_folder() {
    const fs::path root = fresh_dir("old-data-folder");
    app::DataPaths paths{root};
    write_file(root / "config.json",
               "{\"profileName\":\"Sata\",\"installRoot\":\"D:\\\\games\\\\poke-vault\\\\app\",\"theme\":\"ultraball\","
               "\"appVolume\":55,\"lastAppVolume\":55}");
    app::Config c;
    std::string err;
    CHECK(app::load_config(root / "config.json", &c, &err));
    CHECK(c.profile_name == "Sata" && c.theme == "ultraball" && c.app_volume == 55 && c.last_app_volume == 55);
    CHECK(c.old_games_folder == "D:\\games\\poke-vault\\app"); // only to say it is no longer used
    CHECK(app::save_config(root / "config.json", c, &err));
    CHECK(platform::read_text(root / "config.json").find("installRoot") == std::string::npos);
    app::Config again;
    CHECK(app::load_config(root / "config.json", &again, &err) && again.old_games_folder.empty() && again.theme == "ultraball");

    const fs::path session = paths.sessions() / "pokesilver-3";
    const fs::path working = session / "pokesilver.sav";
    std::string lock_path = platform::path_utf8(working);
    std::string escaped;
    for (char ch : lock_path) {
        if (ch == '\\' || ch == '"') escaped += '\\';
        escaped += ch;
    }
    write_file(paths.library(),
               "{\"version\": 1, \"installed\": [{\"id\": \"pokered\"}, {\"id\": \"pokegold\"}, {\"id\": \"pokesilver\"}, {\"id\": \"pokecrystal\"}],\n"
               " \"saves\": [{\"id\": \"pokered\", \"gameId\": \"pokered\", \"file\": \"pokered.sav\", \"lastPlayed\": \"2026-10-01 20:00\"},\n"
               "  {\"id\": \"pokecrystal\", \"gameId\": \"pokecrystal\", \"file\": \"pokecrystal.sav\", \"lastPlayed\": \"2026-10-04 20:00\"},\n"
               "  {\"id\": \"pokegold\", \"gameId\": \"pokegold\", \"file\": \"pokegold.sav\", \"lastPlayed\": \"2026-10-02 20:00\"},\n"
               "  {\"id\": \"pokesilver\", \"gameId\": \"pokesilver\", \"file\": \"pokesilver.sav\", \"lastPlayed\": \"2026-10-03 20:00\"}],\n"
               " \"cartridges\": {\"pokered\": \"pokered\", \"pokegold\": \"pokegold\", \"pokesilver\": \"pokesilver\", \"pokecrystal\": \"pokecrystal\"},\n"
               " \"locks\": {\"pokesilver\": {\"instanceId\": \"pokesilver-3\", \"working\": \"" + escaped + "\"}}}\n");
    const auto red = make_sram(kRed, 0x01, 4, 5, 6), gold = make_gen2(false), silver = make_gen2(false, 3);
    write_bytes(paths.saves() / "pokered.sav", red);
    write_bytes(paths.saves() / "pokegold.sav", gold);
    write_bytes(paths.saves() / "pokegold.rtc", engine_clock()); // the clock beside the save
    write_bytes(paths.saves() / "pokesilver.sav", silver);
    const auto crystal = make_gen2(true) + clock_block(9); // already has its clock...
    write_bytes(paths.saves() / "pokecrystal.sav", crystal);
    write_bytes(paths.saves() / "pokecrystal.rtc", engine_clock()); // ...and an old clock file beside it
    write_bytes(working, make_gen2(false, 4));
    write_bytes(app::rtc_companion(working), engine_clock(7)); // the engine's clock in the session

    app::SaveLibrary lib(paths);
    const auto quarantined = lib.load(&err);
    CHECK(err.empty());
    // The clock moved into Gold's save; the stale lock's copy was set aside with its clock.
    CHECK(platform::read_bytes(lib.canonical_path("pokegold")) == gold + clock_block());
    CHECK(!fs::exists(paths.saves() / "pokegold.rtc"));
    // Crystal keeps its own clock; the old file is moved aside once, never deleted.
    CHECK(platform::read_bytes(lib.canonical_path("pokecrystal")) == crystal);
    CHECK(!fs::exists(paths.saves() / "pokecrystal.rtc"));
    std::vector<fs::path> aside;
    std::error_code ec;
    for (auto e = fs::directory_iterator(root / "old-clock-files", ec); !ec && e != fs::directory_iterator(); e.increment(ec))
        aside.push_back(e->path());
    CHECK(aside.size() == 1 && platform::read_bytes(aside[0]) == engine_clock());
    CHECK(lib.list_quarantined("pokecrystal").empty()); // not offered as a set-aside save
    CHECK(quarantined.size() == 1 && !lib.is_locked("pokesilver"));
    CHECK(platform::read_bytes(lib.canonical_path("pokesilver")) == silver);
    if (quarantined.size() == 1) {
        CHECK(fs::exists(app::rtc_companion(quarantined[0])));
        std::string id;
        CHECK(lib.recover_quarantined(quarantined[0].parent_path(), &id, &err) == app::SaveEdit::Ok);
        std::vector<uint8_t> back, block;
        app::gen2::BlockClock clock;
        CHECK(app::gen2::split(platform::read_bytes(lib.canonical_path(id)), &back, &block) && back == make_gen2(false, 4) &&
              app::gen2::read_block(block, &clock));
    }
    // Only Red's ROM is in the ROMs folder: Gold's and Silver's saves still show.
    app::InstalledGame r = fake_game("pokered");
    r.source = app::RomSource{"roms/red.gb", "", std::string(40, 'a')};
    lib.set_installed({r});
    CHECK(lib.record("pokegold") && !lib.record("pokegold")->deleted);
    CHECK(lib.saves_for_game("pokered").size() == 1 && lib.saves_for_game("pokegold").size() == 1);
    CHECK(lib.saves_for_game("pokesilver").size() == 2); // its save and the recovered copy
    CHECK(lib.saves_for_game("pokecrystal").size() == 1);
    CHECK(lib.list_quarantined("pokesilver").empty()); // recovered
    CHECK(lib.summarize("pokegold").valid && lib.summarize("pokered").info.badges == 1);
    CHECK(lib.summarize("pokesilver").valid && lib.summarize("pokecrystal").valid);
    CHECK(platform::read_bytes(lib.canonical_path("pokered")) == red && platform::read_bytes(lib.canonical_path("pokesilver")) == silver);
    // A second start finds nothing more to fold or move.
    {
        app::SaveLibrary lib2(paths);
        CHECK(lib2.load(&err).empty() && err.empty());
        CHECK(platform::read_bytes(lib2.canonical_path("pokegold")) == gold + clock_block());
        CHECK(platform::read_bytes(lib2.canonical_path("pokecrystal")) == crystal);
        size_t n = 0;
        for (auto e = fs::directory_iterator(root / "old-clock-files", ec); !ec && e != fs::directory_iterator(); e.increment(ec)) n++;
        CHECK(n == 1);
    }
    // The next session of Gold gets the core's clock file.
    const fs::path next = paths.sessions() / "pokegold-1" / "saves" / "Pokemon - Gold Version.srm";
    CHECK(lib.prepare_working_copy("pokegold", next, &err));
    CHECK(platform::read_bytes(next) == gold && platform::read_bytes(app::rtc_companion(next)).size() == 8);
}

// Holds a folder's files as they are: on Windows open, so they can be neither renamed nor deleted;
// elsewhere the folder itself is read-only.
struct HeldFolder {
    fs::path dir;
    std::vector<std::ifstream> open;
    explicit HeldFolder(const fs::path& d) : dir(d) {
#ifdef _WIN32
        for (const auto& e : fs::directory_iterator(dir))
            if (e.is_regular_file()) open.emplace_back(e.path(), std::ios::binary);
#else
        fs::permissions(dir, fs::perms::owner_read | fs::perms::owner_exec);
#endif
    }
    ~HeldFolder() {
#ifndef _WIN32
        std::error_code ec;
        fs::permissions(dir, fs::perms::owner_all, ec);
#endif
    }
};

// The move fails at its last step and the new folder cannot be put back: what stays there is told,
// nothing is lost on either side, and the saves stay in use where they were.
static void test_move_saves_undo_incomplete() {
    app::DataPaths paths{fresh_dir("data-move-undo")};
    std::string err;
    const fs::path to = fresh_dir("moved-saves-undo").lexically_normal();
    write_file(to / "pokered.sav", "OTHER-RED");
    app::SavesMove mv;
    {
        app::SaveLibrary lib(paths);
        lib.load(&err);
        lib.set_installed({fake_game("pokered"), fake_game("pokeblue")});
        write_file(lib.canonical_path("pokered"), "RED");
        write_file(lib.canonical_path("pokeblue"), "BLUE");
        // Undone in full: nothing to tell.
        CHECK(!lib.move_saves(to, [] { return false; }, &mv, &err));
        CHECK(mv.undone());
        std::unique_ptr<HeldFolder> held;
        CHECK(!lib.move_saves(to, [&] { held = std::make_unique<HeldFolder>(to); return false; }, &mv, &err));
        held.reset();
        CHECK(!err.empty());
        CHECK(!mv.undone());
        CHECK(mv.still_renamed.size() == 1);
        if (mv.still_renamed.size() == 1) {
            CHECK(mv.still_renamed[0].was == to / "pokered.sav");
            CHECK(platform::read_text(mv.still_renamed[0].file) == "OTHER-RED");
        }
        CHECK(mv.copies_left.size() == 2);
        for (const fs::path& f : mv.copies_left) CHECK(fs::exists(f));
        CHECK(mv.moved == 0 && mv.backups.empty() && mv.left_behind.empty());
        CHECK(lib.saves_folder() == paths.saves());
    }
    // Opened again: the saves are where they were, whole.
    app::SaveLibrary lib(paths);
    lib.load(&err);
    lib.set_installed({fake_game("pokered"), fake_game("pokeblue")});
    CHECK(platform::read_text(lib.canonical_path("pokered")) == "RED");
    CHECK(platform::read_text(lib.canonical_path("pokeblue")) == "BLUE");
    // The next try works, and keeps every file of the new folder under a name of its own.
    CHECK(lib.move_saves(to, nullptr, &mv, &err));
    CHECK(mv.undone() && mv.moved == 2);
    CHECK(platform::read_text(to / "pokered.sav") == "RED" && platform::read_text(to / "pokeblue.sav") == "BLUE");
    int others = 0;
    for (const auto& e : fs::directory_iterator(to)) others += platform::read_text(e.path()) == "OTHER-RED";
    CHECK(others == 1);
}

// Moved, but the originals cannot be deleted: told, and the new folder is the one in use.
static void test_move_saves_originals_stay() {
    app::DataPaths paths{fresh_dir("data-move-originals")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({fake_game("pokered")});
    write_file(lib.canonical_path("pokered"), "RED");
    const fs::path from = lib.saves_folder(), to = fresh_dir("moved-saves-originals").lexically_normal();
    app::SavesMove mv;
    {
        std::unique_ptr<HeldFolder> held;
        CHECK(lib.move_saves(to, [&] { held = std::make_unique<HeldFolder>(from); return true; }, &mv, &err));
    }
    CHECK(mv.moved == 1 && mv.undone());
    CHECK(mv.left_behind == (std::vector<fs::path>{from / "pokered.sav"}));
    CHECK(platform::read_text(from / "pokered.sav") == "RED" && platform::read_text(to / "pokered.sav") == "RED");
    CHECK(lib.saves_folder() == to);
}

// The slow copies are made ahead, off the window's thread; the move takes only those that still match.
static void test_move_saves_copied_ahead() {
    app::DataPaths paths{fresh_dir("data-move-ahead")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({fake_game("pokered"), fake_game("pokeblue")});
    write_bytes(lib.canonical_path("pokered"), make_sram(kRed, 0, 1, 0, 0));
    CHECK(lib.backup_before_session("pokered", &err));
    write_bytes(lib.canonical_path("pokeblue"), make_sram(kAsh, 0, 1, 0, 0));
    const fs::path to = fresh_dir("moved-ahead").lexically_normal();
    auto files = [&] { return std::distance(fs::recursive_directory_iterator(to), fs::recursive_directory_iterator()); };
    const fs::path red = to / "pokered.sav.moving", blue = to / "pokeblue.sav.moving";
    // Stopped half way, or after the last copy: nothing of it stays, and the saves are untouched.
    lib.copy_ahead(to, [](int done, int) { return done < 2; });
    CHECK(files() == 0);
    int asked = 0, total = 0;
    lib.copy_ahead(to, [&](int done, int of) { return asked = done + 1, total = of, true; });
    CHECK(asked == 3 && total == 3 && fs::exists(red) && fs::exists(blue));
    CHECK(lib.saves_folder() == paths.saves());
    lib.copy_ahead(to, [](int, int) { return false; });
    CHECK(files() == 0);
    // One save changes after it was copied: that one is copied again, the other copy is used as it is.
    lib.copy_ahead(to, [](int, int) { return true; });
    std::error_code ec;
    const auto old_time = fs::last_write_time(blue, ec) - std::chrono::hours(5);
    fs::last_write_time(blue, old_time, ec);
    fs::last_write_time(red, old_time, ec);
    const auto newer = make_sram(kRed, 0, 2, 0, 0);
    write_bytes(lib.canonical_path("pokered"), newer);
    app::SavesMove mv;
    CHECK(lib.move_saves(to, nullptr, &mv, &err));
    CHECK(mv.moved == 2 && mv.moved_backups == 1);
    CHECK(platform::read_bytes(to / "pokered.sav") == newer);
    CHECK(fs::last_write_time(to / "pokeblue.sav", ec) == old_time);
    CHECK(fs::last_write_time(to / "pokered.sav", ec) != old_time);
    CHECK(!fs::exists(red) && !fs::exists(blue));
    // Not onto itself, and not while a game has a save.
    int called = 0;
    lib.copy_ahead(to, [&](int, int) { return called++, true; });
    CHECK(lib.acquire("pokered", "pokered-1", paths.sessions() / "x.sav"));
    lib.copy_ahead(paths.root / "again", [&](int, int) { return called++, true; });
    CHECK(called == 0);
}

static void test_move_saves_carries_backups() {
    app::DataPaths paths{fresh_dir("lib-move-backups")};
    app::SaveLibrary lib(paths);
    std::string err, b;
    lib.load(&err);
    lib.set_installed({fake_game("pokered")});
    write_bytes(lib.canonical_path("pokered"), make_sram(kRed, 0, 1, 0, 0));
    CHECK(lib.backup_before_session("pokered", &err));
    write_bytes(lib.canonical_path("pokered"), make_sram(kRed, 0, 2, 0, 0));
    CHECK(lib.backup_before_session("pokered", &err));
    CHECK(lib.create_save("pokered", &b, &err) == app::SaveEdit::Ok);
    write_bytes(lib.canonical_path(b), make_sram(kAsh, 0, 1, 0, 0));
    CHECK(lib.backup_before_session(b, &err));
    const auto before = lib.list_backups("pokered");
    CHECK(before.size() == 2);

    fs::path to = g_tmp_root / "moved-with-backups";
    std::error_code ec;
    fs::remove_all(to, ec);
    // The new folder already has a backup with the same name as one of ours.
    const fs::path clash = to / "backups" / "pokered" / before.front().path.filename();
    write_file(clash, "THEIRS");

    app::SavesMove mv;
    CHECK(lib.move_saves(to, nullptr, &mv, &err));
    CHECK(mv.moved == 2);
    CHECK(mv.moved_backups == 3);
    CHECK(mv.backups.size() == 1); // the clashing file, renamed
    auto after = lib.list_backups("pokered");
    CHECK(after.size() == 2);
    if (after.size() == 2) {
        CHECK(after[0].path.parent_path() == to / "backups" / "pokered");
        CHECK(platform::read_bytes(after[0].path) == platform::read_bytes(lib.canonical_path("pokered")));
    }
    CHECK(lib.list_backups(b).size() == 1);
    CHECK(!fs::exists(paths.default_saves() / "backups")); // emptied folders removed too
    if (!mv.backups.empty()) CHECK(platform::read_text(mv.backups[0]) == "THEIRS");
    // New backups go to the new folder.
    write_bytes(lib.canonical_path("pokered"), make_sram(kRed, 0, 3, 0, 0));
    CHECK(lib.backup_before_session("pokered", &err));
    CHECK(lib.list_backups("pokered").size() == 3);
    CHECK(lib.backups_dir("pokered") == to / "backups" / "pokered");
}

static void test_atomic_write() {
    fs::path d = fresh_dir("atomic");
    std::string err;
    CHECK(platform::write_text_atomic(d / "a.json", "one", &err));
    CHECK(platform::write_text_atomic(d / "a.json", "two", &err));
    CHECK(platform::read_text(d / "a.json") == "two");
    CHECK(!fs::exists(d / "a.json.tmp"));
}

// --- config -----------------------------------------------------------------

static void test_config() {
    fs::path d = fresh_dir("config");
    app::Config c;
    std::string err;
    CHECK(!app::load_config(d / "config.json", &c, &err)); // first launch
    c.profile_name = "\xE3\x82\xB5\xE3\x82\xBF"; // サタ
    c.theme = "ultraball";
    c.ui_sounds = false;
    CHECK(c.app_volume == 80 && c.last_app_volume == 80);
    c.app_volume = 0;
    c.last_app_volume = 35;
    c.bindings.key[(int)app::GbButton::A] = 'K';
    c.saves_dir = "E:\\\xE3\x82\xBB\xE3\x83\xBC\xE3\x83\x96"; // E:\セーブ
    CHECK(app::save_config(d / "config.json", c, &err));
    app::Config back;
    CHECK(app::load_config(d / "config.json", &back, &err));
    CHECK(back.profile_name == c.profile_name);
    CHECK(back.theme == "ultraball");
    CHECK(!back.ui_sounds);
    CHECK(back.bindings.key[(int)app::GbButton::A] == 'K');
    CHECK(back.saves_dir == c.saves_dir);
    CHECK(back.app_volume == 0 && back.last_app_volume == 35);

    // A hand-edited config cannot bind reserved keys.
    write_file(d / "config.json",
               "{\"profileName\":\"Sata\",\"gameVolume\":37,\"stadiumVolume\":52,\"bindings\":{\"keyboard\":{\"a\":112,\"b\":27,\"start\":13}}}");
    CHECK(app::load_config(d / "config.json", &back, &err));
    CHECK(back.bindings.key[(int)app::GbButton::A] == app::kNoBinding);
    CHECK(back.bindings.key[(int)app::GbButton::B] == app::kNoBinding);
    CHECK(back.bindings.key[(int)app::GbButton::Start] == app::vk::Enter);
    CHECK(back.app_volume == 37 && back.last_app_volume == 37); // legacy Game Boy level

    std::string t;
    CHECK(app::check_profile_name("   ", &t) == app::NameCheck::Empty);
    CHECK(app::check_profile_name("\xE3\x80\x80", &t) == app::NameCheck::Empty); // ideographic space only
    CHECK(app::check_profile_name("  Sata ", &t) == app::NameCheck::Ok && t == "Sata");
    CHECK(app::check_profile_name("ABCDEFGHIJKLM", &t) == app::NameCheck::TooLong);
    // 12 Japanese characters fit (length counts characters, not bytes).
    CHECK(app::check_profile_name("\xE3\x81\x82\xE3\x81\x82\xE3\x81\x82\xE3\x81\x82\xE3\x81\x82\xE3\x81\x82"
                                  "\xE3\x81\x82\xE3\x81\x82\xE3\x81\x82\xE3\x81\x82\xE3\x81\x82\xE3\x81\x82",
                                  &t) == app::NameCheck::Ok);
}


static fs::path find_broken(const fs::path& dir, const std::string& prefix) {
    for (const auto& e : fs::directory_iterator(dir))
        if (e.path().filename().string().rfind(prefix, 0) == 0) return e.path();
    return {};
}

static void test_config_hand_edited() {
    fs::path d = fresh_dir("config_hand");
    app::Config c;
    std::string err;
    // Keyboard: the same key twice keeps only the first button. XInput: a duplicate
    // and an out-of-range code are dropped. Controller index out of range: none chosen.
    write_file(d / "config.json",
               "{\"profileName\":\"Sata\",\"bindings\":{\"keyboard\":{\"a\":88,\"b\":88},"
               "\"xinput\":{\"a\":13,\"b\":13,\"start\":999}},"
               "\"controller\":{\"kind\":\"xinput\",\"index\":7},\"gameVolume\":1e300}");
    CHECK(app::load_config(d / "config.json", &c, &err));
    CHECK(c.bindings.key[(int)app::GbButton::A] == 88);
    CHECK(c.bindings.key[(int)app::GbButton::B] == app::kNoBinding);
    CHECK(c.bindings.xinput[(int)app::GbButton::A] == 13);
    CHECK(c.bindings.xinput[(int)app::GbButton::B] == app::kNoBinding);
    CHECK(c.bindings.xinput[(int)app::GbButton::Start] == app::kNoBinding);
    CHECK(c.controller.index == -1);
    CHECK(c.app_volume == 80); // 1e300 is not an int: default kept

    write_file(d / "config.json", "{\"profileName\":\"Sata\",\"controller\":{\"kind\":\"generic\",\"index\":7}}");
    CHECK(app::load_config(d / "config.json", &c, &err));
    CHECK(c.controller.index == 7 && c.controller.kind == app::ControllerKind::Generic);

    // Mixed ASCII and ideographic spaces are all trimmed.
    std::string t;
    CHECK(app::check_profile_name(" \xE3\x80\x80 Sata\xE3\x80\x80 \xE3\x80\x80", &t) == app::NameCheck::Ok && t == "Sata");
}

static void test_config_broken_moved_aside() {
    fs::path d = fresh_dir("config_broken");
    write_file(d / "config.json", "{ this is not json");
    app::Config c;
    std::string err;
    bool ok = true;
    try {
        ok = app::load_config(d / "config.json", &c, &err);
    } catch (...) {
        CHECK(!"load_config threw");
    }
    CHECK(!ok);
    CHECK(!err.empty());
    CHECK(c.theme == "pokeball" && c.profile_name.empty()); // defaults
    CHECK(!fs::exists(d / "config.json"));
    fs::path aside = find_broken(d, "config.json.broken-");
    CHECK(!aside.empty());
    if (!aside.empty()) CHECK(platform::read_text(aside) == "{ this is not json");
}

static void test_library_broken_moved_aside() {
    app::DataPaths paths{fresh_dir("library_broken")};
    write_file(paths.library(), "\x01junk{{{");
    app::SaveLibrary lib(paths);
    std::string err;
    try {
        lib.load(&err);
    } catch (...) {
        CHECK(!"load threw");
    }
    CHECK(!err.empty());
    fs::path aside = find_broken(paths.root, "library.json.broken-");
    CHECK(!aside.empty());
    if (!aside.empty()) CHECK(platform::read_text(aside) == "\x01junk{{{");
}

static void test_session_save_policy() {
    using app::SessionEnd;
    // Closing the window allows for all of a game's turn off.
    for (int paks : {0, 4}) {
        const app::OffTimes t = app::off_times(true, true);
        CHECK(app::closing_budget_ms(true, paks) >= t.flush + t.exit + (paks ? 500 : 0));
    }
    // It also allows for a slow but working quit, and for the store after it.
    for (bool own : {false, true}) {
        const app::OffTimes t = app::off_times(own, true);
        CHECK(app::closing_budget_ms(own, 0) > t.flush + t.exit + app::kSlowQuitExtraMs);
        // Windows ending the session: the usual time and the store, no extra time.
        CHECK(app::closing_budget_ms(own, 0, true) > t.flush + t.exit);
        CHECK(app::closing_budget_ms(own, 0, true) < t.flush + t.exit + app::kSlowQuitExtraMs);
        CHECK(app::closing_budget_ms(own, 0) - app::closing_budget_ms(own, 0, true) == app::kSlowQuitExtraMs);
    }
    // Waiting for a game that quits: the usual limit, then only while it shows work, never past the extra time.
    {
        using app::QuitWait;
        const app::OffTimes t = app::off_times(false, true); // 900 + 900, the window closing
        const int64_t limit = t.flush + t.exit;
        auto wait = [&](int64_t elapsed, int64_t since_work, bool past_save, bool kill) {
            app::QuitSigns s;
            s.elapsed_ms = elapsed;
            s.since_work_ms = since_work;
            s.past_save = past_save;
            s.kill_asked = kill;
            return app::quit_wait(t, s);
        };
        // Within the usual limit: waited for, whatever it shows.
        CHECK(wait(0, -1, false, false) == QuitWait::Wait);
        CHECK(wait(limit - 1, -1, false, false) == QuitWait::Wait);
        // A kill asked for ends the wait at once.
        CHECK(wait(10, 5, true, true) == QuitWait::GiveUp);
        // Stuck or crashed: nothing changed since the turn off, or not for a while: given up at the limit.
        CHECK(wait(limit, -1, false, false) == QuitWait::GiveUp);
        CHECK(wait(limit + 1, app::kQuitQuietMs, false, false) == QuitWait::GiveUp);
        CHECK(wait(limit + 1, 5000, false, false) == QuitWait::GiveUp);
        // Slow but working: its log or save changed lately, or it is past its save and unloading.
        CHECK(wait(limit, 0, false, false) == QuitWait::Wait);
        CHECK(wait(limit + 2000, app::kQuitQuietMs - 1, false, false) == QuitWait::Wait);
        CHECK(wait(limit + 2000, -1, true, false) == QuitWait::Wait);
        CHECK(wait(limit + 2000, 4000, true, false) == QuitWait::Wait);
        // Never past the extra time, however busy it looks.
        CHECK(wait(limit + app::kSlowQuitExtraMs - 1, 0, true, false) == QuitWait::Wait);
        CHECK(wait(limit + app::kSlowQuitExtraMs, 0, true, false) == QuitWait::GiveUp);
        CHECK(wait(limit + app::kSlowQuitExtraMs + 1, 0, false, false) == QuitWait::GiveUp);
        // Windows ending the session: the usual limit only, however busy it looks.
        app::QuitSigns h;
        h.hurry = true;
        h.since_work_ms = 0;
        h.past_save = true;
        h.elapsed_ms = limit - 1;
        CHECK(app::quit_wait(t, h) == QuitWait::Wait);
        h.elapsed_ms = limit;
        CHECK(app::quit_wait(t, h) == QuitWait::GiveUp);
        // The same rule for a turn off while the app runs on (its usual limit is longer).
        const app::OffTimes on = app::off_times(false, false);
        app::QuitSigns s;
        s.elapsed_ms = limit + 100;
        CHECK(app::quit_wait(on, s) == QuitWait::Wait);
        s.elapsed_ms = (int64_t)on.flush + on.exit;
        CHECK(app::quit_wait(on, s) == QuitWait::GiveUp);
    }
    // Past its save in RetroArch's log: unloading, after the last save write it began was done.
    {
        const std::string saving = "[INFO] [SRAM] Saving RAM type #0 to \"x.srm\".\n";
        const std::string saved = "[INFO] [SRAM] Saved successfully to \"x.srm\".\n";
        const std::string unloading = "[INFO] [Core] Unloading game...\n";
        CHECK(!app::quit_log_past_save(""));
        CHECK(!app::quit_log_past_save(saving + saved)); // saved on request, still running
        CHECK(app::quit_log_past_save(saving + saved + saving + saved + unloading + "[INFO] [Core] Unloading core...\n"));
        CHECK(!app::quit_log_past_save(saving + saved + saving + unloading)); // the last write never said it was done
        CHECK(!app::quit_log_past_save(saving + saved + saving)); // writing now
        CHECK(app::quit_log_past_save(unloading)); // nothing written through RetroArch (a core with its own file)
        CHECK(!app::quit_log_past_save(unloading + saving + saved)); // an unload from before the last write
        // RetroArch 1.22.2's own lines as a linked Gambatte game quits (only the save's folder changed).
        const std::string real =
            "[libretro INFO] [Gambatte] GameLink network client connected to server!\n"
            "[INFO] [SRAM] Saving RAM type #0 to \"C:\\PV\\sessions\\pokered-1\\saves\\Pokemon - Red Version (USA, Europe) (SGB Enhanced).srm\".\n"
            "[INFO] [SRAM] Saved successfully to \"C:\\PV\\sessions\\pokered-1\\saves\\Pokemon - Red Version (USA, Europe) (SGB Enhanced).srm\".\n"
            "[INFO] [SRAM] Saving RAM type #0 to \"C:\\PV\\sessions\\pokered-1\\saves\\Pokemon - Red Version (USA, Europe) (SGB Enhanced).srm\".\n"
            "[INFO] [SRAM] Saved successfully to \"C:\\PV\\sessions\\pokered-1\\saves\\Pokemon - Red Version (USA, Europe) (SGB Enhanced).srm\".\n"
            "[INFO] [Runtime] Content ran for a total of: 00 hours, 02 minutes, 22 seconds.\n"
            "[INFO] [Core] Unloading game...\n"
            "[INFO] [Core] Unloading core...\n"
            "[INFO] [Core] Unloading core symbols...\n"
            "[libretro INFO] [Gambatte] Stopping GameLink network\n"
            "[INFO] [Core] Saved core options file to \"C:\\PV\\sessions\\pokered-1\\config\\core-options.cfg\".\n";
        CHECK(app::quit_log_past_save(real));
        // Cut at each line: past its save only from the unload on.
        const size_t unload_at = real.find("[INFO] [Core] Unloading game");
        for (size_t at = real.find('\n'); at != std::string::npos; at = real.find('\n', at + 1))
            CHECK(app::quit_log_past_save(real.substr(0, at + 1)) == (at > unload_at));
        // The second write begun but not reported done: not past its save, even with the unload after it.
        const size_t second_ok = real.rfind("[INFO] [SRAM] Saved successfully");
        CHECK(!app::quit_log_past_save(real.substr(0, second_ok) + "[INFO] [Core] Unloading game...\n"));
    }
    // Exit: only a self-exit with code 0 commits.
    CHECK(app::exit_allows_commit(true, 0));
    CHECK(!app::exit_allows_commit(true, 1));
    CHECK(!app::exit_allows_commit(false, 0));
    // Turn off end: clean only with a clean exit and a working commit.
    CHECK(app::turn_off_end(true, false) == SessionEnd::TurnedOff);
    CHECK(app::turn_off_end(true, true) == SessionEnd::ForcedOff);
    CHECK(app::turn_off_end(false, false) == SessionEnd::ForcedOff);
    CHECK(app::turn_off_end(false, true) == SessionEnd::ForcedOff);
    // Quarantine per end.
    CHECK(!app::should_quarantine(SessionEnd::TurnedOff, true));
    CHECK(!app::should_quarantine(SessionEnd::TurnedOff, false));
    CHECK(app::should_quarantine(SessionEnd::ForcedOff, false));
    CHECK(app::should_quarantine(SessionEnd::ForcedOff, true));
    CHECK(app::should_quarantine(SessionEnd::Crashed, false));
    CHECK(app::should_quarantine(SessionEnd::Crashed, true));
    CHECK(app::should_quarantine(SessionEnd::BootFailed, true));
    CHECK(!app::should_quarantine(SessionEnd::BootFailed, false)); // unchanged copy: nothing to keep
}

// --- input ------------------------------------------------------------------

// F1-F4 and Esc over a game window: taken by the host, Alt+F4 closes, other modifiers pass.
static void test_host_keys() {
    using namespace app;
    CHECK(host_key_bit(vk::F1) == 0 && host_key_bit(vk::F4) == 3 && host_key_bit(vk::Escape) == kHostKeyEsc);
    CHECK(host_key_bit(vk::Enter) == -1 && host_key_bit(0x74 /*F5*/) == -1);
    unsigned held = 0, pressed = 0;
    const auto key = [&](int code, bool down, bool game, bool host = false) {
        HostKeyEvent e;
        e.vk = code;
        e.down = down;
        e.game_in_front = game;
        e.host_in_front = host;
        return e;
    };
    // Not over a game: every key passes (the app's own window reads its keys itself).
    CHECK(route_host_key(key(vk::F2, true, false, true), held, pressed) == HostKeyRoute::Pass);
    CHECK(route_host_key(key(vk::F2, false, false, true), held, pressed) == HostKeyRoute::Pass);
    CHECK(held == 0 && pressed == 0);
    // Other keys reach the game.
    CHECK(route_host_key(key('X', true, true), held, pressed) == HostKeyRoute::Pass);
    CHECK(route_host_key(key(vk::Enter, true, true), held, pressed) == HostKeyRoute::Pass);
    // F2 over a game: taken once on its press, its repeat and release taken too.
    CHECK(route_host_key(key(vk::F2, true, true), held, pressed) == HostKeyRoute::Take);
    CHECK(pressed == 0x2u && held == 0x2u);
    pressed = 0;
    CHECK(route_host_key(key(vk::F2, true, true), held, pressed) == HostKeyRoute::Take);
    CHECK(pressed == 0); // a repeat is not a second press
    CHECK(route_host_key(key(vk::F2, false, false, true), held, pressed) == HostKeyRoute::Take); // focus moved to the app
    CHECK(held == 0);
    // Released over some other program: that program gets the release.
    CHECK(route_host_key(key(vk::Escape, true, true), held, pressed) == HostKeyRoute::Take);
    CHECK(pressed == (1u << kHostKeyEsc));
    CHECK(route_host_key(key(vk::Escape, false, false), held, pressed) == HostKeyRoute::Pass);
    CHECK(held == 0);
    // With Ctrl, Alt or Win held, F1-F4 and Esc are Windows' (Ctrl+Esc, Alt+Esc, Win+...).
    pressed = 0;
    for (int code : {vk::F1, vk::F3, vk::Escape}) {
        HostKeyEvent e = key(code, true, true);
        e.ctrl = true;
        CHECK(route_host_key(e, held, pressed) == HostKeyRoute::Pass);
        e.ctrl = false, e.alt = true;
        CHECK(route_host_key(e, held, pressed) == HostKeyRoute::Pass);
        e.alt = false, e.win = true;
        CHECK(route_host_key(e, held, pressed) == HostKeyRoute::Pass);
    }
    CHECK(held == 0 && pressed == 0);
    // Alt+F4 over a game closes the app (never "focus handheld 4"); its release is taken.
    HostKeyEvent alt_f4 = key(vk::F4, true, true);
    alt_f4.alt = true;
    CHECK(route_host_key(alt_f4, held, pressed) == HostKeyRoute::Close);
    CHECK(pressed == 0 && held == 0x8u);
    CHECK(route_host_key(alt_f4, held, pressed) == HostKeyRoute::Take); // a repeat closes nothing more
    CHECK(route_host_key(key(vk::F4, false, true), held, pressed) == HostKeyRoute::Take);
    CHECK(held == 0 && pressed == 0);
    // Ctrl+Alt+F4 or Win+Alt+F4 stay Windows'.
    alt_f4.ctrl = true;
    CHECK(route_host_key(alt_f4, held, pressed) == HostKeyRoute::Pass);
    alt_f4.ctrl = false, alt_f4.win = true;
    CHECK(route_host_key(alt_f4, held, pressed) == HostKeyRoute::Pass);
    // Alt+F4 over the app's own window is the app's: the hook leaves it to Windows.
    alt_f4.win = false, alt_f4.game_in_front = false, alt_f4.host_in_front = true;
    CHECK(route_host_key(alt_f4, held, pressed) == HostKeyRoute::Pass);
    CHECK(held == 0 && pressed == 0);
}

// The pad bits keep the values of the earlier game protocol (A in bit 0 to Down in bit 7, then L,
// R, Z and the C buttons), so nothing that stored or sent them reads another button.
static void test_pad_bits() {
    namespace pad = platform::pad;
    const uint32_t bits[] = {pad::A, pad::B, pad::Select, pad::Start, pad::Right, pad::Left, pad::Up, pad::Down,
                             pad::L, pad::R,  pad::Z,      pad::CUp,   pad::CDown, pad::CLeft, pad::CRight};
    for (int i = 0; i < 15; i++) CHECK(bits[i] == (1u << i));
    CHECK(pad::GbMask == 0xFFu);
}

static void test_input_mapping() {
    using app::GbButton;
    namespace pad = platform::pad;
    app::Bindings b = app::default_bindings();
    CHECK(b.key[(int)GbButton::A] == 'X' && b.key[(int)GbButton::B] == 'Z' && b.key[(int)GbButton::Start] == app::vk::Enter);

    // Binding rules.
    CHECK(app::try_bind_key(b, GbButton::A, app::vk::F1) == app::BindResult::Reserved);
    CHECK(app::try_bind_key(b, GbButton::A, app::vk::F4) == app::BindResult::Reserved);
    CHECK(app::try_bind_key(b, GbButton::A, app::vk::Escape) == app::BindResult::Reserved);
    CHECK(app::try_bind_key(b, GbButton::A, 'Z') == app::BindResult::Duplicate); // Z is B
    CHECK(app::try_bind_key(b, GbButton::A, 0) == app::BindResult::Invalid);
    CHECK(app::try_bind_key(b, GbButton::A, 'X') == app::BindResult::Ok); // rebinding to itself is fine
    CHECK(app::try_bind_key(b, GbButton::A, 'K') == app::BindResult::Ok);
    CHECK(b.key[(int)GbButton::A] == 'K');
    CHECK(app::try_bind_key(b, GbButton::B, 'X') == app::BindResult::Ok); // X is free again
    CHECK(b.key[(int)GbButton::B] == 'X');

    // Controllers.
    app::Bindings d = app::default_bindings();
    CHECK(app::pad_mask(d, app::ControllerKind::XInput, {app::xi::B}) == pad::A);
    CHECK(app::pad_mask(d, app::ControllerKind::XInput, {app::xi::A, app::xi::Start}) == (pad::B | pad::Start));
    CHECK(app::pad_mask(d, app::ControllerKind::XInput, {app::xi::DpadDown}) == pad::Down);
    CHECK(app::pad_mask(d, app::ControllerKind::Generic, {1}) == pad::A);
    CHECK(app::pad_mask(d, app::ControllerKind::Generic, {7}) == 0);
    CHECK(app::try_bind_pad(d, app::ControllerKind::XInput, GbButton::A, app::xi::A) == app::BindResult::Duplicate);
    CHECK(app::try_bind_pad(d, app::ControllerKind::XInput, GbButton::A, app::xi::Y) == app::BindResult::Ok);
    CHECK(app::pad_mask(d, app::ControllerKind::XInput, {app::xi::Y}) == pad::A);
    CHECK(app::direction_mask(0.9, 0.0) == pad::Right);
    CHECK(app::direction_mask(-0.9, -0.9) == (pad::Left | pad::Up));
    CHECK(app::direction_mask(0.2, 0.3) == 0);
}

// --- pixels -----------------------------------------------------------------

static void test_bgra_to_rgba() {
    // 2x2 BGRA with a padded stride of 12 bytes (one spare pixel per row).
    const uint8_t src[] = {
        0x10, 0x20, 0x30, 0x00, 0x11, 0x21, 0x31, 0x7F, 0xEE, 0xEE, 0xEE, 0xEE,
        0x01, 0x02, 0x03, 0x04, 0xFF, 0x80, 0x00, 0xFF, 0xEE, 0xEE, 0xEE, 0xEE,
    };
    uint8_t dst[16];
    memset(dst, 0xCC, sizeof dst);
    platform::bgra_to_rgba(src, 2, 2, 12, dst);
    const uint8_t want[] = {0x30, 0x20, 0x10, 0xFF, 0x31, 0x21, 0x11, 0xFF,
                            0x03, 0x02, 0x01, 0xFF, 0x00, 0x80, 0xFF, 0xFF};
    CHECK(memcmp(dst, want, sizeof want) == 0);

    // The verification hash matches the runtime's definition (hash*33 ^ px).
    uint32_t h = 0;
    for (uint32_t px : {0x00302010u, 0x7F312111u, 0x04030201u, 0xFF0080FFu}) h = (h * 33u) ^ px;
    CHECK(platform::frame_hash_bgra(src, 2, 2, 12) == h);
}

static void test_json() {
    std::string err;
    app::Json j = app::Json::parse("{\"a\": [1, 2.5, true, null, \"x\\u00e9\\ud83d\\ude00\"], \"b\": {}}", &err);
    CHECK(err.empty());
    CHECK(j["a"].size() == 5);
    CHECK(j["a"][1].as_number() == 2.5);
    CHECK(j["a"][4].as_string() == "x\xC3\xA9\xF0\x9F\x98\x80");
    app::Json back = app::Json::parse(j.dump(), &err);
    CHECK(err.empty());
    CHECK(back["a"][4].as_string() == j["a"][4].as_string());
    CHECK(back["b"].is_object());
    app::Json::parse("[1,]", &err);
    CHECK(!err.empty());
}

#include "runtime_tests.hpp"
#include "unpack_tests.hpp"
#include "firewall_tests.hpp"
#include "interaction_tests.hpp"
#include "scroll_tests.hpp"
#include "nav_tests.hpp"
#include "pad_feed_tests.hpp"
#include "input_owner_tests.hpp"
#include "frame_tests.hpp"
#include "retroarch_tests.hpp"
#include "relay_tests.hpp"
#include "event_box_tests.hpp"
namespace gift_wheel_tests { void test_gift_wheel(); } // gift_wheel_tests.cpp
#include "play_charms_tests.hpp"
#include "ds_gift_server_tests.hpp"
#include "achievements_tests.hpp"
#include "achievement_progress_tests.hpp"
#include "badge_case_tests.hpp"
#include "unlock_moments_tests.hpp"
#include "toast_layout_tests.hpp"
#include "shelf_marks_tests.hpp"
#include "trainer_card_tests.hpp"

static void test_cable_relay() {
    relay_tests::run_rules([](bool ok, int line) {
        CHECK(ok || line < 0);
        if (!ok) printf("    relay_tests.hpp:%d\n", line);
    });
}

static void test_free_spot() {
    // Nearest the middle, clear of the picture, on the page; none when nothing fits.
    const app::StageRect page{0, 100, 800, 500}, shell{300, 150, 200, 400}, screen{310, 200, 180, 160};
    const app::StageRect r = app::free_spot(100, 80, page, shell, {screen});
    CHECK(r.w == 100 && r.h == 80 && r.y >= screen.y + screen.h && r.y + r.h <= page.y + page.h);
    CHECK(r.x + r.w > shell.x && r.x < shell.x + shell.w); // over the shell's lower half
    CHECK(app::free_spot(100, 80, page, shell, {page}).w == 0 && app::free_spot(900, 80, page, shell, {}).w == 0);
    CHECK(app::free_spot(100, 80, page, shell, {app::StageRect{}}).w == 100); // an empty place takes no room
}

static void test_event_box() {
    event_box_tests::run([](bool ok, int line) {
        CHECK(ok);
        if (!ok) printf("    event_box_tests.hpp:%d\n", line);
    });
    event_box_tests::run_second([](bool ok, int line) {
        CHECK(ok);
        if (!ok) printf("    event_box_tests.hpp:%d\n", line);
    });
    event_box_tests::run_gifts(pv::platform::read_text(games_json_path), fresh_dir("event-gifts"), [](bool ok, int line) {
        CHECK(ok);
        if (!ok) printf("    event_box_tests.hpp:%d\n", line);
    });
}

static void test_link_relay_sockets() {
#ifndef _WIN32
    relay_tests::run_sockets([](bool ok, int line) {
        CHECK(ok);
        if (!ok) printf("    relay_tests.hpp:%d\n", line);
    });
#else
    SKIP("its clients are POSIX only");
#endif
}

static void test_link_relay_ports_taken() {
#ifndef _WIN32
    relay_tests::run_taken_ports([](bool ok, int line) {
        CHECK(ok);
        if (!ok) printf("    relay_tests.hpp:%d\n", line);
    });
#else
    SKIP("its clients are POSIX only");
#endif
}

// The reviewed config files sit in tests/golden: beside protocol/ (games.json's folder) in the
// build folder, under host/ in the repository.
static void test_retroarch_session() {
    const fs::path root = fs::path(games_json_path).parent_path().parent_path();
    std::error_code ec;
    const fs::path in_build = root / "tests" / "golden";
    retroarch_tests::run(fs::exists(in_build, ec) ? in_build : root / "host" / "tests" / "golden");
}

static void test_stage_focus() {
    using namespace app;
    // "The game had the keys": kept by a click that only brings the host to the front.
    {
        ForegroundState game_front;
        game_front.keyboard = true;
        game_front.game_foreground = game_front.focused_foreground = true;
        CHECK(keys_were_with_game(false, game_front, false));
        ForegroundState host_front;
        host_front.keyboard = true;
        host_front.host_foreground = true; // the click on Settings activated the host first
        CHECK(keys_were_with_game(true, host_front, false));
        CHECK(!keys_were_with_game(true, host_front, true)); // a click on an empty part of the stage
        CHECK(!keys_were_with_game(false, host_front, false));
        ForegroundState settings = host_front;
        settings.keyboard = false; // Settings shows: nothing changes until the Library is back
        CHECK(keys_were_with_game(true, settings, true));
        ForegroundState picked = host_front;
        picked.pending = true; // F1-F4 or a click on a handheld
        CHECK(keys_were_with_game(false, picked, true));
        ForegroundState away = host_front;
        away.host_foreground = false; // another program is in front
        CHECK(keys_were_with_game(true, away, false));
    }
    // The foreground: handed to a game only on an event, never because it merely has the keys.
    {
        ForegroundState s;
        s.host_foreground = true;
        s.keyboard = true;
        s.window_shown = true;
        CHECK(foreground_action(s) == ForegroundAction::None); // a click on the host keeps it there
        ForegroundState pending = s;
        pending.pending = true; // a start, F1-F4 or a click on the shell
        CHECK(foreground_action(pending) == ForegroundAction::ToGame);
        ForegroundState back = s;
        back.overlay_closed = true; // a menu over the game closed
        CHECK(foreground_action(back) == ForegroundAction::ToGame);
        ForegroundState unshown = pending;
        unshown.window_shown = false; // the game cannot take it yet: the event waits
        CHECK(foreground_action(unshown) == ForegroundAction::None);
        ForegroundState other = pending;
        other.host_foreground = false; // another program is in front: never steal it
        CHECK(foreground_action(other) == ForegroundAction::None);
        ForegroundState from_game = pending;
        from_game.host_foreground = false;
        from_game.game_foreground = true; // F2 while game 1 has the keys
        CHECK(foreground_action(from_game) == ForegroundAction::ToGame);
        ForegroundState there = from_game;
        there.focused_foreground = true; // Alt+Tab or a click on its window: already there
        CHECK(foreground_action(there) == ForegroundAction::None);
        ForegroundState overlay;
        overlay.game_foreground = true;
        overlay.keyboard = false; // a menu or modal opened over the game
        CHECK(foreground_action(overlay) == ForegroundAction::ToHost);
        overlay.keyboard = true;
        overlay.covered = true;
        CHECK(foreground_action(overlay) == ForegroundAction::ToHost);
        ForegroundState idle;
        idle.host_foreground = true; // host UI with the keys, no game in front
        CHECK(foreground_action(idle) == ForegroundAction::None);
    }
    // A new game goes to the right and takes focus.
    CHECK(focus_after_start(1) == 0);
    CHECK(focus_after_start(2) == 1);
    CHECK(focus_after_start(4) == 3);
    // Stopping: indices to the right shift left; the focused one hands focus to a neighbour.
    CHECK(focus_after_stop(1, 1, 1) == 0); // Red, Blue; Blue (focused) leaves -> Red
    CHECK(focus_after_stop(0, 0, 1) == 0); // Red (focused) leaves -> Blue, now handheld 1
    CHECK(focus_after_stop(1, 0, 1) == 0); // Red leaves while Blue is focused -> Blue keeps it
    CHECK(focus_after_stop(2, 1, 3) == 1); // focus shifts with its handheld
    CHECK(focus_after_stop(1, 3, 3) == 1); // a handheld to the right leaves: no change
    CHECK(focus_after_stop(2, 2, 3) == 1); // focused middle one leaves: left neighbour
    CHECK(focus_after_stop(0, 0, 0) == -1); // the last one leaves
    // Nearest live handheld (one is powering off).
    CHECK(nearest_live({true, false}, 1) == 0);
    CHECK(nearest_live({false, true}, 0) == 1);
    CHECK(nearest_live({true, false, true}, 1) == 0); // tie: the left one
    CHECK(nearest_live({false, false, true, true}, 1) == 2);
    CHECK(nearest_live({true, true}, 1) == 1);
    CHECK(nearest_live({false}, 0) == -1);
    CHECK(nearest_live({}, 0) == -1);
    // F1-F4.
    CHECK(focus_for_fkey(0, 2, 1) == 0);
    CHECK(focus_for_fkey(1, 2, 0) == 1);
    CHECK(focus_for_fkey(2, 2, 1) == 1); // F3 with two handhelds does nothing
    CHECK(focus_for_fkey(3, 4, 0) == 3);
    CHECK(focus_for_fkey(0, 0, -1) == -1);
    // Cap.
    CHECK(can_start_another(0));
    CHECK(can_start_another(3));
    CHECK(!can_start_another(4));
    CHECK(!can_start_another(5));
}

static void test_solo_view() {
    using namespace app;
    auto eq = [](const ScreenRect& r, double x, double y, double w, double h) {
        return r.x == x && r.y == y && r.w == w && r.h == h;
    };
    // Each picture shape on a 1920x1080 monitor: as high as the page, black at the sides.
    CHECK(eq(fit_picture(160, 144, 1920, 1080), 360, 0, 1200, 1080)); // Game Boy 10:9
    CHECK(eq(fit_picture(256, 224, 1920, 1080), 343, 0, 1234, 1080)); // Super Game Boy 8:7
    CHECK(eq(fit_picture(240, 160, 1920, 1080), 150, 0, 1620, 1080)); // Game Boy Advance 3:2
    CHECK(eq(fit_picture(320, 240, 1920, 1080), 240, 0, 1440, 1080)); // Nintendo 64 4:3
    // A tall or narrow page: as wide as the page, black above and below.
    CHECK(eq(fit_picture(240, 160, 1280, 1024), 0, 85, 1280, 853));
    CHECK(eq(fit_picture(160, 144, 1000, 2000), 0, 550, 1000, 900));
    // 16:10 and 4K.
    CHECK(eq(fit_picture(240, 160, 1920, 1200), 60, 0, 1800, 1200));
    CHECK(eq(fit_picture(160, 144, 3840, 2160), 720, 0, 2400, 2160));
    // Same shape: the whole page.
    CHECK(eq(fit_picture(320, 240, 1600, 1200), 0, 0, 1600, 1200));
    // Nothing to fit.
    CHECK(eq(fit_picture(0, 144, 1920, 1080), 0, 0, 0, 0));
    CHECK(eq(fit_picture(160, 144, 0, 1080), 0, 0, 0, 0));
    // Never larger than the page, never off it.
    for (int w = 1280; w <= 1300; w++)
        for (int h = 720; h <= 740; h++)
            for (auto [pw, ph] : {std::pair{160, 144}, {256, 224}, {240, 160}, {320, 240}}) {
                const ScreenRect r = fit_picture(pw, ph, w, h);
                CHECK(r.x >= 0 && r.y >= 0 && r.x + r.w <= w && r.y + r.h <= h);
                CHECK(r.w == w || r.h == h);
            }

    // Which handheld the view shows next.
    const std::vector<bool> two{true, true};
    CHECK(solo_after(0, 0, true, two) == 0);                // stays
    CHECK(solo_after(0, 1, true, two) == 1);                // follows the focus (F2, Ctrl+Tab)
    CHECK(solo_after(1, 0, true, two) == 0);
    CHECK(solo_after(0, 0, false, two) == -1);              // a dialog, the Pokédex, another tab: back to the stage
    CHECK(solo_after(0, 1, false, two) == -1);
    CHECK(solo_after(0, 0, true, {false, true}) == -1);     // turned off, turning off or restarting
    CHECK(solo_after(0, 1, true, {false, true}) == -1);     // ...even when the focus already moved on
    CHECK(solo_after(0, 1, true, {true, false}) == 0);      // the focus on one that cannot be shown: stays
    CHECK(solo_after(0, -1, true, two) == 0);               // no focus: stays
    CHECK(solo_after(0, 5, true, two) == 0);                // a focus past the end: stays
    CHECK(solo_after(-1, 0, true, two) == -1);              // no view
    CHECK(solo_after(2, 0, true, two) == -1);               // the handheld left the stage
    CHECK(solo_after(0, 0, true, {}) == -1);

    // What can be shown alone: only a live game with no restart and no turn off under way.
    CHECK(solo_can_show(true, false, false, false));
    CHECK(!solo_can_show(false, false, false, false)); // ended, or powering off
    CHECK(!solo_can_show(true, true, false, false));   // started again on another core
    CHECK(!solo_can_show(true, false, true, false));   // a restart asked for (cable, Super Game Boy)
    CHECK(!solo_can_show(true, false, false, true));   // turn off asked for (saving)

    // Where F1-F4 / Ctrl+Tab may move the focus while one game is shown.
    CHECK(solo_focus(0, 1, {true, true}) == 1);   // another showable game: the view follows
    CHECK(solo_focus(0, 1, {true, false}) == 0);  // restarting or turning off: focus and sound stay
    CHECK(solo_focus(0, 3, {true, true}) == 0);   // no such handheld
    CHECK(solo_focus(0, -1, {true, true}) == 0);
    CHECK(solo_focus(-1, 1, {true, false}) == 1); // no view: as always
}

static void test_solo_whole_number() {
    using namespace app;
    auto eq = [](const ScreenRect& r, double x, double y, double w, double h) {
        return r.x == x && r.y == y && r.w == w && r.h == h;
    };
    // The common monitors, whole-number: each picture at its largest whole multiple, centred.
    struct Case {
        SoloSystem s;
        double page_w, page_h;
        int n;
        double x, y;
    };
    const Case cases[] = {
        // 1920x1080
        {SoloSystem::GameBoy, 1920, 1080, 7, 400, 36},          // 1120x1008
        {SoloSystem::SuperGameBoy, 1920, 1080, 4, 448, 92},     // 1024x896
        {SoloSystem::GameBoyAdvance, 1920, 1080, 6, 240, 60},   // 1440x960
        {SoloSystem::Nintendo64, 1920, 1080, 4, 320, 60},       // 1280x960 (2x of 640x480)
        // 1280x720
        {SoloSystem::GameBoy, 1280, 720, 5, 240, 0},            // 800x720
        {SoloSystem::SuperGameBoy, 1280, 720, 3, 256, 24},      // 768x672
        {SoloSystem::GameBoyAdvance, 1280, 720, 4, 160, 40},    // 960x640
        {SoloSystem::Nintendo64, 1280, 720, 2, 320, 120},       // 640x480: 3x would split the 480i screens
        // 1366x768
        {SoloSystem::GameBoy, 1366, 768, 5, 283, 24},
        {SoloSystem::SuperGameBoy, 1366, 768, 3, 299, 48},
        {SoloSystem::GameBoyAdvance, 1366, 768, 4, 203, 64},
        {SoloSystem::Nintendo64, 1366, 768, 2, 363, 144},
        // 1920x1200
        {SoloSystem::GameBoy, 1920, 1200, 8, 320, 24},
        {SoloSystem::SuperGameBoy, 1920, 1200, 5, 320, 40},
        {SoloSystem::GameBoyAdvance, 1920, 1200, 7, 120, 40},
        {SoloSystem::Nintendo64, 1920, 1200, 4, 320, 120},
        // 2560x1440
        {SoloSystem::GameBoy, 2560, 1440, 10, 480, 0},
        {SoloSystem::SuperGameBoy, 2560, 1440, 6, 512, 48},
        {SoloSystem::GameBoyAdvance, 2560, 1440, 9, 200, 0},
        {SoloSystem::Nintendo64, 2560, 1440, 6, 320, 0},
        // 3840x2160
        {SoloSystem::GameBoy, 3840, 2160, 15, 720, 0},
        {SoloSystem::SuperGameBoy, 3840, 2160, 9, 768, 72},
        {SoloSystem::GameBoyAdvance, 3840, 2160, 13, 360, 40},
        {SoloSystem::Nintendo64, 3840, 2160, 8, 640, 120},      // 2560x1920, not 9x
        // 1080x1920 (a portrait monitor)
        {SoloSystem::GameBoyAdvance, 1080, 1920, 4, 60, 640},
    };
    for (const Case& c : cases) {
        const SoloPicture p = solo_picture(c.s, true, c.page_w, c.page_h);
        const bool ok = p.multiple == c.n && eq(p.rect, c.x, c.y, p.pic_w * c.n, p.pic_h * c.n);
        CHECK(ok);
        if (!ok)
            std::printf("  %s on %.0fx%.0f: x%d at %.0f,%.0f %.0fx%.0f\n", solo_system_name(c.s), c.page_w, c.page_h, p.multiple, p.rect.x,
                        p.rect.y, p.rect.w, p.rect.h);
    }
    // Fit: as before (fit_picture), multiple 0.
    {
        const SoloPicture p = solo_picture(SoloSystem::GameBoy, false, 1920, 1080);
        CHECK(p.multiple == 0 && eq(p.rect, 360, 0, 1200, 1080));
        const SoloPicture s = solo_picture(SoloSystem::SuperGameBoy, false, 1920, 1080);
        CHECK(s.multiple == 0 && eq(s.rect, 343, 0, 1234, 1080));
    }
    // A GameCube game is fitted at 4:3 with either setting.
    for (bool whole : {true, false}) {
        const SoloPicture p = solo_picture(SoloSystem::GameCube, whole, 1920, 1080);
        CHECK(p.multiple == 0 && eq(p.rect, 240, 0, 1440, 1080));
    }
    // A page smaller than one whole picture: fitted.
    {
        int n = -1;
        const ScreenRect r = whole_picture(256, 224, 200, 150, 1, &n);
        CHECK(n == 0 && eq(r, fit_picture(256, 224, 200, 150).x, fit_picture(256, 224, 200, 150).y, fit_picture(256, 224, 200, 150).w,
                           fit_picture(256, 224, 200, 150).h));
        // The Nintendo 64 between one and two: 1x of 320x240.
        const SoloPicture p = solo_picture(SoloSystem::Nintendo64, true, 600, 400);
        CHECK(p.multiple == 1 && eq(p.rect, 140, 80, 320, 240));
    }
    CHECK(eq(whole_picture(0, 144, 1920, 1080), 0, 0, 0, 0));
    CHECK(eq(whole_picture(160, 144, 1920, 0), 0, 0, 0, 0));
    // Always a whole multiple, inside the page, centred, never smaller than half of Fit's size, at
    // every size: one check per system, the first size that fails printed.
    for (SoloSystem s : {SoloSystem::GameBoy, SoloSystem::SuperGameBoy, SoloSystem::GameBoyAdvance, SoloSystem::Nintendo64}) {
        bool ok = true;
        for (int w = 640; w <= 4000 && ok; w += 37)
            for (int h = 480; h <= 2400 && ok; h += 29) {
                const SoloPicture p = solo_picture(s, true, w, h);
                const ScreenRect f = fit_picture(p.pic_w, p.pic_h, w, h);
                ok = p.multiple >= 1 && p.rect.w == p.pic_w * p.multiple && p.rect.h == p.pic_h * p.multiple && p.rect.x >= 0 &&
                     p.rect.y >= 0 && p.rect.x + p.rect.w <= w && p.rect.y + p.rect.h <= h && p.rect.w * 2 > f.w &&
                     std::abs(p.rect.x * 2 + p.rect.w - w) <= 1 && std::abs(p.rect.y * 2 + p.rect.h - h) <= 1;
                if (!ok)
                    std::printf("  %s on %dx%d: x%d at %.0f,%.0f %.0fx%.0f\n", solo_system_name(s), w, h, p.multiple, p.rect.x, p.rect.y,
                                p.rect.w, p.rect.h);
            }
        CHECK(ok);
    }
    // The GameCube's Game Boy Advance corner beside the fitted TV: on the page, 3:2, and beside the TV
    // (never over it) whenever the black beside it leaves the half-size screen its margins
    // (16 + 120 + 16 = 152 px); at a whole multiple of 240x160 where 240 px fit there (ultra-wide).
    struct Corner {
        double w, h;
        int multiple; // 0: not a whole multiple
        bool beside;
    };
    const Corner corners[] = {
        {1280, 720, 0, true},   // 160 px beside: 128x85
        {1366, 768, 0, true},   // 171 px beside
        {1920, 1080, 0, true},  // 240 px beside: 208x139
        {1920, 1200, 0, true},  // 160 px beside
        {2560, 1440, 1, true},  // 320 px beside: 240x160
        {3840, 2160, 1, true},  // 480 px beside: 240x160
        {2560, 1080, 2, true},  // 560 px beside: 480x320
        {3440, 1440, 3, true},  // 760 px beside: 720x480
        {1280, 1024, 0, false}, // 5:4: no black beside, over the TV's corner
    };
    for (const Corner& c : corners) {
        const ScreenRect tv = solo_picture(SoloSystem::GameCube, true, c.w, c.h).rect;
        const StageRect g = gba_in_solo(StageRect{tv.x, tv.y, tv.w, tv.h}, c.w, c.h, 16);
        const bool beside = g.x >= tv.x + tv.w;
        const bool whole = c.multiple > 0 && g.w == 240 * c.multiple && g.h == 160 * c.multiple;
        const bool ok = g.w > 0 && g.h > 0 && g.x >= 0 && g.y >= 0 && g.x + g.w <= c.w && g.y + g.h <= c.h &&
                        std::abs(g.w * 2 - g.h * 3) <= 2 && beside == c.beside && (c.multiple == 0 || whole);
        CHECK(ok);
        if (!ok) std::printf("  Game Boy Advance corner on %.0fx%.0f: %.0f,%.0f %.0fx%.0f\n", c.w, c.h, g.x, g.y, g.w, g.h);
    }

    // The setting in config.json: whole-number unless it says fit.
    const fs::path d = g_tmp_root / "fullscreen-picture";
    fs::create_directories(d);
    std::string err;
    Config c;
    c.profile_name = "Ash";
    CHECK(c.fullscreen_whole);
    CHECK(save_config(d / "config.json", c, &err));
    Config back;
    back.fullscreen_whole = false;
    CHECK(load_config(d / "config.json", &back, &err) && back.fullscreen_whole);
    c.fullscreen_whole = false;
    CHECK(save_config(d / "config.json", c, &err));
    CHECK(load_config(d / "config.json", &back, &err) && !back.fullscreen_whole);
    write_file(d / "old.json", "{\"version\":1,\"profileName\":\"Ash\"}");
    back.fullscreen_whole = false;
    CHECK(load_config(d / "old.json", &back, &err) && back.fullscreen_whole);
    write_file(d / "odd.json", "{\"version\":1,\"profileName\":\"Ash\",\"fullscreenPicture\":\"stretch\"}");
    back.fullscreen_whole = false;
    CHECK(load_config(d / "odd.json", &back, &err) && back.fullscreen_whole);
    // The Super Game Boy border: shown unless it says hide.
    CHECK(c.sgb_border);
    back.sgb_border = false;
    CHECK(load_config(d / "old.json", &back, &err) && back.sgb_border);
    c.sgb_border = false;
    CHECK(save_config(d / "config.json", c, &err));
    CHECK(load_config(d / "config.json", &back, &err) && !back.sgb_border);
    CHECK(platform::read_text(d / "config.json").find("\"sgbBorder\": \"hide\"") != std::string::npos);
    c.sgb_border = true;
    CHECK(save_config(d / "config.json", c, &err));
    CHECK(load_config(d / "config.json", &back, &err) && back.sgb_border);
    write_file(d / "odd.json", "{\"version\":1,\"profileName\":\"Ash\",\"sgbBorder\":\"maybe\"}");
    back.sgb_border = false;
    CHECK(load_config(d / "odd.json", &back, &err) && back.sgb_border);
}

static void test_stage_layout() {
    using namespace app;
    // Scales at 1080 px.
    CHECK(handheld_scale(1, 0, 0, 1080) == 3);
    CHECK(handheld_scale(2, 0, 1, 1080) == 3);
    CHECK(handheld_scale(2, 1, 1, 1080) == 3);
    CHECK(handheld_scale(3, 1, 1, 1080) == 3);
    CHECK(handheld_scale(3, 0, 1, 1080) == 2);
    CHECK(handheld_scale(4, 3, 3, 1080) == 3);
    CHECK(handheld_scale(4, 0, 3, 1080) == 2);
    CHECK(handheld_scale(4, 0, -1, 1080) == 2);
    // Short windows: everything at 2x; never below 2x.
    CHECK(handheld_scale(1, 0, 0, 959) == 2);
    CHECK(handheld_scale(3, 1, 1, 720) == 2);
    CHECK(handheld_scale(1, 0, 0, 960) == 3);
    CHECK(handheld_scale(1, 0, 0, 300) == 2);
    CHECK(handheld_scale(4, 0, 1, 1) == 2);
    // Tall windows scale up.
    CHECK(handheld_scale(1, 0, 0, 2160) == 6);
    CHECK(handheld_scale(3, 0, 1, 2160) == 4);
    CHECK(stage_layout({}, -1, 1920, 1080, 124).empty());
}

static void test_handheld_shapes() {
    using namespace app;
    using S = ScreenShape;
    // A shell hugs its picture: the lens 12 units around it, the picture whole.
    for (S shape : {S::GameBoy, S::SuperGameBoy, S::GameBoyAdvance})
        for (int p = 1; p <= 6; p++) {
            const ShellGeometry g = shell_geometry(shape, p);
            const ScreenRect pic = picture_size(shape, p);
            CHECK(g.screen.w == pic.w && g.screen.h == pic.h);
            CHECK(g.lens.x >= 0 && g.lens.y >= 0 && g.lens.x + g.lens.w <= g.w && g.lens.y + g.lens.h <= g.h);
            CHECK(g.screen.x > g.lens.x && g.screen.y > g.lens.y);
            CHECK(g.speaker_x + g.speaker_r <= g.w && g.speaker_y - g.speaker_r >= -g.above - 0.5);
            const ScreenRect r = handheld_screen_rect(10, 20, p, shape);
            CHECK(r.x == 10 + g.screen.x && r.y == 20 + g.screen.y && r.w == pic.w && r.h == pic.h);
        }
    CHECK(picture_size(S::GameBoy, 3).w == 480 && picture_size(S::SuperGameBoy, 2).h == 448 && picture_size(S::GameBoyAdvance, 2).w == 480);
    // The Super Game Boy without its border: the Game Boy's picture.
    CHECK(game_boy_shape(true, true) == S::SuperGameBoy && game_boy_shape(true, false) == S::GameBoy);
    CHECK(game_boy_shape(false, true) == S::GameBoy && game_boy_shape(false, false) == S::GameBoy);
    const ShellGeometry gb3 = shell_geometry(S::GameBoy, 3);
    CHECK(gb3.w == 524 && gb3.h == 568 && gb3.screen.x == 22 && gb3.screen.y == 20);
    const ShellGeometry gba2 = shell_geometry(S::GameBoyAdvance, 2);
    CHECK(gba2.w == 696 && gba2.h == 368 && gba2.screen.x == 108 && gba2.screen.y == 24);

    // No picture yet (multiple 0): the smallest shell, never a collapsed one.
    for (S shape : {S::GameBoy, S::SuperGameBoy, S::GameBoyAdvance}) {
        const ShellGeometry g0 = shell_geometry(shape, 0), g1 = shell_geometry(shape, 1);
        CHECK(std::isfinite(g0.unit) && g0.w == g1.w && g0.h == g1.h && g0.port_y == g1.port_y && g0.w > 0);
    }
    // Facing ports side by side, the cable hanging between them.
    {
        const std::vector<StageShell> two{stage_shell(100, 200, gb3), stage_shell(900, 200, gba2)};
        CableRoute r = cable_route(two, 0, 1, 1920);
        CHECK(r.hangs && r.a_right && !r.b_right && r.a.x == 100 + gb3.w && r.a.y == 200 + gb3.port_y && r.b.x == 900);
        r = cable_route(two, 1, 0, 1920);
        CHECK(!r.a_right && r.b_right && r.a.x == 900 && r.b.x == 100 + gb3.w);
    }
    // Two rows: a cable never crosses a shell, whichever two it joins (2+1, 1+2 and both 2+2 pairings),
    // nor side by side; it starts and ends at the ports it names.
    {
        const S kinds[3] = {S::GameBoy, S::SuperGameBoy, S::GameBoyAdvance};
        std::vector<std::string> patterns;
        int cables = 0, rounded = 0;
        for (auto [w, h] : {std::pair{1280.0, 720.0}, std::pair{1920.0, 1000.0}, std::pair{1920.0, 1080.0}})
            for (int n = 2; n <= 4; n++) {
                int combos = 1;
                for (int i = 0; i < n; i++) combos *= 3;
                for (int c = 0; c < combos; c++) {
                    std::vector<S> shapes;
                    for (int i = 0, x = c; i < n; i++, x /= 3) shapes.push_back(kinds[x % 3]);
                    for (int f = 0; f < n; f++) {
                        const double top = 124 * std::max(2.0 / 3.0, std::min(w / 1920, h / 1080));
                        const auto slots = stage_layout(shapes, f, w, h, top);
                        std::string pattern;
                        std::vector<StageShell> shells;
                        for (size_t i = 0; i < slots.size(); i++) {
                            pattern += char('0' + slots[i].row);
                            shells.push_back(stage_shell(slots[i].x, slots[i].y, shell_geometry(shapes[i], slots[i].picture)));
                        }
                        if (std::find(patterns.begin(), patterns.end(), pattern) == patterns.end()) patterns.push_back(pattern);
                        for (int a = 0; a < n; a++)
                            for (int b = 0; b < n; b++) {
                                if (a == b) continue;
                                auto what = [&] {
                                    std::string games;
                                    for (S k : shapes) games += k == S::GameBoy ? "GB " : k == S::SuperGameBoy ? "SGB " : "GBA ";
                                    return games + "in rows " + pattern + ", focus " + std::to_string(f) + ", cable " + std::to_string(a) + "-" +
                                           std::to_string(b) + " at " + std::to_string((int)w) + "x" + std::to_string((int)h);
                                };
                                // In one row a cable to one further on goes round those between, under or over them.
                                const CableRoute r = cable_route(shells, a, b, w, h, top);
                                if (slots[a].row == slots[b].row && std::abs(a - b) > 1 && pattern.find('1') == std::string::npos) {
                                    // Only where the one between fills the stage's height does it still hang behind it.
                                    double under = -1e9, over = 1e9;
                                    for (int j = std::min(a, b) + 1; j < std::max(a, b); j++)
                                        under = std::max(under, shells[j].y + shells[j].h), over = std::min(over, shells[j].y - shells[j].above);
                                    const bool room = under + 12 <= h - 2 || over - 12 >= top + 2;
                                    CHECK_MSG(r.hangs == !room, what());
                                    if (r.hangs) continue;
                                    rounded++;
                                }
                                const double unit_ = std::min(shell_geometry(shapes[a], slots[a].picture).unit,
                                                              shell_geometry(shapes[b], slots[b].picture).unit);
                                const double sag = std::clamp(std::hypot(r.b.x - r.a.x, r.b.y - r.a.y) * 0.24, 46 * unit_, 190 * unit_);
                                const auto pts = cable_points(r, sag, 1.0, 64);
                                CHECK_MSG(r.a.x == (r.a_right ? shells[a].x + shells[a].w : shells[a].x) && r.a.y == shells[a].y + shells[a].port_y, what());
                                CHECK_MSG(r.b.x == (r.b_right ? shells[b].x + shells[b].w : shells[b].x), what());
                                CHECK_MSG(std::hypot(pts.front().x - r.a.x, pts.front().y - r.a.y) < 0.01 &&
                                              std::hypot(pts.back().x - r.b.x, pts.back().y - r.b.y) < 0.01, what());
                                bool hits = false;
                                for (size_t k = 0; k < pts.size(); k++) {
                                    const StagePoint p = pts[k];
                                    if (std::hypot(p.x - r.a.x, p.y - r.a.y) < 4 || std::hypot(p.x - r.b.x, p.y - r.b.y) < 4) continue;
                                    // every point, and the middle of each piece
                                    for (const StagePoint q : {p, k + 1 < pts.size() ? StagePoint{(p.x + pts[k + 1].x) / 2, (p.y + pts[k + 1].y) / 2} : p})
                                        for (const auto& sh : shells)
                                            if (q.x > sh.x + 0.5 && q.x < sh.x + sh.w - 0.5 && q.y > sh.y + 0.5 && q.y < sh.y + sh.h - 0.5) hits = true;
                                    if (p.x < 0 || p.x > w || p.y < top - 1 || p.y > h) hits = true;
                                }
                                CHECK_MSG(!hits, what());
                                cables++;
                            }
                    }
                }
            }
        for (const char* p : {"001", "011", "0011", "0101"})
            CHECK(std::find(patterns.begin(), patterns.end(), std::string(p)) != patterns.end());
        CHECK(cables > 1000 && rounded > 50);
        // Plugging in: the part drawn grows from `a`.
        const std::vector<StageShell> stacked{stage_shell(100, 100, gb3), stage_shell(700, 100, gb3), stage_shell(400, 800, gb3)};
        const CableRoute r = cable_route(stacked, 0, 2, 1920);
        CHECK(!r.hangs && !r.a_right && !r.b_right); // both outer on the left: down the left lane
        const auto half = cable_points(r, 0, 0.5, 64), whole = cable_points(r, 0, 1, 64);
        CHECK(half.front().x == r.a.x && half.back().y < whole.back().y);
        // Their outer sides differ (1 and 4 of 2+2): out on each side and across the gap between the rows.
        const std::vector<StageShell> square{stage_shell(100, 100, gb3), stage_shell(700, 100, gb3), stage_shell(100, 800, gb3),
                                             stage_shell(700, 800, gb3)};
        const CableRoute x = cable_route(square, 0, 3, 1920);
        CHECK(!x.a_right && x.b_right);
        double lowest = 0;
        for (const auto& p : cable_points(x, 0, 1, 64))
            if (p.x > 100 + gb3.w && p.x < 700) lowest = std::max(lowest, p.y); // between the columns: in the gap
        CHECK(lowest > 100 + gb3.h && lowest < 800 - gb3.above);
    }
    // One row of four at 1280x720: 1 to 4 runs out into the gaps beside them and under 2 and 3, as
    // high as it must; with no room under them, over them; with no room either way it hangs.
    {
        const ShellGeometry g = shell_geometry(S::GameBoy, 1);
        const std::vector<StageShell> row{stage_shell(20, 200, g), stage_shell(330, 200, g), stage_shell(640, 200, g), stage_shell(950, 200, g)};
        const CableRoute r = cable_route(row, 0, 3, 1280, 720, 124);
        CHECK(!r.hangs && r.a_right && !r.b_right && r.a.x == 20 + g.w && r.b.x == 950);
        double low = 0;
        for (const auto& p : cable_points(r, 0, 1, 64)) low = std::max(low, p.y);
        CHECK(low > 200 + g.h && low < 200 + g.h + 20);
        const CableRoute nb = cable_route(row, 1, 2, 1280, 720, 124); // neighbours: it hangs
        CHECK(nb.hangs);
        const CableRoute up = cable_route(row, 3, 0, 1280, 200 + g.h + 4, 124);
        double high = 1e9;
        for (const auto& p : cable_points(up, 0, 1, 64)) high = std::min(high, p.y);
        CHECK(!up.hangs && !up.a_right && up.b_right && high < 200 - g.above && high > 124);
        CHECK(cable_route(row, 0, 2, 1280, 200 + g.h + 4, 200 - g.above).hangs);
    }

    // The layout: whole multiples; no shell (nor the room over it) touches another's; all inside the stage.
    auto clear = [](const std::vector<StageSlot>& s, const std::vector<S>& shapes, double w, double h, double top) {
        for (size_t i = 0; i < s.size(); i++) {
            const ShellGeometry g = shell_geometry(shapes[i], s[i].picture);
            if (s[i].w != g.w || s[i].h != g.h) return false;
            if (s[i].x < 16 || s[i].x + s[i].w > w - 16 || s[i].y - g.above < top - 0.5 || s[i].y + s[i].h > h + 0.5) return false;
            for (size_t j = 0; j < s.size(); j++) {
                if (i == j) continue;
                const ShellGeometry o = shell_geometry(shapes[j], s[j].picture);
                // 16 px apart, side by side and between the rows.
                const bool apart = s[i].x + s[i].w + 16 <= s[j].x + 0.5 || s[j].x + s[j].w + 16 <= s[i].x + 0.5 ||
                                   s[i].y + s[i].h + 16 <= s[j].y - o.above + 0.5 || s[j].y + s[j].h + 16 <= s[i].y - g.above + 0.5;
                if (!apart) return false;
            }
        }
        return true;
    };
    const double top720 = 124 * 2.0 / 3.0, top1080 = 124;
    struct Case {
        std::vector<S> shapes;
        int focus;
        std::vector<int> at720, at1080;
    };
    const std::vector<Case> cases = {
        {{S::SuperGameBoy}, 0, {2}, {3}},                                  // Red alone: 512x448 at 1280x720
        {{S::SuperGameBoy, S::SuperGameBoy}, 1, {2, 2}, {3, 3}},           // Red and Blue
        {{S::GameBoy}, 0, {3}, {4}},
        {{S::GameBoy, S::GameBoy}, 1, {3, 3}, {4, 4}},
        {{S::GameBoyAdvance}, 0, {3}, {4}},
        {{S::GameBoyAdvance, S::GameBoy}, 1, {2, 3}, {3, 4}},
        {{S::GameBoyAdvance, S::GameBoyAdvance}, 1, {1, 1}, {2, 2}},       // two 2x GBA need 1440 px side by side
    };
    for (const Case& c : cases) {
        const auto small = stage_layout(c.shapes, c.focus, 1280, 720, top720);
        const auto big = stage_layout(c.shapes, c.focus, 1920, 1080, top1080);
        CHECK(clear(small, c.shapes, 1280, 720, top720) && clear(big, c.shapes, 1920, 1080, top1080));
        for (size_t i = 0; i < c.shapes.size(); i++) {
            CHECK(small[i].picture == c.at720[i]);
            CHECK(big[i].picture == c.at1080[i]);
        }
    }
    // Two 2x GBA side by side need 2 x 696 + 3 x 16 = 1440 px; one over the other 2 x 408 + 16 = 832 px of the 637.
    CHECK(2 * gba2.w + 3 * 16 > 1280 && 2 * (gba2.h + gba2.above) + 16 > 720 - top720);
    // Three and four: two rows when one is too narrow, never overlapping, Game Boys never below main's
    // scale where that fits; every focus.
    const std::vector<std::vector<S>> crowds = {
        {S::GameBoy, S::GameBoy, S::GameBoy},
        {S::GameBoy, S::GameBoy, S::GameBoy, S::GameBoy},
        {S::GameBoyAdvance, S::SuperGameBoy, S::GameBoyAdvance, S::GameBoy},
        {S::GameBoyAdvance, S::GameBoyAdvance, S::GameBoy},
        {S::GameBoy, S::GameBoyAdvance, S::GameBoyAdvance, S::GameBoy},
    };
    for (const auto& shapes : crowds)
        for (int f = 0; f < (int)shapes.size(); f++)
            for (auto [w, h, top] : {std::tuple{1280.0, 720.0, top720}, std::tuple{1920.0, 1080.0, top1080},
                                     std::tuple{1920.0, 1000.0, 124 * 1000.0 / 1080}}) {
                const auto s = stage_layout(shapes, f, w, h, top);
                CHECK(s.size() == shapes.size() && clear(s, shapes, w, h, top));
            }
    // Three Game Boys: at 1280x720 the sizes of before exactly (one row at 2x); at 1080 never below
    // them (the focused one 3x, the others 2x before), now 4x and 3x.
    for (int f = 0; f < 3; f++) {
        const auto small3 = stage_layout(crowds[0], f, 1280, 720, top720);
        const auto big3 = stage_layout(crowds[0], f, 1920, 1080, top1080);
        for (int i = 0; i < 3; i++) {
            CHECK(small3[i].picture == handheld_scale(3, i, f, 720) && small3[i].row == 0);
            CHECK(big3[i].picture >= handheld_scale(3, i, f, 1080));
            CHECK(big3[i].picture == (i == f ? 4 : 3));
        }
    }
    // Four Game Boys at 1280x720 (they overlapped at 2x before): four at 2x need 1480 px in a row and
    // 826 px in two rows, so two (the focused one's) stay 2x and two are 1x, apart, in one row.
    {
        const auto s = stage_layout(crowds[1], 3, 1280, 720, top720);
        CHECK(s[3].picture == 2 && s[2].picture == 2 && s[0].picture == 1 && s[1].picture == 1);
        CHECK(4 * shell_geometry(S::GameBoy, 2).w + 5 * 16 > 1280);
        for (const auto& x : stage_layout(crowds[1], 0, 1920, 1080, top1080)) CHECK(x.picture >= 2);
    }
    // A part kept clear (the Pokédex dock at the bottom right): a row beside it stays left of it.
    {
        const double k = 2.0 / 3.0;
        const StageRect dock{1280 - 66 * k, 720 - 260 * k, 66 * k, 230 * k};
        const std::vector<S> two{S::GameBoyAdvance, S::GameBoy};
        const auto s = stage_layout(two, 1, 1280, 720, top720, dock);
        CHECK(clear(s, two, 1280, 720, top720) && s[0].picture == 2 && s[1].picture == 2);
        for (const auto& x : s) CHECK(x.x + x.w <= dock.x);
        // Without it the Game Boy is 3x: 696 + 524 + 3 x 16 = 1268 px, more than the 1236 left of the dock.
        CHECK(stage_layout(two, 1, 1280, 720, top720)[1].picture == 3);
        const auto red = stage_layout({S::SuperGameBoy}, 0, 1280, 720, top720, dock);
        CHECK(red[0].picture == 2 && red[0].x + red[0].w <= dock.x);
        for (const auto& shapes : crowds)
            for (const auto& x : stage_layout(shapes, 0, 1280, 720, top720, dock))
                CHECK(x.x + x.w <= dock.x || x.y + x.h <= dock.y);
    }
    // Every handheld's volume panel finds a place clear of every picture, however crowded.
    for (const auto& shapes : crowds)
        for (int f = 0; f < (int)shapes.size(); f++) {
            const double k = 2.0 / 3.0;
            const auto s = stage_layout(shapes, f, 1280, 720, top720, {1280 - 66 * k, 720 - 260 * k, 66 * k, 230 * k});
            std::vector<StageRect> screens;
            for (size_t i = 0; i < s.size(); i++) {
                const ScreenRect r = handheld_screen_rect(s[i].x, s[i].y, s[i].picture, shapes[i]);
                screens.push_back({r.x, r.y, r.w, r.h});
            }
            for (int i = 0; i < (int)s.size(); i++) {
                std::vector<StageRect> shells;
                for (const auto& x : s) shells.push_back({x.x, x.y, x.w, x.h});
                const StageRect dock{1280 - 66 * k, 720 - 260 * k, 66 * k, 230 * k};
                const StageRect panel = volume_panel(shells[i], screens, i, 1280, 720, k, shells, dock);
                CHECK(panel.w > 0 && panel.x >= 0 && panel.y >= top720 && panel.x + panel.w <= 1280 && panel.y + panel.h <= 720);
                auto apart = [&](const StageRect& o) {
                    return panel.x + panel.w <= o.x || o.x + o.w <= panel.x || panel.y + panel.h <= o.y || o.y + o.h <= panel.y;
                };
                for (const auto& p : screens) CHECK(apart(p));
                for (int j = 0; j < (int)shells.size(); j++)
                    if (j != i) CHECK(apart(shells[j]));
                CHECK(apart(dock));
            }
        }
    // Laid out fast enough to do again on any change: four Game Boys on a 3840x2160 window.
    {
        const auto t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < 10; k++) (void)stage_layout(crowds[1], k % 4, 3840, 2160, 248);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 10;
        std::printf("  stage_layout: four Game Boys at 3840x2160 in %.3f ms\n", ms);
        CHECK(ms < 20);
    }
    // A dialog card never taller than the page: its buttons stay on it.
    {
        const StageRect fits = dialog_card_rect(613, 261, 1280, 720, 11, 170);
        CHECK(fits.h == 261 && fits.y == (720 - 261) / 2.0);
        const StageRect tall = dialog_card_rect(613, 900, 1280, 600, 11, 170);
        CHECK(tall.h == 600 - 22 && tall.y == 11 && tall.y + tall.h <= 600 - 11);
        const StageRect tiny = dialog_card_rect(613, 900, 1280, 150, 11, 170); // never shorter than header and buttons
        CHECK(tiny.h == 170 && tiny.y == 0);
    }
    // FireRed, Red, LeafGreen, Gold at 1280x720: no overlap (checked above); Gold keeps 2x with the two
    // Game Boy Advance games in the top row and Red and Gold under them.
    {
        const auto s = stage_layout(crowds[2], 1, 1280, 720, top720);
        CHECK(s[0].row == 0 && s[2].row == 0 && s[1].row == 1 && s[3].row == 1 && s[3].picture == 2);
    }
}

static void test_stage_routing_and_volume() {
    using namespace app;
    const int pad1 = pad_key(ControllerKind::XInput, 0), pad2 = pad_key(ControllerKind::XInput, 1);
    const int gen1 = pad_key(ControllerKind::Generic, 0);
    CHECK(pad1 != pad2 && pad1 != gen1 && pad2 != gen1);
    CHECK(pad_key(ControllerKind::XInput, -1) == -1);

    // Every controller plays the focused game and no other, as the keyboard does.
    InputRouting r;
    r.window_active = r.keyboard_to_focus = r.pads_to_games = true;
    r.focus = 1;
    r.live = {true, true};
    CHECK(pad_target(r, pad1) == 1 && pad_target(r, pad2) == 1 && pad_target(r, gen1) == 1 && pad_target(r, -1) == -1);
    r.settings_pad = pad1; // chosen in Settings: only that one
    CHECK(pad_target(r, pad1) == 1 && pad_target(r, pad2) == -1);
    r.settings_pad = -1;
    r.live = {true, false}; // powering off
    CHECK(pad_target(r, pad1) == -1);
    r.focus = -1;
    CHECK(pad_target(r, pad1) == -1 && pad_target(r, pad2) == -1);

    // Sound: only the focused handheld is audible, and not while it powers off.
    CHECK(is_audible(1, 1, false));
    CHECK(!is_audible(0, 1, false));
    CHECK(!is_audible(0, -1, false));
    CHECK(!is_audible(-1, -1, false));
    CHECK(!is_audible(1, 1, true));
    // An 80 ms crossfade: halfway after 40 ms, done after 80 ms.
    double up = fade_toward(0.0, 1.0, 0.04, 0.08), down = fade_toward(1.0, 0.0, 0.04, 0.08);
    CHECK(std::abs(up - 0.5) < 1e-9 && std::abs(down - 0.5) < 1e-9);
    CHECK(fade_toward(up, 1.0, 0.05, 0.08) == 1.0);
    CHECK(fade_toward(down, 0.0, 0.05, 0.08) == 0.0);
    CHECK(fade_toward(0.3, 1.0, 0.01, 0.0) == 1.0); // animations off: instant
    CHECK(faded_volume(0.5, 80) == 40);
    CHECK(faded_volume(1.0, 80) == 80);
    CHECK(faded_volume(0.0, 80) == 0);
    CHECK(faded_volume(2.0, 80) == 80);

    // One app level: the focused game plays at it, the others are muted, a muted run mutes all.
    const auto level = [](int focus, int index, int app_volume, bool force_mute) {
        return game_gain(is_audible(index, focus, false) ? 1.0 : 0.0, app_volume, force_mute);
    };
    for (int i = 0; i < 4; ++i) {
        const GameGain g = level(2, i, 65, false);
        CHECK(g.muted == (i != 2));
        CHECK(g.volume == (i == 2 ? 65 : 0));
        const GameGain forced = level(2, i, 65, true);
        CHECK(forced.muted && forced.volume == 0);
    }
    CHECK(game_gain(1.0, 0, false).muted && game_gain(1.0, 0, false).volume == 0);
    CHECK(game_gain(0.5, 80, false).volume == 40 && !game_gain(0.5, 80, false).muted); // mid crossfade
    // A game started later takes focus and plays at the same level the focused one had.
    const GameGain first = level(0, 0, 55, false);
    const int later_focus = focus_after_start(2);
    const GameGain later = level(later_focus, 1, 55, false);
    CHECK(later.volume == first.volume && later.muted == first.muted && later.volume == 55);
    CHECK(level(later_focus, 0, 55, false).muted); // the first is muted now
}

// --- Pokédex ----------------------------------------------------------------

// A save of `game` that owns the given species, with its flags at literal offsets.
static std::vector<uint8_t> owning(const std::string& game, const std::vector<int>& species) {
    const bool gen1 = game == "pokered" || game == "pokeblue" || game == "pokeyellow", crystal = game == "pokecrystal";
    std::vector<uint8_t> d = gen1 ? make_sram(kRed, 0, 1, 0, 0) : make_gen2(crystal);
    const size_t flags = gen1 ? 0x25A3 : crystal ? 0x2A27 : 0x2A4C;
    for (int n : species) d[flags + (n - 1) / 8] |= (uint8_t)(1 << ((n - 1) % 8));
    d[gen1 ? app::gen1::kPlayerId : app::gen2::kPlayerData] = 0x12; // a trainer ID
    if (gen1) {
        d[0x3523] = app::gen1::checksum(d.data());
    } else {
        const unsigned sum = app::gen2::checksum(d.data(), crystal ? app::gen2::Layout::Crystal : app::gen2::Layout::GoldSilver);
        const size_t at = crystal ? 0x2D0D : 0x2D69;
        d[at] = (uint8_t)sum;
        d[at + 1] = (uint8_t)(sum >> 8);
    }
    return d;
}

static std::vector<app::InstalledGame> installed(const std::vector<std::string>& ids) {
    std::vector<app::InstalledGame> out;
    for (const std::string& id : ids) out.push_back(fake_game(id));
    return out;
}

// The games of the shipped catalogue that can own a species.
static const std::vector<std::string>& shipped_roster() {
    static const std::vector<std::string> r = app::dex::roster(app::parse_games_json(platform::read_text(games_json_path), nullptr));
    return r;
}

static app::dex::Owners owners_of(const app::SaveLibrary& lib) {
    return app::dex::collect_owners(shipped_roster(), lib, [&](const std::string& id) { return lib.summarize(id); });
}

// The games that own species `n`, in roster order: "pokered,pokeblue".
static std::string owning_games(const app::dex::Owners& o, int n) {
    std::string s;
    for (int p = 0; p < (int)o.roster().size(); p++)
        if (o.of(p)[n - 1]) s += (s.empty() ? "" : ",") + o.roster()[p];
    return s;
}

static app::gen1::OwnedSet flags_of(const std::vector<int>& species) {
    app::gen1::OwnedSet s;
    for (int n : species) s.set(n - 1);
    return s;
}

static void test_dex_owned_flags() {
    for (const char* game : {"pokered", "pokegold", "pokecrystal"}) {
        const bool gen1 = std::string(game) == "pokered";
        app::gen1::Info info;
        info.owned.set(); // stale flags must not survive
        const auto d = owning(game, {1, 8, 9, 151});
        CHECK(gen1 ? app::gen1::parse(d, &info) : app::gen2::parse(d, &info));
        CHECK(info.owned.count() == 4);
        CHECK(info.owned[0] && info.owned[7] && info.owned[8] && info.owned[150]);
    }
    // Every bit set: Gen 1 stops at 151, Gen 2 at 251.
    std::vector<int> all;
    for (int n = 1; n <= 152; n++) all.push_back(n);
    app::gen1::Info info;
    CHECK(app::gen1::parse(owning("pokered", all), &info));
    CHECK(info.owned.count() == 151 && !info.owned[151]);
    for (int n = 153; n <= 256; n++) all.push_back(n);
    CHECK(app::gen2::parse(owning("pokecrystal", all), &info));
    CHECK(info.owned.count() == 251);
}

static void test_dex_names_and_size() {
    using namespace app::dex;
    auto name = [](int n) { return std::string(species_name(n)); };
    CHECK(name(1) == "Bulbasaur" && name(25) == "Pikachu" && name(151) == "Mew" && name(152) == "Chikorita");
    CHECK(name(29) == "Nidoran\xE2\x99\x80" && name(32) == "Nidoran\xE2\x99\x82");
    CHECK(name(83) == "Farfetch'd" && name(122) == "Mr. Mime" && name(201) == "Unown");
    CHECK(name(233) == "Porygon2" && name(250) == "Ho-Oh" && name(251) == "Celebi");
    CHECK(name(252) == "Treecko" && name(300) == "Skitty" && name(351) == "Castform" && name(385) == "Jirachi");
    CHECK(name(386) == "Deoxys");
    CHECK(name(387) == "Turtwig" && name(649) == "Genesect");
    CHECK(name(0).empty() && name(650).empty() && name(-1).empty());

    // The size follows the newest generation installed; spin-offs and the TV games add nothing.
    CHECK(dex_size({}) == 151);
    CHECK(dex_size(installed({"pokered", "pokeblue", "pokeyellow", "pokestadium"})) == 151);
    for (const char* id : {"pokegold", "pokesilver", "pokecrystal"}) CHECK(dex_size(installed({"pokered", id})) == 251);
    for (const char* id : {"pokeruby", "pokesapphire", "pokeemerald", "pokefirered", "pokeleafgreen"}) {
        CHECK(dex_size(installed({id})) == 386);
        CHECK(dex_size(installed({"pokecrystal", id})) == 386);
    }
    CHECK(dex_size(installed({"pokepinballrs", "pokemdred", "pokecolosseum", "pokexd", "pokeboxrs", "poketcg", "pokesnap",
                              "pokepartymini", "pokechannel", "pokepinball"})) == 151);
    CHECK(dex_size(installed({"pokestadium2", "pokepinballrs", "pokegold"})) == 251);

    // The generations run on without a gap, each from its own save layouts.
    const auto& gens = generations();
    CHECK(gens.size() == 5 && gens.front().first == 1 && gens.back().last == kNationalSize);
    for (size_t i = 1; i < gens.size(); i++) CHECK(gens[i].first == gens[i - 1].last + 1 && gens[i].number == gens[i - 1].number + 1);
    CHECK(generation_at(151)->number == 1 && generation_at(152)->number == 2 && generation_at(251)->number == 2);
    CHECK(generation_at(252)->number == 3 && generation_at(386)->number == 3 && generation_at(387)->number == 4 &&
          !generation_at(650) && !generation_at(0));
    CHECK(generation_of_game("pokeyellow")->number == 1 && generation_of_game("pokecrystal")->number == 2);
    CHECK(generation_of_game("pokeemerald")->number == 3 && generation_of_game("pokeleafgreen")->number == 3);
    CHECK(!generation_of_game("pokestadium") && !generation_of_game("pokemdred") && !generation_of_game("pokecolosseum"));

    // The roster: the twenty main games of the catalogue, keyed by id, in catalogue order.
    CHECK(shipped_roster() == (std::vector<std::string>{"pokered", "pokeblue", "pokeyellow", "pokegold", "pokesilver",
                                                        "pokecrystal", "pokeruby", "pokesapphire", "pokeemerald",
                                                        "pokefirered", "pokeleafgreen", "pokediamond", "pokepearl",
                                                        "pokeplatinum", "pokeheartgold", "pokesoulsilver", "pokeblack",
                                                        "pokewhite", "pokeblack2", "pokewhite2"}));
}

static void test_dex_union() {
    using namespace app::dex;
    app::SaveLibrary lib(app::DataPaths{fresh_dir("dex-union")});
    std::string err, id;
    lib.load(&err);
    lib.set_installed(installed({"pokered", "pokeblue"}));
    write_bytes(lib.canonical_path("pokered"), owning("pokered", {1}));
    write_bytes(lib.canonical_path("pokeblue"), owning("pokeblue", {1, 25}));
    Owners o = owners_of(lib);
    CHECK(owning_games(o, 1) == "pokered,pokeblue" && owning_games(o, 25) == "pokeblue" && owning_games(o, 151).empty());
    CHECK(owned_count(o, 151) == 2);
    CHECK(list_species(o, 151, Filter::All).size() == 151);
    CHECK(list_species(o, 151, Filter::Owned) == (std::vector<int>{1, 25}));
    const auto missing = list_species(o, 151, Filter::Missing);
    CHECK(missing.size() == 149 && missing.front() == 2 && missing.back() == 151);

    // A second Red save adds to the same dot, whichever save is in the cartridge.
    CHECK(lib.create_save("pokered", &id, &err) == app::SaveEdit::Ok);
    write_bytes(lib.canonical_path(id), owning("pokered", {1, 4}));
    o = owners_of(lib);
    CHECK(owning_games(o, 1) == "pokered,pokeblue" && owning_games(o, 4) == "pokered" && owned_count(o, 151) == 3);
}

static void test_dex_gen2() {
    using namespace app::dex;
    app::DataPaths paths{fresh_dir("dex-gen2")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed(installed({"pokered", "pokegold", "pokesilver", "pokecrystal"}));
    write_bytes(lib.canonical_path("pokegold"), owning("pokegold", {25, 152}) + clock_block());
    write_bytes(lib.canonical_path("pokesilver"), owning("pokesilver", {25, 153}));
    write_bytes(lib.canonical_path("pokecrystal"), owning("pokecrystal", {1}));
    Owners o = owners_of(lib);
    CHECK(owning_games(o, 25) == "pokegold,pokesilver" && owning_games(o, 152) == "pokegold" &&
          owning_games(o, 153) == "pokesilver" && owning_games(o, 1) == "pokecrystal");
    CHECK(owned_count(o, 251) == 4);

    // Gold, Silver and Crystal are gone, their saves are not.
    app::SaveLibrary later(paths);
    later.load(&err);
    const auto games = installed({"pokered"});
    later.set_installed(games);
    o = owners_of(later);
    CHECK(owning_games(o, 25) == "pokegold,pokesilver" && owning_games(o, 1) == "pokecrystal");
    CHECK(dex_size(games) == 151 && owned_count(o, dex_size(games)) == 2);
    CHECK(list_species(o, 151, Filter::Owned) == (std::vector<int>{1, 25}));
    CHECK(list_species(o, 151, Filter::All).back() == 151);
}

// What a running game's work RAM holds in the live span, built from a save the way the game
// loads it: the trainer name and the owned flags (Gen 1 keeps them apart, Gen 2 together).
static std::vector<uint8_t> live_bytes(const std::string& game, const std::vector<uint8_t>& save) {
    const auto span = app::dex::live_span(game);
    std::vector<uint8_t> ram(span.length, 0);
    if (game == "pokegold" || game == "pokesilver" || game == "pokecrystal") {
        std::copy(save.begin() + app::gen2::kPlayerData, save.begin() + app::gen2::kPlayerData + span.length, ram.begin());
        return ram;
    }
    const uint32_t lower = game == "pokeyellow" ? 1 : 0;
    std::copy(save.begin() + app::gen1::kPlayerName, save.begin() + app::gen1::kPlayerName + 11, ram.begin());
    std::copy(save.begin() + app::gen1::kOwned, save.begin() + app::gen1::kPlayerId + 2,
              ram.begin() + (0xD2F7 - lower - span.address));
    return ram;
}

static void test_dex_live_spans() {
    using namespace app::dex;
    // pret symbols: wPlayerName .. wPlayerID + 2 (Gen 1), wPlayerData .. wPokedexCaught + 32 (Gen 2).
    struct Want { const char* game; uint32_t from, end; };
    for (const Want& w : {Want{"pokered", 0xD158, 0xD359 + 2}, Want{"pokeblue", 0xD158, 0xD359 + 2},
                          Want{"pokeyellow", 0xD157, 0xD358 + 2}, Want{"pokegold", 0xD1A1, 0xDBE4 + 32},
                          Want{"pokesilver", 0xD1A1, 0xDBE4 + 32}, Want{"pokecrystal", 0xD47B, 0xDE99 + 32}}) {
        const MemorySpan s = live_span(w.game);
        CHECK(s.address == w.from && s.address + s.length == w.end);
        // One read request, inside one bank of work RAM, and nothing but a read.
        CHECK(s.address >= 0xD000 && s.address + s.length <= 0xE000);
        const std::string request = platform::retroarch::read_request(s.address, s.length);
        CHECK(request.rfind("READ_CORE_MEMORY ", 0) == 0);
    }
    for (const char* other : {"pokestadium", "pokestadium2", "", "pokeruby"}) CHECK(live_span(other).length == 0);
    CHECK(!live_owned("pokestadium", std::vector<uint8_t>(16, 0)));
}

static void test_dex_live_owned() {
    using namespace app::dex;
    for (const char* game : {"pokered", "pokeblue", "pokeyellow", "pokegold", "pokesilver", "pokecrystal"}) {
        const bool gen1 = generation_of_game(game)->number == 1;
        const std::vector<int> species = gen1 ? std::vector<int>{1, 25, 151} : std::vector<int>{1, 25, 151, 152, 251};
        const auto save = owning(game, species);
        app::gen1::Info info;
        CHECK(gen1 ? app::gen1::parse(save, &info) : app::gen2::parse(save, &info));
        // Loaded from the save, the live flags are the save's flags: nothing new.
        const auto ram = live_bytes(game, save);
        const auto live = live_owned(game, ram);
        CHECK(live && *live == info.owned);

        // A catch: one more flag in memory.
        auto caught = ram;
        const size_t flags = gen1 ? (0xD2F7 - (std::string(game) == "pokeyellow") - live_span(game).address)
                                  : (std::string(game) == "pokecrystal" ? 0x2A27 : 0x2A4C) - app::gen2::kPlayerData;
        caught[flags + 3] |= 0x02; // species 26
        const auto more = live_owned(game, caught);
        CHECK(more && more->count() == info.owned.count() + 1 && (*more)[25]);

        // Power on, title screen, no save loaded: work RAM was cleared, so no name.
        CHECK(!live_owned(game, std::vector<uint8_t>(ram.size(), 0)));
        CHECK(!live_owned(game, std::vector<uint8_t>(ram.size(), 0xFF)));
        // Red, Blue and Yellow put a placeholder name in for the title screen; the trainer ID stays 0.
        auto title = std::vector<uint8_t>(ram.size(), 0);
        std::copy(ram.begin() + (gen1 ? 0 : 2), ram.begin() + (gen1 ? 11 : 13), title.begin() + (gen1 ? 0 : 2));
        CHECK(!live_owned(game, title));
        auto no_id = ram;
        const size_t id = gen1 ? 0xD359 - (std::string(game) == "pokeyellow") - live_span(game).address : 0;
        no_id[id] = no_id[id + 1] = 0;
        CHECK(!live_owned(game, no_id));
        no_id[id + 1] = 1;
        CHECK(live_owned(game, no_id));
        auto no_end = ram;
        for (size_t i = 0; i < 11; i++) no_end[(gen1 ? 0 : 2) + i] = 0x80;
        CHECK(!live_owned(game, no_end));
        auto stray = ram;
        stray[(gen1 ? 0 : 2) + 1] = 0x05;
        CHECK(!live_owned(game, stray));
        // A flag past the last species: not the owned flags.
        auto beyond = ram;
        beyond[flags + (gen1 ? 18 : 31)] |= 0x80;
        CHECK(!live_owned(game, beyond));
        // A short or missing answer.
        CHECK(!live_owned(game, {}));
        CHECK(!live_owned(game, std::vector<uint8_t>(ram.begin(), ram.end() - 1)));
    }
    // Gen 1 owned flags stop at 151 even when read as more.
    auto ram = live_bytes("pokered", owning("pokered", {151}));
    const auto live = live_owned("pokered", ram);
    CHECK(live && live->count() == 1 && (*live)[150]);
}

static void test_dex_live_merge() {
    using namespace app::dex;
    Owners committed(shipped_roster());
    committed.add("pokered", flags_of({1}));    // Bulbasaur in the Red save being played
    committed.add("pokeblue", flags_of({4}));   // Charmander in a Blue save
    committed.add("pokegold", flags_of({152})); // Chikorita in the Gold save being played
    const SavedById saved = {{"pokered-1", {"pokered", flags_of({1})}}, {"pokegold-1", {"pokegold", flags_of({152})}}};
    // Red: Bulbasaur already saved, Pikachu caught and not saved, Charmander (Blue has it saved, Red not).
    const auto red = flags_of({1, 25, 4});
    const auto gold = flags_of({152, 251}); // Celebi: not saved yet
    Owners unsaved(shipped_roster());
    unsaved.add("pokeyellow", flags_of({8})); // stale values are cleared
    const Owners merged = merge_live(
        committed, {{"pokered", "pokered-1", red}, {"pokegold", "pokegold-1", gold}, {"pokestadium", "x", red}}, saved, &unsaved);
    CHECK(owning_games(merged, 1) == "pokered" && owning_games(merged, 25) == "pokered" &&
          owning_games(merged, 4) == "pokered,pokeblue");
    CHECK(owning_games(merged, 152) == "pokegold" && owning_games(merged, 251) == "pokegold");
    CHECK(owning_games(unsaved, 1).empty() && owning_games(unsaved, 25) == "pokered" && owning_games(unsaved, 4) == "pokered" &&
          owning_games(unsaved, 152).empty() && owning_games(unsaved, 251) == "pokegold");
    CHECK(owning_games(unsaved, 8).empty());
    CHECK(owned_count(merged, 251) == 5 && owned_count(committed, 251) == 3);
    CHECK(list_species(merged, 151, Filter::Owned) == (std::vector<int>{1, 4, 25}));
    // The committed owners are the base: nothing live, nothing changes.
    CHECK(merge_live(committed, {}, saved, &unsaved) == committed && owned_count(unsaved, 251) == 0);
    CHECK(merge_live(committed, {{"pokered", "pokered-1", {}}}, saved, nullptr) == committed);
    // Two running games of the same kind add to one owner.
    const auto other = flags_of({25});
    CHECK(owning_games(merge_live(committed, {{"pokered", "pokered-1", red}, {"pokered", "pokered-2", other}}, saved, &unsaved), 25) ==
              "pokered" &&
          owning_games(unsaved, 25) == "pokered");

    // Unsaved is judged against the save being played: a second Red save owning Pikachu does not hide it.
    Owners both = committed;
    both.add("pokered", flags_of({25}));
    auto with_other = saved;
    with_other["pokered-2"] = {"pokered", other}; // the second Red save owns Pikachu
    merge_live(both, {{"pokered", "pokered-1", red}}, with_other, &unsaved);
    CHECK(owning_games(unsaved, 25) == "pokered");
    // Once the played save has it, it is saved.
    with_other["pokered-1"] = {"pokered", red};
    merge_live(both, {{"pokered", "pokered-1", red}}, with_other, &unsaved);
    CHECK(owned_count(unsaved, 251) == 0);
    // A save the library does not know (blank, damaged): everything live is unsaved.
    merge_live(committed, {{"pokered", "pokered-9", red}}, saved, &unsaved);
    CHECK(owning_games(unsaved, 1) == "pokered" && owning_games(unsaved, 25) == "pokered");
}

static void test_dex_live_keep_or_drop() {
    using namespace app::dex;
    app::gen1::OwnedSet before;
    before.set(3);
    const auto save = owning("pokered", {1, 25});
    const auto ram = live_bytes("pokered", save);
    // No answer: what the game said before stands.
    CHECK(next_live(before, "pokered", {}) == before);
    CHECK(!next_live(std::nullopt, "pokered", {}));
    // An answer in no readable state: dropped.
    CHECK(!next_live(before, "pokered", std::vector<uint8_t>(ram.size(), 0)));
    // A readable answer replaces it.
    const auto now = next_live(before, "pokered", ram);
    CHECK(now && now->count() == 2 && (*now)[0] && (*now)[24] && !(*now)[3]);
    // A finished session adds nothing; a running one adds its flags.
    CHECK(!live_contribution(now, true) && live_contribution(now, false) == now);
    CHECK(!live_contribution(std::nullopt, false));
}

static void test_dex_pop_once() {
    using namespace app::dex;
    Owners unsaved(shipped_roster()), announced(shipped_roster());
    const int red = unsaved.place("pokered"), crystal = unsaved.place("pokecrystal"), blue = unsaved.place("pokeblue");
    unsaved.at(red) = flags_of({25});
    // Closed: nothing pops, nothing is announced.
    CHECK(catches_to_pop(unsaved, false, &announced).empty() && !announced.owned(25));
    // Opened: Pikachu pops once, not again on the next refresh or the next opening.
    CHECK(catches_to_pop(unsaved, true, &announced) == (std::vector<int>{25}));
    CHECK(catches_to_pop(unsaved, true, &announced).empty());
    CHECK(catches_to_pop(unsaved, false, &announced).empty());
    CHECK(catches_to_pop(unsaved, true, &announced).empty());
    // Another game catching the same species pops it for that game.
    unsaved.at(crystal) = flags_of({25});
    CHECK(catches_to_pop(unsaved, true, &announced) == (std::vector<int>{25}));
    CHECK(catches_to_pop(unsaved, true, &announced).empty());
    // Red saves it (or Red's game ends): forgotten for Red only.
    unsaved.at(red) = {};
    CHECK(catches_to_pop(unsaved, true, &announced).empty() && owning_games(announced, 25) == "pokecrystal");
    // Caught again in Red later (a new session): pops again.
    unsaved.at(red) = flags_of({25});
    unsaved.at(blue) = flags_of({1});
    CHECK(catches_to_pop(unsaved, true, &announced) == (std::vector<int>{1, 25}));
    // Forgotten while closed too.
    unsaved = Owners(shipped_roster());
    CHECK(catches_to_pop(unsaved, false, &announced).empty() && owned_count(announced, 386) == 0);
}

static void test_dex_replies_matched() {
    namespace ra = platform::retroarch;
    std::vector<uint8_t> out;
    // A reply is taken only for the request it answers: same command, same address, same length.
    CHECK(ra::memory_reply("READ_CORE_MEMORY d158 50 51", 0xD158, 2, &out) && out == (std::vector<uint8_t>{0x50, 0x51}));
    CHECK(!ra::memory_reply("READ_CORE_MEMORY d2f7 50 51", 0xD158, 2, &out) && out.empty());
    CHECK(!ra::memory_reply("READ_CORE_MEMORY d158 50", 0xD158, 2, &out));
    CHECK(!ra::memory_reply("READ_CORE_MEMORY d158 50 51 52", 0xD158, 2, &out));
    CHECK(!ra::memory_reply("GET_STATUS PLAYING game_boy,pokered,crc32=0", 0xD158, 2, &out));
    CHECK(!ra::status_reply("READ_CORE_MEMORY d158 50 51"));
    CHECK(ra::status_reply("GET_STATUS PLAYING game_boy,pokered,crc32=0"));
}

static void test_dex_saves_not_counted() {
    using namespace app::dex;
    app::SaveLibrary lib(app::DataPaths{fresh_dir("dex-not-counted")});
    std::string err, id;
    lib.load(&err);
    lib.set_installed(installed({"pokered", "pokeblue", "pokeyellow", "pokegold", "pokesilver"}));
    std::vector<uint8_t> damaged = owning("pokered", {1, 2, 3});
    damaged[0x2700] ^= 1;
    write_bytes(lib.canonical_path("pokered"), damaged);
    write_bytes(lib.canonical_path("pokeblue"), std::vector<uint8_t>(0x8000, 0xFF)); // blank
    write_bytes(lib.canonical_path("pokeyellow"), owning("pokeyellow", {7}));
    std::vector<uint8_t> never_saved(0x8000, 0);
    never_saved[0x10] = 5;
    write_bytes(lib.canonical_path("pokegold"), never_saved);
    Owners o = owners_of(lib); // Silver's file does not exist
    CHECK(owned_count(o, 251) == 1 && owning_games(o, 7) == "pokeyellow");
}

static void test_dex_follows_the_library() {
    using namespace app::dex;
    app::DataPaths paths{fresh_dir("dex-commit")};
    app::SaveLibrary lib(paths);
    std::string err, id;
    lib.load(&err);
    lib.set_installed(installed({"pokered"}));
    uint64_t rev = lib.revision();
    auto changed_to = [&](std::vector<int> expected) {
        const bool changed = lib.revision() != rev;
        rev = lib.revision();
        return changed && list_species(owners_of(lib), 151, Filter::Owned) == expected;
    };
    const fs::path working = paths.sessions() / "pokered-1" / "pokered.sav";
    write_bytes(working, owning("pokered", {1}));
    CHECK(owned_count(owners_of(lib), 151) == 0); // only committed saves count
    CHECK(lib.commit("pokered", working, &err));
    CHECK(changed_to({1}));
    CHECK(lib.backup_before_session("pokered", &err));
    write_bytes(working, owning("pokered", {1, 4}));
    CHECK(lib.commit("pokered", working, &err));
    CHECK(changed_to({1, 4}));
    CHECK(lib.restore_backup("pokered", lib.list_backups("pokered").back().path, &err) == app::SaveEdit::Ok);
    CHECK(changed_to({1}));
    const fs::path file = fresh_dir("dex-import") / "red.sav";
    write_bytes(file, owning("pokered", {7}));
    CHECK(lib.import_save("pokered", file, &id, &err) == app::SaveEdit::Ok);
    CHECK(changed_to({1, 7}));
    CHECK(lib.delete_save("pokered", &err) == app::SaveEdit::Ok);
    CHECK(changed_to({7}));
}

// Bits written as text, packed from the high bit down.
static std::vector<uint8_t> pack(uint8_t header, const std::string& bits) {
    std::vector<uint8_t> out{header};
    for (size_t i = 0; i < bits.size(); i++) {
        if (i % 8 == 0) out.push_back(0);
        if (bits[i] == '1') out.back() |= (uint8_t)(0x80 >> (i % 8));
    }
    return out;
}

// A run of `n` empty bit pairs, as Gen 1 picture data stores it.
static std::string empty_pairs(int n) {
    int width = 1;
    while (n > (2 << width) - 2) width++;
    std::string s(width - 1, '1');
    s += '0';
    for (int i = width - 1; i >= 0; i--) s += ((n - ((1 << width) - 1)) >> i) & 1 ? '1' : '0';
    return s;
}

static void test_dex_gen1_pictures() {
    using app::dex::decode_gen1_picture;
    CHECK(empty_pairs(1) == "00" && empty_pairs(2) == "01" && empty_pairs(3) == "1000" && empty_pairs(32) == "1111000001");
    // One tile, 32 pairs a plane. `a` starts with the pair 10, `b` with 01; the rest is empty.
    const std::string a = "1" "10" "00" "1111000000", b = "1" "01" "00" "1111000000", none = "0" "1111000001";
    auto top_row = [](const std::string& bits) {
        std::vector<uint8_t> shades;
        if (!decode_gen1_picture(pack(0x11, bits).data(), pack(0x11, bits).size(), 1, &shades)) return std::string("bad");
        std::string row;
        for (int i = 0; i < 8; i++) row += (char)('0' + shades[i]);
        for (size_t i = 8; i < shades.size(); i++)
            if (shades[i]) return std::string("stray pixel");
        return shades.size() == 64 ? row : std::string("bad size");
    };
    // <which plane is first> <first plane> <mode> <second plane>
    CHECK(top_row("0" + a + "0" + none) == "11111111"); // the low plane alone
    CHECK(top_row("1" + a + "0" + none) == "22222222"); // the high plane alone
    CHECK(top_row("0" + a + "0" + b) == "13333333");  // mode 0: both planes are deltas
    CHECK(top_row("0" + a + "10" + b) == "31333333"); // mode 1: the second is a plain difference from the first
    CHECK(top_row("0" + a + "11" + b) == "31111111"); // mode 2: a delta of that difference
    CHECK(top_row("1" + a + "10" + b) == "32333333");
    CHECK(top_row("1" + a + "11" + b) == "32222222");

    // Pairs run down a two-pixel column before the next one; deltas run on across tiles.
    const std::string wide = "1" "11" "01" "00" + empty_pairs(15) + "10" "00" + empty_pairs(128 - 18);
    const std::vector<uint8_t> two = pack(0x22, "0" + wide + "0" "0" + empty_pairs(128));
    std::vector<uint8_t> shades;
    CHECK(decode_gen1_picture(two.data(), two.size(), 2, &shades) && shades.size() == 256);
    if (shades.size() == 256) {
        std::string rows;
        for (int i = 0; i < 48; i++) rows += (char)('0' + shades[i]);
        // Row 0: 11 = on, off. Row 1: 01 in the first column and 10 in the second = one pixel.
        CHECK(rows == "1000000000000000" "0100000000000000" "0000000000000000");
    }

    // Wrong size, cut off anywhere, or a run that leaves the picture.
    const std::vector<uint8_t> good = pack(0x11, "0" + a + "11" + b);
    CHECK(!decode_gen1_picture(good.data(), good.size(), 2, &shades));
    CHECK(!decode_gen1_picture(good.data(), good.size(), 0, &shades));
    CHECK(!decode_gen1_picture(good.data(), good.size(), 8, &shades));
    for (size_t n = 0; n < good.size(); n++) {
        const std::vector<uint8_t> cut(good.begin(), good.begin() + n);
        CHECK(!decode_gen1_picture(cut.data(), cut.size(), 1, &shades));
    }
    const std::vector<uint8_t> over = pack(0x11, "0" "0" + empty_pairs(33) + std::string(64, '0'));
    CHECK(!decode_gen1_picture(over.data(), over.size(), 1, &shades));
    const std::vector<uint8_t> endless(64, 0xFF);
    std::vector<uint8_t> ones = endless;
    ones[0] = 0x11;
    ones[1] = 0x3F; // a length that never ends
    CHECK(!decode_gen1_picture(ones.data(), ones.size(), 1, &shades));
}

static void test_dex_lz3() {
    using app::dex::decompress_lz3;
    using Bytes = std::vector<uint8_t>;
    auto unpack = [](const Bytes& in, size_t max = 4096) {
        Bytes out;
        return decompress_lz3(in.data(), in.size(), max, &out) ? out : Bytes{0xBA, 0xD0};
    };
    const Bytes bad{0xBA, 0xD0};
    CHECK(unpack({0xFF}).empty());
    CHECK(unpack({0x02, 1, 2, 3, 0xFF}) == (Bytes{1, 2, 3}));                         // literal
    CHECK(unpack({0x23, 7, 0xFF}) == (Bytes{7, 7, 7, 7}));                            // one byte repeated
    CHECK(unpack({0x44, 1, 2, 0x40, 9, 8, 0xFF}) == (Bytes{1, 2, 1, 2, 1, 9}));       // two bytes in turn
    CHECK(unpack({0x62, 0xFF}) == (Bytes{0, 0, 0}));                                  // zeros
    CHECK(unpack({0x02, 1, 2, 3, 0x81, 0x00, 0x01, 0xFF}) == (Bytes{1, 2, 3, 2, 3})); // copy, from the start
    CHECK(unpack({0x02, 1, 2, 3, 0x83, 0x81, 0xFF}) == (Bytes{1, 2, 3, 2, 3, 2, 3})); // copy, back from here, overlapping
    CHECK(unpack({0x01, 0x01, 0xC0, 0xA1, 0x81, 0xFF}) == (Bytes{0x01, 0xC0, 0x80, 0x03})); // mirrored bits
    CHECK(unpack({0x02, 1, 2, 3, 0xC2, 0x80, 0xFF}) == (Bytes{1, 2, 3, 3, 2, 1}));    // backwards
    CHECK(unpack({0x02, 1, 2, 3, 0xC1, 0x00, 0x01, 0xFF}) == (Bytes{1, 2, 3, 2, 1}));
    CHECK(unpack({0xE5, 0x2B, 9, 0xFF}) == Bytes(300, 9)); // long form: command 1, 0x12B + 1 bytes
    CHECK(unpack({0xEC, 0x20, 0xFF}) == Bytes(33, 0));

    CHECK(unpack({}) == bad);
    CHECK(unpack({0x02, 1, 2, 3}) == bad); // no end mark
    for (const Bytes& cut : {Bytes{0x02, 1, 2}, Bytes{0x23}, Bytes{0x44, 1}, Bytes{0xE5}, Bytes{0x00, 1, 0x80},
                             Bytes{0x00, 1, 0x80, 0x00}})
        CHECK(unpack(cut) == bad);
    CHECK(unpack({0x00, 1, 0x80, 0x81, 0xFF}) == bad);       // before the start
    CHECK(unpack({0x00, 1, 0x80, 0x00, 0x01, 0xFF}) == bad); // not written yet
    CHECK(unpack({0x80, 0x80, 0xFF}) == bad);
    CHECK(unpack({0x01, 1, 2, 0xC2, 0x80, 0xFF}) == bad); // backwards past the start
    CHECK(unpack({0xFC, 0x00, 0xFF}) == bad);             // a long form of the long form
    CHECK(unpack({0x23, 7, 0xFF}, 4).size() == 4);
    CHECK(unpack({0x23, 7, 0xFF}, 3) == bad);
}

// Hand-made ROMs: the tables where the games have them, and made-up pictures and
// colours that differ for every species. Each picture bank holds another picture
// at the same address, so a wrong bank shows.
static int dex_tiles(int n) { return 5 + n % 3; }

static void put_colour(std::vector<uint8_t>* rom, size_t at, int r, int g, int b) {
    const int v = r | g << 5 | b << 10;
    (*rom)[at] = (uint8_t)v;
    (*rom)[at + 1] = (uint8_t)(v >> 8);
}

// Internal index numbers run against the species numbers, with a gap from 0x20 to 0x46.
static int gen1_index(int n) { return n >= 121 ? 152 - n : 191 - n; }
static int gen1_palette(int n) { return 152 - n; }

constexpr size_t kGen1Banks[] = {0x01, 0x09, 0x0A, 0x0B, 0x0C, 0x0D};
static int gen1_bank_slot(const std::string& game, int n) {
    if (n == 151 && game != "pokeyellow") return 0;
    const int index = gen1_index(n);
    return index <= 0x1E ? 1 : index <= 0x49 ? 2 : index <= 0x73 ? 3 : index <= 0x98 ? 4 : 5;
}
// The bit pair that starts the picture's only line, which runs on to the right edge.
static int gen1_pair(int n, int bank_slot) { return n + 100 * bank_slot; }

static std::vector<uint8_t> make_gen1_rom(const std::string& game) {
    const bool yellow = game == "pokeyellow";
    std::vector<uint8_t> rom(0x100000, 0);
    rom[0x14E] = yellow ? 0x04 : game == "pokeblue" ? 0x9D : 0x91;
    rom[0x14F] = yellow ? 0x7C : game == "pokeblue" ? 0x0A : 0xE6;
    const size_t order = yellow ? 0x410B1 : 0x41024, ids = yellow ? 0x72921 : 0x725C8, colours = yellow ? 0x72AF9 : 0x72660;
    for (int n = 1; n <= 151; n++) {
        const int tiles = dex_tiles(n), pairs = 32 * tiles * tiles, at = 0x6000 + n * 16;
        for (int slot = 0; slot < 6; slot++) {
            // Odd species use the high plane (shade 2), even ones the low plane (shade 1).
            const int first = gen1_pair(n, slot);
            const auto pic = pack((uint8_t)(tiles * 0x11), (n % 2 ? "1" : "0") + ("0" + empty_pairs(first)) + "10" "00" +
                                                               empty_pairs(pairs - first - 1) + "0" "0" + empty_pairs(pairs));
            CHECK_MSG(pic.size() <= 16, game + ", species " + std::to_string(n));
            std::copy(pic.begin(), pic.end(), rom.begin() + kGen1Banks[slot] * 0x4000 + at - 0x4000);
        }
        uint8_t* stats = &rom[!yellow && n == 151 ? 0x425B : 0x383DE + (n - 1) * 28];
        stats[10] = (uint8_t)(tiles * 0x11);
        stats[11] = (uint8_t)at;
        stats[12] = (uint8_t)(at >> 8);
        rom[order + gen1_index(n) - 1] = (uint8_t)n;
        const int id = gen1_palette(n);
        rom[ids + n] = (uint8_t)id;
        put_colour(&rom, colours + id * 8, 31, 31, id % 32);
        put_colour(&rom, colours + id * 8 + 2, id % 32, id / 32, 4);
        put_colour(&rom, colours + id * 8 + 4, id % 32, id / 32, 9);
    }
    return rom;
}

// The picture's only marked row, counted down the tile columns.
static int gen2_row(int n) { return n % 200; }

static std::vector<uint8_t> make_gen2_rom(const std::string& game) {
    const bool crystal = game == "pokecrystal";
    std::vector<uint8_t> rom(0x200000, 0);
    rom[0x14E] = crystal ? 0x18 : game == "pokegold" ? 0x68 : 0x0D;
    rom[0x14F] = crystal ? 0xD2 : game == "pokegold" ? 0x2D : 0xAE;
    const size_t pointers = (crystal ? 0x48 : 0x12) * 0x4000, unown = (crystal ? 0x49 : 0x1F) * 0x4000;
    const size_t stats = crystal ? 0x51424 : 0x51B0B, colours = crystal ? 0xA8CE : 0xAD3D;
    // Each stored bank and the one it stands for.
    const std::vector<std::pair<uint8_t, size_t>> banks =
        crystal ? std::vector<std::pair<uint8_t, size_t>>{{0x13, 0x49}, {0x14, 0x4A}, {0x1F, 0x55}, {0x15, 0x4B}}
                : std::vector<std::pair<uint8_t, size_t>>{{0x13, 0x1F}, {0x14, 0x20}, {0x1F, 0x2E}, {0x15, 0x15}};
    for (int n = 1; n <= 251; n++) {
        const int tiles = dex_tiles(n), before = gen2_row(n) * 2, after = tiles * tiles * 16 - before - 2, at = 0x6000 + n * 16;
        for (int slot = 0; slot < 4; slot++) {
            std::vector<uint8_t> pic;
            auto zeros = [&](int count) {
                if (count > 0) pic.insert(pic.end(), {(uint8_t)(0xE0 | 3 << 2 | (count - 1) >> 8), (uint8_t)(count - 1)});
            };
            zeros(before);
            // Shades 1, 2 and 3 side by side, further right in each bank.
            pic.insert(pic.end(), {0x01, (uint8_t)(0xA0 >> slot), (uint8_t)(0x60 >> slot)});
            zeros(after);
            pic.insert(pic.end(), {0x3F, 0xFF, 0xFF}); // 32 bytes of animation, then the end
            CHECK_MSG(pic.size() <= 16, game + ", species " + std::to_string(n));
            std::copy(pic.begin(), pic.end(), rom.begin() + banks[slot].second * 0x4000 + at - 0x4000);
        }
        rom[stats + (n - 1) * 32 + 17] = (uint8_t)(tiles * 0x11);
        uint8_t* pointer = &rom[n == 201 ? unown : pointers + (n - 1) * 6]; // Unown has a table of its own
        pointer[0] = banks[n % 4].first;
        pointer[1] = (uint8_t)at;
        pointer[2] = (uint8_t)(at >> 8);
        put_colour(&rom, colours + n * 8, n % 32, n / 32, 4);
        put_colour(&rom, colours + n * 8 + 2, n % 32, n / 32, 9);
    }
    return rom;
}

using Rgba = std::vector<int>;

static Rgba pixel(const app::dex::Picture& p, int x, int y) {
    const uint8_t* c = &p.rgba[(y * 56 + x) * 4];
    return {c[0], c[1], c[2], c[3]};
}

// Whether the picture is exactly `ink` (by position inside the picture) on an empty background.
static bool shows(const app::dex::Picture& p, int tiles, const Rgba& background, const std::map<std::pair<int, int>, Rgba>& ink) {
    const int left = tiles == 7 ? 0 : 8, top = tiles == 7 ? 0 : tiles == 6 ? 8 : 16;
    if (p.rgba.size() != 56 * 56 * 4) return false;
    for (int i = 0; i < 3; i++)
        if (p.background[i] != background[i]) return false;
    for (int y = 0; y < 56; y++)
        for (int x = 0; x < 56; x++) {
            const auto it = ink.find({x - left, y - top});
            if (pixel(p, x, y) != (it == ink.end() ? background : it->second)) return false;
        }
    return true;
}

static void test_dex_rom_pictures() {
    using namespace app::dex;
    std::string err;
    std::vector<Picture> p;
    auto gbc = [](int v) { return v * 255 / 31; };
    auto sgb = [](int v) { return v << 3 | v >> 2; };

    // The made-up index numbers reach both sides of every bank threshold.
    const std::map<int, size_t> thresholds = {{0x1E, 0x09}, {0x1F, 0x0A}, {0x49, 0x0A}, {0x4A, 0x0B},
                                              {0x73, 0x0B}, {0x74, 0x0C}, {0x98, 0x0C}, {0x99, 0x0D}};
    size_t reached = 0;
    for (int n = 1; n <= 151; n++) {
        const auto it = thresholds.find(gen1_index(n));
        if (it == thresholds.end()) continue;
        CHECK(kGen1Banks[gen1_bank_slot("pokered", n)] == it->second);
        reached++;
    }
    CHECK(reached == thresholds.size());

    for (const std::string game : {"pokered", "pokeblue", "pokeyellow"}) {
        const bool yellow = game == "pokeyellow"; // GBC and SGB scale colours differently
        CHECK(decode_pictures(game, make_gen1_rom(game), &p, &err));
        CHECK(p.size() == 151);
        if (p.size() != 151) continue;
        for (int n = 1; n <= 151; n++) {
            auto scale = [&](int v) { return yellow ? gbc(v) : sgb(v); };
            const int tiles = dex_tiles(n), id = gen1_palette(n), pair = gen1_pair(n, gen1_bank_slot(game, n));
            const Rgba colour = {scale(id % 32), scale(id / 32), scale(n % 2 ? 9 : 4), 255};
            std::map<std::pair<int, int>, Rgba> ink;
            for (int x = pair / (tiles * 8) * 2; x < tiles * 8; x++) ink[{x, pair % (tiles * 8)}] = colour;
            const bool ok = shows(p[n - 1], tiles, {255, 255, scale(id % 32), 0}, ink);
            if (!ok) printf("     %s: picture %d is wrong\n", game.c_str(), n);
            CHECK(ok);
        }
        // Species 148, worked out by hand: 6 tiles, palette 4, index 4 (bank 09), pair 248 = row 8 from x 10.
        CHECK(pixel(p[147], 18, 16) == (yellow ? Rgba{32, 0, 32, 255} : Rgba{33, 0, 33, 255}));
        CHECK(pixel(p[147], 17, 16) == (yellow ? Rgba{255, 255, 32, 0} : Rgba{255, 255, 33, 0}));
    }
    for (const std::string game : {"pokegold", "pokesilver", "pokecrystal"}) {
        CHECK(decode_pictures(game, make_gen2_rom(game), &p, &err));
        CHECK(p.size() == 251);
        if (p.size() != 251) continue;
        for (int n = 1; n <= 251; n++) {
            const int tiles = dex_tiles(n), row = gen2_row(n), x = row / (tiles * 8) * 8 + n % 4, y = row % (tiles * 8);
            const bool ok = shows(p[n - 1], tiles, {255, 255, 255, 0},
                                  {{{x, y}, {gbc(n % 32), gbc(n / 32), gbc(4), 255}},
                                   {{x + 1, y}, {gbc(n % 32), gbc(n / 32), gbc(9), 255}},
                                   {{x + 2, y}, {0, 0, 0, 255}}});
            if (!ok) printf("     %s: picture %d is wrong\n", game.c_str(), n);
            CHECK(ok);
        }
    }

    // Not the known version of that game.
    const auto red = make_gen1_rom("pokered");
    CHECK(!decode_pictures("pokeblue", red, &p, &err) && p.empty() && !err.empty());
    CHECK(!decode_pictures("pokestadium", red, &p, &err));
    CHECK(!decode_pictures("pokered", {}, &p, &err));
    CHECK(!decode_pictures("pokered", std::vector<uint8_t>(red.begin(), red.end() - 1), &p, &err));
    // One broken picture is enough to refuse the game.
    auto broken = red;
    broken[0x383DE + 70 * 28 + 12] = 0x80; // points outside the bank
    CHECK(!decode_pictures("pokered", broken, &p, &err) && p.empty());
    broken = red;
    broken[0x383DE + 70 * 28 + 10] = 0x44; // no picture is 4 tiles wide
    CHECK(!decode_pictures("pokered", broken, &p, &err));
    broken = red;
    broken[0x41024 + gen1_index(70) - 1] = 0; // no index number
    CHECK(!decode_pictures("pokered", broken, &p, &err));
    broken = make_gen2_rom("pokecrystal");
    broken[0x48 * 0x4000 + 70 * 6] = 0xF0; // a bank the ROM does not have
    CHECK(!decode_pictures("pokecrystal", broken, &p, &err) && p.empty());
    broken = make_gen2_rom("pokecrystal");
    broken[0x49 * 0x4000 + 0x2000 + 4 * 16] = 0xFF; // species 4: an empty picture
    CHECK(!decode_pictures("pokecrystal", broken, &p, &err));

    // Garbage behind a good header never reads outside the ROM.
    uint32_t seed = 1;
    auto noise = [&] { return (uint8_t)((seed = seed * 1664525u + 1013904223u) >> 24); };
    for (int round = 0; round < 20; round++)
        for (const char* game : {"pokered", "pokeyellow", "pokegold", "pokecrystal"}) {
            const bool gen1 = std::string(game) == "pokered" || std::string(game) == "pokeyellow";
            auto rom = gen1 ? make_gen1_rom(game) : make_gen2_rom(game);
            const uint8_t sum[2] = {rom[0x14E], rom[0x14F]};
            for (uint8_t& b : rom) b = noise();
            rom[0x14E] = sum[0];
            rom[0x14F] = sum[1];
            CHECK_MSG(!decode_pictures(game, rom, &p, &err), std::string(game) + ", round " + std::to_string(round));
        }
    std::vector<uint8_t> out;
    for (int round = 0; round < 5000; round++) {
        std::vector<uint8_t> junk(1 + noise() % 200);
        for (uint8_t& b : junk) b = noise();
        decompress_lz3(junk.data(), junk.size(), 4096, &out);
        CHECK_MSG(out.size() <= 4096, "round " + std::to_string(round));
        junk[0] = 0x11;
        decode_gen1_picture(junk.data(), junk.size(), 1, &out);
    }
}

static void test_dex_picture_source() {
    using namespace app::dex;
    auto order = [](const std::vector<std::string>& ids) {
        std::string s;
        for (const auto& g : picture_sources(installed(ids))) s += g.game.id + " ";
        return s;
    };
    CHECK(order({"pokered", "pokeblue", "pokeyellow", "pokegold", "pokesilver", "pokecrystal", "pokestadium"}) ==
          "pokecrystal pokegold pokesilver pokeyellow pokered pokeblue ");
    CHECK(order({"pokered", "pokeyellow"}) == "pokeyellow pokered ");
    CHECK(order({"pokestadium"}).empty());

    const fs::path dir = fresh_dir("dex-roms");
    auto games = installed({"pokered", "pokeyellow", "pokecrystal"});
    for (auto& g : games) g.source.file = dir / (g.game.id + ".rom");
    write_bytes(games[0].source.file, make_gen1_rom("pokered"));
    write_bytes(games[1].source.file, make_gen1_rom("pokeyellow"));
    write_bytes(games[2].source.file, make_gen2_rom("pokecrystal"));
    PictureSet s = load_pictures(games);
    CHECK(s.game_id == "pokecrystal" && s.pictures.size() == 251 && s.problems.empty());
    // Crystal's ROM is damaged: Yellow's pictures, and the size stays 251.
    write_file(games[2].source.file, "not a ROM");
    s = load_pictures(games);
    CHECK(s.game_id == "pokeyellow" && s.pictures.size() == 151 && s.problems.size() == 1);
    CHECK(dex_size(games) == 251);
    // Crystal's is missing and Yellow's is another game's.
    fs::remove(games[2].source.file);
    write_bytes(games[1].source.file, make_gen1_rom("pokered"));
    s = load_pictures(games);
    CHECK(s.game_id == "pokered" && s.pictures.size() == 151 && s.problems.size() == 2);
    fs::remove(games[0].source.file);
    s = load_pictures(games);
    CHECK(s.game_id.empty() && s.pictures.empty() && s.problems.size() == 3);
}

// --- link cable

static void test_link_rules() {
    using namespace app;
    // Gen 1 and Gen 2 in any pair, never Stadium.
    const LinkGame red{1, "pokered", true}, blue{2, "pokeblue", true}, yellow{3, "pokeyellow", true},
        gold{4, "pokegold", true}, off{5, "pokeblue", false}, crystal{6, "pokecrystal", true}, stadium{7, "pokestadium", true};
    const std::vector<Cable> none, red_blue = {{1, 1, 2, true}}, waiting = {{1, 1, 2, false}};
    CHECK(start_connected_refusal("pokeblue", &red, none, false) == LinkRefusal::None);
    CHECK(start_connected_refusal("pokeblue", &red, none, true) == LinkRefusal::Cap);
    CHECK(start_connected_refusal("pokeyellow", &red, red_blue, false) == LinkRefusal::FocusHasCable);
    CHECK(start_connected_refusal("pokeyellow", &blue, waiting, false) == LinkRefusal::FocusHasCable);
    CHECK(start_connected_refusal("pokeyellow", &gold, none, false) == LinkRefusal::None);
    CHECK(start_connected_refusal("pokecrystal", &gold, none, false) == LinkRefusal::None);
    CHECK(start_connected_refusal("pokeyellow", &off, none, false) == LinkRefusal::FocusNotLinkable);
    CHECK(start_connected_refusal("pokeyellow", &stadium, none, false) == LinkRefusal::FocusNotLinkable);
    CHECK(start_connected_refusal("pokeyellow", nullptr, none, false) == LinkRefusal::FocusNotLinkable);
    CHECK(start_connected_refusal("pokestadium", &red, none, false) == LinkRefusal::NotLinkable);
    CHECK(linkable(red) && linkable(crystal) && !linkable(stadium));

    using Ids = std::vector<uint64_t>;
    CHECK(link_partners({red, blue}, none, 1) == Ids{2});
    CHECK((link_partners({red, gold, yellow, blue}, none, 1) == Ids{4, 3, 2}));
    CHECK((link_partners({red, gold, crystal, stadium}, none, 4) == Ids{1, 6}));
    CHECK(link_partners({red, blue, yellow}, red_blue, 1).empty()); // it has a cable
    CHECK(link_partners({red, blue, yellow}, red_blue, 3).empty()); // everyone else has one
    CHECK(link_partners({red, off, stadium}, none, 1).empty());
    CHECK(link_partners({red, stadium}, none, 7).empty());
    CHECK(link_partners({red}, none, 9).empty());
    CHECK(cable_of(red_blue, 2) == &red_blue[0] && cable_of(red_blue, 3) == nullptr);

    // The cable item turned off with a reason: no firewall rule (Red as a Super Game Boy, Gold on
    // Gambatte, FireRed), no link core (a Game Boy Advance game); left to the cable rules otherwise.
    CableSide red_sgb;
    red_sgb.game = 1, red_sgb.id = "pokered", red_sgb.live = true, red_sgb.super_game_boy = true, red_sgb.no_rule = true;
    CHECK(cable_item_off(red_sgb, true) == CableOff::NeedsFirewallRule);
    CableSide gold_gb = red_sgb;
    gold_gb.id = "pokegold", gold_gb.super_game_boy = false;
    CHECK(cable_item_off(gold_gb, true) == CableOff::NeedsFirewallRule);
    CableSide firered = red_sgb;
    firered.id = "pokefirered", firered.super_game_boy = false;
    CHECK(cable_item_off(firered, true) == CableOff::NeedsFirewallRule);
    CHECK(cable_item_off(firered, false) == CableOff::NeedsLinkCore);
    CableSide booting = red_sgb;
    booting.no_rule = false; // not known while it boots: no reason shown yet
    CHECK(cable_item_off(booting, true) == CableOff::None);
    CableSide with_rule = red_sgb;
    with_rule.no_rule = false, with_rule.cable_possible = true;
    CHECK(cable_item_off(with_rule, true) == CableOff::None && can_take_cable(with_rule));
    CableSide stadium_side = red_sgb;
    stadium_side.id = "pokestadium";
    CHECK(cable_item_off(stadium_side, true) == CableOff::None);
    CableSide gone = red_sgb;
    gone.live = false;
    CHECK(cable_item_off(gone, true) == CableOff::None);
}

static void test_stage_cable_input() {
    using namespace app;
    // F1-F4: the key of the handheld that has the keyboard opens its menu, like a click on it.
    CHECK(fkey_action(0, 2, 0, true) == FkeyAction::ToggleMenu);
    CHECK(fkey_action(1, 2, 0, true) == FkeyAction::Focus);
    CHECK(fkey_action(0, 2, 0, false) == FkeyAction::Focus); // from a page or the top row: back to the game first
    CHECK(fkey_action(2, 2, 0, true) == FkeyAction::None);
    CHECK(fkey_action(0, 0, -1, true) == FkeyAction::None);

    // The controller's menu button, unless the player gave it to the Game Boy.
    Bindings binds = default_bindings();
    CHECK(menu_button(binds, ControllerKind::XInput) == xi::RThumb);
    CHECK(menu_button(binds, ControllerKind::Generic) == 11);
    binds.xinput[(int)GbButton::Select] = xi::RThumb;
    CHECK(menu_button(binds, ControllerKind::XInput) == -1);
    CHECK(menu_button(binds, ControllerKind::Generic) == 11);
    binds.generic[(int)GbButton::Start] = 11;
    CHECK(menu_button(binds, ControllerKind::Generic) == -1);

    // Fast-forward's button: the left stick pressed in, unless the player gave it to the Game Boy.
    {
        Bindings fb = default_bindings();
        CHECK(fast_button(fb, ControllerKind::XInput) == xi::LThumb);
        CHECK(fast_button(fb, ControllerKind::Generic) == 10);
        CHECK(fast_button(fb, ControllerKind::XInput) != menu_button(fb, ControllerKind::XInput));
        fb.xinput[(int)GbButton::A] = xi::LThumb;
        CHECK(fast_button(fb, ControllerKind::XInput) == -1);
        CHECK(fast_button(fb, ControllerKind::Generic) == 10);
        fb.generic[(int)GbButton::B] = 10;
        CHECK(fast_button(fb, ControllerKind::Generic) == -1);
        // The other stick's binding leaves it alone.
        Bindings menu_bound = default_bindings();
        menu_bound.xinput[(int)GbButton::Select] = xi::RThumb;
        CHECK(fast_button(menu_bound, ControllerKind::XInput) == xi::LThumb);
    }
    // When a game may run fast: running, off the cable, a RetroArch game with a speed and the rule.
    {
        FastSide ok;
        ok.running = true;
        ok.ratio = 4;
        CHECK(fast_off(ok) == FastOff::None);
        FastSide s = ok;
        s.running = false;
        CHECK(fast_off(s) == FastOff::NotRunning);
        s = ok;
        s.on_cable = true;
        CHECK(fast_off(s) == FastOff::OnCable);
        s = ok;
        s.link_core = true;
        s.ratio = 1;
        CHECK(fast_off(s) == FastOff::OnCable);
        s = ok;
        s.gamecube = true;
        CHECK(fast_off(s) == FastOff::NotHere);
        s = ok;
        s.pak_cart = true;
        CHECK(fast_off(s) == FastOff::NotHere);
        s = ok;
        s.no_rule = true;
        s.ratio = 1;
        CHECK(fast_off(s) == FastOff::NoRule);
        s = ok;
        s.ratio = 1;
        CHECK(fast_off(s) == FastOff::NotHere);
        // A cable wins over every other reason (the player sees why it is off now).
        s = ok;
        s.on_cable = s.no_rule = true;
        CHECK(fast_off(s) == FastOff::OnCable);
    }
}

static void test_stage_cable_shape() {
    using namespace app;
    auto near = [](double a, double b) { return std::abs(a - b) < 0.01; };
    // It starts and ends at the ports and its middle hangs by the given amount.
    const StagePoint p{0, 100}, q{200, 140};
    CHECK(near(cable_point(p, q, 60, 0).x, 0) && near(cable_point(p, q, 60, 0).y, 100));
    CHECK(near(cable_point(p, q, 60, 1).x, 200) && near(cable_point(p, q, 60, 1).y, 140));
    CHECK(near(cable_point(p, q, 60, 0.5).x, 100) && near(cable_point(p, q, 60, 0.5).y, 180));
    CHECK(near(distance_to_segment({5, 5}, {0, 0}, {10, 0}), 5));
    CHECK(near(distance_to_segment({-3, 4}, {0, 0}, {10, 0}), 5));
    CHECK(near(distance_to_segment({3, 4}, {0, 0}, {0, 0}), 5));
}

// --- Nintendo 64 ------------------------------------------------------------

static void test_stadium_save() {
    app::DataPaths paths{fresh_dir("lib-stadium")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({fake_game("pokered"), fake_game("pokestadium")});
    const std::string sid = lib.cartridge_save("pokestadium");
    CHECK(sid == "pokestadium");
    const fs::path canonical = paths.root / "gamedata" / "pokestadium" / "pokestadium.sav";
    CHECK(lib.canonical_path(sid) == canonical);
    const fs::path working = paths.sessions() / "pokestadium-1" / "pokestadium.sav";

    // First play: no file yet, so the game starts with blank memory. It may never save.
    write_file(working, "stale");
    CHECK(lib.backup_before_session(sid, &err));
    CHECK(lib.prepare_working_copy(sid, working, &err));
    CHECK(!fs::exists(working));
    CHECK(lib.commit(sid, working, &err));
    CHECK(!fs::exists(canonical));

    // One lock; the saved bytes land in gamedata.
    CHECK(lib.acquire(sid, "pokestadium-1", working));
    CHECK(!lib.acquire(sid, "pokestadium-2", working));
    const std::string first(app::kStadiumSaveSize, '\x11');
    write_file(working, first);
    CHECK(lib.commit(sid, working, &err));
    CHECK(platform::read_text(canonical) == first);
    lib.release(sid);

    // The next session gets it back, and a copy is kept before every session.
    for (int i = 0; i < 12; i++) {
        CHECK(lib.backup_before_session(sid, &err));
        CHECK(lib.prepare_working_copy(sid, working, &err));
        CHECK(platform::read_text(working) == platform::read_text(canonical));
        write_file(working, std::string(app::kStadiumSaveSize, (char)('a' + i)));
        CHECK(lib.commit(sid, working, &err));
    }
    const auto backups = lib.list_backups(sid);
    CHECK((int)backups.size() == app::SaveLibrary::kBackupsKept);
    CHECK(lib.backups_dir(sid) == paths.root / "gamedata" / "pokestadium" / "backups");
    if (!backups.empty())
        CHECK(platform::read_text(backups.front().path) == std::string(app::kStadiumSaveSize, 'a' + 10));

    // A session copy of another size is never kept, a library file of another size never played or backed up.
    const std::string good = platform::read_text(canonical);
    for (size_t size : {(size_t)0, (size_t)0x8000, app::kStadiumSaveSize - 1, app::kStadiumSaveSize + 1}) {
        write_file(working, std::string(size, 'x'));
        err.clear();
        CHECK(!lib.commit(sid, working, &err));
        CHECK(err.find(std::to_string(size)) != std::string::npos);
        CHECK(err.find("131072") != std::string::npos);
        CHECK(platform::read_text(canonical) == good);
        write_file(canonical, std::string(size, 'x'));
        err.clear();
        CHECK(!lib.prepare_working_copy(sid, working, &err));
        CHECK(err.find("pokestadium.sav") != std::string::npos);
        CHECK(!lib.backup_before_session(sid, &err));
        CHECK(lib.list_backups(sid).size() == backups.size());
        write_file(canonical, good);
    }

    // A crash: the session copy is set aside and the library's save stays.
    write_file(working, "HALF-WRITTEN");
    const fs::path q = lib.quarantine(sid, "pokestadium-1", working, &err);
    CHECK(platform::read_text(q) == "HALF-WRITTEN");
    CHECK(platform::read_text(canonical) == good);

    // It is no Game Boy save: not listed, not made, not imported, not counted in the Pokédex.
    CHECK(lib.saves_for_game("pokestadium").empty());
    std::string id;
    CHECK(lib.create_save("pokestadium", &id, &err) == app::SaveEdit::WrongGame);
    write_bytes(paths.root / "red.sav", make_sram(kRed, 0, 1, 1, 1));
    CHECK(lib.import_save("pokestadium", paths.root / "red.sav", &id, &err) != app::SaveEdit::Ok);
    write_file(paths.root / "big.sav", good);
    CHECK(lib.import_save("pokered", paths.root / "big.sav", &id, &err) == app::SaveEdit::WrongSize);
    CHECK(!lib.summarize(sid).valid);
    CHECK(lib.cartridge_save("pokestadium") == sid);

    // Moving the saves folder leaves it where it is.
    write_bytes(lib.canonical_path("pokered"), make_sram(kRed, 0, 1, 1, 1));
    const fs::path to = paths.root / "moved";
    app::SavesMove move;
    CHECK(lib.move_saves(to, [] { return true; }, &move, &err));
    CHECK(move.moved == 1);
    CHECK(fs::exists(to / "pokered.sav"));
    CHECK(!fs::exists(to / "pokestadium.sav"));
    CHECK(lib.canonical_path(sid) == canonical);
    CHECK(platform::read_text(canonical) == good);
    CHECK(lib.list_backups(sid).size() == backups.size());
    // Its lock still refuses the move, as every lock does.
    CHECK(lib.acquire(sid, "pokestadium-1", working));
    CHECK(!lib.move_saves(paths.root / "again", [] { return true; }, &move, &err));
    CHECK(move.busy);
}

static void test_port_assignment() {
    using app::ControllerKind;
    auto key = [](int i) { return app::pad_key(ControllerKind::XInput, i); };
    // Stadium in the game runtime has one player: port 1 is the XInput slot it was started with.
    CHECK((app::stadium_ports(0) == app::PortPads{key(0), -1, -1, -1}));
    CHECK((app::stadium_ports(2) == app::PortPads{key(2), -1, -1, -1}));
    CHECK((app::stadium_ports(-1) == app::PortPads{-1, -1, -1, -1}));
    // Never a generic controller, and never a second port.
    for (int slot = 0; slot < 4; slot++) {
        const app::PortPads p = app::stadium_ports(slot);
        CHECK(p[1] == -1 && p[2] == -1 && p[3] == -1);
        CHECK(p[0] != app::pad_key(ControllerKind::Generic, slot));
    }
}

static void test_tv_layout() {
    struct {
        double w;
        int h;
        double top, screen_w;
    } const cases[] = {{1280, 720, 96, 640}, {1920, 959, 110, 640}, {1920, 1080, 120, 800},
                       {2560, 1440, 160, 1067}, {3840, 2160, 240, 1600}, {1440, 2560, 280, 1292}};
    for (const auto& c : cases) {
        const app::TvLayout t = app::tv_layout(c.w, c.h, c.top);
        CHECK(std::abs(t.screen.w - c.screen_w) <= 1);
        CHECK(std::abs(t.screen.w * 3 - t.screen.h * 4) <= 4); // always 4:3
        // The screen inside the TV, both centred, the console centred below it, all in the window.
        CHECK(t.screen.x > t.tv.x && t.screen.y > t.tv.y);
        CHECK(t.screen.x + t.screen.w < t.tv.x + t.tv.w && t.screen.y + t.screen.h < t.tv.y + t.tv.h);
        CHECK(std::abs(t.tv.x * 2 + t.tv.w - c.w) <= 2);
        CHECK(std::abs(t.console.x * 2 + t.console.w - c.w) <= 2);
        CHECK(std::abs(t.cart.x * 2 + t.cart.w - c.w) <= 2);
        CHECK(t.cart.y >= t.tv.y + t.tv.h);
        CHECK(t.console.y >= t.cart.y);
        // In the smallest window only the TV's frame may reach up to the top row.
        CHECK(t.tv.y >= c.top - 1);
        CHECK(t.console.y + t.console.h <= c.h);
    }
}

static void test_game_environment() {
    auto filtered = [](const std::wstring& block) {
        const auto out = platform::game_environment(block.c_str());
        return std::wstring(out.begin(), out.end());
    };
    using namespace std::string_literals;
    CHECK(filtered(L"=C:=C:\\x\0PATH=p\0PSR_TURBO=1\0psr_Debug=2\0Recomp_X=3\0SPSR_A=4\0PSR=5\0"s) ==
          L"=C:=C:\\x\0PATH=p\0SPSR_A=4\0PSR=5\0\0"s);
    CHECK(filtered(L"PSR_TRANSFER_PAK_P1_ROM=x\0"s) == L"\0\0"s);
    // The Transfer Pak of this session, and no other one's.
    const auto with = platform::game_environment(L"A=1\0PSR_TRANSFER_PAK_P1_ROM=old\0", {{L"PSR_TRANSFER_PAK_P1_ROM", L"C:\\J\u00F6\u30DD\\r.gb"}});
    CHECK(std::wstring(with.begin(), with.end()) == L"A=1\0PSR_TRANSFER_PAK_P1_ROM=C:\\J\u00F6\u30DD\\r.gb\0\0"s);
    CHECK(filtered(L"\0"s) == L"\0\0"s);
}

static void test_start_decisions() {
    using app::StartAction;
    auto act = [](bool n64, int handhelds, bool stadium, bool this_one = false, bool pending = false) {
        return app::start_action(n64, app::RunningGames{handhelds, stadium, this_one, pending});
    };
    // Stadium never runs beside a Game Boy, and only once.
    CHECK(act(true, 0, false) == StartAction::Start);
    for (int n = 1; n <= 4; n++) CHECK(act(true, n, false) == StartAction::ConfirmStadium);
    CHECK(act(true, 0, true, true) == StartAction::Focus);
    CHECK(act(false, 0, true) == StartAction::ReplaceStadium);
    // Game Boy games as before.
    CHECK(act(false, 0, false) == StartAction::Start);
    CHECK(act(false, 3, false) == StartAction::Start);
    CHECK(act(false, 4, false) == StartAction::Full);
    CHECK(act(false, 2, false, true) == StartAction::Focus);
    // A game of the other console that is off, but still on the stage, is waited for.
    auto leaving = [](bool n64, int handhelds) {
        app::RunningGames r;
        r.handhelds = handhelds;
        r.leaving = true;
        return app::start_action(n64, r);
    };
    CHECK(leaving(true, 0) == StartAction::StartWhenEmpty);
    CHECK(leaving(false, 0) == StartAction::StartWhenEmpty);
    CHECK(leaving(true, 1) == StartAction::ConfirmStadium);
    // One start waits at a time.
    CHECK(act(false, 1, false, false, true) == StartAction::Wait);
    CHECK(act(true, 1, false, false, true) == StartAction::Wait);

    // Start once everything is off...
    using app::HeldAnswer;
    const std::vector<app::InstalledGame> games = {fake_game("pokered"), fake_game("pokeblue"), fake_game("pokestadium")};
    app::PendingStart p;
    CHECK(!p.waiting() && p.take(0, games).answer == HeldAnswer::Nothing);
    p.set(app::hold_game(games, 2));
    CHECK(p.waiting() && p.game().id == "pokestadium");
    CHECK(p.take(2, games).answer == HeldAnswer::Nothing);
    p.game_ended(true);
    CHECK(p.take(1, games).answer == HeldAnswer::Nothing);
    p.game_ended(true);
    const app::Held h = p.take(0, games);
    CHECK(h.answer == HeldAnswer::Go && h.index == 2);
    CHECK(!p.waiting() && p.take(0, games).answer == HeldAnswer::Nothing); // only once
    // ...but not when one of them ended other than cleanly, whichever it was.
    for (int bad = 0; bad < 2; bad++) {
        p.set(app::hold_game(games, 2));
        p.game_ended(bad != 0);
        p.game_ended(bad == 0);
        CHECK(!p.waiting());
        CHECK(p.take(0, games).answer == HeldAnswer::Nothing);
    }
    p.set(app::hold_game(games, 0));
    p.cancel();
    CHECK(p.take(0, games).answer == HeldAnswer::Nothing);
}

// --- Transfer Pak -------------------------------------------------------------

// A library with Stadium's save and Red, Blue, Yellow and a second Red in ports 1-4.
struct PakRig {
    app::DataPaths paths;
    app::SaveLibrary lib;
    std::vector<app::SaveUse> uses;
    std::map<std::string, std::vector<uint8_t>> before;

    explicit PakRig(const char* name) : paths{fresh_dir(name)}, lib(paths) {
        std::string err, second;
        lib.load(&err);
        lib.set_installed({fake_game("pokered"), fake_game("pokeblue"), fake_game("pokeyellow"), fake_game("pokestadium")});
        CHECK(lib.create_save("pokered", &second, &err) == app::SaveEdit::Ok);
        write_file(lib.canonical_path("pokestadium"), std::string(app::kStadiumSaveSize, 's'));
        int badges = 0;
        for (const char* id : {"pokered", "pokeblue", "pokeyellow"}) write_bytes(lib.canonical_path(id), make_sram(kRed, badges++, 1, 2, 3));
        write_bytes(lib.canonical_path(second), make_sram(kAsh, 7, 1, 2, 3));
        const fs::path dir = paths.sessions() / "pokestadium-1";
        uses = {{"pokestadium", dir / "pokestadium.sav", 0},
                {"pokered", dir / "port1" / "pokered.sav", 1},
                {"pokeblue", dir / "port2" / "pokeblue.sav", 2},
                {"pokeyellow", dir / "port3" / "pokeyellow.sav", 3},
                {second, dir / "port4" / "pokered.sav", 4}};
        remember();
    }
    void remember() {
        for (const auto& u : uses) before[u.save_id] = platform::read_bytes(lib.canonical_path(u.save_id));
    }
    // What a session leaves behind: every copy changed, the cartridges still whole.
    std::map<std::string, std::vector<uint8_t>> play() {
        std::map<std::string, std::vector<uint8_t>> after;
        for (const auto& u : uses) {
            after[u.save_id] = u.port ? make_sram(kAsh, u.port, 9, 9, u.port) : std::vector<uint8_t>(app::kStadiumSaveSize, 'n');
            write_bytes(u.working, after[u.save_id]);
        }
        return after;
    }
    bool library_unchanged() const {
        for (const auto& u : uses) {
            const fs::path p = lib.canonical_path(u.save_id);
            if (platform::read_bytes(p) != before.at(u.save_id)) return false;
            fs::path tmp = p;
            tmp += ".tmp";
            if (fs::is_regular_file(tmp)) return false;
        }
        return true;
    }
    bool any_locked() const {
        return std::any_of(uses.begin(), uses.end(), [&](const app::SaveUse& u) { return lib.is_locked(u.save_id); });
    }
};

static void test_session_saves() {
    PakRig r("pak-session");
    app::SessionSaves s(r.lib, "pokestadium-1", r.uses);
    CHECK(s.open() == app::SessionSaves::Open::Ok);
    CHECK(s.backup_error().empty());
    for (const auto& u : r.uses) {
        CHECK(r.lib.is_locked(u.save_id));
        CHECK(platform::read_bytes(u.working) == r.before[u.save_id]);
        CHECK(r.lib.list_backups(u.save_id).size() == 1);
    }
    CHECK(!s.changed());

    // While a save is in a port it can be exported, but not changed.
    std::string err, id;
    CHECK(r.lib.export_save("pokeblue", r.paths.root / "out.sav", &err) == app::SaveEdit::Ok);
    CHECK(r.lib.create_save("pokeblue", &id, &err) == app::SaveEdit::Locked);
    CHECK(r.lib.swap("pokered", "pokered") == app::SaveEdit::Locked);
    CHECK(r.lib.restore_backup("pokeblue", r.lib.list_backups("pokeblue")[0].path, &err) == app::SaveEdit::Locked);
    CHECK(r.lib.delete_save("pokered", &err) != app::SaveEdit::Ok);
    CHECK(!r.lib.acquire("pokeblue", "pokeblue-1", r.paths.sessions() / "x.sav"));

    // Stadium writes its own data over the first bytes and into the box banks: that is no damage.
    auto after = r.play();
    for (auto& [save, data] : after)
        if (data.size() == app::gen1::kSramSize) {
            std::fill(data.begin(), data.begin() + 0x20, (uint8_t)0xA5);
            std::fill(data.begin() + 0x4000, data.end(), (uint8_t)0xFF);
        }
    for (const auto& u : r.uses) write_bytes(u.working, after[u.save_id]);
    CHECK(s.changed());
    const app::CommitResult c = s.commit();
    CHECK(c.ok);
    for (const auto& u : r.uses) CHECK(platform::read_bytes(r.lib.canonical_path(u.save_id)) == after[u.save_id]);
    CHECK(!s.changed());
    s.close();
    CHECK(!r.any_locked());
    app::SaveLibrary again(r.paths);
    CHECK(again.load(&err).empty()); // no lock is left on disk

    // The next session starts from there, and its backup is what was just stored.
    app::SessionSaves next(r.lib, "pokestadium-1", r.uses);
    CHECK(next.open() == app::SessionSaves::Open::Ok);
    CHECK(platform::read_bytes(r.uses[2].working) == after["pokeblue"]);
    CHECK(platform::read_bytes(r.lib.list_backups("pokeblue")[0].path) == after["pokeblue"]);
    next.close();
}

static void test_session_saves_refused() {
    PakRig r("pak-refused");
    const std::string library = platform::read_text(r.paths.library());

    // The third save is in a running game: no save gets locked, nothing is copied.
    CHECK(r.lib.acquire("pokeblue", "pokeblue-1", r.paths.sessions() / "b.sav"));
    {
        app::SessionSaves s(r.lib, "pokestadium-1", r.uses);
        CHECK(s.open() == app::SessionSaves::Open::InUse);
        CHECK(s.problem_save() == "pokeblue");
        CHECK(!s.is_open());
        s.close();
    }
    CHECK(r.lib.is_locked("pokeblue")); // still the other game's
    for (const char* id : {"pokestadium", "pokered", "pokeyellow"}) CHECK(!r.lib.is_locked(id));
    CHECK(!fs::exists(r.paths.sessions() / "pokestadium-1"));
    CHECK(r.lib.list_backups("pokered").empty());
    r.lib.release("pokeblue");
    CHECK(platform::read_text(r.paths.library()) == library);

    // One save twice is refused as well.
    auto twice = r.uses;
    twice[2].save_id = "pokered";
    CHECK(app::SessionSaves(r.lib, "pokestadium-1", twice).open() == app::SessionSaves::Open::InUse);
    CHECK(!r.any_locked());

    // A damaged, empty or missing save never gets into a port.
    for (const std::vector<uint8_t>& bad : {std::vector<uint8_t>(app::gen1::kSramSize, 0xFF), std::vector<uint8_t>(100, 1), std::vector<uint8_t>()}) {
        write_bytes(r.lib.canonical_path("pokeyellow"), bad);
        app::SessionSaves s(r.lib, "pokestadium-1", r.uses);
        CHECK(s.open() == app::SessionSaves::Open::Unusable);
        CHECK(s.problem_save() == "pokeyellow");
        CHECK(!s.error().empty());
        s.close();
        CHECK(!r.any_locked());
    }
    write_bytes(r.lib.canonical_path("pokeyellow"), r.before["pokeyellow"]);

    // The locks cannot be recorded: nothing starts.
    fs::path in_the_way = r.paths.library();
    in_the_way += ".tmp";
    write_file(in_the_way / "x", "");
    {
        app::SessionSaves s(r.lib, "pokestadium-1", r.uses);
        CHECK(s.open() == app::SessionSaves::Open::Failed);
        CHECK(!s.error().empty());
        s.close();
    }
    CHECK(!r.any_locked());
    fs::remove_all(in_the_way);
    CHECK(r.library_unchanged());

    // A backup that fails is reported and stops nothing.
    write_file(r.lib.backups_dir("pokered"), "in the way");
    app::SessionSaves s(r.lib, "pokestadium-1", r.uses);
    CHECK(s.open() == app::SessionSaves::Open::Ok);
    CHECK(!s.backup_error().empty());
    CHECK(r.lib.list_backups("pokeblue").size() == 1);
    s.close();
}

// Every way storing can fail leaves the library as it was and every copy recoverable.
static void test_session_saves_all_or_none() {
    struct Case {
        const char* name;
        const char* failed;
        std::function<void(PakRig&)> spoil;
        bool copy_lost = false;
    };
    auto use = [](PakRig& r, const char* id) {
        return *std::find_if(r.uses.begin(), r.uses.end(), [&](const app::SaveUse& u) { return u.save_id == id; });
    };
    const Case cases[] = {
        {"checksum", "pokeyellow", [&](PakRig& r) {
             auto d = make_sram(kRed, 1, 1, 1, 1);
             d[app::gen1::kChecksum] ^= 0xFF; // as while the game is writing
             write_bytes(use(r, "pokeyellow").working, d);
         }},
        {"size", "pokeblue", [&](PakRig& r) { write_bytes(use(r, "pokeblue").working, std::vector<uint8_t>(0x7FFF, 1)); }},
        {"empty", "pokeblue", [&](PakRig& r) { write_file(use(r, "pokeblue").working, ""); }},
        {"missing", "pokered", [&](PakRig& r) { fs::remove(use(r, "pokered").working); }, true},
        {"own-missing", "pokestadium", [&](PakRig& r) { fs::remove(use(r, "pokestadium").working); }, true},
        {"own-size", "pokestadium", [&](PakRig& r) { write_file(use(r, "pokestadium").working, "short"); }},
        {"temporary", "pokeyellow", [&](PakRig& r) { // a folder where the new file would be written
             fs::path tmp = r.lib.canonical_path("pokeyellow");
             tmp += ".tmp";
             write_file(tmp / "x", "");
         }},
    };
    for (const Case& c : cases) {
        PakRig r((std::string("pak-none-") + c.name).c_str());
        app::SessionSaves s(r.lib, "pokestadium-1", r.uses);
        CHECK(s.open() == app::SessionSaves::Open::Ok);
        r.play();
        c.spoil(r);
        std::map<std::string, std::vector<uint8_t>> copies;
        for (const auto& u : r.uses) copies[u.save_id] = platform::read_bytes(u.working);
        const app::CommitResult res = s.commit();
        CHECK(!res.ok);
        CHECK(res.failed_save == c.failed);
        CHECK(!res.error.empty());
        CHECK(res.not_restored.empty());
        CHECK(r.library_unchanged());
        const auto aside = s.set_aside();
        CHECK(s.error().empty());
        CHECK(aside.size() == r.uses.size() - (c.copy_lost ? 1 : 0));
        for (const app::SetAside& a : aside) CHECK(platform::read_bytes(a.file) == copies[a.save_id]);
        s.close();
        CHECK(!r.any_locked());
        CHECK(r.library_unchanged());
    }

    // The second and the last of the files cannot be replaced: the ones before get their bytes back.
    for (int at : {1, 4}) {
        PakRig r("pak-replace");
        app::SessionSaves s(r.lib, "pokestadium-1", r.uses);
        CHECK(s.open() == app::SessionSaves::Open::Ok);
        r.play();
        int calls = 0;
        const auto res = r.lib.commit_all(r.uses, [&](const fs::path& target, std::string* err) {
            if (calls++ != at) return platform::replace_with_temporary(target, err);
            CHECK(platform::read_bytes(r.lib.canonical_path("pokestadium")) != r.before["pokestadium"]); // one is replaced already
            if (err) *err = "in the way";
            return false;
        });
        CHECK(!res.ok);
        CHECK(res.failed_save == r.uses[(size_t)at].save_id);
        CHECK(res.error == "in the way");
        CHECK(res.not_restored.empty());
        CHECK(r.library_unchanged());
        CHECK(s.set_aside().size() == r.uses.size());
        s.close();
    }

    // Putting one back fails too: the result names it, and its backup is from before.
    {
        PakRig r("pak-not-restored");
        app::SessionSaves s(r.lib, "pokestadium-1", r.uses);
        CHECK(s.open() == app::SessionSaves::Open::Ok);
        r.play();
        int calls = 0;
        const auto res = r.lib.commit_all(r.uses, [&](const fs::path& target, std::string* err) {
            return ++calls <= 2 && platform::replace_with_temporary(target, err);
        });
        CHECK(!res.ok);
        CHECK(res.failed_save == "pokeblue");
        CHECK((res.not_restored == std::vector<std::string>{"pokered", "pokestadium"}));
        CHECK(platform::read_bytes(r.lib.list_backups("pokered")[0].path) == r.before["pokered"]);
        CHECK(platform::read_bytes(r.lib.canonical_path("pokeblue")) == r.before["pokeblue"]);
        s.close();
    }

#ifdef _WIN32
    // The real thing: another program has a library file open.
    {
        PakRig r("pak-open-file");
        app::SessionSaves s(r.lib, "pokestadium-1", r.uses);
        CHECK(s.open() == app::SessionSaves::Open::Ok);
        r.play();
        std::ifstream reader(r.lib.canonical_path("pokeyellow"), std::ios::binary);
        const auto res = s.commit();
        CHECK(!res.ok);
        CHECK(res.failed_save == "pokeyellow");
        reader.close();
        CHECK(r.library_unchanged());
        s.close();
    }
#endif
}

static void test_session_saves_recover() {
    // A crash: the copies go back to the right games.
    PakRig r("pak-recover");
    app::SessionSaves s(r.lib, "pokestadium-1", r.uses);
    CHECK(s.open() == app::SessionSaves::Open::Ok);
    const auto after = r.play();
    CHECK(s.set_aside().size() == 5);
    s.close();
    CHECK(r.library_unchanged());
    std::string err, id;
    CHECK(r.lib.list_quarantined("pokered").size() == 2);
    CHECK(r.lib.list_quarantined("pokeblue").size() == 1);
    for (const char* game : {"pokeblue", "pokeyellow"}) {
        const auto q = r.lib.list_quarantined(game);
        if (q.size() != 1) continue;
        CHECK(q[0].save_id == game);
        CHECK(r.lib.recover_quarantined(q[0].dir, &id, &err) == app::SaveEdit::Ok);
        CHECK(r.lib.record(id)->game_id == game);
        CHECK(platform::read_bytes(r.lib.canonical_path(id)) == after.at(game));
    }
    for (const auto& q : r.lib.list_quarantined("pokered")) {
        CHECK(r.lib.recover_quarantined(q.dir, &id, &err) == app::SaveEdit::Ok);
        CHECK(platform::read_bytes(r.lib.canonical_path(id)) == after.at(q.save_id));
    }

    // The host itself was ended: the next start sets all five aside and frees the saves.
    PakRig h("pak-host-killed");
    app::SessionSaves open(h.lib, "pokestadium-1", h.uses);
    CHECK(open.open() == app::SessionSaves::Open::Ok);
    const auto played = h.play();
    app::SaveLibrary again(h.paths);
    const auto aside = again.load(&err);
    CHECK(aside.size() == 5);
    for (const auto& u : h.uses) CHECK(!again.is_locked(u.save_id));
    CHECK(h.library_unchanged());
    CHECK(again.list_quarantined("pokered").size() == 2);
    for (const auto& q : again.list_quarantined("pokeyellow")) CHECK(platform::read_bytes(q.file) == played.at("pokeyellow"));
}

// The host ends while it replaces the files of one session: the next start finishes it.
static void test_session_saves_interrupted() {
    PakRig r("pak-interrupted");
    app::SessionSaves s(r.lib, "pokestadium-1", r.uses);
    CHECK(s.open() == app::SessionSaves::Open::Ok);
    const auto after = r.play();
    const fs::path crashed = r.paths.root / "crashed.json";
    int calls = 0;
    const auto res = r.lib.commit_all(r.uses, [&](const fs::path& target, std::string* err) {
        if (++calls == 3) fs::copy_file(r.paths.library(), crashed); // as it is now, with two of five replaced
        return platform::replace_with_temporary(target, err);
    });
    CHECK(res.ok);
    const std::string done = platform::read_text(r.paths.library());
    CHECK(done.find("storing") == std::string::npos);
    auto mixed = [&] {
        for (size_t i = 2; i < r.uses.size(); i++) write_bytes(r.lib.canonical_path(r.uses[i].save_id), r.before[r.uses[i].save_id]);
        fs::copy_file(crashed, r.paths.library(), fs::copy_options::overwrite_existing);
    };
    mixed();
    std::string err;
    {
        app::SaveLibrary again(r.paths);
        CHECK(again.load(&err).empty()); // nothing to set aside
        for (const auto& u : r.uses) {
            CHECK(platform::read_bytes(again.canonical_path(u.save_id)) == after.at(u.save_id));
            CHECK(!again.is_locked(u.save_id));
            CHECK(!fs::exists(u.working));
        }
    }
    // A copy is gone: what is left is set aside as after any other end.
    for (const auto& u : r.uses) write_bytes(u.working, after.at(u.save_id));
    fs::remove(r.uses[4].working);
    mixed();
    app::SaveLibrary again(r.paths);
    CHECK(again.load(&err).size() == 4);
    CHECK(!again.is_locked("pokered"));
}

// The first session with Stadium: it has no save of its own yet.
static void test_session_saves_first() {
    for (bool fails : {false, true}) {
        PakRig r("pak-first");
        const fs::path own = r.lib.canonical_path("pokestadium");
        fs::remove(own);
        app::SessionSaves s(r.lib, "pokestadium-1", r.uses);
        CHECK(s.open() == app::SessionSaves::Open::Ok);
        CHECK(!fs::exists(r.uses[0].working));
        const auto after = r.play();
        int calls = 0;
        const auto res = r.lib.commit_all(r.uses, [&](const fs::path& target, std::string* err) {
            return (!fails || ++calls != 3) && platform::replace_with_temporary(target, err);
        });
        CHECK(res.ok == !fails);
        CHECK(res.not_restored.empty());
        CHECK(fs::exists(own) == !fails); // put back means gone again
        CHECK(platform::read_bytes(r.lib.canonical_path("pokered")) == (fails ? r.before : after).at("pokered"));
        s.close();
    }
    // It may also never save of its own.
    PakRig r("pak-no-own");
    fs::remove(r.lib.canonical_path("pokestadium"));
    app::SessionSaves s(r.lib, "pokestadium-1", r.uses);
    CHECK(s.open() == app::SessionSaves::Open::Ok);
    const auto after = r.play();
    fs::remove(r.uses[0].working);
    CHECK(s.commit().ok);
    CHECK(!fs::exists(r.lib.canonical_path("pokestadium")));
    CHECK(platform::read_bytes(r.lib.canonical_path("pokeblue")) == after.at("pokeblue"));
    s.close();
}

// library.json that cannot be written: every write after the first `ok_first` fails.
static app::MetadataWriter metadata_failing_after(int ok_first, std::shared_ptr<int> calls = std::make_shared<int>(0)) {
    return [ok_first, calls](const fs::path& file, const std::string& text, std::string* err) {
        if ((*calls)++ < ok_first) return platform::write_text_atomic(file, text, err);
        if (err) *err = "the disk is full";
        return false;
    };
}

// A game starts only once its saves are locked in library.json, one save as well as several.
static void test_locks_not_recorded() {
    {
        app::DataPaths paths{fresh_dir("locks-one")};
        app::SaveLibrary lib(paths);
        std::string err;
        lib.load(&err);
        lib.set_installed({fake_game("pokeblue")});
        const std::vector<uint8_t> bytes = make_sram(kRed, 2, 1, 1, 1);
        write_bytes(lib.canonical_path("pokeblue"), bytes);
        const std::string library = platform::read_text(paths.library());
        const std::vector<app::SaveUse> uses = {{"pokeblue", paths.sessions() / "pokeblue-1" / "saves" / "pokeblue.srm", 0}};
        lib.set_metadata_writer(metadata_failing_after(0));
        app::SessionSaves s(lib, "pokeblue-1", uses);
        CHECK(s.open() == app::SessionSaves::Open::Failed);
        CHECK(s.locks_not_recorded());
        CHECK(!s.is_open());
        CHECK(s.problem_save().empty());
        CHECK(s.error().find("the disk is full") != std::string::npos);
        s.close();
        CHECK(!lib.is_locked("pokeblue"));
        CHECK(!lib.acquire("pokeblue", "pokeblue-1", uses[0].working));
        CHECK(!lib.is_locked("pokeblue"));
        CHECK(platform::read_text(paths.library()) == library);
        CHECK(platform::read_bytes(lib.canonical_path("pokeblue")) == bytes);
        CHECK(!fs::exists(uses[0].working));
        CHECK(lib.list_backups("pokeblue").empty());
        {
            app::SaveLibrary again(paths);
            CHECK(again.load(&err).empty());
            CHECK(!again.is_locked("pokeblue"));
        }
        // Once library.json can be written again, the same start works.
        lib.set_metadata_writer({});
        app::SessionSaves retry(lib, "pokeblue-1", uses);
        CHECK(retry.open() == app::SessionSaves::Open::Ok);
        CHECK(lib.is_locked("pokeblue"));
        CHECK(platform::read_bytes(uses[0].working) == bytes);
        CHECK(platform::read_text(paths.library()).find("pokeblue-1") != std::string::npos);
        retry.close();
        CHECK(!lib.is_locked("pokeblue"));
    }
    for (size_t n : {2, 5}) {
        PakRig r("locks-several");
        r.uses.resize(n);
        const std::string library = platform::read_text(r.paths.library());
        r.lib.set_metadata_writer(metadata_failing_after(0));
        app::SessionSaves s(r.lib, "pokestadium-1", r.uses);
        CHECK(s.open() == app::SessionSaves::Open::Failed);
        CHECK(s.locks_not_recorded());
        CHECK(s.problem_save().empty());
        s.close();
        CHECK(!r.any_locked());
        CHECK(r.library_unchanged());
        CHECK(platform::read_text(r.paths.library()) == library);
        for (const auto& u : r.uses) CHECK(!fs::exists(u.working));
        r.lib.set_metadata_writer({});
        app::SessionSaves retry(r.lib, "pokestadium-1", r.uses);
        CHECK(retry.open() == app::SessionSaves::Open::Ok);
        retry.close();
        CHECK(!r.any_locked());
    }
}

// A save in use and a save that is not there are told apart.
static void test_locks_contention() {
    app::DataPaths paths{fresh_dir("locks-contention")};
    app::SaveLibrary lib(paths);
    std::string err, refused, second;
    lib.load(&err);
    lib.set_installed({fake_game("pokered")});
    write_bytes(lib.canonical_path("pokered"), make_sram(kRed, 1, 1, 1, 1));
    CHECK(lib.create_save("pokered", &second, &err) == app::SaveEdit::Ok);
    const fs::path w = paths.sessions() / "w.sav";
    CHECK(lib.acquire("pokered", "pokered-1", w));
    CHECK(lib.acquire_all({{"pokered", w, 0}}, "pokered-2", &refused, &err) == app::LockResult::InUse);
    CHECK(refused == "pokered");
    {
        app::SessionSaves s(lib, "pokered-2", {{"pokered", w, 0}});
        CHECK(s.open() == app::SessionSaves::Open::InUse);
        CHECK(s.problem_save() == "pokered");
        s.close();
    }
    CHECK(lib.is_locked("pokered")); // still the first game's
    lib.release("pokered");
    refused.clear();
    CHECK(lib.acquire_all({{"pokered", w, 0}, {"nosuch", w, 0}}, "pokered-1", &refused, &err) == app::LockResult::NoSuchSave);
    CHECK(refused == "nosuch");
    CHECK(!lib.is_locked("pokered"));
    {
        app::SessionSaves s(lib, "pokered-1", {{"nosuch", w, 0}});
        CHECK(s.open() == app::SessionSaves::Open::Failed);
        CHECK(s.problem_save() == "nosuch");
        CHECK(!s.error().empty());
        s.close();
    }
    CHECK(lib.delete_save("pokered", &err) == app::SaveEdit::Ok);
    app::SessionSaves s(lib, "pokered-1", {{"pokered", w, 0}});
    CHECK(s.open() == app::SessionSaves::Open::Failed);
    CHECK(s.problem_save() == "pokered");
    s.close();
    CHECK(!lib.is_locked("pokered"));
}

// What the host leaves on disk when it ends at one point of storing, and what two starts after it make of it.
struct HostEnd {
    std::string library;
    std::map<fs::path, std::vector<uint8_t>> files;
    void take(PakRig& r) {
        library = platform::read_text(r.paths.library());
        files.clear();
        for (const auto& u : r.uses)
            for (const fs::path& p : {r.lib.canonical_path(u.save_id), u.working}) {
                bool ok = false;
                std::vector<uint8_t> data = platform::read_bytes(p, &ok);
                if (ok) files[p] = std::move(data);
            }
    }
    void put_back(PakRig& r) const {
        for (const auto& u : r.uses) {
            fs::remove(u.working);
            fs::remove(r.lib.canonical_path(u.save_id));
        }
        for (const auto& [p, data] : files) write_bytes(p, data);
        write_file(r.paths.library(), library);
    }
};

// Every save is all new or all old, and the copies that would make it new are kept somewhere.
static std::string whole_set(PakRig& r, const std::map<std::string, std::vector<uint8_t>>& after) {
    size_t now = 0, was = 0;
    for (const auto& u : r.uses) {
        const std::vector<uint8_t> data = platform::read_bytes(r.lib.canonical_path(u.save_id));
        now += data == after.at(u.save_id);
        was += data == r.before.at(u.save_id);
    }
    return now == r.uses.size() ? "new" : was == r.uses.size() ? "old" : "mixed";
}

static void reopen_twice(PakRig& r, const std::map<std::string, std::vector<uint8_t>>& after, const char* expect) {
    std::string err;
    for (int i = 0; i < 2; i++) {
        app::SaveLibrary again(r.paths);
        again.load(&err);
        CHECK(whole_set(r, after) == expect);
        for (const auto& u : r.uses) CHECK(!again.is_locked(u.save_id));
        CHECK(platform::read_text(r.paths.library()).find("storing") == std::string::npos);
    }
}

// library.json cannot say that the saves are being stored: not one file is replaced.
static void test_store_marker_not_written() {
    PakRig r("store-marker");
    app::SessionSaves s(r.lib, "pokestadium-1", r.uses);
    CHECK(s.open() == app::SessionSaves::Open::Ok);
    const auto after = r.play();
    const std::string library = platform::read_text(r.paths.library());
    r.lib.set_metadata_writer(metadata_failing_after(0));
    int replaced = 0;
    const auto res = r.lib.commit_all(r.uses, [&](const fs::path& target, std::string* err) {
        replaced++;
        return platform::replace_with_temporary(target, err);
    });
    CHECK(!res.ok);
    CHECK(replaced == 0);
    CHECK(res.error.find("the disk is full") != std::string::npos);
    CHECK(res.not_restored.empty());
    CHECK(r.library_unchanged());
    CHECK(platform::read_text(r.paths.library()) == library);
    for (const auto& u : r.uses) {
        CHECK(platform::read_bytes(u.working) == after.at(u.save_id));
        CHECK(r.lib.is_locked(u.save_id));
    }
    // Nothing is marked in memory either: once library.json can be written, the same store works.
    r.lib.set_metadata_writer({});
    CHECK(s.commit().ok);
    CHECK(whole_set(r, after) == "new");
    s.close();
    CHECK(!r.any_locked());
    CHECK(r.lib.list_quarantined("pokered").empty());
}

// The host ends after the first of the files was replaced: the next start finishes the set, and a
// start after that changes nothing.
static void test_store_interrupted_first() {
    PakRig r("store-first");
    app::SessionSaves s(r.lib, "pokestadium-1", r.uses);
    CHECK(s.open() == app::SessionSaves::Open::Ok);
    const auto after = r.play();
    HostEnd end;
    int calls = 0;
    const auto res = r.lib.commit_all(r.uses, [&](const fs::path& target, std::string* err) {
        if (++calls == 2) end.take(r); // one replaced, four to go
        return platform::replace_with_temporary(target, err);
    });
    CHECK(res.ok);
    end.put_back(r);
    CHECK(whole_set(r, after) == "mixed");
    CHECK(end.library.find("storing") != std::string::npos);
    reopen_twice(r, after, "new");
    for (const auto& u : r.uses) CHECK(!fs::exists(u.working));

    // The first start cannot write library.json: it stores the files and keeps the copies, and the
    // next start stores the same copies again.
    end.put_back(r);
    {
        app::SaveLibrary again(r.paths, metadata_failing_after(0));
        std::string err;
        again.load(&err);
        CHECK(whole_set(r, after) == "new");
        for (const auto& u : r.uses) CHECK(fs::exists(u.working));
    }
    CHECK(platform::read_text(r.paths.library()).find("storing") != std::string::npos);
    reopen_twice(r, after, "new");
}

// A file cannot be put back after a failure: the set is stored again from the checked copies. When
// that fails too, every save keeps its lock, its mark and its copy, and the next start finishes the set.
static void test_store_rollback_failed() {
    auto run = [](const char* name, const std::function<bool(int)>& fails) {
        auto r = std::make_unique<PakRig>(name);
        auto s = std::make_unique<app::SessionSaves>(r->lib, "pokestadium-1", r->uses);
        CHECK(s->open() == app::SessionSaves::Open::Ok);
        r->play();
        int calls = 0;
        auto res = r->lib.commit_all(r->uses, [&](const fs::path& target, std::string* err) {
            if (fails(++calls)) {
                if (err) *err = "in the way";
                return false;
            }
            return platform::replace_with_temporary(target, err);
        });
        return std::make_tuple(std::move(r), std::move(s), res);
    };
    auto copies = [](PakRig& r) {
        std::map<std::string, std::vector<uint8_t>> a;
        for (const auto& u : r.uses) a[u.save_id] = platform::read_bytes(u.working);
        return a;
    };
    {
        // The third file fails and the second cannot be put back; storing them all again works.
        auto [r, s, res] = run("store-rollback-forward", [](int call) { return call == 3 || call == 4; });
        CHECK(res.ok);
        CHECK(!res.waiting && res.not_restored.empty());
        CHECK(whole_set(*r, copies(*r)) == "new");
        CHECK(platform::read_text(r->paths.library()).find("storing") == std::string::npos);
        s->close();
        CHECK(!r->any_locked());
    }
    // From the third call on nothing can be replaced: half stored, and storing again fails too.
    auto stuck = [](int call) { return call > 2; };
    {
        // The host ends now.
        auto [r, s, res] = run("store-rollback-end", stuck);
        CHECK(!res.ok && res.waiting);
        CHECK((res.not_restored == std::vector<std::string>{"pokered", "pokestadium"}));
        CHECK(platform::read_text(r->paths.library()).find("storing") != std::string::npos);
        const auto after = copies(*r);
        CHECK(whole_set(*r, after) == "mixed");
        reopen_twice(*r, after, "new");
        for (const auto& u : r->uses) CHECK(!fs::exists(u.working));
    }
    {
        // The session goes on: no copy is set aside, every save keeps its lock, and a new game
        // with one of them is told to wait for the next start.
        auto [r, s, res] = run("store-rollback-session", stuck);
        CHECK(res.waiting);
        const auto after = copies(*r);
        CHECK(s->waiting());
        CHECK(s->set_aside().empty());
        s->close();
        for (const auto& u : r->uses) {
            CHECK(r->lib.is_locked(u.save_id));
            CHECK(r->lib.store_waiting(u.save_id));
            CHECK(platform::read_bytes(u.working) == after.at(u.save_id));
        }
        CHECK(r->lib.store_waiting_in("pokestadium-1"));
        CHECK(r->lib.list_quarantined("pokered").empty());
        CHECK(platform::read_text(r->paths.library()).find("storing") != std::string::npos);
        app::SessionSaves next(r->lib, "pokestadium-2", r->uses);
        CHECK(next.open() == app::SessionSaves::Open::Failed);
        CHECK(next.save_waiting());
        CHECK(next.problem_save() == "pokestadium");
        next.close();
        std::string err;
        CHECK(!app::clear_session_slot(r->lib, "pokestadium", "pokestadium-1", &err));
        CHECK(fs::exists(r->uses[0].working));
        r->lib.release("pokered");
        CHECK(r->lib.is_locked("pokered"));
        // The next start of the app finishes the set.
        reopen_twice(*r, after, "new");
    }
}

// Every file was put back, but the mark could not be cleared: the next start stores the whole set
// from the copies, never leaving it mixed.
static void test_store_mark_not_cleared() {
    PakRig r("store-not-cleared");
    app::SessionSaves s(r.lib, "pokestadium-1", r.uses);
    CHECK(s.open() == app::SessionSaves::Open::Ok);
    const auto after = r.play();
    r.lib.set_metadata_writer(metadata_failing_after(1)); // the mark, then nothing
    int calls = 0;
    const auto res = r.lib.commit_all(r.uses, [&](const fs::path& target, std::string* err) {
        if (++calls == 3) {
            if (err) *err = "in the way";
            return false;
        }
        return platform::replace_with_temporary(target, err);
    });
    CHECK(!res.ok);
    CHECK(res.not_restored.empty());
    CHECK(whole_set(r, after) == "old");
    CHECK(platform::read_text(r.paths.library()).find("storing") != std::string::npos);
    for (const auto& u : r.uses) CHECK(platform::read_bytes(u.working) == after.at(u.save_id));
    reopen_twice(r, after, "new");
}

// The files are stored, but library.json cannot be written after them: stored all the same.
static void test_store_metadata_pending() {
    {
        PakRig r("store-pending");
        app::SessionSaves s(r.lib, "pokestadium-1", r.uses);
        CHECK(s.open() == app::SessionSaves::Open::Ok);
        const auto after = r.play();
        r.lib.set_metadata_writer(metadata_failing_after(1)); // the mark, then nothing
        const auto res = s.commit();
        CHECK(res.ok);
        CHECK(res.metadata_pending);
        CHECK(res.metadata_error.find("the disk is full") != std::string::npos);
        CHECK(whole_set(r, after) == "new");
        CHECK(platform::read_text(r.paths.library()).find("storing") != std::string::npos);
        // The host ends with the copies still there: the next starts store the same bytes again.
        HostEnd end;
        end.take(r);
        reopen_twice(r, after, "new");
        // Or the session goes on and gives the saves back: nothing is set aside.
        end.put_back(r);
        s.close();
        CHECK(!r.any_locked());
        CHECK(r.lib.list_quarantined("pokered").empty());
    }
    {
        // One save: no mark, the files stored, the record of it not written.
        app::DataPaths paths{fresh_dir("store-pending-one")};
        app::SaveLibrary lib(paths);
        std::string err;
        lib.load(&err);
        lib.set_installed({fake_game("pokeblue")});
        write_bytes(lib.canonical_path("pokeblue"), make_sram(kRed, 2, 1, 1, 1));
        const fs::path w = paths.sessions() / "pokeblue-1" / "saves" / "pokeblue.srm";
        app::SessionSaves s(lib, "pokeblue-1", {{"pokeblue", w, 0}});
        CHECK(s.open() == app::SessionSaves::Open::Ok);
        const std::vector<uint8_t> played = make_sram(kAsh, 3, 1, 1, 1);
        write_bytes(w, played);
        lib.set_metadata_writer(metadata_failing_after(0));
        const auto res = s.commit();
        CHECK(res.ok && res.metadata_pending);
        CHECK(platform::read_bytes(lib.canonical_path("pokeblue")) == played);
        s.close();
    }
}

static void test_pak_offered() {
    using app::pak::CartState;
    app::DataPaths paths{fresh_dir("pak-offered")};
    app::SaveLibrary lib(paths);
    std::string err, red2, blue2, red3;
    lib.load(&err);
    app::InstalledGame gold = fake_game("pokegold");
    std::vector<app::InstalledGame> games = {fake_game("pokeyellow"), gold, fake_game("pokered"), fake_game("pokeblue"), fake_game("pokestadium")};
    for (auto& g : games) g.source = app::RomSource{fs::path("roms") / (g.game.id + ".zip"), "", std::string(40, 'a')};
    lib.set_installed(games);
    // Decided by the game, never by the bytes: a Red save in Gold's cartridge is not offered.
    write_bytes(lib.canonical_path("pokegold"), make_sram(kRed, 1, 1, 1, 1));
    write_bytes(lib.canonical_path("pokered"), make_sram(kRed, 1, 1, 1, 1));
    CHECK(lib.create_save("pokered", &red2, &err) == app::SaveEdit::Ok); // red2 is in the cartridge now
    write_bytes(lib.canonical_path(red2), make_sram(kAsh, 1, 1, 1, 1));
    auto damaged = make_sram(kAsh, 1, 1, 1, 1);
    damaged[0x2600] ^= 1;
    write_bytes(lib.canonical_path("pokeblue"), damaged);

    auto carts = app::pak::offered(lib, games);
    CHECK(carts.size() == 4);
    if (carts.size() == 4) {
        // Shelf order first, then the save that is in no cartridge.
        CHECK(carts[0].save_id == "pokeyellow" && carts[0].in_cartridge && carts[0].state == CartState::NoData);
        CHECK(carts[1].save_id == red2 && carts[1].in_cartridge && carts[1].state == CartState::Ready && carts[1].game == 2);
        CHECK(carts[2].save_id == "pokeblue" && carts[2].state == CartState::Damaged);
        CHECK(carts[3].save_id == "pokered" && !carts[3].in_cartridge && carts[3].state == CartState::Ready);
    }
    CHECK(lib.acquire("pokered", "pokered-1", paths.sessions() / "r.sav"));
    CHECK(app::pak::offered(lib, games)[3].state == CartState::InUse);
    lib.release("pokered");
    // A game that is not installed offers nothing; neither do deleted saves.
    games.erase(games.begin() + 3);
    CHECK(app::pak::offered(lib, games).size() == 3);
    CHECK(lib.delete_save("pokered", &err) == app::SaveEdit::Ok);
    CHECK(app::pak::offered(lib, games).size() == 2);

    // --pak: one cartridge, in port 1, of a known dump in the ROMs folder.
    std::vector<app::PakCart> paks;
    CHECK(app::pak::carts_for({red2}, lib, games, &paks, &err) && paks.size() == 1);
    if (paks.size() == 1)
        CHECK(paks[0].port == 1 && paks[0].save_id == red2 && paks[0].game_id == "pokered" && paks[0].source.sha1.size() == 40 &&
              paks[0].source.file == fs::path("roms") / "pokered.zip");
    CHECK(app::pak::carts_for({}, lib, games, &paks, &err) && paks.empty());
    CHECK(app::pak::carts_for({red2, "-"}, lib, games, &paks, &err));
    for (const std::vector<std::string>& bad :
         {std::vector<std::string>{red2, red2}, {"pokegold"}, {"pokeyellow"}, {"pokestadium"}, {"nope"}})
        CHECK(!app::pak::carts_for(bad, lib, games, &paks, &err));
    CHECK(!app::pak::carts_for({"-", "-", "-", "-", "-"}, lib, games, &paks, &err)); // five ports, even empty
    CHECK(err == "a Nintendo 64 has four ports, and the game runtime one Transfer Pak, in port 1: give one save");
    CHECK(!app::pak::carts_for({red2, "-", "-", "-", "-"}, lib, games, &paks, &err) && err.find("one Transfer Pak") != std::string::npos);
    CHECK(!app::pak::carts_for({"-", red2}, lib, games, &paks, &err));
    CHECK(err == "the game runtime has one Transfer Pak, in port 1; '" + red2 + "' is for port 2");
    CHECK(!app::pak::carts_for({red2, "-", "-", red2}, lib, games, &paks, &err) && err.find("is for port 4") != std::string::npos);
    games[2].source.sha1.clear(); // Red's dump is not known: not offered
    CHECK(app::pak::offered(lib, games).size() == 1);
    for (auto& g : games) g.source = {}; // no ROMs folder: nothing is offered
    CHECK(app::pak::offered(lib, games).empty());
}

static void test_pak_picker() {
    using app::pak::CartState;
    using app::pak::Pick;
    using app::pak::Picker;
    auto cart = [](const std::string& id, CartState state = CartState::Ready) { return app::pak::Cart{id, "pokered", 0, true, state}; };
    std::vector<app::pak::Cart> carts = {cart("none", CartState::NoData), cart("a"), cart("b"), cart("c"), cart("d"), cart("e"), cart("bad", CartState::Damaged)};
    Picker p(carts);
    CHECK(p.port_count() == 1);
    CHECK(p.row() == Picker::Row::Carts && p.focused_cart() == 1); // the first one that can be used
    CHECK(!p.any_picked());

    // The core takes one cartridge: a second pick is refused, a swap goes through.
    CHECK(p.toggle(1) == Pick::Picked && p.in_port(0) == "a");
    CHECK(p.toggle(2) == Pick::Full && p.port_of("b") == -1);
    CHECK(p.toggle(1) == Pick::Unpicked && p.in_port(0).empty());
    CHECK(p.toggle(4) == Pick::Picked && p.port_of("d") == 0);
    CHECK(p.toggle(0) == Pick::Unusable && p.toggle(6) == Pick::Unusable && p.toggle(99) == Pick::Unusable);
    // The core has one Transfer Pak: a picker asked for the console's four ports (or for none)
    // still has exactly that one, and refuses a second cartridge.
    static_assert(app::pak::kPorts == 1, "the N64 core takes one Transfer Pak cartridge");
    for (int asked : {0, 1, 4, 9}) {
        Picker q(carts, asked);
        CHECK(q.port_count() == 1);
        CHECK(q.toggle(1) == Pick::Picked && q.toggle(2) == Pick::Full && q.port_of("a") == 0 && q.port_of("b") == -1);
    }

    // What the session gets: the cartridge in controller 1's pak, with its game's ROM.
    app::InstalledGame red = fake_game("pokered");
    red.source = app::RomSource{"roms/red.gb", "", std::string(40, 'a')};
    const auto out = p.session_carts({red});
    CHECK(out.size() == 1);
    if (out.size() == 1) CHECK(out[0].port == 1 && out[0].save_id == "d" && out[0].source.file == "roms/red.gb");

    // Focus: along the carts, down to Start, left to No thanks, back up to the same cart.
    CHECK(!p.move(0, -1));
    CHECK(p.move(1, 0) && p.focused_cart() == 2);
    CHECK(p.move(0, 1) && p.row() == Picker::Row::Buttons && p.focused_button() == Picker::kStart);
    CHECK(!p.move(1, 0));
    CHECK(p.move(-1, 0) && p.focused_button() == Picker::kNoThanks);
    CHECK(!p.move(0, 1));
    CHECK(p.move(0, -1) && p.row() == Picker::Row::Carts && p.focused_cart() == 2);
    p.focus_cart(6);
    CHECK(!p.move(1, 0) && p.focused_cart() == 6);
    p.focus_cart(0);
    CHECK(!p.move(-1, 0) && p.focused_cart() == 0);

    // A save that changed meanwhile is taken out; the focus stays on its save.
    p.focus_cart(3);
    carts[4].state = CartState::InUse; // d, in the pak
    carts.erase(carts.begin() + 1);    // a
    const auto gone = p.refresh(carts);
    CHECK((gone == std::vector<std::string>{"d"}));
    CHECK(p.focused_cart() == 2 && p.carts()[2].save_id == "c");
    CHECK(!p.any_picked() && p.refresh(carts).empty());
    // With the pak empty, Start cannot be reached.
    CHECK(p.toggle(2) == Pick::Picked && p.any_picked());
    p.focus_button(Picker::kStart);
    p.empty_port(0);
    CHECK(!p.any_picked() && p.focused_button() == Picker::kNoThanks);
    CHECK(!p.move(1, 0));

    // Nothing to use: the focus is on No thanks.
    Picker none({cart("x", CartState::NoData)});
    CHECK(!none.any_ready() && none.row() == Picker::Row::Buttons && none.focused_button() == Picker::kNoThanks);
    CHECK(none.move(0, -1) && none.focused_cart() == 0);
    Picker empty;
    CHECK(empty.row() == Picker::Row::Buttons && !empty.move(0, -1) && !empty.move(1, 0) && !empty.move(0, 1));
    CHECK(empty.refresh({cart("x")}).empty() && empty.focused_cart() == 0);
    CHECK(empty.move(0, -1) && empty.refresh({}).empty() && empty.row() == Picker::Row::Buttons);
}

// Stadium in the game runtime: the core's .srm, the cartridge beside the ROM, the loose ROM cache.
static void test_n64_stage() {
    namespace n64 = app::n64;
    const fs::path dir = fresh_dir("n64-stage");
    // The FlashRAM goes into the .srm word-swapped and comes back as it was.
    std::vector<uint8_t> flash(n64::kFlashSize);
    for (size_t i = 0; i < flash.size(); i++) flash[i] = (uint8_t)(i * 7 + 3);
    const auto srm = n64::srm_from_flash(flash);
    CHECK(srm.size() == 296960 && n64::kFlashOffset == 0x28800);
    CHECK(srm[n64::kFlashOffset] == flash[3] && srm[n64::kFlashOffset + 3] == flash[0]);
    CHECK(srm[0] == 0xFF && srm[0x20800] == 0xFF); // EEPROM and SRAM unused
    // The Controller Paks formatted as the core formats them: the ID blocks, a free index table.
    for (size_t pak = 0; pak < 4; pak++) {
        const size_t at = 0x800 + pak * n64::kControllerPakSize;
        CHECK(srm[at + 0x38] == 0x00 && srm[at + 0x39] == 0x01 && srm[at + 0x3E] == 0xFE && srm[at + 0x3F] == 0xF1);
        CHECK(srm[at + 0xDE] == 0xFE && srm[at + 0x101] == 0x71 && srm[at + 0x10B] == 0x03 && srm[at + 0x1FF] == 0x03);
        CHECK(srm[at + 0x109] == 0x00 && srm[at + 0x201] == 0x71 && srm[at + 0x300] == 0x00);
    }
    std::vector<uint8_t> back;
    CHECK(n64::flash_from_srm(srm, &back) && back == flash);
    CHECK(!n64::flash_from_srm(flash, &back));
    const auto blank = n64::srm_from_flash({});
    CHECK(blank.size() == n64::kSrmSize && blank[n64::kFlashOffset] == 0xFF && blank.back() == 0xFF);

    // A cartridge counts as changed by anything but Stadium's boot scratch bytes.
    const auto save = make_sram(kRed, 1, 1, 1, 1);
    auto scratch = save;
    for (size_t i = 0; i < n64::kBootScratchEnd; i++) scratch[i] ^= 0x5A;
    CHECK(!n64::cart_changed(save, save) && !n64::cart_changed(save, scratch));
    auto box = save;
    box[0x4100] ^= 1; // a PC box (bank 2)
    CHECK(n64::cart_changed(save, box));
    auto main = save;
    main[0x2600] ^= 1;
    CHECK(n64::cart_changed(save, main));
    CHECK(n64::cart_changed(save, std::vector<uint8_t>(save.begin(), save.begin() + 100)));
    // Too short to have scratch bytes: every byte counts.
    CHECK(n64::cart_changed({1, 2, 3}, {1, 2, 4}) && !n64::cart_changed({1, 2, 3}, {1, 2, 3}) && !n64::cart_changed({}, {}));

    // The stage's names follow the content's full file name.
    const auto st = n64::stage_plan(dir / "pokestadium-1", "pokestadium");
    CHECK(st.content.filename() == "pokestadium.z64" && st.cart_rom.filename() == "pokestadium.z64.gb" &&
          st.cart_save.filename() == "pokestadium.z64.sav" && st.dir.filename() == "stage");
    CHECK(app::session_save_file(dir, st.content).filename() == "pokestadium.srm");

    // The cache: unpacked once from the ROMs folder, checked by its SHA-1, reused, made again when damaged.
    app::DataPaths paths{dir / "data"};
    const std::vector<uint8_t> rom(4096, 0x37);
    write_bytes(dir / "roms" / "Game.Z64", rom);
    app::RomSource src{dir / "roms" / "Game.Z64", "", platform::sha1_hex(rom.data(), rom.size())};
    fs::path cached;
    bool made = false;
    std::string err;
    CHECK(n64::cache_rom(paths, src, &cached, &made, &err) && made);
    CHECK(cached == paths.root / "romcache" / (src.sha1 + ".z64") && platform::read_bytes(cached) == rom);
    CHECK(n64::cache_rom(paths, src, &cached, &made, &err) && !made);
    write_bytes(cached, std::vector<uint8_t>(10, 0));
    CHECK(n64::cache_rom(paths, src, &cached, &made, &err) && made && platform::read_bytes(cached) == rom);
    app::RomSource wrong = src;
    wrong.sha1 = std::string(40, '0');
    CHECK(!n64::cache_rom(paths, wrong, &cached, &made, &err) && !err.empty());
    app::RomSource odd = src;
    write_bytes(dir / "roms" / "game.txt", rom);
    odd.file = dir / "roms" / "game.txt";
    CHECK(!n64::cache_rom(paths, odd, &cached, &made, &err) && err.find("no Nintendo 64 or Game Boy ROM") != std::string::npos);
    CHECK(platform::read_bytes(src.file) == rom); // the ROMs folder is only read
    // Hard links on one volume; the same bytes either way.
    bool linked = false;
    fs::create_directories(st.dir);
    // (A volume without hard links gets a copy.)
    CHECK(n64::link_or_copy(cached, st.content, &linked, &err) && platform::read_bytes(st.content) == rom);
    CHECK(fs::hard_link_count(cached) == (linked ? 2u : 1u));
    CHECK(!n64::link_or_copy(dir / "missing.z64", st.cart_rom, &linked, &err));
}

// The saves of a Stadium session in the game runtime: what is stored and what is not.
static void test_n64_saves() {
    namespace n64 = app::n64;
    app::DataPaths paths{fresh_dir("n64-saves")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({fake_game("pokestadium"), fake_game("pokered")});
    const auto red = make_sram(kRed, 1, 1, 1, 1);
    write_bytes(lib.canonical_path("pokered"), red);
    std::vector<uint8_t> flash(n64::kFlashSize, 0xFF);
    flash[0x8001] = 0x50;
    write_bytes(lib.canonical_path("pokestadium"), flash);
    const fs::path sdir = paths.sessions() / "pokestadium-1";
    const auto st = n64::stage_plan(sdir, "pokestadium");
    const fs::path srm = sdir / "saves" / "pokestadium.srm";
    std::vector<app::SaveUse> uses = {{"pokestadium", srm, 0}, {"pokered", st.cart_save, 1}};
    auto open = [&] {
        auto s = std::make_unique<app::SessionSaves>(lib, "pokestadium-1", uses);
        CHECK(s->open() == app::SessionSaves::Open::Ok);
        return s;
    };
    auto s = open();
    CHECK(platform::read_bytes(st.cart_save) == red);
    const auto staged = platform::read_bytes(srm);
    std::vector<uint8_t> got;
    CHECK(staged.size() == n64::kSrmSize && n64::flash_from_srm(staged, &got) && got == flash);
    CHECK(staged[n64::kFlashOffset + 0x8002] == 0x50); // the core's byte order
    CHECK(!s->changed());
    // A look at the game: scratch bytes in the cartridge, the .srm written back as it was.
    auto boot = red;
    for (size_t i = 0; i < n64::kBootScratchEnd; i++) boot[i] = 0xA5;
    write_bytes(st.cart_save, boot);
    const auto stamp_red = fs::last_write_time(lib.canonical_path("pokered"));
    const auto stamp_own = fs::last_write_time(lib.canonical_path("pokestadium"));
    CHECK(s->commit().ok);
    CHECK(platform::read_bytes(lib.canonical_path("pokered")) == red);
    CHECK(fs::last_write_time(lib.canonical_path("pokered")) == stamp_red);
    CHECK(platform::read_bytes(lib.canonical_path("pokestadium")) == flash);
    CHECK(fs::last_write_time(lib.canonical_path("pokestadium")) == stamp_own); // not rewritten either
    s->close();

    // A change in the Lab (a PC box) and in Stadium's own save: both stored, Stadium's in the library's form.
    s = open();
    auto lab = red;
    lab[0x4123] ^= 0x10;
    for (size_t i = 0; i < n64::kBootScratchEnd; i++) lab[i] = 0xA5;
    write_bytes(st.cart_save, lab);
    auto newer = flash;
    newer[0x9000] = 0x12;
    write_bytes(srm, n64::srm_from_flash(newer));
    CHECK(s->changed());
    CHECK(s->commit().ok);
    CHECK(platform::read_bytes(lib.canonical_path("pokered")) == lab);
    CHECK(platform::read_bytes(lib.canonical_path("pokestadium")) == newer);
    s->close();

    // A half-written cartridge: nothing at all is stored.
    s = open();
    auto torn = lab;
    torn[0x2600] ^= 1;
    write_bytes(st.cart_save, torn);
    write_bytes(srm, n64::srm_from_flash(flash));
    CHECK(!s->commit().ok);
    CHECK(platform::read_bytes(lib.canonical_path("pokered")) == lab);
    CHECK(platform::read_bytes(lib.canonical_path("pokestadium")) == newer);
    // A crash: both copies are set aside, Stadium's as a save the library can keep.
    const auto aside = s->set_aside();
    CHECK(aside.size() == 2);
    for (const auto& a : aside) {
        if (a.save_id == "pokestadium") CHECK(a.file.filename() == "pokestadium.sav" && platform::read_bytes(a.file) == flash);
        else CHECK(a.save_id == "pokered" && platform::read_bytes(a.file) == torn);
    }
    s->close();

    // A stage left behind: its cartridge copy goes back to the save it came from.
    fs::create_directories(st.dir);
    write_bytes(st.cart_save, lab);
    write_file(st.cart_note, "pokered\n");
    CHECK(n64::staged_cart_save_id(st) == "pokered");
    CHECK(app::clear_session_slot(lib, "pokestadium", "pokestadium-1", &err));
    CHECK(!fs::exists(sdir));
    bool found = false;
    for (const auto& q : lib.list_quarantined("pokered")) found = found || q.save_id == "pokered";
    CHECK(found);
    // With no note, or one naming no save here, the copy is still kept, never removed; so is a
    // .srm of an odd size, as it is.
    auto aside_count = [&] {
        size_t n = 0;
        std::error_code ec;
        for (auto it = fs::recursive_directory_iterator(paths.quarantine(), ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
            n += it->path().filename() == "pokestadium.z64.sav" || it->path().filename() == "pokestadium.srm";
        return n;
    };
    const size_t had = aside_count();
    for (const char* note : {"", "pokered-77\n"}) {
        fs::create_directories(st.dir);
        write_bytes(st.cart_save, lab);
        if (*note) write_file(st.cart_note, note);
        CHECK(app::clear_session_slot(lib, "pokestadium", "pokestadium-1", &err));
        CHECK(!fs::exists(sdir));
    }
    CHECK(aside_count() == had + 2);
    fs::create_directories(srm.parent_path());
    write_bytes(srm, std::vector<uint8_t>(1000, 0x11));
    CHECK(app::clear_session_slot(lib, "pokestadium", "pokestadium-1", &err));
    CHECK(aside_count() == had + 3);
}

// Stadium 2 with a Gen 2 cartridge: the stage gets the 32 KiB of RAM alone, no clock file; what comes
// back is that RAM with the library's own block unchanged, never a clock from the session.
static void test_n64_gen2_carts() {
    namespace n64 = app::n64;
    using app::pak::CartState;
    app::DataPaths paths{fresh_dir("n64-gen2")};
    std::string err;
    const auto gold = make_gen2(false), block = clock_block();
    auto lab = make_gen2(false, 1);
    for (size_t i : {0x0C, 0x1C}) lab[i] = 0x5A;
    const fs::path sdir = paths.sessions() / "pokestadium2-1";
    const auto st = n64::stage_plan(sdir, "pokestadium2");
    const fs::path srm = sdir / "saves" / "pokestadium2.srm";
    // The staged copy is exactly the stage's cart_save; nothing else in the session is.
    CHECK(n64::staged_cart(st.cart_save) && n64::staged_cart(n64::stage_plan(sdir, "pokestadium").cart_save));
    CHECK(!n64::staged_cart(srm) && !n64::staged_cart(sdir / "saves" / "pokegold.sav") && !n64::staged_cart(st.content) &&
          !n64::staged_cart(st.dir / "pokestadium2.sav") && !n64::staged_cart(sdir / "port1" / "pokestadium2.z64.sav"));
    std::vector<app::SaveUse> uses = {{"pokestadium2", srm, 0}, {"pokegold", st.cart_save, 1}};
    auto any_rtc = [&] {
        std::error_code ec;
        for (auto it = fs::recursive_directory_iterator(sdir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
            if (it->path().extension() == ".rtc") return true;
        return false;
    };
    {
        app::SaveLibrary lib(paths);
        lib.load(&err);
        std::vector<app::InstalledGame> games = {fake_game("pokered"), fake_game("pokegold"), fake_game("pokecrystal"),
                                                 fake_game("pokestadium"), fake_game("pokestadium2")};
        for (auto& g : games) g.source = app::RomSource{fs::path("roms") / (g.game.id + ".zip"), "", std::string(40, 'a')};
        lib.set_installed(games);
        write_bytes(lib.canonical_path("pokered"), make_sram(kRed, 1, 1, 1, 1));
        write_bytes(lib.canonical_path("pokegold"), gold + block);
        write_bytes(lib.canonical_path("pokecrystal"), make_gen2(false)); // a Gold save in Crystal's cartridge
        const std::vector<std::string> six = {"pokered", "pokeblue", "pokeyellow", "pokegold", "pokesilver", "pokecrystal"};

        // The picker: Stadium takes Red, Blue and Yellow only; Stadium 2 all six, each checked as its own generation.
        CHECK(app::pak::offered(lib, games).size() == 1);
        const auto carts = app::pak::offered(lib, games, six);
        CHECK(carts.size() == 3);
        if (carts.size() == 3) {
            CHECK(carts[0].save_id == "pokered" && carts[0].state == CartState::Ready);
            CHECK(carts[1].save_id == "pokegold" && carts[1].state == CartState::Ready);
            CHECK(carts[2].save_id == "pokecrystal" && carts[2].state == CartState::Damaged);
        }
        std::vector<app::PakCart> paks;
        CHECK(!app::pak::carts_for({"pokegold"}, lib, games, &paks, &err));
        CHECK(err.find("Red, Blue or Yellow") != std::string::npos);
        CHECK(app::pak::carts_for({"pokegold"}, lib, games, &paks, &err, six) && paks.size() == 1 && paks[0].game_id == "pokegold");
        CHECK(!app::pak::carts_for({"pokecrystal"}, lib, games, &paks, &err, six));
        CHECK(app::pak::carts_for({"pokegold", "-"}, lib, games, &paks, &err, six) && paks.size() == 1 && paks[0].port == 1);
        // A Nintendo 64 game that takes no Game Boy game offers nothing.
        CHECK(app::pak::offered(lib, games, {}).empty());
        CHECK(!app::pak::carts_for({"pokered"}, lib, games, &paks, &err, {}));

        auto open = [&] {
            auto s = std::make_unique<app::SessionSaves>(lib, "pokestadium2-1", uses);
            CHECK(s->open() == app::SessionSaves::Open::Ok);
            return s;
        };
        // In: the 32 KiB of RAM, no clock file anywhere in the session.
        auto s = open();
        CHECK(platform::read_bytes(st.cart_save) == gold);
        CHECK(!any_rtc());
        CHECK(!s->changed());
        // A look: Stadium 2's boot bytes are no change, and this core has it write all of 0x00-0x1F, not
        // only 0x0C-0x0F and 0x1C-0x1F; nothing is rewritten.
        auto look = gold;
        for (size_t i = 0; i < n64::kBootScratchEnd; i++) look[i] = (uint8_t)(0x77 + i);
        write_bytes(st.cart_save, look);
        const auto stamp = fs::last_write_time(lib.canonical_path("pokegold"));
        CHECK(s->commit().ok);
        CHECK(platform::read_bytes(lib.canonical_path("pokegold")) == gold + block);
        CHECK(fs::last_write_time(lib.canonical_path("pokegold")) == stamp);
        s->close();

        // A change in the Lab: the new RAM, the library's block byte for byte, even with a clock file there.
        s = open();
        write_bytes(st.cart_save, lab);
        write_le_file(app::rtc_companion(st.cart_save), 12345);
        CHECK(s->changed());
        CHECK(s->commit().ok);
        const auto stored = platform::read_bytes(lib.canonical_path("pokegold"));
        CHECK(stored == lab + block);
        std::vector<uint8_t> sram, kept;
        CHECK(app::gen2::split(stored, &sram, &kept) && app::gen2::detect(sram) == app::gen2::Layout::GoldSilver && kept == block);
        fs::remove(app::rtc_companion(st.cart_save));
        s->close();

        // A half-written cartridge: nothing is stored. A crash sets it aside as it is, named as damaged.
        s = open();
        auto torn = lab;
        torn[0x2100] ^= 1;
        write_bytes(st.cart_save, torn);
        CHECK(!s->commit().ok);
        CHECK(platform::read_bytes(lib.canonical_path("pokegold")) == lab + block);
        bool aside = false;
        for (const auto& a : s->set_aside())
            if (a.save_id == "pokegold") aside = a.file.filename() == "pokegold-damaged.sav" && platform::read_bytes(a.file) == torn;
        CHECK(aside);
        s->close();
        // A whole copy is set aside as Gold's save with its block.
        s = open();
        write_bytes(st.cart_save, lab);
        aside = false;
        for (const auto& a : s->set_aside())
            if (a.save_id == "pokegold") aside = a.file.filename() == "pokegold.sav" && platform::read_bytes(a.file) == lab + block;
        CHECK(aside);
        s->close();
        // The library's save cannot be split while the session runs: the copy is not stored without its
        // block, and set aside as the RAM alone.
        s = open();
        write_bytes(st.cart_save, gold);
        write_bytes(lib.canonical_path("pokegold"), lab + block + std::vector<uint8_t>(10, 1));
        const auto failed = s->commit();
        CHECK(!failed.ok && failed.error.find("clock") != std::string::npos);
        aside = false;
        for (const auto& a : s->set_aside())
            if (a.save_id == "pokegold") aside = a.file.filename() == "pokegold-sram-only.sav" && platform::read_bytes(a.file) == gold;
        CHECK(aside);
        s->close();
        // Such a save never goes into the Transfer Pak: an oversized file is not staged.
        {
            app::SessionSaves bad(lib, "pokestadium2-1", uses);
            CHECK(bad.open() != app::SessionSaves::Open::Ok);
            CHECK(!fs::exists(st.cart_save));
            bad.close();
        }
        write_bytes(lib.canonical_path("pokegold"), lab + block);

        // A Gold save that never had a clock comes back without one.
        write_bytes(lib.canonical_path("pokegold"), gold);
        s = open();
        write_bytes(st.cart_save, lab);
        CHECK(s->commit().ok);
        CHECK(platform::read_bytes(lib.canonical_path("pokegold")) == lab);
        s->close();
        write_bytes(lib.canonical_path("pokegold"), gold + block);

        // The app ends between the two files: Stadium 2's save new, Gold's still old.
        s = open();
        std::vector<uint8_t> flash(n64::kFlashSize, 0xFF);
        flash[0x10] = 0x42;
        write_bytes(srm, n64::srm_from_flash(flash));
        write_bytes(st.cart_save, lab);
        const fs::path crashed = paths.root / "crashed.json";
        int calls = 0;
        CHECK(lib.commit_all(uses, [&](const fs::path& target, std::string* e) {
                     if (++calls == 2) fs::copy_file(paths.library(), crashed);
                     return platform::replace_with_temporary(target, e);
                 }).ok);
        write_bytes(lib.canonical_path("pokegold"), gold + block);
        fs::copy_file(crashed, paths.library(), fs::copy_options::overwrite_existing);
    }
    {
        app::SaveLibrary again(paths);
        CHECK(again.load(&err).empty());
        CHECK(platform::read_bytes(again.canonical_path("pokegold")) == lab + block);
        CHECK(!again.is_locked("pokegold") && !again.is_locked("pokestadium2"));
    }
    // The same, but the staged Gold copy is torn: nothing is finished, Gold keeps its save and block,
    // both copies are set aside.
    std::vector<uint8_t> own_before;
    {
        app::SaveLibrary lib(paths);
        lib.load(&err);
        own_before = platform::read_bytes(lib.canonical_path("pokestadium2"));
        app::SessionSaves s(lib, "pokestadium2-1", uses);
        CHECK(s.open() == app::SessionSaves::Open::Ok);
        std::vector<uint8_t> flash(n64::kFlashSize, 0xFF);
        flash[0x20] = 0x43;
        write_bytes(srm, n64::srm_from_flash(flash));
        auto lab2 = lab;
        lab2[0x2200] ^= 0x10;
        const uint16_t sum = app::gen2::checksum(lab2.data(), app::gen2::Layout::GoldSilver);
        lab2[0x2D69] = (uint8_t)sum;
        lab2[0x2D6A] = (uint8_t)(sum >> 8);
        write_bytes(st.cart_save, lab2);
        const fs::path crashed = paths.root / "crashed-torn.json";
        int calls = 0;
        CHECK(lib.commit_all(uses, [&](const fs::path& target, std::string* e) {
                     if (++calls == 2) fs::copy_file(paths.library(), crashed);
                     return platform::replace_with_temporary(target, e);
                 }).ok);
        write_bytes(lib.canonical_path("pokegold"), lab + block);
        write_bytes(lib.canonical_path("pokestadium2"), own_before);
        fs::copy_file(crashed, paths.library(), fs::copy_options::overwrite_existing);
        lab2[0x2100] ^= 1; // the copy is no longer whole
        write_bytes(st.cart_save, lab2);
    }
    app::SaveLibrary third(paths);
    CHECK(third.load(&err).size() == 2);
    CHECK(platform::read_bytes(third.canonical_path("pokegold")) == lab + block);
    CHECK(platform::read_bytes(third.canonical_path("pokestadium2")) == own_before);
    bool damaged = false;
    for (const auto& q : third.list_quarantined("pokegold")) damaged = damaged || q.file.filename() == "pokegold-damaged.sav";
    CHECK(damaged);
}

// Opening a session refuses a cartridge that is not whole for its own game, or not of a game the
// Transfer Pak takes, and leaves no lock; a Gen 1 save that was taken before is still taken.
static void test_n64_cart_open() {
    namespace n64 = app::n64;
    app::DataPaths paths{fresh_dir("n64-cart-open")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({fake_game("pokestadium2"), fake_game("pokered"), fake_game("pokegold"), fake_game("pokecrystal")});
    const auto st = n64::stage_plan(paths.sessions() / "pokestadium2-1", "pokestadium2");
    const std::vector<std::string> six = {"pokered", "pokeblue", "pokeyellow", "pokegold", "pokesilver", "pokecrystal"};
    auto try_open = [&](const std::string& id, const std::vector<std::string>& takes) {
        app::SessionSaves s(lib, "pokestadium2-1", {{id, st.cart_save, 1}});
        s.take_carts_of(takes);
        const auto r = s.open();
        const std::string problem = s.problem_save();
        s.close();
        CHECK(!lib.is_locked(id));
        return std::make_pair(r, problem);
    };
    using Open = app::SessionSaves::Open;
    write_bytes(lib.canonical_path("pokered"), make_sram(kRed, 1, 1, 1, 1));
    CHECK(app::summarize_bytes(make_sram(kRed, 1, 1, 1, 1)).valid);
    CHECK(try_open("pokered", six).first == Open::Ok);
    CHECK(try_open("pokered", app::pak::gen1_games()).first == Open::Ok);
    // A Gen 1 save with a block after it was never taken (not whole for Red), and still is not.
    write_bytes(lib.canonical_path("pokered"), make_sram(kRed, 1, 1, 1, 1) + clock_block());
    CHECK(!lib.summarize("pokered").gen1);
    CHECK(try_open("pokered", six) == std::make_pair(Open::Unusable, std::string("pokered")));
    // Gold: whole, taken by Stadium 2 only.
    write_bytes(lib.canonical_path("pokegold"), make_gen2(false) + clock_block());
    CHECK(lib.summarize("pokegold").valid);
    CHECK(try_open("pokegold", six).first == Open::Ok);
    CHECK(try_open("pokegold", app::pak::gen1_games()) == std::make_pair(Open::Unusable, std::string("pokegold")));
    // A Gold-layout save in Crystal's cartridge; a Gen 2 save with a wrong checksum.
    write_bytes(lib.canonical_path("pokecrystal"), make_gen2(false));
    CHECK(try_open("pokecrystal", six) == std::make_pair(Open::Unusable, std::string("pokecrystal")));
    auto broken = make_gen2(false);
    broken[0x2100] ^= 1;
    write_bytes(lib.canonical_path("pokegold"), broken + clock_block());
    CHECK(try_open("pokegold", six) == std::make_pair(Open::Unusable, std::string("pokegold")));
}

static void test_pak_picker_shape() {
    using namespace app::pak;
    const std::vector<std::string> six = {"pokered", "pokeblue", "pokeyellow", "pokegold", "pokesilver", "pokecrystal"};
    CHECK(picker_shape(gen1_games()).ports == 1 && picker_shape(gen1_games()).nothing == NothingText::Gen1);
    CHECK(picker_shape(six).ports == 1 && picker_shape(six).nothing == NothingText::AnyGameBoy);
    // Decided by the games, not by how many: Crystal alone is the second generation.
    CHECK(picker_shape({"pokecrystal"}).nothing == NothingText::AnyGameBoy);
    CHECK(picker_shape({"pokered", "pokeblue", "pokeyellow", "pokered"}).nothing == NothingText::Gen1);
    CHECK(picker_shape({}).nothing == NothingText::Gen1);
    CHECK(takes_game(six, "pokegold") && !takes_game(gen1_games(), "pokegold"));
}

// Stadium's first session in the game runtime: a FlashRAM it never wrote makes no save.
static void test_n64_first_look() {
    namespace n64 = app::n64;
    app::DataPaths paths{fresh_dir("n64-first")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({fake_game("pokestadium")});
    const fs::path srm = paths.sessions() / "pokestadium-1" / "saves" / "pokestadium.srm";
    app::SessionSaves s(lib, "pokestadium-1", {{"pokestadium", srm, 0}});
    CHECK(s.open() == app::SessionSaves::Open::Ok);
    write_bytes(srm, n64::srm_from_flash({}));
    CHECK(s.commit().ok);
    CHECK(!fs::exists(lib.canonical_path("pokestadium")));
    s.close();
}

// The app ended while it stored Stadium's save and the cartridge's: the next start finishes it,
// Stadium's in the library's form.
static void test_n64_interrupted_store() {
    namespace n64 = app::n64;
    app::DataPaths paths{fresh_dir("n64-interrupted")};
    std::string err;
    std::vector<uint8_t> flash(n64::kFlashSize, 0xFF), newer, red, lab;
    std::vector<app::SaveUse> uses;
    {
        app::SaveLibrary lib(paths);
        lib.load(&err);
        lib.set_installed({fake_game("pokestadium"), fake_game("pokered")});
        red = make_sram(kRed, 1, 1, 1, 1);
        write_bytes(lib.canonical_path("pokered"), red);
        write_bytes(lib.canonical_path("pokestadium"), flash);
        const fs::path sdir = paths.sessions() / "pokestadium-1";
        uses = {{"pokestadium", sdir / "saves" / "pokestadium.srm", 0},
                {"pokered", n64::stage_plan(sdir, "pokestadium").cart_save, 1}};
        app::SessionSaves s(lib, "pokestadium-1", uses);
        CHECK(s.open() == app::SessionSaves::Open::Ok);
        newer = flash;
        newer[0x100] = 0x42;
        write_bytes(uses[0].working, n64::srm_from_flash(newer));
        lab = red;
        lab[0x4123] ^= 0x10;
        write_bytes(uses[1].working, lab);
        const fs::path crashed = paths.root / "crashed.json";
        int calls = 0;
        CHECK(lib.commit_all(uses, [&](const fs::path& target, std::string* e) {
                     if (++calls == 2) fs::copy_file(paths.library(), crashed); // one of two replaced
                     return platform::replace_with_temporary(target, e);
                 }).ok);
        // As the app left it: library.json says "storing", Stadium's save new, Red's still old.
        write_bytes(lib.canonical_path("pokered"), red);
        fs::copy_file(crashed, paths.library(), fs::copy_options::overwrite_existing);
    }
    app::SaveLibrary again(paths);
    CHECK(again.load(&err).empty());
    CHECK(platform::read_bytes(again.canonical_path("pokestadium")) == newer); // 128 KiB, not the core's .srm
    CHECK(platform::read_bytes(again.canonical_path("pokered")) == lab);
    CHECK(!again.is_locked("pokestadium") && !again.is_locked("pokered"));
    // A torn cartridge copy is not finished: nothing is stored then, the copies are set aside.
    {
        app::SaveLibrary lib(paths);
        lib.load(&err);
        app::SessionSaves s(lib, "pokestadium-1", uses);
        CHECK(s.open() == app::SessionSaves::Open::Ok);
        auto more = newer;
        more[0x200] = 0x43;
        write_bytes(uses[0].working, n64::srm_from_flash(more));
        auto lab2 = lab;
        lab2[0x4124] ^= 0x10;
        write_bytes(uses[1].working, lab2);
        const fs::path crashed = paths.root / "crashed2.json";
        int calls = 0;
        CHECK(lib.commit_all(uses, [&](const fs::path& target, std::string* e) {
                     if (++calls == 2) fs::copy_file(paths.library(), crashed);
                     return platform::replace_with_temporary(target, e);
                 }).ok);
        write_bytes(lib.canonical_path("pokered"), lab);
        write_bytes(lib.canonical_path("pokestadium"), newer);
        fs::copy_file(crashed, paths.library(), fs::copy_options::overwrite_existing);
        lab2[0x2600] ^= 1; // the copy is no longer whole
        write_bytes(uses[1].working, lab2);
    }
    app::SaveLibrary third(paths);
    CHECK(third.load(&err).size() == 2); // both set aside
    CHECK(platform::read_bytes(third.canonical_path("pokered")) == lab);
    CHECK(platform::read_bytes(third.canonical_path("pokestadium")) == newer);
}

#include "rom_tests.hpp"
#include "gen3_tests.hpp"
#include "gen3link_tests.hpp"
#include "dolphin_tests.hpp"
#include "controls_tests.hpp"
#include "controls_golden.hpp"
#include "page_tests.hpp"
#include "game_definition_tests.hpp"
#include "launch_plan_tests.hpp"
#include "collection_tests.hpp"
#include "held_game_tests.hpp"
#include "more_games_tests.hpp"
#include "national_dex_tests.hpp"
#include "settings_saves_tests.hpp"
#include "ds_tests.hpp"
#include "ds_dex_tests.hpp"
#include "game_copies_tests.hpp"
#include "save_summaries_tests.hpp"
#include "save_formats_tests.hpp"
#include "backup_tests.hpp"
#include "session_tests.hpp"
#include "placeholder_tests.hpp"

// A folder nobody else has: made by this run or not used at all. Empty when none could be made.
static fs::path make_own_tmp_root() {
    std::error_code ec;
    const fs::path parent = fs::temp_directory_path(ec);
    if (ec) return {};
    std::random_device random;
    for (int i = 0; i < 100; i++) {
        char name[48];
        snprintf(name, sizeof name, "pokevault-host-tests-%08x", (unsigned)random());
        if (fs::create_directory(parent / name, ec)) return parent / name; // false when it was there
    }
    return {};
}

// The test of that name, or a test of that group: the group's words come first in its name.
static bool in_group(const std::string& name, const std::string& group) {
    return name.size() > group.size() && name.compare(0, group.size(), group) == 0 && name[group.size()] == '_';
}

int main(int argc, char** argv) {
    // The options may stand anywhere; the other arguments keep their places.
    bool list = false;
    std::vector<std::string> only;
    {
        int places = 1;
        for (int i = 1; i < argc; i++) {
            const std::string a = argv[i];
            if (a == "--list") {
                list = true;
            } else if (a == "--only" && i + 1 < argc) {
                only.push_back(argv[++i]);
            } else if (a.rfind("--", 0) == 0) {
                fprintf(stderr, "host_tests: %s: not an option, or nothing after it (--list, --only NAME)\n", a.c_str());
                return 2;
            } else {
                argv[places++] = argv[i];
            }
        }
        argc = places;
    }
    games_json_path = argc > 1 ? argv[1] : "protocol/games.json";
    reference_saves_dir = argc > 2 ? argv[2] : "";
    runtime_archives_dir = argc > 4 ? argv[4] : "";
    runtime_work_dir = argc > 5 ? argv[5] : "";
    roms_dir = argc > 6 ? argv[6] : "";
    struct T {
        const char* name;
        void (*fn)();
    } tests[] = {
        {"games_json", test_games_json},
        {"frozen_game_ids", test_frozen_game_ids},
        {"shipped_game_routes", test_shipped_game_routes},
        {"game_definition_checks", test_game_definition_checks},
        {"plain_battery_save", test_plain_battery_save},
        {"more_games_catalogue", more_games_tests::test_catalogue},
        {"more_games_not_games", more_games_tests::test_not_games},
        {"more_games_recognition", more_games_tests::test_recognition},
        {"not_recognised_groups", more_games_tests::test_not_recognised_groups},
        {"mini_rules", more_games_tests::test_mini_rules},
        {"ds_catalogue", ds_tests::test_catalogue},
        {"ds_recognition", ds_tests::test_recognition},
        {"ds_layout", ds_tests::test_layout},
        {"ds_session", ds_tests::test_session},
        {"ds_caps", ds_tests::test_caps},
        {"ds_alone_and_settings", ds_tests::test_alone_and_settings},
        {"ds_zip_scan_reads_little", ds_tests::test_zip_scan_reads_little},
        {"ds_own_bios", ds_tests::test_own_bios},
        {"ds_dex_gen4_owned_flags", ds_dex_tests::test_gen4_owned_flags},
        {"ds_dex_gen5_owned_flags", ds_dex_tests::test_gen5_owned_flags},
        {"ds_gen4_trainer", ds_dex_tests::test_gen4_trainer},
        {"ds_gen5_trainer", ds_dex_tests::test_gen5_trainer},
        {"ds_trainer_short_save", ds_dex_tests::test_trainer_short_save},
        {"ds_dex_size_and_names", ds_dex_tests::test_size_and_names},
        {"ds_dex_inflate_stream", ds_dex_tests::test_inflate_stream},
        {"ds_dex_formats", ds_dex_tests::test_formats},
        {"ds_dex_file_system", ds_dex_tests::test_file_system},
        {"ds_dex_pictures", ds_dex_tests::test_ds_pictures},
        {"more_games_save_guards", more_games_tests::test_save_guards},
        {"launch_table", launch_plan_tests::test_launch_table},
        {"catalogue_cables", launch_plan_tests::test_catalogue_cables},
        {"confirmation_and_start_agree", launch_plan_tests::test_confirmation_and_start_agree},
        {"held_game_across_rescans", held_game_tests::test_held_game_across_rescans},
        {"save_summaries_read_once_per_version", save_summaries_tests::test_reads_once_per_version},
        {"save_commit_and_recovery_table", save_formats_tests::test_commit_and_recovery_table},
        {"save_import_table", save_formats_tests::test_import_table},
        {"save_set_aside_table", save_formats_tests::test_set_aside_table},
        {"save_quarantine_table", save_formats_tests::test_quarantine_table},
        {"tcg_never_saved", save_formats_tests::test_tcg_never_saved},
        {"tcg_read", save_formats_tests::test_tcg_read},
        {"n64_import", save_formats_tests::test_n64_import},
        {"summary_by_layout", save_formats_tests::test_summary_by_layout},
        {"summary_by_layout_reads", save_formats_tests::test_summary_by_layout_reads},
        {"n64_byte_order", save_formats_tests::test_n64_byte_order},
        {"own_import_undo_keeps_backup", save_formats_tests::test_own_import_undo_keeps_backup},
        {"battery_import_any_size", save_formats_tests::test_battery_import_any_size},
        {"placeholder_sizes", placeholder_tests::test_sizes},
        {"placeholder_picture", placeholder_tests::test_picture},
        {"settings_categories", settings_saves_tests::test_settings_categories},
        {"settings_keys", settings_saves_tests::test_settings_keys},
        {"settings_fit_1280x720", settings_saves_tests::test_settings_fit},
        {"saves_chips_and_headers", settings_saves_tests::test_saves_chips_and_headers},
        {"saves_move_report", settings_saves_tests::test_saves_move_report},
        {"saves_type_to_jump", settings_saves_tests::test_saves_type_to_jump},
        {"save_summaries_backup_delete_move", save_summaries_tests::test_backup_delete_and_move},
        {"save_summaries_stores_from_other_threads", save_summaries_tests::test_stores_from_other_threads},
        {"save_summaries_failed_read_tried_again", save_summaries_tests::test_failed_read_is_tried_again},
        {"save_summaries_racy_stamp", save_summaries_tests::test_racy_stamp},
        {"save_summaries_gone_files_dropped", save_summaries_tests::test_gone_files_dropped},
        {"copies_session_ids", game_copies_tests::test_session_ids_and_copies},
        {"copies_count_toward_four", game_copies_tests::test_four_games_count_copies},
        {"copies_save_picker", game_copies_tests::test_save_picker_refuses_save_in_use},
        {"copies_picker_drops_deleted_save", game_copies_tests::test_picker_drops_deleted_save},
        {"copies_failed_start_takes_save_back", game_copies_tests::test_failed_start_takes_its_new_save_back},
        {"copies_restart_keeps_copy_and_save", game_copies_tests::test_restart_keeps_copy_and_save},
        {"copies_self_link_cable", game_copies_tests::test_self_link_cable_rule},
        {"copies_achievements_first_only", game_copies_tests::test_achievements_off_in_second_copy},
        {"copies_store_their_own_saves", game_copies_tests::test_both_copies_store_their_own_saves},
        {"pak_after_rescan", held_game_tests::test_pak_after_rescan},
        {"stale_scan_after_shelf_change", held_game_tests::test_stale_scan_after_shelf_change},
        {"saves_of_undefined_games_stay", test_saves_of_undefined_games_stay},
        {"cable_relay", test_cable_relay},
        {"free_spot", test_free_spot},
        {"event_box", test_event_box},
        {"link_relay_sockets", test_link_relay_sockets},
        {"link_relay_ports_taken", test_link_relay_ports_taken},
        {"move_saves", test_move_saves},
        {"move_saves_copied_ahead", test_move_saves_copied_ahead},
        {"cart_label", test_cart_label},
        {"shelves", test_shelves},
        {"shelf_looks", test_shelf_looks},
        {"shelf_layout", test_shelf_layout},
        {"save_commit", test_save_commit},
        {"quarantine", test_quarantine},
        {"orphan_runtime_save", test_orphan_runtime_save},
        {"leftover_sessions_at_start", test_leftover_sessions_at_start},
        {"leftover_session_account", test_leftover_session_account},
        {"session_ends", session_tests::test_session_ends},
        {"stale_lock_after_host_crash", test_stale_lock_after_host_crash},
        {"gen1_parser", test_gen1_parser},
        {"gen1_reference_saves", test_gen1_reference_saves},
        {"gen1_known_answer", test_gen1_known_answer},
        {"gen1_charset_and_blank", test_gen1_charset_and_blank},
        {"gen2_known_answer", test_gen2_known_answer},
        {"gen2_formats", test_gen2_formats},
        {"gen2_clock_conversion", test_gen2_clock_conversion},
        {"gambatte_clock_conversion", test_gambatte_clock_conversion},
        {"gambatte_session_round_trip", test_gambatte_session_round_trip},
        {"gen2_summary", test_gen2_summary},
        {"gen2_import", test_gen2_import},
        {"gen2_session_round_trip", test_gen2_session_round_trip},
        {"gen2_clock_in_backups", test_gen2_clock_in_backups},
        {"gen2_backup_rotation", test_gen2_backup_rotation},
        {"gen2_restore_old_backup", test_gen2_restore_old_backup},
        {"gen2_fold_write_failure", test_gen2_fold_write_failure},
        {"gen2_set_aside", test_gen2_set_aside},
        {"gen2_old_clock_files", test_gen2_old_clock_files},
        {"revision_changes", test_revision_changes},
        {"cartridge_repair_on_load", test_cartridge_repair_on_load},
        {"ids_skip_leftovers_and_sort", test_ids_skip_leftovers_and_sort},
        {"persist_failure_undoes", test_persist_failure_undoes},
        {"set_aside_prefers_sav", test_set_aside_prefers_sav},
        {"save_ids_and_swap", test_save_ids_and_swap},
        {"import_export", test_import_export},
        {"backups", test_backups},
        {"backup_failure_does_not_block", test_backup_failure_does_not_block},
        {"failed_restore_keeps_every_version", backup_tests::test_failed_restore_keeps_every_version},
        {"failed_backup_changes_nothing", backup_tests::test_failed_backup_changes_nothing},
        {"failed_restore_nothing_to_add", backup_tests::test_failed_restore_nothing_to_add},
        {"restore_with_only_the_clock_moved", backup_tests::test_restore_with_only_the_clock_moved},
        {"clock_update_fails_after_restore", backup_tests::test_clock_update_fails_after_restore},
        {"failed_import_keeps_every_version", backup_tests::test_failed_import_keeps_every_version},
        {"failed_import_undo_other_cases", backup_tests::test_failed_import_undo_other_cases},
        {"failed_delete_keeps_every_version", backup_tests::test_failed_delete_keeps_every_version},
        {"deleted_file_stays", backup_tests::test_deleted_file_stays},
        {"extra_backup_goes_later", backup_tests::test_extra_backup_goes_later},
#ifndef _WIN32
        {"restore_counts_when_the_oldest_stays", backup_tests::test_restore_counts_when_the_oldest_stays},
#endif
        {"recover_quarantined", test_recover_quarantined},
        {"delete_save", test_delete_save},
        {"old_library_json", test_old_library_json},
        {"old_data_folder", test_old_data_folder},
        {"move_saves_undo_incomplete", test_move_saves_undo_incomplete},
        {"move_saves_originals_stay", test_move_saves_originals_stay},
        {"move_saves_carries_backups", test_move_saves_carries_backups},
        {"atomic_write", test_atomic_write},
        {"config", test_config},
        {"config_hand_edited", test_config_hand_edited},
        {"config_broken_moved_aside", test_config_broken_moved_aside},
        {"library_broken_moved_aside", test_library_broken_moved_aside},
        {"session_save_policy", test_session_save_policy},
        {"host_keys", test_host_keys},
        {"pad_bits", test_pad_bits},
        {"input_mapping", test_input_mapping},
        {"stage_focus", test_stage_focus},
        {"stage_layout", test_stage_layout},
        {"handheld_shapes", test_handheld_shapes},
        {"solo_view", test_solo_view},
        {"solo_whole_number", test_solo_whole_number},
        {"stage_routing_and_volume", test_stage_routing_and_volume},
        {"stadium_save", test_stadium_save},
        {"port_assignment", test_port_assignment},
        {"tv_layout", test_tv_layout},
        {"start_decisions", test_start_decisions},
        {"game_environment", test_game_environment},
        {"session_saves", test_session_saves},
        {"session_saves_refused", test_session_saves_refused},
        {"session_saves_all_or_none", test_session_saves_all_or_none},
        {"session_saves_recover", test_session_saves_recover},
        {"session_saves_interrupted", test_session_saves_interrupted},
        {"session_saves_first", test_session_saves_first},
        {"locks_not_recorded", test_locks_not_recorded},
        {"locks_contention", test_locks_contention},
        {"store_marker_not_written", test_store_marker_not_written},
        {"store_interrupted_first", test_store_interrupted_first},
        {"store_rollback_failed", test_store_rollback_failed},
        {"store_mark_not_cleared", test_store_mark_not_cleared},
        {"store_metadata_pending", test_store_metadata_pending},
        {"pak_offered", test_pak_offered},
        {"pak_picker", test_pak_picker},
        {"n64_stage", test_n64_stage},
        {"n64_saves", test_n64_saves},
        {"n64_first_look", test_n64_first_look},
        {"n64_interrupted_store", test_n64_interrupted_store},
        {"n64_gen2_carts", test_n64_gen2_carts},
        {"n64_cart_open", test_n64_cart_open},
        {"pak_picker_shape", test_pak_picker_shape},
        {"stage_cable_input", test_stage_cable_input},
        {"stage_cable_shape", test_stage_cable_shape},
        {"link_rules", test_link_rules},
        {"dex_owned_flags", test_dex_owned_flags},
        {"dex_names_and_size", test_dex_names_and_size},
        {"dex_union", test_dex_union},
        {"dex_gen2", test_dex_gen2},
        {"dex_live_spans", test_dex_live_spans},
        {"dex_live_owned", test_dex_live_owned},
        {"dex_live_merge", test_dex_live_merge},
        {"dex_live_keep_or_drop", test_dex_live_keep_or_drop},
        {"dex_pop_once", test_dex_pop_once},
        {"dex_replies_matched", test_dex_replies_matched},
        {"dex_saves_not_counted", test_dex_saves_not_counted},
        {"dex_follows_the_library", test_dex_follows_the_library},
        {"dex_gen1_pictures", test_dex_gen1_pictures},
        {"dex_lz3", test_dex_lz3},
        {"dex_rom_pictures", test_dex_rom_pictures},
        {"dex_picture_source", test_dex_picture_source},
        {"national_dex_gen3_owned_flags", national_dex_tests::test_gen3_owned_flags},
        {"national_dex_roster_owners", national_dex_tests::test_roster_owners},
        {"national_dex_sections_and_card", national_dex_tests::test_sections_and_card},
        {"national_dex_tracker", national_dex_tests::test_tracker},
        {"national_dex_lz77", national_dex_tests::test_lz77},
        {"national_dex_gen3_pictures", national_dex_tests::test_gen3_pictures},
        {"national_dex_gen3_rom_versions", national_dex_tests::test_gen3_rom_versions},
        {"bgra_to_rgba", test_bgra_to_rgba},
        {"json", test_json},
        {"sha256", test_sha256},
        {"runtime_pins", test_runtime_pins},
        {"runtime_happy_path", test_runtime_happy_path},
        {"runtime_tampered", test_runtime_tampered},
        {"runtime_file_gone_and_offline", test_runtime_file_gone_and_offline},
        {"runtime_resume", test_runtime_resume},
        {"runtime_no_range", test_runtime_no_range},
        {"runtime_damaged_repair", test_runtime_damaged_repair},
        {"runtime_dolphin_folder", test_runtime_dolphin_folder},
        {"runtime_disk_full", test_runtime_disk_full},
        {"runtime_update", test_runtime_update},
        {"runtime_folder", test_runtime_folder},
        {"runtime_unpack_failure_and_swap", test_runtime_unpack_failure_and_swap},
#ifdef _WIN32
        {"runtime_http_loopback", test_runtime_http_loopback},
#endif
        {"unpack_7z_tree", unpack_tests::test_tree},
        {"unpack_7z_filters", unpack_tests::test_filters},
        {"unpack_7z_unsafe_paths", unpack_tests::test_unsafe_paths},
        {"unpack_7z_damaged", unpack_tests::test_damaged},
        {"unpack_7z_cancel_and_time", unpack_tests::test_cancel_and_time},
        {"runtime_real_folder", test_runtime_real_folder},
        {"runtime_real_download", test_runtime_real_download},
        {"press_release", interaction_tests::test_press_release},
        {"pointer_sources", interaction_tests::test_pointer_sources},
        {"motion_tokens", interaction_tests::test_motion_tokens},
        {"animations_off", interaction_tests::test_animations_off},
        {"spring_and_fade", interaction_tests::test_spring_and_fade},
        {"page_blend", interaction_tests::test_page_blend},
        {"solo_motion", interaction_tests::test_solo_motion},
        {"solo_motion_state", interaction_tests::test_solo_motion_state},
        {"scroll_drag_follows", scroll_tests::test_scroll_drag_follows},
        {"scroll_glide", scroll_tests::test_scroll_glide},
        {"scroll_slow_release", scroll_tests::test_scroll_slow_release},
        {"scroll_rubber_band", scroll_tests::test_scroll_rubber_band},
        {"scroll_catch", scroll_tests::test_scroll_catch},
        {"scroll_wheel", scroll_tests::test_scroll_wheel},
        {"scroll_animations_off", scroll_tests::test_scroll_animations_off},
        {"scroll_click_or_drag", scroll_tests::test_scroll_click_or_drag},
        {"scroll_keys_after_drag", scroll_tests::test_scroll_keys_after_drag},
        {"scroll_thumb_detent_lean", scroll_tests::test_scroll_thumb_detent_lean},
        {"nav_buttons", nav_tests::test_nav_buttons},
        {"nav_repeat", nav_tests::test_nav_repeat},
        {"nav_pads", nav_tests::test_nav_pads},
        {"nav_dialog_buttons", nav_tests::test_nav_dialog_buttons},
        {"nav_hints", nav_tests::test_nav_hints},
        {"text_floor", page_tests::test_text_floor},
        {"hint_band", page_tests::test_hint_band},
        {"toast_queue", page_tests::test_toast_queue},
        {"toast_places", page_tests::test_toast_places},
        {"dialog_footer", page_tests::test_dialog_footer},
        {"tab_order", page_tests::test_tab_order},
        {"chip_widths", page_tests::test_chip_widths},
        {"label_fit", page_tests::test_label_fit},
        {"nav_booting_slot", nav_tests::test_nav_booting_slot},
        {"nav_routing_agrees", nav_tests::test_nav_routing_agrees},
        {"plain_keys", nav_tests::test_plain_keys},
        {"shell_tips_config", nav_tests::test_shell_tips_config},
        {"nav_gate", nav_tests::test_nav_gate},
        {"next_game", nav_tests::test_next_game},
        {"builtin_collection", collection_tests::test_builtin_collection},
        {"collection_without_dex", collection_tests::test_collection_without_dex},
        {"collection_without_notes", collection_tests::test_collection_without_notes},
        {"shipped_themes", collection_tests::test_shipped_themes},
        {"shipped_theme_colours", collection_tests::test_shipped_theme_colours},
        {"theme_files_checked", collection_tests::test_theme_files_checked},
        {"theme_folders", collection_tests::test_theme_folders},
        {"theme_natural_order", collection_tests::test_theme_natural_order},
        {"theme_ids", collection_tests::test_theme_ids},
        {"tab_stops", nav_tests::test_tab_stops},
        {"host_shortcuts", nav_tests::test_host_shortcuts},
        {"host_held_keys", nav_tests::test_host_held_keys},
        {"key_scene", nav_tests::test_key_scene},
        {"hook_key", nav_tests::test_hook_key},
        {"dex_close_keys", nav_tests::test_dex_close_keys},
        {"tooltips", nav_tests::test_tooltips},
        {"undo_saves", nav_tests::test_undo_saves},
        {"cart_drop", nav_tests::test_cart_drop},
        {"frame_hits", frame_tests::test_frame_hits},
        {"frame_min_size", frame_tests::test_frame_min_size},
        {"frame_maximized", frame_tests::test_frame_maximized},
        {"frame_front", frame_tests::test_frame_front},
        {"frame_classify_front", frame_tests::test_frame_classify_front},
        {"frame_click_queue", frame_tests::test_frame_click_queue},
        {"frame_texture_size", frame_tests::test_frame_texture_size},
        {"sha1_crc_inflate", rom_tests::test_sha1_crc_inflate},
        {"zip_reading", rom_tests::test_zip_reading},
        {"rom_identify_and_resemble", rom_tests::test_identify_and_resemble},
        {"control_caps_handhelds", controls_tests::test_control_caps_handhelds},
        {"control_caps_n64", controls_tests::test_control_caps_n64},
        {"control_caps_gamecube", controls_tests::test_control_caps_gamecube},
        {"caps_fit_and_places", controls_tests::test_caps_fit_and_places},
        {"show_controls_config", controls_tests::test_show_controls_config},
        {"input_config_golden", controls_golden::test_input_config_golden},
        {"cap_short_names", controls_tests::test_cap_short_names},
        {"pad_input_edges", controls_tests::test_pad_input_edges},
        {"legend_per_system", controls_tests::test_legend_per_system},
        {"legend_two_copies", controls_tests::test_legend_two_copies},
        {"legend_rows_and_lights", controls_tests::test_legend_rows_and_lights},
        {"legend_band", controls_tests::test_legend_band},
        {"gen3_saves", gen3_tests::test_gen3_saves},
        {"mystery_gift", gen3_tests::test_mystery_gift},
        {"gift_wheel", gift_wheel_tests::test_gift_wheel},
        {"charms_identify", play_charms_tests::test_identify},
        {"charms_pinned_builds", play_charms_tests::test_pinned_builds_known},
        {"play_charms", play_charms_tests::test_play_charms},
        {"pad_feed", test_pad_feed},
        {"input_owner", input_owner_tests::test_input_owner},
        {"ds_gift_server", ds_gift_server_tests::test_ds_gift_server},
        {"gen3_library", gen3_tests::test_gen3_library},
        {"gen3_roms", gen3_tests::test_gen3_roms},
        {"gen3_interrupted_store", gen3_tests::test_gen3_interrupted_store},
        {"gen3_link_rules", gen3link_tests::test_gen3_link_rules},
        {"gen3_netplay", gen3link_tests::test_gen3_netplay},
        {"gen3_link_config", gen3link_tests::test_gen3_link_config},
        {"gen3_linked_mark", gen3link_tests::test_gen3_linked_mark},
        {"gen3_catch_warnings", gen3link_tests::test_gen3_catch_warnings},
        {"gen3_link_steps", gen3link_tests::test_gen3_link_steps},
        {"rom_carts_and_read", rom_tests::test_carts_and_read_rom},
        {"rom_scanner", rom_tests::test_rom_scanner},
        {"rom_scan_kept", rom_tests::test_rom_scan_kept},
        {"rom_dex_pictures_from_zip", rom_tests::test_dex_pictures_from_zip},
        {"rom_transfer_pak_needs_a_dump", rom_tests::test_transfer_pak_needs_a_dump},
        {"rom_real_folder", rom_tests::test_real_roms_folder},
        {"gamecube_catalogue", dolphin_tests::test_gamecube_catalogue},
        {"disc_tool_output", dolphin_tests::test_disc_tool_output},
        {"disc_scan", dolphin_tests::test_disc_scan},
        {"disc_probe_race", dolphin_tests::test_disc_probe_race},
        {"discs_without_dolphin", dolphin_tests::test_discs_without_dolphin},
        {"dolphin_session_files", dolphin_tests::test_dolphin_session_files},
        {"dolphin_keys", dolphin_tests::test_dolphin_keys},
        {"dolphin_account", dolphin_tests::test_dolphin_account},
        {"dolphin_account_watch", dolphin_tests::test_dolphin_account_watch},
        {"memory_card_files", dolphin_tests::test_memory_card_files},
        {"memory_card_adoption", dolphin_tests::test_memory_card_adoption},
        {"slot_keeps_every_card", dolphin_tests::test_slot_keeps_every_card},
        {"dolphin_endings", dolphin_tests::test_dolphin_endings},
        {"box_warning_and_gba_place", dolphin_tests::test_box_warning_and_gba_place},
        {"memory_card_import_export", dolphin_tests::test_memory_card_import_export},
        {"gamecube_window_keys", dolphin_tests::test_gamecube_window_keys},
        {"memory_card_import_undone", dolphin_tests::test_memory_card_import_undone},
        {"retroarch_session", test_retroarch_session},
        {"achievements_request_and_replies", achievements_tests::test_request_and_replies},
        {"achievements_session_config", achievements_tests::test_session_config},
        {"achievements_scrub_and_tools", achievements_tests::test_scrub_and_tools},
        {"achievements_account_file", achievements_tests::test_account_file},
        {"achievements_hardcore_setting", achievements_tests::test_hardcore_setting},
        {"achievements_subsets_note", achievements_tests::test_subsets_note},
        {"onboarding_steps", achievements_tests::test_onboarding_steps},
#ifdef _WIN32
        {"achievements_sign_in_loopback", achievements_tests::test_sign_in_loopback},
#endif
        {"achievement_unlock_lines", achievement_progress_tests::test_unlock_lines},
        {"achievement_one_line", achievement_progress_tests::test_one_line},
        {"achievement_log_tail", achievement_progress_tests::test_log_tail},
        {"achievement_requests_and_replies", achievement_progress_tests::test_requests_and_replies},
        {"achievement_transport_results", achievement_progress_tests::test_transport_results},
        {"achievement_fetch_progress", achievement_progress_tests::test_fetch_progress},
        {"achievement_merge_progress", achievement_progress_tests::test_merge_progress},
        {"achievement_subsets", achievement_progress_tests::test_subsets},
        {"achievement_progress_asks", achievement_progress_tests::test_progress_asks},
        {"achievement_progress_file", achievement_progress_tests::test_progress_file},
        {"unlock_moment_of", unlock_moments_tests::test_moment_of},
        {"unlock_moment_subsets", unlock_moments_tests::test_subset_moments},
        {"unlock_moment_lengths", unlock_moments_tests::test_lengths},
        {"unlock_moment_look", unlock_moments_tests::test_look_over_time},
        {"unlock_moment_animations_off", unlock_moments_tests::test_animations_off},
        {"unlock_moment_cues", unlock_moments_tests::test_cues},
        {"unlock_moment_beside", unlock_moments_tests::test_beside},
        {"unlock_moment_fullscreen", unlock_moments_tests::test_fullscreen_hold_and_summary},
        {"unlock_moment_held_bounded", unlock_moments_tests::test_held_bounded},
        {"toast_words_wrap", toast_layout_tests::test_wrap},
        {"toast_words_heights", toast_layout_tests::test_heights},
        {"toast_margin_choice", toast_layout_tests::test_margin_choice},
        {"toast_subset_tag", toast_layout_tests::test_subset_tag},
        {"toast_stage_levels", toast_layout_tests::test_stage_levels},
        {"toast_unlocks_beside_waiting", toast_layout_tests::test_unlocks_beside_waiting},
        {"toast_thin_form", toast_layout_tests::test_thin_form},
        {"toast_thin_kept_for_stage", toast_layout_tests::test_thin_kept_for_stage},
        {"unlock_moment_panel_keys", unlock_moments_tests::test_panel_keys},
        {"trainer_card_recent", trainer_card_tests::test_recent_grouping},
        {"trainer_card_almost_there", trainer_card_tests::test_almost_there_order},
        {"trainer_card_dont_miss", trainer_card_tests::test_dont_miss_selection},
        {"trainer_card_hall_of_fame", trainer_card_tests::test_hall_of_fame},
        {"trainer_card_by_console", trainer_card_tests::test_by_console_and_totals},
        {"trainer_card_stars", trainer_card_tests::test_stars},
        {"trainer_card_search", trainer_card_tests::test_search},
        {"trainer_card_sections_layout", trainer_card_tests::test_sections_and_layout},
        {"trainer_card_refresh_queue", trainer_card_tests::test_refresh_queue},
        {"trainer_card_asks", trainer_card_tests::test_asks},
        {"trainer_card_days_across_midnight", trainer_card_tests::test_days_across_midnight},
        {"trainer_card_cache_many_games", trainer_card_tests::test_card_cache_many_games},
        {"shelf_marks_strip", shelf_marks_tests::test_strip_shares},
        {"shelf_marks_levels", shelf_marks_tests::test_levels},
        {"shelf_marks_set_update", shelf_marks_tests::test_set_update_notch},
        {"shelf_marks_card_line", shelf_marks_tests::test_card_line},
        {"shelf_marks_switch", shelf_marks_tests::test_switch_in_config},
        {"shelf_marks_card_stops", shelf_marks_tests::test_card_stops},
        {"shelf_marks_motion", shelf_marks_tests::test_motion},
        {"shelf_marks_live_mastery", shelf_marks_tests::test_live_mastery_then_update},
        {"shelf_marks_refresh_lands", shelf_marks_tests::test_refresh_lands_once},
        {"unlock_moment_esc_repeat", unlock_moments_tests::test_esc_repeat_after_hand_over},
        {"badge_case_answer_fields", badge_case_tests::test_answer_fields},
        {"badge_case_file_versions", badge_case_tests::test_file_versions},
        {"badge_case_no_dates_kept", badge_case_tests::test_diary},
        {"badge_case_set_update", badge_case_tests::test_set_update},
        {"badge_case_ribbon_and_frames", badge_case_tests::test_ribbon_and_frames},
        {"badge_case_cache", badge_case_tests::test_badge_cache},
        {"badge_case_unlocks_only", badge_case_tests::test_unlocks_only},
        {"badge_case_busy", badge_case_tests::test_busy},
        {"badge_case_older_file_with_diary", badge_case_tests::test_older_file_with_diary},
        {"badge_case_session_times", badge_case_tests::test_session_times},
        {"badge_case_session_times_plan", badge_case_tests::test_session_times_plan},
        {"badge_case_filters_and_sorts", badge_case_tests::test_filters_and_sorts},
        {"played_line_days_and_time", badge_case_tests::test_played_line},
        {"badge_case_layout", badge_case_tests::test_layout},
        {"badge_case_stage_tab", badge_case_tests::test_stage_tab},
        {"badge_case_keys", badge_case_tests::test_keys},
#ifdef _WIN32
        {"achievement_progress_loopback", achievement_progress_tests::test_progress_loopback},
#endif
        {"firewall_evaluate", firewall_tests::test_firewall_evaluate},
        {"firewall_helper_args", firewall_tests::test_firewall_helper_args},
        {"firewall_setup_flow", firewall_tests::test_firewall_setup_flow},
#ifdef _WIN32
        {"firewall_read_only", firewall_tests::test_firewall_read_only},
#endif
    };
    if (list) {
        for (const auto& t : tests) printf("%s\n", t.name);
        return 0;
    }
    // One test's own name comes before the group of that name.
    std::set<std::string> chosen;
    for (const std::string& o : only) {
        const bool one = std::any_of(std::begin(tests), std::end(tests), [&](const T& t) { return t.name == o; });
        bool any = false;
        for (const T& t : tests)
            if (one ? t.name == o : in_group(t.name, o)) any = true, chosen.insert(t.name);
        if (!any) {
            fprintf(stderr, "host_tests: no test is called %s, and no name starts with it (--list shows them)\n", o.c_str());
            return 2;
        }
    }

    g_tmp_root = make_own_tmp_root();
    if (g_tmp_root.empty()) {
        fprintf(stderr, "host_tests: could not make a folder of its own in the temporary folder\n");
        return 2;
    }
    platform::log_open(g_tmp_root / "test.log");
    // The save layouts of the shipped games, as the app sets them before its library loads.
    const std::vector<app::CatalogGame> shipped_games = app::parse_games_json(platform::read_text(games_json_path), nullptr);
    app::use_game_definitions(shipped_games);

    using Clock = std::chrono::steady_clock;
    const auto seconds_since = [](Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); };
    const auto suite_start = Clock::now();
    int ok = 0, failed = 0, skipped = 0, left_out = 0;
    for (auto& t : tests) {
        if (!only.empty() && !chosen.count(t.name)) {
            left_out++;
            continue;
        }
        const auto start = Clock::now();
        g_test = t.name;
        g_skipped.clear();
        const int before = g_failed, checks_before = g_checks;
        t.fn();
        // Teardown: a test that set a catalogue of its own (GameDefinitionsFor) leaves the shipped
        // save layouts and cables for the next one, even if it returned early.
        app::use_game_definitions(shipped_games);
        app::collection::use(app::collection::builtin());
        // A test that ended early without saying why has shown nothing.
        if (g_failed == before && g_checks == checks_before && g_skipped.empty()) CHECK_MSG(false, "it made no check");
        // What failed counts, also in a test that was left out later on.
        if (g_failed != before) {
            failed++;
            printf("FAIL %s (%.2f s)\n", t.name, seconds_since(start));
        } else if (!g_skipped.empty()) {
            skipped++;
            printf("skip %s (%s)\n", t.name, g_skipped.c_str());
        } else {
            ok++;
            printf("ok   %s (%.2f s)\n", t.name, seconds_since(start));
        }
    }
    platform::log_close();
    std::error_code ec;
    fs::remove_all(g_tmp_root, ec);
    if (left_out) printf("%d tests were not chosen\n", left_out);
    printf("they took %.1f s\n", seconds_since(suite_start));
    printf("%d tests on %s: %d ok, %d not ok, %d skipped\n", ok + failed + skipped, kPlatform, ok, failed, skipped);
    printf("%d checks, %d failed\n", g_checks, g_failed);
    printf("HOST_TESTS_EXIT=%d\n", g_failed ? 1 : 0);
    return g_failed ? 1 : 0;
}
