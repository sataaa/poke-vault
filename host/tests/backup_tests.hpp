// Backups while something fails: a restore that cannot be finished loses no version, neither the save's
// own bytes nor any of its backups, also after the library is opened again; done again it works, and only
// then the oldest backup goes. Synthetic saves only.
// Included by test_main.cpp (make_sram, make_gen2, clock_block, fresh_dir, fake_game come from there).
#pragma once

#ifndef _WIN32
#include <unistd.h>
#endif

namespace backup_tests {

using namespace pv;
using Bytes = std::vector<uint8_t>;

// A save with `n` backups, oldest first in `kept`, named after a time to come, so the next backup's name
// is known whatever the clock says.
struct History {
    app::DataPaths paths;
    std::string game, id;
    std::vector<fs::path> files;
    std::vector<Bytes> kept;

    History(const char* dir, const std::string& game_id, const std::vector<Bytes>& versions, const Bytes& current)
        : paths{fresh_dir(dir)}, game(game_id), kept(versions) {
        app::SaveLibrary lib(paths);
        open(lib);
        id = lib.cartridge_save(game);
        for (size_t i = 0; i < kept.size(); i++) {
            char name[40];
            std::snprintf(name, sizeof name, "29990101-0000%02d.sav", (int)i);
            files.push_back(lib.backups_dir(id) / name);
            write_bytes(files.back(), kept[i]);
        }
        write_bytes(lib.canonical_path(id), current);
        CHECK(lib.list_backups(id).size() == kept.size());
    }
    void open(app::SaveLibrary& lib) const {
        std::string err;
        lib.load(&err);
        CHECK(err.empty());
        lib.set_installed({fake_game(game)});
    }
    fs::path next() const { return files.back().parent_path() / (platform::path_utf8(files.back().stem()) + "-2.sav"); }
};

inline std::vector<Bytes> ten_versions() {
    std::vector<Bytes> out;
    for (int i = 0; i < app::SaveLibrary::kBackupsKept; i++) out.push_back(make_sram(kRed, 0, 0, i, 0));
    return out;
}

// A folder with something in it where the new file is written first: that write fails until it is gone.
struct Blocked {
    fs::path at;
    explicit Blocked(const fs::path& target) : at(target) {
        at += ".tmp";
        write_file(at / "in-the-way", "x");
    }
    void clear() const { fs::remove_all(at); }
};

inline bool all_there(const History& h) {
    for (size_t i = 0; i < h.files.size(); i++) {
        bool ok = false;
        if (platform::read_bytes(h.files[i], &ok) != h.kept[i] || !ok) return false;
    }
    return true;
}
inline bool listed(const app::SaveLibrary& lib, const std::string& id, const fs::path& file) {
    for (const app::BackupInfo& b : lib.list_backups(id))
        if (b.path == file) return true;
    return false;
}

// Ten backups, the oldest picked, and the save's file cannot be replaced.
inline void test_failed_restore_keeps_every_version() {
    const Bytes current = make_sram(kAsh, 0, 9, 9, 9);
    History h("backups-restore-fails", "pokered", ten_versions(), current);
    const Bytes picked = h.kept.front();
    std::string err;
    {
        app::SaveLibrary lib(h.paths);
        h.open(lib);
        const Blocked blocked(lib.canonical_path(h.id));
        for (int again = 0; again < 3; again++) { // tried again, no copy is added and none goes
            err.clear();
            CHECK(lib.restore_backup(h.id, h.files.front(), &err) == app::SaveEdit::WriteFailed);
            CHECK(!err.empty());
            CHECK(platform::read_bytes(lib.canonical_path(h.id)) == current);
            CHECK(all_there(h));
            CHECK(lib.list_backups(h.id).size() == 11);
        }
        blocked.clear();
    }
    // Opened again with eleven: all of them still there and offered, none dropped by the start.
    app::SaveLibrary lib(h.paths);
    h.open(lib);
    CHECK(platform::read_bytes(lib.canonical_path(h.id)) == current);
    CHECK(all_there(h));
    CHECK(lib.list_backups(h.id).size() == 11);
    CHECK(listed(lib, h.id, h.files.front()));
    // The same restore now works, and leaves the usual ten: the replaced save the newest, the oldest gone.
    CHECK(lib.restore_backup(h.id, h.files.front(), &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(h.id)) == picked);
    const auto list = lib.list_backups(h.id);
    CHECK((int)list.size() == app::SaveLibrary::kBackupsKept);
    CHECK(!list.empty() && platform::read_bytes(list.front().path) == current);
    CHECK(!fs::exists(h.files.front()) && fs::exists(h.files[1]));
    // Which can be undone.
    CHECK(!list.empty() && lib.restore_backup(h.id, list.front().path, &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(h.id)) == current);
}

// The current save cannot be backed up: nothing changes at all.
inline void test_failed_backup_changes_nothing() {
    const Bytes current = make_sram(kAsh, 0, 9, 9, 9);
    History h("backups-copy-fails", "pokered", ten_versions(), current);
    app::SaveLibrary lib(h.paths);
    h.open(lib);
    std::string err;
    const Blocked blocked(h.next());
    CHECK(lib.restore_backup(h.id, h.files.front(), &err) == app::SaveEdit::WriteFailed);
    CHECK(!err.empty());
    CHECK(platform::read_bytes(lib.canonical_path(h.id)) == current);
    CHECK(all_there(h) && lib.list_backups(h.id).size() == 10);
    blocked.clear();
    CHECK(lib.restore_backup(h.id, h.files.front(), &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(h.id)) == h.kept.front());
}

// The save equals its newest backup (nothing to add), and a history that is not full.
inline void test_failed_restore_nothing_to_add() {
    std::vector<Bytes> versions = ten_versions();
    std::string err;
    {
        History h("backups-same-newest", "pokered", versions, versions.back());
        app::SaveLibrary lib(h.paths);
        h.open(lib);
        const Blocked blocked(lib.canonical_path(h.id));
        CHECK(lib.restore_backup(h.id, h.files.front(), &err) == app::SaveEdit::WriteFailed);
        CHECK(all_there(h) && lib.list_backups(h.id).size() == 10);
        blocked.clear();
        CHECK(lib.restore_backup(h.id, h.files.front(), &err) == app::SaveEdit::Ok);
        CHECK(platform::read_bytes(lib.canonical_path(h.id)) == versions.front());
        CHECK(all_there(h) && lib.list_backups(h.id).size() == 10); // no version had to go
    }
    versions.resize(3);
    const Bytes current = make_sram(kAsh, 0, 9, 9, 9);
    History h("backups-few", "pokered", versions, current);
    app::SaveLibrary lib(h.paths);
    h.open(lib);
    const Blocked blocked(lib.canonical_path(h.id));
    CHECK(lib.restore_backup(h.id, h.files.front(), &err) == app::SaveEdit::WriteFailed);
    CHECK(all_there(h) && platform::read_bytes(lib.canonical_path(h.id)) == current);
    blocked.clear();
    CHECK(lib.restore_backup(h.id, h.files.front(), &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(h.id)) == versions.front());
    CHECK(all_there(h) && lib.list_backups(h.id).size() == 4);
}

// Only the clock moved since the newest backup: that backup is brought up to date in its place, but not
// before the restore is done.
inline void test_restore_with_only_the_clock_moved() {
    std::vector<Bytes> versions;
    for (int i = 0; i < app::SaveLibrary::kBackupsKept; i++) versions.push_back(make_gen2(false, i) + clock_block(1));
    const Bytes current = make_gen2(false, app::SaveLibrary::kBackupsKept - 1) + clock_block(7);
    CHECK(versions[0] != versions[1] && versions.back() != current);
    History h("backups-clock", "pokegold", versions, current);
    std::string err;
    {
        app::SaveLibrary lib(h.paths);
        h.open(lib);
        const Blocked blocked(lib.canonical_path(h.id));
        CHECK(lib.restore_backup(h.id, h.files.front(), &err) == app::SaveEdit::WriteFailed);
        CHECK(platform::read_bytes(lib.canonical_path(h.id)) == current);
        CHECK(all_there(h)); // the newest too, with the clock it had
        blocked.clear();
    }
    app::SaveLibrary lib(h.paths);
    h.open(lib);
    CHECK(all_there(h));
    CHECK(lib.restore_backup(h.id, h.files.front(), &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(h.id)) == versions.front());
    CHECK((int)lib.list_backups(h.id).size() == app::SaveLibrary::kBackupsKept);

    // Without a failure before it: ten stay, the newest holds the new clock under the name it had.
    History g("backups-clock-ok", "pokegold", versions, current);
    app::SaveLibrary lib2(g.paths);
    g.open(lib2);
    CHECK(lib2.restore_backup(g.id, g.files.front(), &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib2.canonical_path(g.id)) == versions.front());
    CHECK((int)lib2.list_backups(g.id).size() == app::SaveLibrary::kBackupsKept);
    CHECK(platform::read_bytes(g.files.front()) == versions.front() && platform::read_bytes(g.files.back()) == current);
}

// The newest backup cannot be brought up to date after a restore: the restore counts and every version stays.
inline void test_clock_update_fails_after_restore() {
    std::vector<Bytes> versions;
    for (int i = 0; i < app::SaveLibrary::kBackupsKept; i++) versions.push_back(make_gen2(false, i) + clock_block(1));
    const Bytes current = make_gen2(false, app::SaveLibrary::kBackupsKept - 1) + clock_block(7);
    History h("backups-clock-stays", "pokegold", versions, current);
    app::SaveLibrary lib(h.paths);
    h.open(lib);
    std::string err;
    const Blocked blocked(h.files.back());
    CHECK(lib.restore_backup(h.id, h.files.front(), &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(h.id)) == versions.front());
    CHECK(all_there(h));
    CHECK(platform::read_bytes(h.next()) == current);
    blocked.clear();
}

// The extra copy of a restore that failed goes with the next session's backup, as any beyond ten.
inline void test_extra_backup_goes_later() {
    const Bytes current = make_sram(kAsh, 0, 9, 9, 9);
    History h("backups-extra", "pokered", ten_versions(), current);
    app::SaveLibrary lib(h.paths);
    h.open(lib);
    std::string err;
    const Blocked blocked(lib.canonical_path(h.id));
    CHECK(lib.restore_backup(h.id, h.files.front(), &err) == app::SaveEdit::WriteFailed);
    blocked.clear();
    CHECK(lib.list_backups(h.id).size() == 11);
    // The next session's backup is the usual one: ten again, the newest ones.
    write_bytes(lib.canonical_path(h.id), make_sram(kAsh, 0, 8, 8, 8));
    CHECK(lib.backup_before_session(h.id, &err));
    const auto list = lib.list_backups(h.id);
    CHECK((int)list.size() == app::SaveLibrary::kBackupsKept);
    CHECK(!list.empty() && platform::read_bytes(list.front().path) == make_sram(kAsh, 0, 8, 8, 8));
    CHECK(!fs::exists(h.files[0]) && !fs::exists(h.files[1]) && fs::exists(h.files[2]));
}

// --- the one save of a Nintendo 64 game, replaced by an import ---------------

inline Bytes flash(int i) { return Bytes(app::n64::kFlashSize, (uint8_t)(0x20 + i)); }
// Fails every write of library.json, and before that runs `also`.
inline app::MetadataWriter no_metadata(std::function<void()> also = {}) {
    return [also](const fs::path&, const std::string&, std::string* err) {
        if (also) also();
        if (err) *err = "the disk is full";
        return false;
    };
}

inline void test_failed_import_keeps_every_version() {
    std::vector<Bytes> versions;
    for (int i = 0; i < app::SaveLibrary::kBackupsKept; i++) versions.push_back(flash(i));
    const Bytes current = flash(50), wanted = flash(60);
    History h("backups-import", "pokestadium", versions, current);
    const fs::path in = h.paths.root / "in.srm";
    write_bytes(in, app::n64::srm_from_flash(wanted));
    std::string err;
    fs::path backup;
    {
        app::SaveLibrary lib(h.paths);
        h.open(lib);
        const fs::path own = lib.canonical_path(h.id);
        // library.json cannot be written: all as before, the ten backups and no more.
        lib.set_metadata_writer(no_metadata());
        CHECK(lib.import_own_save(h.game, in, {}, &err, &backup) == app::SaveEdit::WriteFailed);
        CHECK(err == "the disk is full" && backup.empty());
        CHECK(platform::read_bytes(own) == current && lib.record(h.id)->imported_from.empty());
        CHECK(all_there(h) && lib.list_backups(h.id).size() == 10);
        // Nor can the save be put back: the bytes it had are in a backup, and the message says where.
        lib.set_metadata_writer(no_metadata([own] { Blocked b(own); }));
        err.clear();
        CHECK(lib.import_own_save(h.game, in, {}, &err, &backup) == app::SaveEdit::NotUndone);
        CHECK(platform::read_bytes(own) == wanted && lib.record(h.id)->imported_from.empty());
        CHECK(all_there(h) && lib.list_backups(h.id).size() == 11);
        CHECK(platform::read_bytes(lib.list_backups(h.id).front().path) == current);
        CHECK(err.find("the disk is full") != std::string::npos);
        CHECK(err.find(platform::path_utf8(lib.list_backups(h.id).front().path.filename())) != std::string::npos);
        Blocked(own).clear();
    }
    // Opened again: still there, and it goes back.
    app::SaveLibrary lib(h.paths);
    h.open(lib);
    CHECK(all_there(h) && lib.list_backups(h.id).size() == 11);
    CHECK(lib.restore_backup(h.id, lib.list_backups(h.id).front().path, &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(h.id)) == current);
    // An import that works: the source's name, its old bytes as the newest of ten.
    CHECK(lib.import_own_save(h.game, in, {}, &err, &backup) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(h.id)) == wanted && lib.record(h.id)->imported_from == "in.srm");
    CHECK((int)lib.list_backups(h.id).size() == app::SaveLibrary::kBackupsKept && platform::read_bytes(backup) == current);
    // Refused while a game has it.
    CHECK(lib.acquire(h.id, "pokestadium-1", h.paths.sessions() / "w.sav"));
    CHECK(lib.import_own_save(h.game, in, {}, &err, &backup) == app::SaveEdit::Locked);
}

