// The Game Boy Advance games: their saves (the 128 KiB flash, mGBA's clock footer), the save
// library's form of them (create, session copy, commit, backups, restore, import, export), the
// ROMs folder's view of their dumps, and the stage rules that differ for them.
// Made-up saves only: no ROM or save data from a cartridge. Included by test_main.cpp.
#pragma once

#include "app/Gen3Save.hpp"
#include "app/Pokedex.hpp"
#include "app/RomScan.hpp"

namespace gen3_tests {

using namespace pv;
namespace gen3 = app::gen3;

inline void put16(std::vector<uint8_t>& v, size_t at, uint16_t x) {
    v[at] = (uint8_t)x;
    v[at + 1] = (uint8_t)(x >> 8);
}
inline void put32(std::vector<uint8_t>& v, size_t at, uint32_t x) {
    for (int i = 0; i < 4; i++) v[at + i] = (uint8_t)(x >> (8 * i));
}

// The bytes each sector of a copy sums, by game and sector id (the save editors' table), and the
// game's checksum, written out here rather than taken from the code under test.
inline size_t test_sector_size(gen3::Layout l, int id) {
    using gen3::Layout;
    if (id == 0) return l == Layout::RubySapphire ? 0x890 : l == Layout::Emerald ? 0xF2C : 0xF24;
    if (id == 4) return l == Layout::RubySapphire ? 0xC40 : l == Layout::Emerald ? 0xF08 : 0xEE8;
    return id == 13 ? 0x7D0 : 0xF80;
}
inline uint16_t test_checksum(const uint8_t* p, size_t n) {
    uint32_t sum = 0;
    for (size_t i = 0; i < n; i += 4) sum += (uint32_t)p[i] | (uint32_t)p[i + 1] << 8 | (uint32_t)p[i + 2] << 16 | (uint32_t)p[i + 3] << 24;
    return (uint16_t)(sum + (sum >> 16));
}
inline void seal_sector(std::vector<uint8_t>& f, size_t at, gen3::Layout layout) {
    const int id = f[at + 0xFF4] | f[at + 0xFF5] << 8;
    put16(f, at + 0xFF6, test_checksum(f.data() + at, test_sector_size(layout, id)));
}

// One copy of a made-up save in `slot` (0 or 1): fourteen sectors, rotated by `rotate`, each filled
// with made-up bytes up to its game's size (zero after), the trainer section holding `name` (A-Z),
// the play time and the game code (`key` for Emerald). `counter` orders the copies.
inline void write_copy(std::vector<uint8_t>& f, int slot, gen3::Layout layout, uint32_t counter, const std::string& name,
                       int hours, int minutes, int seconds, int rotate = 0, uint32_t key = 0x5A3C9E17) {
    for (int id = 0; id < 14; id++) {
        const size_t at = (size_t)(slot * 14 + (id + rotate) % 14) * gen3::kSectorSize;
        std::fill(f.begin() + at, f.begin() + at + gen3::kSectorSize, (uint8_t)0);
        const size_t size = test_sector_size(layout, id);
        for (size_t i = id == 0 ? 0x100 : 0; i < size; i++) f[at + i] = (uint8_t)((i * 31 + id * 7 + counter) | 1);
        if (id == 0) {
            for (size_t i = 0; i < 8; i++) f[at + i] = i < name.size() ? (uint8_t)(0xBB + name[i] - 'A') : 0xFF;
            put16(f, at + 0x0E, (uint16_t)hours);
            f[at + 0x10] = (uint8_t)minutes;
            f[at + 0x11] = (uint8_t)seconds;
            put32(f, at + 0xAC, layout == gen3::Layout::RubySapphire ? 0 : layout == gen3::Layout::FireRedLeafGreen ? 1 : key);
        }
        put16(f, at + 0xFF4, (uint16_t)id);
        put32(f, at + 0xFF8, gen3::kSectorSignature);
        put32(f, at + 0xFFC, counter);
        seal_sector(f, at, layout);
    }
}
// Where sector `id` of copy `slot` is.
inline size_t sector_at(const std::vector<uint8_t>& f, int slot, int id) {
    for (int i = 0; i < 14; i++) {
        const size_t at = (size_t)(slot * 14 + i) * gen3::kSectorSize;
        if ((f[at + 0xFF4] | f[at + 0xFF5] << 8) == id) return at;
    }
    return 0;
}

inline std::vector<uint8_t> make_flash(gen3::Layout layout, const std::string& name = "MAY", int hours = 12,
                                       int minutes = 34, int seconds = 56, uint32_t counter = 7) {
    std::vector<uint8_t> f(gen3::kFlashSize, 0xFF);
    write_copy(f, counter % 2, layout, counter, name, hours, minutes, seconds, 3);
    return f;
}

inline std::tm local_tm(int year, int mon, int day, int wday, int h, int m, int s) {
    std::tm t{};
    t.tm_year = year - 1900;
    t.tm_mon = mon - 1;
    t.tm_mday = day;
    t.tm_wday = wday;
    t.tm_hour = h;
    t.tm_min = m;
    t.tm_sec = s;
    return t;
}

inline void test_gen3_saves() {
    g_test = "gen3 saves";
    using gen3::Layout;
    for (Layout l : {Layout::RubySapphire, Layout::Emerald, Layout::FireRedLeafGreen}) {
        const auto f = make_flash(l);
        CHECK(gen3::detect(f) == l);
        app::gen1::Info info;
        CHECK(gen3::parse(f, &info));
        CHECK(info.name == "MAY" && info.hours == 12 && info.minutes == 34 && info.seconds == 56 && info.badges == 0);
    }
    // The checksum, against a value worked out by hand: words i * 0x01010101 + 0x1234 over 0x890 bytes.
    std::vector<uint8_t> words(0x890);
    for (size_t i = 0; i < words.size() / 4; i++) put32(words, i * 4, (uint32_t)(i * 0x01010101u + 0x1234));
    CHECK(gen3::sector_checksum(words.data(), words.size()) == 0x78AE);
    CHECK(test_checksum(words.data(), words.size()) == 0x78AE);
    CHECK(gen3::sector_size(Layout::Emerald, 0) == 0xF2C && gen3::sector_size(Layout::FireRedLeafGreen, 4) == 0xEE8 &&
          gen3::sector_size(Layout::RubySapphire, 13) == 0x7D0);
    // The newer whole copy wins.
    auto pair = [](uint32_t old_counter, uint32_t new_counter) {
        std::vector<uint8_t> f(gen3::kFlashSize, 0xFF);
        write_copy(f, 0, Layout::Emerald, old_counter, "OLD", 1, 0, 0);
        write_copy(f, 1, Layout::Emerald, new_counter, "NEW", 2, 0, 0, 5);
        return f;
    };
    app::gen1::Info info;
    auto two = pair(10, 11);
    CHECK(gen3::parse(two, &info) && info.name == "NEW" && info.hours == 2);
    CHECK(gen3::parse(pair(11, 10), &info) && info.name == "OLD");
    CHECK(gen3::parse(pair(0xFFFFFFFFu, 0), &info) && info.name == "NEW"); // the counter wrapped
    CHECK(gen3::parse(pair(7, 7), &info) && info.name == "NEW");           // a tie: the second copy, as the game reads it
    // A copy counts only whole: a broken trainer section, a broken box sector, a torn copy (one
    // sector from another save), a sector id twice or a sector unsigned each leave the older copy.
    two[sector_at(two, 1, 0) + 0x20] ^= 0x55;
    CHECK(gen3::parse(two, &info) && info.name == "OLD");
    two = pair(10, 11);
    two[sector_at(two, 1, 9) + 0x300] ^= 0x55;
    CHECK(gen3::parse(two, &info) && info.name == "OLD");
    two = pair(10, 11);
    put32(two, sector_at(two, 1, 6) + 0xFFC, 9); // written by the save before
    CHECK(gen3::parse(two, &info) && info.name == "OLD");
    two = pair(10, 11);
    {
        const size_t at = sector_at(two, 1, 12);
        put16(two, at + 0xFF4, 11);
        seal_sector(two, at, Layout::Emerald);
    }
    CHECK(gen3::parse(two, &info) && info.name == "OLD");
    two = pair(10, 11);
    put32(two, sector_at(two, 1, 13) + 0xFF8, 0);
    CHECK(gen3::parse(two, &info) && info.name == "OLD");
    // Neither copy whole: no save.
    two[sector_at(two, 0, 3) + 0x10] ^= 1;
    CHECK(gen3::detect(two) == Layout::None && !gen3::parse(two, &info));
    // The game is told by its sizes; the code at 0xAC only breaks ties. An Emerald save whose key
    // is 0 or 1 is still Emerald's.
    for (uint32_t key : {0u, 1u}) {
        std::vector<uint8_t> f(gen3::kFlashSize, 0xFF);
        write_copy(f, 0, Layout::Emerald, 3, "KEY", 1, 0, 0, 0, key);
        CHECK(gen3::detect(f) == Layout::Emerald);
    }
    // Nothing valid: erased, all zero, a wrong size, a bad signature.
    CHECK(gen3::detect(std::vector<uint8_t>(gen3::kFlashSize, 0xFF)) == Layout::None);
    CHECK(gen3::never_saved(std::vector<uint8_t>(gen3::kFlashSize, 0xFF)));
    CHECK(!gen3::never_saved(make_flash(Layout::Emerald)));
    CHECK(gen3::detect(std::vector<uint8_t>(gen3::kFlashSize, 0)) == Layout::None);
    CHECK(gen3::detect(std::vector<uint8_t>(0x10000, 0xFF)) == Layout::None);
    auto unsigned_flash = make_flash(Layout::RubySapphire);
    for (size_t at = 0; at < unsigned_flash.size(); at += gen3::kSectorSize) unsigned_flash[at + 0xFF8] = 0;
    CHECK(gen3::detect(unsigned_flash) == Layout::None);
    // A 32 KiB Game Boy save is no Gen 3 one, and the library tells them apart by size.
    CHECK(app::detect_format(std::vector<uint8_t>(0x8000, 0)) == app::SaveFormat::Unknown);
    CHECK(app::detect_format(make_flash(Layout::Emerald)) == app::SaveFormat::Emerald);
    CHECK(app::detect_format(make_flash(Layout::RubySapphire)) == app::SaveFormat::RubySapphire);
    CHECK(app::detect_format(make_flash(Layout::FireRedLeafGreen)) == app::SaveFormat::FireRedLeafGreen);

    // The clock footer: BCD registers, control, the time it was read.
    const std::tm when = local_tm(2026, 12, 14, 1, 23, 45, 6);
    const auto footer = gen3::footer_at(1797295506, when);
    CHECK(footer.size() == 16);
    CHECK(footer[0] == 0x26 && footer[1] == 0x12 && footer[2] == 0x14 && footer[3] == 0x01 && footer[4] == 0x23 &&
          footer[5] == 0x45 && footer[6] == 0x06 && footer[7] == 0x40);
    gen3::Clock c;
    CHECK(gen3::read_footer(footer, &c));
    CHECK(c.year == 26 && c.month == 12 && c.day == 14 && c.weekday == 1 && c.hour == 23 && c.minute == 45 && c.second == 6);
    CHECK(c.latched == 1797295506);
    for (size_t i : {0, 1, 2, 3, 4, 5, 6}) {
        auto bad = footer;
        bad[i] = 0xAA; // not BCD
        CHECK(!gen3::read_footer(bad, nullptr));
    }
    auto month13 = footer;
    month13[1] = 0x13;
    CHECK(!gen3::read_footer(month13, nullptr));
    CHECK(!gen3::read_footer(std::vector<uint8_t>(15, 0), nullptr));
    // Split: 128 KiB alone or with the footer, nothing else.
    std::vector<uint8_t> flash, foot;
    CHECK(gen3::split(make_flash(Layout::Emerald), &flash, &foot) && flash.size() == gen3::kFlashSize && foot.empty());
    CHECK(gen3::split(make_flash(Layout::Emerald) + footer, &flash, &foot) && foot == footer);
    CHECK(!gen3::split(std::vector<uint8_t>(gen3::kFlashSize + 48, 0), &flash, &foot));
    CHECK(app::detect_format(make_flash(Layout::Emerald) + footer) == app::SaveFormat::Emerald);

    // What the library says about them.
    const auto s = app::summarize_bytes(make_flash(Layout::FireRedLeafGreen, "RED", 3, 4, 5));
    CHECK(s.has_data && s.valid && s.gen3 && !s.gen1 && s.info.name == "RED" && s.info.hours == 3);
    const auto blank = app::summarize_bytes(std::vector<uint8_t>(gen3::kFlashSize, 0xFF));
    CHECK(!blank.has_data && !blank.valid);
    const auto damaged = app::summarize_bytes(std::vector<uint8_t>(gen3::kFlashSize, 0x12) + footer);
    CHECK(!damaged.has_data || !damaged.valid);
    CHECK(app::format_for_game("pokeruby") == app::SaveFormat::RubySapphire);
    CHECK(app::format_for_game("pokesapphire") == app::SaveFormat::RubySapphire);
    CHECK(app::format_for_game("pokeemerald") == app::SaveFormat::Emerald);
    CHECK(app::format_for_game("pokefirered") == app::SaveFormat::FireRedLeafGreen);
    CHECK(app::format_for_game("pokeleafgreen") == app::SaveFormat::FireRedLeafGreen);
    CHECK(app::gen3_has_clock("pokeruby") && app::gen3_has_clock("pokesapphire") && app::gen3_has_clock("pokeemerald"));
    CHECK(!app::gen3_has_clock("pokefirered") && !app::gen3_has_clock("pokeleafgreen") && !app::gen3_has_clock("pokegold"));
    CHECK(!app::has_own_save("pokeemerald"));
    // In the Pokédex by what they saved, with no live reads of their memory.
    CHECK(app::dex::generation_of_game("pokeemerald") && app::dex::live_span("pokeemerald").length == 0);
}

// The Mystery Gift: the title menu's flag, the Wonder Card and the ticket handed over.
inline void test_mystery_gift() {
    using gen3::Layout;
    struct Places {
        Layout layout;
        size_t flags, card; // in the game's second block (sectors 1 to 4, 0xF80 bytes each)
        int menu, ticket;
    };
    for (const Places& p : {Places{Layout::FireRedLeafGreen, 0xEE0, 0x3120 + 448, 2105, 679}, Places{Layout::Emerald, 0x1270, 0x322C + 448, 2267, 314}}) {
        std::vector<uint8_t> f = make_flash(p.layout);
        auto put = [&](size_t offset, uint8_t v) {
            for (int slot : {0, 1}) {
                const size_t at = sector_at(f, slot, 1 + (int)(offset / 0xF80));
                if ((f[at + 0xFF8] | f[at + 0xFF9] << 8) != (uint16_t)gen3::kSectorSignature) continue; // no copy in this slot
                f[at + offset % 0xF80] = v;
                seal_sector(f, at, p.layout);
            }
        };
        const size_t menu = p.flags + (size_t)p.menu / 8, ticket = p.flags + (size_t)p.ticket / 8;
        put(menu, 0);
        put(ticket, 0);
        for (size_t i = 0; i < 6; i++) put(p.card + i, 0);
        gen3::MysteryGift g = gen3::mystery_gift(f);
        CHECK(g.there && !g.unlocked && g.card == 0 && !g.aurora_ticket);
        put(p.card + 4, 0xE8); // card 1000 without its checksum: no card
        put(p.card + 5, 0x03);
        CHECK(gen3::mystery_gift(f).card == 0);
        put(p.card, 0x12);
        put(menu, (uint8_t)(1 << p.menu % 8));
        g = gen3::mystery_gift(f);
        CHECK(g.unlocked && g.card == gen3::kAuroraTicketCard && !g.aurora_ticket);
        put(ticket, (uint8_t)(1 << p.ticket % 8));
        CHECK(gen3::mystery_gift(f).aurora_ticket);
    }
    CHECK(!gen3::mystery_gift(make_flash(Layout::RubySapphire)).there && !gen3::mystery_gift({}).there);
}

inline void test_gen3_library() {
    g_test = "gen3 library";
    using app::SaveEdit;
    using gen3::Layout;
    app::DataPaths paths{fresh_dir("lib-gen3")};
    app::SaveLibrary lib(paths);
    std::string err, id;
    lib.load(&err);
    lib.set_installed({fake_game("pokeemerald"), fake_game("pokefirered"), fake_game("pokered")});
    int64_t now = 1797295506;
    lib.set_unix_clock([&] { return now; });
    const std::string em = lib.cartridge_save("pokeemerald"), fr = lib.cartridge_save("pokefirered");
    const fs::path working = paths.sessions() / "pokeemerald-1" / "saves" / "Pokemon - Emerald Version (USA, Europe).srm";

    // No save yet: the game starts fresh, and the erased flash RetroArch writes at the end is no save.
    CHECK(lib.prepare_working_copy(em, working, &err));
    CHECK(!fs::exists(working));
    write_bytes(working, std::vector<uint8_t>(gen3::kFlashSize, 0xFF));
    CHECK(lib.commit(em, working, &err));
    CHECK(!fs::exists(lib.canonical_path(em)));
    CHECK(!lib.has_save_data(em));

    // The game saved: the library keeps the flash byte for byte and, for Emerald, the clock after it.
    const auto first = make_flash(Layout::Emerald, "MAY", 1, 2, 3, 4);
    write_bytes(working, first);
    CHECK(lib.differs_from_canonical(em, working));
    CHECK(lib.commit(em, working, &err));
    std::vector<uint8_t> stored = platform::read_bytes(lib.canonical_path(em)), flash, footer;
    CHECK(stored.size() == gen3::kFlashSize + gen3::kClockFooterSize);
    CHECK(gen3::split(stored, &flash, &footer) && flash == first);
    gen3::Clock clock;
    CHECK(gen3::read_footer(footer, &clock) && clock.latched == now && clock.control == 0x40);
    CHECK(lib.summarize(em).valid && lib.summarize(em).info.name == "MAY");
    CHECK(!lib.differs_from_canonical(em, working)); // the clock is not part of the comparison

    // The next session gets the flash alone (mGBA's clock is the computer's).
    fs::remove_all(working.parent_path());
    now += 600;
    CHECK(lib.prepare_working_copy(em, working, &err));
    CHECK(platform::read_bytes(working) == first);
    CHECK(!fs::exists(app::rtc_companion(working)));
    // A look at the game: nothing new is stored, not even a new clock.
    CHECK(lib.commit(em, working, &err));
    CHECK(platform::read_bytes(lib.canonical_path(em)) == stored);
    // A copy with mGBA's own footer after it is taken too: the flash, and the clock of now.
    const auto second = make_flash(Layout::Emerald, "MAY", 2, 0, 0, 5);
    write_bytes(working, second + gen3::footer_at(1, local_tm(2001, 1, 1, 1, 0, 0, 0)));
    CHECK(lib.commit(em, working, &err));
    stored = platform::read_bytes(lib.canonical_path(em));
    CHECK(gen3::split(stored, &flash, &footer) && flash == second && gen3::read_footer(footer, &clock) && clock.latched == now);
    // A copy of any other size is never stored: the library keeps what it had.
    write_bytes(working, std::vector<uint8_t>(0x10000, 0x11));
    CHECK(!lib.commit(em, working, &err) && !err.empty());
    CHECK(platform::read_bytes(lib.canonical_path(em)) == stored);

    // A clock that cannot be read (month 99, or all zero) is taken as none: the game starts.
    for (int k = 0; k < 2; k++) {
        std::vector<uint8_t> broken = second + footer;
        if (k == 0) broken[broken.size() - 16 + 1] = 0x99;
        else std::fill(broken.end() - 16, broken.end(), (uint8_t)0);
        write_bytes(lib.canonical_path(em), broken);
        fs::remove_all(working.parent_path());
        CHECK(lib.prepare_working_copy(em, working, &err));
        CHECK(platform::read_bytes(working) == second);
        CHECK(platform::read_bytes(lib.canonical_path(em)) == broken);
    }
    write_bytes(lib.canonical_path(em), stored);

    // Never stored over a save: an erased flash, or one with no whole copy. The commit fails (the
    // session then sets the copy aside) and the library keeps what it had.
    for (int k = 0; k < 3; k++) {
        std::vector<uint8_t> bad = k == 0 ? std::vector<uint8_t>(gen3::kFlashSize, 0xFF)
                                   : k == 1 ? std::vector<uint8_t>(gen3::kFlashSize, 0x00)
                                            : second;
        if (k == 2) bad[sector_at(bad, 1, 2) + 0x40] ^= 0x80; // its only copy (counter 5, the second) torn
        write_bytes(working, bad);
        CHECK(!lib.commit(em, working, &err) && !err.empty());
        CHECK(platform::read_bytes(lib.canonical_path(em)) == stored);
    }
    // Set aside, such a copy does not come back as a save; a whole one does, with the clock of now.
    write_bytes(working, std::vector<uint8_t>(gen3::kFlashSize, 0xFF));
    fs::path q = lib.quarantine(em, "pokeemerald-1", working, &err);
    CHECK(!q.empty() && lib.recover_quarantined(q.parent_path(), &id, &err) != SaveEdit::Ok);
    write_bytes(working, second);
    q = lib.quarantine(em, "pokeemerald-1", working, &err);
    CHECK(!q.empty() && lib.recover_quarantined(q.parent_path(), &id, &err) == SaveEdit::Ok);
    CHECK(gen3::split(platform::read_bytes(lib.canonical_path(id)), &flash, &footer) && flash == second &&
          gen3::read_footer(footer, &clock) && clock.latched == now);
    // What differs: the flash alone; an erased flash with no save yet is nothing new.
    write_bytes(working, second + gen3::footer_at(5, local_tm(2002, 2, 2, 2, 2, 2, 2)));
    CHECK(!lib.differs_from_canonical(em, working));
    write_bytes(working, first);
    CHECK(lib.differs_from_canonical(em, working));
    write_bytes(working, std::vector<uint8_t>(gen3::kFlashSize, 0xFF));
    CHECK(!lib.differs_from_canonical(fr, working));
    write_bytes(working, make_flash(Layout::FireRedLeafGreen));
    CHECK(lib.differs_from_canonical(fr, working));
    // 48 more bytes (a Game Boy clock's size) are no Game Boy Advance save.
    write_bytes(working, second + std::vector<uint8_t>(48, 0));
    CHECK(!lib.commit(em, working, &err));
    CHECK(platform::read_bytes(lib.canonical_path(em)) == stored);
    // A library file of a wrong size is no save to copy (nor to back up).
    write_bytes(lib.canonical_path(fr), std::vector<uint8_t>(1000, 1));
    CHECK(!lib.prepare_working_copy(fr, paths.sessions() / "pokefirered-1" / "saves" / "fr.srm", &err));
    CHECK(!lib.backup_before_session(fr, &err));
    fs::remove(lib.canonical_path(fr));

    // FireRed has no clock: its save is the flash alone, also from a copy with a footer.
    const fs::path fr_working = paths.sessions() / "pokefirered-1" / "saves" / "fr.srm";
    const auto leaf = make_flash(Layout::FireRedLeafGreen, "RED", 5, 6, 7);
    write_bytes(fr_working, leaf + gen3::footer_at(1, local_tm(2001, 1, 1, 1, 0, 0, 0)));
    CHECK(lib.commit(fr, fr_working, &err));
    CHECK(platform::read_bytes(lib.canonical_path(fr)) == leaf);

    // Backups: a session that only moved the clock brings the newest backup up to date.
    CHECK(lib.backup_before_session(em, &err));
    CHECK(lib.list_backups(em).size() == 1);
    now += 60;
    write_bytes(working, second);
    CHECK(lib.commit(em, working, &err)); // unchanged flash: not stored
    CHECK(lib.backup_before_session(em, &err));
    CHECK(lib.list_backups(em).size() == 1);
    // The same flash with another clock only updates the newest backup.
    {
        const auto newest_before = lib.list_backups(em);
        auto moved = platform::read_bytes(lib.canonical_path(em));
        const auto later = gen3::footer_at(now + 3600, local_tm(2026, 12, 15, 2, 1, 2, 3));
        std::copy(later.begin(), later.end(), moved.end() - 16);
        write_bytes(lib.canonical_path(em), moved);
        CHECK(lib.backup_before_session(em, &err));
        const auto after = lib.list_backups(em);
        CHECK(after.size() == newest_before.size() && !after.empty() && platform::read_bytes(after.front().path) == moved);
    }
    // Restoring a backup without a clock keeps the save's current clock; one with a clock keeps its own.
    const auto current = platform::read_bytes(lib.canonical_path(em));
    const auto current_clock = std::vector<uint8_t>(current.end() - 16, current.end());
    const fs::path old_backup = lib.backups_dir(em) / "20200101-000000.sav";
    write_bytes(old_backup, first);
    CHECK(lib.restore_backup(em, old_backup, &err) == SaveEdit::Ok);
    stored = platform::read_bytes(lib.canonical_path(em));
    CHECK(gen3::split(stored, &flash, &footer) && flash == first && footer == current_clock);
    const auto own_clock = gen3::footer_at(1700000000, local_tm(2023, 11, 14, 2, 22, 13, 20));
    write_bytes(old_backup, second + own_clock);
    CHECK(lib.restore_backup(em, old_backup, &err) == SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(em)) == second + own_clock);
    // A backup of a wrong size, or with no whole save, is not restored.
    write_bytes(old_backup, std::vector<uint8_t>(0x8000, 1));
    CHECK(lib.restore_backup(em, old_backup, &err) != SaveEdit::Ok);
    write_bytes(old_backup, std::vector<uint8_t>(gen3::kFlashSize, 0xFF));
    CHECK(lib.restore_backup(em, old_backup, &err) != SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(em)) == second + own_clock);
    // FireRed: a backup with a clock comes back without it, and none is added.
    const fs::path fr_backup = lib.backups_dir(fr) / "20200101-000000.sav";
    write_bytes(fr_backup, leaf + own_clock);
    CHECK(lib.restore_backup(fr, fr_backup, &err) == SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(fr)) == leaf);
    write_bytes(old_backup, first);
    CHECK(lib.restore_backup(em, old_backup, &err) == SaveEdit::Ok);
    stored = platform::read_bytes(lib.canonical_path(em));

    // Export: the plain 128 KiB, which mGBA and the common tools load.
    const fs::path out = fresh_dir("gen3-export") / "emerald.sav";
    CHECK(lib.export_save(em, out, &err) == SaveEdit::Ok);
    CHECK(platform::read_bytes(out) == first);

    // Import: plain, or with mGBA's footer; the clock is kept only by a game that has one.
    const fs::path in = fresh_dir("gen3-import");
    const auto em_foot = gen3::footer_at(1797000000, local_tm(2026, 12, 10, 4, 10, 20, 30));
    write_bytes(in / "plain.sav", make_flash(Layout::Emerald, "BRENDAN"));
    write_bytes(in / "footer.sav", make_flash(Layout::Emerald, "BRENDAN") + em_foot);
    write_bytes(in / "fr-footer.sav", make_flash(Layout::FireRedLeafGreen, "LEAF") + em_foot);
    write_bytes(in / "ruby.sav", make_flash(Layout::RubySapphire, "MAY"));
    write_bytes(in / "odd.sav", make_flash(Layout::Emerald) + std::vector<uint8_t>(10, 0));
    write_bytes(in / "erased.sav", std::vector<uint8_t>(gen3::kFlashSize, 0xFF));
    auto bad_clock = make_flash(Layout::Emerald) + em_foot;
    bad_clock[gen3::kFlashSize + 2] = 0x45; // day 45
    write_bytes(in / "badclock.sav", bad_clock);
    CHECK(lib.import_save("pokeemerald", in / "odd.sav", &id, &err) == SaveEdit::WrongSize);
    CHECK(lib.import_save("pokeemerald", in / "erased.sav", &id, &err) == SaveEdit::BadChecksum);
    CHECK(lib.import_save("pokeemerald", in / "ruby.sav", &id, &err) == SaveEdit::WrongGame);
    write_bytes(in / "zeroclock.sav", make_flash(Layout::Emerald, "ZERO") + std::vector<uint8_t>(16, 0));
    write_bytes(in / "plus48.sav", make_flash(Layout::Emerald) + std::vector<uint8_t>(48, 0));
    CHECK(lib.import_save("pokeemerald", in / "plus48.sav", &id, &err) == SaveEdit::WrongSize);
    // A clock that cannot be read is left out.
    CHECK(lib.import_save("pokeemerald", in / "badclock.sav", &id, &err) == SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(id)) == make_flash(Layout::Emerald));
    CHECK(lib.import_save("pokeemerald", in / "zeroclock.sav", &id, &err) == SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(id)) == make_flash(Layout::Emerald, "ZERO"));
    CHECK(lib.import_save("pokered", in / "plain.sav", &id, &err) == SaveEdit::WrongSize); // no Game Boy save's size
    write_bytes(in / "gb.sav", std::vector<uint8_t>(0x8000, 0));
    CHECK(lib.import_save("pokeemerald", in / "gb.sav", &id, &err) == SaveEdit::WrongSize);
    CHECK(lib.import_save("pokeemerald", in / "plain.sav", &id, &err) == SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(id)) == make_flash(Layout::Emerald, "BRENDAN"));
    CHECK(lib.cartridge_save("pokeemerald") == id);
    CHECK(lib.import_save("pokeemerald", in / "footer.sav", &id, &err) == SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(id)) == make_flash(Layout::Emerald, "BRENDAN") + em_foot);
    CHECK(lib.summarize(id).valid && lib.summarize(id).info.name == "BRENDAN");
    CHECK(lib.import_save("pokefirered", in / "fr-footer.sav", &id, &err) == SaveEdit::Ok);
    CHECK(platform::read_bytes(lib.canonical_path(id)) == make_flash(Layout::FireRedLeafGreen, "LEAF"));
    // The imported save starts a session like any other.
    const fs::path w2 = paths.sessions() / "pokeemerald-2" / "saves" / "e.srm";
    CHECK(lib.prepare_working_copy(lib.cartridge_save("pokeemerald"), w2, &err));
    CHECK(platform::read_bytes(w2) == make_flash(Layout::Emerald, "BRENDAN"));
}

