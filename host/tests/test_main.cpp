// Unit tests for the host logic that does not need a window: catalogue
// parsing, the save library (commit, quarantine, many saves per game,
// backups), Gen 1 save reading, the end-of-session save rules, config
// loading, input mapping, the running-games stage rules and pixel conversion.
//
//   host_tests <path to protocol/games.json> [folder of real Gen 1 .sav files]
//
// The optional folder adds checks against real saves (every *.sav in it must
// be a valid Gen 1 save); none are part of the repository.
//
// Builds with MSVC (tools/host-build) and with g++/clang on Linux:
//   g++ -std=c++20 -Ihost/src -Iprotocol host/tests/test_main.cpp host/src/app/{Json,Catalogue,Config,InputMap,SaveLibrary,Gen1Save,SessionPolicy,Paths,Stage}.cpp host/src/platform/{Fs,Log}.cpp -o /tmp/host_tests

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
#include "app/Gen1Save.hpp"
#include "app/InputMap.hpp"
#include "app/Json.hpp"
#include "app/SaveLibrary.hpp"
#include "app/SessionPolicy.hpp"
#include "app/Stage.hpp"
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
static std::string reference_saves_dir;

// --- catalogue --------------------------------------------------------------

static void test_games_json() {
    std::string err;
    auto games = app::parse_games_json(platform::read_text(games_json_path), &err);
    CHECK(err.empty());
    CHECK(games.size() == 7);
    if (games.size() == 7) {
        CHECK(games[0].id == "pokered");
        CHECK(games[0].exe == "pokered.exe");
        CHECK(games[0].rom_file == "pokered.gb");
        CHECK(games[0].title == "Pok\xC3\xA9mon Red Version");
        CHECK(games[0].platform == "gb");
        CHECK(games[2].rom_file == "pokeyellow.gbc");
        CHECK(games[3].id == "pokegold");
        CHECK(games[3].rom_file == "pokegold.gbc");
        CHECK(games[4].id == "pokesilver");
        CHECK(games[5].id == "pokecrystal");
        CHECK(games[5].exe == "pokecrystal.exe");
        CHECK(games[5].platform == "gb");
        CHECK(games[6].id == "pokestadium");
        CHECK(games[6].platform == "n64");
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
    CHECK(app::cart_label("Pok\xC3\xA9mon Gold Version").name == "Gold");
    CHECK(app::cart_label("Pok\xC3\xA9mon Crystal Version").name == "Crystal");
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

// Gold, Silver and Crystal keep a real-time clock in <save stem>.rtc beside the save.
static void test_rtc_carry() {
    app::DataPaths paths{fresh_dir("data-rtc")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({fake_game("pokegold")});
    std::string sid = lib.cartridge_save("pokegold");
    fs::path canonical = lib.canonical_path(sid);
    CHECK(app::rtc_companion(canonical) == paths.saves() / "pokegold.rtc");
    fs::path working = paths.sessions() / "pokegold-1" / "pokegold.sav";
    fs::path working_rtc = paths.sessions() / "pokegold-1" / "pokegold.rtc";

    // A save without a clock yet: the session starts without one (the game asks to set it).
    write_file(canonical, "SAVE-1");
    write_file(working_rtc, "stale clock");
    CHECK(lib.prepare_working_copy(sid, working, &err));
    CHECK(platform::read_text(working) == "SAVE-1");
    CHECK(!fs::exists(working_rtc));

    // The game wrote save and clock: both are committed.
    write_file(working, "SAVE-2");
    write_file(working_rtc, "CLOCK-2");
    CHECK(lib.commit(sid, working, &err));
    CHECK(platform::read_text(canonical) == "SAVE-2");
    CHECK(platform::read_text(paths.saves() / "pokegold.rtc") == "CLOCK-2");
    CHECK(!fs::exists(paths.saves() / "pokegold.rtc.tmp"));

    // The next session gets both.
    fs::remove(working);
    fs::remove(working_rtc);
    CHECK(lib.prepare_working_copy(sid, working, &err));
    CHECK(platform::read_text(working) == "SAVE-2");
    CHECK(platform::read_text(working_rtc) == "CLOCK-2");

    // A crash quarantines the clock with its save; the canonical pair is untouched.
    write_file(working, "HALF");
    write_file(working_rtc, "CLOCK-HALF");
    fs::path q = lib.quarantine(sid, "pokegold-1", working, &err);
    CHECK(!q.empty());
    CHECK(platform::read_text(q.parent_path() / "pokegold.rtc") == "CLOCK-HALF");
    CHECK(!fs::exists(working_rtc));
    CHECK(platform::read_text(paths.saves() / "pokegold.rtc") == "CLOCK-2");

    // Recovering the set-aside copy brings its clock back with it.
    std::string recovered;
    CHECK(lib.recover_quarantined(q.parent_path(), &recovered, &err) == app::SaveEdit::Ok);
    CHECK(!recovered.empty() && recovered != sid);
    CHECK(platform::read_text(lib.canonical_path(recovered)) == "HALF");
    CHECK(platform::read_text(app::rtc_companion(lib.canonical_path(recovered))) == "CLOCK-HALF");
    CHECK(!fs::exists(q.parent_path()));

    // Moving the saves folder takes each clock along; it does not count as a save.
    fs::path to = g_tmp_root / "moved-saves-rtc";
    std::error_code ec;
    fs::remove_all(to, ec);
    app::SavesMove mv;
    CHECK(lib.move_saves(to, nullptr, &mv, &err));
    CHECK(mv.moved == 2); // pokegold and the recovered save
    CHECK(platform::read_text(to / "pokegold.rtc") == "CLOCK-2");
    CHECK(platform::read_text(to / (recovered + ".rtc")) == "CLOCK-HALF");
    CHECK(!fs::exists(paths.saves() / "pokegold.rtc"));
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
    if (reference_saves_dir.empty()) return;
    std::error_code ec;
    int n = 0;
    CHECK(fs::is_directory(reference_saves_dir, ec));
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

static void test_stage_focus() {
    using namespace app;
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
    // Shell sizes.
    CHECK(shell_width(3) == 580 && shell_height(3) == 712);
    CHECK(shell_width(2) == 387 && shell_height(2) == 475);

    auto fits = [](const std::vector<StageSlot>& s, double w) {
        for (size_t i = 0; i < s.size(); i++) {
            if (s[i].x < 0 || s[i].x + s[i].w > w) return false;
            if (i > 0 && s[i].x < s[i - 1].x + s[i - 1].w) return false; // no overlap
        }
        return true;
    };
    // Two games at 3x in 1920 x 1080: 200 px apart, centred (left 280, 1060).
    auto two = stage_layout(2, 1, 1920, 1080);
    CHECK(two.size() == 2);
    CHECK(two[0].scale == 3 && two[1].scale == 3);
    CHECK(two[0].x == 280 && two[1].x == 1060);
    CHECK(fits(two, 1920));
    // One game is centred.
    auto one = stage_layout(1, 0, 1920, 1080);
    CHECK(one.size() == 1 && one[0].x == 670);
    // Three at 1920 x 1080: the focused one at 3x, left to right in order.
    auto three = stage_layout(3, 2, 1920, 1080);
    CHECK(three[0].scale == 2 && three[1].scale == 2 && three[2].scale == 3);
    CHECK(three[0].x < three[1].x && three[1].x < three[2].x);
    CHECK(fits(three, 1920));
    // Four at 1920 x 1080 fit too.
    auto four = stage_layout(4, 0, 1920, 1080);
    CHECK(four[0].scale == 3 && four[3].scale == 2);
    CHECK(fits(four, 1920));
    // Three games at 2x fit a 1280 px window (1280 x 720).
    auto small = stage_layout(3, 1, 1280, 720);
    CHECK(small[0].scale == 2 && small[1].scale == 2 && small[2].scale == 2);
    CHECK(fits(small, 1280));
    // 1280 px wide but tall: the 3x focused one does not fit beside two at 2x, so it drops to 2x.
    auto narrow = stage_layout(3, 0, 1280, 1000);
    CHECK(narrow[0].scale == 2 && narrow[1].scale == 2 && narrow[2].scale == 2);
    CHECK(fits(narrow, 1280));
    // Four at 2x cannot fit 1280 px: they overlap but stay inside the window.
    auto crowded = stage_layout(4, 0, 1280, 720);
    CHECK(crowded.front().x >= 0 && crowded.back().x + crowded.back().w <= 1280);
    CHECK(stage_layout(0, -1, 1920, 1080).empty());
}

static void test_stage_routing_and_volume() {
    using namespace app;
    const int pad1 = pad_key(ControllerKind::XInput, 0), pad2 = pad_key(ControllerKind::XInput, 1);
    const int gen1 = pad_key(ControllerKind::Generic, 0);
    CHECK(pad1 != pad2 && pad1 != gen1 && pad2 != gen1);
    CHECK(pad_key(ControllerKind::XInput, -1) == -1);

    InputRouting r;
    r.window_active = r.keyboard_to_focus = r.pads_to_games = true;
    r.focus = 1;
    r.keyboard = 0x01;
    r.pads = {{pad1, 0x02}, {pad2, 0x04}};
    r.assigned = {-1, -1};
    r.live = {true, true};
    // No controller chosen: the keyboard and every controller drive the focused handheld only.
    auto out = route_input(r);
    CHECK(out.size() == 2 && out[0] == 0 && out[1] == 0x07);
    // Settings controller chosen: only it joins the keyboard.
    r.settings_pad = pad1;
    out = route_input(r);
    CHECK(out[0] == 0 && out[1] == 0x03);
    // Pad 2 assigned to Red (handheld 0), Blue focused: pad 2 moves Red only, the keyboard Blue.
    r.settings_pad = -1;
    r.assigned = {pad2, -1};
    out = route_input(r);
    CHECK(out[0] == 0x04 && out[1] == 0x03);
    // An assigned Settings controller drives its own handheld only.
    r.settings_pad = pad2;
    out = route_input(r);
    CHECK(out[0] == 0x04 && out[1] == 0x01);
    // Pad unplugged: its assignment is dropped and nothing reaches Red.
    r.settings_pad = -1;
    r.pads = {{pad1, 0x02}};
    r.assigned = {pad2, -1};
    r.assigned = surviving_assignments(r.assigned, {pad1});
    CHECK(r.assigned[0] == -1 && r.assigned[1] == -1);
    CHECK(surviving_assignments({pad2, pad1}, {pad1, pad2}) == std::vector<int>({pad2, pad1}));
    CHECK(surviving_assignments({-1, pad1}, {}) == std::vector<int>({-1, -1}));
    CHECK(surviving_assignments({}, {pad1}).empty());
    out = route_input(r);
    CHECK(out[0] == 0 && out[1] == 0x03);
    // Host UI has the keyboard (menu, tabs): the focused game gets nothing, an assigned pad still plays.
    r.pads = {{pad1, 0x02}, {pad2, 0x04}};
    r.assigned = {pad2, -1};
    r.keyboard_to_focus = false;
    out = route_input(r);
    CHECK(out[0] == 0x04 && out[1] == 0);
    // A dialog is open: nothing at all.
    r.pads_to_games = false;
    out = route_input(r);
    CHECK(out[0] == 0 && out[1] == 0);
    // Window in the background: nothing at all.
    r.keyboard_to_focus = r.pads_to_games = true;
    r.window_active = false;
    out = route_input(r);
    CHECK(out[0] == 0 && out[1] == 0);
    // A handheld powering off receives nothing.
    r.window_active = true;
    r.live = {false, true};
    out = route_input(r);
    CHECK(out[0] == 0 && out[1] == 0x03);
    r.live = {true, false};
    out = route_input(r);
    CHECK(out[0] == 0x04 && out[1] == 0);
    // No focus: only assigned pads play.
    r.live = {true, true};
    r.focus = -1;
    out = route_input(r);
    CHECK(out[0] == 0x04 && out[1] == 0);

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
}

int main(int argc, char** argv) {
    games_json_path = argc > 1 ? argv[1] : "protocol/games.json";
    reference_saves_dir = argc > 2 ? argv[2] : "";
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
        {"rtc_carry", test_rtc_carry},
        {"stale_lock_after_host_crash", test_stale_lock_after_host_crash},
        {"gen1_parser", test_gen1_parser},
        {"gen1_reference_saves", test_gen1_reference_saves},
        {"gen1_known_answer", test_gen1_known_answer},
        {"gen1_charset_and_blank", test_gen1_charset_and_blank},
        {"revision_changes", test_revision_changes},
        {"cartridge_repair_on_load", test_cartridge_repair_on_load},
        {"ids_skip_leftovers_and_sort", test_ids_skip_leftovers_and_sort},
        {"persist_failure_undoes", test_persist_failure_undoes},
        {"set_aside_prefers_sav", test_set_aside_prefers_sav},
        {"save_ids_and_swap", test_save_ids_and_swap},
        {"import_export", test_import_export},
        {"backups", test_backups},
        {"backup_failure_does_not_block", test_backup_failure_does_not_block},
        {"recover_quarantined", test_recover_quarantined},
        {"delete_save", test_delete_save},
        {"old_library_json", test_old_library_json},
        {"move_saves_carries_backups", test_move_saves_carries_backups},
        {"atomic_write", test_atomic_write},
        {"config", test_config},
        {"config_hand_edited", test_config_hand_edited},
        {"config_broken_moved_aside", test_config_broken_moved_aside},
        {"library_broken_moved_aside", test_library_broken_moved_aside},
        {"session_save_policy", test_session_save_policy},
        {"input_mapping", test_input_mapping},
        {"stage_focus", test_stage_focus},
        {"stage_layout", test_stage_layout},
        {"stage_routing_and_volume", test_stage_routing_and_volume},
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
