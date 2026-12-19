// GameCube games in Dolphin: the discs in the catalogue (told by their header's game ID, achievements
// by the hash RetroAchievements accepts), what DolphinTool prints, a disc inside a .zip, the Game Boy
// Advance BIOS in the ROMs folder, the session folder Dolphin gets (every file, the built-in Game Boy
// Advance in port 2 and never the one that listens, the keys of the two pads apart, the account only
// in RetroAchievements.ini and scrubbed from it), memory card files, and the game's own save in the
// library. Made-up files only. Included by test_main.cpp after rom_tests.hpp and gen3link_tests.hpp.
#pragma once

#include "app/Achievements.hpp"
#include "app/DolphinSession.hpp"
#include "app/Gen3Save.hpp"
#include "app/RomScan.hpp"
#include "app/HostNav.hpp"
#include "app/SessionPolicy.hpp"
#include "app/SessionSaves.hpp"
#include "app/Stage.hpp"
#include "platform/DolphinTool.hpp"

namespace dolphin_tests {

using namespace pv;

inline std::vector<uint8_t> fake_gci(const std::string& code, const std::string& maker, const std::string& name, int blocks, uint8_t fill) {
    std::vector<uint8_t> g(64 + (size_t)blocks * 0x2000, fill);
    std::fill(g.begin(), g.begin() + 64, (uint8_t)0);
    for (size_t i = 0; i < 4; i++) g[i] = (uint8_t)code[i];
    g[4] = (uint8_t)maker[0];
    g[5] = (uint8_t)maker[1];
    for (size_t i = 0; i < name.size() && i < 32; i++) g[8 + i] = (uint8_t)name[i];
    g[0x38] = (uint8_t)(blocks >> 8);
    g[0x39] = (uint8_t)blocks;
    return g;
}

inline void test_gamecube_catalogue() {
    g_test = "gamecube catalogue";
    std::string err;
    const auto games = app::parse_games_json(platform::read_text(games_json_path), &err);
    const app::AcceptedDisc* d = nullptr;
    const app::CatalogGame* g = app::game_by_disc(games, "GC6E01", 0, &d);
    CHECK(g && g->id == "pokecolosseum" && d && d->ra_hash == "d38a3d49467f2271f8106ba340fc5b56" && d->ra_game == 7423);
    g = app::game_by_disc(games, "GXXE01", 0, &d);
    CHECK(g && g->id == "pokexd" && d && d->ra_hash.empty()); // the US dump RetroAchievements marks incompatible
    g = app::game_by_disc(games, "GXXP01", 0, &d);
    CHECK(g && g->id == "pokexd" && d->ra_hash == "1efcd72f2543cb9b4c38cb39ec3efc66");
    g = app::game_by_disc(games, "GPXP01", 1, &d);
    CHECK(g && g->id == "pokeboxrs" && d->ra_game == 25464);
    g = app::game_by_disc(games, "GPXE01", 1, &d);
    CHECK(g && g->id == "pokeboxrs" && d->ra_hash.empty());
    g = app::game_by_disc(games, "GC6E01", 1, &d); // another revision: the game still, its own hash decides
    CHECK(g && g->id == "pokecolosseum");
    CHECK(!app::game_by_disc(games, "GC6J01", 0) && !app::game_by_disc(games, "GALE01", 0));
    const app::CatalogGame* colo = app::game_by_disc(games, "GC6E01", 0);
    CHECK(colo && app::disc_ra_accepted(*colo, "d38a3d49467f2271f8106ba340fc5b56"));
    CHECK(colo && !app::disc_ra_accepted(*colo, "682122ae4682a73a08f8cbf4e972e420") && !app::disc_ra_accepted(*colo, ""));
    app::InstalledGame ig;
    if (colo) ig.game = *colo;
    ig.ra_hash = "d38a3d49467f2271f8106ba340fc5b56";
    CHECK(ig.ra_accepted());
    CHECK(ig.ra_state() == app::DiscRa::Accepted);
    ig.ra_hash = "682122ae4682a73a08f8cbf4e972e420"; // computed, not the one RetroAchievements accepts
    CHECK(!ig.ra_accepted() && ig.ra_state() == app::DiscRa::NotAccepted);
    ig.ra_hash.clear(); // not computed: DolphinTool failed
    CHECK(!ig.ra_accepted() && ig.ra_state() == app::DiscRa::Unknown);
    // The player's BIOS is known by size and SHA-1 (its MD5 is in the catalogue for people).
    const app::GbaBios bios = app::parse_gba_bios(platform::read_text(games_json_path));
    CHECK(bios.size == 16384 && bios.sha1 == "300c20df6731a33952ded8c436f7f186d25d3492");
    CHECK(app::parse_gba_bios("{}").sha1.empty());
    // Their saves: one memory card file each, the game's own, as for Stadium.
    for (const char* id : {"pokecolosseum", "pokexd", "pokeboxrs"})
        CHECK(app::format_for_game(id) == app::SaveFormat::GameCube && app::has_own_save(id) && app::has_session_layout(id));
    CHECK(app::play_route("gc", "dolphin", true, true) == app::PlayRoute::Runtime);
    CHECK(app::play_route("gc", "dolphin", true, false) == app::PlayRoute::None);
    CHECK(app::gci_size_ok(64 + 0x2000) && app::gci_size_ok(393280) && app::gci_size_ok(483392));
    CHECK(!app::gci_size_ok(64) && !app::gci_size_ok(0x2000) && !app::gci_size_ok(131072));
}

inline void test_disc_tool_output() {
    g_test = "disc tool output";
    const std::string header = "Block Size: 131072\r\nCompression Method: Zstandard\r\nInternal Name: Pokemon Colosseum\r\n"
                               "Revision: 0\r\nGame ID: GC6E01\r\nRegion: NTSC-U\r\nCountry: USA\r\n";
    app::DiscHeader h;
    CHECK(app::parse_disc_header(header, &h) && h.disc_id == "GC6E01" && h.revision == 0);
    CHECK(app::parse_disc_header("Revision: 1\nGame ID: GPXP01\n", &h) && h.disc_id == "GPXP01" && h.revision == 1);
    CHECK(!app::parse_disc_header("Game ID: GC6\n", &h));
    CHECK(!app::parse_disc_header("nothing here", &h));
    CHECK(app::parse_ra_hash("d38a3d49467f2271f8106ba340fc5b56\r\n") == "d38a3d49467f2271f8106ba340fc5b56");
    CHECK(app::parse_ra_hash("noise\nD38A3D49467F2271F8106BA340FC5B56\n") == "d38a3d49467f2271f8106ba340fc5b56");
    CHECK(app::parse_ra_hash("MD5 not computed\n").empty());
    // DolphinTool only ever with a user folder of ours, but for "header", which has none.
    CHECK(platform::dolphin_tool_args_isolated({"header", "-i", "d.rvz"}));
    CHECK(!platform::dolphin_tool_args_isolated({"verify", "-i", "d.rvz", "-a", "rchash"}));
    CHECK(platform::dolphin_tool_args_isolated({"verify", "-u", "C:\\x\\User", "-i", "d.rvz", "-a", "rchash"}));
    CHECK(!platform::dolphin_tool_args_isolated({"verify", "-u", "", "-i", "d.rvz"}));
    CHECK(!platform::dolphin_tool_args_isolated({"convert", "-i", "a", "-o", "b"}));
    CHECK(!platform::dolphin_tool_args_isolated({}));
    const platform::ToolRun refused = platform::run_dolphin_tool("DolphinTool.exe", {"verify", "-i", "d.rvz"}, fresh_dir("dtool"), 1000);
    CHECK(!refused.ok && refused.error.rfind("refused", 0) == 0);
    // "header" sees APPDATA and LOCALAPPDATA in the app's tool folder, whatever their case.
    const auto env = platform::isolated_environment({"PATH=C:\\Windows", "AppData=C:\\Users\\x\\AppData\\Roaming", "LOCALAPPDATA=C:\\L", "APPDATAX=1"},
                                                    "D:\\tool\\Roaming", "D:\\tool\\Local");
    CHECK(env.size() == 4 && env[0] == "PATH=C:\\Windows" && env[1] == "APPDATAX=1" && env[2] == "APPDATA=D:\\tool\\Roaming" &&
          env[3] == "LOCALAPPDATA=D:\\tool\\Local");
    // An .iso or .gcm: the game ID and revision from its first bytes, without DolphinTool.
    CHECK(app::plain_disc("a.ISO") && app::plain_disc("a.gcm") && !app::plain_disc("a.rvz") && !app::plain_disc("a.ciso"));
    app::DiscHeader plain;
    CHECK(app::read_plain_disc_header({'G', 'P', 'X', 'P', '0', '1', 0, 1, 0xC2}, &plain) && plain.disc_id == "GPXP01" && plain.revision == 1);
    CHECK(!app::read_plain_disc_header({'G', 'P', 'X', 'P', '0', 0, 0, 1}, &plain) && !app::read_plain_disc_header({'G', 'P'}, &plain));
}

inline void test_disc_scan() {
    g_test = "disc scan";
    using rom_tests_bytes = std::vector<uint8_t>;
    const auto catalog = app::parse_games_json(platform::read_text(games_json_path), nullptr);
    const fs::path dir = fresh_dir("disc-scan");
    write_file(dir / "gc" / "Colosseum.rvz", "not really a disc");
    write_file(dir / "gc" / "Other.iso", std::string("GALE01\0\x01 another disc", 20));
    write_file(dir / "gc" / "Bad.iso", "?? not a disc");
    write_file(dir / "gc" / "readme.txt", "x");
    CHECK(app::rom_candidate("a.ISO") && app::rom_candidate("a.gcm") && app::rom_candidate("a.rvz") && app::rom_candidate("a.gcz") &&
          app::rom_candidate("a.ciso") && app::rom_candidate("gba_bios.bin") && !app::rom_candidate("data.bin") &&
          !app::rom_candidate("a.txt") && !app::rom_candidate("a.wbfs"));
    CHECK(app::rom_candidate("data.bin", 16384) && !app::rom_candidate("data.bin", 16385) && !app::rom_candidate("data.txt", 16384));
    // No DolphinTool yet: waiting.
    app::RomEntry e = app::identify_rom(dir / "gc" / "Colosseum.rvz", "gc/Colosseum.rvz", catalog);
    CHECK(e.problem == "pending" && !e.recognised() && e.not_recognised());
    int asked = 0;
    std::string seen_id; // what the probe was given
    app::DiscProbe probe = [&](const fs::path& disc, app::DiscHeader* h, std::string*, const std::atomic<bool>*) {
        asked++;
        seen_id = h->disc_id;
        if (h->disc_id.empty()) { // DolphinTool's "header" (an .rvz)
            h->disc_id = "GC6E01";
            h->revision = 0;
        }
        h->ra_hash = disc.stem() == "Colosseum" ? "d38a3d49467f2271f8106ba340fc5b56" : "";
        return true;
    };
    e = app::identify_rom(dir / "gc" / "Colosseum.rvz", "gc/Colosseum.rvz", catalog, nullptr, &probe);
    CHECK(e.recognised() && e.game_id == "pokecolosseum" && e.disc_id == "GC6E01" && e.ra_hash.size() == 32 && e.problem.empty());
    CHECK(seen_id.empty() && app::rom_entry_cacheable(e));
    app::RomEntry other = app::identify_rom(dir / "gc" / "Other.iso", "gc/Other.iso", catalog, nullptr, &probe);
    CHECK(!other.recognised() && other.like_detail == "GALE01" && other.disc_id == "GALE01" && other.disc_revision == 1);
    CHECK(seen_id == "GALE01"); // read from the .iso itself: DolphinTool only computes the hash
    asked = 0;
    CHECK(app::identify_rom(dir / "gc" / "Bad.iso", "gc/Bad.iso", catalog, nullptr, &probe).problem == "damaged" && asked == 0);
    // A recognised disc whose hash could not be computed is not kept: it is computed again.
    app::RomEntry no_hash = e;
    no_hash.ra_hash.clear();
    CHECK(!app::rom_entry_cacheable(no_hash) && app::rom_entry_cacheable(other));
    app::RomEntry waiting;
    waiting.problem = "pending";
    CHECK(!app::rom_entry_cacheable(waiting));
    app::DiscProbe failing = [](const fs::path&, app::DiscHeader*, std::string* why, const std::atomic<bool>*) {
        *why = "DolphinTool ended with 1";
        return false;
    };
    CHECK(app::identify_rom(dir / "gc" / "Other.iso", "gc/Other.iso", catalog, nullptr, &failing).problem == "damaged");
    // The shelf: the disc as the game's cartridge, with its game ID and hash.
    std::vector<app::RomEntry> entries{e, other};
    const auto carts = app::carts_from(dir, entries, catalog, false);
    CHECK(carts.size() == 1 && carts[0].game.id == "pokecolosseum" && carts[0].disc_id == "GC6E01" && carts[0].ra_accepted());
    CHECK(carts.size() == 1 && carts[0].source.file == dir / "gc" / "Colosseum.rvz" && carts[0].source.inner.empty());
    // A disc inside a .zip: Dolphin cannot read it there.
    write_bytes(dir / "XD.zip", rom_tests::make_zip({{"Pokemon XD.iso", rom_tests::bytes_of("disc bytes"), {}}}));
    CHECK(app::identify_rom(dir / "XD.zip", "XD.zip", catalog).problem == "zipped disc");
    // A big .zip is not read whole: its directory at the end tells.
    const rom_tests_bytes tail = rom_tests::make_zip({{"Pokemon Box.rvz", rom_tests::bytes_of("x"), {}}, {"notes.txt", rom_tests::bytes_of("y"), {}}});
    const auto names = app::zip_names_from_tail(tail);
    CHECK(names.size() == 2 && names[0] == "Pokemon Box.rvz" && names[1] == "notes.txt");
    CHECK(app::zip_names_from_tail(rom_tests::bytes_of("PK\x01\x02 short")).empty());
    // The Game Boy Advance BIOS: loose or in a .zip, never "not recognised".
    std::vector<uint8_t> bios_bytes(16384);
    for (size_t i = 0; i < bios_bytes.size(); i++) bios_bytes[i] = (uint8_t)(i * 7 + 3);
    app::GbaBios bios{16384, platform::sha1_hex(bios_bytes.data(), bios_bytes.size())};
    write_bytes(dir / "gba_bios.bin", bios_bytes);
    write_bytes(dir / "[BIOS] Game Boy Advance (World).zip", rom_tests::make_zip({{"[BIOS] Game Boy Advance (World).gba", bios_bytes, {}}}));
    app::RomEntry b = app::identify_rom(dir / "gba_bios.bin", "gba_bios.bin", catalog, nullptr, nullptr, &bios);
    CHECK(b.bios && !b.recognised() && !b.not_recognised() && b.inner.empty());
    b = app::identify_rom(dir / "[BIOS] Game Boy Advance (World).zip", "[BIOS] Game Boy Advance (World).zip", catalog, nullptr, nullptr, &bios);
    CHECK(b.bios && b.inner == "[BIOS] Game Boy Advance (World).gba");
    // Any .bin of the BIOS's size, whatever its name, loose or in a .zip.
    write_bytes(dir / "gba.bin", bios_bytes);
    CHECK(app::identify_rom(dir / "gba.bin", "gba.bin", catalog, nullptr, nullptr, &bios).bios);
    write_bytes(dir / "bios-pack.zip", rom_tests::make_zip({{"readme.txt", rom_tests::bytes_of("x"), {}}, {"gba.bin", bios_bytes, {}}}));
    b = app::identify_rom(dir / "bios-pack.zip", "bios-pack.zip", catalog, nullptr, nullptr, &bios);
    CHECK(b.bios && b.inner == "gba.bin");
    bios_bytes[5] ^= 1; // another file of that size
    write_bytes(dir / "gba_bios.bin", bios_bytes);
    b = app::identify_rom(dir / "gba_bios.bin", "gba_bios.bin", catalog, nullptr, nullptr, &bios);
    CHECK(!b.bios && b.not_recognised());
    // The scan remembers what it found, and an older scan's unknown files are looked at again.
    app::DataPaths paths{fresh_dir("disc-scan-lib")};
    {
        app::SaveLibrary lib(paths);
        std::string err;
        lib.load(&err);
        app::RomEntry kept = e;
        kept.mtime = "1";
        app::RomEntry bios_entry = app::identify_rom(dir / "[BIOS] Game Boy Advance (World).zip", "bios.zip", catalog, nullptr, nullptr, &bios);
        bios_entry.mtime = "2";
        lib.set_rom_scan(dir.string(), {kept, bios_entry});
    }
    {
        app::SaveLibrary lib(paths);
        std::string err;
        lib.load(&err);
        std::string folder;
        const auto files = lib.rom_scan(&folder);
        CHECK(files.size() == 2);
        if (files.size() == 2) {
            CHECK(files[0].game_id == "pokecolosseum" && files[0].disc_id == "GC6E01" && files[0].disc_revision == 0 &&
                  files[0].ra_hash == "d38a3d49467f2271f8106ba340fc5b56");
            CHECK(files[1].bios && files[1].inner == "[BIOS] Game Boy Advance (World).gba");
        }
    }
    std::string text = platform::read_text(paths.library());
    const size_t v = text.find("\"version\": 5");
    CHECK(v != std::string::npos);
    if (v != std::string::npos) text.replace(v, 12, "\"version\": 1");
    write_file(paths.library(), text);
    {
        app::SaveLibrary lib(paths);
        std::string err;
        lib.load(&err);
        std::string folder;
        const auto files = lib.rom_scan(&folder);
        CHECK(files.size() == 1 && files[0].game_id == "pokecolosseum"); // the BIOS is looked at again
    }
}

// The disc probe arriving while a scan runs is not lost; a disc whose hash was not computed is
// looked at again at the next start.
inline void test_disc_probe_race() {
    g_test = "disc probe race";
    const auto catalog = app::parse_games_json(platform::read_text(games_json_path), nullptr);
    const fs::path dir = fresh_dir("disc-race");
    write_file(dir / "Colosseum.rvz", "not really a disc");
    write_bytes(dir / "b.gba", std::vector<uint8_t>(0x200, 0));
    std::atomic<int> asked{0};
    std::atomic<bool> hashed{true};
    app::DiscProbe probe = [&](const fs::path&, app::DiscHeader* h, std::string*, const std::atomic<bool>*) {
        asked++;
        h->disc_id = "GC6E01";
        h->revision = 0;
        h->ra_hash = hashed ? "d38a3d49467f2271f8106ba340fc5b56" : "";
        return true;
    };
    auto find = [](const app::RomScanner& s) {
        for (const auto& e : s.view().files)
            if (e.path == "Colosseum.rvz") return e;
        return app::RomEntry{};
    };
    {
        app::RomScanner scanner(catalog, nullptr, 0.05);
        // The tool turns up right after the disc was found waiting, while the scan goes on.
        std::atomic<bool> once{false};
        scanner.set_file_hook([&](const app::RomEntry& e) {
            if (e.problem == "pending" && !once.exchange(true)) scanner.set_disc_probe(probe);
        });
        scanner.start(platform::path_utf8(dir), {}, false);
        CHECK(rom_tests::eventually([&] { return find(scanner).recognised(); }));
        CHECK(once.load() && asked.load() >= 1);
    }
    {
        // A disc kept from before without its hash: asked again at the start, and not kept while
        // the hash still fails.
        std::vector<app::RomFileStamp> files;
        app::list_rom_files(dir, &files);
        std::vector<app::RomEntry> cached;
        for (const auto& f : files) {
            app::RomEntry c;
            c.path = f.path, c.size = f.size, c.mtime = f.mtime;
            if (f.path == "Colosseum.rvz") c.game_id = "pokecolosseum", c.disc_id = "GC6E01", c.disc_revision = 0;
            cached.push_back(c);
        }
        asked = 0;
        hashed = false;
        app::RomScanner scanner(catalog, nullptr, 0.05);
        scanner.set_disc_probe(probe);
        scanner.start(platform::path_utf8(dir), cached, true);
        CHECK(rom_tests::eventually([&] { return asked.load() >= 1 && !scanner.view().scanning; }));
        hashed = true;
        scanner.set_disc_probe(probe); // a later look (the next start) computes it
        CHECK(rom_tests::eventually([&] { return find(scanner).ra_hash.size() == 32; }));
    }
}

// A data folder whose scan once told the discs apart (a game runtime with Dolphin), started with a
// game runtime without it: the discs wait under Not recognised and no GameCube shelf shows; with
// DolphinTool back they return from the scan's memory, without being read again.
inline void test_discs_without_dolphin() {
    g_test = "discs without dolphin";
    const auto catalog = app::parse_games_json(platform::read_text(games_json_path), nullptr);
    const fs::path dir = fresh_dir("disc-no-dolphin");
    write_file(dir / "gc" / "Colosseum.rvz", "not really a disc");
    write_file(dir / "gc" / "Other.iso", std::string("GALE01\0\x01 another disc", 20));
    write_bytes(dir / "red.gb", rom_tests::fake_gb("POKEMON RED", 0, 1));
    // The pure rule: a disc told apart shows as waiting; other files, and a disc with Dolphin, as found.
    app::RomEntry colo;
    colo.path = "gc/Colosseum.rvz", colo.game_id = "pokecolosseum", colo.disc_id = "GC6E01", colo.disc_revision = 0;
    colo.ra_hash = "0123456789abcdef0123456789abcdef";
    const app::RomEntry waiting = app::entry_shown(colo, false);
    CHECK(waiting.problem == "pending" && !waiting.recognised() && waiting.not_recognised());
    CHECK(app::entry_shown(colo, true).recognised() && app::entry_shown(colo, true).problem.empty());
    app::RomEntry cart;
    cart.path = "red.gb", cart.game_id = "pokered";
    CHECK(app::entry_shown(cart, false).recognised());
    app::RomEntry bios;
    bios.path = "gba_bios.bin", bios.bios = true;
    CHECK(app::entry_shown(bios, false).bios && !app::entry_shown(bios, false).not_recognised());
    app::RomEntry zipped;
    zipped.path = "XD.zip", zipped.problem = "zipped disc";
    CHECK(app::entry_shown(zipped, false).problem == "zipped disc");
    // The scanner: the cache from the earlier look holds both discs as told apart.
    std::vector<app::RomFileStamp> files;
    app::list_rom_files(dir, &files);
    std::vector<app::RomEntry> cached;
    for (const auto& f : files) {
        app::RomEntry c = f.path.find("Colosseum") != std::string::npos ? colo : app::RomEntry{};
        if (f.path.find("Other") != std::string::npos) c.disc_id = "GALE01", c.disc_revision = 1, c.like_detail = "GALE01";
        if (f.path == "red.gb") c.game_id = "pokered", c.sha1 = "trusted from the cache";
        c.path = f.path, c.size = f.size, c.mtime = f.mtime;
        cached.push_back(c);
    }
    std::mutex mutex;
    std::vector<app::RomEntry> committed;
    std::atomic<int> asked{0};
    app::DiscProbe probe = [&](const fs::path&, app::DiscHeader* h, std::string*, const std::atomic<bool>*) {
        asked++;
        h->disc_id = "GC6E01";
        h->revision = 0;
        h->ra_hash = "0123456789abcdef0123456789abcdef";
        return true;
    };
    auto find = [](const app::RomScanner& s, const std::string& path) {
        for (const auto& e : s.view().files)
            if (e.path == path) return e;
        return app::RomEntry{};
    };
    const std::string colo_path = platform::path_utf8(fs::path("gc") / "Colosseum.rvz");
    {
        app::RomScanner scanner(
            catalog,
            [&](const std::string&, const std::vector<app::RomEntry>& f) {
                std::lock_guard<std::mutex> lock(mutex);
                committed = f;
            },
            0.05);
        scanner.start(platform::path_utf8(dir), cached, true); // no DolphinTool
        // From the first picture on: the disc waits, no GameCube cartridge, Red stays.
        CHECK(find(scanner, colo_path).problem == "pending" && !find(scanner, colo_path).recognised());
        auto carts = app::carts_from(dir, scanner.view().files, catalog, false);
        CHECK(carts.size() == 1 && carts[0].game.id == "pokered");
        bool gc_shelf = false;
        for (const app::Shelf& s : app::shelf_tabs(carts, app::parse_consoles(""))) gc_shelf = gc_shelf || s == "gc";
        CHECK(!gc_shelf);
        std::this_thread::sleep_for(std::chrono::milliseconds(300)); // the folder is watched: still waiting
        CHECK(find(scanner, colo_path).problem == "pending");
        // DolphinTool back: the disc returns from the scan's memory, not read again.
        scanner.set_disc_probe(probe);
        CHECK(rom_tests::eventually([&] { return find(scanner, colo_path).recognised(); }));
        CHECK(asked.load() == 0);
        carts = app::carts_from(dir, scanner.view().files, catalog, false);
        CHECK(carts.size() == 2);
    }
    // A scan run without DolphinTool stores what was found, not the waiting look.
    {
        app::RomScanner scanner(
            catalog,
            [&](const std::string&, const std::vector<app::RomEntry>& f) {
                std::lock_guard<std::mutex> lock(mutex);
                committed = f;
            },
            0.05);
        scanner.start(platform::path_utf8(dir), cached, false);
        write_bytes(dir / "blue.gb", rom_tests::fake_gb("POKEMON BLUE", 0, 2)); // the listing changes: a scan runs
        CHECK(rom_tests::eventually([&] { return find(scanner, "blue.gb").size > 0 && !scanner.view().scanning; }));
        CHECK(find(scanner, colo_path).problem == "pending");
        std::lock_guard<std::mutex> lock(mutex);
        bool kept = false;
        for (const auto& e : committed) kept = kept || (e.path == colo_path && e.game_id == "pokecolosseum" && e.ra_hash.size() == 32);
        CHECK(kept);
    }
}

inline app::dolphin::SessionConfig sample_config(bool gba) {
    app::dolphin::SessionConfig c;
    c.user = fs::path("D:/data/sessions/pokeboxrs-1/User");
    c.tv = {300, 150, 640, 480};
    if (gba) c.gba = app::dolphin::GbaSlot{fs::path("D:/roms/gba/Pokemon - Ruby Version (USA, Europe) (Rev 2).zip"), {1000, 150, 480, 320}};
    // The app's default keys: X, Z, Backspace, Enter and the arrows.
    c.keys = {'X', 'Z', 0x08, 0x0D, 0x27, 0x25, 0x26, 0x28};
    return c;
}

inline bool has_line(const std::string& text, const std::string& l) { return text.find(l + "\n") != std::string::npos; }

inline void test_dolphin_session_files() {
    g_test = "dolphin session files";
    using namespace app::dolphin;
    const SessionConfig c = sample_config(true);
    const std::string ini = dolphin_ini(c);
    for (const char* l : {"Enabled = False", "PermissionAsked = True", "UpdateTrack = ", "UseDiscordPresence = False", "UseGameCovers = False",
                          "ConfirmStop = False", "UsePanicHandlers = False", "CPUThread = False", "EnableCheats = False",
                          "SIDevice0 = 6", "SIDevice1 = 13", "SIDevice2 = 0", "SIDevice3 = 0", "SlotA = 8", "SlotB = 255",
                          "SerialPort1 = 255", "SavesInRomPath = False", "BackgroundInput = False", "Rom1 = ", "Rom3 = ", "Rom4 = "})
        CHECK(has_line(ini, l));
    CHECK(ini.find("= 5\n") == std::string::npos); // never the Game Boy Advance that listens
    CHECK(has_line(ini, "Rom2 = " + platform::path_utf8(c.gba->rom)));
    CHECK(has_line(ini, "BIOS = " + platform::path_utf8(gba_bios_file(c.user))));
    CHECK(has_line(ini, "GCIFolderAPathOverride = " + platform::path_utf8(memcard_dir(c.user))));
    CHECK(has_line(ini, "SavesPath = " + platform::path_utf8(gba_saves_dir(c.user))));
    CHECK(has_line(ini, "Muted = False") && has_line(ini, "Volume = 100"));
    SessionConfig quiet = sample_config(false);
    quiet.muted = true;
    quiet.volume = 0;
    const std::string q = dolphin_ini(quiet);
    CHECK(has_line(q, "SIDevice1 = 0") && has_line(q, "Rom2 = ") && has_line(q, "BIOS = ") && has_line(q, "Muted = True") && has_line(q, "Volume = 0"));
    // The Game Boy Advance save Dolphin opens: the ROM's name, port 2.
    CHECK(gba_save_name(c.gba->rom) == "Pokemon - Ruby Version (USA, Europe) (Rev 2)-2.sav");
    CHECK(gba_save_name("D:/roms/Emerald.gba") == "Emerald-2.sav");
    // One hotkey only (Dolphin's defaults would take M and the number pad): the Game Boy Advance's
    // reset, on F13, which the host sends for "Restart the Game Boy Advance".
    CHECK(hotkeys_ini(c) == "[Hotkeys]\nDevice = DInput/0/Keyboard Mouse\nGBA Core/Reset = `F13`\n");
    CHECK(gba_reset_key(c) == kGbaResetKey && reset_key_name(kGbaResetKey) == "F13" && reset_key_name(0x87) == "F24");
    CHECK(reset_key_name(0x7B).empty() && reset_key_name(0x88).empty());
    // The pads' keys stop at F12: F13-F24 are left to the reset key.
    CHECK(key_name(0x70) == "F1" && key_name(0x7B) == "F12" && key_name(kGbaResetKey).empty() && key_name(0x87).empty());
    for (const std::string& k : gc_pad_keys(c)) CHECK(k != "F13");
    for (const std::string& k : gba_pad_keys(c)) CHECK(k != "F13");
    // The player bound F13 (and F14) to buttons: the reset takes the first free one, F15, and no pad gets them.
    SessionConfig f13 = c;
    f13.keys[0] = 0x7C;
    f13.keys[3] = 0x7D;
    CHECK(gba_reset_key(f13) == 0x7E && has_line(hotkeys_ini(f13), "GBA Core/Reset = `F15`"));
    for (const std::string& k : gc_pad_keys(f13)) CHECK(k != "F13" && k != "F14" && k != "F15");
    for (const PadBinding& b : gc_pad_bindings(f13)) CHECK(b.vk != 0x7C && b.vk != 0x7D);
    // F13-F20 on the eight buttons: F21.
    SessionConfig all = c;
    for (size_t i = 0; i < all.keys.size(); i++) all.keys[i] = 0x7C + (int)i;
    CHECK(gba_reset_key(all) == 0x7C + (int)all.keys.size());
    for (size_t i = 0; i < all.keys.size(); i++) all.keys[i] = 0x80 + (int)i; // F17-F24 taken, F13 free
    CHECK(gba_reset_key(all) == 0x7C);
    CHECK(has_line(dsu_client_ini(), "Enabled = False"));
    // The window places: the TV's geometry and the frameless tool window of port 2.
    const std::string qt = qt_ini(c);
    CHECK(qt.find("[renderwidget]\ngeometry=@ByteArray(\\x1\\xd9\\xd0\\xcb\\0\\x3\\0\\0") != std::string::npos);
    CHECK(qt.find("flags2=2059\n") != std::string::npos && qt.find("geometry2=@ByteArray(") != std::string::npos);
    CHECK(qt_ini(sample_config(false)).find("geometry2=") == std::string::npos);
    // (300,150) 640x480 with a 31-pixel caption, as Dolphin itself writes it: frame (300,119)-(939,629).
    const std::string geo = qt_geometry({300, 150, 640, 480}, 31, 1920);
    CHECK(geo.rfind("@ByteArray(\\x1\\xd9\\xd0\\xcb\\0\\x3\\0\\0\\0\\0\\x1\\x2c\\0\\0\\0\\x77\\0\\0\\x3\\xab\\0\\0\\x2\\x75", 0) == 0);
    CHECK(geo.back() == ')');
}

inline void test_dolphin_keys() {
    g_test = "dolphin keys";
    using namespace app::dolphin;
    CHECK(key_name('X') == "X" && key_name('7') == "7" && key_name(0x0D) == "RETURN" && key_name(0x08) == "BACK");
    CHECK(key_name(0x25) == "LEFT" && key_name(0x68) == "NUMPAD8" && key_name(0x71) == "F2" && key_name(0xBA) == "SEMICOLON");
    CHECK(key_name(0xFF).empty() && key_name(0).empty());
    auto disjoint = [](const SessionConfig& c) {
        const auto gc = gc_pad_keys(c), gba = gba_pad_keys(c);
        for (const auto& k : gba)
            if (std::find(gc.begin(), gc.end(), k) != gc.end()) return false;
        return !gc.empty() && !gba.empty();
    };
    SessionConfig c = sample_config(true);
    CHECK(disjoint(c));
    const std::string pad = gcpad_ini(c);
    CHECK(has_line(pad, "Device = DInput/0/Keyboard Mouse") && has_line(pad, "Buttons/A = `X`") && has_line(pad, "Buttons/Start = `RETURN`"));
    CHECK(has_line(pad, "Main Stick/Up = `UP`") && has_line(pad, "Buttons/Z = `BACK`") && has_line(pad, "Triggers/L = `Q`"));
    const std::string gba = gba_ini(c);
    CHECK(gba.find("[GBA2]\nDevice = DInput/0/Keyboard Mouse\nButtons/A = `M`\n") != std::string::npos);
    CHECK(has_line(gba, "D-Pad/Left = `NUMPAD4`") && gba.find("[GBA1]\nDevice = DInput/0/Keyboard Mouse\n[GBA2]") != std::string::npos);
    // The player's own keys win: one that is a Game Boy Advance key leaves that key out there.
    c.keys = {'M', 'N', 'Q', 'P', 'L', 'J', 'I', 'K'};
    CHECK(disjoint(c));
    const auto gc_keys = gc_pad_keys(c);
    CHECK(std::find(gc_keys.begin(), gc_keys.end(), "M") != gc_keys.end());
    const std::string pad2 = gcpad_ini(c);
    CHECK(has_line(pad2, "Buttons/A = `M`") && pad2.find("Triggers/L = `Q`") == std::string::npos); // Q is the player's (as Z)
    CHECK(gba_ini(c).find("Buttons/A") == std::string::npos);
    // A controller: the pad's controls, and the keyboard's keys through their device.
    c = sample_config(false);
    c.controller_index = 1;
    const std::string pad3 = gcpad_ini(c);
    CHECK(has_line(pad3, "Device = XInput/1/Gamepad"));
    CHECK(has_line(pad3, "Buttons/A = `Button A` | `DInput/0/Keyboard Mouse:X`"));
    CHECK(has_line(pad3, "Main Stick/Left = `Left X-` | `DInput/0/Keyboard Mouse:LEFT`"));
    CHECK(disjoint(c));
}

inline void test_dolphin_account() {
    g_test = "dolphin account";
    using namespace app::dolphin;
    SessionConfig c = sample_config(false);
    std::string ra = achievements_ini(c);
    CHECK(has_line(ra, "Enabled = False") && ra.find("ApiToken") == std::string::npos && ra.find("Username") == std::string::npos);
    c.account = app::SessionAccount{"Ash", "tok3n-secret", true, false};
    ra = achievements_ini(c);
    CHECK(has_line(ra, "Enabled = True") && has_line(ra, "HardcoreEnabled = True") && has_line(ra, "Username = Ash") &&
          has_line(ra, "ApiToken = tok3n-secret") && has_line(ra, "EncoreEnabled = False") && has_line(ra, "UnofficialEnabled = False"));
    c.account->hardcore = false;
    CHECK(has_line(achievements_ini(c), "HardcoreEnabled = False"));
    c.account->inert = true;
    CHECK(achievements_ini(c).find("tok3n") == std::string::npos);
    // Written into the session, and gone from it after the scrub (Dolphin rewrites the file itself).
    c.account->inert = false;
    c.user = fresh_dir("dolphin-session") / "User";
    std::string err;
    CHECK(write_session(c, &err));
    for (const char* f : {"Dolphin.ini", "Qt.ini", "GCPadNew.ini", "GBA.ini", "Hotkeys.ini", "DSUClient.ini", "RetroAchievements.ini"})
        CHECK(fs::is_regular_file(config_dir(c.user) / f));
    CHECK(fs::is_directory(memcard_dir(c.user)) && fs::is_directory(gba_saves_dir(c.user)));
    CHECK(app::cheevos::config_holds_account(platform::read_text(achievements_file(c.user))));
    CHECK(app::cheevos::scrub_session_dir(c.user.parent_path(), "tok3n-secret", true, &err));
    const std::string after = platform::read_text(achievements_file(c.user));
    CHECK(after.find("tok3n") == std::string::npos && after.find("Ash") == std::string::npos && has_line(after, "Enabled = True"));
    CHECK(!app::cheevos::config_holds_account(after));
}

// While Dolphin runs: the account leaves its RetroAchievements.ini at the first look, and again
// after each write of the file (Dolphin saving its settings); an unchanged file is not rewritten.
inline void test_dolphin_account_watch() {
    g_test = "dolphin account watch";
    using namespace app::dolphin;
    SessionConfig c = sample_config(false);
    c.account = app::SessionAccount{"Ash", "MadeUpToken77", false, false};
    c.user = fresh_dir("dolphin-account-watch") / "User";
    std::string err;
    CHECK(write_session(c, &err));
    const fs::path file = achievements_file(c.user);
    AccountWatch watch(c.user);
    int64_t t = 0;
    CHECK(watch.look(t += 100, &err) == AccountWatch::Look::Scrubbed && watch.scrubs() == 1);
    std::string after = platform::read_text(file);
    CHECK(after.find("MadeUpToken77") == std::string::npos && after.find("Ash") == std::string::npos);
    CHECK(has_line(after, "Enabled = True") && has_line(after, "HardcoreEnabled = False"));
    // Unchanged: nothing to do.
    CHECK(watch.look(t += 100, &err) == AccountWatch::Look::Clean && watch.scrubs() == 1);
    // Dolphin saves its settings, the token in them again (its own spacing): out again.
    CHECK(platform::write_text_atomic(file, "[Achievements]\nEnabled = True\nUsername = Ash\nApiToken = MadeUpToken77\nSpectatorEnabled = False\n", &err));
    fs::last_write_time(file, fs::last_write_time(file) + std::chrono::seconds(2)); // a coarse clock still sees the write
    CHECK(watch.look(t += 100, &err) == AccountWatch::Look::Scrubbed && watch.scrubs() == 2);
    after = platform::read_text(file);
    CHECK(after.find("MadeUpToken77") == std::string::npos && has_line(after, "SpectatorEnabled = False"));
    // A write without the account (signed out, or a failed sign-in: Dolphin empties the token) is left as it is.
    CHECK(platform::write_text_atomic(file, "[Achievements]\nEnabled = True\nApiToken = \n", &err));
    fs::last_write_time(file, fs::last_write_time(file) + std::chrono::seconds(4));
    CHECK(watch.look(t += 100, &err) == AccountWatch::Look::Clean && watch.scrubs() == 2);
    CHECK(has_line(platform::read_text(file), "ApiToken = "));
    // The file gone for a moment (Dolphin between its temporary file and the rename): nothing in it.
    fs::remove(file);
    CHECK(watch.look(t += 100, &err) == AccountWatch::Look::Clean);
    // A rewrite that fails: Failed, tried again ever more slowly (nothing touched in between), the
    // account left as it was until a rewrite works.
    {
        CHECK(platform::write_text_atomic(file, "[Achievements]\nApiToken = MadeUpToken77\n", &err));
        AccountWatch locked(c.user);
        int writes = 0;
        locked.write = [&](const fs::path&, const std::string&, std::string* e) {
            writes++;
            if (e) *e = "locked";
            return false;
        };
        int64_t now = 1000;
        std::string why;
        CHECK(locked.look(now, &why) == AccountWatch::Look::Failed && writes == 1 && why.find("locked") != std::string::npos);
        CHECK(locked.look(now + AccountWatch::kRetryFirstMs - 1) == AccountWatch::Look::Failed && writes == 1); // backing off
        CHECK(locked.look(now += AccountWatch::kRetryFirstMs) == AccountWatch::Look::Failed && writes == 2);
        CHECK(locked.look(now + 2 * AccountWatch::kRetryFirstMs - 1) == AccountWatch::Look::Failed && writes == 2); // twice as long
        for (int i = 0; i < 12; i++) locked.look(now += AccountWatch::kRetryMostMs);
        CHECK(locked.failing_ms(now) >= 5000);
        const int before = writes;
        CHECK(locked.look(now + AccountWatch::kRetryMostMs - 1) == AccountWatch::Look::Failed && writes == before); // never more than the most
        CHECK(platform::read_text(file).find("MadeUpToken77") != std::string::npos);
        locked.write = [](const fs::path& f, const std::string& text, std::string* e) { return platform::write_text_atomic(f, text, e); };
        CHECK(locked.look(now += AccountWatch::kRetryMostMs) == AccountWatch::Look::Scrubbed && locked.failing_ms(now) == 0);
        CHECK(platform::read_text(file).find("MadeUpToken77") == std::string::npos);
    }
    // Dolphin's temporary copy left by a killed run is a config too: the scrub after the run takes it.
    CHECK(platform::write_text_atomic(fs::path(file).concat(".xxx"), "[Achievements]\nApiToken = MadeUpToken77\n", &err));
    CHECK(app::cheevos::scrub_session_dir(c.user.parent_path(), "", false, &err));
    CHECK(platform::read_text(fs::path(file).concat(".xxx")).find("MadeUpToken77") == std::string::npos);
}

inline void test_memory_card_files() {
    g_test = "memory card files";
    using namespace app::dolphin;
    const auto colo = fake_gci("GC6E", "01", "pokemon_colosseum", 48, 0x11);
    CHECK(colo.size() == 393280);
    CHECK(gci_game_code(colo) == "GC6E" && gci_maker(colo) == "01" && gci_file_name(colo) == "01-GC6E-pokemon_colosseum.gci");
    CHECK(gci_file_name(std::vector<uint8_t>(10)).empty());
    const fs::path card = fresh_dir("memcard");
    write_bytes(card / "01-GC6E-pokemon_colosseum.gci", colo);
    write_bytes(card / "01-GPXE-pokemon_rs_memory_box.gci", fake_gci("GPXE", "01", "pokemon_rs_memory_box", 59, 0x22));
    write_file(card / "notes.txt", "x");
    auto files = game_gci_files(card, "GC6E01");
    CHECK(files.size() == 1 && files[0].filename() == "01-GC6E-pokemon_colosseum.gci");
    CHECK(game_gci_files(card, "GPXE01").size() == 1 && game_gci_files(card, "GPXP01").empty() && game_gci_files(card, "GC6").empty());
    // The game's save in the library: its own .gci, backed up, stored only when it changed.
    app::DataPaths paths{fresh_dir("gc-lib")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    app::InstalledGame g;
    g.game.id = "pokecolosseum";
    g.game.platform = "gc";
    lib.set_installed({g});
    const std::string id = lib.cartridge_save("pokecolosseum");
    const auto rec = lib.record(id);
    CHECK(rec && rec->file == "pokecolosseum.gci");
    CHECK(lib.canonical_path(id).parent_path() == paths.gamedata("pokecolosseum"));
    const fs::path working = fresh_dir("gc-session") / "01-GC6E-pokemon_colosseum.gci";
    CHECK(lib.acquire(id, "pokecolosseum-1", working));
    CHECK(lib.prepare_working_copy(id, working, &err) && !fs::exists(working)); // a fresh card: nothing yet
    write_bytes(working, colo);
    CHECK(lib.commit(id, working, &err));
    bool read = false;
    CHECK(platform::read_bytes(lib.canonical_path(id), &read) == colo && read);
    write_bytes(working, std::vector<uint8_t>(1000, 1)); // not a memory card file: never stored
    CHECK(!lib.commit(id, working, &err));
    CHECK(platform::read_bytes(lib.canonical_path(id), &read) == colo);
    auto short_count = colo;
    short_count[0x39] = 47; // its block count says less than its length
    write_bytes(working, short_count);
    CHECK(!lib.commit(id, working, &err) && err.find("block count") != std::string::npos);
    CHECK(platform::read_bytes(lib.canonical_path(id), &read) == colo);
    lib.release(id);
    // Stored only when it is a whole file of the disc played.
    CHECK(gci_fits_disc(colo, "GC6E01") && !gci_fits_disc(colo, "GC6P01") && !gci_fits_disc(colo, "GC6E02"));
    CHECK(!gci_fits_disc(short_count, "GC6E01") && gci_whole(colo) && !gci_whole(short_count) && !gci_whole({1, 2}));
}

// However Dolphin ends, the memory card file it wrote becomes the working copy first.
inline void test_memory_card_adoption() {
    g_test = "memory card adoption";
    using namespace app::dolphin;
    using R = GciAdoption::Result;
    const auto old_card = fake_gci("GC6E", "01", "pokemon_colosseum", 48, 0x11);
    const auto new_card = fake_gci("GC6E", "01", "pokemon_colosseum", 48, 0x33);
    // The first run: no working copy before; Dolphin wrote its file under its own name.
    fs::path card = fresh_dir("adopt-first");
    fs::path working = card / "pokecolosseum.gci";
    write_bytes(card / "01-GC6E-pokemon_colosseum.gci", new_card);
    GciAdoption a = adopt_gci(card, "GC6E01", working, {});
    bool read = false;
    CHECK(a.result == R::Adopted && a.from.filename() == "01-GC6E-pokemon_colosseum.gci");
    CHECK(platform::read_bytes(working, &read) == new_card && read && !fs::exists(card / "pokecolosseum.gci.tmp"));
    // Nothing new: nothing changes.
    card = fresh_dir("adopt-same");
    working = card / "01-GC6E-pokemon_colosseum.gci";
    write_bytes(working, old_card);
    CHECK(adopt_gci(card, "GC6E01", working, old_card).result == R::Unchanged);
    CHECK(adopt_gci(fresh_dir("adopt-empty"), "GC6E01", working, {}).result == R::Unchanged);
    // Dolphin wrote the working copy itself.
    write_bytes(working, new_card);
    CHECK(adopt_gci(card, "GC6E01", working, old_card).result == R::InPlace);
    // Two files of the disc: the one that changed, not the first by name.
    card = fresh_dir("adopt-two");
    working = card / "01-GC6E-pokemon_colosseum.gci";
    write_bytes(card / "01-GC6E-a_first.gci", old_card);
    write_bytes(working, old_card);
    write_bytes(card / "01-GC6E-zz_new.gci", new_card);
    a = adopt_gci(card, "GC6E01", working, old_card);
    CHECK(a.result == R::Adopted && a.from.filename() == "01-GC6E-zz_new.gci" && platform::read_bytes(working, &read) == new_card);
    // Both changed: the newest.
    const auto newer = fake_gci("GC6E", "01", "pokemon_colosseum", 48, 0x44);
    write_bytes(working, old_card);
    write_bytes(card / "01-GC6E-a_first.gci", newer);
    const auto t = fs::last_write_time(card / "01-GC6E-zz_new.gci");
    fs::last_write_time(card / "01-GC6E-a_first.gci", t + std::chrono::seconds(5));
    a = adopt_gci(card, "GC6E01", working, old_card);
    CHECK(a.result == R::Adopted && a.from.filename() == "01-GC6E-a_first.gci" && platform::read_bytes(working, &read) == newer);
    // A copy that fails: reported, and the file Dolphin wrote is still there.
    card = fresh_dir("adopt-fail");
    working = card / "pokecolosseum.gci";
    fs::create_directories(working / "in-the-way");
    write_bytes(card / "01-GC6E-pokemon_colosseum.gci", new_card);
    a = adopt_gci(card, "GC6E01", working, {});
    CHECK(a.result == R::Failed && !a.error.empty());
    CHECK(platform::read_bytes(card / "01-GC6E-pokemon_colosseum.gci", &read) == new_card);
    // A crash on the first run: the file Dolphin wrote is adopted, and that is what is set aside.
    app::DataPaths paths{fresh_dir("adopt-crash-lib")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    app::InstalledGame g;
    g.game.id = "pokecolosseum";
    g.game.platform = "gc";
    lib.set_installed({g});
    const std::string id = lib.cartridge_save("pokecolosseum");
    card = fresh_dir("adopt-crash") / "GC" / "memcard";
    fs::create_directories(card);
    working = card / "pokecolosseum.gci";
    app::SessionSaves saves(lib, "pokecolosseum-1", {app::SaveUse{id, working, 0}});
    CHECK(saves.open() == app::SessionSaves::Open::Ok && !fs::exists(working) && !saves.changed());
    write_bytes(card / "01-GC6E-pokemon_colosseum.gci", new_card); // Dolphin saved, then crashed
    CHECK(adopt_gci(card, "GC6E01", working, {}).result == R::Adopted && saves.changed());
    CHECK(app::dolphin_set_aside(app::SessionEnd::Crashed, true, saves.changed()));
    const auto aside = saves.set_aside();
    CHECK(aside.size() == 1 && !aside.empty() && platform::read_bytes(aside[0].file, &read) == new_card);
    saves.close();
}

// How a GameCube session ends: what is set aside, a player closing Dolphin, the folder.
inline void test_dolphin_endings() {
    g_test = "dolphin endings";
    using app::SessionEnd;
    // Turned off while Dolphin was starting: unchanged saves stay where they are.
    CHECK(!app::dolphin_set_aside(SessionEnd::ForcedOff, false, false) && app::dolphin_set_aside(SessionEnd::ForcedOff, false, true));
    CHECK(!app::dolphin_set_aside(SessionEnd::TurnedOff, false, true) && !app::dolphin_set_aside(SessionEnd::BootFailed, false, false));
    CHECK(app::dolphin_set_aside(SessionEnd::BootFailed, false, true));
    // Once it ran: as every other game.
    CHECK(app::dolphin_set_aside(SessionEnd::Crashed, true, false) && app::dolphin_set_aside(SessionEnd::ForcedOff, true, false));
    CHECK(!app::dolphin_set_aside(SessionEnd::TurnedOff, true, true));
    // Dolphin ending by itself with code 0 is the player closing it: stored as on a turn off.
    CHECK(app::dolphin_closed_by_player(0) && !app::dolphin_closed_by_player(1) && !app::dolphin_closed_by_player(0xDEAD));
    CHECK(app::turn_off_end(true, false) == SessionEnd::TurnedOff);
    // The folder goes only when scrubbed and nothing in it is kept; achievements end when the
    // account could not be scrubbed or its folder removed.
    CHECK(app::dolphin_remove_folder(true, false) && !app::dolphin_remove_folder(false, false) && !app::dolphin_remove_folder(true, true));
    CHECK(app::dolphin_achievements_ended(true, false, true) && app::dolphin_achievements_ended(true, true, false));
    CHECK(!app::dolphin_achievements_ended(true, true, true) && !app::dolphin_achievements_ended(false, false, false));
    // "Restart the Game Boy Advance?" closes once its game left, turns off or shows no Game Boy Advance.
    CHECK(app::gba_restart_ask_stands(true, false, true));
    CHECK(!app::gba_restart_ask_stands(false, false, true) && !app::gba_restart_ask_stands(true, true, true) &&
          !app::gba_restart_ask_stands(true, false, false));
    // After Restart: once the window is back and settled with ours in front; dropped when the game
    // leaves or turns off, another dialog opens, the window goes again, or nothing comes in time.
    using S = app::GbaRestartStep;
    app::GbaRestartWait w;
    w.game_on_stage = true, w.shown_s = app::kGbaRestartSettleS, w.was_shown = true, w.ours_in_front = true, w.waited_s = 0.6;
    CHECK(app::gba_restart_step(w) == S::Restart);
    {
        app::GbaRestartWait x = w;
        x.ours_in_front = false; // another program in front: never taken from it
        CHECK(app::gba_restart_step(x) == S::Wait);
        x.waited_s = app::kGbaRestartWaitS + 0.1;
        CHECK(app::gba_restart_step(x) == S::Drop);
    }
    {
        app::GbaRestartWait x = w;
        x.shown_s = 0.1; // just shown again: not yet
        CHECK(app::gba_restart_step(x) == S::Wait);
        x.shown_s = -1, x.was_shown = false; // not back yet
        CHECK(app::gba_restart_step(x) == S::Wait);
        x.was_shown = true; // back, then gone again
        CHECK(app::gba_restart_step(x) == S::Drop);
        x.was_shown = false, x.waited_s = app::kGbaRestartWaitS + 0.1; // never came back
        CHECK(app::gba_restart_step(x) == S::Drop);
    }
    for (int i = 0; i < 3; i++) {
        app::GbaRestartWait x = w;
        (i == 0 ? x.game_on_stage : i == 1 ? x.turning_off : x.dialog_open) = i != 0;
        CHECK(app::gba_restart_step(x) == S::Drop);
    }
    // The toast after a restart: only once its reset key was sent; a failure (or no answer in time) says so.
    using N = app::GbaResetNote;
    CHECK(app::gba_reset_note(2, 2, 1, 1, 0.2) == N::Wait);
    CHECK(app::gba_reset_note(2, 3, 1, 1, 0.2) == N::Restarted);
    CHECK(app::gba_reset_note(2, 2, 1, 2, 0.2) == N::Failed);
    CHECK(app::gba_reset_note(0, 0, 0, 0, app::kGbaResetNoteWaitS + 0.1) == N::Failed);
    // It opens on Cancel: the restart loses anything not saved.
    CHECK(app::nav::footer_first_focus(true) == 0 && app::nav::footer_first_focus(false) != 0);
}

inline void test_box_warning_and_gba_place() {
    g_test = "box warning and gba place";
    using namespace app;
    // The National Pokédex mark: the Pokédex's third byte in the newest trainer section.
    for (gen3::Layout l : {gen3::Layout::RubySapphire, gen3::Layout::Emerald}) {
        auto f = gen3_tests::make_flash(l);
        CHECK(gen3::national_dex(f) == 0);
        const size_t at = gen3_tests::sector_at(f, 1, 0);
        f[at + 0x1A] = 0xDA;
        gen3_tests::seal_sector(f, at, l);
        CHECK(gen3::national_dex(f) == 1);
    }
    CHECK(gen3::national_dex(std::vector<uint8_t>(gen3::kFlashSize, 0xFF)) == -1);
    // Only Box, only Ruby and Sapphire, only without the National Pokédex (or unreadable), only signed in.
    CHECK(box_national_dex_warning("pokeboxrs", "pokeruby", 0, true) && box_national_dex_warning("pokeboxrs", "pokesapphire", -1, true));
    CHECK(!box_national_dex_warning("pokeboxrs", "pokeruby", 1, true) && !box_national_dex_warning("pokeboxrs", "pokeruby", 0, false));
    CHECK(!box_national_dex_warning("pokeboxrs", "pokeemerald", 0, true) && !box_national_dex_warning("pokecolosseum", "pokeruby", 0, true));
    // The Game Boy Advance screen: beside the TV at a whole multiple when there is room, never over it.
    const TvLayout l = tv_layout(1920, 1040, 124);
    const StageRect g = gba_beside_tv(l, 1920, 1040, 24);
    CHECK(g.w == 480 && g.h == 320 && g.x >= l.tv.x + l.tv.w + 24 && g.x + g.w <= 1920 - 24);
    const TvLayout narrow = tv_layout(1280, 680, 124);
    const StageRect n = gba_beside_tv(narrow, 1280, 680, 24);
    CHECK(n.w > 0 && n.h > 0 && std::abs(n.w * 2 - n.h * 3) <= 2);
    const TvLayout tiny = tv_layout(900, 680, 124);
    const StageRect t = gba_beside_tv(tiny, 900, 680, 24);
    CHECK(t.w > 0 && t.x >= tiny.screen.x && t.x + t.w <= tiny.screen.x + tiny.screen.w); // over the TV's corner
    // Its shell and label stay inside the page and off the TV; on the TV's corner, inside its screen.
    auto inside = [](const StageRect& a, double x, double y, double w, double h) {
        return a.x >= x - 1e-9 && a.y >= y - 1e-9 && a.x + a.w <= x + w + 1e-9 && a.y + a.h <= y + h + 1e-9;
    };
    for (const auto& [lay, scr, w, h] : {std::tuple{l, g, 1920.0, 1040.0}, std::tuple{narrow, n, 1280.0, 680.0}, std::tuple{tiny, t, 900.0, 680.0}}) {
        const GbaShellPlace p = gba_shell_place(scr, lay, w, h);
        CHECK(inside(p.body, 0, 0, w, h) && p.body.w >= scr.w && p.body.h >= scr.h);
        CHECK(inside(scr, p.body.x, p.body.y, p.body.w, p.body.h));
        const bool on_tv = scr.x < lay.tv.x + lay.tv.w && scr.y < lay.tv.y + lay.tv.h;
        if (on_tv) CHECK(inside(p.body, lay.screen.x, lay.screen.y, lay.screen.w, lay.screen.h) && !p.label);
        else CHECK(p.body.x >= lay.tv.x + lay.tv.w || p.body.y >= lay.tv.y + lay.tv.h);
        if (p.label) CHECK(p.label_y > 0 && p.label_y < p.body.y);
    }
    // Its restart button: always there, inside the page, clear of the screen, the TV and the label's
    // text; at the right end of the label, a little above the shell; as wide as the label leaves.
    auto meets = [](const StageRect& a, const StageRect& b) {
        return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
    };
    const TvLayout small = tv_layout(1280, 720, 124 * 2.0 / 3); // the smallest page, and one maximised
    const TvLayout big = tv_layout(1920, 1000, 124 * 0.926);
    const StageRect gs = gba_beside_tv(small, 1280, 720, 24 * 2.0 / 3), gb = gba_beside_tv(big, 1920, 1000, 24 * 0.926);
    for (const auto& [lay, scr, w, h, least] :
         {std::tuple{l, g, 1920.0, 1040.0, 33.0}, std::tuple{narrow, n, 1280.0, 680.0, 24.0}, std::tuple{tiny, t, 900.0, 680.0, 24.0},
          std::tuple{small, gs, 1280.0, 720.0, 24.0}, std::tuple{big, gb, 1920.0, 1000.0, 33.0}}) {
        const GbaShellPlace p = gba_shell_place(scr, lay, w, h, least);
        const double k = scr.w / 240;
        const StageRect b = p.button;
        CHECK(b.w > 0 && b.w == b.h && b.w >= std::round(20 * k) && inside(b, 0, 0, w, h));
        CHECK(!meets(b, scr));
        const bool on_tv = scr.x < lay.tv.x + lay.tv.w && scr.y < lay.tv.y + lay.tv.h;
        if (!on_tv) CHECK(!meets(b, lay.tv));
        else CHECK(inside(b, p.body.x, p.body.y, p.body.w, p.body.h)); // in the shell's band, on the TV's screen
        if (p.label) {
            CHECK(b.y + b.h < p.body.y && b.x + b.w <= p.body.x + p.body.w + 1e-9);
            CHECK(std::abs((b.y + b.h / 2) - p.label_y) <= 2 * k); // on the label's line
            CHECK(p.label_room >= 120 * k && p.label_x + p.label_room / 2 < b.x && p.label_x - p.label_room / 2 >= p.body.x - 1e-9);
        }
    }
    {
        const GbaShellPlace p = gba_shell_place(gs, small, 1280, 720, 24);
        CHECK(p.label && gs.w == 240 && p.button.w == 24 && p.button.x + 24 == p.body.x + p.body.w);
        const GbaShellPlace q = gba_shell_place(gb, big, 1920, 1000, 33);
        CHECK(q.label && gb.w == 480 && q.button.w == 40 && q.button.x + 40 == q.body.x + q.body.w);
        const GbaShellPlace r = gba_shell_place(gb, big, 1920, 1000, 200); // asked too large: 26 times the scale
        CHECK(r.button.w == 52 && r.button.y >= 0 && r.button.y + 52 < r.body.y);
    }
    // A screen pressed against the page's edge: the bands there shrink to nothing.
    const StageRect edge{1920 - 480, 1040 - 320, 480, 320};
    const GbaShellPlace e = gba_shell_place(edge, l, 1920, 1040);
    CHECK(e.body.x + e.body.w <= 1920 && e.body.y + e.body.h <= 1040 && e.body.y < edge.y);
    // Shown alone: in the black beside the 4:3 picture, lower right, whole multiple; else on the picture.
    const ScreenRect f = fit_picture(320, 240, 1920, 1080);
    const StageRect tv{f.x, f.y, f.w, f.h};
    const StageRect s = gba_in_solo(tv, 1920, 1080, 16);
    CHECK(s.w == 208 && s.h == 139 && s.x >= tv.x + tv.w && s.x + s.w == 1920 - 16 && s.y + s.h == 1080 - 16);
    const StageRect wide = gba_in_solo(tv, 2560, 1080, 16); // room for a whole multiple
    CHECK(wide.w == 720 && wide.h == 480 && wide.x >= tv.x + tv.w);
    const StageRect s2 = gba_in_solo(StageRect{0, 0, 1440, 1080}, 1440, 1080, 16);
    CHECK(s2.w == 360 && s2.x + s2.w == 1440 - 16 && s2.y + s2.h == 1080 - 16);
}

// A GameCube game's memory card file in the Saves tab: import (the disc's own, whole, a backup of the
// one before first, never while in use), export under Dolphin's name, what the file says; the
// Pokémon Center reminder's rule.
inline void test_memory_card_import_export() {
    g_test = "memory card import and export";
    using namespace app::dolphin;
    app::DataPaths paths{fresh_dir("gci-import")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    app::InstalledGame box, red;
    box.game.id = "pokeboxrs";
    box.game.platform = "gc";
    box.game.gba_port_games = {"pokeruby"};
    box.game.discs = {{"Box (Europe)", "GPXP01", 1, "", 0}, {"Box (USA)", "GPXE01", 1, "", 0}};
    box.disc_id = "GPXP01";
    red.game.id = "pokered";
    red.game.platform = "gb";
    lib.set_installed({box, red});
    const std::string id = lib.cartridge_save("pokeboxrs");
    const fs::path dir = fresh_dir("gci-files");
    const auto first = fake_gci("GPXP", "01", "pokemon_rs_memory_box", 3, 0x11);
    const auto second = fake_gci("GPXP", "01", "pokemon_rs_memory_box", 3, 0x22);
    write_bytes(dir / "first.gci", first);
    write_bytes(dir / "second.gci", second);
    // The disc on the shelf decides; with its ID unknown, any disc of the game.
    CHECK((save_disc_ids(box) == std::vector<std::string>{"GPXP01"}));
    app::InstalledGame unknown = box;
    unknown.disc_id.clear();
    CHECK((save_disc_ids(unknown) == std::vector<std::string>{"GPXP01", "GPXE01"}));
    // A first import: no backup (nothing was there).
    fs::path backup;
    CHECK(lib.import_own_save("pokeboxrs", dir / "first.gci", save_disc_ids(box), &err, &backup) == app::SaveEdit::Ok);
    bool read = false;
    CHECK(platform::read_bytes(lib.canonical_path(id), &read) == first && read && backup.empty());
    CHECK(lib.record(id)->imported_from == "first.gci");
    CHECK(lib.cartridge_save("pokeboxrs") == id && lib.saves_for_game("pokeboxrs").empty()); // still its one own save
    // A second: the first becomes the newest backup.
    CHECK(lib.import_own_save("pokeboxrs", dir / "second.gci", save_disc_ids(box), &err, &backup) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(id), &read) == second && !backup.empty() && platform::read_bytes(backup, &read) == first);
    CHECK(lib.list_backups(id).size() == 1);
    // Refused, and nothing changes: another region's disc, another game, a damaged file, not a .gci, in use, not a GameCube game.
    write_bytes(dir / "usa.gci", fake_gci("GPXE", "01", "pokemon_rs_memory_box", 3, 0x33));
    CHECK(lib.import_own_save("pokeboxrs", dir / "usa.gci", save_disc_ids(box), &err, &backup) == app::SaveEdit::WrongGame);
    CHECK(lib.import_own_save("pokeboxrs", dir / "usa.gci", save_disc_ids(unknown), &err, &backup) == app::SaveEdit::Ok); // either disc
    CHECK(lib.import_own_save("pokeboxrs", dir / "second.gci", save_disc_ids(box), &err, &backup) == app::SaveEdit::Ok);
    write_bytes(dir / "colo.gci", fake_gci("GC6E", "01", "pokemon_colosseum", 3, 0x44));
    write_bytes(dir / "maker.gci", fake_gci("GPXP", "8P", "pokemon_rs_memory_box", 3, 0x44));
    CHECK(lib.import_own_save("pokeboxrs", dir / "colo.gci", save_disc_ids(box), &err, nullptr) == app::SaveEdit::WrongGame);
    CHECK(lib.import_own_save("pokeboxrs", dir / "maker.gci", save_disc_ids(box), &err, nullptr) == app::SaveEdit::WrongGame);
    auto damaged = second;
    damaged[0x39] = 2;
    write_bytes(dir / "damaged.gci", damaged);
    CHECK(lib.import_own_save("pokeboxrs", dir / "damaged.gci", save_disc_ids(box), &err, nullptr) == app::SaveEdit::WrongSize);
    write_bytes(dir / "save.sav", std::vector<uint8_t>(0x8000, 1));
    CHECK(lib.import_own_save("pokeboxrs", dir / "save.sav", save_disc_ids(box), &err, nullptr) == app::SaveEdit::WrongSize);
    CHECK(lib.import_own_save("pokeboxrs", dir / "missing.gci", save_disc_ids(box), &err, nullptr) == app::SaveEdit::Unreadable);
    CHECK(lib.import_own_save("pokered", dir / "second.gci", {"GPXP01"}, &err, nullptr) == app::SaveEdit::WrongGame);
    CHECK(lib.acquire(id, "pokeboxrs-1", fresh_dir("gci-session") / "x.gci"));
    CHECK(lib.import_own_save("pokeboxrs", dir / "first.gci", save_disc_ids(box), &err, nullptr) == app::SaveEdit::Locked);
    lib.release(id);
    CHECK(platform::read_bytes(lib.canonical_path(id), &read) == second);
    // Export: the file as it is, under Dolphin's own name.
    CHECK(lib.export_save(id, dir / "out.gci", &err) == app::SaveEdit::Ok && platform::read_bytes(dir / "out.gci", &read) == second);
    CHECK(gci_export_name(second, "Pokémon Box") == "01-GPXP-pokemon_rs_memory_box.gci");
    CHECK(gci_export_name(std::vector<uint8_t>(10), "Pokémon Box: Ruby/Sapphire") == "Pokémon Box_ Ruby_Sapphire.gci");
    CHECK(gci_export_name(damaged, "Box") == "Box.gci");
    // What it says: blocks, comment, time written.
    auto described = second;
    const uint32_t comment_at = 0x100, secs = 86400u * 366 + 3600 * 13 + 60 * 5; // 2001-01-01 13:05
    for (int i = 0; i < 4; i++) {
        described[0x3C + i] = (uint8_t)(comment_at >> (24 - 8 * i));
        described[0x28 + i] = (uint8_t)(secs >> (24 - 8 * i));
    }
    const std::string l1 = "Pokemon Box", l2 = "Memory Box   ";
    std::fill(described.begin() + 64 + comment_at, described.begin() + 64 + comment_at + 64, (uint8_t)0);
    std::copy(l1.begin(), l1.end(), described.begin() + 64 + comment_at);
    std::copy(l2.begin(), l2.end(), described.begin() + 64 + comment_at + 32);
    const GciInfo info = gci_info(described);
    CHECK(info.whole && info.blocks == 3 && info.comment == "Pokemon Box · Memory Box" && info.modified == "2001-01-01 13:05");
    CHECK(!gci_info(damaged).whole && gci_info({}).blocks == 0);
    // The reminder: a GameCube game that takes a Game Boy Advance, one in port 2, not turned off.
    CHECK(center_reminder(box.game, true, false));
    CHECK(!center_reminder(box.game, false, false) && !center_reminder(box.game, true, true));
    app::CatalogGame stadium;
    stadium.platform = "n64";
    stadium.gba_port_games = {"pokeruby"};
    CHECK(!center_reminder(stadium, true, false) && !center_reminder(red.game, true, false));
    // Its "Don't show again", kept in config.json (off when the file is older than it).
    app::Config cfg;
    cfg.profile_name = "Ash";
    cfg.center_reminder_off = true;
    const fs::path cfg_file = fresh_dir("center-config") / "config.json";
    CHECK(app::save_config(cfg_file, cfg, &err));
    app::Config back;
    CHECK(app::load_config(cfg_file, &back, &err) && back.center_reminder_off);
    write_file(cfg_file, "{\"version\":1,\"profileName\":\"Ash\"}");
    CHECK(app::load_config(cfg_file, &back, &err) && !back.center_reminder_off);
}

// A GameCube game's two windows: each pad's keys only to its own window, the Game Boy Advance
// window's menu keys taken. Keys are matched by the DirectInput code Dolphin reads.
inline void test_gamecube_window_keys() {
    g_test = "gamecube window keys";
    using app::GcFront;
    // The codes: letters, the number pad (Num Lock on or off), arrows (extended), Shift and Ctrl.
    CHECK(app::dinput_key('X') == 0x2D && app::dinput_key('M') == 0x32 && app::dinput_key('1') == 0x02 && app::dinput_key('0') == 0x0B);
    CHECK(app::dinput_key(0x68) == 0x48 && app::dinput_key(0x26) == 0xC8 && app::dinput_key(0x0D) == 0x1C && app::dinput_key(0x6F) == 0xB5);
    CHECK(app::dinput_key(0x10) == 0x2A && app::dinput_key(0xA0) == 0x2A && app::dinput_key(0xA1) == 0x36);
    CHECK(app::dinput_key(0x11) == 0x1D && app::dinput_key(0xA2) == 0x1D && app::dinput_key(0xA3) == 0x9D);
    CHECK(app::dinput_key(0x7B) == 0x58 && app::dinput_key(0x7C) == -1 && app::dinput_key(0) == -1);
    CHECK(app::dinput_key_of_scan(0x48, false) == 0x48 && app::dinput_key_of_scan(0x48, true) == 0xC8 && app::dinput_key_of_scan(0x5D, true) == app::kDikApps);
    CHECK(app::dinput_key(0x5D) == app::kDikApps && app::dinput_key(0x79) == app::kDikF10);
    app::KeyBits tv{}, gba{};
    for (int vk : {(int)'X', 0x26 /*Up*/, 0x10 /*Shift*/, 0x11 /*Ctrl*/, (int)'B'}) app::set_pad_key(tv, vk);
    for (int vk : {(int)'M', 0x68 /*Num8*/, 0x64 /*Num4*/, (int)'B'}) app::set_pad_key(gba, vk); // B in both: never taken
    CHECK(app::key_bit(tv, 0x2D) && !app::key_bit(tv, 0x32) && !app::key_bit(tv, 0) && !app::key_bit(tv, 300));
    // The generic Shift and Ctrl hold both left and right keys.
    CHECK(app::key_bit(tv, 0x2A) && app::key_bit(tv, 0x36) && app::key_bit(tv, 0x1D) && app::key_bit(tv, 0x9D));
    bool f10 = false;
    auto take = [&](int code, bool down, bool shift, GcFront f) { return app::take_gc_window_key(code, down, shift, f, tv, gba, f10); };
    const int X = 0x2D, M = 0x32, B = 0x30, Q = 0x10, up = 0xC8, num8 = 0x48, num4 = 0x4B, left = 0xCB;
    // The TV in front: the Game Boy Advance's presses are taken, its own and other keys go on.
    CHECK(take(M, true, false, GcFront::Tv) && take(num8, true, false, GcFront::Tv));
    CHECK(!take(X, true, false, GcFront::Tv) && !take(up, true, false, GcFront::Tv) && !take(B, true, false, GcFront::Tv));
    CHECK(!take(Q, true, false, GcFront::Tv) && !take(app::kDikApps, true, false, GcFront::Tv) && !take(app::kDikF10, true, true, GcFront::Tv));
    // Num Lock off: number pad 8 and 4 send VK_UP and VK_LEFT but their scan codes are not extended:
    // still the Game Boy Advance's D-pad (taken with the TV in front), never the GameCube's arrows.
    CHECK(take(app::dinput_key_of_scan(0x48, false), true, false, GcFront::Tv) && take(app::dinput_key_of_scan(0x4B, false), true, false, GcFront::Tv));
    CHECK(!take(app::dinput_key_of_scan(0x48, false), true, false, GcFront::Gba) && !take(num4, true, false, GcFront::Gba));
    // The real arrows are the GameCube's (extended): kept from the Game Boy Advance; left is no pad's.
    CHECK(take(app::dinput_key_of_scan(0x48, true), true, false, GcFront::Gba) && !take(left, true, false, GcFront::Gba));
    // Right Shift or Ctrl count as the GameCube's Shift or Ctrl.
    CHECK(take(0x36, true, false, GcFront::Gba) && take(0x9D, true, false, GcFront::Gba) && !take(0x36, true, false, GcFront::Tv));
    // Releases always go on (a key pressed before the focus moved must not stay down).
    CHECK(!take(M, false, false, GcFront::Tv) && !take(X, false, false, GcFront::Gba));
    // The Game Boy Advance in front: the GameCube pad's presses are taken, its own go on.
    CHECK(take(X, true, false, GcFront::Gba) && take(up, true, false, GcFront::Gba));
    CHECK(!take(M, true, false, GcFront::Gba) && !take(B, true, false, GcFront::Gba) && !take(0x64 /*F13*/, true, false, GcFront::Gba));
    // Its menu keys: the Menu key (press and release), Shift+F10 and that F10's release.
    CHECK(take(app::kDikApps, true, false, GcFront::Gba) && take(app::kDikApps, false, false, GcFront::Gba));
    CHECK(!take(app::kDikF10, true, false, GcFront::Gba) && !f10); // F10 alone goes on
    CHECK(take(app::kDikF10, true, true, GcFront::Gba) && f10);
    CHECK(take(app::kDikF10, true, false, GcFront::Gba) && f10); // its repeat, Shift let go first
    CHECK(take(app::kDikF10, false, false, GcFront::Gba) && !f10);
    CHECK(!take(app::kDikF10, false, false, GcFront::Gba));
    // Any F10 release clears a held Shift+F10, whichever window is in front (only the Game Boy
    // Advance's own release is taken).
    CHECK(take(app::kDikF10, true, true, GcFront::Gba) && f10);
    CHECK(!take(app::kDikF10, false, false, GcFront::None) && !f10);
    CHECK(take(app::kDikF10, true, true, GcFront::Gba) && f10);
    CHECK(!take(app::kDikF10, false, false, GcFront::Tv) && !f10);
    CHECK(!take(app::kDikF10, true, false, GcFront::Gba) && !f10); // so the next F10 alone goes on
    CHECK(!take(M, true, false, GcFront::None) && !take(app::kDikApps, true, false, GcFront::None));
    // No Game Boy Advance in port 2: an empty key set, nothing kept from the TV.
    const app::KeyBits none{};
    CHECK(!app::take_gc_window_key(M, true, false, GcFront::Tv, tv, none, f10) && !app::take_gc_window_key(num8, true, false, GcFront::Tv, tv, none, f10));
}

// An import of a memory card file the library cannot record: nothing changes (the file it had back,
// no new backup).
inline void test_memory_card_import_undone() {
    g_test = "memory card import undone";
    using namespace app::dolphin;
    app::DataPaths paths{fresh_dir("gci-import-undo")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    app::InstalledGame box;
    box.game.id = "pokeboxrs";
    box.game.platform = "gc";
    box.game.discs = {{"Box (Europe)", "GPXP01", 1, "", 0}};
    box.disc_id = "GPXP01";
    lib.set_installed({box});
    const std::string id = lib.cartridge_save("pokeboxrs");
    const fs::path dir = fresh_dir("gci-undo-files");
    const auto first = fake_gci("GPXP", "01", "pokemon_rs_memory_box", 3, 0x11);
    const auto second = fake_gci("GPXP", "01", "pokemon_rs_memory_box", 3, 0x22);
    write_bytes(dir / "first.gci", first);
    write_bytes(dir / "second.gci", second);
    // With no file before: the import is taken back, no file left.
    fs::path tmp = paths.library();
    tmp += ".tmp";
    fs::create_directories(tmp); // library.json's temporary name taken by a folder: it cannot be written
    fs::path backup;
    CHECK(lib.import_own_save("pokeboxrs", dir / "first.gci", save_disc_ids(box), &err, &backup) == app::SaveEdit::WriteFailed);
    CHECK(!fs::exists(lib.canonical_path(id)) && lib.list_backups(id).empty() && lib.record(id)->imported_from.empty());
    fs::remove_all(tmp);
    CHECK(lib.import_own_save("pokeboxrs", dir / "first.gci", save_disc_ids(box), &err, &backup) == app::SaveEdit::Ok);
    // With a file before: it is back as it was, and no backup was added.
    fs::create_directories(tmp);
    CHECK(lib.import_own_save("pokeboxrs", dir / "second.gci", save_disc_ids(box), &err, &backup) == app::SaveEdit::WriteFailed);
    bool read = false;
    CHECK(platform::read_bytes(lib.canonical_path(id), &read) == first && read);
    CHECK(lib.list_backups(id).empty() && lib.record(id)->imported_from == "first.gci");
    fs::remove_all(tmp);
    app::SaveLibrary disk(paths);
    disk.load(&err);
    CHECK(disk.record(id)->imported_from == "first.gci");
}

// The host ended while Dolphin had written the memory card under another name than the lock's, and
// with a Game Boy Advance save in port 2: the next start of that slot sets both aside before the
// folder goes, and leaves out a copy that is only a save as the library has it.
inline void test_slot_keeps_every_card() {
    g_test = "slot keeps every card";
    using namespace app::dolphin;
    const auto old_card = fake_gci("GC6E", "01", "pokemon_colosseum", 48, 0x11);
    const auto new_card = fake_gci("GC6E", "01", "pokemon_colosseum", 48, 0x33);
    const std::vector<uint8_t> gba(0x20000, 0x5A);
    app::DataPaths paths{fresh_dir("gc-slot")};
    std::string err;
    {
        app::SaveLibrary lib(paths);
        lib.load(&err);
        app::InstalledGame colo, ruby;
        colo.game.id = "pokecolosseum";
        colo.game.platform = "gc";
        ruby.game.id = "pokeruby";
        ruby.game.platform = "gba";
        lib.set_installed({colo, ruby});
        app::RomEntry e;
        e.path = "gba/Pokemon Ruby.gba";
        e.size = 1;
        e.mtime = "1";
        e.game_id = "pokeruby";
        lib.set_rom_scan("roms", {e});
        const std::string id = lib.cartridge_save("pokecolosseum");
        write_bytes(lib.canonical_path(id), old_card);
        const fs::path user = paths.sessions() / "pokecolosseum-1" / "User";
        CHECK(lib.acquire(id, "pokecolosseum-1", memcard_dir(user) / "pokecolosseum.gci"));
        write_bytes(memcard_dir(user) / "01-GC6E-pokemon_colosseum.gci", new_card);
        write_bytes(memcard_dir(user) / "copy.gci", old_card);
        write_bytes(gba_saves_dir(user) / "Pokemon Ruby-2.sav", gba);
    }
    app::SaveLibrary again(paths);
    CHECK(again.load(&err).empty()); // the locked name was never written
    CHECK(app::clear_session_slot(again, "pokecolosseum", "pokecolosseum-1", &err));
    CHECK(!fs::exists(paths.sessions() / "pokecolosseum-1"));
    const auto cards = again.list_quarantined("pokecolosseum");
    CHECK(cards.size() == 1 && platform::read_bytes(cards[0].file) == new_card);
    const auto saves = again.list_quarantined("pokeruby");
    CHECK(saves.size() == 1 && platform::read_bytes(saves[0].file) == gba);
}

} // namespace dolphin_tests
