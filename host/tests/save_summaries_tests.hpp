// What the pages show of the saves, read once per version of each file: no read when nothing
// changed (a rescan or another change to the library), one read for one stored save however many
// saves there are, and the right answer after a backup goes back at the same path, a deletion,
// a deletion taken back, a move of the saves folder and stores from other threads meanwhile.
// Included by test_main.cpp (make_sram, kRed, kAsh, fresh_dir, fake_game come from there).
#pragma once

#include <atomic>
#include <thread>

#include "app/SaveSummaries.hpp"

namespace save_summaries_tests {

using namespace pv;

inline uint64_t reads_since(const platform::ReadCount& r0) { return platform::read_count().files - r0.files; }
// A clock an hour ahead: every file the checks just wrote is long settled.
inline fs::file_time_type settled() { return fs::file_time_type::clock::now() + std::chrono::hours(1); }
// The library's revision moved with nothing else changed.
inline void bump(app::SaveLibrary& lib) {
    const uint64_t before = lib.revision();
    lib.set_installed({fake_game("pokered")});
    CHECK(lib.revision() != before);
}

inline void test_reads_once_per_version() {
    app::DataPaths paths{fresh_dir("summaries-scale")};
    app::SaveLibrary lib(paths);
    std::string err;
    CHECK(lib.load(&err).empty());
    lib.set_installed({fake_game("pokered")});
    std::vector<std::string> ids = {lib.cartridge_save("pokered")};
    while (ids.size() < 40) {
        std::string id;
        CHECK(lib.create_loose_save("pokered", &id, &err) == app::SaveEdit::Ok);
        ids.push_back(id);
    }
    for (size_t i = 0; i < ids.size(); i++) write_bytes(lib.canonical_path(ids[i]), make_sram(kRed, 1, (int)i, 0, 0));
    app::SaveSummaries cache;
    cache.set_clock(settled);
    auto all = [&] {
        for (const std::string& id : ids) (void)cache.save(lib, id);
    };
    platform::ReadCount r0 = platform::read_count();
    all();
    CHECK(reads_since(r0) == ids.size()); // the first look reads each save once
    r0 = platform::read_count();
    all();
    all();
    CHECK(reads_since(r0) == 0); // nothing changed: nothing read
    for (size_t i = 0; i < ids.size(); i++) CHECK(cache.save(lib, ids[i]).valid && cache.save(lib, ids[i]).info.hours == (int)i);

    // A rescan with the same games (the library's revision moves): nothing read.
    const uint64_t before = lib.revision();
    lib.set_installed({fake_game("pokered")});
    lib.set_rom_scan("D:\\roms", {});
    CHECK(lib.revision() != before);
    r0 = platform::read_count();
    all();
    CHECK(reads_since(r0) == 0);

    // One stored save: one read, and its new play time.
    const std::string sid = ids[7];
    const fs::path working = paths.sessions() / "pokered-1" / "save.sav";
    CHECK(lib.acquire(sid, "pokered-1", working));
    write_bytes(working, make_sram(kRed, 1, 99, 0, 0));
    CHECK(lib.commit(sid, working, &err));
    lib.release(sid);
    r0 = platform::read_count();
    all();
    CHECK(reads_since(r0) == 1);
    CHECK(cache.save(lib, sid).info.hours == 99);
    CHECK(cache.save(lib, ids[6]).info.hours == 6);

    // An unknown id and an empty id: an empty summary, nothing read.
    r0 = platform::read_count();
    CHECK(!cache.save(lib, "nosuchsave").has_data);
    CHECK(!cache.save(lib, "").has_data);
    CHECK(reads_since(r0) == 0);
}

inline void test_backup_delete_and_move() {
    app::DataPaths paths{fresh_dir("summaries-edits")};
    app::SaveLibrary lib(paths);
    std::string err;
    CHECK(lib.load(&err).empty());
    lib.set_installed({fake_game("pokered")});
    const std::string sid = lib.cartridge_save("pokered");
    write_bytes(lib.canonical_path(sid), make_sram(kRed, 1, 5, 0, 0));
    app::SaveSummaries cache;
    cache.set_clock(settled);
    CHECK(cache.save(lib, sid).info.hours == 5 && cache.save(lib, sid).info.name == "RED");

    // A backup of the same size put back at the same path: what it holds shows.
    CHECK(lib.backup_before_session(sid, &err));
    const fs::path working = paths.sessions() / "pokered-1" / "save.sav";
    CHECK(lib.acquire(sid, "pokered-1", working));
    write_bytes(working, make_sram(kAsh, 2, 6, 0, 0));
    CHECK(lib.commit(sid, working, &err));
    lib.release(sid);
    CHECK(cache.save(lib, sid).info.hours == 6 && cache.save(lib, sid).info.name == "Ash19");
    const auto backups = lib.list_backups(sid);
    CHECK(!backups.empty());
    // The backup file as it is: read once, then kept.
    if (!backups.empty()) {
        CHECK(cache.file(lib, backups.front().path, "").info.hours == 5);
        const platform::ReadCount r0 = platform::read_count();
        CHECK(cache.file(lib, backups.front().path, "").info.hours == 5);
        CHECK(reads_since(r0) == 0);
        CHECK(lib.restore_backup(sid, backups.front().path, &err) == app::SaveEdit::Ok);
        CHECK(cache.save(lib, sid).info.hours == 5 && cache.save(lib, sid).info.name == "RED");
    }

    // Deleted: no save any more; taken back with its bytes: it shows again.
    std::string loose;
    CHECK(lib.create_loose_save("pokered", &loose, &err) == app::SaveEdit::Ok);
    write_bytes(lib.canonical_path(loose), make_sram(kAsh, 3, 7, 0, 0));
    CHECK(cache.save(lib, loose).info.hours == 7);
    fs::path kept;
    CHECK(lib.delete_save(loose, &err, &kept) == app::SaveEdit::Ok);
    CHECK(!cache.save(lib, loose).has_data);
    CHECK(lib.undelete(loose, kept, &err) == app::SaveEdit::Ok);
    CHECK(cache.save(lib, loose).valid && cache.save(lib, loose).info.hours == 7);

    // The saves folder moved: the saves are found where they are now.
    app::SavesMove mv;
    CHECK(lib.move_saves(paths.root / "moved", nullptr, &mv, &err));
    CHECK(lib.canonical_path(sid).parent_path() == paths.root / "moved");
    CHECK(cache.save(lib, sid).info.hours == 5 && cache.save(lib, loose).info.hours == 7);

    // A file that is not there: not readable, nothing read.
    const platform::ReadCount r0 = platform::read_count();
    CHECK(!cache.gci_file(lib, paths.root / "none.gci").read);
    CHECK(!cache.file(lib, paths.root / "none.sav", "").has_data);
    CHECK(reads_since(r0) == 0);
}

// Sessions store from their own threads while the page keeps asking: once they are done, every
// save shows what was stored last.
inline void test_stores_from_other_threads() {
    app::DataPaths paths{fresh_dir("summaries-threads")};
    app::SaveLibrary lib(paths);
    std::string err;
    CHECK(lib.load(&err).empty());
    lib.set_installed({fake_game("pokered"), fake_game("pokeblue")});
    const std::string a = lib.cartridge_save("pokered"), b = lib.cartridge_save("pokeblue");
    app::SaveSummaries cache;
    cache.set_clock(settled);
    std::atomic<bool> done{false};
    auto session = [&](const std::string& sid, const char* instance) {
        const fs::path working = paths.sessions() / instance / "save.sav";
        std::string e;
        lib.acquire(sid, instance, working);
        for (int h = 1; h <= 25; h++) {
            write_bytes(working, make_sram(kRed, 1, h, 0, 0));
            lib.commit(sid, working, &e);
        }
        lib.release(sid);
    };
    std::thread t1(session, a, "pokered-1"), t2(session, b, "pokeblue-1");
    std::thread done_when([&] {
        t1.join();
        t2.join();
        done = true;
    });
    while (!done) { // the page, asking every frame meanwhile
        (void)cache.save(lib, a);
        (void)cache.save(lib, b);
        std::this_thread::yield();
    }
    done_when.join();
    CHECK(cache.save(lib, a).info.hours == 25);
    CHECK(cache.save(lib, b).info.hours == 25);
}

// A read that failed is not kept: it is tried again at the next revision, or a second later.
inline void test_failed_read_is_tried_again() {
    app::DataPaths paths{fresh_dir("summaries-failed")};
    app::SaveLibrary lib(paths);
    std::string err;
    CHECK(lib.load(&err).empty());
    lib.set_installed({fake_game("pokered")});
    std::string a, b;
    CHECK(lib.create_loose_save("pokered", &a, &err) == app::SaveEdit::Ok);
    CHECK(lib.create_loose_save("pokered", &b, &err) == app::SaveEdit::Ok);
    write_bytes(lib.canonical_path(a), make_sram(kRed, 1, 3, 0, 0));
    write_bytes(lib.canonical_path(b), make_sram(kRed, 1, 4, 0, 0));
    fs::file_time_type now = settled();
    app::SaveSummaries cache;
    cache.set_clock([&] { return now; });
    CHECK(cache.save(lib, a).info.hours == 3); // lists the folder, b with its bytes
    // b emptied behind the listing's back: its read finds nothing (a failed read).
    write_bytes(lib.canonical_path(b), {});
    platform::ReadCount r0 = platform::read_count();
    CHECK(!cache.save(lib, b).valid);
    CHECK(reads_since(r0) == 1);
    write_bytes(lib.canonical_path(b), make_sram(kRed, 1, 5, 0, 0));
    r0 = platform::read_count();
    CHECK(!cache.save(lib, b).valid); // within the second: not tried yet
    CHECK(reads_since(r0) == 0);
    now += std::chrono::milliseconds(1100);
    CHECK(cache.save(lib, b).valid && cache.save(lib, b).info.hours == 5); // tried again
    // Again, and this time the revision moves before the next try.
    write_bytes(lib.canonical_path(b), make_sram(kRed, 1, 7, 0, 0));
    fs::last_write_time(lib.canonical_path(b), fs::last_write_time(lib.canonical_path(b)) + std::chrono::seconds(10));
    bump(lib);
    CHECK(cache.save(lib, a).info.hours == 3); // lists the folder again, b's new stamp in it
    write_bytes(lib.canonical_path(b), {});
    CHECK(!cache.save(lib, b).valid);
    write_bytes(lib.canonical_path(b), make_sram(kRed, 1, 6, 0, 0));
    bump(lib);
    CHECK(cache.save(lib, b).info.hours == 6);
    r0 = platform::read_count();
    now += std::chrono::seconds(5);
    CHECK(cache.save(lib, b).info.hours == 6); // a good read is kept
    CHECK(reads_since(r0) == 0);
}

// A file written within two seconds of its read: an equal stamp is not trusted (a second write in
// the same tick may keep size and time), and the file is read once more after the window.
inline void test_racy_stamp() {
    app::DataPaths paths{fresh_dir("summaries-racy")};
    app::SaveLibrary lib(paths);
    std::string err;
    CHECK(lib.load(&err).empty());
    lib.set_installed({fake_game("pokered")});
    const std::string sid = lib.cartridge_save("pokered");
    const fs::path file = lib.canonical_path(sid);
    write_bytes(file, make_sram(kRed, 1, 7, 0, 0));
    const fs::file_time_type written = fs::last_write_time(file);
    fs::file_time_type now = written + std::chrono::milliseconds(500);
    app::SaveSummaries cache;
    cache.set_clock([&] { return now; });
    platform::ReadCount r0 = platform::read_count();
    CHECK(cache.save(lib, sid).info.hours == 7);
    CHECK(cache.save(lib, sid).info.hours == 7);
    CHECK(reads_since(r0) == 1); // the same revision: kept
    // Rewritten with the same size and time behind the cache's back, then the revision moves: the
    // equal stamp is not trusted.
    write_bytes(file, make_sram(kRed, 1, 8, 0, 0));
    fs::last_write_time(file, written);
    bump(lib);
    CHECK(cache.save(lib, sid).info.hours == 8);
    // Once the window is over: read once more, then kept.
    write_bytes(file, make_sram(kRed, 1, 9, 0, 0));
    fs::last_write_time(file, written);
    now = written + std::chrono::seconds(3);
    r0 = platform::read_count();
    CHECK(cache.save(lib, sid).info.hours == 9);
    CHECK(reads_since(r0) == 1);
    r0 = platform::read_count();
    now += std::chrono::seconds(5);
    bump(lib);
    CHECK(cache.save(lib, sid).info.hours == 9);
    CHECK(reads_since(r0) == 0);
}

// Entries of files that are gone leave the cache when their folder is listed again.
inline void test_gone_files_dropped() {
    app::DataPaths paths{fresh_dir("summaries-gone")};
    app::SaveLibrary lib(paths);
    std::string err;
    CHECK(lib.load(&err).empty());
    lib.set_installed({fake_game("pokered")});
    std::vector<std::string> ids;
    for (int i = 0; i < 4; i++) {
        std::string id;
        CHECK(lib.create_loose_save("pokered", &id, &err) == app::SaveEdit::Ok);
        write_bytes(lib.canonical_path(id), make_sram(kRed, 1, i, 0, 0));
        ids.push_back(id);
    }
    app::SaveSummaries cache;
    cache.set_clock(settled);
    for (const std::string& id : ids) (void)cache.save(lib, id);
    const size_t held = cache.size();
    CHECK(held >= 4);
    fs::path kept;
    CHECK(lib.delete_save(ids[1], &err, &kept) == app::SaveEdit::Ok);
    CHECK(cache.save(lib, ids[0]).info.hours == 0); // the folder listed again
    CHECK(cache.size() == held - 1);
    CHECK(cache.save(lib, ids[2]).info.hours == 2 && cache.save(lib, ids[3]).info.hours == 3);
}

} // namespace save_summaries_tests
