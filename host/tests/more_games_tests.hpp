// The spin-offs and the Pokémon mini games: their catalogue entries, how their dumps are told
// apart (by hash; a header only names another version), the known dumps that are no games, the
// Not recognised groups and the Pokémon mini's own rules (runtime, save file, screen, keys).
// Included by test_main.cpp.
#pragma once

namespace more_games_tests {

using rom_tests::fake_gb;
using rom_tests::fake_n64;
using rom_tests::make_zip;

inline const app::CatalogGame* game(const std::vector<app::CatalogGame>& c, const std::string& id) {
    for (const auto& g : c)
        if (g.id == id) return &g;
    return nullptr;
}

// A made-up Pokémon mini ROM with a game code at 0x21AC.
inline std::vector<uint8_t> fake_mini(const char* code, int seed) {
    std::vector<uint8_t> r(0x4000);
    uint32_t x = 0x9E3779B9u * (uint32_t)(seed + 1);
    for (uint8_t& b : r) b = (uint8_t)((x = x * 1664525u + 1013904223u) >> 24);
    r[0x2100] = 'M', r[0x2101] = 'N';
    for (int i = 0; i < 4; i++) r[0x21AC + i] = (uint8_t)code[i];
    return r;
}

// Every game has a short name of at most 10 characters (top row, spines); each new game is on its
// system and core, with its save layout, and its dumps carry the hashes RetroAchievements accepts.
inline void test_catalogue() {
    std::string err;
    const auto catalog = app::parse_games_json(platform::read_text(games_json_path), &err);
    CHECK(err.empty());
    const auto looks = app::parse_looks(platform::read_text(games_json_path));
    std::set<std::string> shorts;
    for (const auto& g : catalog) {
        // The game's own short name, else its look's: never empty, never over 10 characters.
        std::string s = g.short_name;
        for (const auto& [id, l] : looks)
            if (id == g.id && s.empty()) s = l.short_name;
        size_t chars = 0;
        for (unsigned char c : s) chars += (c & 0xC0) != 0x80;
        CHECK_MSG(chars > 0 && chars <= 10, g.id + ": '" + s + "'");
        CHECK_MSG(shorts.insert(s).second, g.id + ": '" + s + "' is another game's short name too");
    }
    std::set<std::string> label_shorts; // the cart labels: told apart too
    for (const auto& [id, l] : looks)
        if (!l.short_name.empty() && game(catalog, id)) CHECK_MSG(label_shorts.insert(l.short_name).second, id + ": '" + l.short_name + "'");
    struct Want {
        const char *id, *system, *console, *core, *save, *md5;
    } wants[] = {
        {"poketcg", "gb", "gbc", "gambatte", "tcg", "219b2cc64e5a052003015d4bd4c622cd"},
        {"poketcg2", "gb", "gbc", "gambatte", "battery", "b881fe7a48a4d6deb2e41ffd930712fd"},
        {"pokepinball", "gb", "gbc", "gambatte", "battery", "fbe20570c2e52c937a9395024069ba3c"},
        {"pokepuzzlechallenge", "gb", "gbc", "gambatte", "battery", "f9ec4cc3c9df3887dc731ccf53663ffb"},
        {"pokepinballrs", "gba", "", "mgba", "battery", "ba6d0fbff297b8937d3c8e7f2c25fa0f"},
        {"pokemdred", "gba", "", "mgba", "battery", "2100cf6f17e12cd34f1513647dfa506b"},
        {"pokesnap", "n64", "", "mupen64plus_next", "n64flash", "fc3c9329b7cdd67cf7650abf63b9a580"},
        {"pokepuzzleleague", "n64", "", "mupen64plus_next", "n64flash", "e722576a15182cfed6782379ce4bc8be"},
        {"pokepartymini", "mini", "", "pokemini", "battery", "e0a064e6d758f958752a49c0ce798388"},
        {"pokesodateyasan", "mini", "", "pokemini", "battery", "0f78ee2c193fc8d0c129f051f262dcdf"},
        {"poketogepi", "mini", "", "pokemini", "battery", ""}, // no set at RetroAchievements
    };
    for (const Want& w : wants) {
        const app::CatalogGame* g = game(catalog, w.id);
        CHECK_MSG(g != nullptr, w.id);
        if (!g) continue;
        CHECK_MSG(g->platform == w.system && g->console == w.console && g->core == w.core && g->save_layout == w.save, w.id);
        CHECK_MSG(!g->accepted.empty() && g->accepted[0].rom_md5 == w.md5 && g->accepted[0].rom_sha1.size() == 40, w.id);
        CHECK_MSG(!g->header.empty(), w.id);
    }
    // Breeder mini and Sodateyasan mini are one game; Hey You, Pikachu! is no game of the catalogue.
    CHECK(game(catalog, "pokesodateyasan") && game(catalog, "pokesodateyasan")->title == "Pok\xC3\xA9mon Breeder mini");
    for (const auto& g : catalog) CHECK_MSG(g.title.find("Pikachu!") == std::string::npos, g.id);
    // Only the translated Trading Card Game 2 is one the player patches.
    for (const auto& g : catalog) CHECK_MSG(g.player_patched == (g.id == "poketcg2"), g.id);
    // Channel: the European disc with its RetroAchievements hash, the American one without.
    const app::CatalogGame* ch = game(catalog, "pokechannel");
    CHECK(ch && ch->discs.size() == 2);
    if (ch && ch->discs.size() == 2) {
        CHECK(ch->discs[0].disc_id == "GPAP01" && ch->discs[0].ra_hash == "136d9d4ac673d75d0fc51407186b9e73" && ch->discs[0].ra_game == 3781);
        CHECK(ch->discs[1].disc_id == "GPAE01" && ch->discs[1].ra_hash.empty());
    }
    // Several of Stadium's dumps: the one with achievements is on the shelf, whatever their paths.
    {
        const auto* st = game(catalog, "pokestadium");
        std::vector<app::RomEntry> files;
        for (const auto& a : st->accepted) {
            app::RomEntry e;
            e.path = (a.rom_md5.empty() ? "a-" : "z-") + a.label + ".z64";
            e.game_id = "pokestadium", e.sha1 = a.rom_sha1;
            files.push_back(e);
        }
        std::vector<std::string> dups;
        const auto carts = app::carts_from("R", files, catalog, false, &dups);
        CHECK(carts.size() == 1 && app::dump_has_achievements(carts[0]) && dups.size() == files.size() - 1);
    }
    // Stadium also plays its Rev A and Rev B, without achievements.
    const app::CatalogGame* st = game(catalog, "pokestadium");
    CHECK(st && st->accepted.size() == 3 && !st->accepted[0].rom_md5.empty() && st->accepted[1].rom_md5.empty() && st->accepted[2].rom_md5.empty());
    // "No achievements for this version": only for a dump known to have no set.
    if (st && st->accepted.size() == 3) {
        app::InstalledGame rev_a{.game = *st}, usa{.game = *st}, unknown{.game = *st};
        rev_a.source.sha1 = st->accepted[1].rom_sha1;
        usa.source.sha1 = st->accepted[0].rom_sha1;
        CHECK(!app::dump_has_achievements(rev_a) && app::dump_has_achievements(usa) && app::dump_has_achievements(unknown));
    }
    if (const app::CatalogGame* tg = game(catalog, "poketogepi"); tg && !tg->accepted.empty()) {
        app::InstalledGame t{.game = *tg};
        t.source.sha1 = tg->accepted[0].rom_sha1;
        CHECK(!app::dump_has_achievements(t));
    }
    if (ch) {
        app::InstalledGame eu{.game = *ch}, us{.game = *ch}, waiting{.game = *ch};
        eu.ra_hash = "136d9d4ac673d75d0fc51407186b9e73";
        us.ra_hash = "0123456789abcdef0123456789abcdef";
        CHECK(app::dump_has_achievements(eu) && !app::dump_has_achievements(us) && app::dump_has_achievements(waiting));
    }
    // The Pokédex counts only the games whose saves it reads: none of the new ones.
    const auto roster = app::dex::roster(app::parse_games_json(platform::read_text(games_json_path), nullptr));
    for (const char* id : {"poketcg", "pokepinball", "pokemdred", "pokesnap", "pokepartymini", "pokechannel"})
        CHECK_MSG(std::find(roster.begin(), roster.end(), std::string(id)) == roster.end(), id);
}

// The known dumps that are no games: the four event distribution carts by hash, Hey You, Pikachu!
// by its header; a row without either is left out.
inline void test_not_games() {
    const auto known = app::parse_not_games(platform::read_text(games_json_path));
    int events = 0, voice = 0;
    for (const auto& n : known) {
        events += n.reason == app::NotGameReason::EventCart && n.rom_sha1.size() == 40;
        voice += n.reason == app::NotGameReason::NeedsVoiceUnit && n.system == "n64" && !n.header.empty();
    }
    CHECK(events == 4 && voice == 1 && known.size() == 5);
    const auto odd = app::parse_not_games(R"({"notGames":[{"label":"a","reason":"event"},{"label":"b","reason":"mystery","romSha1":"0123456789012345678901234567890123456789"},
        {"label":"c","reason":"voice","system":"n64","header":"X"}]})");
    CHECK(odd.size() == 1 && odd[0].label == "c");
    CHECK(std::string(app::not_game_reason_key(app::NotGameReason::NeedsVoiceUnit)) == "voice" &&
          app::not_game_reason_from("event") == app::NotGameReason::EventCart);
}

