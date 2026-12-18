// link-check clock: Gold's cartridge clock through the save library and Gambatte.
//
//   link-check clock --mute --runtime-dir DIR --rom FILE --work DIR [--save FILE]
//
// Every game runs muted, without achievements, in RetroArch from the installed game runtime with
// the test command channel (memory reads and a network pad). Each session goes through the app's
// own SaveLibrary and SessionSaves in a data folder under --work: the library's clock block
// becomes Gambatte's .rtc at the start and comes back at the end.
//
// Without --save, a new game is played first (the clock set, the name GOLD, saved in the
// bedroom) and its save RAM is kept as <work>\gold-new-game.sav for later runs. A --save may be the
// 32 KiB alone or with a clock block behind them (48 bytes, or 44); it may stand anywhere on the map.
//
// Then, from that save:
//   later    the save with a clock of day 3 10:00:00 stored two hours ago: the game's clock reads
//            day 3 12:00 on the main menu, the game is continued and saved, and the stored clock
//            is the one the game ran on
//   reboot   the stored clock moved three hours into the past (the game was off for three hours):
//            the next start reads three hours more; quit without saving, the save RAM unchanged
//   halted   a halted clock of day 3 10:00:00 stored two hours ago: not advanced
//   carry    day 5 10:00 with the day carry set: the game reads the carry and day 6 (Gambatte moves on
//            511 days, not 512), and the clock stored afterwards is day 6 without the carry
#include <cstdio>
#include <ctime>
#include <functional>

#include "RuntimePad.hpp"
#include "app/FirewallSetup.hpp"
#include "app/Gen2Save.hpp"
#include "app/RetroArchConfig.hpp"
#include "app/RomScan.hpp"
#include "app/SaveLibrary.hpp"
#include "app/SessionSaves.hpp"
#include "platform/Fs.hpp"
#include "platform/RetroArchCommands.hpp"
#include "platform/RetroArchProcess.hpp"

