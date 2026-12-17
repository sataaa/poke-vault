// Dialogs and a waiting start hold their game by id while the player answers: the ROMs folder is
// read again between opening and the answer, and the answer acts on the same game wherever it
// stands now, or is cancelled when it left the shelf. Also the Transfer Pak picker after its
// cartridge left, the cartridges a Pokémon Box or Pokémon Center note holds, and a scan that started
// before the shelf changed and ends after it. Included by test_main.cpp after rom_tests.hpp and
// launch_plan_tests.hpp.
#pragma once

#include "app/LaunchPlan.hpp"
#include "app/RomScan.hpp"
#include "app/TransferPak.hpp"

namespace held_game_tests {

using namespace pv;
using app::HeldAnswer;

inline std::vector<app::InstalledGame> games_of(std::initializer_list<const char*> ids) {
    std::vector<app::InstalledGame> out;
    for (const char* id : ids) {
        app::InstalledGame g = fake_game(id);
        g.source = app::RomSource{fs::path("roms") / (std::string(id) + ".zip"), "", std::string(40, 'a')};
        out.push_back(g);
    }
    return out;
}

// A dialog opened on one shelf and answered on another.
inline void test_held_game_across_rescans() {
    const auto games = games_of({"pokered", "pokeblue", "pokestadium"});
    const app::HeldGame stadium = app::hold_game(games, 2);
    CHECK(stadium.held() && stadium.id == "pokestadium");
    CHECK(!app::hold_game(games, 3).held() && !app::hold_game(games, -1).held());
    CHECK(app::answer_for(games, {}).answer == HeldAnswer::Nothing && app::find_game(games, {}) == -1);

    // Reorder: another game comes in before it. The answer acts on the same game, never on the
    // place it held when the dialog opened (Red stands there now).
    const auto reordered = games_of({"pokeyellow", "pokestadium", "pokered", "pokeblue"});
    const app::Held h = app::answer_for(reordered, stadium);
    CHECK(h.answer == HeldAnswer::Go && h.index == 1 && reordered[(size_t)h.index].game.id == "pokestadium");
    CHECK(reordered[2].game.id != "pokestadium");

    // Removal during the confirmation: the answer is cancelled, nothing is started.
    const auto removed = games_of({"pokered", "pokeblue"});
    CHECK(app::answer_for(removed, stadium).answer == HeldAnswer::Gone && app::answer_for(removed, stadium).index == -1);
    CHECK(app::find_game(removed, stadium) == -1);
    // ...and back again before the answer: found where it is then.
    const auto back = games_of({"pokestadium"});
    CHECK(app::answer_for(back, stadium).answer == HeldAnswer::Go && app::answer_for(back, stadium).index == 0);

    // A start that waits for the running games to turn off, with a rescan meanwhile.
    app::PendingStart p;
    p.set(app::hold_game(games, 2));
    const app::Held moved = p.take(0, reordered);
    CHECK(moved.answer == HeldAnswer::Go && moved.index == 1);
    p.set(app::hold_game(games, 2));
    CHECK(p.take(1, removed).answer == HeldAnswer::Nothing && p.waiting()); // games still run: it waits
    const app::Held gone = p.take(0, removed);
    CHECK(gone.answer == HeldAnswer::Gone && gone.index == -1);
    CHECK(!p.waiting() && p.take(0, back).answer == HeldAnswer::Nothing); // dropped, not started later
}

// The Transfer Pak picker, and the cartridges a dialog before a start holds, after a rescan.
inline void test_pak_after_rescan() {
    using app::pak::CartState;
    app::DataPaths paths{fresh_dir("held-pak")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    const auto games = games_of({"pokered", "pokeblue", "pokestadium"});
    lib.set_installed(games);
    write_bytes(lib.canonical_path("pokered"), make_sram(kRed, 1, 1, 1, 1));
    write_bytes(lib.canonical_path("pokeblue"), make_sram(kRed, 1, 1, 1, 1));
    app::pak::Picker picker(app::pak::offered(lib, games));
    CHECK(picker.carts().size() == 2 && picker.toggle(0) == app::pak::Pick::Picked && picker.in_port(0) == "pokered");

    // Another game comes in before Red: the picked cartridge keeps its own game's ROM.
    auto reordered = games_of({"pokeyellow", "pokered", "pokeblue", "pokestadium"});
    reordered[1].source.file = fs::path("roms") / "red-moved.zip";
    auto out = picker.session_carts(reordered);
    CHECK(out.size() == 1 && out[0].game_id == "pokered" && out[0].source.file == fs::path("roms") / "red-moved.zip");
    CHECK(picker.refresh(app::pak::offered(lib, reordered)).empty() && picker.in_port(0) == "pokered");
    CHECK(picker.cart("pokered") && picker.cart("pokered")->game == 1);

    // Its cartridge leaves the ROMs folder while the picker is open: before the list is refreshed the
    // session is given nothing (never another game's ROM); the refresh takes it out and says so.
    const auto removed = games_of({"pokeblue", "pokestadium"});
    CHECK(picker.session_carts(removed).empty());
    const std::vector<std::string> taken = picker.refresh(app::pak::offered(lib, removed));
    CHECK(taken.size() == 1 && taken[0] == "pokered" && !picker.any_picked());
    CHECK(picker.carts().size() == 1 && picker.carts()[0].game_id == "pokeblue" && picker.carts()[0].state == CartState::Ready);

    // The cartridges a Pokémon Box or Pokémon Center note holds: found again by their game.
    std::vector<app::PakCart> held = {app::PakCart{2, "pokered", "pokered", games[0].source}};
    CHECK(app::pak::carts_still_there(reordered, &held) && held[0].source.file == fs::path("roms") / "red-moved.zip");
    const std::vector<app::PakCart> before = held;
    CHECK(!app::pak::carts_still_there(removed, &held));
    CHECK(held.size() == 1 && held[0].source.file == before[0].source.file); // unchanged when cancelled
    std::vector<app::PakCart> none;
    CHECK(app::pak::carts_still_there(removed, &none));
}

// A scan that started before the shelf changed (another folder chosen) and ends after it: it never
// becomes the shelf, and an answer held by id acts on the game of the shelf in use.
inline void test_stale_scan_after_shelf_change() {
    using namespace rom_tests;
    const fs::path base = fresh_dir("held-stale-scan"), a = base / "a", b = base / "b", c = base / "c";
    const auto red = fake_gb("POKEMON RED", 0, 1), blue = fake_gb("POKEMON BLUE", 0, 2), yellow = fake_gb("POKEMON YELLOW", 0, 3);
    const std::vector<app::CatalogGame> catalog = {game_with("pokered", red), game_with("pokeblue", blue), game_with("pokeyellow", yellow)};
    write_bytes(a / "red.gb", red);
    write_bytes(a / "blue.gb", blue);
    write_bytes(b / "red.gb", red);
    write_bytes(b / "yellow.gb", yellow);
    write_bytes(c / "blue.gb", blue);
    write_bytes(c / "yellow.gb", yellow);
    const std::string fa = platform::path_utf8(a), fb = platform::path_utf8(b), fc = platform::path_utf8(c);

    std::mutex mutex;
    std::condition_variable cv;
    bool armed = false, inside = false, release = false;
    std::vector<std::string> commits;
    app::RomScanner scanner(
        catalog,
        [&](const std::string& folder, const std::vector<app::RomEntry>&) {
            std::lock_guard<std::mutex> lock(mutex);
            commits.push_back(folder);
        },
        0.05);
    // Holds the next file read in the middle of its scan until released.
    scanner.set_file_hook([&](const app::RomEntry&) {
        std::unique_lock<std::mutex> lock(mutex);
        if (!armed) return;
        armed = false;
        inside = true;
        cv.notify_all();
        cv.wait_for(lock, std::chrono::seconds(10), [&] { return release; });
    });
    auto hold_next_file = [&] {
        std::lock_guard<std::mutex> lock(mutex);
        armed = true, inside = false, release = false;
    };
    auto held_inside = [&] {
        return eventually([&] {
            std::lock_guard<std::mutex> lock(mutex);
            return inside;
        });
    };
    auto let_go = [&] {
        {
            std::lock_guard<std::mutex> lock(mutex);
            release = true;
        }
        cv.notify_all();
    };
    auto shelf = [&] {
        const app::RomFolderView v = scanner.view();
        return app::carts_from(platform::path_from_utf8(v.folder), v.files, catalog, v.missing);
    };
    auto settled_on = [&](const std::string& folder) {
        return eventually([&] {
            const app::RomFolderView v = scanner.view();
            return v.folder == folder && !v.scanning;
        });
    };

    scanner.start(fa, {}, false);
    CHECK(eventually([&] { return scanner.view().files.size() == 2 && !scanner.view().scanning; }));
    auto games = shelf();
    CHECK(games.size() == 2 && games[1].game.id == "pokeblue");
    const app::HeldGame dialog = app::hold_game(games, 1); // a dialog about Blue opens

    // Another folder is chosen and its scan is held mid-file; then a third one is chosen (the shelf
    // changes) before the first scan ends. The first scan ends after it: it is never used.
    hold_next_file();
    scanner.choose(fb);
    CHECK(held_inside());
    scanner.choose(fc);
    let_go();
    CHECK(settled_on(fc));
    // No wait needed: one worker runs the scans in turn, so the held scan had returned (cancelled)
    // before the chosen folder's scan could commit.
    CHECK(scanner.view().folder == fc);
    {
        std::lock_guard<std::mutex> lock(mutex);
        CHECK(std::find(commits.begin(), commits.end(), fb) == commits.end());
        CHECK(!commits.empty() && commits.back() == fc);
    }
    games = shelf();
    CHECK(games.size() == 2 && games[0].game.id == "pokeblue" && games[1].game.id == "pokeyellow");
    const app::Held h = app::answer_for(games, dialog);
    CHECK(h.answer == HeldAnswer::Go && h.index == 0); // Blue, never Yellow standing at its old place

    // The folder in use is looked at again (a file copied in) and that look is held mid-file; the
    // player picks the first folder meanwhile. The old look ends after it: the shelf stays the first
    // folder's, and the answer is cancelled only if its game is gone.
    hold_next_file();
    write_bytes(c / "red.gb", red);
    CHECK(held_inside());
    const app::HeldGame yellow_dialog = app::hold_game(games, 1);
    scanner.choose(fa);
    let_go();
    CHECK(settled_on(fa));
    CHECK(scanner.view().folder == fa);
    games = shelf();
    CHECK(games.size() == 2 && games[0].game.id == "pokered" && games[1].game.id == "pokeblue");
    CHECK(app::answer_for(games, dialog).answer == HeldAnswer::Go && app::answer_for(games, dialog).index == 1);
    CHECK(app::answer_for(games, yellow_dialog).answer == HeldAnswer::Gone);
    {
        std::lock_guard<std::mutex> lock(mutex);
        CHECK(!commits.empty() && commits.back() == fa);
        CHECK(std::count(commits.begin(), commits.end(), fc) == 1); // the held look at c never ended in a commit
    }
}

} // namespace held_game_tests