// Recognition by hash (made-up ROMs): an accepted dump is the game; another dump with the game's
// header is "like" it; the untranslated original of a patched game is like it, from Japan; a
// known event cart (by hash) and a game that needs the voice unit (by header) are no games; a
// Pokémon mini dump in a .zip or loose is found; a scan cached before them is looked at again.
inline void test_recognition() {
    const fs::path dir = fresh_dir("more-games-roms");
    const auto tcg = fake_gb("POKECARD", 0, 11), tcg2 = fake_gb("POKEMON-CG2", 0, 12), tcg2_jp = fake_gb("POKEMON-CG2", 0, 13);
    const auto party = fake_mini("MPTE", 14), party_jp = fake_mini("MPTJ", 15), event = fake_gb("NOT A GAME", 0, 16);
    const auto voice = fake_n64("HEY YOU PIKACHU", 'E', 0, false), voice_jp = fake_n64("Pikachu Genki Dechu", 'J', 0, false);
    auto with = [](const char* id, const char* system, const std::vector<uint8_t>& rom, const char* header) {
        app::CatalogGame g = rom_tests::game_with(id, rom);
        g.platform = system;
        g.header = header;
        return g;
    };
    std::vector<app::CatalogGame> catalog = {with("poketcg", "gb", tcg, "POKECARD"), with("poketcg2", "gb", tcg2, "POKEMON-CG2"),
                                             with("pokepartymini", "mini", party, "MPT")};
    catalog[1].player_patched = true;
    std::vector<app::NotGame> known(2);
    known[0].label = "An event cart", known[0].rom_sha1 = platform::sha1_hex(event.data(), event.size()), known[0].rom_size = event.size();
    known[1].label = "Hey You, Pikachu!", known[1].reason = app::NotGameReason::NeedsVoiceUnit, known[1].system = "n64",
    known[1].header = "HeyYou|PIKACHU GENKI";
    auto jp = tcg2_jp;
    jp[0x14A] = 0; // Japan: its destination byte
    write_bytes(dir / "tcg.gbc", tcg);
    write_bytes(dir / "tcg2.zip", make_zip({{"tcg2.gbc", tcg2, {}}}));
    write_bytes(dir / "card-gb2.gbc", jp);
    write_bytes(dir / "party.zip", make_zip({{"Party.min", party, {}}}));
    write_bytes(dir / "party-jp.min", party_jp);
    write_bytes(dir / "event.zip", make_zip({{"Event.gba", event, {}}}));
    write_bytes(dir / "pikachu.z64", voice);
    write_bytes(dir / "pikachu-jp.z64", voice_jp);
    CHECK(app::rom_candidate("x.min") && app::rom_candidate("x.MIN"));
    auto known_sha = [&](const char* label) {
        for (const auto& n : known)
            if (n.label == label) return n.rom_sha1;
        return std::string();
    };
    auto id = [&](const char* f) { return app::identify_rom(dir / f, f, catalog, nullptr, nullptr, nullptr, &known); };
    CHECK(id("tcg.gbc").game_id == "poketcg");
    CHECK(id("tcg2.zip").game_id == "poketcg2");
    const auto j = id("card-gb2.gbc");
    CHECK(!j.recognised() && j.like == "poketcg2" && j.like_detail == "Japan" && j.not_game.empty());
    CHECK(id("party.zip").game_id == "pokepartymini" && id("party.zip").inner == "Party.min");
    const auto pj = id("party-jp.min");
    CHECK(!pj.recognised() && pj.like == "pokepartymini" && pj.like_detail == "Japan");
    const auto ev = id("event.zip");
    CHECK(ev.not_recognised() && ev.not_game == "event" && ev.not_game_label == "An event cart" && ev.like.empty() && ev.problem.empty());
    // The scan keeps no inner name for it: found by its hash when the cartridge is used.
    {
        const app::RomSource found = app::locate_in_zip({dir / "event.zip", ev.inner, known_sha("An event cart")});
        std::vector<uint8_t> rom;
        std::string why;
        CHECK(!found.inner.empty() && app::read_rom(found, &rom, &why));
        CHECK(app::locate_in_zip({dir / "event.zip", "", std::string(40, '0')}).inner.empty());
        CHECK(app::locate_in_zip({dir / "tcg.gbc", "", std::string(40, '0')}).inner.empty());
    }
    const auto hy = id("pikachu.z64");
    CHECK(hy.not_recognised() && hy.not_game == "voice" && hy.not_game_label == "Hey You, Pikachu!" && hy.like.empty());
    CHECK(id("pikachu-jp.z64").not_game == "voice"); // spaces, punctuation and case left aside, either name
    // No other game shares the Trading Card Games' cable groups (they link only with a copy of
    // themselves, see game_copies_tests); Red is never joined to itself.
    CHECK(!app::link_partner_exists("poketcg") && !app::link_partner_exists("poketcg2") && !app::link_partner_exists("pokepinball"));
    CHECK(app::link_partner_exists("pokered") && app::link_partner_exists("pokeruby"));
    const app::LinkGame red{1, "pokered", true};
    CHECK(app::start_connected_refusal("pokered", &red, {}, false) == app::LinkRefusal::SameGame);
    CHECK(app::start_connected_refusal("pokeblue", &red, {}, false) == app::LinkRefusal::None);
    // Without the list they are only not supported files.
    CHECK(app::identify_rom(dir / "event.zip", "event.zip", catalog).not_game.empty());
    // A header alone never makes a dump accepted.
    CHECK(!j.recognised() && !pj.recognised());

    // The scan keeps what a file is across starts; a scan from before this version (version 2) has
    // its unrecognised files looked at again.
    app::DataPaths paths{fresh_dir("more-games-lib")};
    std::string err;
    {
        app::SaveLibrary lib(paths);
        lib.load(&err);
        auto e1 = ev, e2 = hy;
        e1.mtime = e2.mtime = "1"; // as a scan stamps them
        lib.set_rom_scan("D:/roms", {e1, e2});
        app::SaveLibrary again(paths);
        again.load(&err);
        std::string folder;
        const auto files = again.rom_scan(&folder);
        CHECK(files.size() == 2 && files[0].not_game == "event" && files[0].not_game_label == "An event cart" && files[1].not_game == "voice");
    }
    std::string text = platform::read_text(paths.library());
    const size_t v = text.find("\"version\": 5");
    CHECK(v != std::string::npos);
    if (v != std::string::npos) text.replace(v, 12, "\"version\": 2");
    write_file(paths.library(), text);
    app::SaveLibrary old(paths);
    old.load(&err);
    std::string folder;
    CHECK(old.rom_scan(&folder).empty());
}

