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
    CHECK(value(app::retroarch_settings(s), "input_player1_r3_axis") == "?");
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

} // namespace ds_tests
