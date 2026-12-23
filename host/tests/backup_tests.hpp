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