// Not recognised, grouped by reason, in a fixed order; recognised files and the BIOS are in none.
inline void test_not_recognised_groups() {
    using G = app::NotRecognisedGroup;
    auto entry = [](const char* path) {
        app::RomEntry e;
        e.path = path;
        return e;
    };
    std::vector<app::RomEntry> files;
    files.push_back(entry("a-other.gb")), files.back().like = "pokered";
    files.push_back(entry("b-unknown.gb"));
    files.push_back(entry("c-event.gba")), files.back().not_game = "event";
    files.push_back(entry("d-voice.z64")), files.back().not_game = "voice";
    files.push_back(entry("e-disc.rvz")), files.back().problem = "pending";
    files.push_back(entry("f-big.zip")), files.back().problem = "too big";
    files.push_back(entry("g-red.gb")), files.back().game_id = "pokered";
    files.push_back(entry("h-bios.bin")), files.back().bios = true;
    files.push_back(entry("i-unknown2.gb"));
    files.push_back(entry("j-damaged.zip")), files.back().problem = "damaged";
    CHECK(app::not_recognised_group(files[0]) == G::OtherVersion && app::not_recognised_group(files[1]) == G::NotSupported);
    CHECK(app::not_recognised_group(files[2]) == G::EventCart && app::not_recognised_group(files[3]) == G::NotPlayable);
    CHECK(app::not_recognised_group(files[4]) == G::NeedsRuntime && app::not_recognised_group(files[5]) == G::CannotRead);
    const auto groups = app::group_not_recognised(files);
    CHECK(groups.size() == 6);
    if (groups.size() == 6) {
        CHECK(groups[0].group == G::OtherVersion && groups[0].rows == std::vector<int>{0});
        CHECK(groups[1].group == G::NotSupported && (groups[1].rows == std::vector<int>{1, 8}));
        CHECK(groups[2].group == G::EventCart && groups[3].group == G::NotPlayable && groups[4].group == G::NeedsRuntime);
        CHECK(groups[5].group == G::CannotRead && (groups[5].rows == std::vector<int>{5, 9}));
    }
    int rows = 0;
    for (const auto& g : groups) rows += (int)g.rows.size();
    CHECK(rows == 8); // the recognised cart and the BIOS are not in the list
    CHECK(app::group_not_recognised({}).empty());
}

