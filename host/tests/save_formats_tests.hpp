// What the library stores from a working copy, for every save layout, at the end of a session and
// when the next start finishes a store that was cut short. Each row is one working copy; the two
// columns are what each path does with it today. Where they differ the row says why. The rows are
// driven through the library's own calls only (commit_all, load, the imports, recover_quarantined
// and the summaries cache), so they hold whatever the library looks like inside.
// Included by test_main.cpp (make_sram, kRed, make_gen2, engine_clock, clock_block, fresh_dir,
// fake_game, write_bytes come from there; make_flash from gen3_tests, fake_gci from dolphin_tests,
// GameDefinitionsFor from game_definition_tests).
#pragma once

#include <ctime>

#include "app/Gen2Save.hpp"
#include "app/Gen3Save.hpp"
#include "app/Json.hpp"
#include "app/N64Stage.hpp"
#include "app/SaveSummaries.hpp"

namespace save_formats_tests {

using namespace pv;
namespace n64 = app::n64;
namespace gen2 = app::gen2;
namespace gen3 = app::gen3;

// The clock every row runs at, and an older one for clocks already kept.
constexpr int64_t kNow = 1765000000;
constexpr int64_t kOld = 1700000000;

inline std::tm local_of(int64_t unix_time) {
    const std::time_t t = (std::time_t)unix_time;
    std::tm out{};
#ifdef _WIN32
    localtime_s(&out, &t);
#else
    localtime_r(&t, &out);
#endif
    return out;
}
inline std::vector<uint8_t> join(std::vector<uint8_t> a, const std::vector<uint8_t>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}
// mGBA's clock footer as the library writes it at `when`.
inline std::vector<uint8_t> footer(int64_t when) { return gen3::footer_at(when, local_of(when)); }
// The block a clock file becomes at kNow.
inline std::vector<uint8_t> block_of(const std::vector<uint8_t>& rtc) {
    std::vector<uint8_t> b;
    gen2::block_from_clock_file(rtc, kNow, &b);
    return b;
}
inline std::vector<uint8_t> pattern(size_t n, uint8_t seed) {
    std::vector<uint8_t> v(n);
    for (size_t i = 0; i < n; i++) v[i] = (uint8_t)(i * 13 + seed);
    return v;
}

enum class Out {
    Stored,  // the library's save now holds the expected bytes, and the save counts as played
    Kept,    // nothing stored, nothing set aside: the library's save is as it was
    Refused, // the session's store failed: the library's save is as it was
    Aside,   // the next start could not finish: the library's save is as it was, the copy is set aside
};
inline const char* out_name(Out o) {
    return o == Out::Stored ? "stored" : o == Out::Kept ? "kept" : o == Out::Refused ? "refused" : "aside";
}

struct Row {
    std::string name, game;
    std::vector<uint8_t> before; // the library's save; empty: none yet
    std::string working;         // the working copy's file name in the session folder
    bool stage = false;          // instead: the stage's copy of a Transfer Pak cartridge
    int port = 0;
    bool written = true; // false: the game left no working copy
    std::vector<uint8_t> copy;
    std::vector<uint8_t> rtc; // the clock file beside the copy; empty: none
    bool rtc_unreadable = false; // the clock file is there but cannot be read
    bool loose = false;       // a save in no cartridge (a second copy of a running game)
    bool uninstalled = false; // the game is in the catalogue but not installed now
    bool missing_game = false; // the game is not in the catalogue
    Out commit = Out::Stored;
    std::vector<uint8_t> committed; // Stored: the library's bytes after the session
    Out recovery = Out::Stored;
    std::vector<uint8_t> recovered; // Stored: the library's bytes; Aside: the set-aside file's
    std::string aside_name;         // Aside: the set-aside file's name
};

// The host game a staged cartridge belongs to.
inline std::string pak_host(const std::string& game) {
    return game == "pokegold" || game == "pokesilver" || game == "pokecrystal" ? "pokestadium2" : "pokestadium";
}
inline fs::path working_path(const fs::path& sdir, const Row& row) {
    return row.stage ? n64::stage_plan(sdir, pak_host(row.game)).cart_save : sdir / "saves" / row.working;
}

// Catalogue for the row: the shipped games, less the row's game when it is missing. The file is
// read once: reading it twice for each row was most of the time of these tests.
inline std::vector<app::CatalogGame> catalogue_for(const Row& row) {
    static const std::vector<app::CatalogGame> shipped = app::parse_games_json(platform::read_text(games_json_path), nullptr);
    std::vector<app::CatalogGame> games = shipped;
    if (row.missing_game)
        games.erase(std::remove_if(games.begin(), games.end(), [&](const app::CatalogGame& g) { return g.id == row.game; }),
                    games.end());
    return games;
}

// A library with the row's save in place; returns its id.
inline std::string set_up(app::SaveLibrary& lib, const Row& row) {
    std::string err;
    CHECK(lib.load(&err).empty());
    lib.set_installed({fake_game(row.game)});
    std::string id = lib.cartridge_save(row.game);
    if (row.loose) CHECK(lib.create_loose_save(row.game, &id, &err) == app::SaveEdit::Ok);
    if (row.uninstalled) lib.set_installed({});
    if (!row.before.empty()) write_bytes(lib.canonical_path(id), row.before);
    return id;
}
inline void put_copy(const fs::path& working, const Row& row) {
    fs::create_directories(working.parent_path());
    if (row.written) write_bytes(working, row.copy);
    if (!row.rtc.empty()) write_bytes(app::rtc_companion(working), row.rtc);
    if (row.rtc_unreadable) fs::permissions(app::rtc_companion(working), fs::perms::none);
}
inline std::vector<uint8_t> bytes_or_none(const fs::path& p) {
    std::error_code ec;
    return fs::is_regular_file(p, ec) ? platform::read_bytes(p) : std::vector<uint8_t>();
}

// The end of the session: the library stores the working copy.
inline void run_commit(const Row& row, int n) {
    const std::string what = row.name + " (commit)";
    const app::DataPaths paths{fresh_dir(("formats-commit-" + std::to_string(n)).c_str())};
    app::SaveLibrary lib(paths);
    const std::string id = set_up(lib, row);
    lib.set_unix_clock([] { return kNow; });
    const fs::path working = working_path(paths.sessions() / "s-1", row);
    put_copy(working, row);
    // The pages' summaries, read before the session: after it they show the save as stored. The
    // real clock: the copy may be stored within the same tick as the save written above, at the same size.
    app::SaveSummaries cache;
    (void)cache.save(lib, id);
    app::CommitResult r;
    {
        const GameDefinitionsFor these(catalogue_for(row));
        r = lib.commit_all({app::SaveUse{id, working, row.port}});
    }
    const std::vector<uint8_t> now = bytes_or_none(lib.canonical_path(id));
    const bool played = !lib.record(id)->last_played.empty();
    const Out got = !r.ok ? Out::Refused : played ? Out::Stored : Out::Kept;
    CHECK_MSG(got == row.commit, what + ": " + out_name(got) + " " + r.error);
    CHECK_MSG(now == (row.commit == Out::Stored ? row.committed : row.before), what + ": the library's bytes");
    const app::SaveSummary& seen = cache.save(lib, id);
    const app::SaveSummary direct = app::summarize_file(lib.canonical_path(id));
    CHECK_MSG(seen.has_data == direct.has_data && seen.valid == direct.valid && seen.gen1 == direct.gen1 &&
                  seen.gen3 == direct.gen3 && seen.info.name == direct.info.name && seen.info.hours == direct.info.hours,
              what + ": the summary");
    // A loose save made for a second copy is taken back only while it never stored anything.
    if (row.loose) {
        std::string err;
        const app::SaveEdit d = lib.discard_new_save(id, &err);
        CHECK_MSG(d == (now.empty() ? app::SaveEdit::Ok : app::SaveEdit::WrongGame), what + ": discard_new_save");
    }
}

// The host ended while it stored this copy: the next start finishes it, or sets the copy aside.
inline void run_recovery(const Row& row, int n) {
    const std::string what = row.name + " (recovery)";
    const app::DataPaths paths{fresh_dir(("formats-recovery-" + std::to_string(n)).c_str())};
    std::string id, err;
    const fs::path working = working_path(paths.sessions() / "s-1", row);
    {
        app::SaveLibrary lib(paths);
        id = set_up(lib, row);
        CHECK(lib.acquire_all({app::SaveUse{id, working, row.port}}, "s-1", nullptr, &err) == app::LockResult::Ok);
        put_copy(working, row);
    }
    // As a host that ended between two replacements leaves library.json: the lock marked as being stored.
    app::Json j = app::Json::parse(platform::read_text(paths.library()));
    app::Json locks = app::Json::object();
    for (const auto& [sid, l] : j["locks"].members()) {
        app::Json marked = l;
        marked.set("storing", true);
        locks.set(sid, marked);
    }
    j.set("locks", locks);
    CHECK(platform::write_text_atomic(paths.library(), j.dump(), &err));
    const GameDefinitionsFor these(catalogue_for(row));
    app::SaveLibrary again(paths);
    again.set_unix_clock([] { return kNow; });
    const std::vector<fs::path> aside = again.load(&err);
    const std::vector<uint8_t> now = bytes_or_none(again.canonical_path(id));
    const bool played = !again.record(id)->last_played.empty();
    const Out got = !aside.empty() ? Out::Aside : played ? Out::Stored : Out::Kept;
    CHECK_MSG(got == row.recovery, what + ": " + out_name(got));
    CHECK_MSG(now == (row.recovery == Out::Stored ? row.recovered : row.before), what + ": the library's bytes");
    if (row.recovery == Out::Aside && aside.size() == 1) {
        CHECK_MSG(platform::path_utf8(aside[0].filename()) == row.aside_name,
                  what + ": set aside as " + platform::path_utf8(aside[0].filename()));
        CHECK_MSG(platform::read_bytes(aside[0]) == row.recovered, what + ": the set-aside bytes");
    }
    CHECK_MSG(!again.is_locked(id), what + ": still locked");
}

inline std::vector<Row> rows() {
    std::vector<Row> t;
    auto add = [&](Row r) { t.push_back(std::move(r)); };

    // --- Gen 1 ------------------------------------------------------------------------------
    const std::vector<uint8_t> red = make_sram(kRed, 1, 1, 2, 3), red2 = make_sram(kRed, 2, 4, 5, 6);
    std::vector<uint8_t> red_bad = red2;
    red_bad[app::gen1::kChecksum] ^= 0xFF;
    add({.name = "gen1 changed", .game = "pokered", .before = red, .working = "pokered.sav", .copy = red2,
         .committed = red2, .recovered = red2});
    add({.name = "gen1 first save", .game = "pokered", .working = "pokered.sav", .copy = red2, .committed = red2,
         .recovered = red2});
    // The session stores what the game wrote; the next start only stores a whole save.
    add({.name = "gen1 bad checksum", .game = "pokered", .before = red, .working = "pokered.sav", .copy = red_bad,
         .committed = red_bad, .recovery = Out::Aside, .recovered = red_bad, .aside_name = "pokered.sav"});
    add({.name = "gen1 short file", .game = "pokered", .before = red, .working = "pokered.sav", .copy = pattern(100, 1),
         .committed = pattern(100, 1), .recovery = Out::Aside, .recovered = pattern(100, 1), .aside_name = "pokered.sav"});
    add({.name = "gen1 empty file", .game = "pokered", .before = red, .working = "pokered.sav", .copy = {},
         .commit = Out::Refused, .recovery = Out::Aside, .recovered = {}, .aside_name = "pokered.sav"});
    add({.name = "gen1 no copy", .game = "pokered", .before = red, .working = "pokered.sav", .written = false,
         .commit = Out::Kept, .recovery = Out::Kept});
    add({.name = "gen1 loose save", .game = "pokered", .working = "pokered-2.sav", .copy = red2, .loose = true,
         .committed = red2, .recovered = red2});
    add({.name = "gen1 loose save never saved", .game = "pokered", .working = "pokered-2.sav", .written = false,
         .loose = true, .commit = Out::Kept, .recovery = Out::Kept});
    add({.name = "gen1 not installed now", .game = "pokeblue", .before = red, .working = "pokeblue.sav", .copy = red2,
         .uninstalled = true, .committed = red2, .recovered = red2});

    // --- Gen 2 and its clock ----------------------------------------------------------------
    const std::vector<uint8_t> gold = make_gen2(false), gold2 = make_gen2(false, 0x11), crystal2 = make_gen2(true, 0x22);
    std::vector<uint8_t> gold_bad = gold2;
    gold_bad[0x2010] ^= 0x01;
    const std::vector<uint8_t> kept_block = clock_block(9);
    std::vector<uint8_t> gambatte;
    for (int i = 0; i < 8; i++) gambatte.push_back((uint8_t)((uint64_t)(kNow - 3 * 86400) >> (8 * i)));
    // The session adds the clock from the .rtc beside the copy; the next start stores the copy alone.
    add({.name = "gold with gambatte clock", .game = "pokegold", .before = join(gold, kept_block), .working = "pokegold.sav",
         .copy = gold2, .rtc = gambatte, .committed = join(gold2, block_of(gambatte)), .recovered = gold2});
    add({.name = "crystal with engine clock", .game = "pokecrystal", .before = join(make_gen2(true), kept_block),
         .working = "pokecrystal.sav", .copy = crystal2, .rtc = engine_clock(), .committed = join(crystal2, block_of(engine_clock())),
         .recovered = crystal2});
    add({.name = "gold no clock file", .game = "pokegold", .before = join(gold, kept_block), .working = "pokegold.sav",
         .copy = gold2, .committed = gold2, .recovered = gold2});
    add({.name = "gold clock file not a clock", .game = "pokegold", .before = join(gold, kept_block),
         .working = "pokegold.sav", .copy = gold2, .rtc = {1, 2, 3}, .committed = gold2, .recovered = gold2});
#ifndef _WIN32 // a file nobody may read: only on Linux, where permissions stop the owner
    add({.name = "gold clock file unreadable", .game = "pokegold", .before = join(gold, kept_block),
         .working = "pokegold.sav", .copy = gold2, .rtc = gambatte, .rtc_unreadable = true, .commit = Out::Refused,
         .recovered = gold2});
#endif
    add({.name = "gold damaged", .game = "pokegold", .before = join(gold, kept_block), .working = "pokegold.sav",
         .copy = gold_bad, .rtc = gambatte, .committed = join(gold_bad, block_of(gambatte)), .recovered = gold_bad});

    // --- Transfer Pak cartridges ------------------------------------------------------------
    std::vector<uint8_t> red_scratch = red;
    red_scratch[0x10] ^= 0x5A; // what Stadium writes at every boot
    add({.name = "pak gen1 changed", .game = "pokered", .before = red, .stage = true, .port = 1, .copy = red2,
         .committed = red2, .recovered = red2});
    // The session leaves out what Stadium writes at every boot; the next start stores the copy.
    add({.name = "pak gen1 boot bytes only", .game = "pokered", .before = red, .stage = true, .port = 1,
         .copy = red_scratch, .commit = Out::Kept, .recovered = red_scratch});
    add({.name = "pak gen1 damaged", .game = "pokered", .before = red, .stage = true, .port = 1, .copy = red_bad,
         .commit = Out::Refused, .recovery = Out::Aside, .recovered = red_bad, .aside_name = "pokestadium.z64.sav"});
    add({.name = "pak gen1 no copy", .game = "pokered", .before = red, .stage = true, .port = 1, .written = false,
         .commit = Out::Refused, .recovery = Out::Kept});
    add({.name = "pak gold keeps the library's clock", .game = "pokegold", .before = join(gold, kept_block), .stage = true,
         .port = 1, .copy = gold2, .committed = join(gold2, kept_block), .recovered = join(gold2, kept_block)});
    add({.name = "pak gold no clock kept", .game = "pokegold", .before = gold, .stage = true, .port = 1, .copy = gold2,
         .committed = gold2, .recovered = gold2});
    add({.name = "pak gold no save yet", .game = "pokegold", .stage = true, .port = 1, .copy = gold2,
         .commit = Out::Refused, .recovery = Out::Aside, .recovered = gold2, .aside_name = "pokegold-sram-only.sav"});
    add({.name = "pak gold damaged", .game = "pokegold", .before = join(gold, kept_block), .stage = true, .port = 1,
         .copy = gold_bad, .commit = Out::Refused, .recovery = Out::Aside, .recovered = gold_bad,
         .aside_name = "pokegold-damaged.sav"});
    add({.name = "pak crystal in stadium 2", .game = "pokecrystal", .before = join(make_gen2(true), kept_block), .stage = true,
         .port = 1, .copy = crystal2, .committed = join(crystal2, kept_block), .recovered = join(crystal2, kept_block)});
    // The session takes the port, the next start the stage's path: the two facts apart.
    add({.name = "port 1 outside the stage", .game = "pokegold", .before = join(gold, kept_block), .working = "cart.sav",
         .port = 1, .copy = gold2, .committed = gold2, .recovered = gold2});
    add({.name = "port 1 outside the stage damaged", .game = "pokegold", .before = join(gold, kept_block),
         .working = "cart.sav", .port = 1, .copy = gold_bad, .commit = Out::Refused, .recovered = gold_bad});
    add({.name = "stage path on port 0", .game = "pokegold", .before = join(gold, kept_block), .stage = true,
         .copy = gold2, .committed = join(gold2, kept_block), .recovered = join(gold2, kept_block)});
    add({.name = "stage path on port 0 damaged", .game = "pokegold", .before = join(gold, kept_block), .stage = true,
         .copy = gold_bad, .committed = join(gold_bad, kept_block), .recovery = Out::Aside, .recovered = gold_bad,
         .aside_name = "pokegold-damaged.sav"});

    // --- Game Boy Advance flash -------------------------------------------------------------
    const std::vector<uint8_t> ruby = gen3_tests::make_flash(gen3::Layout::RubySapphire, "MAY", 1, 2, 3, 6),
                               ruby2 = gen3_tests::make_flash(gen3::Layout::RubySapphire, "MAY", 4, 5, 6, 7),
                               fire = gen3_tests::make_flash(gen3::Layout::FireRedLeafGreen, "RED", 1, 2, 3, 6),
                               fire2 = gen3_tests::make_flash(gen3::Layout::FireRedLeafGreen, "RED", 4, 5, 6, 7),
                               erased(gen3::kFlashSize, 0xFF);
    std::vector<uint8_t> ruby_bad = ruby2;
    ruby_bad[14 * gen3::kSectorSize + 0x500] ^= 0x01;
    const std::vector<uint8_t> ruby_kept = join(ruby, footer(kOld));
    add({.name = "ruby changed", .game = "pokeruby", .before = ruby_kept, .working = "pokeruby.sav", .copy = ruby2,
         .committed = join(ruby2, footer(kNow)), .recovered = join(ruby2, footer(kNow))});
    add({.name = "ruby changed with a footer", .game = "pokeruby", .before = ruby_kept, .working = "pokeruby.sav",
         .copy = join(ruby2, footer(kOld - 50)), .committed = join(ruby2, footer(kNow)), .recovered = join(ruby2, footer(kNow))});
    // The session leaves an unchanged flash; the next start stores it with the clock of now.
    add({.name = "ruby unchanged", .game = "pokeruby", .before = ruby_kept, .working = "pokeruby.sav", .copy = ruby,
         .commit = Out::Kept, .recovered = join(ruby, footer(kNow))});
    add({.name = "ruby erased with no save", .game = "pokeruby", .working = "pokeruby.sav", .copy = erased,
         .commit = Out::Kept, .recovery = Out::Aside, .recovered = erased, .aside_name = "pokeruby.sav"});
    add({.name = "ruby erased over a save", .game = "pokeruby", .before = ruby_kept, .working = "pokeruby.sav",
         .copy = erased, .commit = Out::Refused, .recovery = Out::Aside, .recovered = erased, .aside_name = "pokeruby.sav"});
    add({.name = "ruby damaged", .game = "pokeruby", .before = ruby_kept, .working = "pokeruby.sav", .copy = ruby_bad,
         .commit = Out::Refused, .recovery = Out::Aside, .recovered = ruby_bad, .aside_name = "pokeruby.sav"});
    add({.name = "ruby wrong size", .game = "pokeruby", .before = ruby_kept, .working = "pokeruby.sav",
         .copy = pattern(0x10000, 3), .commit = Out::Refused, .recovery = Out::Aside, .recovered = pattern(0x10000, 3),
         .aside_name = "pokeruby.sav"});
    add({.name = "firered changed with a footer", .game = "pokefirered", .before = fire, .working = "pokefirered.sav",
         .copy = join(fire2, footer(kOld)), .committed = fire2, .recovered = fire2});
    add({.name = "firered unchanged", .game = "pokefirered", .before = fire, .working = "pokefirered.sav", .copy = fire,
         .commit = Out::Kept, .recovered = fire});

    // A copy at a stage's cartridge path of a game that is no Game Boy cartridge: the session takes
    // it as the game wrote it, the next start through the form of its own format.
    add({.name = "ruby on the stage path", .game = "pokeruby", .before = ruby_kept, .stage = true, .copy = ruby2,
         .committed = ruby2, .recovered = join(ruby2, footer(kNow))});

    add({.name = "stadium on the stage path", .game = "pokestadium", .before = pattern(n64::kFlashSize, 7), .stage = true,
         .copy = pattern(n64::kFlashSize, 9), .committed = pattern(n64::kFlashSize, 9), .recovered = pattern(n64::kFlashSize, 9)});

    // --- Nintendo 64 FlashRAM (Stadium, and Snap's n64flash layout) -------------------------
    for (const std::string game : {"pokestadium", "pokesnap"}) {
        const std::vector<uint8_t> flash = pattern(n64::kFlashSize, 7), flash2 = pattern(n64::kFlashSize, 9),
                                   none(n64::kFlashSize, 0xFF);
        std::vector<uint8_t> outside = n64::srm_from_flash({});
        outside[0x10] = 0x00; // the game saved to its EEPROM, not its FlashRAM
        const std::string srm = game + ".srm";
        add({.name = game + " changed", .game = game, .before = flash, .working = srm, .copy = n64::srm_from_flash(flash2),
             .committed = flash2, .recovered = flash2});
        add({.name = game + " unchanged", .game = game, .before = flash, .working = srm, .copy = n64::srm_from_flash(flash),
             .commit = Out::Kept, .recovered = flash});
        add({.name = game + " erased with no save", .game = game, .working = srm, .copy = n64::srm_from_flash({}),
             .commit = Out::Kept, .recovered = none});
        // The session keeps the library's save; the next start stores the erased FlashRAM.
        add({.name = game + " saved outside the FlashRAM", .game = game, .before = flash, .working = srm, .copy = outside,
             .commit = Out::Kept, .recovered = none});
        add({.name = game + " srm of another size", .game = game, .before = flash, .working = srm, .copy = pattern(5000, 1),
             .commit = Out::Refused, .recovery = Out::Aside, .recovered = pattern(5000, 1), .aside_name = srm});
        add({.name = game + " flash copy", .game = game, .before = flash, .working = game + ".sav", .copy = flash2,
             .committed = flash2, .recovered = flash2});
        add({.name = game + " srm in capitals", .game = game, .before = flash, .working = game + ".SRM",
             .copy = n64::srm_from_flash(flash2), .committed = flash2, .recovered = flash2});
        // The session asks the core's size of an .srm; the next start the size of the save itself.
        add({.name = game + " srm holding the FlashRAM alone", .game = game, .before = flash, .working = srm, .copy = flash2,
             .commit = Out::Refused, .recovered = flash2});
    }

    // --- GameCube memory card file ----------------------------------------------------------
    const std::vector<uint8_t> gci = dolphin_tests::fake_gci("GC6E", "01", "pokemon_colosseum", 3, 0x31),
                               gci2 = dolphin_tests::fake_gci("GC6E", "01", "pokemon_colosseum", 3, 0x32);
    std::vector<uint8_t> gci_torn = gci2;
    gci_torn[0x39] = 4; // says four blocks, holds three
    const std::string card = "01-GC6E-pokemon_colosseum.gci";
    add({.name = "gci changed", .game = "pokecolosseum", .before = gci, .working = card, .copy = gci2, .committed = gci2,
         .recovered = gci2});
    add({.name = "gci unchanged", .game = "pokecolosseum", .before = gci, .working = card, .copy = gci, .commit = Out::Kept,
         .recovered = gci});
    add({.name = "gci damaged", .game = "pokecolosseum", .before = gci, .working = card, .copy = gci_torn,
         .commit = Out::Refused, .recovery = Out::Aside, .recovered = gci_torn, .aside_name = card});
    add({.name = "gci not a card file", .game = "pokecolosseum", .before = gci, .working = card, .copy = pattern(9000, 2),
         .commit = Out::Refused, .recovery = Out::Aside, .recovered = pattern(9000, 2), .aside_name = card});

    // --- Plain battery saves ----------------------------------------------------------------
    add({.name = "battery changed", .game = "pokepinball", .before = pattern(0x2000, 1), .working = "pokepinball.sav",
         .copy = pattern(0x2000, 2), .committed = pattern(0x2000, 2), .recovered = pattern(0x2000, 2)});
    add({.name = "battery any size", .game = "pokepinball", .before = pattern(0x2000, 1), .working = "pokepinball.sav",
         .copy = pattern(77, 2), .committed = pattern(77, 2), .recovered = pattern(77, 2)});
    add({.name = "battery unchanged", .game = "pokepinball", .before = pattern(0x2000, 1), .working = "pokepinball.sav",
         .copy = pattern(0x2000, 1), .committed = pattern(0x2000, 1), .recovered = pattern(0x2000, 1)});
    add({.name = "mini eeprom changed", .game = "pokepartymini", .before = pattern(0x2000, 4), .working = "Party.eep",
         .copy = pattern(0x2000, 5), .committed = pattern(0x2000, 5), .recovered = pattern(0x2000, 5)});
    // An empty EEPROM file: nothing for the session; the next start sets it aside.
    add({.name = "mini eeprom empty", .game = "pokepartymini", .before = pattern(0x2000, 4), .working = "Party.eep",
         .copy = {}, .commit = Out::Kept, .recovery = Out::Aside, .recovered = {}, .aside_name = "Party.eep"});

    // --- A game the catalogue does not have ---------------------------------------------------
    // The session stores the bytes as they are; the next start sets them aside unchanged.
    add({.name = "unknown game", .game = "pokered", .before = red, .working = "pokered.sav", .copy = red_bad,
         .missing_game = true, .committed = red_bad, .recovery = Out::Aside, .recovered = red_bad,
         .aside_name = "pokered.sav"});
    return t;
}

inline void test_commit_and_recovery_table() {
    const std::vector<Row> t = rows();
    for (size_t i = 0; i < t.size(); i++) {
        run_commit(t[i], (int)i);
        run_recovery(t[i], (int)i);
    }
}

// What each import takes, and what it stores.
inline void test_import_table() {
    const app::DataPaths paths{fresh_dir("formats-import")};
    app::SaveLibrary lib(paths);
    std::string err;
    CHECK(lib.load(&err).empty());
    lib.set_installed({fake_game("pokered"), fake_game("pokegold"), fake_game("pokeruby"), fake_game("pokefirered"),
                       fake_game("pokepinball"), fake_game("pokecolosseum"), fake_game("pokediamond")});
    const fs::path dir = paths.root / "in";
    struct Import {
        std::string game;
        std::vector<uint8_t> file;
        app::SaveEdit want;
        std::vector<uint8_t> stored; // Ok: the new save's bytes
    };
    const std::vector<uint8_t> red = make_sram(kRed, 3, 1, 1, 1), gold = make_gen2(false),
                               ruby = gen3_tests::make_flash(gen3::Layout::RubySapphire),
                               fire = gen3_tests::make_flash(gen3::Layout::FireRedLeafGreen);
    std::vector<uint8_t> short_block = clock_block(4);
    short_block.resize(gen2::kShortClockBlockSize);
    std::vector<uint8_t> sram, normalised;
    CHECK(gen2::split(join(gold, short_block), &sram, &normalised));
    std::vector<uint8_t> bad_footer = footer(kOld);
    bad_footer[1] = 0x13; // month 13: no clock
    std::vector<uint8_t> red_bad = red;
    red_bad[app::gen1::kChecksum] ^= 0xFF;
    const std::vector<Import> table = {
        {"pokered", red, app::SaveEdit::Ok, red},
        {"pokered", red_bad, app::SaveEdit::BadChecksum, {}},
        {"pokered", join(red, clock_block()), app::SaveEdit::WrongSize, {}},
        {"pokered", gold, app::SaveEdit::WrongGame, {}},
        {"pokered", pattern(100, 1), app::SaveEdit::WrongSize, {}},
        {"pokegold", join(gold, clock_block()), app::SaveEdit::Ok, join(gold, clock_block())},
        {"pokegold", join(gold, short_block), app::SaveEdit::Ok, join(gold, normalised)},
        {"pokegold", gold, app::SaveEdit::Ok, gold},
        {"pokeruby", join(ruby, footer(kOld)), app::SaveEdit::Ok, join(ruby, footer(kOld))},
        {"pokeruby", ruby, app::SaveEdit::Ok, ruby},
        {"pokeruby", join(ruby, bad_footer), app::SaveEdit::Ok, ruby},
        {"pokeruby", std::vector<uint8_t>(gen3::kFlashSize, 0xFF), app::SaveEdit::BadChecksum, {}},
        {"pokeruby", fire, app::SaveEdit::WrongGame, {}},
        {"pokeruby", red, app::SaveEdit::WrongSize, {}},
        {"pokefirered", join(fire, footer(kOld)), app::SaveEdit::Ok, fire},
        // A battery save, kept byte for byte at any size from 1 byte to 2 MiB.
        {"pokepinball", pattern(0x8000, 1), app::SaveEdit::Ok, pattern(0x8000, 1)},
        {"pokepinball", pattern(0x2000, 1), app::SaveEdit::Ok, pattern(0x2000, 1)},
        {"pokediamond", pattern(512 * 1024, 7), app::SaveEdit::Ok, pattern(512 * 1024, 7)},
        {"pokediamond", red, app::SaveEdit::Ok, red},
        {"pokediamond", pattern(1, 2), app::SaveEdit::Ok, pattern(1, 2)},
        {"pokediamond", {}, app::SaveEdit::WrongSize, {}},
        {"pokediamond", pattern((size_t)app::kMaxBatteryImport, 3), app::SaveEdit::Ok, pattern((size_t)app::kMaxBatteryImport, 3)},
        {"pokediamond", pattern((size_t)app::kMaxBatteryImport + 1, 3), app::SaveEdit::WrongSize, {}},
        {"pokecolosseum", red, app::SaveEdit::WrongGame, {}},
    };
    for (size_t i = 0; i < table.size(); i++) {
        const Import& im = table[i];
        const fs::path file = dir / ("import-" + std::to_string(i) + ".sav");
        write_bytes(file, im.file);
        std::string id;
        const app::SaveEdit got = lib.import_save(im.game, file, &id, &err);
        CHECK_MSG(got == im.want, "import row " + std::to_string(i) + " of " + im.game);
        if (got == app::SaveEdit::Ok && im.want == app::SaveEdit::Ok)
            CHECK_MSG(platform::read_bytes(lib.canonical_path(id)) == im.stored, "import row " + std::to_string(i) + " bytes");
    }
    // A DeSmuME .dsv: the save with its 122-byte footer, both kept.
    const std::vector<uint8_t> dsv = join(pattern(512 * 1024, 9), pattern(122, 4));
    write_bytes(dir / "diamond.dsv", dsv);
    std::string dsv_id;
    CHECK(lib.import_save("pokediamond", dir / "diamond.dsv", &dsv_id, &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(dsv_id)) == dsv);
    // A refusal says why.
    err.clear();
    write_bytes(dir / "empty.sav", {});
    CHECK(lib.import_save("pokediamond", dir / "empty.sav", &dsv_id, &err) == app::SaveEdit::WrongSize);
    CHECK_MSG(!err.empty(), "an empty file's refusal has no reason");
    err.clear();
    CHECK(lib.import_save("pokered", dir / "diamond.dsv", &dsv_id, &err) == app::SaveEdit::WrongSize);
    CHECK_MSG(!err.empty(), "a wrong size's refusal has no reason");
    // A memory card file: only a whole one of its disc.
    const std::vector<std::string> discs = {"GC6E01"};
    const std::vector<uint8_t> gci = dolphin_tests::fake_gci("GC6E", "01", "pokemon_colosseum", 2, 0x41);
    std::vector<uint8_t> torn = gci;
    torn[0x39] = 3;
    write_bytes(dir / "torn.gci", torn);
    CHECK(lib.import_own_save("pokecolosseum", dir / "torn.gci", discs, &err) == app::SaveEdit::WrongSize);
    write_bytes(dir / "other.gci", dolphin_tests::fake_gci("GXXE", "01", "x", 2, 0x41));
    CHECK(lib.import_own_save("pokecolosseum", dir / "other.gci", discs, &err) == app::SaveEdit::WrongGame);
    write_bytes(dir / "card.gci", gci);
    CHECK(lib.import_own_save("pokecolosseum", dir / "card.gci", discs, &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(lib.cartridge_save("pokecolosseum"))) == gci);
    CHECK(lib.import_own_save("pokered", dir / "card.gci", discs, &err) == app::SaveEdit::WrongGame);
}

// A Nintendo 64 game's own save from a file: the core's .srm replaces it (the one before kept in
// Backups) and goes out as the .srm again; a file with no FlashRAM in it, a FlashRAM file alone (its
// byte order differs between emulators), or one of another size is refused with nothing changed.
inline void test_n64_import() {
    const app::DataPaths paths{fresh_dir("formats-n64-import")};
    app::SaveLibrary lib(paths);
    std::string err, id;
    CHECK(lib.load(&err).empty());
    lib.set_installed({fake_game("pokestadium"), fake_game("pokesnap"), fake_game("pokered")});
    const fs::path dir = paths.root / "in";
    fs::create_directories(dir);
    const std::vector<uint8_t> flash = pattern(n64::kFlashSize, 9); // the library's form
    const std::vector<uint8_t> srm = n64::srm_from_flash(flash);
    const std::vector<uint8_t> cart(srm.begin() + n64::kFlashOffset, srm.end()); // the FlashRAM as the cartridge holds it
    const std::string own = lib.cartridge_save("pokestadium");
    CHECK(!own.empty());

    write_bytes(dir / "Pokemon Stadium (USA).srm", srm);
    CHECK(lib.import_save("pokestadium", dir / "Pokemon Stadium (USA).srm", &id, &err) == app::SaveEdit::Ok);
    CHECK(id == own && platform::read_bytes(lib.canonical_path(own)) == flash);
    CHECK(lib.record(own)->imported_from == "Pokemon Stadium (USA).srm");
    // Out as the .srm, which goes back in unchanged.
    CHECK(lib.export_save(own, dir / "out.srm", &err) == app::SaveEdit::Ok && platform::read_bytes(dir / "out.srm") == srm);
    CHECK(lib.import_save("pokestadium", dir / "out.srm", &id, &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(own)) == flash);

    // Another game, in any case of the name; the one before is a backup.
    const std::vector<uint8_t> flash2 = pattern(n64::kFlashSize, 4);
    const std::vector<uint8_t> srm2 = n64::srm_from_flash(flash2);
    write_bytes(dir / "snap.SRM", srm2);
    fs::path backup;
    CHECK(lib.import_own_save("pokesnap", dir / "snap.SRM", {}, &err, &backup) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(lib.cartridge_save("pokesnap"))) == flash2 && backup.empty());
    write_bytes(dir / "snap2.srm", srm);
    CHECK(lib.import_own_save("pokesnap", dir / "snap2.srm", {}, &err, &backup) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(lib.cartridge_save("pokesnap"))) == flash);
    CHECK(!backup.empty() && platform::read_bytes(backup) == flash2);
    // Data beside the FlashRAM in an .srm, which the game never writes: only the FlashRAM is kept.
    std::vector<uint8_t> busy = srm2;
    busy[0x10] = 0x12;
    write_bytes(dir / "busy.srm", busy);
    CHECK(lib.import_save("pokesnap", dir / "busy.srm", &id, &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(lib.cartridge_save("pokesnap"))) == flash2);

    // Refused, the save as it was.
    struct Refused {
        std::string name;
        std::vector<uint8_t> bytes;
        app::SaveEdit want;
    };
    std::vector<uint8_t> outside = n64::srm_from_flash({});
    outside[0x20] = 0x42; // saved in EEPROM only
    const std::vector<Refused> refused = {
        {"game.eep", std::vector<uint8_t>(0x800, 0x11), app::SaveEdit::WrongGame},
        {"game.sra", std::vector<uint8_t>(0x8000, 0x11), app::SaveEdit::WrongGame},
        {"game.mpk", std::vector<uint8_t>(0x8000, 0x11), app::SaveEdit::WrongGame},
        {"erased.srm", n64::srm_from_flash({}), app::SaveEdit::WrongGame},
        {"outside.srm", outside, app::SaveEdit::WrongGame},
        {"cart.fla", cart, app::SaveEdit::BadChecksum},
        {"CART.FLA", cart, app::SaveEdit::BadChecksum},
        {"short.fla", std::vector<uint8_t>(0x10000, 1), app::SaveEdit::BadChecksum},
        {"flash.sav", flash2, app::SaveEdit::BadChecksum},
        {"flash.bin", cart, app::SaveEdit::BadChecksum},
        {"short.srm", std::vector<uint8_t>(srm.begin(), srm.end() - 4), app::SaveEdit::WrongSize},
        {"odd.sav", std::vector<uint8_t>(0x8000, 1), app::SaveEdit::WrongSize},
    };
    for (const Refused& r : refused) {
        write_bytes(dir / r.name, r.bytes);
        CHECK_MSG(lib.import_save("pokestadium", dir / r.name, &id, &err) == r.want, r.name + ": " + err);
        CHECK_MSG(!err.empty(), r.name);
        CHECK_MSG(platform::read_bytes(lib.canonical_path(own)) == flash, r.name);
    }
    // Another name for the core's save is the core's save.
    write_bytes(dir / "copy.sav", srm2);
    CHECK(lib.import_save("pokestadium", dir / "copy.sav", &id, &err) == app::SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(own)) == flash2);
    // While the game runs, nothing changes.
    CHECK(lib.acquire(own, "s-1", paths.root / "w.srm"));
    CHECK(lib.import_save("pokestadium", dir / "Pokemon Stadium (USA).srm", &id, &err) == app::SaveEdit::Locked);
    CHECK(platform::read_bytes(lib.canonical_path(own)) == flash2);
    // A Game Boy game takes no .srm of a Nintendo 64 game.
    CHECK(lib.import_save("pokered", dir / "Pokemon Stadium (USA).srm", &id, &err) == app::SaveEdit::WrongSize);
}

