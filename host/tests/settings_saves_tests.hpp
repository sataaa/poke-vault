// The Settings page in categories (every setting in exactly one, the keys between the column and a
// category's settings, LB/RB, each category fitting a 1280x720 window idle and while games run)
// and the Saves page at scale (console chips, a header per console under All, the keys past the
// headers, type-to-jump). Included by test_main.cpp (games_json_path comes from there).
#pragma once

#include "app/SavesPage.hpp"
#include "app/SettingsPages.hpp"

namespace settings_saves_tests {

using namespace pv;
namespace st = app::settings;
namespace sp = app::savespage;

inline void test_settings_categories() {
    // Every setting is in exactly one category, and every category has some.
    std::vector<int> seen((size_t)st::Setting::Count, 0);
    for (int c = 0; c < st::kCategories; c++) {
        const auto in = st::settings_in((st::Category)c);
        CHECK(!in.empty());
        for (st::Setting s : in) {
            seen[(size_t)s]++;
            CHECK(st::category_of(s) == (st::Category)c);
        }
    }
    for (int k : seen) CHECK(k == 1);
    // Where the old page's settings went.
    CHECK(st::category_of(st::Setting::GbaBios) == st::Category::Runtime);
    CHECK(st::category_of(st::Setting::SgbBorder) == st::Category::Display);
    CHECK(st::category_of(st::Setting::FullscreenPicture) == st::Category::Display);
    CHECK(st::category_of(st::Setting::RaOnShelf) == st::Category::Achievements);
    CHECK(st::category_of(st::Setting::RaTrainerCard) == st::Category::Achievements);
    CHECK(st::category_of(st::Setting::ButtonMap) == st::Category::Controls);
    // Ids round trip; an odd one is none.
    for (int c = 0; c < st::kCategories; c++) CHECK(st::category_from_id(st::category_id((st::Category)c)) == (st::Category)c);
    CHECK(!st::category_from_id("gba").has_value() && !st::category_from_id("").has_value());
    // Every row is in one category; the button categories have none.
    std::vector<int> rows_seen(st::kRows, 0);
    for (int c = 0; c < st::kCategories; c++)
        for (st::Row r : st::rows((st::Category)c)) rows_seen[(size_t)r]++;
    for (int k : rows_seen) CHECK(k == 1);
    CHECK(st::rows(st::Category::Runtime).empty() && st::rows(st::Category::Achievements).empty());
    CHECK(st::rows(st::Category::Controls).size() == 11); // controller, light buttons, eight buttons, reset
    CHECK(st::rows(st::Category::Controls)[1] == st::Row::LightButtons && st::row_takes_sides(st::Row::LightButtons));
    CHECK(st::category_of(st::Setting::LightButtons) == st::Category::Controls);
    CHECK(st::rows(st::Category::General).back() == st::Row::Licences && !st::row_takes_sides(st::Row::Licences));
    // LB/RB: the ends stay.
    CHECK(st::step(st::Category::General, -1) == st::Category::General);
    CHECK(st::step(st::Category::Achievements, 1) == st::Category::Achievements);
    CHECK(st::step(st::Category::Display, 1) == st::Category::Controls);
}

inline void test_settings_keys() {
    using K = st::Key;
    st::Focus f; // on General in the column
    auto press = [&](K k) {
        const st::Step s = st::key(f, k);
        f = s.focus;
        return s;
    };
    CHECK(press(K::Up).to_tabs); // Up from the first category goes to the tabs
    CHECK(!f.in_pane && f.category == st::Category::General);
    CHECK(press(K::Down).category_changed && f.category == st::Category::Display);
    CHECK(press(K::End).category_changed && f.category == st::Category::Achievements);
    CHECK(!press(K::Down).category_changed && f.category == st::Category::Achievements); // the last stays
    CHECK(press(K::Home).category_changed && f.category == st::Category::General);
    // Right goes into the settings, on the first row; Left on a choice changes it.
    press(K::Right);
    CHECK(f.in_pane && f.row == 0);
    press(K::Down); // the theme
    st::Step s = press(K::Left);
    CHECK(f.in_pane && s.adjust == -1);
    s = press(K::Enter);
    CHECK(s.activate && f.row == 1);
    // Down stops at the last row; Up from the first goes to the tabs.
    for (int i = 0; i < 10; i++) press(K::Down);
    CHECK(f.row == (int)st::rows(st::Category::General).size() - 1);
    // Back returns to the column, on the same category.
    press(K::Back);
    CHECK(!f.in_pane && f.category == st::Category::General);
    CHECK(press(K::Back).to_tabs); // and again: the tabs
    // RB keeps where the keys are (in the settings), on the next category's first row.
    f = st::Focus{st::Category::General, true, 3};
    s = press(K::Next);
    CHECK(s.category_changed && f.category == st::Category::Display && f.in_pane && f.row == 0);
    s = press(K::Prev);
    CHECK(f.category == st::Category::General);
    // Left on a row that takes no sides (the profile name) goes back to the column.
    f = st::Focus{st::Category::General, true, 0};
    press(K::Left);
    CHECK(!f.in_pane);
    f = st::Focus{st::Category::Folders, true, 1}; // the ROMs folder: Left to the column too
    press(K::Left);
    CHECK(!f.in_pane && f.category == st::Category::Folders);
    // The button table takes Left/Right (its two columns).
    CHECK(st::row_takes_sides(st::Row::Map3) && !st::row_takes_sides(st::Row::ResetButtons));
}

// Each category fits the room of a 1280x720 window, idle and while games run (the top row of games
// takes room then), on a 100 % display and on a 150 % display.
inline void test_settings_fit() {
    for (const bool running : {false, true})
        for (const double display : {1.0, 1.5}) {
            const double u = std::clamp(std::min(1280.0 / 1920, 720.0 / 1080), 2.0 / 3, 3.0);
            const double room = st::room(720, u, display, running);
            for (int c = 0; c < st::kCategories; c++) {
                st::State s;
                s.no_controllers = true;
                s.bios_note_lines = 2;
                s.firewall_line = false;
                const double h = st::pane_height((st::Category)c, s);
                if (h > room) printf("    settings category %s: %.0f of %.0f (running %d, display %.1f)\n", st::category_id((st::Category)c), h,
                                     room, (int)running, display);
                CHECK(h <= room);
            }
            // The column of categories fits too.
            CHECK(st::kRowsTop + st::kCategories * (st::kCategoryH + st::kCategoryGap) <= room);
        }
    // The columns at 1280 wide: the column of categories and a pane wide enough for the button table.
    const st::Columns c = st::columns(1920);
    CHECK(c.list_w == st::kColumnW && c.pane_w >= 900 && c.pane_x + c.pane_w <= 1920);
}

inline std::vector<app::InstalledGame> some_games(const std::vector<std::string>& ids) {
    std::string err;
    const auto catalog = app::parse_games_json(platform::read_text(games_json_path), &err);
    std::vector<app::InstalledGame> out;
    for (const auto& id : ids)
        for (const auto& g : catalog)
            if (g.id == id) out.push_back(app::InstalledGame{.game = g});
    return out;
}

inline void test_saves_chips_and_headers() {
    const auto consoles = app::parse_consoles(platform::read_text(games_json_path));
    // Game Boy only: no chips, no headers, the games in shelf order.
    {
        const auto games = some_games({"pokeyellow", "pokered", "pokeblue"});
        const auto listed = sp::listed(games, consoles);
        CHECK(listed.size() == 3);
        CHECK(sp::chips(games, listed).empty());
        const sp::List l = sp::lay_out(games, listed, "all");
        CHECK(l.rows.size() == 3 && !l.rows[0].header);
        CHECK(l.height == 3 * sp::kCartH + 2 * sp::kGap);
    }
    // Several consoles: All and each console with saves, in shelf order; Stadium with its one save too.
    const auto games = some_games({"pokecolosseum", "pokered", "pokestadium", "pokegold", "pokefirered", "pokeblue", "poketcg", "poketcg"});
    const auto listed = sp::listed(games, consoles);
    CHECK(std::find(listed.begin(), listed.end(), 2) != listed.end()); // Stadium
    CHECK(listed.size() == 8);
    const auto chips = sp::chips(games, listed);
    CHECK((chips == std::vector<app::Shelf>{"all", "gb", "gbc", "gba", "n64", "gc"}));
    // Under All: a header before each console's games.
    const sp::List all = sp::lay_out(games, listed, "all");
    int headers = 0;
    for (const auto& r : all.rows) headers += r.header ? 1 : 0;
    CHECK(headers == 5);
    CHECK(all.rows.front().header && all.rows.front().console == "gb");
    CHECK(sp::games_of(all).size() == 8);
    // Both copies of the Trading Card Game are listed (each holds its own save).
    int tcg = 0;
    for (int i : sp::games_of(all)) tcg += games[(size_t)i].game.id == "poketcg" ? 1 : 0;
    CHECK(tcg == 2);
    // Under a console: its games, no header.
    const sp::List gbc = sp::lay_out(games, listed, "gbc");
    CHECK(gbc.rows.size() == 3 && !gbc.rows[0].header); // Gold and both Trading Card Games
    // The keys step past the headers; the first game's span takes its header with it.
    const std::vector<int> order = sp::games_of(all);
    CHECK(sp::step(all, order[0], -1) == -1);
    CHECK(sp::step(all, order.back(), 1) == -1);
    const int first_gbc = order[2]; // Red, Blue | Gold, TCG, TCG | ...
    CHECK(games[(size_t)first_gbc].game.id == "pokegold");
    CHECK(sp::step(all, order[1], 1) == first_gbc); // past the Game Boy Color header
    CHECK(sp::step(all, sp::step(all, first_gbc, -1), 1) == first_gbc);
    const auto span = sp::view_span(all, first_gbc);
    const auto row = all.rows[(size_t)sp::row_of(all, first_gbc)];
    CHECK(span.first < row.y && span.second == row.y + row.h);
    CHECK(sp::view_span(all, 2) != std::make_pair(0.0, 0.0)); // Stadium: listed
    // The chip shown: the chosen one while it has games, else All; a game under another chip shows All.
    CHECK(sp::shown_chip("gba", chips) == "gba" && sp::shown_chip("mini", chips) == "all" && sp::shown_chip("gba", {}) == "all");
    CHECK(sp::chip_for("gbc", games, first_gbc) == "gbc");
    CHECK(sp::chip_for("gba", games, first_gbc) == "all");
    // LB and RB step through the chips round the row, from the one shown (All when it has none).
    CHECK(sp::step_chip("all", chips, 1) == chips[1]);
    CHECK(sp::step_chip("all", chips, -1) == chips.back());
    CHECK(sp::step_chip(chips.back(), chips, 1) == "all");
    CHECK(sp::step_chip(chips[1], chips, -1) == "all");
    CHECK(sp::step_chip("mini", chips, 1) == chips[1]);
    CHECK(sp::step_chip("gba", {}, 1) == "all");
}

inline void test_saves_type_to_jump() {
    const auto consoles = app::parse_consoles(platform::read_text(games_json_path));
    const auto games = some_games({"pokered", "pokeblue", "pokeyellow", "pokeruby", "pokesapphire", "pokepinball"});
    const auto listed = sp::listed(games, consoles);
    const sp::List l = sp::lay_out(games, listed, "all");
    std::vector<std::string> names(games.size());
    for (size_t i = 0; i < games.size(); i++) names[i] = app::cart_label(games[i].game.title).name;
    auto at = [&](const std::string& id) {
        for (size_t i = 0; i < games.size(); i++)
            if (games[i].game.id == id) return (int)i;
        return -1;
    };
    // A letter goes to the next game that starts with it, round the list; again goes on.
    const int red = sp::jump_to(l, names, "r", at("pokeblue"), false);
    CHECK(red >= 0 && (names[(size_t)red][0] == 'R' || names[(size_t)red][0] == 'r'));
    const int next = sp::jump_to(l, names, "r", red, true);
    CHECK(next >= 0 && next != red);
    // A longer prefix stays on the game while it matches.
    CHECK(sp::jump_to(l, names, "ru", at("pokeruby"), false) == at("pokeruby"));
    CHECK(sp::jump_to(l, names, "RU", at("pokered"), false) == at("pokeruby"));
    CHECK(sp::jump_to(l, names, "q", at("pokered"), false) == -1);
    CHECK(sp::jump_to(l, names, "", at("pokered"), false) == -1);
    // From a game not in the list, again or not: the first match from the top counts.
    const std::vector<int> order = sp::games_of(l);
    CHECK(!order.empty());
    if (!order.empty()) {
        const std::string first(1, names[(size_t)order.front()][0]);
        CHECK(sp::jump_to(l, names, first, -1, true) == order.front());
        CHECK(sp::jump_to(l, names, first, 999, false) == order.front());
    }
    // Names as typed: accents folded, other letters outside ASCII left out (UTF-8 bytes spelled out).
    CHECK(sp::fold_ascii("Pok\xC3\xA9mon Ruby") == "Pokemon Ruby");
    CHECK(sp::fold_ascii("\xC3\x80\xC3\x89\xC3\x91\xC3\xBC") == "AENu");
    CHECK(sp::fold_ascii("\xE3\x83\x9D\xE3\x82\xB1 Red") == " Red");
    CHECK(sp::fold_ascii("") == "");
    CHECK(sp::fold_ascii("Pok\xC3") == "Pok"); // a cut sequence ends the name
}

// What the page says after a move of the saves folder, for every way it can end.
inline void test_saves_move_report() {
    using Said = sp::MoveSaid;
    app::SavesMove m;
    CHECK(sp::move_report(false, m).said == Said::NotMoved && sp::move_report(false, m).rows.empty());
    m.busy = true;
    CHECK(sp::move_report(false, m).said == Said::Busy);
    m = {};
    m.same_folder = true;
    CHECK(sp::move_report(true, m).said == Said::SameFolder);
    // Moved: every renamed file is named, and the originals that stayed are counted.
    m = {};
    m.moved = 5;
    for (int i = 0; i < 5; i++) m.backups.push_back(fs::path("new") / ("a" + std::to_string(i) + ".sav"));
    m.left_behind = {fs::path("old") / "pokered.sav"};
    sp::MoveReport r = sp::move_report(true, m);
    CHECK(r.said == Said::Moved && r.rows.size() == 5 && r.more == 0 && r.old_left == 1);
    CHECK(r.rows[4].file == "a4.sav" && r.rows[4].was.empty());
    // Not undone: renamed files before copies, three rows at most with the count of the rest in the last one's place.
    m = {};
    m.copies_left = {fs::path("new") / "pokeblue.sav", fs::path("new") / "pokegold.sav"};
    m.still_renamed.push_back({fs::path("new") / "pokered.backup-1.sav", fs::path("new") / "pokered.sav"});
    r = sp::move_report(false, m);
    CHECK(r.said == Said::NotUndone && r.rows.size() == 3 && r.more == 0);
    CHECK(r.rows[0].file == "pokered.backup-1.sav" && r.rows[0].was == "pokered.sav" && r.rows[1].was.empty());
    m.copies_left.push_back(fs::path("new") / "pokemon.sav");
    r = sp::move_report(false, m);
    CHECK(r.rows.size() == 2 && r.more == 2 && r.rows[1].file == "pokeblue.sav");
}

} // namespace settings_saves_tests