// The Pokémon mini: its runtime row, its save as PokeMini writes it, its screen and stage scale,
// its keys and its core's config.
inline void test_mini_rules() {
    CHECK(app::supported_runtime("mini", "pokemini"));
    CHECK(app::session_save_file("S", "Party.min", "pokemini") == fs::path("S") / "saves" / "Party.eep");
    CHECK(app::session_save_file("S", "Red.gb", "gambatte") == fs::path("S") / "saves" / "Red.srm");
    CHECK(app::session_save_file("S", "Red.gb") == fs::path("S") / "saves" / "Red.srm");
    // 96x64 at a whole multiple; a body around it with the controls under the lens.
    const auto pic = app::picture_size(app::ScreenShape::PokemonMini, 5);
    CHECK(pic.w == 480 && pic.h == 320);
    const auto geo = app::shell_geometry(app::ScreenShape::PokemonMini, 3);
    CHECK(geo.unit == 1 && geo.screen.w == 288 && geo.screen.h == 192 && geo.w == 384 && geo.h == 356);
    CHECK(geo.lens.x < geo.screen.x && geo.lens.y + geo.lens.h < geo.h);
    // Never larger than 6x per 1080 px of height on the stage (4x at least), even alone.
    CHECK(app::mini_most_multiple(1080) == 6 && app::mini_most_multiple(720) == 4 && app::mini_most_multiple(2160) == 12);
    for (double h : {720.0, 1080.0, 1440.0}) {
        const auto slots = app::stage_layout({app::ScreenShape::PokemonMini}, 0, h * 16 / 9, h, 124);
        CHECK_MSG(slots.size() == 1 && slots[0].picture <= app::mini_most_multiple(h) && slots[0].picture >= 3, std::to_string(h));
    }
    const auto both = app::stage_layout({app::ScreenShape::GameBoy, app::ScreenShape::PokemonMini}, 1, 1280, 720, 124);
    CHECK(both.size() == 2 && both[1].picture >= 2);
    // Full screen: 96x64 at a whole multiple.
    const auto solo = app::solo_picture(app::SoloSystem::PokemonMini, true, 1920, 1080);
    CHECK(solo.pic_w == 96 && solo.pic_h == 64 && solo.multiple == 16);
    CHECK(std::string(app::solo_system_name(app::SoloSystem::PokemonMini)) == "Pok\xC3\xA9mon mini");
    // Its keys: A, B, the D-pad and Select (power) are the player's; C and the shake the Game Boy
    // Advance's shoulder keys (S and A); on a controller C is RB, the shake LB, power View.
    const std::array<int, 8> keys{'X', 'Z', 0x08, 0x0D, 0x27, 0x25, 0x26, 0x28}; // Backspace Enter and the arrows
    const auto caps = app::control_caps(app::ControlSet::PokemonMini, keys);
    auto cap = [&](app::Control c) {
        for (const auto& k : caps)
            if (k.control == c) return k;
        return app::ControlCap{};
    };
    CHECK(caps.size() == 9);
    CHECK(cap(app::Control::A).keys == std::vector<int>{'X'} && cap(app::Control::A).pad == app::PadPart::B);
    CHECK(cap(app::Control::C).keys == std::vector<int>{'S'} && cap(app::Control::C).pad == app::PadPart::RB);
    CHECK(cap(app::Control::Shake).keys == std::vector<int>{'A'} && cap(app::Control::Shake).pad == app::PadPart::LB);
    CHECK(cap(app::Control::Power).keys == std::vector<int>{0x08} && cap(app::Control::Power).pad == app::PadPart::View);
    CHECK(std::string(app::control_name(app::Control::Shake)) == "Shake" && std::string(app::control_name(app::Control::C)) == "C");
    // The runtime's config: L and R are those keys, the other buttons it lacks none.
    app::RetroArchSession s;
    s.core = "pokemini";
    s.keys = keys;
    const std::string cfg = app::retroarch_cfg(s);
    CHECK(cfg.find("input_player1_r = \"s\"") != std::string::npos && cfg.find("input_player1_l = \"a\"") != std::string::npos);
    CHECK(cfg.find("input_player1_x = \"nul\"") != std::string::npos);
}