// A set-aside copy kept as a new save: a Game Boy Advance one only whole, with the clock of now;
// any other with the clock set aside beside it.
inline void test_set_aside_table() {
    struct Aside {
        std::string game, file;
        std::vector<uint8_t> copy, rtc;
        app::SaveEdit want;
        std::vector<uint8_t> stored;
    };
    const std::vector<uint8_t> gold = make_gen2(false, 0x21), ruby = gen3_tests::make_flash(gen3::Layout::RubySapphire),
                               fire = gen3_tests::make_flash(gen3::Layout::FireRedLeafGreen);
    std::vector<uint8_t> gambatte;
    for (int i = 0; i < 8; i++) gambatte.push_back((uint8_t)((uint64_t)(kNow - 86400) >> (8 * i)));
    const std::vector<Aside> table = {
        {"pokegold", "pokegold.sav", gold, gambatte, app::SaveEdit::Ok, join(gold, block_of(gambatte))},
        {"pokegold", "pokegold.sav", gold, {}, app::SaveEdit::Ok, gold},
        {"pokeruby", "pokeruby.sav", join(ruby, footer(kOld)), {}, app::SaveEdit::Ok, join(ruby, footer(kNow))},
        {"pokeruby", "pokeruby.sav", std::vector<uint8_t>(gen3::kFlashSize, 0xFF), {}, app::SaveEdit::BadChecksum, {}},
        {"pokefirered", "pokefirered.sav", join(fire, footer(kOld)), {}, app::SaveEdit::Ok, fire},
        {"pokestadium", "pokestadium.sav", pattern(n64::kFlashSize, 3), {}, app::SaveEdit::WrongGame, {}},
        {"pokepinball", "pokepinball.sav", pattern(55, 3), {}, app::SaveEdit::Ok, pattern(55, 3)},
    };
    for (size_t i = 0; i < table.size(); i++) {
        const Aside& a = table[i];
        const app::DataPaths paths{fresh_dir(("formats-aside-" + std::to_string(i)).c_str())};
        app::SaveLibrary lib(paths);
        std::string err, id;
        CHECK(lib.load(&err).empty());
        lib.set_installed({fake_game(a.game)});
        lib.set_unix_clock([] { return kNow; });
        const fs::path dir = paths.quarantine() / "s-1-20250101-000000";
        write_file(dir / "INFO.txt", "save=gone\ninstance=s-1\nquarantined=2025-01-01 00:00\n");
        write_bytes(dir / a.file, a.copy);
        if (!a.rtc.empty()) write_bytes(app::rtc_companion(dir / a.file), a.rtc);
        const app::SaveEdit got = lib.recover_quarantined(dir, &id, &err);
        CHECK_MSG(got == a.want, "set-aside row " + std::to_string(i) + ": " + err);
        if (got == app::SaveEdit::Ok && a.want == app::SaveEdit::Ok)
            CHECK_MSG(platform::read_bytes(lib.canonical_path(id)) == a.stored, "set-aside row " + std::to_string(i) + " bytes");
    }
}

