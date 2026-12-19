// The game collection the app is built with: its registration, what a collection without the
// Pokédex (or the notes, or second copies) leaves out; and the theme folders: their files, their
// checks, the ids old and new. Included by test_main.cpp after launch_plan_tests.hpp.
#pragma once

#include "app/Collection.hpp"
#include "app/Config.hpp"
#include "app/GameCopies.hpp"
#include "app/HostNav.hpp"
#include "app/LaunchPlan.hpp"
#include "app/SessionPolicy.hpp"
#include "app/ThemeFiles.hpp"
#include "app/ThemeRoles.hpp"

namespace collection_tests {

using namespace pv;
namespace col = app::collection;

// The collection of the process for one test, and the built-in one back after it (the test runner
// puts it back after every test as well).
// It keeps a pointer: the collection must outlive it.
struct CollectionFor {
    explicit CollectionFor(const col::Collection& c) { col::use(c); }
    ~CollectionFor() { col::use(col::builtin()); }
};

// Pokémon, with some of what it has taken out.
inline col::Collection pokemon_without(std::initializer_list<col::Feature> gone, bool rules = true) {
    col::Collection c = col::builtin();
    for (col::Feature f : gone) c.features &= ~col::bit(f);
    if (!rules) c.rules = {};
    return c;
}

// The top bar's stops from the first tab to the right end, and back to the left end.
inline std::vector<int> stops_walked(bool mark, bool dex) {
    std::vector<int> seen{0};
    for (int i = 0; i < 8; i++) seen.push_back(app::nav::tab_stop(seen.back(), 1, mark, dex));
    for (int i = 0; i < 8; i++) seen.push_back(app::nav::tab_stop(seen.back(), -1, mark, dex));
    return seen;
}

inline void test_builtin_collection() {
    const col::Collection& c = col::builtin();
    CHECK(c.id == "pokemon" && c.catalogue == "games.json" && c.default_theme == app::themes::kDefault);
    CHECK(&col::current() == &c); // always in the app; after every test here
    for (col::Feature f : {col::Feature::Pokedex, col::Feature::CatchNotes, col::Feature::BoxNotes, col::Feature::SecondCopy})
        CHECK(c.has(f));
    // Its title rules are the Pokémon ones.
    for (const char* id : {"pokered", "pokeblue", "pokeyellow", "pokegold", "pokeruby", "pokeboxrs"}) {
        CHECK_MSG(col::super_game_boy_title(id) == app::super_game_boy_game(id), id);
        CHECK_MSG(col::catch_target(id) == app::catch_em_all_target(id), id);
        for (int owned : {-1, 0, 150, 400})
            CHECK_MSG(col::catch_warning(id, owned, true) == app::catch_em_all_warning(id, owned, true), id);
    }
    CHECK(col::box_warning("pokeboxrs", "pokeruby", 0, true) && !col::box_warning("pokeboxrs", "pokeruby", 1, true));
    // The Pokédex in full: its dock, its stop on the top bar, its tokens, its pictures and its reads.
    const col::DexParts all{true, true, true, true, true, true};
    CHECK(col::dex_parts(c) == all);
    for (const char* t : {"pokedex", "pokedex-open", "pokedex-close", "pokedex-end", "library", "theme-ultraball"})
        CHECK_MSG(col::token_allowed(c, t), t);
    // The stops as before: the profile, then the dock.
    CHECK(stops_walked(false, true) == (std::vector<int>{0, 1, 2, app::nav::kTabStopProfile, 3, 3, 3, 3, 3, app::nav::kTabStopProfile, 2, 1, 0, 0, 0, 0, 0}));
}

// A collection without the Pokédex: no dock (its menu item), no stop for it, no tokens, no picture
// atlas, no save or memory reads.
inline void test_collection_without_dex() {
    const col::Collection c = pokemon_without({col::Feature::Pokedex});
    const CollectionFor these(c);
    CHECK(col::dex_parts(c) == col::DexParts{});
    for (const char* t : {"pokedex", "pokedex-open", "pokedex-close", "pokedex-end"}) CHECK_MSG(!col::token_allowed(c, t), t);
    for (const char* t : {"library", "saves", "settings", "theme-ultraball", "second-copy-1"}) CHECK_MSG(col::token_allowed(c, t), t);
    for (bool mark : {false, true}) {
        const std::vector<int> walked = stops_walked(mark, false);
        CHECK(std::find(walked.begin(), walked.end(), 3) == walked.end());
        CHECK(app::nav::tab_stop(app::nav::kTabStopProfile, 1, mark, false) == app::nav::kTabStopProfile); // the right end
    }
    CHECK(app::nav::tab_stop(3, 1, false, false) == app::nav::kTabStopProfile); // a stop that went
    CHECK(app::nav::tab_stop(3, -1, true, false) == app::nav::kTabStopProfile);
    // Everything else stays: its notes and second copies.
    CHECK(c.has(col::Feature::CatchNotes) && c.has(col::Feature::SecondCopy));
    CHECK(col::catch_warning("pokeblue", 10, true) == app::CatchWarning::TradeBlocks);
}

// Without the notes the launch plans tell nothing, and no save is read for them; without second
// copies no game offers one; without the title rules no game is a Super Game Boy.
inline void test_collection_without_notes() {
    const auto games = app::parse_games_json(platform::read_text(games_json_path), nullptr);
    auto game = [&](const char* id) {
        for (const auto& g : games)
            if (g.id == id) return g;
        return app::CatalogGame{};
    };
    app::LaunchSettings set;
    set.signed_in = true;
    set.sgb_allowed = true;
    app::LaunchRequest cable;
    cable.mode = app::LaunchMode::Cable;
    app::LaunchRequest port;
    port.mode = app::LaunchMode::GbaPort;
    port.port_game = "pokeruby";
    {
        const col::Collection quiet = pokemon_without({col::Feature::CatchNotes, col::Feature::BoxNotes});
        const CollectionFor these(quiet);
        CHECK(app::plan_launch(game("pokeblue"), cable, set).warning == app::LaunchWarning::None);
        CHECK(app::plan_launch(game("pokeboxrs"), port, set).warning == app::LaunchWarning::None);
        CHECK(col::catch_target("pokefirered") == 0 && !col::box_warning("pokeboxrs", "pokeruby", -1, true));
        CHECK(app::plan_launch(game("pokered"), {}, set).core == "mgba"); // the routes stay
    }
    // The same plans with the notes: the warnings are back.
    CHECK(app::plan_launch(game("pokeblue"), cable, set).warning == app::LaunchWarning::CatchTradeBlocks);
    CHECK(app::plan_launch(game("pokeboxrs"), port, set).warning == app::LaunchWarning::BoxNationalDex);
    {
        const col::Collection no_rules = pokemon_without({}, false);
        const CollectionFor these(no_rules);
        CHECK(!col::super_game_boy_title("pokered") && app::plan_launch(game("pokered"), {}, set).core == "gambatte");
        CHECK(col::catch_warning("pokeblue", 10, true) == app::CatchWarning::None);
    }
    {
        const col::Collection c = pokemon_without({col::Feature::SecondCopy});
        CHECK(!c.has(col::Feature::SecondCopy) && c.has(col::Feature::Pokedex));
        // The handheld's menu asks this with the game's self link and the collection's switch.
        CHECK(app::copies::second_copy_offered(true, true, 1, false, false));
        CHECK(!app::copies::second_copy_offered(c.has(col::Feature::SecondCopy) && true, true, 1, false, false));
    }
}

// The app's own theme folders (beside games.json in the build, host/themes in the sources).
inline fs::path shipped_themes_dir() {
    const fs::path base = fs::path(games_json_path).parent_path().parent_path();
    return fs::exists(base / "themes") ? base / "themes" : base / "host" / "themes";
}

// A theme.json from the Poké Ball one with some keys changed (empty value: the key taken out).
inline std::string theme_text(const std::string& name, const std::vector<std::pair<std::string, std::string>>& colours,
                              const std::string& extra = "") {
    app::Json c = app::Json::parse("{}");
    for (const auto& [k, v] : colours)
        if (!v.empty()) c.set(k, v);
    app::Json j = app::Json::parse(extra.find("\"version\"") == std::string::npos ? "{\"version\":1}" : "{}");
    j.set("name", name);
    j.set("colours", c);
    std::string t = j.dump();
    if (!extra.empty()) t.insert(1, extra + ",");
    return t;
}

// The two themes that ship are folders that read back as the colours the app had built in: Poké
// Ball exactly the compiled-in default, Ultra Ball dark with every role given.
inline void test_shipped_themes() {
    const app::themes::Found f = app::themes::load(shipped_themes_dir(), {});
    std::string why;
    for (const auto& p : f.problems) why += p + "; ";
    CHECK_MSG(f.problems.empty(), why);
    CHECK(app::themes::ids(f.themes) == (std::vector<std::string>{"pokeball", "ultraball"}));
    if (f.themes.size() != 2) return;
    const auto& poke = f.themes[0];
    const auto& ultra = f.themes[1];
    CHECK(poke.builtin && poke.name == "Poké Ball" && !poke.dark && poke.mark == app::themes::Mark::PokeBall && poke.defaulted == 0);
    CHECK(poke.colours == app::themes::fallback().colours && poke.picture.empty());
    CHECK(ultra.builtin && ultra.name == "Ultra Ball" && ultra.dark && ultra.mark == app::themes::Mark::UltraBall && ultra.defaulted == 0);
    CHECK(ultra.colour("bg") == 0x121114FFu && ultra.colour("accent") == 0xF5C518FFu && ultra.colour("tabUnderline") == 0x00000000u);
    CHECK(poke.colour("tabUnderline") == poke.colour("accent") && poke.colour("texture") == 0x8C28500Du);
    CHECK(app::themes::roles().size() == 62 && app::themes::role_index("linkCable") == 59 && app::themes::role_index("subsetTagInk") == 61 && app::themes::role_index("nope") == -1);
}

// Every colour of the two themes that ship, as their files hold them (a change to a shipped colour
// shows here), and the roles in one order for the file keys and the drawn colours.
inline void test_shipped_theme_colours() {
    static const std::pair<const char*, const char*> kPokeBall[] = {
        {"bg", "#F1ECEE"}, {"texture", "#8C28500D"}, {"surface", "#FFFFFF"}, {"surfaceAlt", "#FFF2F5"},
        {"ink", "#3A2A31"}, {"inkMuted", "#776670"}, {"accent", "#E3101E"}, {"accentInk", "#FFFFFF"},
        {"accentText", "#CC0F1C"}, {"band", "#2B1F26"}, {"bandInk", "#FFF4F7"}, {"bandMuted", "#CDBFC6"},
        {"bandTexture", "#FFFFFF09"}, {"hBar", "#00000000"}, {"bandHover", "#FFFFFF1F"}, {"bandPress", "#00000033"},
        {"focus", "#FFB300"}, {"focusEdge", "#B87D00"}, {"glow", "#FFB3008C"}, {"success", "#2FB06E"},
        {"successText", "#17774A"}, {"warning", "#FF9F1A"}, {"warningText", "#A65B00"}, {"danger", "#C81E40"},
        {"dangerFill", "#C81E40"}, {"dangerInk", "#FFFFFF"}, {"tabOnBg", "#FFFFFF"}, {"tabOnInk", "#3A2A31"},
        {"tabUnderline", "#E3101E"}, {"toastBg", "#2B1F26"}, {"toastInk", "#FFF4F7"}, {"toastMuted", "#CDBFC6"},
        {"toastLink", "#A897FF"}, {"shell", "#FFFFFF"}, {"shellEdge", "#3A2A312E"}, {"screenOff", "#C9D6B8"},
        {"shadow", "#5A1E321A"}, {"scrim", "#2B1F2673"}, {"modalShadow", "#2B1F2659"}, {"medalSilver", "#B8BEC8"},
        {"medalSilverEdge", "#8A909B"}, {"medalGold", "#E0A526"}, {"medalGoldEdge", "#9C6F0E"}, {"badgeCase", "#2B1F26"},
        {"cartGb", "#E4DDE1"}, {"cartGba", "#8C8794"}, {"gbaShell", "#5A4FA8"}, {"cartN64", "#5B5360"},
        {"console", "#4A4450"}, {"controller", "#5B5360"}, {"tvBody", "#3A2A31"}, {"tvScreen", "#1E2440"},
        {"lens", "#2B1F26"}, {"powerLed", "#2FB06E"}, {"dexBody", "#E3101E"}, {"dexLens", "#3D7BFF"},
        {"dpad", "#3A2A31"}, {"startSelect", "#776670"}, {"linkPort", "#776670"}, {"linkCable", "#6E56CF"},
        {"subsetTag", "#E5B000"}, {"subsetTagInk", "#1A1A1A"},
    };
    static const std::pair<const char*, const char*> kUltraBall[] = {
        {"bg", "#121114"}, {"texture", "#F5C51808"}, {"surface", "#1D1C21"}, {"surfaceAlt", "#26252B"},
        {"ink", "#F3F1EA"}, {"inkMuted", "#A8A49A"}, {"accent", "#F5C518"}, {"accentInk", "#1B1B1E"},
        {"accentText", "#F5C518"}, {"band", "#0A0A0B"}, {"bandInk", "#F5F1E6"}, {"bandMuted", "#B9B4A8"},
        {"bandTexture", "#FFFFFF08"}, {"hBar", "#F5C518"}, {"bandHover", "#FFFFFF1C"}, {"bandPress", "#00000066"},
        {"focus", "#F5C518"}, {"focusEdge", "#FFF3C2"}, {"glow", "#F5C51873"}, {"success", "#3DD68C"},
        {"successText", "#3DD68C"}, {"warning", "#FFA94D"}, {"warningText", "#FFA94D"}, {"danger", "#FF5A6E"},
        {"dangerFill", "#C8233A"}, {"dangerInk", "#FFFFFF"}, {"tabOnBg", "#F5C518"}, {"tabOnInk", "#1B1B1E"},
        {"tabUnderline", "#00000000"}, {"toastBg", "#26252B"}, {"toastInk", "#F3F1EA"}, {"toastMuted", "#A8A49A"},
        {"toastLink", "#9D8CFF"}, {"shell", "#2E2D33"}, {"shellEdge", "#FFFFFF1A"}, {"screenOff", "#3B4A3A"},
        {"shadow", "#00000073"}, {"scrim", "#00000099"}, {"modalShadow", "#00000073"}, {"medalSilver", "#B8BEC8"},
        {"medalSilverEdge", "#8A909B"}, {"medalGold", "#E0A526"}, {"medalGoldEdge", "#9C6F0E"}, {"badgeCase", "#2A2930"},
        {"cartGb", "#74717C"}, {"cartGba", "#5E5B66"}, {"gbaShell", "#3F3A6E"}, {"cartN64", "#6B6873"},
        {"console", "#6B6873"}, {"controller", "#6B6873"}, {"tvBody", "#6B6873"}, {"tvScreen", "#14182B"},
        {"lens", "#0A0A0B"}, {"powerLed", "#3DD68C"}, {"dexBody", "#6B6873"}, {"dexLens", "#F5C518"},
        {"dpad", "#C9C5BC"}, {"startSelect", "#A8A49A"}, {"linkPort", "#A8A49A"}, {"linkCable", "#9D8CFF"},
        {"subsetTag", "#CC9900"}, {"subsetTagInk", "#1A1A1A"},
    };
    CHECK(std::size(kPokeBall) == 62 && std::size(kUltraBall) == 62);
    for (const auto& [id, golden] : {std::pair{"pokeball", &kPokeBall[0]}, std::pair{"ultraball", &kUltraBall[0]}}) {
        std::string err;
        const app::Json j = app::Json::parse(platform::read_text(shipped_themes_dir() / id / "theme.json"), &err);
        CHECK_MSG(err.empty(), id);
        const auto& members = j["colours"].members();
        CHECK_MSG(members.size() == 62, id);
        for (size_t i = 0; i < members.size() && i < 62; i++) {
            CHECK_MSG(members[i].first == golden[i].first && members[i].second.as_string("") == golden[i].second,
                      std::string(id) + " " + golden[i].first);
            // The roles in the order the app reads them, which is the order its drawn colours take.
            CHECK_MSG(app::themes::roles()[i] == golden[i].first, golden[i].first);
        }
    }
    // The keys and the default colours come from one list (ThemeRoles.hpp), as do the drawn colours.
    std::vector<std::string> keys;
    std::vector<uint32_t> values;
#define PV_ROLE(key, member, pokeball) keys.push_back(#key), values.push_back(pokeball);
    PV_THEME_ROLES(PV_ROLE)
#undef PV_ROLE
    CHECK(keys == app::themes::roles() && values == app::themes::fallback().colours);
}

// A player's theme: read when it is whole, left out (with the reason) when anything in it is wrong.
inline void test_theme_files_checked() {
    using app::themes::parse_theme;
    app::themes::ThemeFile t;
    std::string err;
    // Whole, with a few colours: the rest from the default.
    CHECK(parse_theme("mine", theme_text("Mine", {{"accent", "#225588"}, {"band", "#101820"}}, "\"mark\":\"disc\",\"dark\":false"), &t, &err));
    CHECK(t.id == "mine" && t.name == "Mine" && t.mark == app::themes::Mark::Disc && t.colour("accent") == 0x225588FFu);
    CHECK(t.defaulted == 60 && t.colour("ink") == app::themes::fallback().colour("ink"));
    CHECK(parse_theme("a_b-9", theme_text("  ドット  ", {}), &t, &err) && t.name == "ドット" && t.mark == app::themes::Mark::Disc);
    // Refused, each with its reason.
    struct Bad {
        std::string id, text, why;
    };
    const std::string big(app::themes::kMaxFile + 1, ' ');
    const Bad bad[] = {
        {"Mine", theme_text("Mine", {}), "folder name"},
        {"", theme_text("Mine", {}), "folder name"},
        {std::string(33, 'a'), theme_text("Mine", {}), "folder name"},
        {"mine", "{\"name\":\"x\",", "JSON"},
        {"mine", "[1,2]", "JSON object"},
        {"mine", big, "64 KiB"},
        {"mine", theme_text("", {}), "name"},
        {"mine", theme_text("A name far too long for the chip", {}), "24 characters"},
        {"mine", theme_text("Mine", {}, "\"version\":2"), "version"},
        {"mine", theme_text("Mine", {}, "\"mark\":\"masterball\""), "mark"},
        {"mine", theme_text("Mine", {}, "\"dark\":\"yes\""), "dark"},
        {"mine", theme_text("Mine", {{"accent", "red"}}), "\"accent\" is not a colour"},
        {"mine", theme_text("Mine", {{"accent", "#12345"}}), "\"accent\" is not a colour"},
        {"mine", theme_text("Mine", {{"acent", "#123456"}}), "not a colour role"},
        {"mine", theme_text("Mine", {{"bg", "#FFFFFF80"}}), "opaque"},
        {"mine", theme_text("Mine", {{"ink", "#DDDDDD"}}), "contrast"},
        {"mine", theme_text("Mine", {{"accentInk", "#FFFFFF"}, {"accent", "#FFD43B"}}), "contrast"},
        {"mine", "{\"version\":1,\"name\":\"Mine\"}", "colours"},
        {"mine", theme_text("Bad\x01name", {}), "control character"},
        {"mine", theme_text("Bad\tname", {}), "control character"},
        {"mine", theme_text("Mine", {{"ink", "#3A2A3180"}}), "\"ink\" must be opaque"},
        {"mine", theme_text("Mine", {{"inkMuted", "#77667000"}}), "\"inkMuted\" must be opaque"},
        {"mine", theme_text("Mine", {{"inkMuted", "#DDDDDD"}}), "at least 3:1"},
        {"mine", theme_text("Mine", {{"warningText", "#FFB050"}}), "at least 4.5:1"},
    };
    for (const Bad& b : bad) {
        err.clear();
        CHECK_MSG(!parse_theme(b.id, b.text, &t, &err) && err.find(b.why) != std::string::npos, b.why + ": " + err);
    }
    // Colours: #RRGGBB (opaque) and #RRGGBBAA only.
    uint32_t c = 0;
    CHECK(app::themes::parse_colour("#a0B1c2", &c) && c == 0xA0B1C2FFu && app::themes::parse_colour("#01020304", &c) && c == 0x01020304u);
    for (const char* s : {"", "#", "A0B1C2", "#A0B1C", "#A0B1C2D", "#G0B1C2"}) CHECK_MSG(!app::themes::parse_colour(s, &c), s);
    CHECK(std::abs(app::themes::contrast(0x000000FFu, 0xFFFFFFFFu) - 21.0) < 0.01);
}

// Theme folders in reading order: numbers in a name compare as numbers.
inline void test_theme_natural_order() {
    std::vector<std::string> v{"mine10", "mine2", "mine1", "alpha", "mine02", "mine", "b9", "a10b", "a10a", "a9z"};
    std::sort(v.begin(), v.end(), app::themes::natural_less);
    CHECK_MSG((v == std::vector<std::string>{"a9z", "a10a", "a10b", "alpha", "b9", "mine", "mine1", "mine2", "mine02", "mine10"}),
              [&] { std::string all; for (const auto& s : v) all += s + " "; return all; }());
    CHECK(!app::themes::natural_less("mine2", "mine2") && app::themes::natural_less("mine9", "mine10"));
}

// A PNG's signature and IHDR declaring that size, and nothing else.
inline std::string png_header(uint32_t w, uint32_t h) {
    std::string b = "\x89PNG\r\n\x1a\n";
    b += std::string("\0\0\0\x0d", 4) + "IHDR";
    for (uint32_t v : {w, h})
        for (int i = 3; i >= 0; i--) b += (char)((v >> (8 * i)) & 0xFF);
    b += std::string("\x08\x06\0\0\0", 5);
    return b;
}

// The folders: the app's first, then the player's; a player theme with an app theme's id, a broken
// one and the ones past the limit are left out with the reason; no default folder gives the built-in one.
inline void test_theme_folders() {
    const fs::path root = fresh_dir("theme-folders"), mine = root / "player";
    auto put = [&](const fs::path& dir, const std::string& text) {
        fs::create_directories(dir);
        std::ofstream(dir / "theme.json", std::ios::binary) << text;
    };
    put(mine / "zeta", theme_text("Zeta", {{"accent", "#225588"}}));
    put(mine / "alpha", theme_text("Alpha", {}));
    put(mine / "ultraball", theme_text("Not Ultra", {}));
    put(mine / "broken", "{not json");
    fs::create_directories(mine / "empty");
    put(mine / "Bad Name", theme_text("Bad", {}));
    put(mine / "withpic", theme_text("Pic", {}));
    std::ofstream(mine / "withpic" / "mark.png", std::ios::binary) << png_header(16, 16);
    put(mine / "hugepic", theme_text("Huge", {}));
    std::ofstream(mine / "hugepic" / "mark.png", std::ios::binary) << png_header(60000, 60000); // never decoded
    put(mine / "notpng", theme_text("Not PNG", {}));
    std::ofstream(mine / "notpng" / "mark.png", std::ios::binary) << "GIF89a and some more bytes than a header";
    put(mine / "bigjson", theme_text("Big", {}) + std::string(app::themes::kMaxFile, ' '));
    put(mine / "bigpic", theme_text("Big", {}));
    std::ofstream(mine / "bigpic" / "mark.png", std::ios::binary) << std::string(app::themes::kMaxPicture + 1, 'x');
    std::ofstream(mine / "not-a-folder.json") << "{}";
    app::themes::Found f = app::themes::load(shipped_themes_dir(), mine);
    CHECK(app::themes::ids(f.themes) ==
          (std::vector<std::string>{"pokeball", "ultraball", "alpha", "bigpic", "hugepic", "notpng", "withpic", "zeta"}));
    std::string all;
    for (const auto& p : f.problems) all += p + "\n";
    for (const char* why : {"already there", "not a JSON object", "no theme.json", "folder name", "larger than 256 KiB",
                            "larger than 512 x 512", "not a PNG", "theme.json is larger than 64 KiB"})
        CHECK_MSG(all.find(why) != std::string::npos, std::string(why) + " in: " + all);
    CHECK_MSG(f.problems.size() == 8, all);
    for (const auto& t : f.themes) {
        CHECK_MSG(t.builtin == (t.id == "pokeball" || t.id == "ultraball"), t.id);
        CHECK_MSG(t.picture.empty() == (t.id != "withpic"), t.id); // a picture too large, or not a PNG, is not used
        CHECK_MSG(t.picture_png.empty() == (t.id != "withpic"), t.id);
    }
    // No more than kMaxThemes, whatever the folder holds.
    for (int i = 0; i < 40; i++) put(mine / ("many" + std::to_string(100 + i)), theme_text("Many", {}));
    f = app::themes::load(shipped_themes_dir(), mine);
    CHECK(f.themes.size() == app::themes::kMaxThemes);
    // No more than kMaxFolders looked at: one line says the rest are not read.
    for (int i = 0; i < 30; i++) fs::create_directories(mine / ("extra" + std::to_string(100 + i)));
    f = app::themes::load(shipped_themes_dir(), mine);
    all.clear();
    for (const auto& p : f.problems) all += p + "\n";
    CHECK_MSG(all.find("more than 64 folders, the rest are not read") != std::string::npos, all);
    CHECK(f.themes.size() == app::themes::kMaxThemes);
    // A linked folder, or a linked theme.json, is not followed (where links can be made here).
    const fs::path links = root / "links";
    put(root / "elsewhere" / "outside", theme_text("Outside", {}));
    fs::create_directories(links / "plain");
    std::ofstream(links / "plain" / "theme.json", std::ios::binary) << theme_text("Plain", {});
    std::error_code lec, fec;
    fs::create_directory_symlink(root / "elsewhere" / "outside", links / "linked", lec);
    fs::create_directories(links / "filelink");
    fs::create_symlink(root / "elsewhere" / "outside" / "theme.json", links / "filelink" / "theme.json", fec);
    f = app::themes::load(shipped_themes_dir(), links);
    all.clear();
    for (const auto& p : f.problems) all += p + "\n";
    std::vector<std::string> want{"pokeball", "ultraball", "plain"};
    CHECK_MSG(app::themes::ids(f.themes) == want, all);
    if (!lec) CHECK_MSG(all.find("linked: left out, the folder is a link") != std::string::npos, all);
    if (!fec) CHECK_MSG(all.find("filelink: left out, theme.json is a link") != std::string::npos, all);
    // A PNG's size is read from its header alone.
    int w = 0, h = 0;
    const std::string big = png_header(60000, 60000);
    CHECK(app::themes::png_size(std::vector<uint8_t>(big.begin(), big.end()), &w, &h) && w == 60000 && h == 60000);
    const std::string gif = "GIF89a, not a PNG at all, long enough";
    CHECK(!app::themes::png_size(std::vector<uint8_t>(gif.begin(), gif.end()), &w, &h));
    // No folder at all, or no pokeball folder: the compiled-in Poké Ball, said once.
    f = app::themes::load(root / "nowhere", root / "nowhere-either");
    CHECK(f.themes.size() == 1 && f.themes[0].id == "pokeball" && f.themes[0].folder.empty() && f.problems.size() == 1);
    put(root / "app2" / "ultraball", theme_text("Ultra", {}));
    f = app::themes::load(root / "app2", {});
    CHECK(app::themes::ids(f.themes) == (std::vector<std::string>{"pokeball", "ultraball"}) && f.problems.size() == 1);
}

// Theme ids: the two the app had (stored by older versions) and the folders found; an id whose
// folder is not there shows the default, and config.json keeps what the player chose.
inline void test_theme_ids() {
    const std::vector<std::string> found{"pokeball", "ultraball", "mine"};
    for (const char* id : {"pokeball", "ultraball", "mine"}) CHECK_MSG(app::themes::theme_for(found, id) == id, id);
    for (const char* id : {"", "greatball", "UltraBall", "pokeball "}) CHECK_MSG(app::themes::theme_for(found, id) == "pokeball", id);
    // Settings' row: Right the next (the end stays), Left the one before, Enter the next one round.
    using app::themes::theme_step;
    CHECK(theme_step(found, "pokeball", 1) == "ultraball" && theme_step(found, "ultraball", 1) == "mine");
    CHECK(theme_step(found, "mine", 1) == "mine" && theme_step(found, "mine", -1) == "ultraball");
    CHECK(theme_step(found, "pokeball", -1) == "pokeball");
    CHECK(theme_step(found, "pokeball", 0) == "ultraball" && theme_step(found, "mine", 0) == "pokeball");
    CHECK(theme_step(found, "gone", 1) == "ultraball"); // from the default
    // config.json: an id is read back as it was stored (even when its folder is gone); one that is not
    // a folder name, or none, gives the default.
    const fs::path d = fresh_dir("theme-ids");
    const std::pair<const char*, const char*> stored[] = {
        {"\"pokeball\"", "pokeball"}, {"\"ultraball\"", "ultraball"}, {"\"my-theme\"", "my-theme"},
        {"\"Ultra Ball\"", "pokeball"}, {"\"\"", "pokeball"},         {"7", "pokeball"},
        {"\"../x\"", "pokeball"},
    };
    for (const auto& [json, want] : stored) {
        std::ofstream(d / "config.json", std::ios::binary) << "{\"profileName\":\"Red\",\"theme\":" << json << "}";
        app::Config cfg;
        std::string err;
        CHECK_MSG(app::load_config(d / "config.json", &cfg, &err) && cfg.theme == want, json);
        CHECK(app::save_config(d / "config.json", cfg, &err));
        app::Config again;
        CHECK_MSG(app::load_config(d / "config.json", &again, &err) && again.theme == want, json);
    }
    std::ofstream(d / "config.json", std::ios::binary) << "{\"profileName\":\"Red\"}";
    app::Config none;
    std::string err;
    CHECK(app::load_config(d / "config.json", &none, &err) && none.theme == "pokeball");
}

} // namespace collection_tests