// The app ended while it stored two Game Boy Advance saves of one session: the next start finishes
// it, in the library's form (Emerald with a clock, FireRed without); a copy that is no whole save
// is not finished but set aside.
inline void test_gen3_interrupted_store() {
    g_test = "gen3 interrupted store";
    using gen3::Layout;
    app::DataPaths paths{fresh_dir("gen3-interrupted")};
    std::string err;
    const auto em_old = make_flash(Layout::Emerald, "OLD", 1, 0, 0, 3), fr_old = make_flash(Layout::FireRedLeafGreen, "OLD", 1, 0, 0, 3);
    const auto em_new = make_flash(Layout::Emerald, "NEW", 2, 0, 0, 4), fr_new = make_flash(Layout::FireRedLeafGreen, "NEW", 2, 0, 0, 4);
    const auto old_clock = gen3::footer_at(1700000000, local_tm(2023, 11, 14, 2, 22, 13, 20));
    const fs::path sdir = paths.sessions() / "pokeemerald-1";
    const std::vector<app::SaveUse> uses = {{"pokeemerald", sdir / "saves" / "em.srm", 0}, {"pokefirered", sdir / "saves" / "fr.srm", 0}};
    auto crash = [&](const std::vector<uint8_t>& em_copy) {
        app::SaveLibrary lib(paths);
        lib.load(&err);
        lib.set_installed({fake_game("pokeemerald"), fake_game("pokefirered")});
        write_bytes(lib.canonical_path("pokeemerald"), em_old + old_clock);
        write_bytes(lib.canonical_path("pokefirered"), fr_old);
        app::SessionSaves s(lib, "pokeemerald-1", uses);
        CHECK(s.open() == app::SessionSaves::Open::Ok);
        write_bytes(uses[0].working, em_new);
        write_bytes(uses[1].working, fr_new);
        const fs::path crashed = paths.root / "crashed.json";
        fs::remove(crashed);
        int calls = 0;
        CHECK(lib.commit_all(uses, [&](const fs::path& target, std::string* e) {
                     if (++calls == 2) fs::copy_file(paths.library(), crashed); // one of two replaced
                     return platform::replace_with_temporary(target, e);
                 }).ok);
        // As the app left it: library.json says "storing", one save new, the other still old.
        write_bytes(lib.canonical_path("pokeemerald"), em_old + old_clock);
        fs::copy_file(crashed, paths.library(), fs::copy_options::overwrite_existing);
        write_bytes(uses[0].working, em_copy);
    };
    crash(em_new);
    {
        app::SaveLibrary again(paths);
        CHECK(again.load(&err).empty());
        std::vector<uint8_t> flash, footer;
        const auto em = platform::read_bytes(again.canonical_path("pokeemerald"));
        CHECK(em.size() == gen3::kFlashSize + gen3::kClockFooterSize && gen3::split(em, &flash, &footer) && flash == em_new &&
              gen3::read_footer(footer, nullptr));
        CHECK(platform::read_bytes(again.canonical_path("pokefirered")) == fr_new);
        CHECK(!again.is_locked("pokeemerald") && !again.is_locked("pokefirered"));
    }
    // The same with Emerald's copy erased by then: nothing is stored, both copies set aside.
    auto torn = em_new;
    std::fill(torn.begin(), torn.end(), (uint8_t)0xFF);
    crash(torn);
    {
        app::SaveLibrary third(paths);
        CHECK(third.load(&err).size() == 2);
        CHECK(platform::read_bytes(third.canonical_path("pokeemerald")) == em_old + old_clock);
    }
}