// The save already is its newest backup, or there is none yet: the undo that fails takes no backup away
// and never says that all is as before.
inline void test_failed_import_undo_other_cases() {
    const Bytes wanted = flash(60);
    std::string err;
    fs::path backup;
    {
        History h("backups-import-same", "pokestadium", {flash(1), flash(2)}, flash(2));
        const fs::path in = h.paths.root / "in.srm";
        write_bytes(in, app::n64::srm_from_flash(wanted));
        app::SaveLibrary lib(h.paths);
        h.open(lib);
        const fs::path own = lib.canonical_path(h.id);
        lib.set_metadata_writer(no_metadata([own] { Blocked b(own); }));
        CHECK(lib.import_own_save(h.game, in, {}, &err, &backup) == app::SaveEdit::NotUndone);
        CHECK(all_there(h) && lib.list_backups(h.id).size() == 2);
        CHECK(err.find(platform::path_utf8(h.files.back().filename())) != std::string::npos);
    }
    app::DataPaths paths{fresh_dir("backups-import-none")};
    app::SaveLibrary lib(paths);
    lib.load(&err);
    lib.set_installed({fake_game("pokestadium")});
    const fs::path own = lib.canonical_path("pokestadium"), in = paths.root / "in.srm";
    write_bytes(in, app::n64::srm_from_flash(wanted));
    lib.set_metadata_writer(no_metadata());
    CHECK(lib.import_own_save("pokestadium", in, {}, &err, &backup) == app::SaveEdit::WriteFailed);
    CHECK(!fs::exists(own) && err == "the disk is full");
    // The imported file cannot be taken away again: a folder that lost its files' removal.
    std::unique_ptr<HeldFolder> held;
    lib.set_metadata_writer(no_metadata([&] { held = std::make_unique<HeldFolder>(own.parent_path()); }));
    err.clear();
    CHECK(lib.import_own_save("pokestadium", in, {}, &err, &backup) == app::SaveEdit::NotUndone);
    held.reset();
    CHECK(platform::read_bytes(own) == wanted);
    CHECK(err.find("the disk is full") != std::string::npos && err.find(platform::path_utf8(own.filename())) != std::string::npos);
}

