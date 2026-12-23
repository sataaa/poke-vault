// How a game's session ends, for its saves: what a folder kept on disk, a linked game's own save file and
// saves that cannot be opened become. Synthetic saves only.
// Included by test_main.cpp (fresh_dir, fake_game, write_file and PakRig come from there).
#pragma once

#include "app/N64Stage.hpp"

namespace session_tests {

using namespace pv;

// A session folder whose copy could not be set aside is kept under "<game>-<n>-<date>-<time>". The next
// start sets its copies aside for the right game, the Transfer Pak cartridge's too, and only then removes it.
inline void test_kept_folder() {
    app::DataPaths paths{fresh_dir("kept-session")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({fake_game("pokered"), fake_game("pokestadium")});
    write_file(lib.canonical_path("pokered"), "OLD");

    write_file(paths.sessions() / "pokered-1-20261223-120000" / "saves" / "Red Version.srm", "NEW");
    CHECK(app::clear_leftover_sessions(lib) == 1);
    auto copies = lib.list_quarantined("pokered");
    CHECK(copies.size() == 1);
    if (!copies.empty()) CHECK(copies[0].save_id == "pokered" && platform::read_text(copies[0].file) == "NEW");

    const fs::path kept = paths.sessions() / "pokestadium-2-20261223-120001";
    const app::n64::Stage stage = app::n64::stage_plan(kept, "pokestadium");
    write_file(stage.cart_save, "CART");
    write_file(stage.cart_note, "pokered\n");
    CHECK(app::clear_leftover_sessions(lib) == 1);
    CHECK(!fs::exists(kept));
    std::set<std::string> aside;
    for (const auto& q : lib.list_quarantined("pokered")) aside.insert(platform::read_text(q.file));
    CHECK(aside == (std::set<std::string>{"NEW", "CART"}));

    // Only that form: a number that is no date, or half of one, belongs to the name as before.
    for (const char* name : {"pokered-20261223-120000", "pokered-1-2026-12"}) write_file(paths.sessions() / name / "retroarch.cfg", "cfg");
    CHECK(app::clear_leftover_sessions(lib) == 2);
    CHECK(platform::read_text(lib.canonical_path("pokered")) == "OLD");
}

inline void test_link_save() {
    using app::LinkSave;
    app::DataPaths paths{fresh_dir("link-save")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({fake_game("pokeemerald")});
    const fs::path saves = paths.sessions() / "pokeemerald-1" / "saves", working = saves / "a.srm", own = saves / ".netplay" / "a.srm";

    app::SessionSaves s(lib, "pokeemerald-1", {app::SaveUse{"pokeemerald", working, 0}});
    CHECK(s.open() == app::SessionSaves::Open::Ok);
    write_file(working, "START");
    // Nothing named, the working copy itself, or a file never written: the working copy stays.
    for (const fs::path& named : {fs::path(), saves / ".." / "saves" / "a.srm", own})
        CHECK(app::take_link_save(named, working, &err) == LinkSave::InPlace && platform::read_text(working) == "START");
    // The game was killed after it had saved there: that save is what is set aside.
    write_file(own, "LINKED");
    CHECK(app::take_link_save(own, working, &err) == LinkSave::Taken);
    CHECK(platform::read_text(working) == "LINKED" && platform::read_text(own) == "LINKED");
    const auto aside = s.set_aside();
    CHECK(aside.size() == 1 && platform::read_text(aside[0].file) == "LINKED");
    s.close();

    // It cannot become the working copy: that is told (nothing may be stored then), and it stays.
    write_file(working / "in the way", "x");
    err.clear();
    CHECK(app::take_link_save(own, working, &err) == LinkSave::Failed);
    CHECK(!err.empty() && platform::read_text(own) == "LINKED");
}

// Saves that cannot be opened: what the player is told, the same for every emulator.
inline void test_not_opened() {
    using app::SessionProblem;
    using Open = app::SessionSaves::Open;
    app::DataPaths paths{fresh_dir("not-opened")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({fake_game("pokered"), fake_game("pokeblue")});
    write_bytes(lib.canonical_path("pokered"), make_sram(kRed, 1, 1, 2, 3));
    auto use = [&](const char* save, const char* slot) {
        return std::vector<app::SaveUse>{{save, paths.sessions() / slot / "saves" / "a.srm", 0}};
    };
    app::SessionSaves first(lib, "pokered-1", use("pokered", "pokered-1")), second(lib, "pokered-2", use("pokered", "pokered-2"));
    CHECK(first.open() == Open::Ok);
    Open got = second.open();
    app::NotOpened why = second.not_opened(got);
    CHECK(got == Open::InUse && why.problem == SessionProblem::SaveInUse && why.technical == "pokered");
    second.close(); // takes nothing from the game that has it
    CHECK(lib.is_locked("pokered"));
    first.close();
    first.close();
    CHECK(!lib.is_locked("pokered"));

    app::SessionSaves missing(lib, "x-1", use("nosuch", "x-1"));
    why = missing.not_opened(missing.open());
    CHECK(why.problem == SessionProblem::SavePrepareFailed && !why.technical.empty());
    // library.json cannot be written: nothing is locked and nothing starts.
    fs::path tmp = paths.library();
    fs::remove(tmp);
    write_file(tmp / "in the way", "x");
    app::SessionSaves unrecorded(lib, "pokeblue-1", use("pokeblue", "pokeblue-1"));
    why = unrecorded.not_opened(unrecorded.open());
    CHECK(why.problem == SessionProblem::SaveNotRecorded && !why.technical.empty() && !lib.is_locked("pokeblue"));
}

inline void test_session_ends() {
    test_not_opened();
    test_kept_folder();
    test_link_save();
}

} // namespace session_tests