// What a working copy becomes when it is set aside after a crash or a forced turn off.
inline void test_quarantine_table() {
    struct Aside {
        std::string game;
        bool stage;
        std::string working;
        std::vector<uint8_t> before, copy;
        std::string name;
        std::vector<uint8_t> kept;
    };
    const std::vector<uint8_t> flash = pattern(n64::kFlashSize, 5), gold = make_gen2(false), gold2 = make_gen2(false, 0x33),
                               block = clock_block(7);
    std::vector<uint8_t> gold_bad = gold2;
    gold_bad[0x2010] ^= 0x01;
    const std::vector<Aside> table = {
        {"pokestadium", false, "pokestadium.srm", {}, n64::srm_from_flash(flash), "pokestadium.sav", flash},
        {"pokesnap", false, "Snap.srm", {}, n64::srm_from_flash(flash), "pokesnap.sav", flash},
        {"pokestadium", false, "pokestadium.srm", {}, pattern(700, 1), "pokestadium.srm", pattern(700, 1)},
        {"pokegold", true, "", join(gold, block), gold2, "pokegold.sav", join(gold2, block)},
        {"pokegold", true, "", {}, gold2, "pokegold-sram-only.sav", gold2},
        {"pokegold", true, "", join(gold, block), gold_bad, "pokegold-damaged.sav", gold_bad},
        {"pokered", true, "", {}, make_sram(kRed, 1, 1, 1, 1), "pokestadium.z64.sav", make_sram(kRed, 1, 1, 1, 1)},
        {"pokepinball", false, "pinball.sav", {}, pattern(99, 1), "pinball.sav", pattern(99, 1)},
    };
    for (size_t i = 0; i < table.size(); i++) {
        const Aside& a = table[i];
        const std::string what = "quarantine row " + std::to_string(i);
        const app::DataPaths paths{fresh_dir(("formats-quarantine-" + std::to_string(i)).c_str())};
        app::SaveLibrary lib(paths);
        std::string err;
        CHECK(lib.load(&err).empty());
        lib.set_installed({fake_game(a.game)});
        const std::string id = lib.cartridge_save(a.game);
        if (!a.before.empty()) write_bytes(lib.canonical_path(id), a.before);
        const fs::path sdir = paths.sessions() / "s-1";
        const fs::path working = a.stage ? n64::stage_plan(sdir, pak_host(a.game)).cart_save : sdir / "saves" / a.working;
        fs::create_directories(working.parent_path());
        write_bytes(working, a.copy);
        const fs::path got = lib.quarantine(id, "s-1", working, &err);
        CHECK_MSG(platform::path_utf8(got.filename()) == a.name, what + ": " + platform::path_utf8(got.filename()));
        CHECK_MSG(!got.empty() && platform::read_bytes(got) == a.kept, what + ": bytes");
        CHECK_MSG(bytes_or_none(lib.canonical_path(id)) == a.before, what + ": the library's save");
    }
}

