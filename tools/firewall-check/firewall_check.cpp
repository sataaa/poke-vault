// firewall-check: does this computer still reach the game runtime over 127.0.0.1 when the
// firewall blocks every incoming connection to retroarch.exe? Run by hand, once; it asks for
// Windows' permission (one prompt) to add the rule, and again only if you remove it after.
//
//   firewall-check --retroarch <...\retroarch.exe> --helper <...\pv-firewall.exe>
//                  --roms DIR --saves DIR --out DIR [--no-rule] [--hidden] [--no-ask]
//                  [--keep-rule | --remove-rule]
//
// --retroarch  a game runtime install whose retroarch.exe Windows has never been asked about
//              (no firewall rule names it): otherwise an old answer hides the result
// --helper     the app's pv-firewall.exe (runtime.json beside it); it adds the rule
// --roms       the folder with the Red and Blue cartridges (read in place)
// --saves      red_viridian_pc_pokedex.sav and blue_viridian_pc_pokedex.sav: each stands in the
//              Viridian Pokémon Center with a Pokémon (copies are used; the files are not changed)
// --out        where the two games' folders, their logs and firewall-check.txt go
// --no-rule    rehearsal: no rule is added or checked (for a copy already allowed)
// --hidden     run the games on a desktop of their own that nobody sees
// --no-ask     do not ask whether Windows showed a firewall window
// --keep-rule / --remove-rule: what to do with the rule afterwards (asked when neither is given)
//
// What it checks, with the rule in place:
//   1. the rule is there: exactly one "Poke Vault game runtime" inbound block rule for that path;
//   2. two muted RetroArch instances start with the command interface on (UDP, all addresses,
//      which is what makes Windows ask) and the Gambatte link as "Network Client";
//   3. GET_STATUS and READ_CORE_MEMORY are answered by both over 127.0.0.1;
//   4. both Gambatte cores connect to the relay here on 127.0.0.1;
//   5. the link carries bytes: both games walk to the Cable Club receptionist (the test-only
//      network gamepad, also on 127.0.0.1) until she offers the rooms, which needs the games
//      to talk over the cable;
//   6. Windows did not ask: no other rule for that path appeared (and you say no window came).
// It prints PASS or FAIL for each and in the end. Achievements stay off and the sound muted.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <timeapi.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Gen1Player.hpp"
#include "Relay.hpp"
#include "app/FirewallSetup.hpp"
#include "platform/Firewall.hpp"
#include "platform/Fs.hpp"
#include "platform/Win32Util.hpp"

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "user32.lib")

namespace fs = std::filesystem;
using namespace pv;

namespace {

LARGE_INTEGER g_freq, g_t0;
double now_ms() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (double)(t.QuadPart - g_t0.QuadPart) * 1000.0 / (double)g_freq.QuadPart;
}

FILE* g_log = nullptr;
std::mutex g_log_m;
void say(const char* f, ...) {
    char buf[4096];
    va_list a;
    va_start(a, f);
    vsnprintf(buf, sizeof buf, f, a);
    va_end(a);
    std::lock_guard<std::mutex> l(g_log_m);
    printf("%s\n", buf);
    fflush(stdout);
    if (g_log) {
        fprintf(g_log, "[%8.1f] %s\n", now_ms() / 1000.0, buf);
        fflush(g_log);
    }
}

struct Options {
    fs::path retroarch, helper, roms, saves, out;
    bool no_rule = false, hidden = false, ask = true;
    int rule_after = 0; // 1 keep, 2 remove, 0 ask
};

// A UDP port on 127.0.0.1 that is free right now.
int free_udp_port() {
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bind(s, (sockaddr*)&a, sizeof a);
    int len = sizeof a;
    getsockname(s, (sockaddr*)&a, &len);
    closesocket(s);
    return ntohs(a.sin_port);
}