namespace {
namespace fs = std::filesystem;
using namespace pv;
using linkplay::Player;

void check(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}

// Gold's RAM (pret symbols): the clock as the game last read it, and what it adds for the time shown.
constexpr uint32_t kRtcDayHi = 0xFF8F;  // then day lo, hours, minutes, seconds
constexpr uint32_t kHours = 0xFF96, kMinutes = 0xFF98;
constexpr uint32_t kStartDay = 0xD1DC;  // then hour, minute, second
constexpr uint32_t kJoypadDisable = 0xD8BA;
constexpr uint32_t kMapGroup = 0xDA00;  // then the map number
constexpr uint8_t kNewBark = 24, kPlayersRoom = 7;
constexpr int64_t kDay = app::gen2::kDay;

struct GameClock {
    int64_t seconds = 0; // the cartridge clock: days (9 bits) and the time
    bool carry = false;
    int days = 0;
    int shown_hours = 0, shown_minutes = 0; // the time the game shows
    int expect_hours = 0, expect_minutes = 0; // the clock plus the offset the game keeps
};

std::string hms(int64_t s) {
    char b[48];
    snprintf(b, sizeof b, "day %lld %02lld:%02lld:%02lld", (long long)(s / kDay), (long long)(s % kDay / 3600),
             (long long)(s % 3600 / 60), (long long)(s % 60));
    return b;
}

int64_t unix_now() { return (int64_t)std::time(nullptr); }

GameClock read_clock(Player& p) {
    // The game may update the clock between two reads: read until two reads in a row agree.
    std::vector<uint8_t> rtc = p.bytes(kRtcDayHi, 5), start = p.bytes(kStartDay, 4), shown = p.bytes(kHours, 3);
    for (int tries = 0;; tries++) {
        const auto rtc2 = p.bytes(kRtcDayHi, 5), start2 = p.bytes(kStartDay, 4), shown2 = p.bytes(kHours, 3);
        if (rtc2 == rtc && start2 == start && shown2 == shown) break;
        check(tries < 20, "the game's clock never read the same twice");
        rtc = rtc2, start = start2, shown = shown2;
    }
    GameClock c;
    c.days = (rtc[0] & 1) << 8 | rtc[1];
    c.carry = (rtc[0] & 0x80) != 0;
    c.seconds = c.days * kDay + rtc[2] * 3600 + rtc[3] * 60 + rtc[4];
    c.shown_hours = shown[0];
    c.shown_minutes = shown[kMinutes - kHours];
    // FixTime: seconds, minutes and hours each carry into the next.
    int s = rtc[4] + start[3], carry = s >= 60;
    int m = rtc[3] + start[2] + carry;
    carry = m >= 60;
    c.expect_minutes = m % 60;
    c.expect_hours = (rtc[2] + start[1] + carry) % 24;
    return c;
}

// The main menu of a save: CONTINUE with the day and time.
GameClock clock_on_main_menu(Player& p) {
    p.to_continue();
    p.wait_frames(40);
    return read_clock(p);
}

template <class F> void until(int seconds, const char* what, Player& p, F&& done) {
    const auto end = linkplay::Clock::now() + std::chrono::seconds(seconds);
    while (!done()) {
        if (linkplay::Clock::now() > end)
            throw std::runtime_error(std::string("not reached in ") + std::to_string(seconds) + " s: " + what + "\n" +
                                     p.last_screen());
    }
}

bool in_room(Player& p) {
    const auto map = p.bytes(kMapGroup, 2);
    return map[0] == kNewBark && map[1] == kPlayersRoom && p.byte(kJoypadDisable) == 0;
}

// START, SAVE, YES, until the game says it saved.
void save_in_game(Player& p) {
    p.wait_frames(150);
    until(30, "the START menu", p, [&] {
        const auto s = p.screen();
        if (Player::has(s, "SAVE") && Player::has(s, "EXIT")) return true;
        p.tap(linkplay::kStart);
        p.wait_frames(20);
        return false;
    });
    until(20, "SAVE in the START menu", p, [&] {
        const auto s = p.screen();
        if (Player::has(s, "save the game?") || (Player::has(s, "YES") && Player::has(s, "NO"))) return true;
        int want = -1, at = -1;
        for (int y = 0; y < 18; y++) {
            if (s[y].find("SAVE") != std::string::npos) want = y;
            if (s[y].find('>') != std::string::npos) at = y;
        }
        if (want < 0 || at < 0) p.wait_frames(4);
        else if (at != want) p.tap(at < want ? linkplay::kDown : linkplay::kUp);
        else p.tap(linkplay::kA);
        return false;
    });
    bool saved = false;
    until(60, "the end of saving", p, [&] {
        const auto s = p.screen();
        if (Player::has(s, "saved") && Player::has(s, "the game.")) saved = true;
        if (saved) return true;
        // "There is already a save file. Is it OK to overwrite?" comes after an arrow.
        if ((Player::has(s, "YES") && Player::has(s, "NO")) || s[17].find('v') != std::string::npos) p.tap(linkplay::kA);
        else p.wait_frames(4);
        return false;
    });
    p.wait_frames(90);
}

// From power on without a save to the bedroom: the clock set as offered, the name GOLD.
void new_game(Player& p) {
    p.wait_frames(30);
    until(300, "the bedroom", p, [&] {
        if (in_room(p)) return true;
        const auto s = p.screen();
        if (Player::has(s, "NEW NAME")) {
            // The list does not wrap: the cursor goes up or down to GOLD by its row, read again after each step.
            int want = -1, at = -1;
            for (int y = 0; y < 18; y++) {
                if (s[y].find("GOLD") != std::string::npos && want < 0) want = y;
                if (s[y].find('>') != std::string::npos && at < 0) at = y;
            }
            if (want >= 0 && at == want) p.tap(linkplay::kA);
            else if (want >= 0 && at >= 0) p.tap(at < want ? linkplay::kDown : linkplay::kUp);
            else p.wait_frames(4);
            p.wait_frames(10);
        } else p.tap(linkplay::kA);
        return false;
    });
    save_in_game(p);
}

// Standing on a map with the buttons free (wherever the save was made).
bool standing(Player& p) { return p.byte(kMapGroup) != 0 && p.byte(kJoypadDisable) == 0; }

// CONTINUE, then the save's information, until the player stands where the game was saved.
void continue_game(Player& p) {
    int calm = 0; // looks in a row at the map with no menu or box on the screen
    until(60, "the map after CONTINUE", p, [&] {
        const auto s = p.screen();
        const bool menu = Player::has(s, "BADGES") || Player::has(s, "CONTINUE");
        if (menu) {
            calm = 0;
            p.tap(linkplay::kA);
            p.wait_frames(30);
        } else {
            calm = standing(p) ? calm + 1 : 0;
            p.wait_frames(20);
        }
        return calm >= 4;
    });
    const auto map = p.bytes(kMapGroup, 2);
    printf("  standing on map %u:%u\n", map[0], map[1]);
}

struct Rig {
    fs::path runtime, rom, inner, work;
    std::wstring content;
};

struct Played {
    int64_t started = 0, read_at = 0; // Unix times: before the session opened, after the clock was read
    GameClock clock;
};

using Script = std::function<void(Player&, Played&)>;

// One session through the library, as the app runs it: the saves opened (the clock converted),
// RetroArch muted with the test channel, the script, SAVE_FILES, WM_CLOSE and the commit.
Played play(const Rig& rig, app::SaveLibrary& lib, const std::string& instance, const Script& script) {
    std::string error;
    const std::string sid = lib.cartridge_save("pokegold");
    check(app::clear_session_slot(lib, "pokegold", instance, &error), error);
    const fs::path dir = lib.paths().sessions() / instance;
    for (const auto& sub : app::session_subfolders()) fs::create_directories(dir / sub);
    const fs::path working = app::session_save_file(dir, app::save_content_name(rig.rom, rig.inner));
    Played out;
    out.started = unix_now();
    app::SessionSaves saves(lib, instance, {app::SaveUse{sid, working, 0}});
    check(saves.open() == app::SessionSaves::Open::Ok, "the save cannot be opened: " + saves.error());

    platform::RetroArchCommands channel;
    check(channel.open(true, false), "cannot open the test command channel");
    app::RetroArchSession cfg;
    cfg.dir = dir;
    cfg.runtime = rig.runtime;
    cfg.core = "gambatte";
    cfg.muted = true;
    cfg.volume = 0;
    cfg.command_port = channel.port();
    cfg.test_pad_port = channel.pad_port();
    cfg.spawn_x = GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN) + 64;
    platform::RetroArchLaunch launch;
    launch.instance_id = instance;
    launch.exe = rig.runtime / "retroarch.exe";
    launch.core = rig.runtime / "cores" / "gambatte_libretro.dll";
    launch.content = rig.content;
    launch.session_dir = dir;
    launch.config = app::session_config_file(dir);
    check(platform::write_text_atomic(launch.config, app::retroarch_cfg(cfg), &error) &&
              platform::write_text_atomic(app::session_core_options_file(dir), app::core_options_cfg(cfg), &error),
          error);
    platform::RetroArchProcess process(launch); // ends the game if anything below throws
    check(process.spawn(&error), error);
    printf("  muted Gold, pid %lu, %s\n", process.pid(), platform::path_utf8(dir).c_str());
    fflush(stdout);
    const auto end = linkplay::Clock::now() + std::chrono::seconds(15);
    while (!channel.owned_by(process.pid()) || !channel.status()) {
        check(!process.process_exited() && linkplay::Clock::now() < end, "no status from the game");
        Sleep(20);
    }
    {
        linkplay::RuntimePad pad(channel);
        Player player(pad, "pokered", 1);
        script(player, out);
    }
    check(channel.request_save_and_status(), "no status after SAVE_FILES");
    DWORD code = 0;
    check(process.request_close() && process.wait_exit(8000, &code) && code == 0, "the game did not exit cleanly");
    const app::CommitResult c = saves.commit();
    saves.close();
    check(c.ok, "the commit failed: " + c.error);
    std::error_code ec;
    fs::remove_all(dir, ec);
    return out;
}