// A Trading Card Game save, made up: its signature, a player's name, the card collection and the
// saved game in the first bank, sealed by its byte sum, and its backup copy in the third.
inline std::vector<uint8_t> tcg_save(int medals, int hours, int minutes, int owned_cards) {
    std::vector<uint8_t> ram(0x8000, 0);
    ram[0] = 0x04, ram[1] = 0x21, ram[2] = 0x05;
    const uint8_t name[] = {0x03, 0x3C, 0x03, 0x64, 0x03, 0x8E, 0x03, 0x6C, 0x62}; // "Mark2"
    std::copy(std::begin(name), std::end(name), ram.begin() + 0x10);
    for (size_t bank : {(size_t)0, (size_t)0x4000}) {
        for (size_t id = 0; id < 0x100; id++) ram[bank + 0x100 + id] = id >= 1 && (int)id <= owned_cards ? (uint8_t)(id % 3) : 0x80;
        uint8_t* b = &ram[bank + 0x1800];
        b[0] = 0x08, b[1] = 0x00, b[2] = 0xB3, b[3] = 0x00;
        b[8] = (uint8_t)medals, b[9] = 4, b[10] = 30, b[11] = 15, b[12] = (uint8_t)minutes, b[13] = (uint8_t)hours, b[14] = (uint8_t)(hours >> 8);
        for (size_t i = 15; i < 0xB3 + 8; i++) b[i] = (uint8_t)(i * 5);
        uint16_t sum = 0;
        for (size_t i = 0; i < 0xB3; i++) sum = (uint16_t)(sum + b[8 + i]);
        b[4] = (uint8_t)sum, b[5] = (uint8_t)(sum >> 8);
    }
    return ram;
}

