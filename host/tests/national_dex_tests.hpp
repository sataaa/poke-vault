// The National Pokédex: the roster of games that own species (keyed by catalogue id), the Gen 3
// saves' owned flags, the size rule, the jump sections, the species card's saves, the data the
// app keeps (live catches, pops) and the Game Boy Advance pictures (LZ77, 4bpp tiles, palettes,
// the internal to National map). Made-up bytes only: no ROM or save data from a cartridge.
// Included by test_main.cpp.
#pragma once

#include <cmath>
#include <limits>

#include "app/DexPictures.hpp"
#include "app/Gen3Save.hpp"
#include "app/Pokedex.hpp"

namespace national_dex_tests {

using namespace pv;
namespace dex = app::dex;
namespace gen3 = app::gen3;

inline const std::vector<std::string>& roster() {
    static const std::vector<std::string> r = dex::roster(app::parse_games_json(platform::read_text(games_json_path), nullptr));
    return r;
}

inline app::gen1::OwnedSet flags(const std::vector<int>& species) {
    app::gen1::OwnedSet s;
    for (int n : species) s.set(n - 1);
    return s;
}

// A Gen 3 save whose newest copy owns the given species.
inline std::vector<uint8_t> gen3_owning(gen3::Layout layout, const std::vector<int>& species) {
    auto f = gen3_tests::make_flash(layout);
    const size_t at = gen3_tests::sector_at(f, 1, 0); // counter 7: copy 1
    for (int n : species) f[at + 0x28 + (n - 1) / 8] |= (uint8_t)(1 << ((n - 1) % 8));
    gen3_tests::seal_sector(f, at, layout);
    return f;
}

inline std::string games_owning(const dex::Owners& o, int n) {
    std::string s;
    for (int p = 0; p < (int)o.roster().size(); p++)
        if (o.of(p)[n - 1]) s += (s.empty() ? "" : ",") + o.roster()[p];
    return s;
}

inline app::InstalledGame game(const std::string& id) {
    app::InstalledGame g;
    g.game.id = id;
    return g;
}

inline void test_gen3_owned_flags() {
    g_test = "national dex: gen3 owned flags";
    for (gen3::Layout l : {gen3::Layout::RubySapphire, gen3::Layout::Emerald, gen3::Layout::FireRedLeafGreen}) {
        app::gen1::Info info;
        info.owned.set(); // stale flags must not survive
        CHECK(gen3::parse(gen3_owning(l, {1, 151, 251, 252, 386}), &info));
        CHECK(info.owned == flags({1, 151, 251, 252, 386}));
        // The library reads them too.
        const auto s = app::summarize_bytes(gen3_owning(l, {25, 300}));
        CHECK(s.valid && s.gen3 && s.info.owned == flags({25, 300}));
        // The spare bits after 386 are no species.
        auto f = gen3_owning(l, {386});
        const size_t at = gen3_tests::sector_at(f, 1, 0);
        f[at + 0x28 + 51] |= 0xFC;
        gen3_tests::seal_sector(f, at, l);
        CHECK(gen3::parse(f, &info) && info.owned == flags({386}));
    }
}

inline void test_roster_owners() {
    g_test = "national dex: roster and owners";
    const auto& r = roster();
    // The ninth and the eleventh owner: Emerald and LeafGreen, past the six Game Boy games.
    dex::Owners o(r);
    CHECK(o.place("pokeemerald") == 8 && o.place("pokeleafgreen") == 10 && o.place("pokestadium") == -1);
    o.add("pokeemerald", flags({251, 252}));
    o.add("pokeleafgreen", flags({252, 386}));
    o.add("pokeyellow", flags({251}));
    o.add("pokemdred", flags({1})); // not in the roster: nothing
    CHECK(games_owning(o, 251) == "pokeyellow,pokeemerald" && games_owning(o, 252) == "pokeemerald,pokeleafgreen");
    CHECK(games_owning(o, 386) == "pokeleafgreen" && !o.owned(1) && o.games_owning(252) == 2);
    CHECK(dex::owned_count(o, 386) == 3 && dex::owned_count(o, 251) == 1 && dex::owned_count(o, 151) == 0);
    CHECK(!o.owned(0) && !o.owned(387) && o.games_owning(387) == 0);
    CHECK(dex::list_species(o, 386, dex::Filter::Owned) == (std::vector<int>{251, 252, 386}));
    CHECK(dex::list_species(o, 251, dex::Filter::Owned) == (std::vector<int>{251}));
    CHECK(dex::list_species(o, 386, dex::Filter::Missing).size() == 383);

    // From the library: two saves of one game, a deleted save, a title no longer installed.
    app::DataPaths paths{fresh_dir("national-dex")};
    std::string err, second;
    {
        app::SaveLibrary lib(paths);
        lib.load(&err);
        lib.set_installed({game("pokered"), game("pokeemerald"), game("pokeleafgreen")});
        write_bytes(lib.canonical_path("pokeemerald"), gen3_owning(gen3::Layout::Emerald, {252, 300}));
        CHECK(lib.create_save("pokeemerald", &second, &err) == app::SaveEdit::Ok);
        write_bytes(lib.canonical_path(second), gen3_owning(gen3::Layout::Emerald, {386}));
        write_bytes(lib.canonical_path("pokeleafgreen"), gen3_owning(gen3::Layout::FireRedLeafGreen, {1, 151}));
        dex::SavedById by_save;
        const auto summary = [&](const std::string& id) { return lib.summarize(id); };
        dex::Owners got = dex::collect_owners(r, lib, summary, &by_save);
        CHECK(games_owning(got, 252) == "pokeemerald" && games_owning(got, 386) == "pokeemerald" &&
              games_owning(got, 151) == "pokeleafgreen");
        CHECK(by_save.size() == 3 && by_save["pokeemerald"].owned == flags({252, 300}) && by_save[second].game_id == "pokeemerald");
        CHECK(dex::owned_count(got, 386) == 5);
        // The second Emerald save is deleted: its species leave with it.
        CHECK(lib.cartridge_save("pokeemerald") == second && lib.swap("pokeemerald", "pokeemerald") == app::SaveEdit::Ok);
        CHECK(lib.delete_save(second, &err) == app::SaveEdit::Ok);
        got = dex::collect_owners(r, lib, summary, &by_save);
        CHECK(!got.owned(386) && got.owned(300) && by_save.count(second) == 0);
    }
    // Emerald and LeafGreen are gone from the shelf; their saves still count.
    app::SaveLibrary later(paths);
    later.load(&err);
    const std::vector<app::InstalledGame> red_only = {game("pokered")};
    later.set_installed(red_only);
    const dex::Owners got = dex::collect_owners(r, later, [&](const std::string& id) { return later.summarize(id); });
    CHECK(games_owning(got, 252) == "pokeemerald" && games_owning(got, 1) == "pokeleafgreen");
    // ... shown within the Pokédex the installed games make (151 here): only #001 and #151.
    CHECK(dex::dex_size(red_only) == 151 && dex::owned_count(got, 151) == 2);
}

inline void test_sections_and_card() {
    g_test = "national dex: sections, columns and the species card";
    std::vector<int> all;
    for (int n = 1; n <= 386; n++) all.push_back(n);
    auto s = dex::sections(all, 386);
    CHECK(s.size() == 3 && s[0].place == 0 && s[1].place == 151 && s[2].place == 251);
    CHECK(s[2].generation->first == 252 && std::string(s[1].generation->region) == "Johto");
    CHECK(dex::section_at(s, 0) == 0 && dex::section_at(s, 150) == 0 && dex::section_at(s, 151) == 1 && dex::section_at(s, 385) == 2);
    CHECK(dex::step_section(s, 0, 1) == 1 && dex::step_section(s, 2, 1) == 2 && dex::step_section(s, 0, -1) == 0);
    CHECK(dex::sections(std::vector<int>(all.begin(), all.begin() + 151), 151).size() == 1);
    CHECK(dex::sections(std::vector<int>(all.begin(), all.begin() + 251), 251).size() == 2);
    // A filtered list: Johto has nothing owned, so it is passed over.
    const std::vector<int> owned = {4, 25, 260, 386};
    s = dex::sections(owned, 386);
    CHECK(s[0].place == 0 && s[1].place == -1 && s[2].place == 2);
    CHECK(dex::step_section(s, 0, 1) == 2 && dex::step_section(s, 2, -1) == 0);
    CHECK(dex::section_at(s, 1) == 0 && dex::section_at(s, 3) == 2);
    CHECK(dex::sections({}, 386)[0].place == -1 && dex::section_at(dex::sections({}, 386), 0) == 0);

    // Columns follow the width: at least 96 wide, 10 to 16 of them.
    CHECK(dex::grid_columns(1460, 96, 10, 10, 16) == 13);
    CHECK(dex::grid_columns(800, 96, 10, 10, 16) == 10);
    CHECK(dex::grid_columns(4000, 96, 10, 10, 16) == 16);
    CHECK(dex::grid_columns(1580, 96, 10, 10, 16) == 15);
    // A window not laid out yet: no width, a negative one or not a number gives the fewest.
    CHECK(dex::grid_columns(0, 96, 10, 10, 16) == 10 && dex::grid_columns(-50, 96, 10, 10, 16) == 10);
    CHECK(dex::grid_columns(std::nan(""), 96, 10, 10, 16) == 10);
    CHECK(dex::grid_columns(std::numeric_limits<double>::infinity(), 96, 10, 10, 16) == 10);

    // LB/RB: the generations, nothing at either end (no snap back, no tick).
    s = dex::sections(all, 386);
    CHECK(dex::generation_key(s, 0, dex::Filter::All, 1).section == 1);
    CHECK(dex::generation_key(s, 2, dex::Filter::All, -1).section == 1);
    CHECK(dex::generation_key(s, 2, dex::Filter::All, 1).section == -1 && dex::generation_key(s, 2, dex::Filter::All, 1).filter == -1);
    CHECK(dex::generation_key(s, 0, dex::Filter::All, -1).section == -1 && dex::generation_key(s, 0, dex::Filter::All, -1).filter == -1);
    CHECK(dex::generation_key(s, 1, dex::Filter::All, 0).section == -1);
    // Johto empty under a filter: passed over; from Hoenn RB is at the end.
    s = dex::sections(owned, 386);
    CHECK(dex::generation_key(s, 0, dex::Filter::Owned, 1).section == 2 && dex::generation_key(s, 2, dex::Filter::Owned, -1).section == 0);
    CHECK(dex::generation_key(s, 2, dex::Filter::Owned, 1).section == -1);
    // Only Hoenn has anything: nothing either way.
    const auto hoenn_only = dex::sections({260, 386}, 386);
    CHECK(dex::generation_key(hoenn_only, 2, dex::Filter::Owned, 1).section == -1 &&
          dex::generation_key(hoenn_only, 2, dex::Filter::Owned, -1).section == -1);
    // One generation (151): LB/RB step the filters as before, nothing at an end.
    const auto kanto = dex::sections(std::vector<int>(all.begin(), all.begin() + 151), 151);
    CHECK(dex::generation_key(kanto, 0, dex::Filter::All, 1).filter == (int)dex::Filter::Owned);
    CHECK(dex::generation_key(kanto, 0, dex::Filter::Missing, -1).filter == (int)dex::Filter::Owned);
    CHECK(dex::generation_key(kanto, 0, dex::Filter::Missing, 1).filter == -1 && dex::generation_key(kanto, 0, dex::Filter::Missing, 1).section == -1);
    CHECK(dex::generation_key(kanto, 0, dex::Filter::All, -1).filter == -1);

    // The chips' keyboard focus skips generations with nothing listed.
    s = dex::sections(owned, 386);
    CHECK(dex::chip_step(s, -1, 1) == 0 && dex::chip_step(s, 0, 1) == 2 && dex::chip_step(s, 2, 1) == -1);
    CHECK(dex::chip_step(s, 3, -1) == 2 && dex::chip_step(s, 2, -1) == 0 && dex::chip_step(s, 0, -1) == -1);
    CHECK(dex::chip_step(hoenn_only, -1, 1) == 2 && dex::chip_step(hoenn_only, 3, -1) == 2);
    CHECK(dex::chip_step(dex::sections({}, 386), -1, 1) == -1);

    // The species card: the committed saves that own it, then a running game's unsaved catch.
    const dex::SavedById saved = {{"pokeemerald", {"pokeemerald", flags({252})}},
                                  {"pokeemerald-2", {"pokeemerald", flags({252, 386})}},
                                  {"pokered", {"pokered", flags({25})}}};
    const std::vector<dex::LiveGame> live = {{"pokered", "pokered", flags({25, 26})}, {"pokeblue", "pokeblue", flags({26})}};
    using O = dex::SaveOwning;
    CHECK(dex::saves_owning(252, saved, live) == (std::vector<O>{{"pokeemerald", "pokeemerald", false}, {"pokeemerald-2", "pokeemerald", false}}));
    CHECK(dex::saves_owning(25, saved, live) == (std::vector<O>{{"pokered", "pokered", false}}));
    CHECK(dex::saves_owning(26, saved, live) == (std::vector<O>{{"pokered", "pokered", true}, {"pokeblue", "pokeblue", true}}));
    CHECK(dex::saves_owning(1, saved, live).empty() && dex::saves_owning(0, saved, live).empty() &&
          dex::saves_owning(387, saved, live).empty());
}

// A Game Boy save the way test_main's owning() writes one: Red owning `species`.
inline std::vector<uint8_t> red_owning(const std::vector<int>& species) {
    std::vector<uint8_t> d(0x8000, 0);
    d[0x2598] = 0x80; // a name: "A"
    d[0x2599] = 0x50;
    for (int n : species) d[0x25A3 + (n - 1) / 8] |= (uint8_t)(1 << ((n - 1) % 8));
    d[app::gen1::kPlayerId] = 0x12;
    d[0x3523] = app::gen1::checksum(d.data());
    return d;
}

inline void test_tracker() {
    g_test = "national dex: tracker";
    app::DataPaths paths{fresh_dir("dex-tracker")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    lib.set_installed({game("pokered"), game("pokeemerald")});
    write_bytes(lib.canonical_path("pokered"), red_owning({1}));
    write_bytes(lib.canonical_path("pokeemerald"), gen3_owning(gen3::Layout::Emerald, {252}));
    const auto summary = [&](const std::string& id) { return lib.summarize(id); };
    dex::Tracker t;
    t.set_roster(roster());
    std::string said;
    CHECK(t.refresh(lib, summary, 386, {}, &said) && said.empty()); // nothing unsaved at the start: no line
    CHECK(t.size() == 386 && t.owned() == 2 && t.list().size() == 386);
    CHECK(!t.refresh(lib, summary, 386, {}));
    // Red runs: its memory says it caught Pikachu (not saved yet).
    const std::vector<dex::Tracker::Running> red_runs = {{"pokered-1", "pokered", "pokered", false}};
    CHECK(t.read_taken("pokered-1") == 0);
    // In the layout of the live view: the name, the owned flags and the trainer ID as the save has them.
    const auto save = red_owning({1, 25});
    const auto span = dex::live_span("pokered");
    std::vector<uint8_t> ram(span.length, 0);
    std::copy(save.begin() + 0x2598, save.begin() + 0x2598 + 11, ram.begin());
    std::copy(save.begin() + 0x25A3, save.begin() + app::gen1::kPlayerId + 2, ram.begin() + (0xD2F7 - span.address));
    CHECK(t.take_read("pokered-1", "pokered", 1, ram) == "readable, owns 2");
    CHECK(t.take_read("pokered-1", "pokered", 2, ram).empty()); // the same again: nothing new to say
    CHECK(t.read_taken("pokered-1") == 2);
    CHECK(t.refresh(lib, summary, 386, red_runs, &said));
    CHECK(said == "Pokedex unsaved catches: [25]; owned 3; unsaved in [pokered]");
    CHECK(t.owned() == 3 && t.unsaved().owned(25) && t.owners().owned(25));
    CHECK(t.pops(false).empty() && t.pops(true) == (std::vector<int>{25}) && t.pops(true).empty());
    t.set_filter(dex::Filter::Owned);
    CHECK(t.list() == (std::vector<int>{1, 25, 252}));
    // The game crashes: its session is finished and its save was never committed, so the catch is gone.
    said.clear();
    CHECK(t.refresh(lib, summary, 386, {{"pokered-1", "pokered", "pokered", true}}, &said));
    CHECK(said == "Pokedex unsaved catches: []; owned 2; unsaved in []");
    CHECK(!t.owners().owned(25) && t.owned() == 2 && t.list() == (std::vector<int>{1, 252}));
    // Its handheld is gone: nothing of it is kept.
    CHECK(!t.refresh(lib, summary, 386, {}));
    CHECK(t.read_taken("pokered-1") == 0 && !t.live_of("pokered-1"));
    // A save committed: read again because the library changed.
    write_bytes(lib.canonical_path("pokeemerald"), gen3_owning(gen3::Layout::Emerald, {252, 386}));
    lib.set_installed({game("pokered"), game("pokeemerald")}); // a change the library counts
    std::string id;
    CHECK(lib.create_save("pokered", &id, &err) == app::SaveEdit::Ok);
    CHECK(t.refresh(lib, summary, 386, {}) && t.owners().owned(386));
    // The Pokédex shrinks with the installed games: Emerald's species stay owned but out of view.
    CHECK(t.refresh(lib, summary, 151, {}) && t.owned() == 1 && t.list() == (std::vector<int>{1}));
}

// --- Game Boy Advance pictures

// LZ77 with literals only: a flag byte of 0 before every eight bytes.
inline std::vector<uint8_t> lz77_literal(const std::vector<uint8_t>& raw) {
    std::vector<uint8_t> out = {0x10, (uint8_t)raw.size(), (uint8_t)(raw.size() >> 8), (uint8_t)(raw.size() >> 16)};
    for (size_t i = 0; i < raw.size(); i++) {
        if (i % 8 == 0) out.push_back(0);
        out.push_back(raw[i]);
    }
    return out;
}

inline void test_lz77() {
    g_test = "national dex: lz77";
    using Bytes = std::vector<uint8_t>;
    auto unpack = [](const Bytes& in, size_t max = 0x2000) {
        Bytes out;
        return dex::decompress_lz77(in.data(), in.size(), max, &out) ? out : Bytes{0xBA, 0xD0};
    };
    CHECK(unpack(lz77_literal({1, 2, 3})) == (Bytes{1, 2, 3}));
    Bytes raw(100);
    for (size_t i = 0; i < raw.size(); i++) raw[i] = (uint8_t)(i * 7);
    CHECK(unpack(lz77_literal(raw)) == raw);
    // "ab", then a reference 2 back for 6 bytes (overlapping itself): "abababab".
    CHECK(unpack({0x10, 8, 0, 0, 0x20, 'a', 'b', 0x30, 0x01}) == (Bytes{'a', 'b', 'a', 'b', 'a', 'b', 'a', 'b'}));
    // A reference of the longest length (18), one byte back.
    CHECK(unpack({0x10, 19, 0, 0, 0x40, 'z', 0xF0, 0x00}) == Bytes(19, 'z'));
    // The size in the header ends it, even inside a block.
    CHECK(unpack({0x10, 2, 0, 0, 0x00, 'a', 'b', 'c', 'd'}) == (Bytes{'a', 'b'}));
    CHECK(unpack({0x10, 0, 0, 0}).empty());
    // Refused: another kind of data, cut off, a reference before the start, too long, too large.
    CHECK(unpack({0x11, 1, 0, 0, 0, 'a'}) == (Bytes{0xBA, 0xD0}));
    CHECK(unpack({0x10, 4, 0, 0, 0, 'a', 'b'}) == (Bytes{0xBA, 0xD0}));
    CHECK(unpack({0x10, 4, 0}) == (Bytes{0xBA, 0xD0}));
    CHECK(unpack({0x10, 4, 0, 0, 0x80, 0x00, 0x00}) == (Bytes{0xBA, 0xD0}));
    CHECK(unpack({0x10, 4, 0, 0, 0x40, 'a', 0x00, 0x01}) == (Bytes{0xBA, 0xD0}));
    CHECK(unpack({0x10, 4, 0, 0, 0x40, 'a', 0x00}) == (Bytes{0xBA, 0xD0}));
    CHECK(unpack({0x10, 3, 0, 0, 0x40, 'a', 0x00, 0x00}) == (Bytes{0xBA, 0xD0})); // 1 + 3 is more than 3
    CHECK(unpack(lz77_literal(Bytes(0x2001)), 0x2000) == (Bytes{0xBA, 0xD0}));
    // Garbage never reads or writes outside its bounds.
    uint32_t seed = 7;
    auto noise = [&] { return (uint8_t)((seed = seed * 1664525u + 1013904223u) >> 24); };
    Bytes out;
    for (int round = 0; round < 5000; round++) {
        Bytes junk(1 + noise() % 200);
        for (uint8_t& b : junk) b = noise();
        if (round % 2) junk[0] = 0x10;
        if (junk.size() > 3) junk[3] = 0;
        dex::decompress_lz77(junk.data(), junk.size(), 0x800, &out);
        CHECK(out.size() <= 0x800);
    }
}

// A made-up Game Boy Advance ROM with the three tables at the given offsets: internal species 1..251
// are their own National numbers, 252..276 are placeholders past 386, and 277..411 are Hoenn's in a
// shuffled order. The picture of No.n has one pixel at (n % 64, n / 64 + 1) in colour 1 + n % 15;
// its palette's colour c is (n % 32, n / 32, c).
struct FakeGen3 {
    std::vector<uint8_t> rom;
    dex::Gen3Tables tables;
    std::vector<int> internal; // by National number
};
inline uint32_t hoenn_shuffle(int k) { return (uint32_t)(252 + (k * 7) % 135); } // k 0..134

inline FakeGen3 make_gen3_rom(size_t size, dex::Gen3Tables t, size_t data_at) {
    FakeGen3 f;
    f.rom.assign(size, 0);
    f.tables = t;
    f.internal.assign(387, 0);
    auto put16 = [&](size_t at, uint32_t v) { f.rom[at] = (uint8_t)v, f.rom[at + 1] = (uint8_t)(v >> 8); };
    auto put32 = [&](size_t at, uint32_t v) {
        for (int i = 0; i < 4; i++) f.rom[at + i] = (uint8_t)(v >> (8 * i));
    };
    size_t at = data_at;
    auto store = [&](const std::vector<uint8_t>& raw) {
        const auto packed = lz77_literal(raw);
        std::copy(packed.begin(), packed.end(), f.rom.begin() + at);
        const uint32_t pointer = 0x08000000 + (uint32_t)at;
        at += (packed.size() + 3) / 4 * 4;
        return pointer;
    };
    for (int i = 1; i <= t.species; i++) {
        const int n = i <= 251 ? i : i <= 276 ? 387 + (i - 252) : (int)hoenn_shuffle(i - 277);
        put16(t.national + (size_t)(i - 1) * 2, (uint32_t)n);
        if (n > 386) continue;
        f.internal[n] = i;
        std::vector<uint8_t> tiles(0x800, 0);
        const int x = n % 64, y = n / 64 + 1, c = 1 + n % 15;
        uint8_t& pair = tiles[(size_t)(y / 8 * 8 + x / 8) * 32 + (y % 8) * 4 + (x % 8) / 2];
        pair |= (uint8_t)(x % 2 ? c << 4 : c);
        put32(t.pictures + (size_t)i * 8, store(tiles));
        std::vector<uint8_t> colours(32, 0);
        for (int k = 0; k < 16; k++) {
            const int v = (n % 32) | (n / 32 % 32) << 5 | k << 10;
            colours[k * 2] = (uint8_t)v;
            colours[k * 2 + 1] = (uint8_t)(v >> 8);
        }
        put32(t.palettes + (size_t)i * 8, store(colours));
    }
    return f;
}

inline bool shows_gen3(const dex::Picture& p, int n) {
    if (p.size != 64 || p.rgba.size() != 64 * 64 * 4 || p.background != std::array<uint8_t, 3>{255, 255, 255}) return false;
    const int x0 = n % 64, y0 = n / 64 + 1, c = 1 + n % 15;
    auto scale = [](int v) { return (uint8_t)(v * 255 / 31); };
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            const uint8_t* px = &p.rgba[((size_t)y * 64 + x) * 4];
            const bool ink = x == x0 && y == y0;
            const std::array<uint8_t, 4> want =
                ink ? std::array<uint8_t, 4>{scale(n % 32), scale(n / 32 % 32), scale(c), 255} : std::array<uint8_t, 4>{255, 255, 255, 0};
            if (!std::equal(want.begin(), want.end(), px)) return false;
        }
    return true;
}

inline void test_gen3_pictures() {
    g_test = "national dex: gen3 pictures";
    const dex::Gen3Tables t{0x100, 0x1000, 0x2000, 411};
    FakeGen3 f = make_gen3_rom(0x140000, t, 0x4000);
    std::vector<dex::Picture> p;
    std::string err;
    CHECK(dex::decode_gen3_pictures(f.rom, t, &p, &err));
    CHECK(p.size() == 386);
    if (p.size() == 386)
        for (int n : {1, 25, 151, 201, 251, 252, 300, 351, 385, 386}) {
            const bool ok = shows_gen3(p[n - 1], n);
            if (!ok) printf("     picture %d is wrong\n", n);
            CHECK(ok);
        }
    int right = 0;
    for (int n = 1; n <= (int)p.size(); n++) right += shows_gen3(p[n - 1], n) ? 1 : 0;
    CHECK(right == 386);

    auto refused = [&](const std::vector<uint8_t>& rom, const dex::Gen3Tables& tables = {0x100, 0x1000, 0x2000, 411}) {
        std::vector<dex::Picture> out;
        std::string why;
        const bool ok = dex::decode_gen3_pictures(rom, tables, &out, &why);
        return !ok && out.empty() && !why.empty();
    };
    // A National number from two species, or none.
    auto bad = f.rom;
    bad[0x100 + (300 - 1) * 2] = 25;
    bad[0x100 + (300 - 1) * 2 + 1] = 0;
    CHECK(refused(bad));
    bad = f.rom;
    bad[0x100 + (f.internal[386] - 1) * 2] = 0;
    bad[0x100 + (f.internal[386] - 1) * 2 + 1] = 0;
    CHECK(refused(bad));
    // A pointer outside the ROM, or not a ROM address.
    bad = f.rom;
    bad[0x1000 + (size_t)f.internal[252] * 8 + 3] = 0x09;
    CHECK(refused(bad));
    bad = f.rom;
    bad[0x2000 + (size_t)f.internal[1] * 8 + 3] = 0x02;
    CHECK(refused(bad));
    // A picture that unpacks too short; a palette that is no LZ77 data.
    bad = f.rom;
    const size_t pic = (bad[0x1000 + (size_t)f.internal[150] * 8] | bad[0x1000 + (size_t)f.internal[150] * 8 + 1] << 8 |
                        bad[0x1000 + (size_t)f.internal[150] * 8 + 2] << 16);
    bad[pic + 1] = 0x00; // 0x700 bytes instead of 0x800
    bad[pic + 2] = 0x07;
    CHECK(refused(bad));
    bad = f.rom;
    const size_t pal = (bad[0x2000 + (size_t)f.internal[9] * 8] | bad[0x2000 + (size_t)f.internal[9] * 8 + 1] << 8 |
                        bad[0x2000 + (size_t)f.internal[9] * 8 + 2] << 16);
    bad[pal] = 0x30;
    CHECK(refused(bad));
    // Tables that would run past the end, or too few species.
    CHECK(refused(std::vector<uint8_t>(f.rom.begin(), f.rom.begin() + 0x2000 + 400 * 8)));
    CHECK(refused(f.rom, {0x100, 0x1000, 0x2000, 385}));
    CHECK(refused(f.rom, {0x13FF00, 0x1000, 0x2000, 411}));
    CHECK(refused({}));
    // Garbage tables never read outside the ROM.
    uint32_t seed = 3;
    auto noise = [&] { return (uint8_t)((seed = seed * 1664525u + 1013904223u) >> 24); };
    for (int round = 0; round < 20; round++) {
        bad = f.rom;
        for (int k = 0; k < 200; k++) bad[0x1000 + noise() * 16 + noise() % 16] = noise();
        for (int k = 0; k < 200; k++) bad[0x100 + noise() * 3] = noise();
        std::vector<dex::Picture> out;
        dex::decode_gen3_pictures(bad, t, &out, &err);
        CHECK(out.empty() || out.size() == 386);
    }
}

// The five games by their header (game code, version) at the size the catalogue accepts; the tables
// where each version keeps them.
inline void test_gen3_rom_versions() {
    g_test = "national dex: gen3 rom versions";
    struct Version {
        const char* id;
        const char* code;
        uint8_t version;
        dex::Gen3Tables tables;
    };
    const Version versions[] = {
        {"pokeemerald", "BPEE", 0, {0x31DC82, 0x301418, 0x303678, 411}},
        {"pokefirered", "BPRE", 1, {0x25205E, 0x23511C, 0x23737C, 411}},
        {"pokeleafgreen", "BPGE", 1, {0x25203A, 0x2350F8, 0x237358, 411}},
        {"pokeruby", "AXVE", 2, {0x1FC52E, 0x1E836C, 0x1EA5CC, 411}},
        {"pokesapphire", "AXPE", 2, {0x1FC4BE, 0x1E82FC, 0x1EA55C, 411}},
    };
    std::vector<dex::Picture> p;
    std::string err;
    for (const Version& v : versions) {
        FakeGen3 f = make_gen3_rom(0x1000000, v.tables, 0x400000);
        std::copy(v.code, v.code + 4, f.rom.begin() + 0xAC);
        f.rom[0xBC] = v.version;
        CHECK_MSG(dex::decode_pictures(v.id, f.rom, &p, &err) && p.size() == 386 && shows_gen3(p[251], 252) &&
                      shows_gen3(p[385], 386),
                  v.id);
        auto other = f.rom;
        other[0xBC] ^= 1; // another revision
        CHECK(!dex::decode_pictures(v.id, other, &p, &err) && p.empty() && !err.empty());
        other = f.rom;
        other[0xAF] = 'J'; // another language
        CHECK(!dex::decode_pictures(v.id, other, &p, &err));
        f.rom.resize(0x800000);
        CHECK(!dex::decode_pictures(v.id, f.rom, &p, &err));
    }
    // A Game Boy Advance ROM for a Game Boy game, and the other way round.
    CHECK(!dex::decode_pictures("pokecrystal", std::vector<uint8_t>(0x1000000, 0), &p, &err));
    CHECK(!dex::decode_pictures("pokeemerald", std::vector<uint8_t>(0x200000, 0), &p, &err));
    CHECK(!dex::decode_pictures("pokepinballrs", std::vector<uint8_t>(0x1000000, 0), &p, &err));

    // The pictures come from the newest games first.
    auto order = [](const std::vector<std::string>& ids) {
        std::vector<app::InstalledGame> games;
        for (const auto& id : ids) games.push_back(game(id));
        std::string s;
        for (const auto& g : dex::picture_sources(games)) s += g.game.id + " ";
        return s;
    };
    CHECK(order({"pokered", "pokecrystal", "pokeruby", "pokesapphire", "pokeleafgreen", "pokefirered", "pokeemerald", "pokepinballrs"}) ==
          "pokeemerald pokefirered pokeleafgreen pokeruby pokesapphire pokecrystal pokered ");
    CHECK(order({"pokesapphire", "pokeyellow"}) == "pokesapphire pokeyellow ");

    // A damaged Emerald: the next game's pictures (here none, so the Pokédex shows its plain tiles).
    const fs::path dir = fresh_dir("dex-gen3-roms");
    auto games = std::vector<app::InstalledGame>{game("pokeemerald")};
    games[0].source.file = dir / "emerald.gba";
    write_file(games[0].source.file, "not a ROM");
    const dex::PictureSet s = dex::load_pictures(games);
    CHECK(s.game_id.empty() && s.pictures.empty() && s.problems.size() == 1);
    // It is not read again while nothing it read changed; a new game to try, or a changed file, is.
    CHECK(s.tried.size() == 1 && !dex::pictures_stale(games, s));
    auto more = games;
    more.push_back(game("pokepinballrs")); // no pictures: nothing new to try
    CHECK(!dex::pictures_stale(more, s));
    more.push_back(game("pokered"));
    CHECK(dex::pictures_stale(more, s));
    auto changed = games;
    changed[0].source.sha1 = "another dump";
    CHECK(dex::pictures_stale(changed, s));
    CHECK(dex::pictures_stale({}, s));
    // A game that gave pictures: one after it changes nothing, one before it does.
    dex::PictureSet from_red;
    from_red.game_id = "pokered";
    from_red.tried = {dex::source_key(game("pokered"))};
    CHECK(!dex::pictures_stale({game("pokered"), game("pokeblue")}, from_red));
    CHECK(dex::pictures_stale({game("pokered"), game("pokecrystal")}, from_red));
    CHECK(dex::pictures_stale({}, dex::PictureSet{}) == false && dex::pictures_stale({game("pokeblue")}, dex::PictureSet{}));
}

} // namespace national_dex_tests