// --- deletion ----------------------------------------------------------------

inline void test_failed_delete_keeps_every_version() {
    const Bytes current = make_sram(kAsh, 0, 9, 9, 9);
    History h("backups-delete", "pokered", ten_versions(), current);
    std::string err, other;
    fs::path backup;
    {
        app::SaveLibrary lib(h.paths);
        h.open(lib);
        CHECK(lib.delete_save(h.id, &err, &backup) == app::SaveEdit::InCartridge);
        CHECK(lib.create_save(h.game, &other, &err) == app::SaveEdit::Ok); // another one in the cartridge
        CHECK(lib.acquire(h.id, "pokered-1", h.paths.sessions() / "w.sav"));
        CHECK(lib.delete_save(h.id, &err, &backup) == app::SaveEdit::Locked);
        lib.release(h.id);
        lib.set_metadata_writer(no_metadata());
        for (int again = 0; again < 3; again++) {
            CHECK(lib.delete_save(h.id, &err, &backup) == app::SaveEdit::WriteFailed);
            CHECK(backup.empty());
            CHECK(!lib.record(h.id)->deleted && lib.record(h.id)->deleted_at.empty());
            CHECK(platform::read_bytes(lib.canonical_path(h.id)) == current);
            CHECK(all_there(h));
        }
    }
    app::SaveLibrary lib(h.paths);
    h.open(lib);
    CHECK(!lib.record(h.id)->deleted && platform::read_bytes(lib.canonical_path(h.id)) == current && all_there(h));
    // Stored: ten again, the save's own bytes the newest; and it comes back from it.
    CHECK(lib.delete_save(h.id, &err, &backup) == app::SaveEdit::Ok);
    CHECK((int)lib.list_backups(h.id).size() == app::SaveLibrary::kBackupsKept && platform::read_bytes(backup) == current);
    CHECK(!fs::exists(lib.canonical_path(h.id)));
    CHECK(lib.undelete(h.id, backup, &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(h.id)) == current);
}