inline void test_tcg_read() {
    auto ram = tcg_save(5, 300, 7, 200);
    app::SaveSummary s;
    CHECK(app::read_tcg(ram, &s));
    CHECK(s.tcg && s.medals == 5 && s.cards == 200 && s.info.hours == 300 && s.info.minutes == 7 && s.info.seconds == 15);
    CHECK(s.info.name == "Mark2");
    const app::SaveSummary sum = app::summarize_bytes(ram, "tcg");
    CHECK(sum.has_data && sum.valid && sum.tcg && sum.info.name == "Mark2" && sum.cards == 200 && !sum.gen1);
    // The first copy damaged: the backup copy is read, with its own card collection.
    ram[0x1800 + 0x40] ^= 1;
    ram[0x4100 + 201] = 1;
    CHECK(app::read_tcg(ram, &s) && s.cards == 201);
    // Both damaged: a save that cannot be read; a value the game never writes is none read either.
    ram[0x5800 + 0x40] ^= 1;
    app::SaveSummary none;
    CHECK(!app::read_tcg(ram, &none) && !none.tcg);
    const app::SaveSummary broken = app::summarize_bytes(ram, "tcg");
    CHECK(broken.has_data && !broken.valid);
    CHECK(!app::read_tcg(tcg_save(9, 1, 2, 3), &none));
    CHECK(!app::read_tcg(tcg_save(1, 1, 60, 3), &none));
    // The clock stops at 999 hours: more is none read.
    CHECK(app::read_tcg(tcg_save(1, 999, 59, 3), &s) && s.info.hours == 999);
    CHECK(!app::read_tcg(tcg_save(1, 1000, 0, 3), &none));
    // Read from the backup copy, the name (kept once, in the first bank) is shown only when whole.
    ram = tcg_save(5, 300, 7, 200);
    ram[0x1800 + 0x40] ^= 1;
    CHECK(app::read_tcg(ram, &s) && s.info.name == "Mark2" && s.info.hours == 300);
    ram[0x13] = 0x07; // a letter code outside the game's table
    s = app::SaveSummary{};
    CHECK(app::read_tcg(ram, &s) && s.info.name.empty() && s.info.hours == 300 && s.medals == 5);
    ram[0x10] = 0x00; // no name at all
    s = app::SaveSummary{};
    CHECK(app::read_tcg(ram, &s) && s.info.name.empty());
    // The first copy whole, the same odd byte is shown as "?", as the game's own copy is read.
    ram = tcg_save(5, 300, 7, 200);
    ram[0x13] = 0x07;
    CHECK(app::read_tcg(ram, &s) && s.info.name == "M?rk2");
    // A character outside the game's table is "?"; a name stops at 00.
    ram = tcg_save(0, 0, 1, 0);
    ram[0x10] = 0x03, ram[0x11] = 0x30, ram[0x12] = 0x07, ram[0x13] = 0x70, ram[0x14] = 0x60, ram[0x15] = 0x00, ram[0x16] = 0x03;
    CHECK(app::read_tcg(ram, &s) && s.info.name == "A? 0");
    // Not its signature or size: not read.
    ram[1] = 0x22;
    CHECK(!app::read_tcg(ram, &none));
    CHECK(!app::read_tcg(std::vector<uint8_t>(0x2000, 0), &none));
    // Started but never saved: no save, by this layout as by any.
    std::vector<uint8_t> fresh(0x8000, 0);
    fresh[0] = 0x04, fresh[1] = 0x21, fresh[2] = 0x05, fresh[0x100] = 0x80;
    CHECK(!app::summarize_bytes(fresh, "tcg").has_data);
    // The second game's saves are not read as the first's.
    const app::SaveSummary two = app::summarize_bytes(tcg_save(5, 300, 7, 200), "battery");
    CHECK(two.has_data && !two.valid && !two.tcg);
}

