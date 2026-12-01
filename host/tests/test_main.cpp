// Unit tests for the host logic that does not need a window: catalogue
// parsing, save commit and quarantine, the end-of-session save rules, config
// loading, input mapping and pixel conversion.
//
//   host_tests <path to protocol/games.json>
//
// Builds with MSVC (tools/host-build) and with g++/clang on Linux:
//   g++ -std=c++20 -Ihost/src -Iprotocol host/tests/test_main.cpp host/src/app/{Json,Catalogue,Config,InputMap,SaveLibrary,SessionPolicy,Paths}.cpp host/src/platform/{Fs,Log}.cpp -o /tmp/host_tests

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

#include "app/Catalogue.hpp"
#include "app/Config.hpp"
#include "app/InputMap.hpp"
#include "app/Json.hpp"
#include "app/SaveLibrary.hpp"
#include "app/SessionPolicy.hpp"
#include "platform/Fs.hpp"
#include "platform/Log.hpp"
#include "platform/PadBits.hpp"
#include "platform/PixelConvert.hpp"

namespace fs = std::filesystem;
using namespace pv;

static int g_failed = 0, g_checks = 0;
static const char* g_test = "";

#define CHECK(cond)                                                                        \
    do {                                                                                   \
        g_checks++;                                                                        \
        if (!(cond)) {                                                                     \
            g_failed++;                                                                    \
            printf("  FAIL %s:%d [%s] %s\n", __FILE__, __LINE__, g_test, #cond);           \
        }                                                                                  \
    } while (0)

static fs::path g_tmp_root;

static fs::path fresh_dir(const char* name) {
    fs::path d = g_tmp_root / name;
    std::error_code ec;
    fs::remove_all(d, ec);
    fs::create_directories(d);
    return d;
}

static void write_file(const fs::path& p, const std::string& s) {
    fs::create_directories(p.parent_path());
    std::ofstream f(p, std::ios::binary);
    f << s;
}

static std::string games_json_path;

// --- catalogue --------------------------------------------------------------

static void test_games_json() {
    std::string err;
    auto games = app::parse_games_json(platform::read_text(games_json_path), &err);
    CHECK(err.empty());
    CHECK(games.size() == 4);
    if (games.size() == 4) {
        CHECK(games[0].id == "pokered");
        CHECK(games[0].exe == "pokered.exe");
        CHECK(games[0].rom_file == "pokered.gb");
        CHECK(games[0].title == "Pok\xC3\xA9mon Red Version");
        CHECK(games[0].platform == "gb");
        CHECK(games[2].rom_file == "pokeyellow.gbc");
        CHECK(games[3].id == "pokestadium");
        CHECK(games[3].platform == "n64");
    }
    app::parse_games_json("{ not json", &err);
    CHECK(!err.empty());
    auto none = app::parse_games_json("{\"games\": [{\"id\": \"x\"}]}", &err);
    CHECK(none.empty()); // no exe / romFile: dropped
}

static void test_build_info() {
    auto kv = app::parse_build_info(
        "gameId=pokered\r\nengine=https://example/x.git@abc\n\nvcpkg=5f9 msvc=14.44 spoke=ON\n# note\nbuilt=2026\n");
    CHECK(kv["gameId"] == "pokered");
    CHECK(kv["engine"] == "https://example/x.git@abc");
    CHECK(kv["msvc"] == "14.44");
    CHECK(kv["spoke"] == "ON");
    CHECK(kv["built"] == "2026");
    CHECK(kv.count("# note") == 0);
}

static void test_scan() {
    std::string err;
    auto catalog = app::parse_games_json(platform::read_text(games_json_path), &err);
    fs::path root = fresh_dir("install");
    // Red: valid. Blue: no BUILD-INFO. Yellow: wrong gameId. Stadium: absent. Junk: unknown folder.
    for (const char* rom : {"pokered/pokered.gb", "pokeblue/pokeblue.gb", "pokeyellow/pokeyellow.gbc"})
        write_file(root / rom, "ROM");
    write_file(root / "pokered" / "pokered.exe", "MZ");
    write_file(root / "pokered" / "BUILD-INFO.txt", "gameId=pokered\nmsvc=14.44\n");
    write_file(root / "pokeblue" / "pokeblue.exe", "MZ");
    write_file(root / "pokeyellow" / "pokeyellow.exe", "MZ");
    write_file(root / "pokeyellow" / "BUILD-INFO.txt", "gameId=pokered\n");
    write_file(root / "junk" / "BUILD-INFO.txt", "gameId=junk\n");
    auto r = app::scan_install_root(root, catalog);
    CHECK(r.games.size() == 1);
    if (!r.games.empty()) {
        CHECK(r.games[0].game.id == "pokered");
        CHECK(r.games[0].build_info.at("msvc") == "14.44");
        CHECK(r.games[0].exe.filename() == "pokered.exe");
    }
    CHECK(r.skipped.size() == 3);

    // Missing exe with a valid BUILD-INFO is skipped too.
    write_file(root / "pokeblue" / "BUILD-INFO.txt", "gameId=pokeblue\n");
    fs::remove(root / "pokeblue" / "pokeblue.exe");
    r = app::scan_install_root(root, catalog);
    CHECK(r.games.size() == 1);

    // All three valid: catalogue order, whatever the folder order.
    write_file(root / "pokeblue" / "pokeblue.exe", "MZ");
    write_file(root / "pokeyellow" / "BUILD-INFO.txt", "gameId=pokeyellow\n");
    r = app::scan_install_root(root, catalog);
    CHECK(r.games.size() == 3);
    if (r.games.size() == 3) CHECK(r.games[2].rom.filename() == "pokeyellow.gbc");

    // A game whose ROM was not installed next to it is skipped.
    fs::remove(root / "pokeblue" / "pokeblue.gb");
    r = app::scan_install_root(root, catalog);
    CHECK(r.games.size() == 2);
    write_file(root / "pokeblue" / "pokeblue.gb", "ROM");
    r = app::scan_install_root(root, catalog);
    CHECK(r.games.size() == 3);
    if (r.games.size() == 3) {
        CHECK(r.games[0].game.id == "pokered");
        CHECK(r.games[1].game.id == "pokeblue");
        CHECK(r.games[2].game.id == "pokeyellow");
    }

    // Empty and missing roots: no cartridges.
    CHECK(app::scan_install_root(fresh_dir("empty"), catalog).games.empty());
    CHECK(app::scan_install_root(g_tmp_root / "does-not-exist", catalog).games.empty());
}

static void test_cart_label() {
    auto l = app::cart_label("Pok\xC3\xA9mon Yellow Version: Special Pikachu Edition");
    CHECK(l.kicker == "Pok\xC3\xA9mon");
    CHECK(l.name == "Yellow");
    l = app::cart_label("Pok\xC3\xA9mon Red Version");
    CHECK(l.name == "Red");
    CHECK(app::cart_label("Pok\xC3\xA9mon Stadium").name == "Stadium");
}

// --- saves ------------------------------------------------------------------

static app::InstalledGame fake_game(const std::string& id) {
    app::InstalledGame g;
    g.game.id = id;
    g.game.exe = id + ".exe";
    g.game.rom_file = id + ".gb";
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

    // A hand-edited config cannot bind reserved keys.
    write_file(d / "config.json",
               "{\"profileName\":\"Sata\",\"bindings\":{\"keyboard\":{\"a\":112,\"b\":27,\"start\":13}}}");
    CHECK(app::load_config(d / "config.json", &back, &err));
    CHECK(back.bindings.key[(int)app::GbButton::A] == app::kNoBinding);
    CHECK(back.bindings.key[(int)app::GbButton::B] == app::kNoBinding);
    CHECK(back.bindings.key[(int)app::GbButton::Start] == app::vk::Enter);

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
    CHECK(c.game_volume == 80); // 1e300 is not an int: default kept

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
    // Flush ack: only an ack with status 0 allows a commit.
    CHECK(app::flush_allows_commit(true, 0));
    CHECK(!app::flush_allows_commit(true, 1));
    CHECK(!app::flush_allows_commit(true, 0xFFFFFFFFu));
    CHECK(!app::flush_allows_commit(false, 0)); // timed out or abandoned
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

static void test_input_mapping() {
    using app::GbButton;
    namespace pad = platform::pad;
    app::Bindings b = app::default_bindings();
    CHECK(app::keyboard_mask(b, {}) == 0);
    CHECK(app::keyboard_mask(b, {'X'}) == pad::A);
    CHECK(app::keyboard_mask(b, {'Z', app::vk::Enter}) == (pad::B | pad::Start));
    CHECK(app::keyboard_mask(b, {app::vk::Up, app::vk::Left}) == (pad::Up | pad::Left));

    // Reserved keys never reach a game.
    CHECK(app::keyboard_mask(b, {app::vk::F1, app::vk::F2, app::vk::F3, app::vk::F4, app::vk::Escape}) == 0);
    CHECK(app::keyboard_mask(b, {app::vk::Escape, 'X'}) == pad::A);
    // ...not even when forced into the table behind the validator's back.
    b.key[(int)GbButton::Select] = app::vk::F2;
    CHECK(app::keyboard_mask(b, {app::vk::F2}) == 0);
    b = app::default_bindings();

    // Binding rules.
    CHECK(app::try_bind_key(b, GbButton::A, app::vk::F1) == app::BindResult::Reserved);
    CHECK(app::try_bind_key(b, GbButton::A, app::vk::F4) == app::BindResult::Reserved);
    CHECK(app::try_bind_key(b, GbButton::A, app::vk::Escape) == app::BindResult::Reserved);
    CHECK(app::try_bind_key(b, GbButton::A, 'Z') == app::BindResult::Duplicate); // Z is B
    CHECK(app::try_bind_key(b, GbButton::A, 0) == app::BindResult::Invalid);
    CHECK(app::try_bind_key(b, GbButton::A, 'X') == app::BindResult::Ok); // rebinding to itself is fine
    CHECK(app::try_bind_key(b, GbButton::A, 'K') == app::BindResult::Ok);
    CHECK(app::keyboard_mask(b, {'K'}) == pad::A);
    CHECK(app::keyboard_mask(b, {'X'}) == 0);
    CHECK(app::try_bind_key(b, GbButton::B, 'X') == app::BindResult::Ok); // X is free again
    CHECK(app::keyboard_mask(b, {'X'}) == pad::B);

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

    // Masks never leave the Game Boy bits.
    CHECK((app::keyboard_mask(d, {'X', 'Z', app::vk::Enter, app::vk::Backspace, app::vk::Up, app::vk::Down,
                                  app::vk::Left, app::vk::Right}) &
           ~pad::GbMask) == 0);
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

int main(int argc, char** argv) {
    games_json_path = argc > 1 ? argv[1] : "protocol/games.json";
    g_tmp_root = fs::temp_directory_path() / "pokevault-host-tests";
    std::error_code ec;
    fs::remove_all(g_tmp_root, ec);
    fs::create_directories(g_tmp_root);
    platform::log_open(g_tmp_root / "test.log");

    struct T {
        const char* name;
        void (*fn)();
    } tests[] = {
        {"games_json", test_games_json},
        {"build_info", test_build_info},
        {"scan", test_scan},
        {"move_saves", test_move_saves},
        {"cart_label", test_cart_label},
        {"save_commit", test_save_commit},
        {"quarantine", test_quarantine},
        {"stale_lock_after_host_crash", test_stale_lock_after_host_crash},
        {"atomic_write", test_atomic_write},
        {"config", test_config},
        {"config_hand_edited", test_config_hand_edited},
        {"config_broken_moved_aside", test_config_broken_moved_aside},
        {"library_broken_moved_aside", test_library_broken_moved_aside},
        {"session_save_policy", test_session_save_policy},
        {"input_mapping", test_input_mapping},
        {"bgra_to_rgba", test_bgra_to_rgba},
        {"json", test_json},
    };
    for (auto& t : tests) {
        g_test = t.name;
        int before = g_failed;
        t.fn();
        printf("%s %s\n", g_failed == before ? "ok  " : "FAIL", t.name);
    }
    platform::log_close();
    fs::remove_all(g_tmp_root, ec);
    printf("%d checks, %d failed\n", g_checks, g_failed);
    printf("HOST_TESTS_EXIT=%d\n", g_failed ? 1 : 0);
    return g_failed ? 1 : 0;
}