// One game over the command interface and the network gamepad (test only), both on 127.0.0.1.
struct UdpGame : linkplay::Game {
    int cmd, pad;
    SOCKET s;
    std::mutex m;
    double start = now_ms();
    std::atomic<uint32_t> want{0};
    uint32_t sent = 0;
    std::thread sender;
    std::atomic<bool> stop{false};
    UdpGame(int c, int p) : cmd(c), pad(p) {
        s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP); // a client socket: it sends and reads replies
        DWORD to = 500;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char*)&to, sizeof to);
        sender = std::thread([this] { pad_loop(); });
    }
    ~UdpGame() {
        stop = true;
        sender.join();
        closesocket(s);
    }
    std::string ask(const std::string& q) {
        std::lock_guard<std::mutex> l(m);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons((u_short)cmd);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        sendto(s, q.data(), (int)q.size(), 0, (sockaddr*)&a, sizeof a);
        char buf[65536];
        const int r = recv(s, buf, sizeof buf - 1, 0);
        if (r <= 0) return "";
        buf[r] = 0;
        std::string out = buf;
        while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
        return out;
    }
    bool read(uint32_t address, uint32_t length, std::vector<uint8_t>* out) override {
        char q[64];
        snprintf(q, sizeof q, "READ_CORE_MEMORY %x %u", address, length);
        const std::string r = ask(q);
        out->clear();
        // "READ_CORE_MEMORY <addr> XX XX ..."
        const size_t p = r.find(' ', 17);
        if (r.rfind("READ_CORE_MEMORY", 0) != 0 || p == std::string::npos) return false;
        for (size_t i = p; i < r.size();) {
            while (i < r.size() && r[i] == ' ') i++;
            if (i + 2 > r.size()) break;
            out->push_back((uint8_t)strtoul(r.substr(i, 2).c_str(), nullptr, 16));
            i += 2;
        }
        return out->size() == length;
    }
    void hold(uint32_t b) override { want = b; }
    uint64_t frame() override { return (uint64_t)((now_ms() - start) * 59.7275 / 1000.0); }
    void packet(int id, int state) {
        struct {
            int port, device, index, id;
            uint16_t state, pad;
        } msg{0, 1, 0, id, (uint16_t)state, 0};
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons((u_short)pad);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        sendto(s, (char*)&msg, 20, 0, (sockaddr*)&a, sizeof a);
    }
    // The network gamepad takes one packet per frame: changes first, then held buttons again.
    void pad_loop() {
        const int ids[8] = {8 /*A*/, 0 /*B*/, 2 /*SELECT*/, 3 /*START*/, 7 /*RIGHT*/, 6 /*LEFT*/, 4 /*UP*/, 5 /*DOWN*/};
        int rr = 0;
        double next = now_ms();
        while (!stop) {
            const uint32_t w = want, diff = w ^ sent;
            if (diff) {
                for (int k = 0; k < 8; k++)
                    if (diff & (1u << k)) {
                        packet(ids[k], (w >> k) & 1);
                        sent ^= (1u << k);
                        break;
                    }
            } else if (w) {
                for (int n = 0; n < 8; n++) {
                    const int k = (rr++) % 8;
                    if (w & (1u << k)) {
                        packet(ids[k], 1);
                        break;
                    }
                }
            }
            next += 16.53; // a little faster than the game's 59.73 frames, so every frame gets one
            while (now_ms() < next) Sleep(1);
        }
    }
};

std::string win(const fs::path& p) { return platform::narrow(p.wstring()); }