// The core's .srm against fixed bytes, not against the code's own conversion: EEPROM (0x800), four
// Controller Paks (0x8000 each), SRAM (0x8000), then the FlashRAM (0x20000), 296,960 bytes. The
// library keeps the FlashRAM with each 32-bit word's bytes reversed, as real saves show: the core's
// 7F 01 45 4B at 0x815C of a Stadium FlashRAM is 4B 45 01 7F in the library's copy of the same save.
inline void test_n64_byte_order() {
    CHECK(n64::kSrmSize == 296960 && n64::kFlashSize == 0x20000);
    CHECK(n64::kFlashOffset == 0x800 + 4 * 0x8000 + 0x8000 && n64::kFlashOffset == 0x28800);
    std::vector<uint8_t> srm(296960, 0x00);
    std::fill(srm.begin() + 0x28800, srm.end(), 0xFF);
    const uint8_t first[] = {0x01, 0x02, 0x03, 0x04}, last[] = {0xA1, 0xB2, 0xC3, 0xD4}, mid[] = {0x7F, 0x01, 0x45, 0x4B};
    std::copy(std::begin(first), std::end(first), srm.begin() + 0x28800);
    std::copy(std::begin(mid), std::end(mid), srm.begin() + 0x28800 + 0x815C);
    std::copy(std::begin(last), std::end(last), srm.end() - 4);
    std::vector<uint8_t> flash;
    CHECK(n64::flash_from_srm(srm, &flash) && flash.size() == 0x20000);
    CHECK(flash[0] == 0x04 && flash[1] == 0x03 && flash[2] == 0x02 && flash[3] == 0x01 && flash[4] == 0xFF);
    CHECK(flash[0x815C] == 0x4B && flash[0x815D] == 0x45 && flash[0x815E] == 0x01 && flash[0x815F] == 0x7F);
    CHECK(flash[0x1FFFC] == 0xD4 && flash[0x1FFFD] == 0xC3 && flash[0x1FFFE] == 0xB2 && flash[0x1FFFF] == 0xA1);
    // The import takes that form, and the export puts the bytes back where the core has them.
    std::string err;
    std::vector<uint8_t> in = srm;
    CHECK(app::n64_import_form("Pokemon Stadium (USA).srm", &in, &err) == app::ImportCheck::Ok && in == flash);
    const std::vector<uint8_t> out = n64::srm_from_flash(flash);
    CHECK(out.size() == 296960 && std::equal(std::begin(first), std::end(first), out.begin() + 0x28800));
    CHECK(std::equal(std::begin(last), std::end(last), out.end() - 4));
}

