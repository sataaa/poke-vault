// Tests of the ROMs folder: SHA-1, inflate and zip reading, telling a dump by its hash (loose
// and zipped), what an unknown dump resembles, the shelf from a scan, reading a cartridge's
// ROM into memory, the scanner (chosen folder, cancel, cache, a new file, a folder that goes
// and comes back) and the scan kept in library.json. With a folder of real dumps (read only)
// the player's own files are checked too. No ROM bytes are part of these tests.
#pragma once

#include <atomic>
#include <chrono>
#include <set>
#include <thread>

#include "app/RomScan.hpp"
#include "platform/Inflate.hpp"
#include "platform/Sha1.hpp"
#include "platform/Zip.hpp"

static std::string roms_dir; // optional: a folder of real dumps, only read

namespace rom_tests {

inline std::vector<uint8_t> bytes_of(const std::string& s) { return std::vector<uint8_t>(s.begin(), s.end()); }

// The dynamic-Huffman sample: this text, packed by a common DEFLATE packer.
inline std::string sample_text() {
    std::string t;
    for (int i = 0; i < 3; i++) t += "The quick brown fox jumps over the lazy dog. ";
    for (int i = 0; i < 4; i++) t += "Pack my box with five dozen liquor jugs! 0123456789 ";
    for (int i = 0; i < 2; i++) t += "abcdefghijklmnopqrstuvwxyz";
    return t;
}
inline const std::vector<uint8_t> kDynamic = {
    0xcd, 0xcb, 0xc7, 0x11, 0xc3, 0x20, 0x10, 0x40, 0xd1, 0x56, 0xd6, 0x0d, 0x78, 0x1c, 0xe4, 0xd4, 0x85, 0x0f, 0x6a, 0x00,
    0x24, 0x92, 0x04, 0xac, 0xc8, 0x82, 0xea, 0x4d, 0x03, 0x3e, 0x7a, 0xc6, 0xe7, 0xff, 0xfe, 0x28, 0x19, 0xb8, 0xa4, 0xa6,
    0x15, 0xa8, 0xc7, 0x62, 0x81, 0xe3, 0x0e, 0x4b, 0x32, 0x5b, 0x00, 0xcc, 0xcc, 0x43, 0xec, 0x59, 0x93, 0x56, 0x61, 0x46,
    0x71, 0x84, 0xf1, 0x67, 0xf8, 0x4d, 0xba, 0x33, 0x15, 0x68, 0x47, 0x45, 0x45, 0x09, 0x5c, 0x65, 0xd6, 0x53, 0x63, 0x16,
    0xb4, 0x72, 0x09, 0x7d, 0x7f, 0x45, 0x38, 0xc0, 0xe9, 0x7c, 0xb9, 0x0e, 0xb7, 0xfb, 0xe3, 0xf9, 0xfa, 0xeb, 0x87, 0xd0,
    0x69, 0x66, 0x5c, 0x48, 0xb5, 0xac, 0xda, 0x58, 0xdc, 0x9c, 0x0f, 0x31, 0xe5, 0xb2, 0xd7, 0xf6, 0xbd, 0x7c, 0x00};
// "hello hello hello hello, Poke Vault!" in one fixed-Huffman block.
inline const std::vector<uint8_t> kFixed = {0xcb, 0x48, 0xcd, 0xc9, 0xc9, 0x57, 0xc8, 0x40, 0x27, 0x75, 0x14, 0x02,
                                            0xf2, 0xb3, 0x53, 0x15, 0xc2, 0x12, 0x4b, 0x73, 0x4a, 0x14, 0x01};

inline void put16(std::vector<uint8_t>& b, uint32_t v) { b.push_back((uint8_t)v), b.push_back((uint8_t)(v >> 8)); }
inline void put32(std::vector<uint8_t>& b, uint32_t v) { put16(b, v & 0xFFFF), put16(b, v >> 16); }

struct ZipFile {
    std::string name;
    std::vector<uint8_t> data;   // what the file holds
    std::vector<uint8_t> packed; // empty: stored, else its DEFLATE data
};
// A zip as packers write one: local headers, the central directory, the end record.
inline std::vector<uint8_t> make_zip(const std::vector<ZipFile>& files) {
    std::vector<uint8_t> z, dir;
    for (const ZipFile& f : files) {
        const uint32_t at = (uint32_t)z.size(), crc = platform::crc32(f.data.data(), f.data.size());
        const std::vector<uint8_t>& body = f.packed.empty() ? f.data : f.packed;
        const uint16_t method = f.packed.empty() ? 0 : 8;
        for (std::vector<uint8_t>* b : {&z, &dir}) {
            const bool central = b == &dir;
            put32(*b, central ? 0x02014b50 : 0x04034b50);
            if (central) put16(*b, 20);
            put16(*b, 20), put16(*b, 0), put16(*b, method), put16(*b, 0), put16(*b, 0);
            put32(*b, crc), put32(*b, (uint32_t)body.size()), put32(*b, (uint32_t)f.data.size());
            put16(*b, (uint16_t)f.name.size()), put16(*b, 0);
            if (central) put16(*b, 0), put16(*b, 0), put16(*b, 0), put32(*b, 0), put32(*b, at);
            b->insert(b->end(), f.name.begin(), f.name.end());
        }
        z.insert(z.end(), body.begin(), body.end());
    }
    const uint32_t dir_at = (uint32_t)z.size();
    z.insert(z.end(), dir.begin(), dir.end());
    put32(z, 0x06054b50), put16(z, 0), put16(z, 0), put16(z, (uint16_t)files.size()), put16(z, (uint16_t)files.size());
    put32(z, (uint32_t)dir.size()), put32(z, dir_at), put16(z, 0);
    return z;
}

// A Game Boy ROM image with a header naming `title`, revision `rev`; the rest filled from `seed`.
inline std::vector<uint8_t> fake_gb(const std::string& title, int rev, int seed, size_t size = 0x8000) {
    std::vector<uint8_t> r(size);
    uint32_t x = 0x9E3779B9u * (uint32_t)(seed + 1);
    for (uint8_t& b : r) b = (uint8_t)((x = x * 1664525u + 1013904223u) >> 24);
    static constexpr uint8_t logo[4] = {0xCE, 0xED, 0x66, 0x66};
    std::copy(logo, logo + 4, r.begin() + 0x104);
    for (size_t i = 0; i < 16; i++) r[0x134 + i] = i < title.size() ? (uint8_t)title[i] : 0;
    r[0x14A] = 1;
    r[0x14C] = (uint8_t)rev;
    return r;
}

// A Nintendo 64 image header in big-endian order (z64), then turned into the byte order asked.
inline std::vector<uint8_t> fake_n64(const std::string& name, char region, int rev, bool swapped) {
    std::vector<uint8_t> r(0x1000, 0x11);
    const uint8_t magic[4] = {0x80, 0x37, 0x12, 0x40};
    std::copy(magic, magic + 4, r.begin());
    for (size_t i = 0; i < 20; i++) r[0x20 + i] = i < name.size() ? (uint8_t)name[i] : ' ';
    r[0x3E] = (uint8_t)region;
    r[0x3F] = (uint8_t)rev;
    if (swapped)
        for (size_t i = 0; i < r.size(); i += 2) std::swap(r[i], r[i + 1]);
    return r;
}

inline app::CatalogGame game_with(const std::string& id, const std::vector<uint8_t>& rom, const std::string& zip_sha = "") {
    app::CatalogGame g;
    g.id = id;
    g.title = id == "pokered" ? "Pok\xC3\xA9mon Red Version" : id;
    g.platform = "gb";
    app::AcceptedRom a;
    a.label = id + " (the accepted one)";
    a.rom_size = rom.size();
    a.rom_sha1 = platform::sha1_hex(rom.data(), rom.size());
    a.zip_sha256 = zip_sha;
    g.accepted.push_back(a);
    // Its header hint: the Game Boy title the made-up ROM has.
    for (size_t i = 0x134; i < 0x144 && i < rom.size() && rom[i] >= 0x20 && rom[i] < 0x7F; i++) g.header += (char)rom[i];
    return g;
}

inline void test_sha1_crc_inflate() {
    CHECK(platform::sha1_hex("", 0) == "da39a3ee5e6b4b0d3255bfef95601890afd80709");
    CHECK(platform::sha1_hex("abc", 3) == "a9993e364706816aba3e25717850c26c9cd0d89d");
    const std::string million(1000000, 'a');
    platform::Sha1 h;
    for (size_t i = 0; i < million.size(); i += 777) h.update(million.data() + i, std::min<size_t>(777, million.size() - i));
    CHECK(h.finish_hex() == "34aa973cd4c4daa4f61eeb2bdbad27316534016f");
    CHECK(platform::crc32("123456789", 9) == 0xCBF43926u);

    std::vector<uint8_t> out;
    std::string err;
    const std::string text = sample_text();
    CHECK(platform::inflate_raw(kDynamic.data(), kDynamic.size(), text.size(), &out, &err) && std::string(out.begin(), out.end()) == text);
    CHECK(platform::crc32(out.data(), out.size()) == 0x39e0c645u);
    const std::string hello = "hello hello hello hello, Poke Vault!";
    CHECK(platform::inflate_raw(kFixed.data(), kFixed.size(), hello.size(), &out, &err) && std::string(out.begin(), out.end()) == hello);
    // A stored block: header bits, then LEN / NLEN and the bytes.
    std::vector<uint8_t> stored = {0x01, 5, 0, 0xFA, 0xFF, 'P', 'o', 'k', 'e', '!'};
    CHECK(platform::inflate_raw(stored.data(), stored.size(), 5, &out, &err) && std::string(out.begin(), out.end()) == "Poke!");
    // Damaged data never reads or writes out of bounds: cut, flipped, or of another size.
    CHECK(!platform::inflate_raw(kDynamic.data(), kDynamic.size() / 2, text.size(), &out, &err) && out.empty());
    CHECK(!platform::inflate_raw(kDynamic.data(), kDynamic.size(), text.size() - 1, &out, &err));
    CHECK(!platform::inflate_raw(kDynamic.data(), kDynamic.size(), text.size() + 1, &out, &err));
    stored[3] = 0;
    CHECK(!platform::inflate_raw(stored.data(), stored.size(), 5, &out, &err));
    uint32_t x = 1;
    for (int round = 0; round < 3000; round++) {
        std::vector<uint8_t> junk = kDynamic;
        for (int k = 0; k < 1 + round % 4; k++) junk[(x = x * 1103515245u + 12345u) % junk.size()] ^= (uint8_t)(1 << (x >> 28) % 8);
        platform::inflate_raw(junk.data(), junk.size(), text.size(), &out, &err);
        CHECK(out.empty() || out.size() == text.size());
    }
    std::atomic<bool> cancel{true};
    CHECK(!platform::inflate_raw(kDynamic.data(), kDynamic.size(), text.size(), &out, &err, &cancel) && err == "cancelled");
}

inline void test_zip_reading() {
    const std::string text = sample_text();
    const auto zip = make_zip({{"readme.txt", bytes_of("plain"), {}}, {"game.gb", bytes_of(text), kDynamic}});
    std::vector<platform::ZipEntry> entries;
    std::string err;
    CHECK(platform::zip_entries(zip, &entries, &err) && entries.size() == 2);
    std::vector<uint8_t> out;
    if (entries.size() == 2) {
        CHECK(entries[1].name == "game.gb" && entries[1].method == 8 && entries[1].size == text.size());
        CHECK(platform::zip_read(zip, entries[0], 1 << 20, &out, &err) && std::string(out.begin(), out.end()) == "plain");
        CHECK(platform::zip_read(zip, entries[1], 1 << 20, &out, &err) && std::string(out.begin(), out.end()) == text);
        CHECK(!platform::zip_read(zip, entries[1], 100, &out, &err)); // more than allowed
        auto bad_crc = entries[1];
        bad_crc.crc ^= 1;
        CHECK(!platform::zip_read(zip, bad_crc, 1 << 20, &out, &err) && out.empty());
    }
    CHECK(!platform::zip_entries(bytes_of("not a zip at all, just text"), &entries, &err));
    std::vector<uint8_t> cut(zip.begin(), zip.end() - 30);
    CHECK(!platform::zip_entries(cut, &entries, &err));
    // Any byte of it damaged: refused or read, never a crash.
    for (size_t i = 0; i < zip.size(); i++) {
        auto z = zip;
        z[i] ^= 0x5A;
        if (platform::zip_entries(z, &entries, &err))
            for (const auto& e : entries) platform::zip_read(z, e, 1 << 20, &out, &err);
    }
}

inline void test_identify_and_resemble() {
    const fs::path dir = fresh_dir("roms-identify");
    const auto red = fake_gb("POKEMON RED", 0, 1), red_rev = fake_gb("POKEMON RED", 1, 2), tcg = fake_gb("POKECARD", 0, 3);
    const auto zip_red = make_zip({{"Red.gb", red, {}}});
    std::vector<app::CatalogGame> catalog = {game_with("pokered", red)};
    write_bytes(dir / "red.gb", red);
    write_bytes(dir / "sub" / "Red.zip", zip_red);
    write_bytes(dir / "red-rev-a.gbc", red_rev);
    write_bytes(dir / "tcg.zip", make_zip({{"notes.txt", bytes_of("hi"), {}}, {"tcg.gbc", tcg, {}}}));
    write_bytes(dir / "broken.zip", bytes_of("PK\x03\x04 but nothing else"));
    auto damaged = zip_red;
    damaged[60] ^= 0xFF; // inside the ROM's bytes: its CRC no longer matches
    write_bytes(dir / "damaged.zip", damaged);
    write_file(dir / "readme.txt", "not looked at");

    auto loose = app::identify_rom(dir / "red.gb", "red.gb", catalog);
    CHECK(loose.game_id == "pokered" && loose.inner.empty() && loose.sha1 == catalog[0].accepted[0].rom_sha1);
    auto zipped = app::identify_rom(dir / "sub" / "Red.zip", "sub/Red.zip", catalog);
    CHECK(zipped.game_id == "pokered" && zipped.inner == "Red.gb" && zipped.sha1 == loose.sha1);
    // Known by the zip's own hash without unpacking: a zip whose inner bytes are not even valid.
    auto by_zip = catalog;
    auto odd = make_zip({{"Red.gb", std::vector<uint8_t>(red.size(), 0), {}}});
    by_zip[0].accepted[0].zip_sha256 = platform::sha256_hex(odd.data(), odd.size());
    write_bytes(dir / "odd.zip", odd);
    auto known = app::identify_rom(dir / "odd.zip", "odd.zip", by_zip);
    CHECK(known.game_id == "pokered" && known.inner == "Red.gb" && known.sha1 == catalog[0].accepted[0].rom_sha1);

    auto rev = app::identify_rom(dir / "red-rev-a.gbc", "red-rev-a.gbc", catalog);
    CHECK(!rev.recognised() && rev.like == "pokered" && rev.like_detail == "Rev A" && rev.problem.empty());
    auto other = app::identify_rom(dir / "tcg.zip", "tcg.zip", catalog);
    CHECK(!other.recognised() && other.like.empty() && other.problem.empty());
    CHECK(app::identify_rom(dir / "broken.zip", "broken.zip", catalog).problem == "damaged");
    auto dmg = app::identify_rom(dir / "damaged.zip", "damaged.zip", catalog);
    CHECK(!dmg.recognised() && dmg.problem == "damaged");
    CHECK(app::identify_rom(dir / "gone.gb", "gone.gb", catalog).problem == "unreadable");

    // Headers: Game Boy region and revision; Nintendo 64 in either byte order. The hints are the
    // catalogue's.
    const auto shipped = app::parse_games_json(platform::read_text(games_json_path), nullptr);
    auto jp = fake_gb("POKEMON_GLDAAUJ", 0, 4);
    jp[0x14A] = 0;
    CHECK(app::resemble(jp.data(), jp.size(), shipped).game_id == "pokegold" && app::resemble(jp.data(), jp.size(), shipped).detail == "Japan");
    CHECK(app::resemble(fake_gb("PM_CRYSTAL", 1, 5).data(), 0x8000, shipped).game_id == "pokecrystal");
    auto s2 = fake_n64("POKEMON STADIUM 2", 'E', 0, false);
    CHECK(app::resemble(s2.data(), s2.size(), shipped).game_id == "pokestadium2" && app::resemble(s2.data(), s2.size(), shipped).detail == "USA");
    auto s1 = fake_n64("POKEMON STADIUM", 'E', 2, true);
    const auto r1 = app::resemble(s1.data(), s1.size(), shipped);
    CHECK(r1.game_id == "pokestadium" && r1.detail == "USA, Rev B, byte-swapped");
    auto zelda = fake_n64("THE LEGEND OF ZELDA", 'E', 0, false);
    CHECK(app::resemble(zelda.data(), zelda.size(), shipped).game_id.empty());
    CHECK(app::resemble(red.data(), 10, shipped).game_id.empty());

    // Only ROM-like files are listed; nothing in the folder changes.
    std::vector<app::RomFileStamp> files;
    CHECK(app::list_rom_files(dir, &files));
    std::string names;
    for (const auto& f : files) names += f.path + ";";
    CHECK(names == "broken.zip;damaged.zip;odd.zip;red-rev-a.gbc;red.gb;" + platform::path_utf8(fs::path("sub") / "Red.zip") + ";tcg.zip;");
    CHECK(!app::list_rom_files(dir / "nope", &files));
}

inline void test_carts_and_read_rom() {
    const fs::path dir = fresh_dir("roms-carts");
    const auto red = fake_gb("POKEMON RED", 0, 1), blue = fake_gb("POKEMON BLUE", 0, 2);
    std::vector<app::CatalogGame> catalog = {game_with("pokered", red), game_with("pokeblue", blue)};
    write_bytes(dir / "b.zip", make_zip({{"Blue.gb", blue, {}}}));
    write_bytes(dir / "a-red.gb", red);
    write_bytes(dir / "c-red-again.gb", red);
    std::vector<app::RomEntry> entries;
    for (const char* f : {"c-red-again.gb", "b.zip", "a-red.gb"}) entries.push_back(app::identify_rom(dir / f, f, catalog));
    app::RomEntry junk;
    junk.path = "junk.zip";
    entries.push_back(junk);
    std::vector<std::string> dups;
    auto carts = app::carts_from(dir, entries, catalog, false, &dups);
    CHECK(carts.size() == 2 && dups.size() == 1 && dups[0] == "c-red-again.gb");
    if (carts.size() == 2) {
        CHECK(carts[0].game.id == "pokered" && carts[0].source.file == dir / "a-red.gb");
        CHECK(carts[1].game.id == "pokeblue" && carts[1].source.inner == "Blue.gb");
        std::vector<uint8_t> bytes;
        std::string err;
        CHECK(app::read_rom(carts[0].source, &bytes, &err) && bytes == red);
        CHECK(app::read_rom(carts[1].source, &bytes, &err) && bytes == blue);
        // The file changed since the scan: not used.
        write_bytes(dir / "a-red.gb", blue);
        CHECK(!app::read_rom(carts[0].source, &bytes, &err) && bytes.empty());
    }
    auto missing = app::carts_from(dir, entries, catalog, true);
    CHECK(missing.size() == 2 && missing[0].folder_missing && missing[1].folder_missing);
}

// Waits up to `seconds` for `done`, a state that stays once reached. It returns as soon as `done` holds, so the
// long default only matters on a busy machine (a scanner thread starved for seconds).
template <class F> bool eventually(F done, double seconds = 120) {
    const auto start = std::chrono::steady_clock::now();
    while (!done()) {
        if (std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() > seconds) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return true;
}

inline std::string listing(const fs::path& dir) {
    std::string s;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
        s += platform::path_utf8(it->path()) + " " + (it->is_regular_file() ? std::to_string(it->file_size()) : "-") + " " +
             std::to_string(it->last_write_time().time_since_epoch().count()) + "\n";
    return s;
}

inline void test_rom_scanner() {
    const fs::path base = fresh_dir("roms-scanner"), dir = base / "roms", other = base / "other";
    const auto red = fake_gb("POKEMON RED", 0, 1), blue = fake_gb("POKEMON BLUE", 0, 2), red_rev = fake_gb("POKEMON RED", 1, 3);
    std::vector<app::CatalogGame> catalog = {game_with("pokered", red), game_with("pokeblue", blue)};
    write_bytes(dir / "red.zip", make_zip({{"Red.gb", red, {}}}));
    write_bytes(dir / "red-rev-a.gb", red_rev);
    fs::create_directories(other);
    std::mutex mutex;
    std::string committed_folder;
    std::vector<app::RomEntry> committed;
    int commits = 0;
    {
        app::RomScanner scanner(
            catalog,
            [&](const std::string& f, const std::vector<app::RomEntry>& files) {
                std::lock_guard<std::mutex> lock(mutex);
                committed_folder = f;
                committed = files;
                commits++;
            },
            0.05);
        scanner.start("", {}, false);
        CHECK(eventually([&] { return scanner.view().looked; })); // no folder: nothing to look through
        scanner.choose(platform::path_utf8(dir));
        CHECK(eventually([&] { auto v = scanner.view(); return v.folder == platform::path_utf8(dir) && !v.scanning; }));
        auto v = scanner.view();
        CHECK(v.files.size() == 2 && !v.missing);
        {
            std::lock_guard<std::mutex> lock(mutex);
            CHECK(commits == 1 && committed_folder == platform::path_utf8(dir) && committed.size() == 2);
        }
        int recognised = 0;
        for (const auto& e : v.files) recognised += e.recognised();
        CHECK(recognised == 1);

        // A chosen folder cancelled while it is looked through: the folder in use stays. The scan is
        // held in its file hook until the cancel is in, so the test never races a short scan.
        write_bytes(other / "blue.gb", blue);
        std::atomic<bool> hold{true}, held{false}, release{false};
        scanner.set_file_hook([&](const app::RomEntry&) {
            if (!hold.exchange(false)) return; // only the first file read from here on
            held = true;
            while (!release) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        });
        scanner.choose(platform::path_utf8(other));
        CHECK(eventually([&] { return held.load(); }));
        {
            const auto w = scanner.view();
            CHECK(w.scanning && w.chosen);
        }
        scanner.cancel();
        release = true;
        CHECK(eventually([&] { return !scanner.view().scanning; }));
        scanner.set_file_hook(nullptr);
        CHECK(scanner.view().folder == platform::path_utf8(dir) && scanner.view().files.size() == 2);
        {
            std::lock_guard<std::mutex> lock(mutex);
            CHECK(commits == 1);
        }
        fs::remove(other / "blue.gb");

        // A file copied in is noticed and its game arrives.
        const uint64_t seq = scanner.view().arrived_seq;
        write_bytes(dir / "blue.gb", blue);
        const std::string with_blue = listing(dir);
        CHECK(eventually([&] { return scanner.view().arrived_seq != seq; }));
        v = scanner.view();
        CHECK(v.arrived.size() == 1 && v.arrived[0] == "pokeblue" && v.files.size() == 3);

        // The folder goes away (a drive pulled out) and comes back.
        fs::rename(dir, base / "away");
        CHECK(eventually([&] { return scanner.view().missing; }));
        CHECK(scanner.view().files.size() == 3); // its carts stay, greyed
        fs::rename(base / "away", dir);
        CHECK(eventually([&] { return !scanner.view().missing; }));
        CHECK(scanner.view().files.size() == 3);
        CHECK(listing(dir) == with_blue); // the scanner wrote nothing into the folder
    }
    // A folder that is not there is looked at once and greyed; an empty one is looked through at once.
    {
        app::RomScanner scanner(catalog, nullptr, 0.05);
        scanner.start(platform::path_utf8(base / "not-there"), {}, false);
        CHECK(eventually([&] { return scanner.view().looked; }));
        CHECK(scanner.view().missing && scanner.view().files.empty());
    }
    {
        fs::create_directories(base / "empty");
        app::RomScanner scanner(catalog, nullptr, 0.05);
        scanner.start(platform::path_utf8(base / "empty"), {}, false);
        CHECK(eventually([&] { return scanner.view().looked; }));
        CHECK(!scanner.view().missing && scanner.view().files.empty() && !scanner.view().scanning);
    }
    // The first look at a folder (none known from before) brings no "new cartridge".
    {
        app::RomScanner scanner(catalog, nullptr, 0.05);
        scanner.start(platform::path_utf8(dir), {}, false);
        // --play and wait-scan wait for `looked` (the scan may not have begun yet when !scanning first holds).
        CHECK(eventually([&] { return scanner.view().looked; }));
        CHECK(scanner.view().files.size() == 3 && !scanner.view().scanning);
        CHECK(scanner.view().arrived_seq == 0 && scanner.view().arrived.empty());
    }
    // The cache: a file of the same size and time is not read again; another size is.
    {
        std::vector<app::RomEntry> cached;
        std::vector<app::RomFileStamp> files;
        app::list_rom_files(dir, &files);
        for (const auto& f : files) {
            app::RomEntry e = app::identify_rom(dir / platform::path_from_utf8(f.path), f.path, catalog);
            e.size = f.size;
            e.mtime = f.mtime;
            if (f.path == "red-rev-a.gb") e.game_id = "pokeblue", e.sha1 = "trusted from the cache";
            cached.push_back(e);
        }
        app::RomScanner scanner(catalog, nullptr, 0.05);
        scanner.start(platform::path_utf8(dir), cached, true);
        CHECK(eventually([&] { return scanner.view().looked; })); // the same files as before: looked at, nothing read
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        auto find = [&](const std::string& path) {
            for (const auto& e : scanner.view().files)
                if (e.path == path) return e;
            return app::RomEntry{};
        };
        CHECK(find("red-rev-a.gb").sha1 == "trusted from the cache");
        write_bytes(dir / "red-rev-a.gb", fake_gb("POKEMON RED", 1, 3, 0x10000)); // another size
        CHECK(eventually([&] { return find("red-rev-a.gb").size == 0x10000; }));
        CHECK(!find("red-rev-a.gb").recognised() && find("red-rev-a.gb").like == "pokered");
    }
}

inline void test_rom_scan_kept() {
    app::DataPaths paths{fresh_dir("roms-kept")};
    std::string err;
    {
        app::SaveLibrary lib(paths);
        lib.load(&err);
        app::RomEntry a, b;
        a.path = "Red.zip", a.size = 378637, a.mtime = "133210000000000000", a.game_id = "pokered", a.inner = "Red.gb", a.sha1 = "ab";
        b.path = "sub/Crystal.zip", b.size = 1, b.mtime = "9", b.like = "pokecrystal", b.like_detail = "Rev A";
        lib.set_rom_scan("D:\\roms", {a, b});
        lib.set_installed({fake_game("pokestadium2")});
    }
    app::SaveLibrary lib(paths);
    lib.load(&err);
    std::string folder;
    auto files = lib.rom_scan(&folder);
    CHECK(folder == "D:\\roms" && files.size() == 2);
    if (files.size() == 2) {
        CHECK(files[0].game_id == "pokered" && files[0].inner == "Red.gb" && files[0].mtime == "133210000000000000" && files[0].size == 378637);
        CHECK(files[1].like == "pokecrystal" && files[1].like_detail == "Rev A" && !files[1].recognised());
    }
    // Stadium 2 keeps its own save beside Stadium's, not with the Game Boy saves.
    CHECK(app::has_own_save("pokestadium2") && lib.canonical_path("pokestadium2") == paths.gamedata("pokestadium2") / "pokestadium2.sav");

    app::Config c;
    c.profile_name = "Sata";
    c.roms_folder = "D:\\games\\poke-vault\\roms";
    CHECK(app::save_config(paths.root / "config.json", c, &err));
    app::Config back;
    CHECK(app::load_config(paths.root / "config.json", &back, &err) && back.roms_folder == c.roms_folder);
}

inline void test_dex_pictures_from_zip() {
    using namespace app::dex;
    const fs::path dir = fresh_dir("roms-dex");
    const auto rom = make_gen1_rom("pokeyellow");
    write_bytes(dir / "Yellow.zip", make_zip({{"Yellow.gbc", rom, {}}}));
    app::InstalledGame g = fake_game("pokeyellow");
    g.source = {dir / "Yellow.zip", "Yellow.gbc", platform::sha1_hex(rom.data(), rom.size())};
    PictureSet s = load_pictures({g});
    CHECK(s.game_id == "pokeyellow" && s.pictures.size() == 151 && s.problems.empty());
    g.source.sha1 = "0000";
    s = load_pictures({g});
    CHECK(s.game_id.empty() && s.problems.size() == 1);
}

inline void test_transfer_pak_needs_a_dump() {
    app::DataPaths paths{fresh_dir("roms-pak")};
    app::SaveLibrary lib(paths);
    std::string err;
    lib.load(&err);
    std::vector<app::InstalledGame> games = {fake_game("pokered"), fake_game("pokeblue"), fake_game("pokeyellow")};
    games[0].source = app::RomSource{"roms/red.gb", "", ""}; // in the folder, not known
    games[2].source = app::RomSource{"roms/yellow.zip", "yellow.gbc", std::string(40, 'b')}; // a known dump
    lib.set_installed(games);
    // Stadium is given a known dump in the ROMs folder only; Blue's ROM is nowhere.
    const auto carts = app::pak::offered(lib, games);
    CHECK(carts.size() == 1 && carts[0].game_id == "pokeyellow");
}

// The player's own dumps, when their folder is given: only read.
inline void test_real_roms_folder() {
    if (roms_dir.empty()) SKIP("no ROMs folder given");
    const fs::path dir = platform::path_from_utf8(roms_dir);
    std::error_code ec;
    CHECK_MSG(fs::is_directory(dir, ec), roms_dir);
    if (!fs::is_directory(dir, ec)) return;
    const std::string before = listing(dir);
    const auto catalog = app::parse_games_json(platform::read_text(games_json_path), nullptr);
    const app::GbaBios bios = app::parse_gba_bios(platform::read_text(games_json_path));
    std::vector<app::RomFileStamp> files;
    CHECK(app::list_rom_files(dir, &files));
    size_t cartridges = 0;
    for (const auto& g : catalog) cartridges += g.gamecube() ? 0 : 1;
    int discs = 0, bioses = 0;
    std::vector<app::RomEntry> entries;
    std::set<std::string> games;
    int not_recognised = 0;
    const auto start = std::chrono::steady_clock::now();
    for (const auto& f : files) {
        // No DolphinTool here: the discs wait for it.
        entries.push_back(app::identify_rom(dir / platform::path_from_utf8(f.path), f.path, catalog, nullptr, nullptr, &bios));
        const auto& e = entries.back();
        if (e.recognised()) games.insert(e.game_id);
        else if (e.bios) bioses++;
        else if (e.problem == "pending") discs++;
        else not_recognised++;
        printf("  %s: %s%s%s%s\n", f.path.c_str(), e.recognised() ? e.game_id.c_str() : "not recognised",
               e.like.empty() ? "" : (", like " + e.like).c_str(), e.like_detail.empty() ? "" : (" (" + e.like_detail + ")").c_str(),
               e.problem.empty() ? "" : (" [" + e.problem + "]").c_str());
    }
    printf("  %zu files, %zu games, %d not recognised, %.1f s\n", files.size(), games.size(), not_recognised,
           std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    printf("  %d GameCube disc(s) waiting for DolphinTool, %d Game Boy Advance BIOS\n", discs, bioses);
    // Colosseum, XD, Box (and any other disc of the folder, such as one not in the catalogue yet) and the
    // player's BIOS (in a .zip).
    CHECK(discs >= 3 && bioses == 1);
    CHECK(games.size() == cartridges); // the user's folder holds every supported cartridge game
    const auto carts = app::carts_from(dir, entries, catalog, false);
    CHECK(carts.size() == cartridges);
    // Every cartridge's ROM can be read back into memory, and the Pokédex pictures come from it.
    for (const auto& c : carts) {
        std::vector<uint8_t> bytes;
        std::string err;
        CHECK(app::read_rom(c.source, &bytes, &err));
    }
    const auto read_from = std::chrono::steady_clock::now();
    const auto set = app::dex::load_pictures(carts);
    printf("  Pokedex pictures from %s read in %lld ms\n", set.game_id.c_str(),
           (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - read_from).count());
    CHECK(set.game_id == "pokeblack2" && set.pictures.size() == 649); // the newest release first: every species
    // Each main cartridge alone gives all its pictures, as many as the Pokédex it makes; any other
    // gives none.
    int decoded = 0;
    for (const auto& c : carts) {
        const auto one = app::dex::load_pictures({c});
        const int size = app::dex::dex_size({c});
        const app::dex::Generation* gen = app::dex::generation_of_game(c.game.id); // the spin-offs have none
        printf("  pictures of %s: %zu (Pokedex of %d)%s\n", c.game.id.c_str(), one.pictures.size(), size,
               one.problems.empty() ? "" : (" " + one.problems[0]).c_str());
        CHECK(size == (gen ? gen->last : 151));
        if (gen) {
            CHECK(one.game_id == c.game.id && (int)one.pictures.size() == size && one.problems.empty());
            for (const auto& pic : one.pictures) CHECK((int)pic.rgba.size() == pic.size * pic.size * 4);
            // Something is drawn in every picture.
            for (const auto& pic : one.pictures) {
                bool drawn = false;
                for (size_t i = 3; i < pic.rgba.size() && !drawn; i += 4) drawn = pic.rgba[i] != 0;
                CHECK(drawn);
            }
            decoded++;
        } else {
            CHECK(one.game_id.empty() && one.pictures.empty());
        }
    }
    CHECK(decoded == 20); // 11 Game Boy and Game Boy Advance games, 9 DS games
    CHECK(listing(dir) == before); // nothing written
}

} // namespace rom_tests
