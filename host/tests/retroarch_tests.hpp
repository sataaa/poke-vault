// The game runtime session: the generated RetroArch config (against a golden file, only a
// protected command port, every written path inside the session folder, the window transparent
// and off the screen at the drawn screen's size, no hotkeys), the core options, the save's
// name, which way each game plays, and the first-frame test of a window picture.
// Included by test_main.cpp.
#pragma once

#include <set>

#ifdef _WIN32
#include <winsock2.h>
#endif

#include "app/LaunchPlan.hpp"
#include "app/LoopbackPort.hpp"
#include "app/RetroArchConfig.hpp"
#include "platform/RetroArchCommands.hpp"
#include "platform/FirstFrame.hpp"

namespace retroarch_tests {

using namespace pv;

inline app::RetroArchSession sample_session() {
    app::RetroArchSession s;
    s.runtime = "C:\\PV\\retroarch";
    s.dir = "C:\\PV\\data\\sessions\\pokered-1";
    s.core = "gambatte";
    s.width = 480;
    s.height = 432;
    s.spawn_x = 2048;
    s.spawn_y = 0;
    s.volume = 50;
    s.command_port = 53124;
    s.keys = {0x58, 0x5A, 0x08, 0x0D, 0x27, 0x25, 0x26, 0x28};
    return s;
}

inline std::string value_of(const app::Settings& s, const std::string& key) {
    for (const auto& [k, v] : s)
        if (k == key) return v;
    return "<missing>";
}

// Windows separators, whatever this test was built on.
inline std::string windows_slashes(std::string s) {
    std::replace(s.begin(), s.end(), '/', '\\');
    return s;
}

inline bool starts_with(const std::string& s, const std::string& prefix) { return s.rfind(prefix, 0) == 0; }

inline void run(const fs::path& golden_dir) {
    g_test = "retroarch config";
    const app::RetroArchSession s = sample_session();
    const app::Settings cfg = app::retroarch_settings(s);

    // The whole file, as it was reviewed.
    const fs::path golden = golden_dir / "retroarch-gambatte.cfg";
    const std::string text = windows_slashes(app::retroarch_cfg(s));
    std::ifstream in(golden, std::ios::binary);
    const std::string expected((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(!expected.empty());
    CHECK(text == expected);
    if (text != expected) {
        std::ofstream(fs::path(g_tmp_root) / "retroarch-gambatte.cfg", std::ios::binary) << text;
        printf("  the generated config differs from %s: see %s\n", golden.string().c_str(),
               (fs::path(g_tmp_root) / "retroarch-gambatte.cfg").string().c_str());
    }

    // Each key once.
    std::set<std::string> keys;
    for (const auto& [k, v] : cfg) CHECK(keys.insert(k).second);

    auto assigned = s;
    assigned.controller_index = 2;
    const auto assigned_cfg = app::retroarch_settings(assigned);
    CHECK(value_of(assigned_cfg, "input_joypad_driver") == "xinput");
    CHECK(value_of(assigned_cfg, "input_player1_joypad_index") == "2");
    // A game on a shared stage is given no button of the controller (the app sends it keys): no
    // profile, and every button and axis off. One that runs alone reads it itself.
    CHECK(value_of(assigned_cfg, "input_autodetect_enable") == "false");
    for (const char* b : {"a", "b", "x", "y", "l", "r", "l2", "r2", "l3", "r3", "select", "start", "up", "down", "left", "right"})
        for (const char* form : {"_btn", "_axis"}) CHECK(value_of(assigned_cfg, std::string("input_player1_") + b + form) == "nul");
    for (const char* core : {"mupen64plus_next", "melondsds"}) {
        auto alone = assigned;
        alone.core = core;
        CHECK(value_of(app::retroarch_settings(alone), "input_autodetect_enable") == "true");
        CHECK(value_of(app::retroarch_settings(alone), "input_player1_a_btn") == "<missing>");
    }
    assigned.controller_index = -1;
    CHECK(value_of(app::retroarch_settings(assigned), "input_joypad_driver") == "null");

    CHECK(value_of(cfg, "network_cmd_enable") == "true");
    CHECK(value_of(cfg, "network_cmd_port") == "53124");
    CHECK(value_of(cfg, "network_remote_base_port") == "<missing>");
    auto local = s;
    local.command_port = 0;
    local.test_pad_port = 53125;
    local.muted = true;
    const auto offline = app::retroarch_settings(local);
    CHECK(value_of(offline, "network_cmd_enable") == "false");
    CHECK(value_of(offline, "network_cmd_port") == "<missing>");
    CHECK(value_of(offline, "network_remote_enable") == "false");
    local.command_port = s.command_port;
    const auto test = app::retroarch_settings(local);
    CHECK(value_of(test, "network_remote_enable") == "true");
    CHECK(value_of(test, "network_remote_enable_user_p1") == "true");
    CHECK(value_of(test, "network_remote_base_port") == "53125");
    CHECK(value_of(test, "cheevos_enable") == "false");
    CHECK(value_of(test, "audio_mute_enable") == "true");
    local.test_pad_port = local.command_port;
    CHECK(value_of(app::retroarch_settings(local), "network_remote_enable") == "false");
    local.test_pad_port = 53125;
    local.muted = false;
    CHECK(value_of(app::retroarch_settings(local), "network_remote_enable") == "false");

    // No other listener, no online features, nothing kept.
    for (const std::string& k : app::online_keys()) {
        const std::string v = value_of(cfg, k);
        CHECK(v == "false");
        if (v != "false") printf("  %s = %s\n", k.c_str(), v.c_str());
    }
    for (const char* url : {"ai_service_url", "netplay_mitm_server", "core_updater_buildbot_cores_url", "core_updater_buildbot_assets_url"})
        CHECK(value_of(cfg, url).empty());

    // Every path: read from the install, or written into the session folder.
    const std::string rt = windows_slashes(pv::platform::path_utf8(s.runtime)) + "\\";
    const std::string dir = windows_slashes(pv::platform::path_utf8(s.dir));
    const std::set<std::string> read_only = {"libretro_directory", "libretro_info_path", "assets_directory", "joypad_autoconfig_dir",
                                             "audio_filter_dir", "video_filter_dir", "overlay_directory", "osk_overlay_directory"};
    int paths = 0;
    for (const auto& [k, v0] : cfg) {
        const std::string v = windows_slashes(v0);
        if (v.find(":\\") == std::string::npos) continue;
        paths++;
        if (read_only.count(k)) {
            CHECK(starts_with(v, rt));
        } else {
            CHECK(v == dir || starts_with(v, dir + "\\"));
            if (!(v == dir || starts_with(v, dir + "\\"))) printf("  %s = %s is outside the session folder\n", k.c_str(), v.c_str());
        }
    }
    CHECK(paths >= 30);
    for (const char* k : {"savefile_directory", "savestate_directory", "system_directory", "screenshot_directory", "log_dir",
                          "cache_directory", "core_options_path", "playlist_directory", "content_history_path",
                          "input_remapping_directory", "thumbnails_directory", "runtime_log_directory"})
        CHECK(starts_with(windows_slashes(value_of(cfg, k)), dir + "\\"));

    // The window: no border or menu bar, transparent, beyond the screens, as big as the drawn screen.
    CHECK(value_of(cfg, "video_window_opacity") == "0");
    CHECK(value_of(cfg, "video_window_show_decorations") == "false");
    CHECK(value_of(cfg, "ui_menubar_enable") == "false");
    CHECK(value_of(cfg, "video_window_save_positions") == "true");
    CHECK(value_of(cfg, "video_windowed_position_x") == "2048");
    CHECK(value_of(cfg, "video_windowed_position_y") == "0");
    CHECK(value_of(cfg, "video_windowed_position_width") == "480");
    CHECK(value_of(cfg, "video_windowed_position_height") == "432");
    CHECK(value_of(cfg, "video_fullscreen") == "false");
    CHECK(value_of(cfg, "input_driver") == "raw");
    CHECK(value_of(cfg, "video_driver") == "d3d11");
    CHECK(value_of(cfg, "pause_nonactive") == "false");
    // RetroAchievements' hardcore rules: no frame delay, swap interval 1, no black frames, no slow motion.
    CHECK(value_of(cfg, "video_frame_delay") == "0");
    CHECK(value_of(cfg, "video_swap_interval") == "1");
    CHECK(value_of(cfg, "video_black_frame_insertion") == "0");
    CHECK(value_of(cfg, "slowmotion_ratio") == "1.000000");
    // Fast-forward's speed comes from the session (1 when none is set); the app turns it on and off.
    CHECK(value_of(cfg, "fastforward_ratio") == "1.000000");
    {
        app::RetroArchSession fast = s;
        fast.fast_ratio = 4;
        CHECK(value_of(app::retroarch_settings(fast), "fastforward_ratio") == "4.000000");
        CHECK(app::config_value(app::retroarch_cfg_before_start(fast), "fastforward_ratio") == "4.000000");
        // A Game Boy game with its relay port keeps the speed: a cable turns fast-forward off first.
        fast.link_port = 56400;
        CHECK(value_of(app::retroarch_settings(fast), "fastforward_ratio") == "4.000000");
        fast.fast_ratio = 8;
        CHECK(value_of(app::retroarch_settings(fast), "fastforward_ratio") == "8.000000");
        // Out of range: none.
        for (int bad : {0, -2, 9, 100}) {
            fast.fast_ratio = bad;
            CHECK(value_of(app::retroarch_settings(fast), "fastforward_ratio") == "1.000000");
        }
        // Linked for its whole run (the link core): never fast.
        app::RetroArchSession linked = s;
        linked.core = app::kLinkCore;
        linked.fast_ratio = 6;
        CHECK(app::session_fast_ratio(linked) == 1);
        CHECK(value_of(app::retroarch_settings(linked), "fastforward_ratio") == "1.000000");
        // A Nintendo 64 game reading a Transfer Pak cartridge: as fast as without one.
        app::RetroArchSession n64 = s;
        n64.core = "mupen64plus_next";
        n64.fast_ratio = 3;
        CHECK(app::session_fast_ratio(n64) == 3);
        n64.transfer_pak = true;
        CHECK(app::session_fast_ratio(n64) == 3);
        CHECK(value_of(app::retroarch_settings(n64), "fastforward_ratio") == "3.000000");
        // Its controller's right trigger is the app's: a button and an axis no pad has.
        CHECK(value_of(app::retroarch_settings(n64), "input_player1_r2_btn") == "15");
        CHECK(value_of(app::retroarch_settings(n64), "input_player1_r2_axis") == "+9");
    }
    app::RetroArchSession neg = s;
    neg.spawn_x = -5;
    CHECK(value_of(app::retroarch_settings(neg), "video_windowed_position_x") == "0"); // RetroArch reads it unsigned

    // No hotkeys: no menu, no quit, no states; F1-F4 and Esc are never bound.
    for (const char* k : {"input_menu_toggle", "input_exit_emulator", "input_load_state", "input_save_state", "input_toggle_fast_forward",
                          "input_hold_fast_forward", "input_rewind", "input_reset", "input_pause_toggle", "input_screenshot"})
        CHECK(value_of(cfg, k) == "nul");
    for (const char* k : {"input_menu_toggle_btn", "input_menu_toggle_axis", "input_menu_toggle_mbtn", "input_exit_emulator_btn",
                          "input_save_state_btn", "input_load_state_axis", "input_reset_btn"})
        CHECK(value_of(cfg, k) == "nul");
    CHECK(value_of(cfg, "input_menu_toggle_gamepad_combo") == "0");
    CHECK(value_of(cfg, "input_quit_gamepad_combo") == "0");
    for (const auto& [k, v] : cfg)
        if (starts_with(k, "input_")) CHECK(v != "f1" && v != "f2" && v != "f3" && v != "f4" && v != "escape");
    // ...not even when Game Boy buttons are forced onto them behind the Settings validator's back.
    app::RetroArchSession forced = s;
    const int host_keys[] = {0x70, 0x71, 0x72, 0x73, 0x1B};
    for (size_t b = 0; b < forced.keys.size(); b++) forced.keys[b] = host_keys[b % 5];
    for (const auto& [k, v] : app::retroarch_settings(forced))
        if (starts_with(k, "input_")) CHECK(v != "f1" && v != "f2" && v != "f3" && v != "f4" && v != "escape");

    // The player's keys.
    CHECK(value_of(cfg, "input_player1_a") == "x");
    CHECK(value_of(cfg, "input_player1_b") == "z");
    CHECK(value_of(cfg, "input_player1_select") == "backspace");
    CHECK(value_of(cfg, "input_player1_start") == "enter");
    CHECK(value_of(cfg, "input_player1_up") == "up");
    CHECK(app::retroarch_key_name(0x70) == "nul"); // F1: the host's
    CHECK(app::retroarch_key_name(0x1B) == "nul"); // Esc: the host's
    CHECK(app::retroarch_key_name('7') == "num7");
    CHECK(app::retroarch_key_name(0x74) == "f5");
    CHECK(app::retroarch_key_name(0xA1) == "rshift");
    app::RetroArchSession unbound = s;
    unbound.keys[2] = 0;
    CHECK(value_of(app::retroarch_settings(unbound), "input_player1_select") == "nul");

    // Audio always on (it paces the game); its level from Settings.
    CHECK(value_of(cfg, "audio_enable") == "true");
    CHECK(value_of(cfg, "audio_mute_enable") == "false");
    CHECK(app::audio_volume_db(100) == "0.000000");
    CHECK(app::audio_volume_db(0) == "-80.000000");
    CHECK(app::audio_volume_db(50) == "-6.020600");
    CHECK(app::audio_volume_db(150) == "0.000000");
    app::RetroArchSession muted = s;
    muted.muted = true;
    CHECK(value_of(app::retroarch_settings(muted), "audio_mute_enable") == "true");
    CHECK(value_of(app::retroarch_settings(muted), "audio_enable") == "true");
    muted.muted = false;
    muted.volume = 0;
    CHECK(value_of(app::retroarch_settings(muted), "audio_mute_enable") == "true");

    g_test = "retroarch core options";
    const app::Settings co = app::core_option_settings(s);
    CHECK(value_of(co, "gambatte_gb_colorization") == "auto");
    CHECK(value_of(co, "gambatte_gb_link_mode") == "Not Connected");
    CHECK(value_of(co, "gambatte_gb_link_network_port") == "<missing>");
    {
        app::RetroArchSession linked = s;
        linked.link_port = 56407;
        linked.core_options = {{"gambatte_gb_link_mode", "Network Server"}}; // an entry cannot make it a server
        const app::Settings lo = app::core_option_settings(linked);
        CHECK(value_of(lo, "gambatte_gb_link_mode") == "Network Client");
        CHECK(value_of(lo, "gambatte_gb_link_network_port") == "56407");
        std::string ip;
        for (int i = 1; i <= 12; i++) ip += value_of(lo, "gambatte_gb_link_network_server_ip_" + std::to_string(i));
        CHECK(ip == "127000000001");
        app::RetroArchSession n64 = linked;
        n64.core = "mupen64plus_next";
        n64.core_options.clear();
        const app::Settings no = app::core_option_settings(n64);
        CHECK(value_of(no, "gambatte_gb_link_mode") == "<missing>"); // no cable on a Nintendo 64
        CHECK(value_of(no, "mupen64plus-rdp-plugin") == "parallel");
        CHECK(value_of(no, "mupen64plus-rsp-plugin") == "parallel");
        CHECK(value_of(no, "mupen64plus-cpucore") == "dynamic_recompiler");
        CHECK(value_of(no, "mupen64plus-parallel-rdp-upscaling") == "1x");
        CHECK(value_of(no, "mupen64plus-parallel-rdp-deinterlace-method") == "Weave"); // steady 480i
        CHECK(value_of(no, "mupen64plus-pak1") == "none"); // no cartridge picked
        n64.transfer_pak = true;
        n64.core_options = {{"mupen64plus-pak2", "transfer"}, {"mupen64plus-pak1", "memory"}}; // an entry cannot change it
        const app::Settings np = app::core_option_settings(n64);
        CHECK(value_of(np, "mupen64plus-pak1") == "transfer");
        for (const char* k : {"mupen64plus-pak2", "mupen64plus-pak3", "mupen64plus-pak4"}) CHECK(value_of(np, k) == "none");
        const app::Settings nc = app::retroarch_settings(n64);
        CHECK(value_of(nc, "video_driver") == "vulkan");
        // The player's keys: A, B, Start, D-pad; Select is Z; the fixed keys of the stick, L/R and C.
        app::RetroArchSession keys = n64;
        keys.keys = {'X', 'Z', 0x08, 0x0D, 0x27, 0x25, 0x26, 0x28};
        const app::Settings nk = app::retroarch_settings(keys);
        CHECK(value_of(nk, "input_player1_b") == "x");
        CHECK(value_of(nk, "input_player1_y") == "z");
        CHECK(value_of(nk, "input_player1_l2") == "backspace");
        CHECK(value_of(nk, "input_player1_start") == "enter");
        CHECK(value_of(nk, "input_player1_up") == "up");
        CHECK(value_of(nk, "input_player1_l_y_minus") == "w");
        CHECK(value_of(nk, "input_player1_l_x_plus") == "d");
        CHECK(value_of(nk, "input_player1_l") == "q" && value_of(nk, "input_player1_r") == "e");
        CHECK(value_of(nk, "input_player1_r_x_minus") == "j" && value_of(nk, "input_player1_r_y_plus") == "k");
        CHECK(value_of(nk, "input_player1_a") == "nul" && value_of(nk, "input_player1_r2") == "nul");
        keys.keys[0] = 'W'; // the player's A on W: the stick's up gives way
        CHECK(value_of(app::retroarch_settings(keys), "input_player1_l_y_minus") == "nul");
        CHECK(value_of(app::retroarch_settings(keys), "input_player1_b") == "w");
    }
    app::RetroArchSession own = s;
    own.core_options = {{"gambatte_gb_colorization", "internal"}, {"gambatte_mix_frames", "disabled"}};
    const app::Settings co2 = app::core_option_settings(own);
    CHECK(value_of(co2, "gambatte_gb_colorization") == "internal");
    CHECK(value_of(co2, "gambatte_mix_frames") == "disabled");
    CHECK(app::core_options_cfg(s).find("gambatte_gb_colorization = \"auto\"\r\n") != std::string::npos);
    // mGBA: no BIOS looked for (none is shipped), no Game Boy Player; L and R on A and S unless taken.
    app::RetroArchSession gba = s;
    gba.core = "mgba";
    const app::Settings go = app::core_option_settings(gba);
    CHECK(value_of(go, "mgba_use_bios") == "OFF" && value_of(go, "mgba_skip_bios") == "OFF");
    CHECK(value_of(go, "mgba_force_gbp") == "OFF");
    CHECK(app::is_gba_core("mgba") && !app::is_gba_core("gambatte") && !app::is_n64_core("mgba"));
    {
        const app::Settings gc = app::retroarch_settings(gba);
        CHECK(value_of(gc, "input_player1_l") == "a" && value_of(gc, "input_player1_r") == "s");
        CHECK(value_of(gc, "input_player1_x") == "nul" && value_of(gc, "input_player1_l2") == "nul");
        CHECK(value_of(gc, "video_driver") == "d3d11");
        std::set<std::string> once;
        for (const auto& [k, v] : gc) CHECK(once.insert(k).second);
        app::RetroArchSession taken = gba;
        taken.keys[0] = 'S'; // the player's A on S: R moves to the next free key, E
        CHECK(value_of(app::retroarch_settings(taken), "input_player1_r") == "e");
        CHECK(value_of(app::retroarch_settings(taken), "input_player1_l") == "a");
        taken.keys[1] = 'A';
        taken.keys[2] = 'Q'; // A and Q taken too: L on W
        CHECK(value_of(app::retroarch_settings(taken), "input_player1_l") == "w");
        // The Game Boy keeps L and R unbound.
        CHECK(value_of(app::retroarch_settings(s), "input_player1_l") == "nul");
        // Hardcore: nothing in mGBA's session breaks it.
        app::Settings all = gc;
        all.insert(all.end(), go.begin(), go.end());
        CHECK(app::hardcore_conflicts(all).empty());
    }
    // Red and Blue on mGBA as a Super Game Boy: the model and its border, no BIOS, no GBA buttons,
    // no link options; nothing in it breaks hardcore.
    {
        app::RetroArchSession sgb = s;
        sgb.core = "mgba";
        sgb.super_game_boy = true;
        CHECK(!app::gba_session(sgb) && app::gba_session(gba) && !app::gba_session(s));
        const app::Settings so = app::core_option_settings(sgb);
        CHECK(value_of(so, "mgba_gb_model") == "Super Game Boy");
        CHECK(value_of(so, "mgba_sgb_borders") == "ON");
        // The border hidden in Settings: the same colours, no border (the 160x144 picture).
        app::RetroArchSession bare = sgb;
        bare.sgb_border = false;
        const app::Settings bo = app::core_option_settings(bare);
        CHECK(value_of(bo, "mgba_sgb_borders") == "OFF" && value_of(bo, "mgba_gb_model") == "Super Game Boy");
        // Gambatte (Red and Blue on the cable) has no border of its own: nothing changes there.
        app::RetroArchSession gb_bare = s;
        gb_bare.sgb_border = false;
        CHECK(app::core_option_settings(gb_bare) == app::core_option_settings(s));
        CHECK(value_of(so, "mgba_use_bios") == "OFF" && value_of(so, "mgba_skip_bios") == "OFF");
        CHECK(value_of(so, "mgba_force_gbp") == "<missing>");
        for (const auto& [k, v] : so) CHECK(k.rfind("gambatte_", 0) != 0);
        sgb.link_port = 56401; // never a link option on mGBA
        for (const auto& [k, v] : app::core_option_settings(sgb)) CHECK(k.find("link") == std::string::npos);
        const app::Settings sc = app::retroarch_settings(sgb);
        CHECK(value_of(sc, "input_player1_l") == "nul" && value_of(sc, "input_player1_r") == "nul");
        CHECK(value_of(sc, "input_player1_a") == value_of(app::retroarch_settings(s), "input_player1_a"));
        CHECK(value_of(sc, "video_driver") == "d3d11");
        std::set<std::string> once;
        for (const auto& [k, v] : sc) CHECK(once.insert(k).second);
        app::Settings all = sc;
        all.insert(all.end(), so.begin(), so.end());
        CHECK(app::hardcore_conflicts(all).empty());
        // Each start is from the cartridge's save, never a save state.
        CHECK(value_of(sc, "savestate_auto_load") == "false" && value_of(sc, "savestate_auto_save") == "false");
        // The flag on a Gambatte session changes nothing (the golden configs hold).
        {
            app::RetroArchSession flagged = s;
            flagged.super_game_boy = true;
            CHECK(app::retroarch_settings(flagged) == app::retroarch_settings(s));
            CHECK(app::core_option_settings(flagged) == app::core_option_settings(s));
        }
        // A Game Boy Advance game never gets the Super Game Boy model.
        CHECK(value_of(go, "mgba_gb_model") == "<missing>" && value_of(go, "mgba_sgb_borders") == "<missing>");
        // Gambatte keeps the Game Boy Color colours.
        CHECK(value_of(app::core_option_settings(s), "gambatte_gb_colorization") == "auto");
    }
    app::RetroArchSession other = s;
    other.core = "sameboy";
    CHECK(app::core_option_settings(other).empty());
    CHECK(value_of(app::retroarch_settings(s), "video_driver") == "d3d11");

    g_test = "retroarch session files";
    const fs::path d = s.dir;
    CHECK(app::session_save_file(d, "D:/roms/Pokemon - Red Version (USA, Europe).zip").filename().string() ==
          "Pokemon - Red Version (USA, Europe).srm");
    CHECK(app::session_save_file(d, "red.gb").filename().string() == "red.srm");
    // A zipped ROM: the save is named after the file inside the zip.
    CHECK(app::session_save_file(d, app::save_content_name("D:/roms/outer.zip", "folder/Pokemon Red.gb")).filename().string() ==
          "Pokemon Red.srm");
    CHECK(app::save_content_name("D:/roms/red.gb", "").filename().string() == "red.gb");
    CHECK(app::session_save_file(d, "red.gb").parent_path().filename().string() == "saves");
    CHECK(app::session_config_file(d).filename().string() == "retroarch.cfg");
    const auto subs = app::session_subfolders();
    for (const char* sub : {"saves", "states", "system", "logs", "config", "playlists"})
        CHECK(std::find(subs.begin(), subs.end(), sub) != subs.end());

    g_test = "play route";
    using app::PlayRoute;
    CHECK(app::play_route("gb", "gambatte", true, true) == PlayRoute::Runtime);
    CHECK(app::play_route("gb", "gambatte", false, true) == PlayRoute::None); // no session layout for its save
    CHECK(app::play_route("gb", "gambatte", true, false) == PlayRoute::None); // no ROM in the folder
    CHECK(app::play_route("n64", "mupen64plus_next", false, true) == PlayRoute::None);
    CHECK(app::play_route("gb", "mgba", true, true) == PlayRoute::None);
    for (const char* game : {"pokered", "pokeblue", "pokeyellow", "pokegold", "pokesilver", "pokecrystal"}) {
        CHECK(app::has_session_layout(game));
        CHECK(app::play_route("gb", "gambatte", app::has_session_layout(game), true) == PlayRoute::Runtime);
    }
    // Both Stadiums play in the game runtime.
    CHECK(app::has_session_layout("pokestadium") && app::has_session_layout("pokestadium2"));
    CHECK(app::play_route("n64", "mupen64plus_next", true, true) == PlayRoute::Runtime);
    CHECK(app::play_route("n64", "mupen64plus_next", true, false) == PlayRoute::None);
    CHECK(!app::has_session_layout("other"));
    // The Game Boy Advance games play on mGBA, and only there.
    for (const char* game : {"pokeruby", "pokesapphire", "pokeemerald", "pokefirered", "pokeleafgreen"}) {
        CHECK(app::has_session_layout(game));
        CHECK(app::play_route("gba", "mgba", app::has_session_layout(game), true) == PlayRoute::Runtime);
        CHECK(app::play_route("gba", "mgba", app::has_session_layout(game), false) == PlayRoute::None);
        CHECK(app::play_route("gba", "gambatte", true, true) == PlayRoute::None);
    }

    g_test = "super game boy core choice";
    {
        app::CatalogGame red;
        red.id = "pokered";
        red.platform = "gb";
        red.core = "gambatte";
        red.super_game_boy = true;
        app::CatalogGame blue = red;
        blue.id = "pokeblue";
        for (const app::CatalogGame& g : {red, blue}) {
            const app::CoreChoice alone = app::core_for_start(g, false, true);
            CHECK(alone.core == "mgba" && alone.super_game_boy);
            const app::CoreChoice linked = app::core_for_start(g, true, true);
            CHECK(linked.core == "gambatte" && !linked.super_game_boy);
        }
        // Never Yellow or Gen 2, even if a catalogue said so.
        for (const char* id : {"pokeyellow", "pokegold", "pokesilver", "pokecrystal"}) {
            app::CatalogGame g = red;
            g.id = id;
            CHECK(!app::super_game_boy_game(id));
            CHECK(app::core_for_start(g, false, true).core == "gambatte" && !app::core_for_start(g, false, true).super_game_boy);
        }
        CHECK(app::super_game_boy_game("pokered") && app::super_game_boy_game("pokeblue"));
        // Started connected on Gambatte: only for the cable when it would otherwise be a Super Game Boy,
        // so an unplug offers both games the way back.
        CHECK(app::on_gambatte_for_cable(red, true, true) && app::on_gambatte_for_cable(blue, true, true));
        CHECK(!app::on_gambatte_for_cable(red, false, true));  // started alone: a Super Game Boy already
        CHECK(!app::on_gambatte_for_cable(red, true, false));  // no mGBA (or a check asked for Gambatte): Gambatte anyway
        for (const char* id : {"pokeyellow", "pokegold", "pokesilver", "pokecrystal"}) {
            app::CatalogGame g = red;
            g.id = id;
            CHECK(!app::on_gambatte_for_cable(g, true, true));
        }
        app::CatalogGame plain = red; // the catalogue entry without the flag
        plain.super_game_boy = false;
        CHECK(app::core_for_start(plain, false, true).core == "gambatte");
        app::CatalogGame ruby;
        ruby.id = "pokeruby";
        ruby.platform = "gba";
        ruby.core = "mgba";
        CHECK(app::core_for_start(ruby, false, true).core == "mgba" && !app::core_for_start(ruby, false, true).super_game_boy);
        app::CatalogGame stadium;
        stadium.id = "pokestadium";
        stadium.platform = "n64";
        stadium.core = "mupen64plus_next";
        CHECK(app::core_for_start(stadium, true, true).core == "mupen64plus_next");
        // Started again on the other core only after a clean turn off.
        using app::SessionEnd;
        CHECK(app::restart_allowed(SessionEnd::TurnedOff, ""));
        CHECK(!app::restart_allowed(SessionEnd::TurnedOff, "disk full"));
        CHECK(!app::restart_allowed(SessionEnd::ForcedOff, ""));
        CHECK(!app::restart_allowed(SessionEnd::Crashed, ""));
        CHECK(!app::restart_allowed(SessionEnd::BootFailed, ""));
        CHECK(app::turn_off_end(true, true) == SessionEnd::ForcedOff); // a failed store: no restart
        CHECK(!app::restart_allowed(app::turn_off_end(true, true), ""));
        // A runtime without mGBA (or a check that asks for Gambatte): Red and Blue alone on Gambatte.
        CHECK(app::core_for_start(red, false, false).core == "gambatte" && !app::core_for_start(red, false, false).super_game_boy);
        CHECK(app::core_for_start(ruby, false, false).core == "mgba");
        // The catalogue's flag is off unless the entry sets it.
        CHECK(!app::CatalogGame{}.super_game_boy);

        // Whether the ended session starts again: only a clean turn off, its unlocks taken first,
        // and never while the app closes or after the player turned it off.
        using app::RelaunchStep;
        CHECK(app::relaunch_step(SessionEnd::TurnedOff, "", true, false, false) == RelaunchStep::Start);
        CHECK(app::relaunch_step(SessionEnd::TurnedOff, "", false, false, false) == RelaunchStep::Wait);
        CHECK(app::relaunch_step(SessionEnd::TurnedOff, "disk full", true, false, false) == RelaunchStep::End);
        CHECK(app::relaunch_step(SessionEnd::ForcedOff, "", true, false, false) == RelaunchStep::End);
        CHECK(app::relaunch_step(SessionEnd::Crashed, "", false, false, false) == RelaunchStep::End);
        CHECK(app::relaunch_step(SessionEnd::TurnedOff, "", true, true, false) == RelaunchStep::End);
        CHECK(app::relaunch_step(SessionEnd::TurnedOff, "", true, false, true) == RelaunchStep::End);

        // A link port only for a game with the Game Boy cable on Gambatte (the session opens it when
        // it has a relay).
        {
            const auto shipped = app::parse_games_json(platform::read_text(games_json_path), nullptr);
            auto port = [&](const char* id, bool cable, bool sgb_allowed) {
                app::LaunchSettings set;
                set.sgb_allowed = sgb_allowed;
                for (const app::CatalogGame& g : shipped)
                    if (g.id == id) return app::plan_launch(g, app::launch_request(cable, false, app::NetplayRole::None), set).link_port;
                return false;
            };
            CHECK(port("pokered", false, false) && port("pokered", true, true));
            CHECK(!port("pokered", false, true)); // a Super Game Boy has none
            CHECK(!port("pokeruby", false, true) && !port("pokestadium", false, true));
            CHECK(port("pokegold", false, true));
        }
    }

    g_test = "super game boy and the cable";
    {
        auto side = [](uint64_t game, const char* id, bool sgb) {
            app::CableSide c;
            c.game = game;
            c.id = id;
            c.live = true;
            c.super_game_boy = sgb;
            c.has_port = !sgb;
            c.cable_possible = sgb;
            return c;
        };
        const app::CableSide red = side(1, "pokered", true), blue = side(2, "pokeblue", true);
        const app::CableSide yellow = side(3, "pokeyellow", false), blue_gb = side(4, "pokeblue", false);
        // Who may take a cable.
        CHECK(app::can_take_cable(red) && app::can_take_cable(yellow));
        app::CableSide c = red;
        c.cable_possible = false; // no verified block rule: no port possible
        CHECK(!app::can_take_cable(c));
        c = yellow;
        c.has_port = false; // still booting
        CHECK(!app::can_take_cable(c));
        c = yellow;
        c.has_cable = true;
        CHECK(!app::can_take_cable(c));
        c = yellow;
        c.live = false; // turning off or restarting
        CHECK(!app::can_take_cable(c));
        CHECK(!app::can_take_cable(side(5, "pokeruby", false)));
        // Only the games on mGBA restart; Yellow never; two on Gambatte plug at once.
        app::RelinkPlan p = app::plan_relink(red, blue);
        CHECK(!p.refused && !p.plug_now && p.restart == std::vector<uint64_t>({1, 2}));
        p = app::plan_relink(red, yellow);
        CHECK(!p.refused && p.restart == std::vector<uint64_t>({1}));
        p = app::plan_relink(yellow, blue_gb);
        CHECK(!p.refused && p.plug_now && p.restart.empty());
        p = app::plan_relink(red, red);
        CHECK(p.refused && p.restart.empty());
        p = app::plan_relink(red, c); // Yellow not live: nothing restarts
        CHECK(p.refused && p.restart.empty());
        app::CableSide odd = yellow;
        odd.super_game_boy = true; // a Yellow on mGBA cannot happen; it would never be restarted
        odd.cable_possible = true;
        CHECK(app::plan_relink(blue_gb, odd).restart.empty());
        // A cart started connected: the dialog first when the partner is on mGBA, else at once.
        CHECK(app::start_connected_asks_first(red) && !app::start_connected_asks_first(yellow));
        // The offer back after an unplug.
        CHECK(app::sgb_offer_eligible(true, true, false, false, false));
        CHECK(!app::sgb_offer_eligible(false, true, false, false, false));
        CHECK(!app::sgb_offer_eligible(true, false, false, false, false));
        CHECK(!app::sgb_offer_eligible(true, true, true, false, false));
        CHECK(!app::sgb_offer_eligible(true, true, false, true, false));
        CHECK(!app::sgb_offer_eligible(true, true, false, false, true));

        // The drawn screens: whole multiples of each picture.
        CHECK(app::handheld_screen_rect(0, 0, 3, app::ScreenShape::GameBoy).w == 480);
        CHECK(app::handheld_screen_rect(0, 0, 2, app::ScreenShape::SuperGameBoy).w == 512);
        CHECK(app::handheld_screen_rect(0, 0, 1, app::ScreenShape::GameBoyAdvance).h == 160);
        CHECK(!app::restart_allowed(app::turn_off_end(false, false), ""));
    }

    g_test = "command ports";
    app::LoopbackPort first, second;
    CHECK(first.claim([] { return uint16_t(53124); }));
    int tries = 0;
    CHECK(second.claim([&] { return uint16_t(53124 + tries++); }));
    CHECK(tries == 2 && second.get() == 53125);
    {
        app::LoopbackPort busy, another;
        CHECK(!busy.claim([] { return uint16_t(53124); }));
        CHECK(!busy.get());
        CHECK(another.claim([] { return uint16_t(53126); }));
    }
    app::LoopbackPort released;
    CHECK(released.claim([] { return uint16_t(53126); }));
#ifdef _WIN32
    platform::RetroArchCommands player, achievements, harness;
    CHECK(player.open());
    CHECK(player.port() && !player.pad_port());
    CHECK(!player.button(8, true) && !player.write(0xc000, {1}));
    const SOCKET owner = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    CHECK(owner != INVALID_SOCKET);
    if (owner != INVALID_SOCKET) {
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        address.sin_port = htons(player.port());
        CHECK(bind(owner, (const sockaddr*)&address, sizeof address) == 0);
        CHECK(player.owned_by(GetCurrentProcessId()));
        CHECK(!player.owned_by(GetCurrentProcessId() + 1));
        closesocket(owner);
    }
    CHECK(achievements.open(true, true));
    CHECK(achievements.port() && !achievements.pad_port());
    CHECK(!achievements.button(8, true));
    CHECK(!achievements.write(0xc000, {1}));
    CHECK(!achievements.screenshot());
    CHECK(harness.open(true, false));
    CHECK(harness.pad_port() && harness.port() && harness.port() != harness.pad_port());
    CHECK(harness.port() != player.port() && harness.port() != achievements.port());
    CHECK(!harness.button(-1, true) && !harness.button(16, true));
#endif

    g_test = "command replies";
    using namespace platform::retroarch;
    CHECK(read_request(0xc000, 16) == "READ_CORE_MEMORY c000 16");
    CHECK(read_request(0, 0).empty());
    CHECK(read_request(0, 65536).empty());
    CHECK(read_request(UINT32_MAX, 2).empty());
    std::vector<uint8_t> bytes;
    CHECK(memory_reply("READ_CORE_MEMORY C000 00 fF\n", 0xc000, 2, &bytes));
    CHECK(bytes == std::vector<uint8_t>({0, 255}));
    for (auto bad : {"READ_CORE_MEMORY C001 00 ff", "READ_CORE_MEMORY C000 00",
                     "READ_CORE_MEMORY C000 00 01 02", "READ_CORE_MEMORY C000 00 fz",
                     "READ_CORE_MEMORY C000 -1 no memory map defined", "GET_STATUS PLAYING", ""}) {
        CHECK(!memory_reply(bad, 0xc000, 2, &bytes));
        CHECK(bytes.empty());
    }
    CHECK(status_reply("GET_STATUS PLAYING game_boy,Red"));
    CHECK(status_reply("GET_STATUS PAUSED\n"));
    CHECK(!status_reply("GET_STATUS PLAYING_BAD"));
    CHECK(!status_reply(""));
    g_test = "runtime heartbeat";
    Heartbeat heartbeat{1000};
    CHECK(heartbeat.due(1000));
    CHECK(heartbeat.record(1250, false, 10000));
    CHECK(!heartbeat.due(1749) && heartbeat.due(1750));
    CHECK(!heartbeat.silent(11000, 10000));
    CHECK(heartbeat.silent(11001, 10000));
    CHECK(!heartbeat.record(11002, true, 10000)); // too late to revive the session
    CHECK(heartbeat.last_answer == 1000);
    Heartbeat active{1000};
    CHECK(active.record(11000, true, 10000));
    CHECK(!active.silent(11002, 10000));
    CHECK(active.silent(21003, 10000));

    g_test = "first frame";
    std::vector<uint32_t> px(160 * 144, 0xFF000000u);
    CHECK(!platform::is_first_frame(px.data(), px.size())); // nothing presented
    std::fill(px.begin(), px.end(), 0xFFFFFFFFu);
    CHECK(!platform::is_first_frame(px.data(), px.size())); // the window's background
    std::fill(px.begin(), px.end(), 0xFFF7F3F7u);
    CHECK(platform::is_first_frame(px.data(), px.size()));  // a blank Game Boy screen in colour
    std::fill(px.begin(), px.end(), 0xFF000000u);
    px[5] = 0xFF102030u;
    CHECK(platform::is_first_frame(px.data(), px.size()));
    CHECK(!platform::is_first_frame(px.data(), 0));
}

} // namespace retroarch_tests