// A RetroArch config of its own for one game: everything inside `dir`, all online features
// off, muted, the command interface and the network gamepad on the given ports, Gambatte as
// link client of the relay.
void write_config(const fs::path& dir, const fs::path& ra_dir, int cmd_port, int pad_port, int relay_port) {
    for (const char* d : {"saves", "states", "system", "screenshots", "logs", "cache", "config", "remaps", "playlists", "thumbnails", "cheats", "records"})
        fs::create_directories(dir / d);
    const std::string D = win(dir), R = win(ra_dir);
    const std::vector<std::pair<std::string, std::string>> cfg = {
        {"config_save_on_exit", "false"},
        {"libretro_directory", R + "\\cores"},
        {"libretro_info_path", R + "\\info"},
        {"assets_directory", R + "\\assets"},
        {"joypad_autoconfig_dir", R + "\\autoconfig"},
        {"savefile_directory", D + "\\saves"},
        {"savestate_directory", D + "\\states"},
        {"system_directory", D + "\\system"},
        {"screenshot_directory", D + "\\screenshots"},
        {"log_dir", D + "\\logs"},
        {"cache_directory", D + "\\cache"},
        {"rgui_config_directory", D + "\\config"},
        {"core_options_path", D + "\\config\\core-options.cfg"},
        {"global_core_options", "true"},
        {"input_remapping_directory", D + "\\remaps"},
        {"playlist_directory", D + "\\playlists"},
        {"thumbnails_directory", D + "\\thumbnails"},
        {"cheat_database_path", D + "\\cheats"},
        {"recording_output_directory", D + "\\records"},
        {"content_history_path", D + "\\playlists\\history.lpl"},
        {"content_favorites_path", D + "\\playlists\\favorites.lpl"},
        {"runtime_log_directory", D + "\\logs"},
        {"content_runtime_log", "false"},
        {"history_list_enable", "false"},
        {"game_specific_options", "false"},
        {"auto_overrides_enable", "false"},
        {"auto_remaps_enable", "false"},
        {"auto_shaders_enable", "false"},
        {"sort_savefiles_enable", "false"},
        {"sort_savefiles_by_content_enable", "false"},
        {"savefiles_in_content_dir", "false"},
        {"savestates_in_content_dir", "false"},
        {"savestate_auto_load", "false"},
        {"savestate_auto_save", "false"},
        {"log_to_file", "true"},
        {"log_to_file_timestamp", "false"},
        {"log_verbosity", "true"},
        {"frontend_log_level", "1"},
        {"libretro_log_level", "1"},
        {"audio_enable", "true"},
        {"audio_mute_enable", "true"},
        {"audio_volume", "-80.000000"},
        {"video_driver", "d3d11"},
        {"video_vsync", "true"},
        {"video_fullscreen", "false"},
        {"video_window_save_positions", "true"},
        {"video_window_custom_size_enable", "true"},
        {"video_windowed_position_width", "480"},
        {"video_windowed_position_height", "432"},
        {"video_font_enable", "false"},
        {"menu_enable_widgets", "false"},
        {"ui_menubar_enable", "false"},
        {"ui_companion_enable", "false"},
        {"pause_nonactive", "false"},
        {"menu_pause_libretro", "true"},
        {"quit_press_twice", "false"},
        {"confirm_quit", "false"},
        {"input_menu_toggle", "nul"},
        {"input_exit_emulator", "nul"},
        {"input_toggle_fullscreen", "nul"},
        {"input_menu_toggle_gamepad_combo", "0"},
        {"input_quit_gamepad_combo", "0"},
        {"input_driver", "dinput"},
        {"input_joypad_driver", "xinput"},
        // The command interface: what the app uses. It listens on every address.
        {"network_cmd_enable", "true"},
        {"network_cmd_port", std::to_string(cmd_port)},
        {"stdin_cmd_enable", "false"},
        // The network gamepad: only this check presses buttons with it.
        {"network_remote_enable", "true"},
        {"network_remote_enable_user_p1", "true"},
        {"network_remote_base_port", std::to_string(pad_port)},
        {"core_info_cache_enable", "false"},
        {"discord_allow", "false"},
        {"ai_service_enable", "false"},
        {"ai_service_url", ""},
        {"cloud_sync_enable", "false"},
        {"netplay_public_announce", "false"},
        {"netplay_use_mitm_server", "false"},
        {"netplay_mitm_server", ""},
        {"netplay_nat_traversal", "false"},
        {"menu_show_online_updater", "false"},
        {"menu_show_core_updater", "false"},
        {"menu_show_legacy_thumbnail_updater", "false"},
        {"quick_menu_show_download_thumbnails", "false"},
        {"settings_show_network", "false"},
        {"network_on_demand_thumbnails", "false"},
        {"core_updater_buildbot_cores_url", ""},
        {"core_updater_buildbot_assets_url", ""},
        {"wifi_enabled", "false"},
        {"menu_driver", "rgui"},
        {"cheevos_enable", "false"},
        {"cheevos_hardcore_mode_enable", "false"},
        {"check_firmware_before_loading", "false"},
        {"video_frame_delay", "0"},
        {"run_ahead_enabled", "false"},
        {"rewind_enable", "false"},
    };
    std::ofstream f(dir / "retroarch.cfg", std::ios::binary);
    for (const auto& [k, v] : cfg) f << k << " = \"" << v << "\"\r\n";
    // Gambatte: link client to 127.0.0.1 (the address is twelve digits, one option each).
    std::ofstream o(dir / "config" / "core-options.cfg", std::ios::binary);
    o << "gambatte_gb_link_mode = \"Network Client\"\r\n";
    o << "gambatte_gb_link_network_port = \"" << relay_port << "\"\r\n";
    o << "gambatte_show_gb_link_settings = \"enabled\"\r\n";
    o << "gambatte_gb_colorization = \"auto\"\r\n";
    const char* ip = "127000000001";
    for (int i = 0; i < 12; i++) o << "gambatte_gb_link_network_server_ip_" << (i + 1) << " = \"" << ip[i] << "\"\r\n";
}

