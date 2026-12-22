// The Nintendo DS games: their catalogue entries and recognition (by hash; a header only names
// another version), the runtime row, the two screens' arrangements and sizes on the stage and in
// full screen, the touch screen's mapping, the session's core options and keys, the key caps, the
// rule that a DS game runs alone, and its Settings row. Included by test_main.cpp.
#pragma once

namespace ds_tests {

// A made-up DS ROM: the Nintendo logo's start at 0xC0, a game code at 0x0C and a version at 0x1E.
inline std::vector<uint8_t> fake_nds(const char* code, int version, int seed) {
    std::vector<uint8_t> r(0x4000);
    uint32_t x = 0x9E3779B9u * (uint32_t)(seed + 1);
    for (uint8_t& b : r) b = (uint8_t)((x = x * 1664525u + 1013904223u) >> 24);
    for (int i = 0; i < 12; i++) r[i] = 'P';
    for (int i = 0; i < 4; i++) r[0x0C + i] = (uint8_t)code[i];
    r[0x1E] = (uint8_t)version;
    const uint8_t logo[4] = {0x24, 0xFF, 0xAE, 0x51};
    for (int i = 0; i < 4; i++) r[0xC0 + i] = logo[i];
    r[3] = 'K'; // never a Game Boy Advance branch
    return r;
}

inline void test_catalogue() {
    std::string err;
    const auto catalog = app::parse_games_json(platform::read_text(games_json_path), &err);
    CHECK(err.empty());
    static const char* kIds[] = {"pokediamond", "pokepearl", "pokeplatinum", "pokeheartgold", "pokesoulsilver", "pokeblack",
                                 "pokewhite", "pokeblack2", "pokewhite2", "pokeranger", "pokerangersoa", "pokerangergs",
                                 "pokemdblue", "pokemdtime", "pokemddarkness", "pokemdsky", "pokedash", "poketrozei",
                                 "pokeconquest", "pokeasobikata"};
    int ds = 0;
    for (const auto& g : catalog) {
        if (!g.ds()) continue;
        ds++;
        CHECK_MSG(g.platform == "nds" && g.core == "melondsds" && app::layout_format(g.save_layout) == app::SaveFormat::Battery && g.form == "ds", g.id);
        CHECK_MSG(g.handheld() && g.alone() && !g.tv() && g.cable == app::LinkCable::None, g.id);
        CHECK_MSG(g.header.size() == 3, g.id);
        CHECK_MSG(g.accepted.size() == 1 && !g.accepted[0].zip_sha256.empty() && g.accepted[0].rom_size >= (16u << 20), g.id);
        // The hash RetroAchievements gives a DS dump (its header, ARM9, ARM7 and icon), not the file's
        // MD5; Explorers of Time has no set, so it plays without achievements.
        app::InstalledGame ig;
        ig.game = g;
        ig.source.sha1 = g.accepted[0].rom_sha1;
        const bool has = app::dump_has_achievements(ig);
        CHECK_MSG(has == (g.id != "pokemdtime"), g.id);
        CHECK_MSG(std::find(std::begin(kIds), std::end(kIds), g.id) != std::end(kIds), g.id);
    }
    CHECK(ds == (int)std::size(kIds));
    CHECK(app::supported_runtime("nds", "melondsds"));
    CHECK(!app::supported_runtime("nds", "desmume"));
    // Black 2 and White 2 are 512 MiB: the scan reads them.
    CHECK(app::kMaxRomFile >= (512ull << 20));
}

inline void test_recognition() {
    std::string err;
    const auto catalog = app::parse_games_json(platform::read_text(games_json_path), &err);
    // Another version of a DS game: named by its game code, with its region and version.
    const auto d = fake_nds("ADAJ", 0, 1);
    const app::Resemblance r = app::resemble(d.data(), d.size(), catalog);
    CHECK(r.game_id == "pokediamond" && r.detail == "Japan");
    const auto b2 = fake_nds("IREO", 1, 2);
    const app::Resemblance r2 = app::resemble(b2.data(), b2.size(), catalog);
    CHECK(r2.game_id == "pokeblack2" && r2.detail == "USA, Europe, Rev 1");
    // An unknown DS game is nobody's; a file without the logo is not taken for a DS game.
    const auto other = fake_nds("ZZZE", 0, 3);
    CHECK(app::resemble(other.data(), other.size(), catalog).game_id.empty());
    auto no_logo = fake_nds("ADAE", 0, 4);
    no_logo[0xC0] = 0;
    CHECK(app::resemble(no_logo.data(), no_logo.size(), catalog).game_id.empty());
}

inline void test_layout() {
    using S = app::ScreenShape;
    using A = app::DsArrangement;
    // Auto: stacked when the stacked shell fits the stage at 2x, side by side otherwise; the choice
    // is the player's otherwise.
    const double top = 124;
    CHECK(app::ds_shape(A::Auto, 1280, 720, top) == S::DsSide && app::ds_shape(A::Auto, 1920, 1080, top) == S::DsStacked);
    CHECK(app::ds_shape(A::Auto, 2560, 1440, top) == S::DsStacked && app::ds_shape(A::Auto, 1920, 900, top) == S::DsSide);
    // The rule is the shell's real height: the first window height where stacked 2x fits.
    double first = 0;
    for (double h = 700; h <= 1200 && first == 0; h += 1)
        if (app::ds_shape(A::Auto, 1920, h, top) == S::DsStacked) first = h;
    const auto stacked2 = app::stage_layout({S::DsStacked}, 0, 1920, first, top);
    CHECK(first > 0 && stacked2.size() == 1 && stacked2[0].picture == 2);
    CHECK(app::stage_layout({S::DsStacked}, 0, 1920, first - 1, top)[0].picture < 2);
    CHECK(app::ds_shape(A::Stacked, 1280, 500, top) == S::DsStacked && app::ds_shape(A::SideBySide, 2560, 2000, top) == S::DsSide);
    CHECK(app::ds_arrangement_from("side") == A::SideBySide && app::ds_arrangement_from("stacked") == A::Stacked);
    CHECK(app::ds_arrangement_from("") == A::Auto && app::ds_arrangement_from("upside") == A::Auto);
    for (A a : {A::Auto, A::Stacked, A::SideBySide}) CHECK(app::ds_arrangement_from(app::ds_arrangement_key(a)) == a);
    // Both screens are one picture, whole multiples of 256x384 or 512x192.
    CHECK(app::picture_size(S::DsStacked, 2).w == 512 && app::picture_size(S::DsStacked, 2).h == 768);
    CHECK(app::picture_size(S::DsSide, 2).w == 1024 && app::picture_size(S::DsSide, 2).h == 384);
    const auto st = app::shell_geometry(S::DsStacked, 2), sd = app::shell_geometry(S::DsSide, 2);
    CHECK(st.unit == 1 && st.screen.w == 512 && st.screen.h == 768 && st.w > st.screen.w + 200 && st.h > st.screen.h);
    CHECK(sd.unit == 1 && sd.screen.w == 1024 && sd.screen.h == 384 && sd.h > sd.screen.h + 100);
    // A DS game alone: 1280x720 takes side by side at 2x; 1920x1080 takes stacked at 2x; whole
    // multiples always.
    {
        const S shape = app::ds_shape(A::Auto, 1280, 720, top);
        const auto slots = app::stage_layout({shape}, 0, 1280, 720, top);
        CHECK(shape == S::DsSide && slots.size() == 1 && slots[0].picture == 2);
    }
    {
        const S shape = app::ds_shape(A::Auto, 1920, 1080, top);
        const auto slots = app::stage_layout({shape}, 0, 1920, 1080, top);
        CHECK(shape == S::DsStacked && slots.size() == 1 && slots[0].picture == 2);
    }
    {
        const auto slots = app::stage_layout({S::DsStacked}, 0, 2560, 1440, top);
        CHECK(slots.size() == 1 && slots[0].picture == 3);
    }
    // Full screen: the same whole-number rule as the other systems, both screens kept together.
    const auto f1 = app::solo_picture(app::SoloSystem::DsStacked, true, 1920, 1080);
    CHECK(f1.pic_w == 256 && f1.pic_h == 384 && f1.multiple == 2 && f1.rect.w == 512 && f1.rect.h == 768);
    const auto f2 = app::solo_picture(app::SoloSystem::DsSide, true, 1920, 1080);
    CHECK(f2.multiple == 3 && f2.rect.w == 1536 && f2.rect.h == 576);
    const auto f3 = app::solo_picture(app::SoloSystem::DsSide, false, 1920, 1080);
    CHECK(f3.multiple == 0 && f3.rect.w == 1920 && f3.rect.h == 720);
}

inline void test_session() {
    app::RetroArchSession s;
    s.runtime = "R";
    s.dir = "S";
    s.core = "melondsds";
    s.keys = {'X', 'Z', 0x08, 0x0D, 0x27, 0x25, 0x26, 0x28};
    s.controller_index = 0;
    CHECK(app::ds_session(s));
    auto value = [](const app::Settings& o, const std::string& k) {
        std::string v = "?";
        for (const auto& [a, b] : o)
            if (a == k) v = b;
        return v;
    };
    // Core options: a DS (RetroAchievements accepts the DS mode), the core's own BIOS and firmware,
    // no Wi-Fi, one identity, the arrangement the host chose and only that one.
    auto o = app::core_option_settings(s);
    CHECK(value(o, "melonds_console_mode") == "ds" && value(o, "melonds_sysfile_mode") == "builtin");
    CHECK(value(o, "melonds_network_mode") == "disabled");
    // A gift waiting: the Wi-Fi of the settings file, which leads to this PC alone.
    s.ds_wifi = true;
    CHECK(value(app::core_option_settings(s), "melonds_network_mode") == "indirect" && value(app::core_option_settings(s), "melonds_firmware_wfc_dns") == "default");
    s.ds_wifi = false;
    CHECK(value(o, "melonds_firmware_username") == "melonDS DS" && value(o, "melonds_mac_address_mode") == "from-username");
    CHECK(value(o, "melonds_number_of_screen_layouts") == "1" && value(o, "melonds_screen_layout1") == "top-bottom");
    CHECK(value(o, "melonds_screen_gap") == "0" && value(o, "melonds_touch_mode") == "auto");
    s.ds_side = true;
    CHECK(value(app::core_option_settings(s), "melonds_screen_layout1") == "left-right");
    // Keys: X, Y, L and R on S, A, Q and W; another button's key moves them on.
    const auto r = app::retroarch_settings(s);
    CHECK(value(r, "input_player1_x") == "s" && value(r, "input_player1_y") == "a");
    CHECK(value(r, "input_player1_l") == "q" && value(r, "input_player1_r") == "w");
    CHECK(value(r, "input_player1_r3") == "nul" && value(r, "input_player1_l3") == "nul");
    // On a controller the right trigger touches; the stick's press, the layout button, the lid and the
    // microphone are kept from the controller's profile.
    CHECK(value(r, "input_player1_r3_axis") == "+5" && value(r, "input_player1_r3_btn") == "15");
    CHECK(value(r, "input_player1_r2_btn") == "15" && value(r, "input_player1_r2_axis") == "+9");
    CHECK(value(r, "input_player1_l3_btn") == "15" && value(r, "input_player1_l2_axis") == "+9");
    CHECK(value(r, "cheevos_enable") == "false");
    const std::array<int, 8> taken{'S', 'A', 0x08, 0x0D, 'Q', 0x25, 0x26, 0x28};
    const auto extra = app::ds_extra_keys(taken);
    CHECK(extra[0] == 'D' && extra[1] == 'F' && extra[2] == 'E' && extra[3] == 'W');
    // A Game Boy session gets none of it.
    s.core = "gambatte";
    CHECK(!app::ds_session(s) && value(app::core_option_settings(s), "melonds_console_mode") == "?");
    CHECK(value(app::retroarch_settings(s), "input_player1_r3_axis") == "nul"); // no button of a controller at all
    CHECK(app::session_save_file("S", "Diamond.nds", "melondsds") == fs::path("S") / "saves" / "Diamond.srm");
}

inline void test_caps() {
    const std::array<int, 8> keys{'X', 'Z', 0x08, 0x0D, 0x27, 0x25, 0x26, 0x28};
    const auto caps = app::control_caps(app::ControlSet::NintendoDs, keys);
    auto cap = [&](app::Control c) {
        for (const auto& k : caps)
            if (k.control == c) return k;
        return app::ControlCap{};
    };
    CHECK(cap(app::Control::A).keys[0] == 'X' && cap(app::Control::A).pad == app::PadPart::B);
    CHECK(cap(app::Control::X).keys[0] == 'S' && cap(app::Control::X).pad == app::PadPart::Y);
    CHECK(cap(app::Control::Y).keys[0] == 'A' && cap(app::Control::Y).pad == app::PadPart::X);
    CHECK(cap(app::Control::L).keys[0] == 'Q' && cap(app::Control::R).keys[0] == 'W');
    CHECK(cap(app::Control::Cursor).pad == app::PadPart::RStick && cap(app::Control::Touch).pad == app::PadPart::RT);
    CHECK(app::cap_text(cap(app::Control::Touch), true) == "RT" && app::cap_text(cap(app::Control::Touch), false) == "—");
    CHECK(std::string(app::control_name(app::Control::Touch)) == "Touch");
}

inline void test_alone_and_settings() {
    // A DS game while handhelds run: asked first; a handheld game while a DS game runs: the DS game
    // is turned off for it (as with Stadium).
    app::RunningGames r;
    r.handhelds = 2;
    CHECK(app::start_action(true, r) == app::StartAction::ConfirmStadium);
    app::RunningGames d;
    d.stadium = true;
    CHECK(app::start_action(false, d) == app::StartAction::ReplaceStadium);
    // The words of the start: Stadium (the Nintendo 64) over Game Boy games keeps its Game Boy lines,
    // any other alone game names what turns off.
    using L = app::AloneLead;
    const auto stadium_one = app::alone_words("n64", {"gb"});
    CHECK(stadium_one.lead == L::OneGameBoy && stadium_one.game_boy_note);
    CHECK(app::alone_words("n64", {"gb", "gba"}).lead == L::TwoGameBoys);
    CHECK(app::alone_words("n64", {"gb", "gb", "gba"}).lead == L::AllGameBoys);
    CHECK(app::alone_words("n64", {}).game_boy_note); // nothing runs: the cart menu's line as before
    const auto ds_over_gb = app::alone_words("nds", {"gb", "gba"});
    CHECK(ds_over_gb.lead == L::Names && !ds_over_gb.game_boy_note);
    const auto ds_over_ds = app::alone_words("nds", {"nds"});
    CHECK(ds_over_ds.lead == L::Names && !ds_over_ds.game_boy_note);
    const auto gc_over_stadium = app::alone_words("gc", {"n64"});
    CHECK(gc_over_stadium.lead == L::Names && !gc_over_stadium.game_boy_note);
    // Stadium over a Pokémon mini or a DS game is no "Game Boy".
    CHECK(app::alone_words("n64", {"gb", "mini"}).lead == L::Names && !app::alone_words("n64", {"nds"}).game_boy_note);
    CHECK(app::join_names({}, ", ", " and ").empty() && app::join_names({"Red"}, ", ", " and ") == "Red");
    CHECK(app::join_names({"Red", "Blue"}, ", ", " and ") == "Red and Blue");
    CHECK(app::join_names({"Red", "Blue", "Diamond"}, ", ", " and ") == "Red, Blue and Diamond");
    // Display has the DS screens row, and Left/Right change it.
    namespace st = app::settings;
    CHECK(st::category_of(st::Setting::DsLayout) == st::Category::Display);
    const auto rows = st::rows(st::Category::Display);
    CHECK(rows.back() == st::Row::DsLayout && st::row_takes_sides(st::Row::DsLayout));
    // It is kept in config.json; an odd value reads as Auto.
    const fs::path dir = fresh_dir("ds-config");
    app::Config c;
    c.profile_name = "Ash";
    c.ds_layout = "side";
    std::string err;
    CHECK(app::save_config(dir / "config.json", c, &err));
    app::Config back;
    CHECK(app::load_config(dir / "config.json", &back, &err) && back.ds_layout == "side");
    platform::write_text_atomic(dir / "config.json", "{\"profileName\": \"Ash\", \"dsLayout\": \"upside\"}");
    app::Config odd;
    app::load_config(dir / "config.json", &odd, &err);
    CHECK(odd.ds_layout == "auto");
}

// A zip's entries are read from its directory, and only those that may be a dump are unpacked: an
// entry of a size no known dump has gets its header looked at, never unpacked whole.
inline void test_zip_scan_reads_little() {
    std::string err;
    auto catalog = app::parse_games_json(platform::read_text(games_json_path), &err);
    const fs::path dir = fresh_dir("ds-zip-scan");
    // A stored DEFLATE block holding `data` (so the packed bytes are the data itself).
    auto stored_block = [](const std::vector<uint8_t>& data) {
        std::vector<uint8_t> b{0x01};
        rom_tests::put16(b, (uint32_t)data.size());
        rom_tests::put16(b, (uint32_t)(~data.size() & 0xFFFF));
        b.insert(b.end(), data.begin(), data.end());
        return b;
    };
    // An unknown DS dump whose directory claims other bytes (a CRC that cannot match): unpacking it
    // whole would fail its CRC check and call the zip damaged; reading its header names the game.
    const auto header = fake_nds("ADAJ", 0, 7);
    std::vector<uint8_t> claimed(header.size(), 0);
    write_bytes(dir / "other.zip", rom_tests::make_zip({{"Diamond (Japan).nds", claimed, stored_block(header)}}));
    const app::RomEntry other = app::identify_rom(dir / "other.zip", "other.zip", catalog);
    CHECK_MSG(other.problem.empty() && other.like == "pokediamond" && other.game_id.empty(), other.problem + " " + other.like);
    // A big file that is no dump (a .bin, no BIOS's size): never unpacked, so its broken data is
    // never seen; the zip holds nothing of ours.
    std::vector<uint8_t> big(1u << 20, 0x5A);
    std::vector<uint8_t> junk(64, 0xFF); // not DEFLATE data at all
    write_bytes(dir / "pack.zip", rom_tests::make_zip({{"movie.bin", big, junk}, {"notes.txt", rom_tests::bytes_of("x"), {}}}));
    const app::RomEntry pack = app::identify_rom(dir / "pack.zip", "pack.zip", catalog);
    CHECK_MSG(pack.problem.empty() && pack.like.empty() && pack.game_id.empty(), pack.problem);
    // An entry of a known dump's size is unpacked whole and checked: the same broken data now shows.
    app::CatalogGame known;
    known.id = "known";
    known.platform = "nds";
    app::AcceptedRom a;
    a.rom_size = 1u << 20;
    a.rom_sha1 = std::string(40, '0');
    known.accepted.push_back(a);
    catalog.push_back(known);
    write_bytes(dir / "sized.zip", rom_tests::make_zip({{"Game.nds", big, junk}}));
    CHECK(app::identify_rom(dir / "sized.zip", "sized.zip", catalog).problem == "damaged");
    // A zip file's directory alone is read for its list (the reader needs no more of the file).
    std::vector<platform::ZipEntry> entries;
    CHECK(platform::zip_entries_file(dir / "pack.zip", &entries, &err) && entries.size() == 2 && entries[0].size == big.size());
    std::vector<uint8_t> head;
    CHECK(platform::zip_read_head(dir / "other.zip", [&] {
        std::vector<platform::ZipEntry> e;
        platform::zip_entries_file(dir / "other.zip", &e, nullptr);
        return e.at(0);
    }(), 0x200, &head, &err) && head.size() == 0x200 && std::equal(head.begin(), head.end(), header.begin()));
    // The head of DEFLATE data: the first bytes only, or all of it when it is shorter.
    const std::string text = rom_tests::sample_text();
    CHECK(platform::inflate_head(rom_tests::kDynamic.data(), rom_tests::kDynamic.size(), 10, &head, &err) &&
          std::string(head.begin(), head.end()) == text.substr(0, 10));
    CHECK(platform::inflate_head(rom_tests::kDynamic.data(), rom_tests::kDynamic.size(), 100000, &head, &err) &&
          std::string(head.begin(), head.end()) == text);
}

// The player's own DS BIOS and firmware: told by the scan (the BIOS halves by size and hash, a
// firmware by its size and header), chosen (the first of each by path; used only all three
// together), copied into the session's system folder, and the core option that follows.
inline void test_own_bios() {
    std::string err;
    const auto catalog = app::parse_games_json(platform::read_text(games_json_path), &err);
    // The catalogue names both halves by size and hash.
    const app::DsBios known = app::parse_ds_bios(platform::read_text(games_json_path));
    CHECK(known.known() && known.arm7.size == app::kDsBios7Size && known.arm9.size == app::kDsBios9Size);
    CHECK(app::parse_ds_bios("{}").arm7.size == 0 && !app::parse_ds_bios("not json").known());
    CHECK(!app::parse_ds_bios(R"({"dsBios":{"arm7":{"size":16384,"sha1":"12"},"arm9":{"size":4096,"sha1":"34"}}})").known());

    // Made-up halves (never the real BIOS), known by their own hashes here.
    auto pattern = [](size_t n, int seed) {
        std::vector<uint8_t> b(n);
        for (size_t i = 0; i < n; i++) b[i] = (uint8_t)(i * (seed * 2 + 1) + seed);
        return b;
    };
    const std::vector<uint8_t> arm7 = pattern(app::kDsBios7Size, 3), arm9 = pattern(app::kDsBios9Size, 5);
    const std::vector<uint8_t> gba_bytes = pattern(16384, 9); // the Game Boy Advance BIOS has the ARM7's size
    app::DsBios ds;
    ds.arm7 = {arm7.size(), platform::sha1_hex(arm7.data(), arm7.size())};
    ds.arm9 = {arm9.size(), platform::sha1_hex(arm9.data(), arm9.size())};
    const app::GbaBios gba{gba_bytes.size(), platform::sha1_hex(gba_bytes.data(), gba_bytes.size())};

    // A firmware: 256 KB, "MAC" at 0x08, a DS Lite at 0x1D, FF FF at 0x1E.
    auto firmware = [&](uint8_t console, char id0, uint8_t unused) {
        std::vector<uint8_t> f = pattern(256u << 10, 11);
        f[0x08] = (uint8_t)id0, f[0x09] = 'A', f[0x0A] = 'C', f[0x0B] = 'P';
        f[0x1D] = console;
        f[0x1E] = unused, f[0x1F] = 0xFF;
        return f;
    };
    const std::vector<uint8_t> fw = firmware(0x20, 'M', 0xFF);
    CHECK(app::ds_firmware_size(128u << 10) && app::ds_firmware_size(256u << 10) && app::ds_firmware_size(512u << 10));
    CHECK(!app::ds_firmware_size(200000) && !app::ds_firmware_size(1u << 20));
    CHECK(app::ds_firmware_header(fw.data(), fw.size()));
    for (uint8_t console : {0xFF, 0x43, 0x63}) CHECK(app::ds_firmware_header(firmware(console, 'M', 0xFF).data(), 0x20));
    CHECK(!app::ds_firmware_header(firmware(0x57, 'M', 0xFF).data(), fw.size())); // a DSi's
    CHECK(!app::ds_firmware_header(firmware(0x20, 'X', 0xFF).data(), fw.size()));
    CHECK(!app::ds_firmware_header(firmware(0x20, 'M', 0x00).data(), fw.size()));
    CHECK(!app::ds_firmware_header(fw.data(), 0x1F) && !app::ds_firmware_header(nullptr, 0));

    // What the folder's walk looks into: a .bin of a half's or a firmware's size, whatever its name.
    CHECK(app::rom_candidate("arm9.bin", app::kDsBios9Size) && app::rom_candidate("fw.bin", 256u << 10));
    CHECK(app::rom_candidate("[BIOS] Nintendo DS ARM7TDMI (World).nds", 16384));
    CHECK(!app::rom_candidate("movie.bin", 300000) && !app::rom_candidate("fw.dat", 256u << 10));

    const fs::path dir = fresh_dir("ds-own-bios");
    auto look = [&](const std::string& name, const app::DsBios* with = nullptr) {
        return app::identify_rom(dir / name, name, catalog, nullptr, nullptr, &gba, nullptr, with ? with : &ds);
    };
    // Loose, under any name.
    write_bytes(dir / "bios7.bin", arm7);
    write_bytes(dir / "arm9.bin", arm9);
    app::RomEntry e = look("bios7.bin");
    CHECK(e.ds_file == "bios7" && !e.bios && !e.recognised() && !e.not_recognised() && e.inner.empty());
    CHECK(look("arm9.bin").ds_file == "bios9");
    // Inside the dump set's .zip, as .nds.
    write_bytes(dir / "arm7.zip", rom_tests::make_zip({{"[BIOS] Nintendo DS ARM7TDMI (World).nds", arm7, {}}}));
    write_bytes(dir / "arm9.zip", rom_tests::make_zip({{"readme.txt", rom_tests::bytes_of("x"), {}}, {"bios9.bin", arm9, {}}}));
    e = look("arm7.zip");
    CHECK(e.ds_file == "bios7" && e.inner == "[BIOS] Nintendo DS ARM7TDMI (World).nds" && !e.not_recognised());
    e = look("arm9.zip");
    CHECK(e.ds_file == "bios9" && e.inner == "bios9.bin");
    // The Game Boy Advance BIOS of the same size stays that one.
    write_bytes(dir / "gba_bios.bin", gba_bytes);
    e = look("gba_bios.bin");
    CHECK(e.bios && e.ds_file.empty());
    // Without the DS halves to look for, a half is just a file.
    CHECK(app::identify_rom(dir / "bios7.bin", "bios7.bin", catalog, nullptr, nullptr, &gba).ds_file.empty());
    // Another file of a half's size is not one.
    std::vector<uint8_t> other = arm9;
    other[100] ^= 1;
    write_bytes(dir / "other9.bin", other);
    // A .bin looked at only for the DS that is neither: no ROM, never listed (as before such files were read).
    e = look("other9.bin");
    CHECK(e.ds_file.empty() && e.not_rom && !e.not_recognised());

    // A firmware: by its size and header (each console's differs), loose or zipped, with its own hash.
    write_bytes(dir / "firmware.bin", fw);
    e = look("firmware.bin");
    CHECK(e.ds_file == "firmware" && e.sha1 == platform::sha1_hex(fw.data(), fw.size()) && !e.not_recognised());
    write_bytes(dir / "fw.zip", rom_tests::make_zip({{"My DS Lite.bin", fw, {}}}));
    e = look("fw.zip");
    CHECK(e.ds_file == "firmware" && e.inner == "My DS Lite.bin");
    write_bytes(dir / "dsi.bin", firmware(0x57, 'M', 0xFF));
    e = look("dsi.bin");
    CHECK(e.ds_file.empty() && e.not_rom && !e.not_recognised());
    write_bytes(dir / "dsi-alone.bin", firmware(0x57, 'M', 0xFF)); // without the DS to look for: no ROM either
    e = app::identify_rom(dir / "dsi-alone.bin", "dsi-alone.bin", catalog, nullptr, nullptr, &gba);
    CHECK(e.ds_file.empty() && e.not_rom && !e.not_recognised());
    // In a .zip, such an entry is skipped as before: the zip says nothing of it.
    write_bytes(dir / "dsi.zip", rom_tests::make_zip({{"dsi.bin", firmware(0x57, 'M', 0xFF), {}}, {"PS1 BIOS.bin", pattern(512u << 10, 2), {}}}));
    e = look("dsi.zip");
    CHECK_MSG(e.ds_file.empty() && e.inner.empty() && e.like.empty() && e.problem.empty() && !e.not_rom, e.problem + " " + e.like);
    // A firmware named as a BIOS file, of a size a game of the catalogue has: hashed for the game first,
    // then told by its header.
    {
        auto with_game = catalog;
        app::CatalogGame sized;
        sized.id = "sized";
        sized.platform = "gb";
        app::AcceptedRom a;
        a.rom_size = 256u << 10;
        a.rom_sha1 = std::string(40, '1');
        sized.accepted.push_back(a);
        with_game.push_back(sized);
        write_bytes(dir / "ds-bios-firmware.bin", fw);
        e = app::identify_rom(dir / "ds-bios-firmware.bin", "ds-bios-firmware.bin", with_game, nullptr, nullptr, &gba, nullptr, &ds);
        CHECK(e.ds_file == "firmware" && e.sha1 == platform::sha1_hex(fw.data(), fw.size()) && e.game_id.empty());
        write_bytes(dir / "ds-bios-other.bin", firmware(0x57, 'M', 0xFF));
        e = app::identify_rom(dir / "ds-bios-other.bin", "ds-bios-other.bin", with_game, nullptr, nullptr, &gba, nullptr, &ds);
        CHECK(e.ds_file.empty() && !e.not_rom && e.not_recognised()); // named as a BIOS: listed, as before
    }
    write_bytes(dir / "Game.gb", fw); // a Game Boy ROM of that size is never taken for one
    CHECK(look("Game.gb").ds_file.empty());
    write_bytes(dir / "fw-128k.bin", std::vector<uint8_t>(fw.begin(), fw.begin() + (128u << 10)));
    CHECK(look("fw-128k.bin").ds_file == "firmware");

    // The choice: the first of each kind by path; the player's own only with all three.
    auto entry = [](const std::string& path, const std::string& kind, const std::string& inner = {}, const std::string& sha1 = {}) {
        app::RomEntry r;
        r.path = path, r.ds_file = kind, r.inner = inner, r.sha1 = sha1;
        return r;
    };
    const std::string fw_sha = platform::sha1_hex(fw.data(), fw.size());
    std::vector<app::RomEntry> files{entry("z/bios7.bin", "bios7"), entry("arm7.zip", "bios7", "[BIOS] Nintendo DS ARM7TDMI (World).nds"),
                                     entry("Game.nds", "")};
    app::DsSystemFiles chosen = app::ds_system_files(dir, files, ds, false);
    CHECK(!chosen.native() && chosen.bios7 && !chosen.bios9 && chosen.bios7_path == "arm7.zip");
    CHECK(chosen.bios7 && chosen.bios7->inner == "[BIOS] Nintendo DS ARM7TDMI (World).nds" && chosen.bios7->sha1 == ds.arm7.sha1);
    files.push_back(entry("arm9.bin", "bios9"));
    chosen = app::ds_system_files(dir, files, ds, false);
    CHECK(!chosen.native() && chosen.bios7 && chosen.bios9 && !chosen.firmware); // no firmware: built-in
    CHECK(!app::place_ds_files(chosen, dir / "session0" / "system").placed && !fs::exists(dir / "session0" / "system" / app::kDsBios7File));
    files.push_back(entry("firmware.bin", "firmware", "", fw_sha));
    chosen = app::ds_system_files(dir, files, ds, false);
    CHECK(chosen.native() && chosen.bios9_path == "arm9.bin" && chosen.firmware && chosen.firmware->sha1 == fw_sha);
    CHECK(!app::ds_system_files(dir, files, ds, true).native());          // the folder is gone
    CHECK(!app::ds_system_files(dir, files, app::DsBios{}, false).bios7); // no halves to look for
    CHECK(!app::ds_system_files(dir, {entry("fw.bin", "firmware")}, ds, false).firmware); // no hash: not one

    // Into the session's system folder, under melonDS DS's names, checked by hash again.
    const fs::path system = dir / "session" / "system";
    app::DsPlaced placed = app::place_ds_files(chosen, system);
    CHECK_MSG(placed.placed && placed.why.empty(), placed.why);
    bool ok = false;
    CHECK(platform::read_bytes(system / app::kDsBios7File, &ok) == arm7 && ok);
    CHECK(platform::read_bytes(system / app::kDsBios9File, &ok) == arm9 && ok);
    CHECK(platform::read_bytes(system / app::kDsFirmwareFile, &ok) == fw && ok);
    CHECK(std::string(app::kDsBios7File) == "bios7.bin" && std::string(app::kDsBios9File) == "bios9.bin" &&
          std::string(app::kDsFirmwareFile) == "firmware.bin");
    // Any file that changed since the scan: nothing at all is left (the built-in ones start the game).
    for (int which = 0; which < 3; which++) {
        const fs::path sys = dir / ("changed" + std::to_string(which)) / "system";
        app::DsSystemFiles changed = chosen;
        (which == 0 ? changed.bios7 : which == 1 ? changed.bios9 : changed.firmware)->sha1 = std::string(40, '0');
        placed = app::place_ds_files(changed, sys);
        CHECK(!placed.placed && !placed.why.empty());
        // The file by its path in the ROMs folder, never where that folder is.
        CHECK_MSG(placed.why.find(dir.string()) == std::string::npos && placed.why.find("changed since it was scanned") != std::string::npos,
                  placed.why);
        CHECK(!fs::exists(sys / app::kDsBios7File) && !fs::exists(sys / app::kDsBios9File) && !fs::exists(sys / app::kDsFirmwareFile));
    }
    // One half only: nothing is placed.
    app::DsSystemFiles half = chosen;
    half.bios9.reset();
    CHECK(!app::place_ds_files(half, dir / "session4" / "system").placed && !fs::exists(dir / "session4" / "system" / app::kDsBios7File));
    // Copies left from before go when the next start has not all three, and at the session's end.
    CHECK(app::place_ds_files(chosen, system).placed && fs::exists(system / app::kDsFirmwareFile));
    CHECK(!app::place_ds_files(half, system).placed);
    CHECK(!fs::exists(system / app::kDsBios7File) && !fs::exists(system / app::kDsBios9File) && !fs::exists(system / app::kDsFirmwareFile));
    CHECK(app::place_ds_files(chosen, system).placed);
    write_file(system / "other.bin", "kept");
    app::remove_ds_files(system);
    CHECK(!fs::exists(system / app::kDsBios7File) && !fs::exists(system / app::kDsBios9File) && !fs::exists(system / app::kDsFirmwareFile));
    CHECK(fs::exists(system / "other.bin"));
    app::remove_ds_files(dir / "nowhere"); // nothing there: nothing happens

    // The core option: native with the player's BIOS, the firmware by its name in the system folder.
    app::RetroArchSession s;
    s.runtime = "R", s.dir = "S", s.core = "melondsds";
    auto value = [](const app::Settings& o, const std::string& k) {
        std::string v = "?";
        for (const auto& [a, b] : o)
            if (a == k) v = b;
        return v;
    };
    CHECK(value(app::core_option_settings(s), "melonds_sysfile_mode") == "builtin");
    CHECK(value(app::core_option_settings(s), "melonds_firmware_nds_path") == "?");
    s.ds_own_system = true;
    CHECK(value(app::core_option_settings(s), "melonds_sysfile_mode") == "native");
    CHECK(value(app::core_option_settings(s), "melonds_firmware_nds_path") == "firmware.bin");
    CHECK(value(app::core_option_settings(s), "melonds_boot_mode") == "direct");
    CHECK(value(app::core_option_settings(s), "melonds_firmware_username") == "melonDS DS"); // the same identity as before
    // At the end, the options RetroArch wrote back say whether the core kept them.
    const std::string own_cfg = app::core_options_cfg(s);
    CHECK(app::config_value(own_cfg, "melonds_sysfile_mode") == "native" && app::config_value(own_cfg, "melonds_firmware_nds_path") == "firmware.bin");
    CHECK(app::config_value("a = \"1\"\r\nab = \"2\"\n", "ab") == "2" && app::config_value("a = \"1\"", "b").empty());
    CHECK(app::ds_option_mismatches(own_cfg, true).empty());
    const auto fell_back = app::ds_option_mismatches("melonds_sysfile_mode = \"native\"\nmelonds_firmware_nds_path = \"/notfound\"\n", true);
    CHECK(fell_back.size() == 1 && fell_back[0] == "melonds_firmware_nds_path: firmware.bin set, /notfound came back");
    CHECK(app::ds_option_mismatches("melonds_sysfile_mode = \"builtin\"\n", true).size() == 2);
    s.ds_own_system = false;
    CHECK(app::ds_option_mismatches(app::core_options_cfg(s), false).empty());
    CHECK(app::ds_option_mismatches("melonds_sysfile_mode = \"native\"\n", false).size() == 1);
    CHECK(value(app::retroarch_settings(s), "system_directory") == (fs::path("S") / "system").string());

    // The scan remembers what it found.
    app::DataPaths paths{fresh_dir("ds-own-bios-lib")};
    {
        app::SaveLibrary lib(paths);
        lib.load(&err);
        app::RomEntry a = look("arm7.zip"), f = look("firmware.bin"), n = look("dsi.bin");
        a.mtime = "1", f.mtime = "2", n.mtime = "3";
        lib.set_rom_scan(dir.string(), {a, f, n});
    }
    CHECK(platform::read_text(paths.library()).find("\"version\": 5") != std::string::npos);
    {
        app::SaveLibrary lib(paths);
        lib.load(&err);
        std::string folder;
        const auto kept = lib.rom_scan(&folder);
        CHECK(kept.size() == 3 && folder == dir.string());
        if (kept.size() == 3) {
            CHECK(kept[0].ds_file == "bios7" && kept[0].inner == "[BIOS] Nintendo DS ARM7TDMI (World).nds" && kept[1].ds_file == "firmware" &&
                  kept[1].sha1 == fw_sha && kept[2].not_rom && !kept[2].not_recognised());
            // The reloaded scan chooses the same files.
            const app::DsSystemFiles again = app::ds_system_files(dir, kept, ds, false);
            CHECK(again.bios7 && !again.bios9 && again.firmware && again.firmware_path == "firmware.bin");
        }
    }
}

} // namespace ds_tests