inline void test_gen3_roms() {
    g_test = "gen3 roms";
    CHECK(app::rom_candidate("Pokemon - Emerald Version (USA, Europe).gba"));
    CHECK(app::rom_candidate("x.GBA"));
    // A made-up header: a branch, the fixed byte, the game code and the version.
    auto header = [](const char* code, uint8_t version) {
        std::vector<uint8_t> r(0x200, 0);
        r[3] = 0xEA;
        r[0xB2] = 0x96;
        for (int i = 0; i < 4; i++) r[0xAC + i] = (uint8_t)code[i];
        r[0xBC] = version;
        return r;
    };
    struct {
        const char* code;
        uint8_t version;
        const char *game, *detail;
    } cases[] = {
        {"AXVE", 0, "pokeruby", "USA"},          {"AXVE", 1, "pokeruby", "USA, Rev 1"},
        {"AXPJ", 0, "pokesapphire", "Japan"},    {"BPEE", 0, "pokeemerald", "USA"},
        {"BPRE", 0, "pokefirered", "USA"},       {"BPGD", 1, "pokeleafgreen", "Germany, Rev 1"},
        {"BPPE", 0, "pokepinballrs", "USA"}, // Pinball: Ruby & Sapphire
        {"B24E", 0, "pokemdred", "USA"},     // Mystery Dungeon: Red Rescue Team
        {"BUUJ", 0, "", ""},                 // a distribution cartridge
        {"ZZZE", 0, "", ""},                 // no game of the catalogue
    };
    const auto shipped = app::parse_games_json(platform::read_text(games_json_path), nullptr);
    for (const auto& c : cases) {
        const auto r = header(c.code, c.version);
        const auto like = app::resemble(r.data(), r.size(), shipped);
        CHECK(like.game_id == c.game);
        if (*c.game) CHECK(like.detail == c.detail);
    }
    auto no_branch = header("BPEE", 0);
    no_branch[3] = 0;
    CHECK(app::resemble(no_branch.data(), no_branch.size(), shipped).game_id.empty());
    // In a folder: a .gba of another revision, loose and in a subfolder's .zip, is listed as like the game.
    const fs::path dir = fresh_dir("gen3-roms");
    write_bytes(dir / "gba" / "ruby.gba", header("AXVE", 0));
    const auto catalog = app::parse_games_json(platform::read_text(games_json_path), nullptr);
    std::vector<app::RomFileStamp> files;
    CHECK(app::list_rom_files(dir, &files) && files.size() == 1);
    CHECK(!files.empty() && (files[0].path == "gba/ruby.gba" || files[0].path == "gba\\ruby.gba"));
    const auto e = app::identify_rom(dir / "gba" / "ruby.gba", "gba/ruby.gba", catalog);
    CHECK(!e.recognised() && e.like == "pokeruby" && e.like_detail == "USA" && e.problem.empty());
    // Zipped two folders down, the same; an unknown language letter is shown as it is.
    write_bytes(dir / "gba" / "more" / "fire.zip", rom_tests::make_zip({{"Fire.gba", header("BPRX", 0), {}}}));
    const auto z = app::identify_rom(dir / "gba" / "more" / "fire.zip", "gba/more/fire.zip", catalog);
    CHECK(!z.recognised() && z.like == "pokefirered" && z.like_detail == "X" && z.problem.empty());
    files.clear();
    CHECK(app::list_rom_files(dir, &files) && files.size() == 2);
    // The note for another revision names the dump that is wanted: the game's accepted one.
    struct Pin {
        const char *id, *sha1, *label;
    } pins[] = {
        {"pokeruby", "5b64eacf892920518db4ec664e62a086dd5f5bc8", "Pokemon - Ruby Version (USA, Europe) (Rev 2)"},
        {"pokesapphire", "89b45fb172e6b55d51fc0e61989775187f6fe63c", "Pokemon - Sapphire Version (USA, Europe) (Rev 2)"},
        {"pokeemerald", "f3ae088181bf583e55daf962a92bb46f4f1d07b7", "Pokemon - Emerald Version (USA, Europe)"},
        {"pokefirered", "dd5945db9b930750cb39d00c84da8571feebf417", "Pokemon - FireRed Version (USA, Europe) (Rev 1)"},
        {"pokeleafgreen", "7862c67bdecbe21d1d69ce082ce34327e1c6ed5e", "Pokemon - LeafGreen Version (USA, Europe) (Rev 1)"},
    };
    for (const Pin& p : pins) {
        const app::CatalogGame* g = nullptr;
        for (const app::CatalogGame& c : catalog)
            if (c.id == p.id) g = &c;
        CHECK(g && g->platform == "gba" && g->core == "mgba" && g->accepted.size() == 1);
        if (g && !g->accepted.empty()) CHECK(g->accepted[0].rom_sha1 == p.sha1 && g->accepted[0].label == p.label);
    }
}

} // namespace gen3_tests
