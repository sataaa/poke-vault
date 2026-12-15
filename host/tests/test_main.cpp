// Unit tests for the host logic that does not need a window: catalogue
// parsing, the save library (commit, quarantine, many saves per game,
// backups), Gen 1 and Gen 2 save reading, the Gen 2 clock, the end-of-session save rules, config
// loading, input mapping, the running-games stage rules, the Nintendo 64
// rules (its save, input, ports, TV and starts), the Transfer Pak (its saves stored all or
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
//   host_tests <path to protocol/games.json> [folder of real Gen 1 .sav files] [folder of installed games]
//              [folder holding the pinned runtime archives] [work folder for installing them]
//              [the player's ROMs folder, only read]
//
// The first optional folder adds checks against real saves (every *.sav in it must
// be a valid Gen 1 save). The second one, the app's games folder, checks that the
// pictures of every game installed there can be decoded. Pass "" to leave out
// the first. None of these files are part of the repository.
//
// Builds with MSVC (tools/host-build) and with g++/clang on Linux:
//   g++ -std=c++20 -Ihost/src -Iprotocol host/tests/test_main.cpp host/src/app/{Json,Catalogue,Config,InputMap,SaveLibrary,SessionSaves,TransferPak,Gen1Save,Gen2Save,SessionPolicy,Paths,Stage,LinkBroker,Pokedex,DexPictures,RomScan,RuntimePins,RuntimeInstall,FirewallSetup,RetroArchConfig,Achievements}.cpp host/src/platform/{RetroArchCommands,Fs,Log,Sha256,Sha1,Inflate,Zip,Http,Unpack,Firewall,Dpapi}.cpp -o /tmp/host_tests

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
#include <string>
#include <thread>
#include <vector>

#include "app/Catalogue.hpp"
#include "app/Config.hpp"
#include "app/DexPictures.hpp"
#include "app/N64Stage.hpp"
#include "platform/Sha1.hpp"
#include "app/Gen1Save.hpp"
#include "app/Gen2Save.hpp"
#include "app/InputMap.hpp"
#include "app/Json.hpp"
#include "app/LinkBroker.hpp"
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
static std::string installed_games_dir;

// --- catalogue --------------------------------------------------------------