// Saves that are never stored: an N64 game that saved outside its FlashRAM (the library keeps the
// FlashRAM only), and a Pokémon mini game that left no EEPROM file or an empty one. The library's
// save stays as it was then; a real save is stored.
inline void test_save_guards() {
    namespace n64 = app::n64;
    std::vector<uint8_t> unused = n64::srm_from_flash({});
    CHECK(!n64::saved_outside_flash(unused));
    std::vector<uint8_t> eeprom = unused;
    eeprom[0x10] = 0x00;
    CHECK(n64::saved_outside_flash(eeprom));
    std::vector<uint8_t> pak = unused;
    pak[0x800 + 3 * n64::kControllerPakSize + 0x400] ^= 0x5A;
    CHECK(n64::saved_outside_flash(pak));
    std::vector<uint8_t> flashed = eeprom;
    flashed[n64::kFlashOffset + 7] = 0x12;
    CHECK(!n64::saved_outside_flash(flashed)); // the FlashRAM holds a save: stored as usual
    CHECK(!n64::saved_outside_flash(std::vector<uint8_t>(100, 0)));

    const app::DataPaths paths{fresh_dir("more-games-guards")};
    std::string err;
    app::SaveLibrary lib(paths);
    lib.load(&err);
    lib.set_installed({fake_game("pokesnap"), fake_game("pokepartymini")});
    std::vector<uint8_t> album(n64::kFlashSize);
    for (size_t i = 0; i < album.size(); i++) album[i] = (uint8_t)(i * 13 + 1);
    write_bytes(lib.canonical_path("pokesnap"), album);
    const fs::path srm = paths.root / "snap-1" / "saves" / "Snap.srm";
    fs::create_directories(srm.parent_path());
    write_bytes(srm, eeprom);
    CHECK(lib.commit("pokesnap", srm, &err) && err.empty());
    CHECK(platform::read_bytes(lib.canonical_path("pokesnap")) == album); // kept as it was
    std::vector<uint8_t> newer = album;
    newer[0x200] ^= 0x33;
    write_bytes(srm, n64::srm_from_flash(newer));
    CHECK(lib.commit("pokesnap", srm, &err));
    CHECK(platform::read_bytes(lib.canonical_path("pokesnap")) == newer);

    std::vector<uint8_t> party(0x2000);
    for (size_t i = 0; i < party.size(); i++) party[i] = (uint8_t)(i * 5 + 3);
    write_bytes(lib.canonical_path("pokepartymini"), party);
    const fs::path eep = paths.root / "mini-1" / "saves" / "Party.eep";
    fs::create_directories(eep.parent_path());
    CHECK(lib.commit("pokepartymini", eep, &err)); // no EEPROM file
    CHECK(platform::read_bytes(lib.canonical_path("pokepartymini")) == party);
    write_bytes(eep, {});
    CHECK(lib.commit("pokepartymini", eep, &err)); // an empty one
    CHECK(platform::read_bytes(lib.canonical_path("pokepartymini")) == party);
    std::vector<uint8_t> played = party;
    played[0x40] ^= 0x01;
    write_bytes(eep, played);
    CHECK_MSG(lib.commit("pokepartymini", eep, &err), err);
    CHECK(platform::read_bytes(lib.canonical_path("pokepartymini")) == played);
}

} // namespace more_games_tests