struct Stored {
    std::vector<uint8_t> sram, block;
    app::gen2::BlockClock clock;
};

Stored stored(app::SaveLibrary& lib) {
    Stored s;
    const auto file = platform::read_bytes(lib.canonical_path(lib.cartridge_save("pokegold")));
    check(app::gen2::split(file, &s.sram, &s.block), "the stored save has a wrong size");
    check(app::gen2::detect(s.sram) == app::gen2::Layout::GoldSilver, "the stored save is no valid Gold save");
    check(app::gen2::read_block(s.block, &s.clock), "the stored save has no clock");
    return s;
}

// A library of its own in `dir` with Gold's cartridge, holding `file` (imported as a player does) if given.
std::unique_ptr<app::SaveLibrary> library(const fs::path& dir, const app::CatalogGame& gold, const fs::path& file) {
    auto lib = std::make_unique<app::SaveLibrary>(app::DataPaths{dir});
    std::string error;
    lib->load(&error);
    app::InstalledGame g;
    g.game = gold;
    lib->set_installed({g});
    if (!file.empty()) {
        std::string id;
        if (lib->import_save("pokegold", file, &id, &error) != app::SaveEdit::Ok) check(false, "import refused: " + error); // the call first: the text reads its reason
    }
    return lib;
}

// The canonical save with another clock block.
void set_block(app::SaveLibrary& lib, const std::vector<uint8_t>& sram, const std::vector<uint8_t>& block) {
    std::vector<uint8_t> file = sram;
    file.insert(file.end(), block.begin(), block.end());
    std::string error;
    check(platform::write_file_atomic(lib.canonical_path(lib.cartridge_save("pokegold")), file.data(), file.size(), &error),
          error);
}