struct Proc {
    PROCESS_INFORMATION pi{};
    bool started = false;
};

HANDLE g_job = NULL;
std::wstring g_desktop;

Proc launch(const fs::path& exe, const fs::path& cfg, const fs::path& core, const fs::path& rom) {
    Proc p;
    std::wstring cmd = L"\"" + exe.wstring() + L"\" --config \"" + cfg.wstring() + L"\" -L \"" + core.wstring() + L"\" \"" + rom.wstring() + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof si;
    if (!g_desktop.empty()) si.lpDesktop = g_desktop.data();
    if (!CreateProcessW(NULL, cmd.data(), NULL, NULL, FALSE, CREATE_SUSPENDED, NULL, exe.parent_path().wstring().c_str(), &si, &p.pi)) {
        say("cannot start %s: %s", win(exe).c_str(), platform::win_error(GetLastError()).c_str());
        return p;
    }
    AssignProcessToJobObject(g_job, p.pi.hProcess);
    ResumeThread(p.pi.hThread);
    p.started = true;
    return p;
}

fs::path find_rom(const fs::path& dir, const std::string& starts) {
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        const std::string n = win(e.path().filename());
        const std::string ext = win(e.path().extension());
        if (n.rfind(starts, 0) == 0 && (ext == ".zip" || ext == ".gb")) return e.path();
    }
    return {};
}

std::string rules_text(const std::vector<platform::FwRule>& rules) {
    std::string s;
    for (const auto& r : rules)
        s += "\n    \"" + r.name + "\" " + (r.inbound ? "in" : "out") + " " + (r.block ? "block" : "allow") + " " + r.protocol +
             (r.enabled ? "" : " (off)");
    return s.empty() ? " none" : s;
}

bool ask_yes(const char* q) {
    printf("%s [y/n] ", q);
    fflush(stdout);
    char line[64] = "";
    if (!fgets(line, sizeof line, stdin)) return false;
    return line[0] == 'y' || line[0] == 'Y';
}

