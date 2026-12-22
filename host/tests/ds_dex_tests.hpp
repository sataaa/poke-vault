// The National Pokédex of the DS games: the Gen 4 and Gen 5 saves' owned flags (block checksums, the
// newest whole copy), the size rule at 493 and 649, the names of Sinnoh and Unova, and the DS
// pictures: the ROM's file system read as it streams, NARC archives, LZ11, NCGR tiles, NCLR palettes,
// Gen 4's scrambled pixels and Gen 5's four-piece pictures. Made-up bytes only: no ROM or save data
// from a cartridge. Included by test_main.cpp.
#pragma once

#include "app/DexPictures.hpp"
#include "app/Gen45Save.hpp"
#include "app/NitroFs.hpp"
#include "app/Pokedex.hpp"
#include "platform/Inflate.hpp"

namespace ds_dex_tests {

using namespace pv;
namespace dex = app::dex;
namespace gen45 = app::gen45;
namespace nitro = app::nitro;

inline app::gen1::OwnedSet flags(const std::vector<int>& species) {
    app::gen1::OwnedSet s;
    for (int n : species) s.set(n - 1);
    return s;
}

inline void le16(std::vector<uint8_t>& b, size_t at, uint32_t v) {
    b[at] = (uint8_t)v;
    b[at + 1] = (uint8_t)(v >> 8);
}
inline void le32(std::vector<uint8_t>& b, size_t at, uint32_t v) {
    le16(b, at, v & 0xFFFF);
    le16(b, at + 2, v >> 16);
}
inline void add16(std::vector<uint8_t>& b, uint32_t v) { b.push_back((uint8_t)v), b.push_back((uint8_t)(v >> 8)); }
inline void add32(std::vector<uint8_t>& b, uint32_t v) { add16(b, v & 0xFFFF), add16(b, v >> 16); }
inline void add_magic(std::vector<uint8_t>& b, const char* m) { b.insert(b.end(), m, m + 4); }

// --- saves

// One Gen 4 copy (at 0 or 0x40000) owning `species`, with save counter `count`, sealed as the game does.
inline void gen4_copy(std::vector<uint8_t>& s, gen45::Layout l, size_t half, uint32_t count, const std::vector<int>& species,
                      uint32_t date = 0x20060623) {
    const gen45::Geometry g = gen45::geometry(l);
    const size_t at = half;
    std::fill(s.begin() + at, s.begin() + at + g.block, 0);
    le32(s, at + g.dex, 0xBEEFCAFE);
    for (int n : species) s[at + g.dex + g.owned + (n - 1) / 8] |= (uint8_t)(1 << ((n - 1) % 8));
    const size_t footer = at + g.block - g.footer;
    le32(s, footer, count);
    if (g.footer >= 0x14) le32(s, footer + 4, count);
    le32(s, at + g.block - 0xC, (uint32_t)g.block);
    le32(s, at + g.block - 0x8, date);
    le16(s, at + g.block - 2, gen45::crc16(&s[at], g.block - g.footer));
}

// A Gen 5 Pokédex block (first copy, or the second at `backup`) owning `species`.
inline void gen5_copy(std::vector<uint8_t>& s, gen45::Layout l, bool second, const std::vector<int>& species) {
    const gen45::Geometry g = gen45::geometry(l);
    const size_t at = g.dex + (second ? g.backup : 0);
    std::fill(s.begin() + at, s.begin() + at + g.block, 0);
    le32(s, at, 0xBEEFCAFE);
    for (int n : species) s[at + g.owned + (n - 1) / 8] |= (uint8_t)(1 << ((n - 1) % 8));
    le16(s, at + g.block + 2, gen45::crc16(&s[at], g.block));
}

inline std::vector<uint8_t> blank_save() { return std::vector<uint8_t>(gen45::kSaveSize, 0xFF); }

// The Wonder Cards a Gen 4 save received, and whether its menu has MYSTERY GIFT.
inline void test_gen4_cards() {
    g_test = "ds dex: gen4 cards";
    for (const auto& [l, flags] : {std::pair{gen45::Layout::DiamondPearl, (size_t)0xA6D0}, {gen45::Layout::Platinum, (size_t)0xB4C0}, {gen45::Layout::HeartGoldSoulSilver, (size_t)0x9D3C}}) {
        auto s = blank_save();
        CHECK(gen45::received_cards(s, l).empty() && gen45::mystery_gift_open(s, l)); // no whole copy
        gen4_copy(s, l, 0, 1, {1});
        const gen45::Geometry g = gen45::geometry(l);
        const auto set = [&](uint8_t open) {
            std::fill_n(s.begin() + (ptrdiff_t)flags, 0x100, (uint8_t)0);
            s[72] = open;
            if (open) s[flags] = 0x82, s[flags + 7] = 0x40, s[flags + 0xFF] = 0x80; // cards 1, 7 and 62; the last bit is no card
            le16(s, g.block - 2, gen45::crc16(&s[0], g.block - g.footer));
        };
        set(0);
        CHECK(gen45::received_cards(s, l).empty() && !gen45::mystery_gift_open(s, l));
        set(1);
        CHECK((gen45::received_cards(s, l) == std::vector<int>{1, 7, 62}) && gen45::mystery_gift_open(s, l));
    }
}

inline void test_gen4_owned_flags() {
    test_gen4_cards();
    g_test = "ds dex: gen4 owned flags";
    CHECK(gen45::crc16((const uint8_t*)"123456789", 9) == 0x29B1); // CRC-16/CCITT-FALSE's check value
    for (gen45::Layout l : {gen45::Layout::DiamondPearl, gen45::Layout::Platinum, gen45::Layout::HeartGoldSoulSilver}) {
        CHECK(gen45::gen4(l));
        app::gen1::OwnedSet got;
        // One whole copy, in either half.
        auto s = blank_save();
        gen4_copy(s, l, 0, 3, {1, 252, 387, 493});
        CHECK(gen45::read(s, &got) == l && got == flags({1, 252, 387, 493}));
        s = blank_save();
        gen4_copy(s, l, 0x40000, 1, {387});
        CHECK(gen45::read(s, &got) == l && got == flags({387}));
        // Two: the newer counts; a newer one that is damaged gives way to the older.
        s = blank_save();
        gen4_copy(s, l, 0, 4, {387});
        gen4_copy(s, l, 0x40000, 5, {387, 493});
        CHECK(gen45::read(s, &got) == l && got == flags({387, 493}));
        s[0x40000 + 0x100] ^= 1;
        CHECK(gen45::read(s, &got) == l && got == flags({387}));
        // A counter never written is older than any.
        s = blank_save();
        gen4_copy(s, l, 0, 0xFFFFFFFF, {1});
        gen4_copy(s, l, 0x40000, 2, {2});
        CHECK(gen45::read(s, &got) == l && got == flags({2}));
        // The Korean date stamp is a date the games write too; another is not.
        s = blank_save();
        gen4_copy(s, l, 0, 1, {400}, 0x20070903);
        CHECK(gen45::read(s, &got) == l && got == flags({400}));
        s = blank_save();
        gen4_copy(s, l, 0, 1, {400}, 0x20991231);
        CHECK(gen45::read(s, &got) == gen45::Layout::None);
        // The block's own size, its checksum and the Pokédex's mark must all hold.
        const gen45::Geometry g = gen45::geometry(l);
        s = blank_save();
        gen4_copy(s, l, 0, 1, {400});
        auto t = s;
        le32(t, g.block - 0xC, (uint32_t)g.block + 4);
        CHECK(gen45::read(t, nullptr) == gen45::Layout::None);
        t = s;
        t[g.block - 2] ^= 0x80;
        CHECK(gen45::read(t, nullptr) == gen45::Layout::None);
        t = s;
        le32(t, g.dex, 0xCAFEBEEF);
        le16(t, g.block - 2, gen45::crc16(&t[0], g.block - g.footer));
        CHECK(gen45::read(t, nullptr) == gen45::Layout::None);
        // Too short.
        CHECK(gen45::read(std::vector<uint8_t>(s.begin(), s.begin() + 0x40000), nullptr) == gen45::Layout::None);
    }
    // An emulator's footer after the 512 KiB (DeSmuME's .dsv) changes nothing.
    auto s = blank_save();
    gen4_copy(s, gen45::Layout::Platinum, 0, 1, {387});
    s.resize(s.size() + 122, '|');
    const auto sum = app::summarize_bytes(s);
    CHECK(sum.has_data && sum.ds_dex && !sum.valid && !sum.gen3 && sum.info.owned == flags({387}));
}

inline void test_gen5_owned_flags() {
    g_test = "ds dex: gen5 owned flags";
    // The sizes as real saves have them (their CRC-16 covers exactly this many bytes): Black 2 and
    // White 2's Pokédex block is 8 bytes longer than Black and White's.
    CHECK(gen45::geometry(gen45::Layout::BlackWhite).block == 0x4D4);
    CHECK(gen45::geometry(gen45::Layout::Black2White2).block == 0x4DC);
    CHECK(gen45::geometry(gen45::Layout::BlackWhite).dex == 0x21600);
    CHECK(gen45::geometry(gen45::Layout::Black2White2).dex == 0x21400);
    for (gen45::Layout l : {gen45::Layout::BlackWhite, gen45::Layout::Black2White2}) {
        CHECK(!gen45::gen4(l));
        app::gen1::OwnedSet got;
        auto s = blank_save();
        gen5_copy(s, l, false, {1, 386, 387, 493, 494, 649});
        CHECK(gen45::read(s, &got) == l && got == flags({1, 386, 387, 493, 494, 649}));
        // The first copy damaged: the second is read.
        gen5_copy(s, l, true, {494});
        s[gen45::geometry(l).dex + 0x40] ^= 1;
        CHECK(gen45::read(s, &got) == l && got == flags({494}));
        // Both damaged: nothing.
        s[gen45::geometry(l).dex + gen45::geometry(l).backup + 0x40] ^= 1;
        CHECK(gen45::read(s, &got) == gen45::Layout::None);
    }
    // A blank or unknown 512 KiB save is a save with data the Pokédex cannot read, as before.
    auto noise = blank_save();
    for (size_t i = 0; i < noise.size(); i++) noise[i] = (uint8_t)(i * 7 + (i >> 9));
    const auto sum = app::summarize_bytes(noise);
    CHECK(sum.has_data && !sum.ds_dex && !sum.valid);
    CHECK(!app::summarize_bytes(blank_save()).has_data);
}

// --- the trainer: name, play time and badges

// Gen 4: the trainer's place in the general block (as real saves hold it), the copy sealed again.
inline void gen4_trainer(std::vector<uint8_t>& s, gen45::Layout l, size_t half, const std::vector<uint16_t>& name, uint8_t badges,
                         uint8_t kanto, uint16_t hours, uint8_t minutes, uint8_t seconds) {
    const gen45::Geometry g = gen45::geometry(l);
    const size_t at = half, n = l == gen45::Layout::Platinum ? 0x68 : 0x64;
    for (size_t i = 0; i < 8; i++) le16(s, at + n + 2 * i, i < name.size() ? name[i] : i == name.size() ? 0xFFFF : 0);
    s[at + n + 0x1A] = badges;
    if (l == gen45::Layout::HeartGoldSoulSilver) s[at + 0x83] = kanto;
    le16(s, at + n + 0x22, hours);
    s[at + n + 0x24] = minutes;
    s[at + n + 0x25] = seconds;
    le16(s, at + g.block - 2, gen45::crc16(&s[at], g.block - g.footer));
}

// Gen 5: the trainer block (name, play time) and the block with the badges, each with its CRC-16,
// in the first copy or the second.
inline void gen5_trainer(std::vector<uint8_t>& s, gen45::Layout l, bool second, const std::u16string& name, uint8_t badges,
                         uint16_t hours, uint8_t minutes, uint8_t seconds) {
    const bool b2 = l == gen45::Layout::Black2White2;
    const size_t copy = second ? gen45::geometry(l).backup : 0;
    const size_t t = 0x19400 + copy, ts = b2 ? 0xB0 : 0x68, m = (b2 ? 0x21100 : 0x21200) + copy, ms = b2 ? 0xF0 : 0xEC;
    std::fill(s.begin() + t, s.begin() + t + ts, 0);
    for (size_t i = 0; i < 8; i++) le16(s, t + 4 + 2 * i, i < name.size() ? name[i] : i == name.size() ? 0xFFFF : 0);
    le16(s, t + 0x24, hours);
    s[t + 0x26] = minutes;
    s[t + 0x27] = seconds;
    le16(s, t + ts + 2, gen45::crc16(&s[t], ts));
    std::fill(s.begin() + m, s.begin() + m + ms, 0);
    s[m + 4] = badges;
    le16(s, m + ms + 2, gen45::crc16(&s[m], ms));
}

// Gen 4's own characters: 0x121.. the digits, 0x12B.. A to Z, 0x145.. a to z, 0x1DE the space
// (anything else here: 0x0001, which the table does not read).
inline std::vector<uint16_t> gen4_text(const std::string& ascii) {
    std::vector<uint16_t> out;
    for (char c : ascii)
        out.push_back(c >= '0' && c <= '9' ? (uint16_t)(0x121 + (c - '0')) : c >= 'A' && c <= 'Z' ? (uint16_t)(0x12B + (c - 'A'))
                      : c >= 'a' && c <= 'z' ? (uint16_t)(0x145 + (c - 'a')) : c == ' ' ? (uint16_t)0x1DE : (uint16_t)0x0001);
    return out;
}

inline void test_gen4_trainer() {
    g_test = "ds dex: gen4 trainer";
    CHECK(gen45::gen4_char(0x121) == "0" && gen45::gen4_char(0x12A) == "9" && gen45::gen4_char(0x12B) == "A" &&
          gen45::gen4_char(0x144) == "Z" && gen45::gen4_char(0x145) == "a" && gen45::gen4_char(0x15E) == "z");
    CHECK(gen45::gen4_char(0x1DE) == " ");
    CHECK(gen45::gen4_char(0x0001) == "?" && gen45::gen4_char(0x1DD) == "?" && gen45::gen4_char(0x15F) == "?");
    const std::pair<gen45::Layout, const char*> kinds[] = {{gen45::Layout::DiamondPearl, "diamondpearl"},
                                                           {gen45::Layout::Platinum, "platinum"},
                                                           {gen45::Layout::HeartGoldSoulSilver, "heartgoldsoulsilver"}};
    for (const auto& [l, key] : kinds) {
        const bool hgss = l == gen45::Layout::HeartGoldSoulSilver;
        auto s = blank_save();
        gen4_copy(s, l, 0, 7, {25});
        gen4_trainer(s, l, 0, gen4_text("Lucas2"), 0xFF, 0x0F, 123, 45, 6);
        app::gen1::Info info;
        CHECK(gen45::read_trainer(s, l, &info));
        CHECK_MSG(info.name == "Lucas2" && info.hours == 123 && info.minutes == 45 && info.seconds == 6, key);
        CHECK_MSG(info.badges == (hgss ? 12 : 8), key);
        // The newer copy is read, as its Pokédex is; a newer one damaged gives way.
        gen4_copy(s, l, 0x40000, 8, {25, 26});
        gen4_trainer(s, l, 0x40000, gen4_text("Dawn"), 0x03, 0, 124, 0, 0);
        CHECK(gen45::read_trainer(s, l, &info) && info.name == "Dawn" && info.hours == 124 && info.badges == 2);
        s[0x40000 + 0x200] ^= 1;
        CHECK(gen45::read_trainer(s, l, &info) && info.name == "Lucas2");
        // A full name has no end mark; a character outside the table is "?", never a guess.
        gen4_trainer(s, l, 0, {0x12B, 0x12C, 0x12D, 0x12E, 0x12F, 0x130, 0x131, 0x01DD}, 0, 0, 1, 2, 3);
        CHECK(gen45::read_trainer(s, l, &info) && info.name == "ABCDEFG?");
        gen4_trainer(s, l, 0, gen4_text("Al Bo"), 0, 0, 1, 2, 3);
        CHECK(gen45::read_trainer(s, l, &info) && info.name == "Al Bo");
        // The clock stops at 999:59: more is no trainer read right.
        gen4_trainer(s, l, 0, gen4_text("Lucas"), 0, 0, 999, 59, 59);
        CHECK(gen45::read_trainer(s, l, &info) && info.hours == 999);
        gen4_trainer(s, l, 0, gen4_text("Lucas"), 0, 0, 1000, 0, 0);
        CHECK(!gen45::read_trainer(s, l, &info));
        // A play time no game shows is no trainer.
        gen4_trainer(s, l, 0, gen4_text("Lucas"), 0, 0, 1, 60, 0);
        CHECK(!gen45::read_trainer(s, l, &info));
        // The summary of a game of this layout reads it; of another DS layout, it does not.
        gen4_trainer(s, l, 0, gen4_text("Lucas"), 0x01, 0, 9, 8, 7);
        const app::SaveSummary sum = app::summarize_bytes(s, key);
        CHECK_MSG(sum.valid && sum.ds_dex && sum.info.name == "Lucas" && sum.info.badges == 1 && sum.info.hours == 9 &&
                      sum.info.owned == flags({25}),
                  key);
        const app::SaveSummary other = app::summarize_bytes(s, hgss ? "platinum" : "heartgoldsoulsilver");
        CHECK(other.has_data && !other.valid && !other.ds_dex);
        // No whole copy: nothing is read.
        s[0x100] ^= 1;
        CHECK(!gen45::read_trainer(s, l, &info));
        const app::SaveSummary broken = app::summarize_bytes(s, key);
        CHECK(broken.has_data && !broken.valid && !broken.ds_dex);
    }
    CHECK(!app::summarize_bytes(blank_save(), "diamondpearl").has_data);
}

inline void test_gen5_trainer() {
    g_test = "ds dex: gen5 trainer";
    const std::pair<gen45::Layout, const char*> kinds[] = {{gen45::Layout::BlackWhite, "blackwhite"},
                                                           {gen45::Layout::Black2White2, "black2white2"}};
    for (const auto& [l, key] : kinds) {
        auto s = blank_save();
        gen5_copy(s, l, false, {495});
        gen5_trainer(s, l, false, u"Hilda", 0x7F, 210, 9, 59);
        app::gen1::Info info;
        CHECK_MSG(gen45::read_trainer(s, l, &info), key);
        CHECK(info.name == "Hilda" && info.badges == 7 && info.hours == 210 && info.minutes == 9 && info.seconds == 59);
        // UTF-16: any letter, a Japanese name too (UTF-8 out); a lone surrogate half is "?".
        gen5_trainer(s, l, false, u"\u30C8\u30A6\u30E4", 0, 1, 2, 3);
        CHECK(gen45::read_trainer(s, l, &info) && info.name == "\xE3\x83\x88\xE3\x82\xA6\xE3\x83\xA4");
        gen5_trainer(s, l, false, std::u16string(1, (char16_t)0xD800) + u"A", 0, 1, 2, 3);
        CHECK(gen45::read_trainer(s, l, &info) && info.name == "?A");
        // Controls (C0, DEL, C1), direction and format marks and noncharacters are "?" too.
        for (const char16_t bad : {(char16_t)0x0007, (char16_t)0x007F, (char16_t)0x0085, (char16_t)0x009F, (char16_t)0x200E,
                                   (char16_t)0x200F, (char16_t)0x202A, (char16_t)0x202E, (char16_t)0x2066, (char16_t)0x2069,
                                   (char16_t)0xFFFE}) {
            gen5_trainer(s, l, false, u"A" + std::u16string(1, bad) + u"B", 0, 1, 2, 3);
            CHECK_MSG(gen45::read_trainer(s, l, &info) && info.name == "A?B", std::to_string((int)bad));
        }
        gen5_trainer(s, l, false, u"\u00E9\u00A0\u2010", 0, 1, 2, 3); // e acute, no-break space, hyphen: shown
        CHECK(gen45::read_trainer(s, l, &info) && info.name == "\xC3\xA9\xC2\xA0\xE2\x80\x90");
        // The clock stops at 999:59.
        gen5_trainer(s, l, false, u"Max", 0, 999, 59, 59);
        CHECK(gen45::read_trainer(s, l, &info) && info.hours == 999);
        gen5_trainer(s, l, false, u"Max", 0, 1000, 0, 0);
        CHECK(!gen45::read_trainer(s, l, &info));
        // The first copy's badge block damaged: the second copy is read whole, never half of each.
        gen5_trainer(s, l, false, u"First", 0x01, 1, 0, 0);
        gen5_trainer(s, l, true, u"Second", 0x03, 2, 0, 0);
        CHECK(gen45::read_trainer(s, l, &info) && info.name == "First");
        s[(l == gen45::Layout::Black2White2 ? 0x21100 : 0x21200) + 8] ^= 1;
        CHECK(gen45::read_trainer(s, l, &info) && info.name == "Second" && info.badges == 2 && info.hours == 2);
        const app::SaveSummary sum = app::summarize_bytes(s, key);
        CHECK(sum.valid && sum.ds_dex && sum.info.name == "Second" && sum.info.owned == flags({495}));
        // Both damaged: nothing, though the Pokédex is still read.
        s[0x19400 + gen45::geometry(l).backup + 6] ^= 1;
        CHECK(!gen45::read_trainer(s, l, &info));
        const app::SaveSummary dex_only = app::summarize_bytes(s, key);
        CHECK(dex_only.has_data && dex_only.ds_dex && !dex_only.valid);
    }
    // Black and White's blocks are not Black 2 and White 2's.
    auto s = blank_save();
    gen5_copy(s, gen45::Layout::BlackWhite, false, {495});
    gen5_trainer(s, gen45::Layout::BlackWhite, false, u"N", 0, 1, 0, 0);
    app::gen1::Info info;
    CHECK(!gen45::read_trainer(s, gen45::Layout::Black2White2, &info));
    CHECK(!app::summarize_bytes(s, "black2white2").valid);
}

// A save shorter than a DS cartridge's 512 KiB gives no trainer, from either generation.
inline void test_trainer_short_save() {
    g_test = "ds dex: trainer of a short save";
    auto four = blank_save();
    gen4_copy(four, gen45::Layout::DiamondPearl, 0, 7, {25});
    gen4_trainer(four, gen45::Layout::DiamondPearl, 0, gen4_text("Lucas"), 0x01, 0, 1, 2, 3);
    auto five = blank_save();
    gen5_copy(five, gen45::Layout::BlackWhite, false, {495});
    gen5_trainer(five, gen45::Layout::BlackWhite, false, u"Hilda", 0x01, 1, 2, 3);
    app::gen1::Info info;
    CHECK(gen45::read_trainer(four, gen45::Layout::DiamondPearl, &info) && gen45::read_trainer(five, gen45::Layout::BlackWhite, &info));
    four.resize(four.size() - 1);
    five.resize(0x20000);
    info = app::gen1::Info{};
    CHECK(!gen45::read_trainer(four, gen45::Layout::DiamondPearl, &info) && info.name.empty());
    CHECK(!gen45::read_trainer(five, gen45::Layout::BlackWhite, &info) && info.name.empty());
    CHECK(!gen45::read_trainer({}, gen45::Layout::Platinum, &info));
    CHECK(!app::summarize_bytes(four, "diamondpearl").valid && !app::summarize_bytes(five, "blackwhite").valid);
}

// --- the size rule and the names

inline app::InstalledGame game(const std::string& id) {
    app::InstalledGame g;
    g.game.id = id;
    return g;
}

inline void test_size_and_names() {
    g_test = "ds dex: generations, size and names";
    // The catalogue's DS games with a Pokédex, by layout: kept as a battery save.
    const auto catalog = app::parse_games_json(platform::read_text(games_json_path), nullptr);
    app::use_game_definitions(catalog);
    const std::pair<const char*, const char*> games[] = {
        {"pokediamond", "diamondpearl"}, {"pokepearl", "diamondpearl"},       {"pokeplatinum", "platinum"},
        {"pokeheartgold", "heartgoldsoulsilver"}, {"pokesoulsilver", "heartgoldsoulsilver"}, {"pokeblack", "blackwhite"},
        {"pokewhite", "blackwhite"}, {"pokeblack2", "black2white2"},   {"pokewhite2", "black2white2"}};
    const auto r = dex::roster(catalog);
    for (const auto& [id, layout] : games) {
        CHECK_MSG(app::layout_of_game(id) == layout && app::format_for_game(id) == app::SaveFormat::Battery, id);
        CHECK_MSG(std::find(r.begin(), r.end(), id) != r.end(), id);
        CHECK(app::known_save_layout(layout));
    }
    CHECK(dex::generation_of_game("pokeranger") == nullptr && dex::generation_of_game("pokedash") == nullptr);
    CHECK(dex::generation_of_game("pokeplatinum")->number == 4 && dex::generation_of_game("pokewhite2")->number == 5);
    // 493 with any Gen 4 game, 649 with any Gen 5 game; spin-offs add nothing.
    CHECK(dex::dex_size({game("pokediamond")}) == 493 && dex::dex_size({game("pokeheartgold"), game("pokered")}) == 493);
    CHECK(dex::dex_size({game("pokeblack"), game("pokeemerald")}) == 649 && dex::dex_size({game("pokewhite2")}) == 649);
    CHECK(dex::dex_size({game("pokeranger"), game("pokeemerald")}) == 386);
    const dex::Generation* sinnoh = dex::generation_at(387);
    const dex::Generation* unova = dex::generation_at(649);
    CHECK(sinnoh && sinnoh->first == 387 && sinnoh->last == 493 && std::string(sinnoh->region) == "Sinnoh");
    CHECK(unova && unova->first == 494 && unova->last == 649 && std::string(unova->region) == "Unova");
    CHECK(dex::generation_at(386)->number == 3 && dex::generation_at(493)->number == 4 && !dex::generation_at(650));
    // Names through the table (any shift would move one of these).
    const std::pair<int, const char*> names[] = {
        {386, "Deoxys"},     {387, "Turtwig"},  {399, "Bidoof"},      {417, "Pachirisu"}, {439, "Mime Jr."},  {445, "Garchomp"},
        {448, "Lucario"},    {474, "Porygon-Z"}, {479, "Rotom"},      {487, "Giratina"},  {493, "Arceus"},    {494, "Victini"},
        {497, "Serperior"},  {531, "Audino"},   {550, "Basculin"},    {571, "Zoroark"},   {587, "Emolga"},    {601, "Klinklang"},
        {612, "Haxorus"},    {625, "Bisharp"},  {635, "Hydreigon"},   {643, "Reshiram"},  {646, "Kyurem"},    {649, "Genesect"}};
    for (const auto& [n, name] : names) CHECK_MSG(std::string(dex::species_name(n)) == name, std::to_string(n));
    CHECK(std::string(dex::species_name(650)).empty());
    // The jump chips: Sinnoh at No.387, Unova at No.494.
    std::vector<int> all;
    for (int n = 1; n <= 649; n++) all.push_back(n);
    const auto s = dex::sections(all, 649);
    CHECK(s.size() == 5 && s[3].place == 386 && s[4].place == 493 && s[4].generation->first == 494);
    CHECK(dex::sections(std::vector<int>(all.begin(), all.begin() + 493), 493).size() == 4);
    // Owners and lists reach 649.
    dex::Owners o(r);
    o.add("pokeplatinum", flags({387, 493}));
    o.add("pokeblack2", flags({494, 649}));
    CHECK(o.owned(649) && o.owned(387) && !o.owned(650) && dex::owned_count(o, 649) == 4 && dex::owned_count(o, 493) == 2);
    CHECK(dex::list_species(o, 649, dex::Filter::Owned) == (std::vector<int>{387, 493, 494, 649}));
}

// --- inflate, streamed

// DEFLATE in one fixed-Huffman block, from literals and copies (length, distance) as given.
struct Deflater {
    std::vector<uint8_t> out;
    uint32_t acc = 0;
    int n = 0;
    void put(uint32_t v, int bits) {
        acc |= v << n;
        n += bits;
        while (n >= 8) out.push_back((uint8_t)acc), acc >>= 8, n -= 8;
    }
    void code(uint32_t c, int len) { // Huffman codes go most significant bit first
        for (int i = len - 1; i >= 0; i--) put((c >> i) & 1, 1);
    }
    void symbol(int s) {
        if (s < 144) code(0x30 + s, 8);
        else if (s < 256) code(0x190 + s - 144, 9);
        else if (s < 280) code(s - 256, 7);
        else code(0xC0 + s - 280, 8);
    }
    void start() { put(1, 1), put(1, 2); }
    void literal(uint8_t b) { symbol(b); }
    void copy258(int distance) {
        static const int base[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537,
                                   2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577, 32769};
        symbol(285);
        int i = 0;
        while (base[i + 1] <= distance) i++;
        code(i, 5);
        put(distance - base[i], i < 4 ? 0 : i / 2 - 1);
    }
    std::vector<uint8_t> finish() {
        symbol(256);
        if (n) out.push_back((uint8_t)acc);
        return out;
    }
};

inline void test_inflate_stream() {
    g_test = "ds dex: inflate streamed";
    // 20,000 bytes of noise, then copies from 20,000 and 1 back: about 150 KiB, well past the window.
    Deflater d;
    d.start();
    std::vector<uint8_t> want;
    uint32_t x = 7;
    for (int i = 0; i < 20000; i++) {
        const uint8_t b = (uint8_t)((x = x * 1103515245u + 12345u) >> 24);
        d.literal(b);
        want.push_back(b);
    }
    for (int k = 0; k < 500; k++) {
        const int dist = k % 3 ? 20000 : 1;
        d.copy258(dist);
        for (int i = 0; i < 258; i++) want.push_back(want[want.size() - dist]);
    }
    std::vector<uint8_t> packed = d.finish();
    std::vector<uint8_t> flat;
    std::string err;
    CHECK(platform::inflate_raw(packed.data(), packed.size(), want.size(), &flat, &err) && flat == want);
    // Pulled 1,000 bytes at a time, handed on in pieces.
    auto streamed = [&](size_t max_out, size_t stop_after, std::vector<uint8_t>* got, std::string* why) {
        size_t at = 0;
        got->clear();
        const platform::InflatePull pull = [&](uint8_t* buf, size_t n) {
            const size_t k = std::min({n, (size_t)1000, packed.size() - at});
            std::copy(packed.begin() + at, packed.begin() + at + k, buf);
            at += k;
            return k;
        };
        return platform::inflate_stream(pull, max_out, [&](const uint8_t* p, size_t n) {
            got->insert(got->end(), p, p + n);
            return got->size() < stop_after;
        }, why);
    };
    std::vector<uint8_t> got;
    CHECK(streamed(want.size(), SIZE_MAX, &got, &err) && got == want);
    // The sink stops it early: no failure, and nothing more is handed on.
    CHECK(streamed(want.size(), 40000, &got, &err) && got.size() >= 40000 && got.size() < 40000 + 0x10000 &&
          std::equal(got.begin(), got.end(), want.begin()));
    // More than allowed, or cut off: refused.
    CHECK(!streamed(want.size() - 1, SIZE_MAX, &got, &err) && !err.empty());
    packed.resize(packed.size() / 2);
    CHECK(!streamed(want.size(), SIZE_MAX, &got, &err) && !err.empty());
    // A stored block, streamed.
    const std::vector<uint8_t> stored = {0x01, 5, 0, 0xFA, 0xFF, 'P', 'o', 'k', 'e', '!'};
    size_t at = 0;
    std::string text;
    CHECK(platform::inflate_stream(
              [&](uint8_t* buf, size_t n) {
                  const size_t k = std::min({n, (size_t)3, stored.size() - at});
                  std::copy(stored.begin() + at, stored.begin() + at + k, buf);
                  at += k;
                  return k;
              },
              5, [&](const uint8_t* p, size_t n) { return text.append((const char*)p, n), true; }, &err) &&
          text == "Poke!");
}

// --- the DS formats

inline std::vector<uint8_t> narc_of(const std::vector<std::vector<uint8_t>>& files) {
    std::vector<uint8_t> images;
    std::vector<uint8_t> fat;
    for (const auto& f : files) {
        add32(fat, (uint32_t)images.size());
        images.insert(images.end(), f.begin(), f.end());
        add32(fat, (uint32_t)images.size());
        while (images.size() % 4) images.push_back(0xFF);
    }
    std::vector<uint8_t> n;
    add_magic(n, "NARC"), add16(n, 0xFEFF), add16(n, 0x0100), add32(n, 0), add16(n, 0x10), add16(n, 3);
    add_magic(n, "BTAF"), add32(n, 12 + (uint32_t)fat.size()), add16(n, (uint16_t)files.size()), add16(n, 0);
    n.insert(n.end(), fat.begin(), fat.end());
    add_magic(n, "BTNF"), add32(n, 0x10), add32(n, 4), add16(n, 0), add16(n, 1);
    add_magic(n, "GMIF"), add32(n, 8 + (uint32_t)images.size());
    n.insert(n.end(), images.begin(), images.end());
    le32(n, 8, (uint32_t)n.size());
    return n;
}

// An NCGR of `w` x `h` tiles holding `pixels` (4 bits each, two to a byte).
inline std::vector<uint8_t> ncgr_of(int w, int h, bool scanned, const std::vector<uint8_t>& pixels) {
    std::vector<uint8_t> f;
    add_magic(f, "RGCN"), add16(f, 0xFEFF), add16(f, 0x0101), add32(f, 0), add16(f, 0x10), add16(f, 1);
    add_magic(f, "RAHC"), add32(f, 0x20 + (uint32_t)pixels.size()), add16(f, (uint16_t)h), add16(f, (uint16_t)w);
    add32(f, 3), add32(f, 0), add32(f, scanned ? 1 : 0), add32(f, (uint32_t)pixels.size()), add32(f, 0x18);
    f.insert(f.end(), pixels.begin(), pixels.end());
    le32(f, 8, (uint32_t)f.size());
    return f;
}

// An NCLR whose colour c is (8c, 255 - 8c, 4c) in 5-bit steps.
inline std::vector<uint8_t> nclr_of(int tint) {
    std::vector<uint8_t> f;
    add_magic(f, "RLCN"), add16(f, 0xFEFF), add16(f, 0x0100), add32(f, 0), add16(f, 0x10), add16(f, 1);
    add_magic(f, "TTLP"), add32(f, 0x38), add32(f, 4), add32(f, 0), add32(f, 0x20), add32(f, 0x10);
    for (int c = 0; c < 16; c++) add16(f, (uint32_t)(c | (31 - c) << 5 | ((c + tint) & 31) << 10));
    le32(f, 8, (uint32_t)f.size());
    return f;
}
inline std::array<uint8_t, 3> colour(int c, int tint) {
    return {(uint8_t)(c * 255 / 31), (uint8_t)((31 - c) * 255 / 31), (uint8_t)(((c + tint) & 31) * 255 / 31)};
}

// LZ11 of literals only (a flag byte of 0 before every eight).
inline std::vector<uint8_t> lz11_literals(const std::vector<uint8_t>& data) {
    std::vector<uint8_t> z = {0x11, (uint8_t)data.size(), (uint8_t)(data.size() >> 8), (uint8_t)(data.size() >> 16)};
    for (size_t i = 0; i < data.size(); i++) {
        if (i % 8 == 0) z.push_back(0);
        z.push_back(data[i]);
    }
    return z;
}

// The scrambled words whose unscrambling gives `plain` (whose first word in the direction is 0).
inline std::vector<uint8_t> scramble(std::vector<uint8_t> plain, bool from_end, uint16_t key) {
    const size_t words = plain.size() / 2;
    uint32_t seed = key;
    for (size_t k = 0; k < words; k++) {
        const size_t w = (from_end ? words - 1 - k : k) * 2;
        const uint16_t v = (uint16_t)((plain[w] | plain[w + 1] << 8) ^ (k == 0 ? 0 : seed & 0xFFFF));
        if (k == 0) le16(plain, w, key);
        else le16(plain, w, v);
        seed = seed * 0x41C64E6D + 0x6073;
    }
    return plain;
}

inline void test_formats() {
    g_test = "ds dex: narc, lz11, ncgr, nclr";
    // NARC: the files in place; anything out of place refused.
    const std::vector<std::vector<uint8_t>> three = {{1, 2, 3}, {}, {4, 5, 6, 7, 8}};
    const auto narc = narc_of(three);
    std::vector<nitro::Span> files;
    CHECK(nitro::narc_files(narc, &files) && files.size() == 3 && files[1].size == 0 && files[2].size == 5);
    if (files.size() == 3) CHECK(narc[files[2].at] == 4 && narc[files[0].at + 2] == 3);
    auto bad = narc;
    le32(bad, 0x10 + 12 + 8 * 2 + 4, 0x10000); // the last file's end far past the data
    CHECK(!nitro::narc_files(bad, &files) && files.empty());
    for (size_t cut = 0; cut < narc.size(); cut += 3) {
        std::vector<uint8_t> part(narc.begin(), narc.begin() + cut);
        nitro::narc_files(part, &files); // never reads past the end
    }
    bad = narc;
    bad[0] = 'X';
    CHECK(!nitro::narc_files(bad, &files));

    // LZ11: the three kinds of copy.
    std::vector<uint8_t> want = {'A', 'B', 'C', 'D'};
    for (int i = 0; i < 3; i++) want.push_back(want[want.size() - 4]);  // 2 bytes: length 3, back 4
    for (int i = 0; i < 0x11 + 5; i++) want.push_back(want[want.size() - 1]); // 3 bytes: length 0x16, back 1
    for (int i = 0; i < 0x111 + 2; i++) want.push_back(want[want.size() - 2]); // 4 bytes: length 0x113, back 2
    std::vector<uint8_t> z = {0x11, (uint8_t)want.size(), (uint8_t)(want.size() >> 8), 0, 0x0E, 'A', 'B', 'C', 'D',
                              0x20, 0x03, 0x00, 0x50, 0x00, 0x10, 0x00, 0x20, 0x01};
    std::vector<uint8_t> out;
    CHECK(nitro::decompress_lz11(z.data(), z.size(), 0x10000, &out) && out == want);
    CHECK(!nitro::decompress_lz11(z.data(), z.size() - 1, 0x10000, &out));    // cut off
    CHECK(!nitro::decompress_lz11(z.data(), z.size(), want.size() - 1, &out)); // more than allowed
    auto far = z;
    far[10] = 0x09; // back 10 at the 5th byte: before the start
    CHECK(!nitro::decompress_lz11(far.data(), far.size(), 0x10000, &out));
    CHECK(nitro::decompress_lz11(lz11_literals(want).data(), lz11_literals(want).size(), 0x10000, &out) && out == want);

    // NCGR, tiled and scanned; NCLR.
    std::vector<uint8_t> px(2 * 1 * 32, 0);
    px[0] = 0x21;             // tiled: (0,0)=1, (1,0)=2
    px[32 + 4 * 7 + 3] = 0xF0; // second tile, row 7, x 7: 15
    nitro::Tiles t;
    const auto tiled = ncgr_of(2, 1, false, px);
    CHECK(nitro::read_ncgr(tiled.data(), tiled.size(), &t) && t.width == 2 && t.height == 1 && !t.scanned);
    CHECK(t.at(0, 0) == 1 && t.at(1, 0) == 2 && t.at(15, 7) == 15 && t.at(16, 0) == 0 && t.at(-1, 0) == 0);
    const auto scanned = ncgr_of(2, 1, true, px);
    CHECK(nitro::read_ncgr(scanned.data(), scanned.size(), &t) && t.scanned && t.at(0, 0) == 1 && t.at(1, 0) == 2);
    CHECK(t.at(15, 7) == 15); // byte 63: the last pixel of a 16x8 picture
    auto cut = tiled;
    cut.resize(cut.size() - 1);
    CHECK(!nitro::read_ncgr(cut.data(), cut.size(), &t));
    auto deep = tiled;
    le32(deep, 0x10 + 0xC, 4); // 8 bits a pixel: not a picture these games use
    CHECK(!nitro::read_ncgr(deep.data(), deep.size(), &t));
    std::array<nitro::Rgb, 16> pal;
    const auto nclr = nclr_of(3);
    CHECK(nitro::read_nclr(nclr.data(), nclr.size(), &pal) && pal[5] == colour(5, 3) && pal[15] == colour(15, 3));
    CHECK(!nitro::read_nclr(nclr.data(), 0x30, &pal));

    // Gen 4's scrambling, both ways.
    std::vector<uint8_t> plain(64);
    for (size_t i = 2; i + 2 < plain.size(); i++) plain[i] = (uint8_t)(i * 37);
    for (bool from_end : {true, false}) {
        auto s = scramble(plain, from_end, 0x1234);
        CHECK(s != plain);
        nitro::unscramble(&s, from_end);
        CHECK(s == plain);
    }
}

// The file system: a root holding "x.bin" and folder "a"; a/0/0 holding "3" and "4".
inline std::vector<uint8_t> fnt_of() {
    std::vector<uint8_t> f(4 * 8);
    auto entry = [&](int dir, uint32_t sub, uint16_t first, uint16_t parent) {
        le32(f, dir * 8, sub);
        le16(f, dir * 8 + 4, first);
        le16(f, dir * 8 + 6, parent);
    };
    auto name = [&](const char* n, int folder) {
        f.push_back((uint8_t)(strlen(n) | (folder >= 0 ? 0x80 : 0)));
        f.insert(f.end(), n, n + strlen(n));
        if (folder >= 0) add16(f, 0xF000 | folder);
    };
    entry(0, (uint32_t)f.size(), 0, 4);
    name("x.bin", -1), name("a", 1), f.push_back(0);
    entry(1, (uint32_t)f.size(), 1, 0xF000);
    name("0", 2), f.push_back(0);
    entry(2, (uint32_t)f.size(), 1, 0xF001);
    name("0", 3), f.push_back(0);
    entry(3, (uint32_t)f.size(), 1, 0xF002);
    name("3", -1), name("4", -1), f.push_back(0);
    return f;
}

// A ROM with header code `code`, its tables after the header and `file` as a/0/0/4.
inline std::vector<uint8_t> rom_of(const char* code, const std::vector<uint8_t>& file) {
    std::vector<uint8_t> rom(0x200, 0);
    std::copy(code, code + 4, rom.begin() + 0x0C);
    const auto fnt = fnt_of();
    le32(rom, 0x40, (uint32_t)rom.size()), le32(rom, 0x44, (uint32_t)fnt.size());
    rom.insert(rom.end(), fnt.begin(), fnt.end());
    const uint32_t fat_at = (uint32_t)rom.size(), data_at = fat_at + 3 * 8 + 0x40;
    le32(rom, 0x48, fat_at), le32(rom, 0x4C, 3 * 8);
    for (uint32_t v : {data_at, data_at + 16, data_at + 16, data_at + 20, data_at + 32, data_at + 32 + (uint32_t)file.size()})
        add32(rom, v);
    rom.resize(data_at + 32, 0xEE);
    rom.insert(rom.end(), file.begin(), file.end());
    rom.resize(rom.size() + 0x1000, 0xAA);
    return rom;
}

inline void test_file_system() {
    g_test = "ds dex: rom file system";
    const auto fnt = fnt_of();
    std::vector<uint8_t> fat;
    for (uint32_t v : {100u, 110u, 200u, 210u, 300u, 340u}) add32(fat, v);
    nitro::Span s;
    std::string err;
    CHECK(nitro::find_file(fnt, fat, "a/0/0/4", &s, &err) && s.at == 300 && s.size == 40);
    CHECK(nitro::find_file(fnt, fat, "a/0/0/3", &s, &err) && s.at == 200);
    CHECK(nitro::find_file(fnt, fat, "x.bin", &s, &err) && s.at == 100);
    CHECK(!nitro::find_file(fnt, fat, "a/0/0/5", &s, &err) && err == "the ROM has no a/0/0/5");
    CHECK(!nitro::find_file(fnt, fat, "a/0", &s, &err)); // a folder is no file
    CHECK(!nitro::find_file(fnt, std::vector<uint8_t>(fat.begin(), fat.begin() + 16), "a/0/0/4", &s, &err));
    for (size_t cut = 0; cut < fnt.size(); cut++)
        nitro::find_file(std::vector<uint8_t>(fnt.begin(), fnt.begin() + cut), fat, "a/0/0/4", &s, &err); // never past the end

    // Streamed in pieces of any size, the file comes out whole and the reading stops after it.
    std::vector<uint8_t> file(5000);
    for (size_t i = 0; i < file.size(); i++) file[i] = (uint8_t)(i * 13);
    const auto rom = rom_of("IRBO", file);
    for (size_t piece : {1, 7, 512, 4096, 1 << 20}) {
        nitro::FileReader r("a/0/0/4", 1 << 20);
        size_t at = 0;
        while (at < rom.size() && r.feed(rom.data() + at, std::min(piece, rom.size() - at))) at += piece;
        CHECK_MSG(r.whole() && r.file() == file && r.error().empty(), std::to_string(piece));
        CHECK(piece > 0x1000 || r.read() < rom.size()); // the 4 KiB after it were not needed
        CHECK(r.header().size() == 0x200 && r.header()[0x0C] == 'I');
    }
    // Too big, missing, or before its tables: refused with the reason.
    nitro::FileReader small("a/0/0/4", 100);
    CHECK(!small.feed(rom.data(), rom.size()) && !small.whole() && small.error() == "a/0/0/4 is too big");
    nitro::FileReader other("a/0/0/9", 1 << 20);
    CHECK(!other.feed(rom.data(), rom.size()) && other.error() == "the ROM has no a/0/0/9");
    auto early = rom;
    le32(early, 0x200 + fnt.size() + 2 * 8, 0x10); // a/0/0/4 inside the header
    nitro::FileReader before("a/0/0/4", 1 << 20);
    CHECK(!before.feed(early.data(), 0x200) || !before.feed(early.data() + 0x200, early.size() - 0x200));
    CHECK(!before.whole() && !before.error().empty());
    auto damaged = rom;
    le32(damaged, 0x44, 0x7FFFFFFF);
    nitro::FileReader huge("a/0/0/4", 1 << 20);
    CHECK(!huge.feed(damaged.data(), damaged.size()) && huge.error() == "the ROM header is damaged");
    // A ROM that ends first: not whole.
    nitro::FileReader shorter("a/0/0/4", 1 << 20);
    shorter.feed(rom.data(), rom.size() - 0x1000 - 10);
    CHECK(!shorter.whole());
}

// A Gen 4 archive of `species` species: back pictures empty, front ones with a pattern, species 3 female only.
inline std::vector<uint8_t> gen4_archive(int species, bool from_end) {
    std::vector<std::vector<uint8_t>> files;
    for (int n = 0; n <= species; n++) {
        // 160x80, scanned: the first frame has colour n at (10,20), colour 7 at (79,79); the second frame colour 9.
        std::vector<uint8_t> px(160 * 80 / 2, 0);
        auto set = [&](int x, int y, int c) {
            uint8_t& b = px[(y * 160 + x) / 2];
            b = (uint8_t)(x % 2 ? (b & 0x0F) | c << 4 : (b & 0xF0) | c);
        };
        set(10, 20, n % 16), set(79, 79, 7), set(120, 40, 9);
        const auto front = ncgr_of(20, 10, true, scramble(px, from_end, (uint16_t)(0x4000 + n)));
        files.push_back({}), files.push_back({});
        files.push_back(n == 3 ? front : std::vector<uint8_t>{});
        files.push_back(n == 3 ? std::vector<uint8_t>{} : front);
        files.push_back(nclr_of(n)), files.push_back(nclr_of(n + 1));
    }
    return narc_of(files);
}

// A Gen 5 archive: each front picture's tile t holds colour t % 16, LZ11-packed; palette 18.
inline std::vector<uint8_t> gen5_archive(int species) {
    std::vector<std::vector<uint8_t>> files;
    std::vector<uint8_t> px(144 * 32);
    for (size_t i = 0; i < px.size(); i++) px[i] = (uint8_t)((i / 32 % 16) * 0x11);
    for (int n = 0; n <= species; n++)
        for (int k = 0; k < 20; k++)
            files.push_back(k == 0 ? lz11_literals(ncgr_of(12, 12, false, px)) : k == 18 ? nclr_of(n) : std::vector<uint8_t>{1});
    return narc_of(files);
}

inline const uint8_t* pixel(const dex::Picture& p, int x, int y) { return &p.rgba[((size_t)y * p.size + x) * 4]; }
inline bool is(const uint8_t* px, const std::array<uint8_t, 3>& c) { return px[0] == c[0] && px[1] == c[1] && px[2] == c[2] && px[3] == 255; }

inline void test_ds_pictures() {
    g_test = "ds dex: pictures";
    std::vector<dex::Picture> p;
    std::string err;
    for (bool from_end : {true, false}) {
        const auto narc = gen4_archive(4, from_end);
        CHECK(dex::decode_ds_pictures(narc, from_end ? dex::DsArchive::Gen4FromEnd : dex::DsArchive::Gen4, 4, &p, &err));
        CHECK(p.size() == 4);
        for (int n = 1; n <= (int)p.size(); n++) {
            const dex::Picture& pic = p[n - 1];
            CHECK(pic.size == dex::kGen4PictureSize && pic.rgba.size() == 80 * 80 * 4);
            CHECK_MSG(is(pixel(pic, 10, 20), colour(n % 16, n)) && is(pixel(pic, 79, 79), colour(7, n)), std::to_string(n));
            CHECK(pixel(pic, 0, 0)[3] == 0 && pixel(pic, 40, 40)[3] == 0); // colour 0: not drawn
        }
        // Read the wrong way, the pixels come out scrambled.
        std::vector<dex::Picture> wrong;
        dex::decode_ds_pictures(narc, from_end ? dex::DsArchive::Gen4 : dex::DsArchive::Gen4FromEnd, 4, &wrong, &err);
        CHECK(wrong.size() != 4 || !is(pixel(wrong[0], 10, 20), colour(1, 1)) || pixel(wrong[0], 40, 40)[3] != 0);
    }
    // Gen 5: the four pieces.
    const auto five = gen5_archive(3);
    CHECK(dex::decode_ds_pictures(five, dex::DsArchive::Gen5, 3, &p, &err) && p.size() == 3);
    if (p.size() == 3) {
        const dex::Picture& pic = p[1];
        CHECK(pic.size == dex::kGen5PictureSize && pic.rgba.size() == 96 * 96 * 4);
        CHECK(pixel(pic, 0, 0)[3] == 0);                            // tile 0: colour 0
        CHECK(is(pixel(pic, 8, 0), colour(1, 2)));                  // tile 1 of the 64x64 piece
        CHECK(is(pixel(pic, 0, 8), colour(8, 2)));                  // tile 8: its second row
        CHECK(is(pixel(pic, 70, 10), colour(68 % 16, 2)));          // 32x64 piece: tiles 64.., 4 a row
        CHECK(is(pixel(pic, 10, 70), colour((96 + 1) % 16, 2)));    // 64x32 piece: tiles 96.., 8 a row
        CHECK(is(pixel(pic, 95, 95), colour((128 + 15) % 16, 2)));  // 32x32 piece: tiles 128..143
    }
    // Too few files, a damaged picture or palette: no pictures, and why.
    CHECK(!dex::decode_ds_pictures(five, dex::DsArchive::Gen5, 4, &p, &err) && p.empty() && !err.empty());
    auto broken = gen4_archive(4, false);
    std::vector<nitro::Span> files;
    nitro::narc_files(broken, &files);
    broken[files[2 * 6 + 3].at + 0x10] = 'X'; // species 2's front picture
    CHECK(!dex::decode_ds_pictures(broken, dex::DsArchive::Gen4, 4, &p, &err) && p.empty() && err == "picture 2 is damaged");
    broken = gen4_archive(4, false);
    broken[files[4 * 6 + 4].at] = 'X'; // species 4's palette
    CHECK(!dex::decode_ds_pictures(broken, dex::DsArchive::Gen4, 4, &p, &err) && err == "picture 4 is damaged");
    CHECK(!dex::decode_ds_pictures(std::vector<uint8_t>(100, 0), dex::DsArchive::Gen5, 1, &p, &err));
    for (size_t cut = 0; cut < five.size(); cut += 97) // never past the end
        dex::decode_ds_pictures(std::vector<uint8_t>(five.begin(), five.begin() + cut), dex::DsArchive::Gen5, 3, &p, &err);

    // From a whole ROM: the header names the game, the archive sits at a/0/0/4.
    const auto narc = gen5_archive(649);
    CHECK(dex::decode_ds_rom("pokeblack", rom_of("IRBO", narc), &p, &err) && p.size() == 649);
    CHECK(dex::decode_ds_rom("pokewhite2", rom_of("IRDO", narc), &p, &err) && p.size() == 649);
    CHECK(!dex::decode_ds_rom("pokeblack", rom_of("IRAO", narc), &p, &err) && err == "the ROM is another game" && p.empty());
    CHECK(!dex::decode_ds_rom("pokeheartgold", rom_of("IPKE", narc), &p, &err) && p.empty()); // a Gen 5 archive in a Gen 4 game
    CHECK(!dex::decode_ds_rom("pokeranger", rom_of("ARGE", narc), &p, &err));
    // The picture order: the DS games first, the newest release first: Black 2 and White 2 before Black and White, Gen 4 before Gen 3.
    const auto order = dex::picture_sources({game("pokeemerald"), game("pokediamond"), game("pokewhite2"), game("pokeblack"),
                                             game("pokeplatinum"), game("pokered")});
    std::string ids;
    for (const auto& g : order) ids += g.game.id + ",";
    CHECK(ids == "pokewhite2,pokeblack,pokeplatinum,pokediamond,pokeemerald,pokered,");
}

} // namespace ds_dex_tests