// The clock the game read must be `value` advanced by the wall time since `since`, give or take
// the time between the session opening and the reading.
void expect_clock(const char* what, const Played& p, int64_t value, int64_t since) {
    const int64_t low = value + (p.started - since) - 1, high = value + (p.read_at - since) + 1;
    printf("  %s: the game read %s%s and shows %02d:%02d; expected %s to %s\n", what, hms(p.clock.seconds).c_str(),
           p.clock.carry ? " with the day carry" : "", p.clock.shown_hours, p.clock.shown_minutes, hms(low).c_str(),
           hms(high).c_str());
    check(p.clock.seconds >= low && p.clock.seconds <= high, std::string(what) + ": the game's clock is not the stored one");
    check(p.clock.shown_hours == p.clock.expect_hours && p.clock.shown_minutes == p.clock.expect_minutes,
          std::string(what) + ": the time shown is not the clock plus the game's offset");
}

// The game itself may write scratch bytes outside its saved data while it runs; the saved data
// (the check bytes, the checksummed range and the checksum) must be the bytes stored before.
void expect_same_save(const std::vector<uint8_t>& before, const std::vector<uint8_t>& after, const char* what) {
    check(before.size() == after.size() && before.size() == app::gen2::kSramSize,
          std::string(what) + ": the stored save RAM has another size");
    std::string ranges;
    size_t n = 0;
    for (size_t i = 0; i < before.size() && i < after.size(); i++) {
        if (before[i] == after[i]) continue;
        size_t j = i;
        while (j + 1 < before.size() && before[j + 1] != after[j + 1]) j++;
        char b[40];
        snprintf(b, sizeof b, "%s%04zX-%04zX", ranges.empty() ? "" : ", ", i, j);
        if (n++ < 12) ranges += b;
        i = j;
    }
    if (ranges.empty()) {
        printf("  %s: the save RAM is byte for byte the one stored before\n", what);
        return;
    }
    printf("  %s: the game wrote scratch bytes at %s\n", what, ranges.c_str());
    check(std::equal(before.begin() + 0x2008, before.begin() + 0x2D6C, after.begin() + 0x2008),
          std::string(what) + ": the saved game changed in a session without saving");
}