static void test_games_json() {
    std::string err;
    auto games = app::parse_games_json(platform::read_text(games_json_path), &err);
    CHECK(err.empty());
    CHECK(games.size() == 8);
    if (games.size() == 8) {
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
        CHECK(games[6].core == "mupen64plus_next" && games[0].core == "gambatte");
        CHECK(games[6].transfer_pak_games.size() == 3 && games[6].own_save_size == 0x20000);
        CHECK(games[7].id == "pokestadium2" && games[7].exe.empty() && games[7].platform == "n64");
        CHECK(games[7].transfer_pak_games.size() == 6 && games[7].accepted.size() == 1);
        CHECK(games[7].accepted[0].rom_sha1 == "d8343e69a7dc63b869cf6361d87cde64444281d3");
        for (const auto& g : games) CHECK(!g.accepted.empty() && g.accepted[0].rom_sha1.size() == 40 && g.accepted[0].rom_size > 0);
    }
    app::parse_games_json("{ not json", &err);
    CHECK(!err.empty());
    auto none = app::parse_games_json("{\"games\": [{\"id\": \"x\"}]}", &err);
    CHECK(none.empty()); // no accepted dump: dropped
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
    CHECK(block_from_engine(engine_clock(), &out) && out == clock_block());
    CHECK(engine_from_block(clock_block(), &out) && out == engine_clock());
    // The engine's own cycle count and latch state have no place in the block.
    std::vector<uint8_t> running = engine_clock();
    running[16] = 0x2C;
    running[34] = 1;
    CHECK(block_from_engine(running, &out) && out == clock_block());
    // A time past 2^32 survives.
    std::vector<uint8_t> late = clock_block();
    late[44] = 1;
    CHECK(engine_from_block(late, &out) && out[12] == 1);
    CHECK(block_from_engine(out, &block) && block == late);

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
    CHECK(!engine_from_block({}, &out));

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
    const std::vector<app::SaveUse> uses = {app::SaveUse{sid, working, 0, app::ClockFile::Gambatte}};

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
    CHECK(lib.prepare_working_copy(sid, working, &err, app::ClockFile::Gambatte));
    CHECK(platform::read_bytes(working) == sram && !fs::exists(rtc));
    write_le_file(rtc, now - 42);
    CHECK(lib.commit_all(uses).ok);
    stored = platform::read_bytes(canonical);
    CHECK(stored.size() == 0x8000 + 48 && app::gen2::split(stored, &back, &block) && back == sram);
    CHECK(app::gen2::read_block(block, &c) && c.seconds == 42);

    // The recompiled engine's sessions still get its own form.
    write_bytes(canonical, sram + clock_block());
    CHECK(lib.prepare_working_copy(sid, working, &err));
    CHECK(platform::read_bytes(rtc) == engine_clock());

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
    CHECK(platform::read_bytes(rtc) == engine_clock(9));
    CHECK(!lib.differs_from_canonical(sid, working));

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
    CHECK(platform::read_bytes(s / (second + ".sav")) == gold);
    CHECK(platform::read_text(s / (second + ".rtc")) == "CLOCK");
    CHECK(platform::read_bytes(s / "pokecrystal.sav") == crystal);
    CHECK(platform::read_bytes(s / "pokecrystal.rtc") == bad_magic);
    CHECK(platform::read_bytes(s / "pokesilver.sav") == gold + clock_block());
    CHECK(!fs::exists(s / "pokesilver.rtc"));
    CHECK(platform::read_bytes(s / "pokered.sav") == red);
    CHECK(fs::exists(s / "pokered.rtc"));

    // A leftover .rtc never replaces the clock a save already has.
    write_bytes(s / "pokegold.rtc", engine_clock(30));
    app::SaveLibrary again(paths);
    again.load(&err);
    CHECK(platform::read_bytes(s / "pokegold.sav") == gold + clock_block());
    CHECK(fs::exists(s / "pokegold.rtc"));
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
    // Flush ack: only an ack with status 0 allows a commit.
    CHECK(app::flush_allows_commit(true, 0));
    CHECK(!app::flush_allows_commit(true, 1));
    CHECK(!app::flush_allows_commit(true, 0xFFFFFFFFu));
    CHECK(!app::flush_allows_commit(false, 0)); // timed out or abandoned
    // With cartridges in the Transfer Pak nothing is stored before the game is gone.
    CHECK(app::commits_after_flush(true, 0));
    CHECK(!app::commits_after_flush(false, 0));
    CHECK(!app::commits_after_flush(true, 1));
    CHECK(!app::commits_after_flush(true, 4));
    // Stadium gets longer than it waits itself for the end of a save, and closing the window allows for all of it.
    for (bool closing : {false, true}) {
        const app::OffTimes t = app::off_times(true, closing);
        CHECK(t.flush > app::kStadiumWaits.flush && t.exit > app::kStadiumWaits.exit);
    }
    for (int paks : {0, 4}) {
        const app::OffTimes t = app::off_times(true, true);
        CHECK(app::closing_budget_ms(true, paks) >= t.flush + t.exit + (paks ? 500 : 0));
    }
    CHECK(app::closing_budget_ms(false, 0) == 1800);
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

#include "runtime_tests.hpp"
#include "firewall_tests.hpp"
#include "interaction_tests.hpp"
#include "scroll_tests.hpp"
#include "nav_tests.hpp"
#include "frame_tests.hpp"
#include "retroarch_tests.hpp"
#include "relay_tests.hpp"
#include "achievements_tests.hpp"

static void test_cable_relay() {
    relay_tests::run_rules([](bool ok, int line) {
        CHECK(ok || line < 0);
        if (!ok) printf("    relay_tests.hpp:%d\n", line);
    });
}

static void test_link_relay_sockets() {
#ifndef _WIN32
    relay_tests::run_sockets([](bool ok, int line) {
        CHECK(ok || line < 0);
        if (!ok) printf("    relay_tests.hpp:%d\n", line);
    });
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
    // The pictures fit edge-to-edge at 1280x720, even when the shells overlap.
    const auto crowded = stage_layout(4, 0, 1280, 720);
    std::vector<StageRect> shells, screens;
    constexpr double short_scale = 2.0 / 3.0;
    for (const auto& slot : crowded) {
        const double top = std::round(124 * short_scale);
        const double shell_y = std::round(top + (720 - top - shell_height(slot.scale)) / 2 + 26 * short_scale);
        shells.push_back({slot.x, shell_y, slot.w, shell_height(slot.scale)});
        screens.push_back({std::round(slot.x + 50 * short_scale), std::round(shell_y + 50 * short_scale), 320, 288});
    }
    CHECK(screens.front().x == 0 && screens.back().x + screens.back().w == 1280);
    for (int i = 0; i < 4; ++i) {
        if (i > 0) CHECK(screens[i - 1].x + screens[i - 1].w <= screens[i].x);
        const auto panel = volume_panel(shells[i], screens, i, 1280, 720, short_scale);
        CHECK(panel.w > 0 && panel.h > 0);
        CHECK(panel.x >= 0 && panel.y >= 0 && panel.x + panel.w <= 1280 && panel.y + panel.h <= 720);
        for (const auto& picture : screens) {
            CHECK(panel.x + panel.w <= picture.x || picture.x + picture.w <= panel.x ||
                  panel.y + panel.h <= picture.y || picture.y + picture.h <= panel.y);
        }
    }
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

    // XInput slots: the lowest free one in start order, freed when a handheld closes.
    CHECK(free_controller_slot({}) == 0);
    CHECK(free_controller_slot({0}) == 1);
    CHECK(free_controller_slot({0, 1, 2}) == 3);
    CHECK(free_controller_slot({0, 1, 2, 3}) == -1);
    CHECK(free_controller_slot({0, 2}) == 1);      // the second game stopped: its slot is reused
    CHECK(free_controller_slot({1, 2, 3}) == 0);   // the first stopped
    CHECK(free_controller_slot({-1, 0}) == 1);     // a handheld without a slot holds none
    std::vector<int> slots;
    for (int start = 0; start < 4; ++start) slots.push_back(free_controller_slot(slots));
    CHECK((slots == std::vector<int>{0, 1, 2, 3}));
    slots.erase(slots.begin() + 1);
    slots.push_back(free_controller_slot(slots));
    CHECK((slots == std::vector<int>{0, 2, 3, 1}));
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

static app::dex::Owners owners_of(const app::SaveLibrary& lib) {
    return app::dex::collect_owners(lib, [&](const std::string& id) { return lib.summarize(id); });
}

constexpr uint8_t kRedDot = 1, kBlueDot = 2, kYellowDot = 4, kGoldDot = 8, kSilverDot = 16, kCrystalDot = 32;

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
    CHECK(name(0).empty() && name(252).empty() && name(-1).empty());

    CHECK(dex_size({}) == 151);
    CHECK(dex_size(installed({"pokered", "pokeblue", "pokeyellow", "pokestadium"})) == 151);
    for (const char* id : {"pokegold", "pokesilver", "pokecrystal"}) CHECK(dex_size(installed({"pokered", id})) == 251);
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
    CHECK(o[0] == (kRedDot | kBlueDot) && o[24] == kBlueDot && o[150] == 0);
    CHECK(owned_count(o, 151) == 2);
    CHECK(list_species(o, 151, Filter::All).size() == 151);
    CHECK(list_species(o, 151, Filter::Owned) == (std::vector<int>{1, 25}));
    const auto missing = list_species(o, 151, Filter::Missing);
    CHECK(missing.size() == 149 && missing.front() == 2 && missing.back() == 151);

    // A second Red save adds to the same dot, whichever save is in the cartridge.
    CHECK(lib.create_save("pokered", &id, &err) == app::SaveEdit::Ok);
    write_bytes(lib.canonical_path(id), owning("pokered", {1, 4}));
    o = owners_of(lib);
    CHECK(o[0] == (kRedDot | kBlueDot) && o[3] == kRedDot && owned_count(o, 151) == 3);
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
    CHECK(o[24] == (kGoldDot | kSilverDot) && o[151] == kGoldDot && o[152] == kSilverDot && o[0] == kCrystalDot);
    CHECK(owned_count(o, 251) == 4);

    // Gold, Silver and Crystal are gone, their saves are not.
    app::SaveLibrary later(paths);
    later.load(&err);
    const auto games = installed({"pokered"});
    later.set_installed(games);
    o = owners_of(later);
    CHECK(o[24] == (kGoldDot | kSilverDot) && o[0] == kCrystalDot);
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
        const bool gen1 = game_slot(game) < kFirstGen2Slot;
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
    Owners committed{};
    committed[0] = kRedDot;               // Bulbasaur in the Red save being played
    committed[3] = kBlueDot;              // Charmander in a Blue save
    committed[151] = kGoldDot;            // Chikorita in the Gold save being played
    app::gen1::OwnedSet red_save, gold_save;
    red_save.set(0);
    gold_save.set(151);
    const std::map<std::string, app::gen1::OwnedSet> saved = {{"pokered-1", red_save}, {"pokegold-1", gold_save}};
    app::gen1::OwnedSet red, gold;
    red.set(0);                           // already saved
    red.set(24);                          // Pikachu: caught, not saved yet
    red.set(3);                           // Charmander: Blue has it saved, Red not
    gold.set(151);                        // saved
    gold.set(250);                        // Celebi: not saved yet
    Owners unsaved{};
    unsaved[7] = 0xFF;                    // stale values are cleared
    const Owners merged = merge_live(
        committed, {{"pokered", "pokered-1", red}, {"pokegold", "pokegold-1", gold}, {"pokestadium", "x", red}}, saved, &unsaved);
    CHECK(merged[0] == kRedDot && merged[24] == kRedDot && merged[3] == (kRedDot | kBlueDot));
    CHECK(merged[151] == kGoldDot && merged[250] == kGoldDot);
    CHECK(unsaved[0] == 0 && unsaved[24] == kRedDot && unsaved[3] == kRedDot && unsaved[151] == 0 && unsaved[250] == kGoldDot);
    CHECK(unsaved[7] == 0);
    CHECK(owned_count(merged, 251) == 5 && owned_count(committed, 251) == 3);
    CHECK(list_species(merged, 151, Filter::Owned) == (std::vector<int>{1, 4, 25}));
    // The committed owners are the base: nothing live, nothing changes.
    CHECK(merge_live(committed, {}, saved, &unsaved) == committed && owned_count(unsaved, 251) == 0);
    CHECK(merge_live(committed, {{"pokered", "pokered-1", {}}}, saved, nullptr) == committed);
    // Two running games of the same kind add to one dot.
    app::gen1::OwnedSet other;
    other.set(24);
    CHECK(merge_live(committed, {{"pokered", "pokered-1", red}, {"pokered", "pokered-2", other}}, saved, &unsaved)[24] == kRedDot &&
          unsaved[24] == kRedDot);

    // Unsaved is judged against the save being played: a second Red save owning Pikachu does not hide it.
    Owners both = committed;
    both[24] = kRedDot;
    auto with_other = saved;
    with_other["pokered-2"] = other; // the second Red save owns Pikachu
    merge_live(both, {{"pokered", "pokered-1", red}}, with_other, &unsaved);
    CHECK(unsaved[24] == kRedDot);
    // Once the played save has it, it is saved.
    with_other["pokered-1"] = red;
    merge_live(both, {{"pokered", "pokered-1", red}}, with_other, &unsaved);
    CHECK(owned_count(unsaved, 251) == 0);
    // A save the library does not know (blank, damaged): everything live is unsaved.
    merge_live(committed, {{"pokered", "pokered-9", red}}, saved, &unsaved);
    CHECK(unsaved[0] == kRedDot && unsaved[24] == kRedDot);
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
    Owners unsaved{}, announced{};
    unsaved[24] = kRedDot;
    // Closed: nothing pops, nothing is announced.
    CHECK(catches_to_pop(unsaved, false, &announced).empty() && announced[24] == 0);
    // Opened: Pikachu pops once, not again on the next refresh or the next opening.
    CHECK(catches_to_pop(unsaved, true, &announced) == (std::vector<int>{25}));
    CHECK(catches_to_pop(unsaved, true, &announced).empty());
    CHECK(catches_to_pop(unsaved, false, &announced).empty());
    CHECK(catches_to_pop(unsaved, true, &announced).empty());
    // Another game catching the same species pops it for that game.
    unsaved[24] = kRedDot | kCrystalDot;
    CHECK(catches_to_pop(unsaved, true, &announced) == (std::vector<int>{25}));
    CHECK(catches_to_pop(unsaved, true, &announced).empty());
    // Red saves it (or Red's game ends): forgotten for Red only.
    unsaved[24] = kCrystalDot;
    CHECK(catches_to_pop(unsaved, true, &announced).empty() && announced[24] == kCrystalDot);
    // Caught again in Red later (a new session): pops again.
    unsaved[24] = kRedDot | kCrystalDot;
    unsaved[0] = kBlueDot;
    CHECK(catches_to_pop(unsaved, true, &announced) == (std::vector<int>{1, 25}));
    // Forgotten while closed too.
    unsaved = Owners{};
    CHECK(catches_to_pop(unsaved, false, &announced).empty() && owned_count(announced, 251) == 0);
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
    CHECK(owned_count(o, 251) == 1 && o[6] == kYellowDot);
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
            CHECK(pic.size() <= 16);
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
            CHECK(pic.size() <= 16);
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
            CHECK(!decode_pictures(game, rom, &p, &err));
        }
    std::vector<uint8_t> out;
    for (int round = 0; round < 5000; round++) {
        std::vector<uint8_t> junk(1 + noise() % 200);
        for (uint8_t& b : junk) b = noise();
        decompress_lz3(junk.data(), junk.size(), 4096, &out);
        CHECK(out.size() <= 4096);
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
    for (auto& g : games) g.rom = dir / (g.game.id + ".rom");
    write_bytes(games[0].rom, make_gen1_rom("pokered"));
    write_bytes(games[1].rom, make_gen1_rom("pokeyellow"));
    write_bytes(games[2].rom, make_gen2_rom("pokecrystal"));
    PictureSet s = load_pictures(games);
    CHECK(s.game_id == "pokecrystal" && s.pictures.size() == 251 && s.problems.empty());
    // Crystal's ROM is damaged: Yellow's pictures, and the size stays 251.
    write_file(games[2].rom, "not a ROM");
    s = load_pictures(games);
    CHECK(s.game_id == "pokeyellow" && s.pictures.size() == 151 && s.problems.size() == 1);
    CHECK(dex_size(games) == 251);
    // Crystal's is missing and Yellow's is another game's.
    fs::remove(games[2].rom);
    write_bytes(games[1].rom, make_gen1_rom("pokered"));
    s = load_pictures(games);
    CHECK(s.game_id == "pokered" && s.pictures.size() == 151 && s.problems.size() == 2);
    fs::remove(games[0].rom);
    s = load_pictures(games);
    CHECK(s.game_id.empty() && s.pictures.empty() && s.problems.size() == 3);
}

// The player's own installed games, when their folder is given.
static void test_dex_installed_games() {
    if (installed_games_dir.empty()) return;
    std::string err;
    const auto scan = app::scan_install_root(platform::path_from_utf8(installed_games_dir),
                                             app::parse_games_json(platform::read_text(games_json_path), &err));
    int n = 0;
    for (const auto& g : app::dex::picture_sources(scan.games)) {
        std::vector<app::dex::Picture> p;
        const bool ok = app::dex::decode_pictures(g.game.id, platform::read_bytes(g.rom), &p, &err);
        if (!ok) printf("     %s: %s\n", g.game.id.c_str(), err.c_str());
        CHECK(ok);
        CHECK((int)p.size() == app::dex::dex_size({g}));
        n++;
    }
    printf("     pictures of %d installed game(s) decoded\n", n);
}

// --- link cable

namespace {

// A game's link port that writes down what it was told.
struct FakePort : app::LinkPort {
    struct Event {
        char kind; // 'A'/'B' attached with that role, 'D' detached, 'P' packet
        app::LinkPacket packet{};
    };
    std::mutex mutex;
    std::condition_variable cv;
    std::vector<Event> events;
    bool reachable = true;
    bool blocked = false;   // writes do not return until it is cleared
    int blocked_writers = 0;
    std::atomic<int> wakes{0};

    bool add(char kind, const app::LinkPacket& p = {}) {
        std::unique_lock<std::mutex> lock(mutex);
        blocked_writers++;
        cv.notify_all();
        cv.wait(lock, [&] { return !blocked; });
        blocked_writers--;
        if (!reachable) return false;
        events.push_back({kind, p});
        return true;
    }
    bool attach(int role) override { return add(role == 0 ? 'A' : 'B'); }
    bool detach() override { return add('D'); }
    bool send(const app::LinkPacket& p) override { return add('P', p); }
    void wake() override { wakes++; }

    std::string kinds() {
        std::lock_guard<std::mutex> lock(mutex);
        std::string s;
        for (const Event& e : events) s += e.kind;
        return s;
    }
    void block(bool on) {
        std::lock_guard<std::mutex> lock(mutex);
        blocked = on;
        cv.notify_all();
    }
    void wait_for_blocked_writer() {
        std::unique_lock<std::mutex> lock(mutex);
        cv.wait(lock, [&] { return blocked_writers > 0; });
    }
};

app::LinkPacket numbered(uint8_t from, uint32_t n) {
    app::LinkPacket p{};
    p[0] = 104;
    p[1] = from;
    memcpy(&p[4], &n, 4);
    return p;
}

} // namespace

// The cable waits for the new game, then both are attached, once, before any packet.
static void test_link_plug() {
    using namespace app;
    LinkBroker b;
    auto red = std::make_shared<FakePort>(), blue = std::make_shared<FakePort>();
    b.ready(1, red);
    const uint64_t id = b.connect(1, 2); // Blue (2) is still booting
    CHECK(id != 0);
    CHECK(b.cables().size() == 1 && !b.cables()[0].plugged && b.cables()[0].a == 1 && b.cables()[0].b == 2);
    b.service(1);
    CHECK(red->kinds().empty());
    b.packet(1, numbered(1, 0)); // left over from an earlier cable: goes nowhere
    b.ready(2, blue);
    CHECK(b.cables()[0].plugged);
    CHECK(red->kinds() == "A" && blue->kinds() == "B"); // the side it was started from is A
    b.service(1);
    b.service(2);
    CHECK(red->kinds() == "A" && blue->kinds() == "B");
    // Packets arrive unchanged on the other side only.
    b.packet(1, numbered(1, 7));
    b.packet(2, numbered(2, 8));
    CHECK(red->kinds() == "AP" && blue->kinds() == "BP");
    CHECK(blue->events[1].packet == numbered(1, 7) && red->events[1].packet == numbered(2, 8));
    // One cable per game.
    auto yellow = std::make_shared<FakePort>();
    b.ready(3, yellow);
    CHECK(b.connect(1, 3) == 0 && b.connect(3, 2) == 0 && b.connect(3, 3) == 0);
    CHECK(b.cables().size() == 1);

    // Two games that already run: plugged in by their workers, which are woken.
    auto red2 = std::make_shared<FakePort>();
    b.ready(4, red2);
    CHECK(b.connect(4, 3) != 0);
    CHECK(red2->wakes == 1 && yellow->wakes == 1 && red2->kinds().empty());
    b.service(3);
    CHECK(red2->kinds() == "A" && yellow->kinds() == "B"); // two cables with four games
    CHECK(b.cables().size() == 2 && b.cables()[1].plugged);
    b.packet(4, numbered(4, 1));
    CHECK(yellow->kinds() == "BP" && red->kinds() == "AP");
}

static void test_link_unplug() {
    using namespace app;
    LinkBroker b;
    auto red = std::make_shared<FakePort>(), blue = std::make_shared<FakePort>();
    b.ready(1, red);
    b.ready(2, blue);
    const uint64_t first = b.connect(1, 2);
    b.service(1);
    b.unplug(first);
    CHECK(b.cables().empty()); // gone for the player at once
    CHECK(red->wakes >= 2 && blue->wakes >= 2);
    // Plugged in again before either worker looked: the old cable is out on both
    // sides before the new one goes in, and the games see both.
    const uint64_t second = b.connect(2, 1);
    CHECK(second != 0 && second != first);
    b.service(2);
    CHECK(red->kinds() == "ADB" && blue->kinds() == "BDA");
    b.packet(1, numbered(1, 1));
    CHECK(blue->kinds() == "BDAP");
    b.unplug(second);
    b.unplug(second);
    b.service(1);
    b.service(2);
    CHECK(red->kinds() == "ADBD" && blue->kinds() == "BDAPD");
    b.packet(1, numbered(1, 2)); // too late: not delivered
    CHECK(blue->kinds() == "BDAPD");

    // A cable that was pulled before the second game ran never reaches a game.
    auto yellow = std::make_shared<FakePort>();
    const uint64_t third = b.connect(1, 3);
    b.unplug(third);
    b.ready(3, yellow);
    b.service(1);
    CHECK(yellow->kinds().empty() && red->kinds() == "ADBD");
}

// A game that turns off, crashes or never boots takes its cable with it.
static void test_link_game_gone() {
    using namespace app;
    LinkBroker b;
    auto red = std::make_shared<FakePort>(), blue = std::make_shared<FakePort>();
    b.ready(1, red);
    b.connect(1, 2);
    b.gone(2); // failed to boot
    CHECK(b.cables().empty() && red->kinds().empty());
    CHECK(b.connect(1, 2) == 0); // and cannot get a cable any more

    b.ready(3, blue);
    b.connect(1, 3);
    b.service(1);
    blue->reachable = false; // its process died
    b.gone(3);
    CHECK(b.cables().empty() && red->kinds() == "AD");

    // A packet that cannot be delivered ends the link on both sides.
    auto yellow = std::make_shared<FakePort>();
    b.ready(4, yellow);
    b.connect(1, 4);
    b.service(4);
    yellow->reachable = false;
    b.packet(1, numbered(1, 1));
    CHECK(b.cables().empty() && red->kinds() == "ADAD");

    // So does a game that cannot be told about the cable.
    auto blue2 = std::make_shared<FakePort>();
    blue2->reachable = false;
    b.ready(5, blue2);
    b.connect(1, 5);
    b.service(1);
    CHECK(b.cables().empty() && red->kinds() == "ADADAD");
    b.gone(1);
    CHECK(red->kinds() == "ADADAD");
}

// Both games send at full speed from their own threads while the cable is pulled
// and replugged: between an attach and the next detach each side gets an unbroken
// run of the other one's packets.
static void test_link_threads() {
    using namespace app;
    LinkBroker b;
    std::shared_ptr<FakePort> port[2] = {std::make_shared<FakePort>(), std::make_shared<FakePort>()};
    b.ready(0, port[0]);
    b.ready(1, port[1]);
    std::atomic<bool> stop{false};
    std::vector<std::thread> threads;
    for (int side = 0; side < 2; side++) {
        threads.emplace_back([&, side] {
            for (uint32_t n = 0; !stop; n++) b.packet((uint64_t)side, numbered((uint8_t)side, n));
        });
        threads.emplace_back([&, side] {
            while (!stop) b.service((uint64_t)side);
        });
    }
    int rounds = 0;
    for (; rounds < 60; rounds++) {
        uint64_t id = 0;
        while ((id = b.connect((uint64_t)(rounds % 2), (uint64_t)(1 - rounds % 2))) == 0) std::this_thread::yield();
        while (b.cables().empty() || !b.cables()[0].plugged) std::this_thread::yield();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        b.unplug(id);
        CHECK(b.cables().empty());
    }
    stop = true;
    for (auto& t : threads) t.join();
    b.gone(0);
    b.gone(1);
    for (int side = 0; side < 2; side++) {
        bool plugged = false, fresh = false, order = true, states = true;
        int attaches = 0, detaches = 0, packets = 0;
        uint32_t last = 0;
        for (const auto& e : port[side]->events) {
            if (e.kind == 'P') {
                uint32_t n;
                memcpy(&n, &e.packet[4], 4);
                states = states && plugged && e.packet[1] == 1 - side;
                order = order && (fresh || n == last + 1);
                last = n;
                fresh = false;
                packets++;
            } else {
                states = states && plugged == (e.kind == 'D');
                plugged = e.kind != 'D';
                fresh = true;
                (e.kind == 'D' ? detaches : attaches)++;
            }
        }
        CHECK(states);
        CHECK(order);
        CHECK(packets > 0);
        CHECK(attaches == rounds && detaches == rounds);
    }
}

// A game that does not read its pipe holds up its own link only: what the UI calls returns at once.
static void test_link_blocked_game() {
    using namespace app;
    LinkBroker b;
    auto red = std::make_shared<FakePort>(), blue = std::make_shared<FakePort>();
    auto yellow = std::make_shared<FakePort>(), red2 = std::make_shared<FakePort>();
    b.ready(1, red);
    b.ready(2, blue);
    b.ready(3, yellow);
    b.ready(4, red2);
    const uint64_t id = b.connect(1, 2);
    b.service(1);
    blue->block(true);
    std::thread reader([&] { b.packet(1, numbered(1, 1)); }); // stuck in the write to Blue
    blue->wait_for_blocked_writer();
    const auto begin = std::chrono::steady_clock::now();
    CHECK(b.cables().size() == 1);
    b.unplug(id);
    CHECK(b.cables().empty());
    const uint64_t other = b.connect(3, 4);
    CHECK(other != 0);
    b.service(1); // a worker does not wait for the stuck write either
    b.service(3);
    CHECK(yellow->kinds() == "A" && red2->kinds() == "B");
    CHECK(std::chrono::steady_clock::now() - begin < std::chrono::milliseconds(500));
    blue->block(false);
    reader.join();
    b.service(1);
    CHECK(red->kinds() == "AD" && blue->kinds() == "BPD"); // nothing was lost, then the cable came out
}

static void test_link_rules() {
    using namespace app;
    CHECK(has_link_cable("pokered") && has_link_cable("pokeblue") && has_link_cable("pokeyellow"));
    CHECK(!has_link_cable("pokegold") && !has_link_cable("pokesilver") && !has_link_cable("pokecrystal"));
    const LinkGame red{1, "pokered", true}, blue{2, "pokeblue", true}, yellow{3, "pokeyellow", true},
        gold{4, "pokegold", true}, off{5, "pokeblue", false};
    const std::vector<Cable> none, red_blue = {{1, 1, 2, true}}, waiting = {{1, 1, 2, false}};
    CHECK(start_connected_refusal("pokeblue", &red, none, false) == LinkRefusal::None);
    CHECK(start_connected_refusal("pokeblue", &red, none, true) == LinkRefusal::Cap);
    CHECK(start_connected_refusal("pokeyellow", &red, red_blue, false) == LinkRefusal::FocusHasCable);
    CHECK(start_connected_refusal("pokeyellow", &blue, waiting, false) == LinkRefusal::FocusHasCable);
    CHECK(start_connected_refusal("pokeyellow", &gold, none, false) == LinkRefusal::FocusNotLinkable);
    CHECK(start_connected_refusal("pokeyellow", &off, none, false) == LinkRefusal::FocusNotLinkable);
    CHECK(start_connected_refusal("pokeyellow", nullptr, none, false) == LinkRefusal::FocusNotLinkable);
    CHECK(start_connected_refusal("pokecrystal", &red, none, false) == LinkRefusal::NotLinkable);

    using Ids = std::vector<uint64_t>;
    CHECK(link_partners({red, blue}, none, 1) == Ids{2});
    CHECK((link_partners({red, gold, yellow, blue}, none, 1) == Ids{3, 2}));
    CHECK(link_partners({red, blue, yellow}, red_blue, 1).empty()); // it has a cable
    CHECK(link_partners({red, blue, yellow}, red_blue, 3).empty()); // everyone else has one
    CHECK(link_partners({red, gold, off}, none, 1).empty());
    CHECK(link_partners({red, gold}, none, 4).empty());
    CHECK(link_partners({red}, none, 9).empty());
    // The game runtime: Gen 1 and Gen 2 in any pair, only with another game in the runtime.
    const LinkGame rt_red{11, "pokered", true, true}, rt_gold{12, "pokegold", true, true},
        rt_crystal{13, "pokecrystal", true, true}, rt_off{14, "pokesilver", false, true};
    CHECK((link_partners({rt_red, rt_gold, rt_crystal, red}, none, 11) == Ids{12, 13}));
    CHECK((link_partners({rt_red, rt_gold, rt_off}, none, 12) == Ids{11}));
    CHECK(link_partners({red, rt_gold}, none, 1).empty());
    CHECK(start_connected_refusal("pokecrystal", &rt_gold, none, false, true) == LinkRefusal::None);
    CHECK(start_connected_refusal("pokered", &rt_gold, none, false, true) == LinkRefusal::None);
    CHECK(start_connected_refusal("pokered", &red, none, false, true) == LinkRefusal::FocusNotLinkable);
    CHECK(start_connected_refusal("pokeblue", &rt_red, none, false, false) == LinkRefusal::FocusNotLinkable);
    CHECK(start_connected_refusal("pokestadium", &rt_red, none, false, true) == LinkRefusal::NotLinkable);
    CHECK(start_connected_refusal("pokesilver", &rt_off, none, false, true) == LinkRefusal::FocusNotLinkable);
    CHECK(cable_of(red_blue, 2) == &red_blue[0] && cable_of(red_blue, 3) == nullptr);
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

    // It opens the menu of the handheld that controller plays.
    const int pad1 = pad_key(ControllerKind::XInput, 0), pad2 = pad_key(ControllerKind::XInput, 1);
    InputRouting r;
    r.window_active = r.keyboard_to_focus = r.pads_to_games = true;
    r.focus = 0;
    r.assigned = {-1, pad2, -1};
    r.live = {true, true, false};
    CHECK(pad_target(r, pad1) == 0);
    CHECK(pad_target(r, pad2) == 1);
    CHECK(pad_target(r, -1) == -1);
    r.settings_pad = pad2;
    CHECK(pad_target(r, pad1) == -1); // another controller was chosen in Settings
    r.settings_pad = -1;
    r.focus = 2;
    CHECK(pad_target(r, pad1) == -1); // powering off
    r.live[1] = false;
    CHECK(pad_target(r, pad2) == -1);

    // With that menu open, neither the keyboard nor that controller reaches a game; others do.
    r.focus = 0;
    r.live = {true, true, true};
    r.keyboard = gb_button_bit(GbButton::Start);
    r.pads = {{pad1, gb_button_bit(GbButton::A)}, {pad2, gb_button_bit(GbButton::Up)}};
    auto out = route_input(r);
    CHECK(out[0] == (gb_button_bit(GbButton::Start) | gb_button_bit(GbButton::A)) && out[1] == gb_button_bit(GbButton::Up));
    r.menu_pad = pad1;
    out = route_input(r);
    CHECK(out[0] == 0 && out[1] == gb_button_bit(GbButton::Up));
    r.menu_pad = pad2;
    out = route_input(r);
    CHECK(out[0] == gb_button_bit(GbButton::A) && out[1] == 0);

    // A button held while the menu closes stays hidden until it is released.
    uint32_t hidden = gb_button_bit(GbButton::A);
    CHECK(without_hidden(hidden, gb_button_bit(GbButton::A) | gb_button_bit(GbButton::Up)) == gb_button_bit(GbButton::Up));
    CHECK(without_hidden(hidden, gb_button_bit(GbButton::Up)) == gb_button_bit(GbButton::Up));
    CHECK(hidden == 0);
    CHECK(without_hidden(hidden, gb_button_bit(GbButton::A)) == gb_button_bit(GbButton::A));
}

static void test_stage_cable_shape() {
    using namespace app;
    auto near = [](double a, double b) { return std::abs(a - b) < 0.01; };
    // The ports that face each other, at each shell's own scale, whichever side it started from.
    CableEnds e = cable_ends(100, 200, 3, 900, 200, 3);
    CHECK(e.a_is_left && near(e.a.x, 679) && near(e.a.y, 330) && near(e.b.x, 901) && near(e.b.y, 330));
    e = cable_ends(900, 260, 2, 100, 200, 3);
    CHECK(!e.a_is_left && near(e.a.x, 900 + 2.0 / 3) && near(e.a.y, 260 + 260.0 / 3) && near(e.b.x, 679) && near(e.b.y, 330));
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

static void test_n64_input() {
    using app::GbButton;
    namespace pad = platform::pad;
    app::Bindings b = app::default_bindings();

    // Keyboard: the player's own buttons, with Select as Z, and the fixed additions.
    auto keys = [&](std::vector<int> held) { return app::n64_keyboard(b, held); };
    CHECK(keys({}).plugged && keys({}).buttons == 0 && keys({}).x == 0 && keys({}).y == 0);
    CHECK(keys({'X'}).buttons == pad::A);
    CHECK(keys({'Z', app::vk::Enter}).buttons == (pad::B | pad::Start));
    CHECK(keys({app::vk::Backspace}).buttons == pad::Z);
    CHECK(keys({app::vk::LeftShift}).buttons == pad::Z);
    CHECK(keys({app::vk::Up, app::vk::Left}).buttons == (pad::Up | pad::Left));
    CHECK(keys({'Q', 'E'}).buttons == (pad::L | pad::R));
    CHECK(keys({'I', 'J', 'K', 'L'}).buttons == (pad::CUp | pad::CLeft | pad::CDown | pad::CRight));
    CHECK(keys({'W'}).y == 80 && keys({'W'}).x == 0);
    CHECK(keys({'S'}).y == -80);
    CHECK(keys({'A'}).x == -80);
    CHECK(keys({'D'}).x == 80);
    CHECK(keys({'A', 'D'}).x == 0);
    CHECK(keys({'W', 'D'}).x == 57 && keys({'W', 'D'}).y == 57); // on the circle, not in the corner
    // A key the player gave to a Game Boy button keeps that meaning.
    CHECK(app::try_bind_key(b, GbButton::A, 'W') == app::BindResult::Ok);
    CHECK(app::try_bind_key(b, GbButton::B, 'Q') == app::BindResult::Ok);
    CHECK(keys({'W'}).buttons == pad::A && keys({'W'}).y == 0);
    CHECK(keys({'Q'}).buttons == pad::B);
    b = app::default_bindings();

    // Xbox-style controller.
    using app::ControllerKind;
    auto xinput = [&](const app::ControllerState& c) { return app::n64_controller(b, ControllerKind::XInput, c); };
    app::ControllerState c;
    c.held = {app::xi::B, app::xi::LShoulder, app::xi::DpadDown};
    CHECK(xinput(c).buttons == (pad::A | pad::L | pad::Down));
    c.held = {app::xi::RShoulder};
    CHECK(xinput(c).buttons == pad::R);
    c = {};
    c.left_trigger = 1;
    CHECK(xinput(c).buttons == pad::Z);
    c = {};
    c.right_trigger = 1;
    CHECK(xinput(c).buttons == pad::Z);
    c = {};
    c.right_x = 0.9;
    c.right_y = -0.9; // right and up
    CHECK(xinput(c).buttons == (pad::CRight | pad::CUp));
    c = {};
    c.left_x = -1; // the stick is no D-pad here
    CHECK(xinput(c).buttons == 0 && xinput(c).x == -80 && xinput(c).y == 0);
    c = {};
    c.left_y = -1;
    CHECK(xinput(c).y == 80); // up is positive on a Nintendo 64
    // A bumper the player gave to a Game Boy button keeps that meaning.
    app::Bindings bumper = b;
    CHECK(app::try_bind_pad(bumper, ControllerKind::XInput, GbButton::Select, app::xi::LShoulder) ==
          app::BindResult::Ok);
    c = {};
    c.held = {app::xi::LShoulder};
    CHECK(app::n64_controller(bumper, ControllerKind::XInput, c).buttons == pad::Z);

    // Dead zone: a circle of 15 %, then evenly up to 80, and never past the circle.
    c = {};
    c.left_x = 0.15;
    CHECK(xinput(c).x == 0);
    c.left_x = 0.1;
    c.left_y = 0.1;
    CHECK(xinput(c).x == 0 && xinput(c).y == 0);
    c = {};
    c.left_x = 0.17;
    CHECK(xinput(c).x > 0 && xinput(c).x <= 3);
    c.left_x = 0.575; // halfway between the dead zone and the edge
    CHECK(xinput(c).x == 40);
    c.left_x = 1;
    c.left_y = 1;
    CHECK(xinput(c).x == 57 && xinput(c).y == -57);

    // Other controllers: the bound buttons, the hat and the first stick only.
    c = {};
    c.held = {1, 4, 5}; // button 1 is A, 4 and 5 are bound to nothing
    c.hat = pad::Up;
    c.left_x = 1;
    c.right_x = 1;
    c.left_trigger = 1;
    const pad::Port generic = app::n64_controller(b, ControllerKind::Generic, c);
    CHECK(generic.buttons == (pad::A | pad::Up));
    CHECK(generic.x == 80);

    // The keyboard and a controller share port 1.
    pad::Port one = keys({'X'}), two = keys({'Z', 'D'});
    CHECK(app::n64_merge(one, two).buttons == (pad::A | pad::B));
    CHECK(app::n64_merge(one, two).x == 80);
    CHECK(app::n64_merge(keys({'A'}), two).x == -80);

    // What is still held from a menu stays out of the game until it is released.
    c = {};
    c.held = {app::xi::B, app::xi::LShoulder, app::xi::Start};
    c.left_x = 1;
    c.right_trigger = 1;
    pad::Port hidden = xinput(c), shown = app::n64_without_hidden(hidden, xinput(c));
    CHECK(shown.buttons == 0 && shown.x == 0 && shown.plugged);
    c.held = {app::xi::B, app::xi::A}; // B (the game's A) still down, A pressed since
    shown = app::n64_without_hidden(hidden, xinput(c));
    CHECK(shown.buttons == pad::B && shown.x == 0);
    c = {};
    CHECK(app::n64_without_hidden(hidden, xinput(c)) == xinput(c));
    c.held = {app::xi::B, app::xi::LShoulder};
    c.left_x = -1;
    shown = app::n64_without_hidden(hidden, xinput(c));
    CHECK(shown.buttons == (pad::A | pad::L) && shown.x == -80);

    // Shift chosen in Settings is not Z as well.
    app::Bindings shift = b;
    shift.key[0] = app::vk::Shift;
    CHECK(app::n64_keyboard(shift, {app::vk::Shift, app::vk::LeftShift}).buttons == pad::A);

    // The message carries the port, the stick and whether the port is in use.
    pad::Port sent;
    sent.plugged = true;
    sent.buttons = pad::CUp;
    sent.x = 12;
    sent.y = -34;
    const PvPad m = pad::message(2, sent);
    CHECK(m.buttons == PV_PAD_C_UP && m.axis_x == 12 && m.axis_y == -34 && m.port == 2 && m.flags == 0);
    CHECK(pad::message(3, pad::Port{}).flags == PV_PAD_UNPLUGGED && pad::message(3, pad::Port{}).port == 3);
}

static void test_port_assignment() {
    namespace pad = platform::pad;
    using app::ControllerKind;
    auto key = [](int i) { return app::pad_key(ControllerKind::XInput, i); };
    const int generic = app::pad_key(ControllerKind::Generic, 0);
    const app::PortPads none{-1, -1, -1, -1};

    // 0 to 5 controllers, all there from the start, none chosen in Settings.
    CHECK(app::assign_ports(none, {}, -1) == none);
    CHECK((app::assign_ports(none, {key(0)}, -1) == app::PortPads{key(0), -1, -1, -1}));
    CHECK((app::assign_ports(none, {key(0), key(1)}, -1) == app::PortPads{key(0), key(1), -1, -1}));
    CHECK((app::assign_ports(none, {key(0), key(1), key(2)}, -1) == app::PortPads{key(0), key(1), key(2), -1}));
    CHECK((app::assign_ports(none, {key(0), key(1), key(2), key(3)}, -1) ==
           app::PortPads{key(0), key(1), key(2), key(3)}));
    CHECK((app::assign_ports(none, {key(0), key(1), key(2), key(3), generic}, -1) ==
           app::PortPads{key(0), key(1), key(2), key(3)})); // the fifth one plays nothing

    // The controller chosen in Settings has port 1, even when it comes last or fifth.
    CHECK((app::assign_ports(none, {key(0), key(1)}, key(1)) == app::PortPads{key(1), key(0), -1, -1}));
    CHECK((app::assign_ports(none, {key(0), key(1), key(2), key(3), generic}, generic) ==
           app::PortPads{generic, key(0), key(1), key(2)}));
    app::PortPads p = app::assign_ports(none, {key(0)}, generic); // not connected yet
    CHECK((p == app::PortPads{key(0), -1, -1, -1}));
    p = app::assign_ports(p, {key(0), generic}, generic);
    CHECK((p == app::PortPads{generic, key(0), -1, -1}));

    // Connection order, not number order; the others stay where they are when one goes.
    p = app::assign_ports(none, {key(2)}, -1);
    p = app::assign_ports(p, {key(0), key(2)}, -1);
    p = app::assign_ports(p, {key(0), key(1), key(2)}, -1);
    CHECK((p == app::PortPads{key(2), key(0), key(1), -1}));
    p = app::assign_ports(p, {key(1), key(2)}, -1);
    CHECK((p == app::PortPads{key(2), -1, key(1), -1}));
    p = app::assign_ports(p, {key(1), key(2), key(3)}, -1);
    CHECK((p == app::PortPads{key(2), key(3), key(1), -1}));

    // What the game sees.
    app::PortRouting r;
    r.window_active = r.keyboard = r.pads = true;
    r.keys = app::n64_keyboard(app::default_bindings(), {'X', 'W'});
    r.ports = app::PortPads{key(0), key(1), -1, -1};
    pad::Port held;
    held.plugged = true;
    held.buttons = pad::B;
    held.x = -80;
    r.controllers = {{key(0), held}, {key(1), held}, {key(2), held}};
    pad::Ports out = app::route_ports(r);
    CHECK(out[0].plugged && out[0].buttons == (pad::A | pad::B));
    CHECK(out[1] == held);
    CHECK(!out[2].plugged && !out[3].plugged);
    CHECK(out[2] == pad::Port{} && out[3] == pad::Port{});

    // Unplugging releases everything that controller held. Port 1 stays plugged in.
    app::PortRouting gone = r;
    gone.ports = app::assign_ports(r.ports, {}, -1);
    gone.controllers.clear();
    gone.keyboard = false;
    out = app::route_ports(gone);
    CHECK(out == pad::initial_ports());
    CHECK(out[0].plugged && out[0].buttons == 0 && out[0].x == 0);
    CHECK(!out[1].plugged && out[1].buttons == 0 && out[1].x == 0);

    // Window in the background, or a dialog or the Pokédex over the stage: nothing held, still plugged in.
    for (int background = 0; background < 2; background++) {
        app::PortRouting quiet = r;
        if (background)
            quiet.window_active = false;
        else
            quiet.keyboard = quiet.pads = false;
        out = app::route_ports(quiet);
        for (int i = 0; i < pad::kPorts; i++) {
            CHECK(out[i].plugged == (i < 2));
            CHECK(out[i].buttons == 0 && out[i].x == 0 && out[i].y == 0);
        }
    }
    // The controller that has the menu open plays nothing meanwhile, and neither does the keyboard.
    app::PortRouting menu = r;
    menu.menu_pad = key(0);
    out = app::route_ports(menu);
    CHECK(out[0].plugged && out[0].buttons == 0 && out[1] == held);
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
    app::PendingStart p;
    CHECK(!p.waiting() && p.take(0) == -1);
    p.set(6);
    CHECK(p.waiting());
    CHECK(p.take(2) == -1);
    p.game_ended(true);
    CHECK(p.take(1) == -1);
    p.game_ended(true);
    CHECK(p.take(0) == 6);
    CHECK(!p.waiting() && p.take(0) == -1); // only once
    // ...but not when one of them ended other than cleanly, whichever it was.
    for (int bad = 0; bad < 2; bad++) {
        p.set(6);
        p.game_ended(bad != 0);
        p.game_ended(bad == 0);
        CHECK(!p.waiting());
        CHECK(p.take(0) == -1);
    }
    p.set(0);
    p.cancel();
    CHECK(p.take(0) == -1);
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

static void test_pak_offered() {
    using app::pak::CartState;
    app::DataPaths paths{fresh_dir("pak-offered")};
    app::SaveLibrary lib(paths);
    std::string err, red2, blue2, red3;
    lib.load(&err);
    app::InstalledGame gold = fake_game("pokegold");
    std::vector<app::InstalledGame> games = {fake_game("pokeyellow"), gold, fake_game("pokered"), fake_game("pokeblue"), fake_game("pokestadium")};
    for (auto& g : games) g.rom = fs::path("roms") / g.game.rom_file;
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

    // --pak
    std::vector<app::PakCart> paks;
    CHECK(app::pak::carts_for({"-", red2}, lib, games, &paks, &err));
    CHECK(paks.size() == 1);
    if (paks.size() == 1) CHECK(paks[0].port == 2 && paks[0].save_id == red2 && paks[0].game_id == "pokered" && paks[0].rom == fs::path("roms") / "pokered.gb");
    CHECK(app::pak::carts_for({}, lib, games, &paks, &err) && paks.empty());
    for (const std::vector<std::string>& bad :
         {std::vector<std::string>{red2, red2}, {"pokegold"}, {"pokeyellow"}, {"pokestadium"}, {"nope"}, {"", "", "", "", red2}})
        CHECK(!app::pak::carts_for(bad, lib, games, &paks, &err));
    CHECK(!app::pak::carts_for({"-", "-", "-", "-", "-"}, lib, games, &paks, &err)); // five ports, even empty
    // The game runtime: one cartridge, in port 1, of a known dump in the ROMs folder.
    CHECK(!app::pak::carts_for({red2}, lib, games, &paks, &err, true)); // only a build's copy
    for (auto& g : games) g.source = app::RomSource{fs::path("roms") / (g.game.id + ".zip"), "", std::string(40, 'a')};
    CHECK(app::pak::carts_for({red2}, lib, games, &paks, &err, true) && paks.size() == 1 && paks[0].port == 1 &&
          paks[0].source.sha1.size() == 40);
    CHECK(app::pak::carts_for({red2, "-"}, lib, games, &paks, &err, true));
    CHECK(!app::pak::carts_for({"-", red2}, lib, games, &paks, &err, true));
    CHECK(err.find("port 1 only") != std::string::npos && err.find("port 2") != std::string::npos);
    games[2].source.sha1.clear(); // Red's dump is not known: not offered
    CHECK(app::pak::offered(lib, games, true).size() == 1);
    for (auto& g : games) g.rom.clear(); // no builds: nothing for a build of Stadium
    CHECK(app::pak::offered(lib, games).empty());
}

// Each port gets the ROM and the copy of its own save, and the copy is what gets stored.
static void test_pak_load() {
    const fs::path dir = fs::absolute("sessions") / "pokestadium-1";
    const std::vector<app::PakCart> carts = {{1, "pokeblue-3", "pokeblue", "roms/blue.gb"}, {4, "pokered", "pokered", "roms/red.gb"}};
    std::vector<app::SaveUse> uses = {{"pokestadium", dir / "pokestadium.sav", 0}};
    const auto vars = app::pak::load(carts, dir, &uses);
    CHECK(uses.size() == 3 && vars.size() == 4);
    if (uses.size() != 3 || vars.size() != 4) return;
    CHECK(uses[0].save_id == "pokestadium" && uses[0].port == 0);
    for (size_t i = 0; i < carts.size(); i++) {
        const app::SaveUse& u = uses[i + 1];
        const std::wstring name = L"PSR_TRANSFER_PAK_P" + std::to_wstring(carts[i].port);
        CHECK(u.save_id == carts[i].save_id && u.port == carts[i].port);
        CHECK(u.working == dir / ("port" + std::to_string(carts[i].port)) / (carts[i].game_id + ".sav"));
        CHECK(vars[i * 2].first == name + L"_ROM" && fs::path(vars[i * 2].second) == fs::absolute(carts[i].rom));
        CHECK(vars[i * 2 + 1].first == name + L"_SAVE" && fs::path(vars[i * 2 + 1].second) == u.working);
    }
    uses.resize(1);
    CHECK(app::pak::load({}, dir, &uses).empty() && uses.size() == 1);
}

static void test_pak_picker() {
    using app::pak::CartState;
    using app::pak::Pick;
    using app::pak::Picker;
    auto cart = [](const std::string& id, CartState state = CartState::Ready) { return app::pak::Cart{id, "pokered", 0, true, state}; };
    std::vector<app::pak::Cart> carts = {cart("none", CartState::NoData), cart("a"), cart("b"), cart("c"), cart("d"), cart("e"), cart("bad", CartState::Damaged)};
    Picker p(carts);
    CHECK(p.row() == Picker::Row::Carts && p.focused_cart() == 1); // the first one that can be used
    CHECK(!p.any_picked());

    // The lowest empty port; the others keep theirs.
    CHECK(p.toggle(1) == Pick::Picked && p.toggle(2) == Pick::Picked && p.toggle(3) == Pick::Picked);
    CHECK(p.in_port(0) == "a" && p.in_port(1) == "b" && p.in_port(2) == "c" && p.in_port(3).empty());
    CHECK(p.toggle(1) == Pick::Unpicked);
    CHECK(p.in_port(0).empty() && p.port_of("b") == 1);
    CHECK(p.toggle(4) == Pick::Picked && p.port_of("d") == 0);
    CHECK(p.toggle(1) == Pick::Picked && p.port_of("a") == 3);
    CHECK(p.toggle(5) == Pick::Full && p.port_of("e") == -1);
    CHECK(p.toggle(0) == Pick::Unusable && p.toggle(6) == Pick::Unusable && p.toggle(99) == Pick::Unusable);
    p.empty_port(1);
    CHECK(p.port_of("b") == -1 && p.port_of("c") == 2);

    // What the session gets.
    app::InstalledGame red = fake_game("pokered");
    red.rom = "red.gb";
    const auto out = p.session_carts({red});
    CHECK(out.size() == 3);
    if (out.size() == 3) CHECK(out[0].port == 1 && out[0].save_id == "d" && out[1].port == 3 && out[2].port == 4 && out[2].rom == "red.gb");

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

    // Saves that changed meanwhile are taken out; the focus stays on its save.
    p.focus_cart(4);
    carts[4].state = CartState::InUse;       // d, port 1
    carts.erase(carts.begin() + 1);          // a, port 4
    const auto gone = p.refresh(carts);
    CHECK((gone == std::vector<std::string>{"d", "a"}));
    CHECK(p.focused_cart() == 3 && p.carts()[3].save_id == "d");
    CHECK(p.port_of("c") == 2 && p.any_picked());
    CHECK(p.refresh(carts).empty());
    // The last one taken out: Start cannot be reached.
    p.focus_button(Picker::kStart);
    p.empty_port(2);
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

    // The game runtime's core takes one cartridge: a second pick is refused, a swap goes through.
    Picker one(carts, app::pak::kRuntimePorts);
    CHECK(one.port_count() == 1);
    CHECK(one.toggle(1) == Pick::Picked && one.in_port(0) == carts[1].save_id);
    CHECK(one.toggle(2) == Pick::Full && one.port_of(carts[2].save_id) == -1);
    CHECK(one.toggle(1) == Pick::Unpicked && one.toggle(2) == Pick::Picked && one.port_of(carts[2].save_id) == 0);
    CHECK(Picker(carts, 0).port_count() == 1 && Picker(carts, 9).port_count() == app::pak::kPorts);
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
        CHECK(app::pak::offered(lib, games, true).size() == 1);
        const auto carts = app::pak::offered(lib, games, true, six);
        CHECK(carts.size() == 3);
        if (carts.size() == 3) {
            CHECK(carts[0].save_id == "pokered" && carts[0].state == CartState::Ready);
            CHECK(carts[1].save_id == "pokegold" && carts[1].state == CartState::Ready);
            CHECK(carts[2].save_id == "pokecrystal" && carts[2].state == CartState::Damaged);
        }
        std::vector<app::PakCart> paks;
        CHECK(!app::pak::carts_for({"pokegold"}, lib, games, &paks, &err, true));
        CHECK(err.find("Red, Blue or Yellow") != std::string::npos);
        CHECK(app::pak::carts_for({"pokegold"}, lib, games, &paks, &err, true, six) && paks.size() == 1 && paks[0].game_id == "pokegold");
        CHECK(!app::pak::carts_for({"pokecrystal"}, lib, games, &paks, &err, true, six));
        CHECK(!app::pak::carts_for({"pokegold", "-"}, lib, games, &paks, &err, false, six)); // no build's copy here
        // The build route takes Gold too when its build's copy is there; the first Stadium's list never does.
        for (auto& g : games) g.rom = fs::path("roms") / g.game.rom_file;
        CHECK(app::pak::carts_for({"pokegold", "-"}, lib, games, &paks, &err, false, six) && paks.size() == 1 && paks[0].port == 1 &&
              paks[0].game_id == "pokegold" && paks[0].rom == fs::path("roms") / "pokegold.gb");
        CHECK(!app::pak::carts_for({"pokecrystal"}, lib, games, &paks, &err, false, six));
        CHECK(!app::pak::carts_for({"pokegold"}, lib, games, &paks, &err, false));
        CHECK(app::pak::offered(lib, games, false, six).size() == 3 && app::pak::offered(lib, games, false).size() == 1);
        for (auto& g : games) g.rom.clear();
        // A Nintendo 64 game that takes no Game Boy game offers nothing.
        CHECK(app::pak::offered(lib, games, true, {}).empty());
        CHECK(!app::pak::carts_for({"pokered"}, lib, games, &paks, &err, true, {}));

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
    CHECK(picker_shape(true, gen1_games()).ports == 1 && picker_shape(true, gen1_games()).nothing == NothingText::Gen1);
    CHECK(picker_shape(false, gen1_games()).ports == kPorts);
    CHECK(picker_shape(true, six).ports == 1 && picker_shape(true, six).nothing == NothingText::AnyGameBoy);
    // Decided by the games, not by how many: Crystal alone is the second generation.
    CHECK(picker_shape(true, {"pokecrystal"}).nothing == NothingText::AnyGameBoy);
    CHECK(picker_shape(true, {"pokered", "pokeblue", "pokeyellow", "pokered"}).nothing == NothingText::Gen1);
    CHECK(picker_shape(true, {}).nothing == NothingText::Gen1);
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

int main(int argc, char** argv) {
    games_json_path = argc > 1 ? argv[1] : "protocol/games.json";
    reference_saves_dir = argc > 2 ? argv[2] : "";
    installed_games_dir = argc > 3 ? argv[3] : "";
    runtime_archives_dir = argc > 4 ? argv[4] : "";
    runtime_work_dir = argc > 5 ? argv[5] : "";
    roms_dir = argc > 6 ? argv[6] : "";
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
        {"cable_relay", test_cable_relay},
        {"link_relay_sockets", test_link_relay_sockets},
        {"build_info", test_build_info},
        {"scan", test_scan},
        {"move_saves", test_move_saves},
        {"cart_label", test_cart_label},
        {"save_commit", test_save_commit},
        {"quarantine", test_quarantine},
        {"orphan_runtime_save", test_orphan_runtime_save},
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
        {"host_keys", test_host_keys},
        {"input_mapping", test_input_mapping},
        {"stage_focus", test_stage_focus},
        {"stage_layout", test_stage_layout},
        {"stage_routing_and_volume", test_stage_routing_and_volume},
        {"stadium_save", test_stadium_save},
        {"n64_input", test_n64_input},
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
        {"pak_offered", test_pak_offered},
        {"pak_load", test_pak_load},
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
        {"link_plug", test_link_plug},
        {"link_unplug", test_link_unplug},
        {"link_game_gone", test_link_game_gone},
        {"link_threads", test_link_threads},
        {"link_blocked_game", test_link_blocked_game},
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
        {"dex_installed_games", test_dex_installed_games},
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
        {"runtime_disk_full", test_runtime_disk_full},
        {"runtime_update", test_runtime_update},
        {"runtime_folder", test_runtime_folder},
        {"runtime_unpack_failure_and_swap", test_runtime_unpack_failure_and_swap},
#ifdef _WIN32
        {"runtime_http_loopback", test_runtime_http_loopback},
        {"runtime_tar_unpack", test_runtime_tar_unpack},
#endif
        {"runtime_real_folder", test_runtime_real_folder},
        {"runtime_real_download", test_runtime_real_download},
        {"press_release", interaction_tests::test_press_release},
        {"pointer_sources", interaction_tests::test_pointer_sources},
        {"motion_tokens", interaction_tests::test_motion_tokens},
        {"animations_off", interaction_tests::test_animations_off},
        {"spring_and_fade", interaction_tests::test_spring_and_fade},
        {"page_blend", interaction_tests::test_page_blend},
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
        {"nav_routing_agrees", nav_tests::test_nav_routing_agrees},
        {"plain_keys", nav_tests::test_plain_keys},
        {"shell_tips_config", nav_tests::test_shell_tips_config},
        {"nav_gate", nav_tests::test_nav_gate},
        {"next_game", nav_tests::test_next_game},
        {"host_shortcuts", nav_tests::test_host_shortcuts},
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
        {"rom_carts_and_read", rom_tests::test_carts_and_read_rom},
        {"rom_scanner", rom_tests::test_rom_scanner},
        {"rom_scan_kept", rom_tests::test_rom_scan_kept},
        {"rom_dex_pictures_from_zip", rom_tests::test_dex_pictures_from_zip},
        {"rom_transfer_pak_needs_a_build", rom_tests::test_transfer_pak_needs_a_build},
        {"rom_real_folder", rom_tests::test_real_roms_folder},
        {"retroarch_session", test_retroarch_session},
        {"achievements_request_and_replies", achievements_tests::test_request_and_replies},
        {"achievements_session_config", achievements_tests::test_session_config},
        {"achievements_scrub_and_tools", achievements_tests::test_scrub_and_tools},
        {"achievements_account_file", achievements_tests::test_account_file},
        {"achievements_hardcore_setting", achievements_tests::test_hardcore_setting},
#ifdef _WIN32
        {"achievements_sign_in_loopback", achievements_tests::test_sign_in_loopback},
#endif
        {"firewall_evaluate", firewall_tests::test_firewall_evaluate},
        {"firewall_helper_args", firewall_tests::test_firewall_helper_args},
        {"firewall_setup_flow", firewall_tests::test_firewall_setup_flow},
#ifdef _WIN32
        {"firewall_read_only", firewall_tests::test_firewall_read_only},
#endif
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