// An import undone (the library cannot be written) takes away only a backup it made: when the save
// it replaced was the newest backup already, that backup stays.
inline void test_own_import_undo_keeps_backup() {
    const app::DataPaths paths{fresh_dir("formats-own-undo")};
    app::SaveLibrary lib(paths);
    std::string err, id;
    CHECK(lib.load(&err).empty());
    lib.set_installed({fake_game("pokestadium")});
    const std::string own = lib.cartridge_save("pokestadium");
    const fs::path dir = paths.root / "in";
    fs::create_directories(dir);
    const std::vector<uint8_t> flash1 = pattern(n64::kFlashSize, 1), flash2 = pattern(n64::kFlashSize, 2);
    write_bytes(dir / "one.srm", n64::srm_from_flash(flash1));
    write_bytes(dir / "two.srm", n64::srm_from_flash(flash2));
    CHECK(lib.import_save("pokestadium", dir / "one.srm", &id, &err) == app::SaveEdit::Ok);
    CHECK(lib.backup_before_session(own, &err) && lib.list_backups(own).size() == 1); // the save is the newest backup
    fs::path tmp = paths.library();
    tmp += ".tmp";
    fs::create_directories(tmp); // library.json's temporary name taken by a folder: it cannot be written
    fs::path backup;
    CHECK(lib.import_own_save("pokestadium", dir / "two.srm", {}, &err, &backup) == app::SaveEdit::WriteFailed);
    CHECK(platform::read_bytes(lib.canonical_path(own)) == flash1);
    auto kept = lib.list_backups(own);
    CHECK(kept.size() == 1 && platform::read_bytes(kept.back().path) == flash1);
    // A backup made by the import is taken away again.
    fs::remove_all(tmp);
    CHECK(lib.import_own_save("pokestadium", dir / "two.srm", {}, &err, &backup) == app::SaveEdit::Ok);
    fs::create_directories(tmp);
    CHECK(lib.import_own_save("pokestadium", dir / "one.srm", {}, &err, &backup) == app::SaveEdit::WriteFailed);
    kept = lib.list_backups(own);
    CHECK(kept.size() == 1 && platform::read_bytes(kept.back().path) == flash1);
    CHECK(platform::read_bytes(lib.canonical_path(own)) == flash2);
    fs::remove_all(tmp);
}

// Each Game Boy Color and Game Boy Advance layout reads a save of its own: trainer, play time and,
// on the Game Boy Color, badges.
inline void test_summary_by_layout_reads() {
    for (bool crystal : {false, true}) {
        const std::vector<uint8_t> gold = make_gen2(crystal);
        const char* own = crystal ? "crystal" : "goldsilver";
        const app::SaveSummary s = app::summarize_bytes(gold, own);
        CHECK_MSG(s.has_data && s.valid && !s.gen1 && !s.gen3 && !s.plain && s.info.name == "GOLD" && s.info.badges == 11 &&
                      s.info.hours == 258 && s.info.minutes == 7 && s.info.seconds == 9,
                  own);
        CHECK_MSG(!app::summarize_bytes(gold, crystal ? "goldsilver" : "crystal").valid, own);
        CHECK_MSG(!app::summarize_bytes(gold, "gen1").valid, own);
    }
    const std::pair<gen3::Layout, const char*> kinds[] = {{gen3::Layout::RubySapphire, "rubysapphire"},
                                                          {gen3::Layout::Emerald, "emerald"},
                                                          {gen3::Layout::FireRedLeafGreen, "fireredleafgreen"}};
    for (const auto& [l, key] : kinds) {
        const std::vector<uint8_t> f = gen3_tests::make_flash(l, "MAY", 12, 34, 56);
        const app::SaveSummary s = app::summarize_bytes(f, key);
        CHECK_MSG(s.has_data && s.valid && s.gen3 && !s.gen1 && !s.plain && s.info.name == "MAY" && s.info.hours == 12 &&
                      s.info.minutes == 34 && s.info.seconds == 56,
                  key);
        for (const auto& [other, other_key] : kinds)
            if (other != l) CHECK_MSG(!app::summarize_bytes(f, other_key).valid, std::string(key) + " as " + other_key);
        CHECK_MSG(!app::summarize_bytes(f, "goldsilver").valid, key);
    }
}