// Deleted, but its file cannot be removed: told, never taken for another save, and Undo still works.
inline void test_deleted_file_stays() {
    const Bytes current = make_sram(kAsh, 0, 9, 9, 9);
    History h("backups-delete-file", "pokered", {make_sram(kRed, 0, 0, 1, 0)}, current);
    std::string err, other, third;
    fs::path backup;
    app::SaveLibrary lib(h.paths);
    h.open(lib);
    CHECK(lib.create_save(h.game, &other, &err) == app::SaveEdit::Ok);
    const fs::path file = lib.canonical_path(h.id);
    err.clear();
    std::unique_ptr<HeldFolder> held;
    lib.set_metadata_writer([&](const fs::path& f, const std::string& text, std::string* e) {
        const bool ok = platform::write_text_atomic(f, text, e);
        held = std::make_unique<HeldFolder>(file.parent_path());
        return ok;
    });
    CHECK(lib.delete_save(h.id, &err, &backup) == app::SaveEdit::Ok);
    held.reset();
    lib.set_metadata_writer({});
    CHECK(fs::exists(file) && lib.record(h.id)->deleted);
    CHECK(err.find("pokered.sav") != std::string::npos);
    app::SaveLibrary again(h.paths);
    h.open(again);
    CHECK(again.record(h.id)->deleted);
    CHECK(again.create_save(h.game, &third, &err) == app::SaveEdit::Ok);
    CHECK(third != h.id && again.canonical_path(third) != file && !again.has_save_data(third));
    CHECK(platform::read_bytes(file) == current);
    CHECK(again.undelete(h.id, backup, &err) == app::SaveEdit::Ok);
    CHECK(!again.record(h.id)->deleted && platform::read_bytes(file) == current);
    // Another file at its place is never written over.
    CHECK(again.delete_save(h.id, &err, &backup) == app::SaveEdit::Ok);
    write_file(file, "someone else's");
    CHECK(again.undelete(h.id, backup, &err) == app::SaveEdit::WriteFailed);
    CHECK(platform::read_text(file) == "someone else's" && again.record(h.id)->deleted);
}

#ifndef _WIN32
// The oldest backup cannot be dropped once the restore is done: the restore still counts, nothing is lost.
inline void test_restore_counts_when_the_oldest_stays() {
    const Bytes current = make_sram(kAsh, 0, 9, 9, 9);
    History h("backups-kept-dir", "pokered", ten_versions(), current);
    app::SaveLibrary lib(h.paths);
    h.open(lib);
    std::string err;
    const Blocked blocked(lib.canonical_path(h.id));
    CHECK(lib.restore_backup(h.id, h.files.front(), &err) == app::SaveEdit::WriteFailed); // leaves eleven
    blocked.clear();
    const fs::path dir = lib.backups_dir(h.id);
    fs::permissions(dir, fs::perms::owner_read | fs::perms::owner_exec);
    CHECK(lib.restore_backup(h.id, h.files.front(), &err) == app::SaveEdit::Ok);
    fs::permissions(dir, fs::perms::owner_all);
    CHECK(platform::read_bytes(lib.canonical_path(h.id)) == h.kept.front());
    if (geteuid() != 0) CHECK(all_there(h) && lib.list_backups(h.id).size() == 11); // root removes them all the same
}
#endif

} // namespace backup_tests