int usage(const char* why) {
    fprintf(stderr,
            "%s\nusage: firewall-check --retroarch <...\\retroarch.exe> --helper <...\\pv-firewall.exe> --roms DIR --saves DIR --out DIR\n"
            "                      [--no-rule] [--hidden] [--no-ask] [--keep-rule | --remove-rule]\n",
            why);
    return 2;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    timeBeginPeriod(1);
    QueryPerformanceFrequency(&g_freq);
    QueryPerformanceCounter(&g_t0);
    Options o;
    for (int i = 1; i < argc; i++) {
        const std::wstring a = argv[i];
        const bool v = i + 1 < argc;
        if (a == L"--retroarch" && v) o.retroarch = argv[++i];
        else if (a == L"--helper" && v) o.helper = argv[++i];
        else if (a == L"--roms" && v) o.roms = argv[++i];
        else if (a == L"--saves" && v) o.saves = argv[++i];
        else if (a == L"--out" && v) o.out = argv[++i];
        else if (a == L"--no-rule") o.no_rule = true;
        else if (a == L"--hidden") o.hidden = true;
        else if (a == L"--no-ask") o.ask = false;
        else if (a == L"--keep-rule") o.rule_after = 1;
        else if (a == L"--remove-rule") o.rule_after = 2;
        else return usage(("unknown argument: " + platform::narrow(a)).c_str());
    }
    if (o.retroarch.empty() || o.roms.empty() || o.saves.empty() || o.out.empty() || (!o.no_rule && o.helper.empty()))
        return usage("--retroarch, --helper, --roms, --saves and --out are needed");
    std::error_code ec;
    o.retroarch = fs::absolute(o.retroarch).lexically_normal();
    fs::create_directories(o.out, ec);
    g_log = _wfopen((o.out / L"firewall-check.txt").c_str(), L"w");
    const std::string program = win(o.retroarch);
    const fs::path ra_dir = o.retroarch.parent_path();
    const fs::path core = ra_dir / "cores" / "gambatte_libretro.dll";
    const fs::path rom[2] = {find_rom(o.roms, "Pokemon - Red Version"), find_rom(o.roms, "Pokemon - Blue Version")};
    const fs::path save[2] = {o.saves / "red_viridian_pc_pokedex.sav", o.saves / "blue_viridian_pc_pokedex.sav"};
    say("firewall-check: %s", program.c_str());
    if (!fs::exists(o.retroarch) || !fs::exists(core)) return say("FAIL: %s or its Gambatte core is missing", program.c_str()), 1;
    for (int i = 0; i < 2; i++) {
        if (rom[i].empty()) return say("FAIL: no Red or Blue cartridge in %s", win(o.roms).c_str()), 1;
        if (!fs::exists(save[i])) return say("FAIL: %s is missing", win(save[i]).c_str()), 1;
    }

    std::map<std::string, std::string> result; // check -> "PASS ..." / "FAIL ..."
    std::vector<std::string> order;
    auto mark = [&](const std::string& check, bool pass, const std::string& note) {
        if (!result.count(check)) order.push_back(check);
        result[check] = std::string(pass ? "PASS" : "FAIL") + (note.empty() ? "" : "  " + note);
        say("%s %s%s", pass ? "PASS" : "FAIL", check.c_str(), note.empty() ? "" : ("  " + note).c_str());
    };

    // 1. The rule.
    std::vector<platform::FwRule> rules;
    platform::FwOutcome listed = platform::fw_list("", program, &rules);
    if (listed.result != platform::FwResult::Ok) return say("FAIL: cannot read the firewall rules: %s", listed.detail.c_str()), 1;
    std::vector<platform::FwRule> foreign;
    for (const auto& r : rules)
        if (r.name != app::kFirewallRuleName) foreign.push_back(r);
    say("rules naming this retroarch.exe before the check:%s", rules_text(rules).c_str());
    if (!o.no_rule) {
        if (!foreign.empty()) {
            say("FAIL: Windows was asked about this retroarch.exe before (its rules are listed above), so the check would prove nothing.");
            say("      Use a copy in a folder Windows has never seen, for example a fresh game runtime install.");
            return 1;
        }
        // The rule has one name: adding it here moves a rule the app made for another folder.
        std::vector<platform::FwRule> named;
        platform::fw_list(app::kFirewallRuleName, "", &named);
        for (const auto& r : named)
            if (!app::same_program_path(r.program, program)) {
                say("note: a \"%s\" rule exists for %s; this check replaces it (Fix on the app's Game runtime page puts it back).",
                    app::kFirewallRuleName, r.program.c_str());
                if (o.ask && !ask_yes("Go on?")) return say("stopped; nothing was changed"), 1;
                break;
            }
        say("adding the rule: Windows now asks for permission once (pv-firewall.exe, \"Poke Vault\")...");
        const fs::path report = o.out / "pv-firewall-add.txt";
        fs::remove(report, ec);
        const platform::ElevateOutcome e =
            platform::run_elevated(win(o.helper), app::helper_command_line(app::FwAction::Add, program, win(report)));
        const std::string helper_said = platform::read_text(report);
        if (!helper_said.empty()) say("pv-firewall.exe: %s", helper_said.c_str());
        if (e.result == platform::ElevateResult::Declined) return say("FAIL: the Windows prompt was declined; nothing was changed"), 1;
        if (e.result != platform::ElevateResult::Done || e.exit_code != 0)
            return say("FAIL: the rule was not added (%s, exit %lu)", e.detail.c_str(), e.exit_code), 1;
        listed = platform::fw_list("", program, &rules);
        const app::FwState s = app::evaluate_firewall(rules, program);
        mark("1 rule: one inbound block rule for this retroarch.exe", s == app::FwState::Ok, rules_text(rules));
        if (s != app::FwState::Ok) return 1;
    } else {
        say("rehearsal (--no-rule): no rule is added; the result says nothing about the firewall");
    }

    // 2. Two games, each with the command interface and the link client.
    WSADATA wd;
    WSAStartup(MAKEWORD(2, 2), &wd);
    g_job = CreateJobObjectW(NULL, NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{};
    li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(g_job, JobObjectExtendedLimitInformation, &li, sizeof li);
    HDESK desk = NULL;
    if (o.hidden) {
        desk = CreateDesktopW(L"pokevault-firewall-check", NULL, NULL, 0, GENERIC_ALL, NULL);
        if (desk) g_desktop = L"pokevault-firewall-check";
    }
    CableRelay relay;
    relay.now = now_ms;
    relay.log = [](const std::string& s) { say("%s", s.c_str()); };
    if (!relay.open()) return say("FAIL: the relay cannot listen on 127.0.0.1"), 1;
    std::thread relay_thread([&] { relay.run(); });

    int cmd[2], pad[2];
    Proc proc[2];
    for (int i = 0; i < 2; i++) {
        cmd[i] = free_udp_port();
        pad[i] = free_udp_port();
        while (pad[i] == cmd[i]) pad[i] = free_udp_port();
        const fs::path dir = o.out / (i == 0 ? "red" : "blue");
        fs::remove_all(dir, ec);
        write_config(dir, ra_dir, cmd[i], pad[i], relay.port);
        fs::copy_file(save[i], dir / "saves" / (rom[i].stem().wstring() + L".srm"), fs::copy_options::overwrite_existing, ec);
        say("game %d: %s, command port %d, gamepad port %d", i, win(rom[i].filename()).c_str(), cmd[i], pad[i]);
        proc[i] = launch(o.retroarch, dir / "retroarch.cfg", core, rom[i]);
    }
    mark("2 start: two RetroArch instances with the command interface on", proc[0].started && proc[1].started, "");

    // 3. The command interface over 127.0.0.1.
    UdpGame game0(cmd[0], pad[0]), game1(cmd[1], pad[1]);
    UdpGame* game[2] = {&game0, &game1};
    bool status_ok = proc[0].started && proc[1].started;
    for (int i = 0; i < 2 && status_ok; i++) {
        std::string reply;
        const double until = now_ms() + 30000;
        while (now_ms() < until && reply.rfind("GET_STATUS", 0) != 0) {
            reply = game[i]->ask("GET_STATUS");
            if (reply.rfind("GET_STATUS", 0) != 0) Sleep(300);
        }
        say("game %d GET_STATUS -> %s", i, reply.empty() ? "(no answer)" : reply.c_str());
        status_ok = status_ok && reply.rfind("GET_STATUS PLAYING", 0) == 0;
    }
    mark("3a command interface: GET_STATUS answered over 127.0.0.1", status_ok, "");
    bool memory_ok = status_ok;
    for (int i = 0; i < 2 && memory_ok; i++) {
        std::vector<uint8_t> bytes;
        memory_ok = game[i]->read(0xC000, 16, &bytes);
        say("game %d READ_CORE_MEMORY c000 16 -> %s", i, memory_ok ? "16 bytes" : "no answer");
    }
    mark("3b command interface: READ_CORE_MEMORY answered over 127.0.0.1", memory_ok, "");

    // 4. Both link clients reach the relay. Gambatte's first try fails while the core loads
    // (RetroArch starts Winsock only after it, with the command interface); it connects again
    // when the game first uses the link port, so this is decided after the walk below.
    // 5. The cable carries bytes: both games ask the receptionist, who needs the other game.
    bool link_ok = false;
    std::string link_note;
    if (status_ok && memory_ok) {
        say("walking both games to the Cable Club receptionist (about a minute)...");
        linkplay::Player red(game0, "pokered", 11), blue(game1, "pokeblue", 22);
        linkplay::Player* pl[2] = {&red, &blue};
        linkplay::Meeting meeting;
        std::atomic<int> done{0};
        std::string err[2];
        auto side = [&](int i) {
            auto& P = *pl[i];
            try {
                P.boot();
                P.walk_to_counter();
                meeting.meet(i, {}, 120, "the counter");
                if (i == 1) P.wait_frames(20);
                for (int tries = 1;; tries++) {
                    std::string said;
                    const bool ok = P.talk_at_counter(&said);
                    const auto theirs = meeting.meet(i, {(uint8_t)ok}, 120, "the receptionist's answer");
                    say("game %d: receptionist try %d -> %s %s", i, tries, ok ? "the rooms are offered" : "no link:", said.c_str());
                    if (ok && theirs[0]) break;
                    if (tries >= 3) throw std::runtime_error("the receptionist did not connect the games: " + said);
                    if (i == 1) P.wait_frames(30);
                }
                done++;
            } catch (const std::exception& e) {
                err[i] = e.what();
                meeting.cancel();
                say("game %d stopped: %s\n%s", i, e.what(), P.last_screen().c_str());
            }
        };
        std::thread t0(side, 0), t1(side, 1);
        t0.join();
        t1.join();
        link_ok = done == 2 && relay.bytes[0] > 0 && relay.bytes[1] > 0;
        link_note = std::to_string(relay.bytes[0].load()) + " and " + std::to_string(relay.bytes[1].load()) + " bytes, " +
                    std::to_string(relay.stand_ins.load()) + " stand-in answers" + (err[0].empty() && err[1].empty() ? "" : "; " + err[0] + " " + err[1]);
    }
    mark("4 link: both Gambatte clients connected to 127.0.0.1:" + std::to_string(relay.port), relay.accepted >= 2,
         std::to_string(relay.accepted.load()) + " connections");
    mark("5 link: the games talked over the cable", link_ok, status_ok && memory_ok ? link_note : "skipped: an earlier check failed");

    // Stop the games: only the two started here.
    for (int i = 0; i < 2; i++)
        if (proc[i].started) {
            TerminateProcess(proc[i].pi.hProcess, 0);
            WaitForSingleObject(proc[i].pi.hProcess, 5000);
            CloseHandle(proc[i].pi.hThread);
            CloseHandle(proc[i].pi.hProcess);
        }
    relay.stop = true;
    relay_thread.join();
    CloseHandle(g_job);
    if (desk) CloseDesktop(desk);

    // 6. Windows did not ask.
    if (!o.no_rule) {
        platform::fw_list("", program, &rules);
        std::vector<platform::FwRule> after;
        for (const auto& r : rules)
            if (r.name != app::kFirewallRuleName) after.push_back(r);
        bool asked = !after.empty();
        if (!asked && o.ask) asked = ask_yes("Did a Windows Security Alert (firewall) window appear during the check?");
        mark("6 no firewall prompt", !asked, after.empty() ? "" : "rules that appeared:" + rules_text(after));
    }

    bool pass = true;
    say("");
    say("RESULT for %s%s", program.c_str(), o.no_rule ? " (rehearsal without a rule)" : " (with the inbound block rule)");
    for (const auto& c : order) {
        say("  %s  %s", result[c].substr(0, 4).c_str(), c.c_str());
        pass = pass && result[c].rfind("PASS", 0) == 0;
    }
    say("%s", !pass        ? "FAIL: see the lines above and firewall-check.txt"
              : o.no_rule ? "PASS (rehearsal): everything works without a rule; this says nothing about the firewall"
                          : "PASS: loopback reaches retroarch.exe under the block rule");

    // The rule afterwards: kept (the app uses the same one for its own install) or removed.
    if (!o.no_rule) {
        bool remove = o.rule_after == 2;
        if (o.rule_after == 0) remove = ask_yes("Remove the rule again now (Windows asks for permission once more)?");
        if (remove) {
            const fs::path report = o.out / "pv-firewall-remove.txt";
            const platform::ElevateOutcome e = platform::run_elevated(win(o.helper), app::helper_command_line(app::FwAction::Remove, "", win(report)));
            say("rule removal: %s", e.result == platform::ElevateResult::Done && e.exit_code == 0 ? "removed"
                                     : e.result == platform::ElevateResult::Declined          ? "declined at the prompt; the rule stays"
                                                                                             : ("failed: " + e.detail).c_str());
        } else {
            say("the rule stays (\"%s\" in Windows Defender Firewall, Inbound Rules)", app::kFirewallRuleName);
        }
    }
    if (g_log) fclose(g_log);
    return pass ? 0 : 1;
}