// A save is read by its game's layout, never told from its bytes: a plain 32 KiB battery save that
// passes Gen 1's checksum shows no trainer; a Gen 2 save is no Red save.
inline void test_summary_by_layout() {
    const std::vector<uint8_t> red = make_sram(kRed, 0x03, 4, 5, 6);
    CHECK(app::summarize_bytes(red).valid); // told from its bytes, as for a game not known
    const app::SaveSummary as_red = app::summarize_bytes(red, "gen1");
    CHECK(as_red.valid && as_red.gen1 && as_red.info.name == "RED" && as_red.info.badges == 2);
    for (const char* layout : {"battery", "tcg", "stadium", "n64flash", "gamecube", "diamondpearl", "goldsilver", "crystal", "emerald"}) {
        const app::SaveSummary s = app::summarize_bytes(red, layout);
        CHECK_MSG(s.has_data && !s.valid && !s.gen1 && !s.gen3 && s.info.name.empty() && s.info.badges == 0, layout);
        // A layout with no reader holds a plain save of its size; one with a reader that fails it is unreadable.
        const bool no_reader = std::string(layout) == "battery" || std::string(layout) == "stadium" ||
                               std::string(layout) == "n64flash" || std::string(layout) == "gamecube";
        CHECK_MSG(s.plain == no_reader && (!no_reader || s.bytes == red.size()), layout);
    }
    CHECK(!as_red.plain && !app::summarize_bytes(red).plain);
    CHECK(!app::summarize_bytes(std::vector<uint8_t>(0x8000, 0xFF), "battery").plain);
    // Blank bytes are no save, whatever the layout.
    for (const char* layout : {"battery", "gen1", "n64flash", "blackwhite"}) {
        CHECK_MSG(!app::summarize_bytes(std::vector<uint8_t>(0x8000, 0xFF), layout).has_data, layout);
        CHECK_MSG(!app::summarize_bytes(std::vector<uint8_t>(0x2000, 0x00), layout).has_data, layout);
    }
    CHECK(app::summarize_bytes(std::vector<uint8_t>{1, 2, 3}, "battery").has_data);
    // The library reads a save by its game's layout.
    const fs::path d = fresh_dir("summary_by_layout");
    app::DataPaths paths(d);
    app::SaveLibrary lib(paths);
    std::string err;
    CHECK(lib.load(&err).empty());
    lib.set_installed({fake_game("pokepinballrs"), fake_game("pokered")});
    const fs::path file = d / "plain.sav";
    write_bytes(file, red);
    std::string pin, r;
    CHECK(lib.import_save("pokepinballrs", file, &pin, &err) == app::SaveEdit::Ok);
    CHECK(lib.import_save("pokered", file, &r, &err) == app::SaveEdit::Ok);
    CHECK(lib.layout_of_save(pin) == "battery" && lib.layout_of_save(r) == "gen1");
    CHECK(lib.summarize(pin).has_data && !lib.summarize(pin).valid && lib.summarize(pin).plain);
    CHECK(lib.summarize(r).valid && lib.summarize(r).info.name == "RED");
    app::SaveSummaries cache;
    CHECK(cache.save(lib, pin).has_data && !cache.save(lib, pin).valid);
    CHECK(cache.save(lib, r).valid);
    // A copy of the file: read by the layout asked for.
    CHECK(!cache.file(lib, file, "battery").valid && cache.file(lib, file, "gen1").valid && cache.file(lib, file, "").valid);
}

// Battery saves are taken in at any size from one byte to the cap, byte for byte (a DS .dsv with its
// footer too), and go out as they came.
inline void test_battery_import_any_size() {
    const fs::path d = fresh_dir("battery_import");
    app::DataPaths paths(d);
    app::SaveLibrary lib(paths);
    std::string err;
    CHECK(lib.load(&err).empty());
    lib.set_installed({fake_game("pokepinball"), fake_game("pokediamond"), fake_game("pokepartymini")});
    struct Case {
        const char* game;
        size_t size;
    };
    for (const Case& c : {Case{"pokepinball", 0x2000}, Case{"pokepinball", 1}, Case{"pokepartymini", 0x2000},
                          Case{"pokediamond", 0x80000}, Case{"pokediamond", 0x80000 + 122}, Case{"pokediamond", 0x7A},
                          Case{"pokediamond", (size_t)app::kMaxBatteryImport}}) {
        std::vector<uint8_t> bytes(c.size);
        for (size_t i = 0; i < bytes.size(); i++) bytes[i] = (uint8_t)(i * 13 + 1);
        const fs::path in = d / "in.sav", out = d / "out.sav";
        write_bytes(in, bytes);
        std::string id;
        const std::string what = std::string(c.game) + " " + std::to_string(c.size);
        CHECK_MSG(lib.import_save(c.game, in, &id, &err) == app::SaveEdit::Ok, what + ": " + err);
        CHECK_MSG(platform::read_bytes(lib.canonical_path(id)) == bytes, what);
        CHECK_MSG(lib.export_save(id, out, &err) == app::SaveEdit::Ok && platform::read_bytes(out) == bytes, what);
    }
    const fs::path empty = d / "empty.sav", huge = d / "huge.sav";
    write_bytes(empty, {});
    write_bytes(huge, std::vector<uint8_t>((size_t)app::kMaxBatteryImport + 1, 1));
    std::string id;
    CHECK(lib.import_save("pokepinball", empty, &id, &err) == app::SaveEdit::WrongSize);
    CHECK(lib.import_save("pokediamond", huge, &id, &err) == app::SaveEdit::WrongSize);
}

// The Trading Card Game started but never saved in: its RAM formatted at the start (made-up bytes
// here, its signature first) reads as no save, as before the run; its diary copy there is a save.
inline void test_tcg_never_saved() {
    std::vector<uint8_t> ram(0x8000, 0);
    ram[0] = 0x04, ram[1] = 0x21, ram[2] = 0x05;
    for (size_t i = 0x100; i < 0x200; i++) ram[i] = 0x80;
    ram[0x2800] = 0x5A;
    CHECK(app::tcg_never_saved(ram));
    const app::SaveSummary none = app::summarize_bytes(ram);
    CHECK(!none.has_data && !none.valid);
    ram[0x5800] = 0x08, ram[0x5801] = 0x00, ram[0x5802] = 0x40;
    CHECK(!app::tcg_never_saved(ram) && app::summarize_bytes(ram).has_data);
    // Anything else in that place may be a save of a layout not known here: it is not called new.
    ram[0x5800] = 0x00, ram[0x5801] = 0x00, ram[0x5802] = 0x00, ram[0x58A0] = 0x11;
    CHECK(!app::tcg_never_saved(ram) && app::summarize_bytes(ram).has_data);
    // A blank place of FF (a cartridge's RAM as it comes) is new too.
    for (size_t i = 0x5800; i < 0x5900; i++) ram[i] = 0xFF;
    CHECK(app::tcg_never_saved(ram));
    // Not its signature, or not its size: not this game's.
    std::vector<uint8_t> other(0x8000, 0);
    other[0] = 0x04, other[1] = 0x21, other[3] = 0x05, other[0x100] = 1;
    CHECK(!app::tcg_never_saved(other));
    CHECK(!app::tcg_never_saved(std::vector<uint8_t>(0x2000, 0)));
}

} // namespace save_formats_tests
