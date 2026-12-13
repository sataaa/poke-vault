#include <algorithm>
// A muted run from power on through CONTINUE. The longer check also saves in
// the game and compares the flushed SRAM with what remains after shutdown.
#include "RuntimePad.hpp"
#include "app/FirewallSetup.hpp"
#include "app/Gen1Save.hpp"
#include "app/RetroArchConfig.hpp"
#include "app/RomScan.hpp"
#include "platform/Fs.hpp"
#include "platform/RetroArchCommands.hpp"
#include "platform/RetroArchProcess.hpp"

#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")

namespace {
namespace fs = std::filesystem;
using namespace pv;
using namespace std::chrono_literals;

void check(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}

void run(int argc, char** argv, bool save_game) {
    fs::path runtime, rom, save, work;
    bool muted = false;
    for (int i = 2; i < argc; ++i) {
        const std::string key = argv[i];
        if (key == "--mute") { muted = true; continue; }
        check(++i < argc, "missing value for " + key);
        const auto value = fs::absolute(platform::path_from_utf8(argv[i]));
        if (key == "--runtime-dir") runtime = value;
        else if (key == "--rom") rom = value;
        else if (key == "--save") save = value;
        else if (key == "--work") work = value;
        else throw std::runtime_error("unknown option " + key);
    }
    check(muted && !runtime.empty() && !rom.empty() && !save.empty() && !work.empty(),
          "expected --mute --runtime-dir DIR --rom FILE --save FILE --work DIR");
    std::string error;
    const auto catalog = app::parse_games_json(platform::read_text(platform::exe_dir() / "games.json"), &error);
    check(!catalog.empty(), error);
    const auto entry = app::identify_rom(rom, platform::path_utf8(rom.filename()), catalog);
    const auto& id = entry.game_id;
    check(id == "pokered" || id == "pokeblue" || id == "pokeyellow", "expected a recognised Red, Blue or Yellow ROM");
    platform::RetroArchLaunch launch;
    launch.instance_id = id;
    launch.exe = runtime / "retroarch.exe";
    launch.core = runtime / "cores" / "gambatte_libretro.dll";
    launch.content = rom.wstring();
    const auto inner = platform::path_from_utf8(entry.inner);
    if (!inner.empty()) launch.content += L"#" + inner.wstring();
    const auto program = platform::path_utf8(launch.exe);
    check(app::commands_protected(program), "the runtime needs its inbound block rule");

    platform::RetroArchCommands channel;
    check(channel.open(true, false), "cannot open the test command channel");
    app::RetroArchSession cfg;
    cfg.dir = work / (id + "-" + platform::timestamp_compact() + "-" + std::to_string(GetCurrentProcessId()));
    cfg.runtime = runtime;
    cfg.core = "gambatte";
    cfg.muted = true;
    cfg.volume = 0;
    cfg.command_port = channel.port();
    cfg.test_pad_port = channel.pad_port();
    cfg.spawn_x = GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN) + 64;
    check(fs::create_directories(cfg.dir), "test folder already exists");
    for (const auto& sub : app::session_subfolders()) fs::create_directories(cfg.dir / sub);
    launch.session_dir = cfg.dir;
    launch.config = app::session_config_file(cfg.dir);
    const auto working = app::session_save_file(cfg.dir, app::save_content_name(rom, inner));
    fs::copy_file(save, working);
    const auto original = platform::read_bytes(working);
    check(app::gen1::check(original) == app::gen1::Check::Ok, "expected a valid Gen 1 save");
    if (!platform::write_text_atomic(launch.config, app::retroarch_cfg(cfg), &error) ||
        !platform::write_text_atomic(app::session_core_options_file(cfg.dir), app::core_options_cfg(cfg), &error))
        throw std::runtime_error(error);

    const auto data = cfg.dir / "appdata";
    fs::create_directory(data);
    check(SetEnvironmentVariableW(L"APPDATA", data.c_str()) && SetEnvironmentVariableW(L"LOCALAPPDATA", data.c_str()),
          "cannot isolate the game environment");
    platform::RetroArchProcess process(launch);
    if (!process.spawn(&error)) throw std::runtime_error(error);
    printf("Muted %s, pid %lu, %s\n", id.c_str(), process.pid(), platform::path_utf8(cfg.dir).c_str());
    fflush(stdout);
    const auto end = linkplay::Clock::now() + 15s;
    while (!channel.owned_by(process.pid()) || !channel.status()) {
        check(!process.process_exited() && linkplay::Clock::now() < end, "no status from the game");
        Sleep(20);
    }
    std::vector<uint8_t> party;
    constexpr size_t party_offset = 0x2F2C;
    {
        linkplay::RuntimePad game(channel);
        linkplay::Player player(game, id, 1);
        player.boot();
        party = player.bytes(linkplay::Ram::of(id).party, linkplay::kPartyBytes);
        check(party[0] >= 1 && party[0] <= 6 && std::equal(party.begin(), party.end(),
              original.begin() + party_offset), "party does not match the save");
        printf("CONTINUE reached the Pokemon Center, party size %u\n", unsigned(party[0]));
        if (save_game) player.save_game();
    }
    const bool answered = channel.request_save_and_status();
    std::vector<uint8_t> flushed;
    if (save_game) {
        const auto until = linkplay::Clock::now() + 3s;
        do {
            Sleep(50);
            flushed = platform::read_bytes(working);
        } while ((flushed.size() != original.size() || flushed == original) && linkplay::Clock::now() < until);
        check(flushed.size() == original.size() && flushed != original, "no updated save before WM_CLOSE");
        check(app::gen1::check(flushed) == app::gen1::Check::Ok &&
              std::equal(party.begin(), party.end(), flushed.begin() + party_offset),
              "flushed save has a bad checksum or party");
    }
    DWORD code = 0;
    check(process.request_close() && process.wait_exit(5000, &code) && code == 0, "game did not exit cleanly");
    check(answered, "no status after SAVE_FILES");
    if (save_game) check(platform::read_bytes(working) == flushed, "save changed during shutdown");
}
} // namespace

int runtime_journey(int argc, char** argv, bool save_game) {
    try {
        run(argc, argv, save_game);
        puts("PASS runtime");
        return 0;
    } catch (const std::exception& e) {
        fprintf(stderr, "FAIL runtime: %s\n", e.what());
        return 1;
    }
}