void run(int argc, char** argv) {
    fs::path save;
    Rig rig;
    bool muted = false;
    for (int i = 2; i < argc; ++i) {
        const std::string key = argv[i];
        if (key == "--mute") {
            muted = true;
            continue;
        }
        check(++i < argc, "missing value for " + key);
        const auto value = fs::absolute(platform::path_from_utf8(argv[i]));
        if (key == "--runtime-dir") rig.runtime = value;
        else if (key == "--rom") rig.rom = value;
        else if (key == "--save") save = value;
        else if (key == "--work") rig.work = value;
        else throw std::runtime_error("unknown option " + key);
    }
    check(muted && !rig.runtime.empty() && !rig.rom.empty() && !rig.work.empty(),
          "expected --mute --runtime-dir DIR --rom FILE --work DIR [--save FILE]");
    std::string error;
    const auto catalog = app::parse_games_json(platform::read_text(platform::exe_dir() / "games.json"), &error);
    check(!catalog.empty(), error);
    const auto entry = app::identify_rom(rig.rom, platform::path_utf8(rig.rom.filename()), catalog);
    check(entry.game_id == "pokegold", "expected a recognised Gold ROM");
    const app::CatalogGame* gold = nullptr;
    for (const auto& g : catalog)
        if (g.id == "pokegold") gold = &g;
    check(gold != nullptr, "no Gold in games.json");
    rig.inner = platform::path_from_utf8(entry.inner);
    rig.content = rig.rom.wstring();
    if (!rig.inner.empty()) rig.content += L"#" + rig.inner.wstring();
    check(app::commands_protected(platform::path_utf8(rig.runtime / "retroarch.exe")),
          "the runtime needs its inbound block rule");
    check(!fs::exists(rig.work) || fs::is_empty(rig.work), "the work folder is not empty");
    fs::create_directories(rig.work);
    const auto env = rig.work / "appdata";
    fs::create_directories(env);
    check(SetEnvironmentVariableW(L"APPDATA", env.c_str()) && SetEnvironmentVariableW(L"LOCALAPPDATA", env.c_str()),
          "cannot isolate the game environment");

    // A save of our own, from a new game.
    if (save.empty()) {
        puts("new game: the clock as offered, the name GOLD, saved in the bedroom");
        auto lib = library(rig.work / "new-game", *gold, {});
        play(rig, *lib, "pokegold-1", [](Player& p, Played&) { new_game(p); });
        const Stored s = stored(*lib);
        save = rig.work / "gold-new-game.sav";
        check(platform::write_file_atomic(save, s.sram.data(), s.sram.size(), &error), error);
        printf("  saved: %s (%zu bytes), its clock %s\n", platform::path_utf8(save).c_str(), s.sram.size(),
               hms(s.clock.seconds).c_str());
    }
    // A save with the clock block behind its 32 KiB (as the library and other emulators keep it) gives
    // its 32 KiB; each run below puts a clock of its own behind them.
    std::vector<uint8_t> sram = platform::read_bytes(save), footer;
    check(app::gen2::split(std::vector<uint8_t>(sram), &sram, &footer),
          "--save is " + std::to_string(sram.size()) + " bytes: not 32 KiB, with or without a clock block");
    if (!footer.empty()) printf("  --save holds a %zu-byte clock block behind its 32 KiB; only the 32 KiB are used\n", footer.size());
    check(app::gen2::detect(sram) == app::gen2::Layout::GoldSilver, "--save is no valid Gold save");

    // later: day 3 10:00:00 two hours ago, imported with its clock as a player would.
    const int64_t ten = 3 * kDay + 10 * 3600;
    int64_t stamped = unix_now() - 7200;
    std::vector<uint8_t> file = sram, block = app::gen2::make_block(ten, false, (uint64_t)stamped);
    file.insert(file.end(), block.begin(), block.end());
    const fs::path imported = rig.work / "gold-with-clock.sav";
    check(platform::write_file_atomic(imported, file.data(), file.size(), &error), error);
    auto lib = library(rig.work / "data", *gold, imported);
    puts("later: stored at day 3 10:00:00 two hours ago, continued and saved");
    Played p = play(rig, *lib, "pokegold-1", [](Player& player, Played& out) {
        out.clock = clock_on_main_menu(player);
        out.read_at = unix_now();
        continue_game(player);
        save_in_game(player);
    });
    expect_clock("later", p, ten, stamped);
    Stored s = stored(*lib);
    printf("  stored: %s at %llu\n", hms(s.clock.seconds).c_str(), (unsigned long long)s.clock.timestamp);
    check(s.sram != sram, "the game saved, but the stored save RAM did not change");
    const int64_t ran = ten + ((int64_t)s.clock.timestamp - stamped);
    check(!s.clock.halted && !s.clock.carry && s.clock.seconds >= ran - 2 && s.clock.seconds <= ran + 2,
          "the stored clock is not the one the game ran on (" + hms(ran) + ")");

    // reboot: three hours later.
    puts("reboot: off for three hours, quit without saving");
    const std::vector<uint8_t> saved_ram = s.sram;
    stamped = (int64_t)s.clock.timestamp - 3 * 3600;
    const int64_t before = s.clock.seconds;
    set_block(*lib, saved_ram, app::gen2::make_block(before, false, (uint64_t)stamped));
    p = play(rig, *lib, "pokegold-1", [](Player& player, Played& out) {
        out.clock = clock_on_main_menu(player);
        out.read_at = unix_now();
    });
    expect_clock("reboot", p, before, stamped);
    s = stored(*lib);
    expect_same_save(saved_ram, s.sram, "reboot");

    // halted: not advanced.
    puts("halted: a halted clock at day 3 10:00:00 stored two hours ago");
    stamped = unix_now() - 7200;
    set_block(*lib, saved_ram, app::gen2::make_block(ten, true, (uint64_t)stamped));
    p = play(rig, *lib, "pokegold-1", [](Player& player, Played& out) {
        out.clock = clock_on_main_menu(player);
        out.read_at = unix_now();
    });
    expect_clock("halted", p, ten, p.started);
    expect_same_save(saved_ram, stored(*lib).sram, "halted");

    // carry: the game sees it.
    puts("carry: day 5 with the day carry set");
    const int64_t five = 5 * kDay + 10 * 3600;
    set_block(*lib, saved_ram, app::gen2::make_block(five + 512 * kDay, false, (uint64_t)unix_now()));
    p = play(rig, *lib, "pokegold-1", [](Player& player, Played& out) {
        out.clock = clock_on_main_menu(player);
        out.read_at = unix_now();
    });
    printf("  the game read %s%s\n", hms(p.clock.seconds).c_str(), p.clock.carry ? " with the day carry" : " without the day carry");
    check(p.clock.carry, "the game did not see the day carry");
    check(p.clock.days == 6 && p.clock.seconds % kDay >= 10 * 3600 && p.clock.seconds % kDay < 10 * 3600 + 120,
          "with the carry the game did not read day 6 around 10:00");
    s = stored(*lib);
    printf("  stored after it: %s%s\n", hms(s.clock.seconds).c_str(), s.clock.carry ? " with the day carry" : "");
    check(!s.clock.carry && s.clock.seconds / kDay == 6 && s.clock.seconds % kDay >= 10 * 3600 &&
              s.clock.seconds % kDay < 10 * 3600 + 300,
          "the clock stored after the carry is not day 6 around 10:00 without the carry");
}
} // namespace

int clock_main(int argc, char** argv) {
    try {
        run(argc, argv);
        puts("PASS clock");
        return 0;
    } catch (const std::exception& e) {
        fprintf(stderr, "FAIL clock: %s\n", e.what());
        return 1;
    }
}
