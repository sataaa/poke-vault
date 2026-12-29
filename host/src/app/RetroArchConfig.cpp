#include "RetroArchConfig.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <tuple>
#include <vector>

#include "../platform/Fs.hpp"
#include "Gen3Link.hpp"
#include "PadFeed.hpp"
#include "../platform/Log.hpp"

namespace pv::app {

namespace {

std::string win(const fs::path& p) { return platform::path_utf8(fs::path(p).make_preferred()); }

// RetroArch's hotkeys, all unbound: no menu, no quit, no states, no fast-forward, nothing
// that changes the game behind the host's back or takes F1-F4 and Esc. Fast-forward is the
// app's own toggle (its command on the loopback command port), never a RetroArch hotkey.
const char* const kHotkeys[] = {
    "input_menu_toggle", "input_exit_emulator", "input_toggle_fullscreen", "input_enable_hotkey",
    "input_save_state", "input_load_state", "input_state_slot_increase", "input_state_slot_decrease",
    "input_toggle_fast_forward", "input_hold_fast_forward", "input_toggle_slowmotion", "input_hold_slowmotion",
    "input_rewind", "input_frame_advance", "input_pause_toggle", "input_reset", "input_screenshot",
    "input_fps_toggle", "input_statistics_toggle", "input_shader_next", "input_shader_prev", "input_shader_toggle",
    "input_cheat_toggle", "input_cheat_index_plus", "input_cheat_index_minus", "input_movie_record_toggle",
    "input_recording_toggle", "input_streaming_toggle", "input_grab_mouse_toggle", "input_game_focus_toggle",
    "input_osk_toggle", "input_overlay_next", "input_netplay_game_watch", "input_netplay_host_toggle",
    "input_netplay_ping_toggle", "input_netplay_player_chat", "input_netplay_fade_chat_toggle", "input_ai_service",
    "input_volume_up", "input_volume_down", "input_audio_mute", "input_desktop_menu_toggle", "input_close_content",
    "input_runahead_toggle", "input_preempt_toggle", "input_disk_eject_toggle", "input_disk_next", "input_disk_prev",
    "input_toggle_vrr_runloop", "input_send_debug_info", "input_turbo_fire_toggle", "input_toggle_statistics",
    "input_replay_slot_increase", "input_replay_slot_decrease", "input_play_replay", "input_record_replay",
    "input_halt_replay", "input_save_state_slot_increase",
};

const char* const kPadButtons[] = {"a", "b", "select", "start", "right", "left", "up", "down"};
// The Nintendo 64 controller on the RetroPad, as Mupen64Plus-Next reads it: A is the RetroPad's
// B, B its Y, Z its L2; the stick is the left stick and the C buttons the right one.
const char* const kN64PadButtons[] = {"b", "y", "l2", "start", "right", "left", "up", "down"};

} // namespace

bool is_n64_core(const std::string& core) { return core == "mupen64plus_next"; }
bool is_gba_core(const std::string& core) { return core == "mgba" || is_link_core(core); }
bool gba_session(const RetroArchSession& s) { return is_gba_core(s.core) && !s.super_game_boy; }
// A Pokémon mini (PokeMini): its C button is the pad's R, its shake L, its power Select.
bool mini_session(const RetroArchSession& s) { return s.core == "pokemini"; }
// The sessions whose L and R are keys of their own: a Game Boy Advance's shoulders, a Pokémon
// mini's shake (L) and C button (R).
bool shoulder_session(const RetroArchSession& s) { return gba_session(s) || mini_session(s); }

std::pair<int, int> gba_shoulder_keys(const std::array<int, 8>& keys) {
    std::vector<int> used(keys.begin(), keys.end());
    int out[2] = {0, 0};
    const char* lists[2] = {"AQWZ1", "SEDC2"};
    for (int i = 0; i < 2; i++) {
        for (const char* k = lists[i]; *k && !out[i]; k++)
            if (std::find(used.begin(), used.end(), (int)*k) == used.end()) out[i] = *k;
        if (out[i]) used.push_back(out[i]);
    }
    return {out[0], out[1]};
}

bool ds_session(const RetroArchSession& s) { return s.core == "melondsds"; }

std::array<int, 4> ds_extra_keys(const std::array<int, 8>& keys) {
    std::vector<int> used(keys.begin(), keys.end());
    std::array<int, 4> out{};
    const char* lists[4] = {"SD3", "AF4", "QE1", "WR2"};
    for (int i = 0; i < 4; i++) {
        for (const char* k = lists[i]; *k && !out[i]; k++)
            if (std::find(used.begin(), used.end(), (int)*k) == used.end()) out[i] = *k;
        if (out[i]) used.push_back(out[i]);
    }
    return out;
}

int n64_fixed_key(const std::array<int, 8>& keys, int vk) {
    return std::find(keys.begin(), keys.end(), vk) != keys.end() ? 0 : vk;
}

std::vector<std::string> session_subfolders() {
    return {"saves", "states", "system", "screenshots", "logs", "cache", "config", "remaps", "playlists",
            "thumbnails", "cheats", "records", "database", "downloads", "shaders"};
}

fs::path session_config_file(const fs::path& dir) { return dir / "retroarch.cfg"; }
fs::path session_core_options_file(const fs::path& dir) { return dir / "config" / "core-options.cfg"; }
fs::path session_log_file(const fs::path& dir) { return dir / "logs" / "retroarch.log"; }
fs::path session_system_dir(const fs::path& dir) { return dir / "system"; }

fs::path save_content_name(const fs::path& rom_file, const fs::path& inner) {
    return inner.empty() ? rom_file : inner;
}

fs::path session_save_file(const fs::path& dir, const fs::path& content, const std::string& core) {
    fs::path name = content.filename();
    name.replace_extension(save_file_extension(core));
    return dir / "saves" / name;
}

const char* save_file_extension(const std::string& core) {
    // PokeMini writes the Pokémon mini's EEPROM itself, as <content>.eep in the saves folder.
    return core == "pokemini" ? ".eep" : ".srm";
}

std::string audio_volume_db(int percent) {
    percent = std::clamp(percent, 0, 100);
    // RetroArch takes -80..12 dB; 0 % is its floor (the session is muted then as well).
    const double db = percent == 0 ? -80.0 : std::max(-80.0, 20.0 * std::log10(percent / 100.0));
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.6f", db);
    return buf;
}

std::string retroarch_key_name(int vk) {
    if (vk >= 'A' && vk <= 'Z') return std::string(1, (char)(vk - 'A' + 'a'));
    if (vk >= '0' && vk <= '9') return "num" + std::string(1, (char)vk);
    if (vk >= 0x60 && vk <= 0x69) return "keypad" + std::string(1, (char)('0' + vk - 0x60));
    if (vk >= 0x74 && vk <= 0x7B) return "f" + std::to_string(vk - 0x70 + 1); // F5-F12; F1-F4 belong to the host
    switch (vk) {
    case 0x08: return "backspace";
    case 0x09: return "tab";
    case 0x0D: return "enter";
    case 0x10: case 0xA0: return "shift";
    case 0xA1: return "rshift";
    case 0x11: case 0xA2: return "ctrl";
    case 0xA3: return "rctrl";
    case 0x12: case 0xA4: return "alt";
    case 0xA5: return "ralt";
    case 0x20: return "space";
    case 0x21: return "pageup";
    case 0x22: return "pagedown";
    case 0x23: return "end";
    case 0x24: return "home";
    case 0x25: return "left";
    case 0x26: return "up";
    case 0x27: return "right";
    case 0x28: return "down";
    case 0x2D: return "insert";
    case 0x2E: return "del";
    case 0x6A: return "multiply";
    case 0x6B: return "add";
    case 0x6D: return "subtract";
    case 0x6E: return "kp_period";
    case 0x6F: return "divide";
    case 0xBA: return "semicolon";
    case 0xBB: return "equals";
    case 0xBC: return "comma";
    case 0xBD: return "minus";
    case 0xBE: return "period";
    case 0xBF: return "slash";
    case 0xC0: return "backquote";
    case 0xDB: return "leftbracket";
    case 0xDC: return "backslash";
    case 0xDD: return "rightbracket";
    case 0xDE: return "quote";
    default: return "nul";
    }
}

const std::vector<std::string>& online_keys() {
    static const std::vector<std::string> keys = {
        "network_remote_enable", "stdin_cmd_enable", "netplay_public_announce",
        "netplay_use_mitm_server", "netplay_nat_traversal", "discord_allow", "cloud_sync_enable", "ai_service_enable",
        "cheevos_enable", "network_on_demand_thumbnails", "menu_show_online_updater", "menu_show_core_updater",
        "menu_show_legacy_thumbnail_updater", "quick_menu_show_download_thumbnails", "settings_show_network",
        "wifi_enabled", "network_remote_enable_user_p1", "netplay_allow_slaves", "cheevos_hardcore_mode_enable",
        "core_info_cache_enable", "config_save_on_exit", "history_list_enable", "savestate_auto_load",
        "savestate_auto_save", "rewind_enable", "run_ahead_enabled", "video_frame_delay_auto",
    };
    return keys;
}

bool config_value_ok(const std::string& v) {
    if (v.empty()) return false;
    for (char c : v)
        if ((unsigned char)c < 0x20 || c == 0x7F || c == '"' || c == '\\') return false;
    return true;
}

int session_fast_ratio(const RetroArchSession& s) {
    if (is_link_core(s.core)) return 1;
    return s.fast_ratio >= 1 && s.fast_ratio <= 8 ? s.fast_ratio : 1;
}

std::vector<std::string> hardcore_conflicts(const Settings& settings) {
    std::vector<std::string> bad;
    for (const auto& [k, v] : settings) {
        const bool conflict =
            ((k == "network_remote_enable" || k == "network_remote_enable_user_p1" || k == "video_frame_delay_auto" ||
              k == "rewind_enable" || k == "run_ahead_enabled" || k == "preemptive_frames_enable" || k == "savestate_auto_load" ||
              k == "cheevos_test_unofficial") && v != "false") ||
            (k == "network_remote_base_port") || (k == "video_frame_delay" && v != "0") ||
            (k == "video_swap_interval" && std::atof(v.c_str()) > 1) || (k == "video_black_frame_insertion" && v != "0") ||
            (k == "slowmotion_ratio" && std::atof(v.c_str()) != 1.0);
        if (conflict) bad.push_back(k);
    }
    return bad;
}

Settings retroarch_settings(const RetroArchSession& s) {
    const fs::path& rt = s.runtime;
    const fs::path& d = s.dir;
    // The test pad: muted checks only, never with achievements. The link core (gpSP) never has
    // achievements, nor the account in its config: RetroAchievements does not accept it.
    const bool account = s.account && !is_link_core(s.core);
    const bool achievements = account && s.account->achievements();
    const bool test_pad = s.muted && !achievements && s.command_port && s.test_pad_port && s.test_pad_port != s.command_port;
    Settings o = {
        // Read only from the install; written only into the session folder.
        {"config_save_on_exit", "false"},
        {"libretro_directory", win(rt / "cores")},
        {"libretro_info_path", win(rt / "info")},
        {"assets_directory", win(rt / "assets")},
        {"joypad_autoconfig_dir", win(rt / "autoconfig")},
        {"audio_filter_dir", win(rt / "filters" / "audio")},
        {"video_filter_dir", win(rt / "filters" / "video")},
        {"overlay_directory", win(rt / "overlays")},
        {"osk_overlay_directory", win(rt / "overlays" / "keyboards")},
        {"video_shader_dir", win(d / "shaders")},
        {"savefile_directory", win(d / "saves")},
        {"savestate_directory", win(d / "states")},
        {"system_directory", win(session_system_dir(d))},
        {"screenshot_directory", win(d / "screenshots")},
        {"log_dir", win(d / "logs")},
        {"cache_directory", win(d / "cache")},
        {"rgui_config_directory", win(d / "config")},
        {"rgui_browser_directory", win(d)},
        {"core_options_path", win(session_core_options_file(d))},
        {"global_core_options", "true"},
        {"input_remapping_directory", win(d / "remaps")},
        {"playlist_directory", win(d / "playlists")},
        {"content_history_directory", win(d / "playlists")},
        {"content_favorites_directory", win(d / "playlists")},
        {"content_image_history_directory", win(d / "playlists")},
        {"content_music_history_directory", win(d / "playlists")},
        {"content_video_directory", win(d / "playlists")},
        {"content_history_path", win(d / "playlists" / "history.lpl")},
        {"content_favorites_path", win(d / "playlists" / "favorites.lpl")},
        {"content_image_history_path", win(d / "playlists" / "images.lpl")},
        {"content_music_history_path", win(d / "playlists" / "music.lpl")},
        {"content_video_history_path", win(d / "playlists" / "video.lpl")},
        {"content_database_path", win(d / "database")},
        {"cheat_database_path", win(d / "cheats")},
        {"thumbnails_directory", win(d / "thumbnails")},
        {"recording_output_directory", win(d / "records")},
        {"recording_config_directory", win(d / "records")},
        {"runtime_log_directory", win(d / "logs")},
        {"core_assets_directory", win(d / "downloads")},
        {"content_runtime_log", "false"},
        {"content_runtime_log_aggregate", "false"},
        {"history_list_enable", "false"},
        {"game_specific_options", "false"},
        {"auto_overrides_enable", "false"},
        {"auto_remaps_enable", "false"},
        {"auto_shaders_enable", "false"},
        {"sort_savefiles_enable", "false"},
        {"sort_savestates_enable", "false"},
        {"sort_savefiles_by_content_enable", "false"},
        {"sort_savestates_by_content_enable", "false"},
        {"sort_screenshots_by_content_enable", "false"},
        {"savefiles_in_content_dir", "false"},
        {"savestates_in_content_dir", "false"},
        {"systemfiles_in_content_dir", "false"},
        {"screenshots_in_content_dir", "false"},
        {"savestate_auto_load", "false"},
        {"savestate_auto_save", "false"},
        {"savestate_auto_index", "false"},
        {"autosave_interval", "0"},
        {"block_sram_overwrite", "false"},
        {"log_to_file", "true"},
        {"log_to_file_timestamp", "false"},
        {"log_verbosity", "true"},
        {"frontend_log_level", "1"},
        {"libretro_log_level", "1"},
        // Audio stays on: it paces the game. Its level comes from Settings.
        {"audio_enable", "true"},
        {"audio_mute_enable", s.muted || s.volume <= 0 ? "true" : "false"},
        {"audio_volume", audio_volume_db(s.volume)},
        {"audio_sync", "true"},
        // The window: no border, no menu bar, transparent, created beyond every screen at the
        // size of the drawn screen. The host places it and makes it visible.
        {"video_driver", is_n64_core(s.core) ? "vulkan" : s.video_driver},
        {"video_vsync", "true"},
        {"video_swap_interval", "1"},
        {"video_threaded", "false"},
        {"video_fullscreen", "false"},
        {"video_windowed_fullscreen", "false"},
        {"video_window_show_decorations", "false"},
        {"video_window_save_positions", "true"},
        {"video_window_custom_size_enable", "true"},
        {"video_windowed_position_x", std::to_string(std::max(0, s.spawn_x))},
        {"video_windowed_position_y", std::to_string(std::max(0, s.spawn_y))},
        {"video_windowed_position_width", std::to_string(s.width)},
        {"video_windowed_position_height", std::to_string(s.height)},
        {"video_window_opacity", "0"},
        {"video_scale_integer", "false"},
        {"video_aspect_ratio_auto", "true"},
        {"video_smooth", "false"},
        {"video_shader_enable", "false"},
        {"video_font_enable", "false"},
        {"video_black_frame_insertion", "0"},
        {"video_frame_delay", "0"},
        {"video_frame_delay_auto", "false"},
        {"video_disable_composition", "false"},
        {"menu_enable_widgets", "false"},
        {"notification_show_autoconfig", "false"},
        {"notification_show_cheats_applied", "false"},
        {"notification_show_remap_load", "false"},
        {"notification_show_config_override_load", "false"},
        {"notification_show_set_initial_disk", "false"},
        {"notification_show_fast_forward", "false"},
        {"notification_show_refresh_rate", "false"},
        {"notification_show_save_state", "false"},
        {"notification_show_screenshot", "false"},
        {"ui_menubar_enable", "false"},
        {"ui_companion_enable", "false"},
        {"ui_companion_start_on_boot", "false"},
        {"desktop_menu_enable", "false"},
        {"pause_nonactive", "false"},
        {"pause_on_disconnect", "false"},
        {"menu_pause_libretro", "true"},
        {"quit_press_twice", "false"},
        {"confirm_quit", "false"},
        {"suspend_screensaver_enable", "false"},
        {"menu_driver", "rgui"},
        {"menu_show_load_content_animation", "false"},
        {"input_menu_toggle_gamepad_combo", "0"},
        {"input_quit_gamepad_combo", "0"},
        {"input_driver", "raw"},
        {"input_joypad_driver", s.controller_index >= 0 ? "xinput" : "null"},
        // A game that shares the stage gets the controller from the app, as keys, while it has the
        // focus: RetroArch reads controllers in the background too, so it is given no button of one
        // (no profile here, no bind below). The driver stays for the rumble.
        {"input_autodetect_enable", feed::core_is_fed(s.core) ? "false" : "true"},
        {"input_auto_game_focus", "0"},
        {"keyboard_gamepad_enable", "true"},
        {"check_firmware_before_loading", "false"},
        {"core_set_supports_no_game_enable", "false"},
        {"run_ahead_enabled", "false"},
        {"preemptive_frames_enable", "false"},
        {"rewind_enable", "false"},
        {"fastforward_ratio", std::to_string(session_fast_ratio(s)) + ".000000"},
        {"slowmotion_ratio", "1.000000"},
        {"cheevos_enable", "false"},
        {"cheevos_hardcore_mode_enable", "false"},
        // RetroArch binds all interfaces. The host checks the block rule before assigning a port.
        {"network_cmd_enable", s.command_port ? "true" : "false"},
        {"network_remote_enable", test_pad ? "true" : "false"},
        {"network_remote_enable_user_p1", test_pad ? "true" : "false"},
        {"stdin_cmd_enable", "false"},
        {"discord_allow", "false"},
        {"ai_service_enable", "false"},
        {"ai_service_url", ""},
        {"cloud_sync_enable", "false"},
        {"netplay_public_announce", "false"},
        {"netplay_use_mitm_server", "false"},
        {"netplay_mitm_server", ""},
        {"netplay_nat_traversal", "false"},
        {"netplay_allow_slaves", "false"},
        {"network_on_demand_thumbnails", "false"},
        {"menu_show_online_updater", "false"},
        {"menu_show_core_updater", "false"},
        {"menu_show_legacy_thumbnail_updater", "false"},
        {"quick_menu_show_download_thumbnails", "false"},
        {"settings_show_network", "false"},
        {"core_updater_buildbot_cores_url", ""},
        {"core_updater_buildbot_assets_url", ""},
        {"wifi_enabled", "false"},
        {"core_info_cache_enable", "false"},
    };
    if (account && config_value_ok(s.account->user) && config_value_ok(s.account->token)) {
        // The player's account, in this session's config only (it is scrubbed when the game runs).
        // An inert account keeps achievements off.
        for (auto it = o.begin(); it != o.end(); ++it) {
            if (it->first == "cheevos_enable") it->second = achievements ? "true" : "false";
            if (it->first == "cheevos_hardcore_mode_enable") {
                it->second = achievements && s.account->hardcore ? "true" : "false";
                it = o.insert(it + 1, {"cheevos_username", s.account->user});
                it = o.insert(it + 1, {"cheevos_token", s.account->token});
            }
        }
    }
    if (s.controller_index > 0)
        o.emplace_back("input_player1_joypad_index", std::to_string(s.controller_index));
    if (s.command_port) o.emplace_back("network_cmd_port", std::to_string(s.command_port));
    if (test_pad) o.emplace_back("network_remote_base_port", std::to_string(s.test_pad_port));
    // On the keyboard and on any controller (the autoconfig profiles may bind a button to the menu).
    for (const char* key : kHotkeys)
        for (const char* form : {"", "_btn", "_axis", "_mbtn"}) o.push_back({std::string(key) + form, "nul"});
    if (feed::core_is_fed(s.core))
        for (const char* b : {"a", "b", "x", "y", "l", "r", "l2", "r2", "l3", "r3", "select", "start", "up", "down", "left", "right"})
            for (const char* form : {"_btn", "_axis"}) o.push_back({std::string("input_player1_") + b + form, "nul"});
    if (!is_n64_core(s.core)) {
        for (size_t i = 0; i < s.keys.size(); i++)
            o.push_back({std::string("input_player1_") + kPadButtons[i], s.keys[i] ? retroarch_key_name(s.keys[i]) : "nul"});
        // The Game Boy Advance's shoulder buttons: A and S, as mGBA has them. A key the player gave
        // to another button keeps that meaning, and the shoulder takes the next free key of its
        // list. (On a controller they are its shoulder buttons: the app sends these keys.)
        if (shoulder_session(s)) {
            const auto [l, r] = gba_shoulder_keys(s.keys);
            for (const auto& [name, first, vk] : {std::tuple<const char*, int, int>{"l", 'A', l}, {"r", 'S', r}}) {
                if (vk != first)
                    PV_LOG("game runtime: %s is another button's, so the %s button is on %s", std::string(1, (char)first).c_str(),
                           name[0] == 'l' ? "L" : "R", vk ? std::string(1, (char)vk).c_str() : "no key");
                o.push_back({std::string("input_player1_") + name, vk ? retroarch_key_name(vk) : "nul"});
            }
        }
        if (ds_session(s)) {
            // The Nintendo DS's X, Y, L and R; touch is the mouse on the bottom screen.
            const std::array<int, 4> extra = ds_extra_keys(s.keys);
            const char* names[4] = {"x", "y", "l", "r"};
            for (int i = 0; i < 4; i++) o.push_back({std::string("input_player1_") + names[i], extra[i] ? retroarch_key_name(extra[i]) : "nul"});
            for (const char* b : {"l2", "r2", "l3", "r3"}) o.push_back({std::string("input_player1_") + b, "nul"});
            // On a controller (melonDS DS reads R3 as a touch where its right-stick cursor is, R2 as the
            // next screen layout, L3 as closing the lid and L2 as the microphone): the right trigger
            // touches, as the right stick's press opens the game's menu in Poke Vault. A button number
            // no XInput pad has, and an axis none has, keep the controller's own profile from binding
            // the stick press, the left stick press, the triggers' other uses and the microphone.
            o.push_back({"input_player1_r3_btn", "15"});
            o.push_back({"input_player1_r3_axis", "+5"});
            for (const char* b : {"r2", "l3", "l2"}) {
                o.push_back({std::string("input_player1_") + b + "_btn", "15"});
                o.push_back({std::string("input_player1_") + b + "_axis", "+9"});
            }
            return o;
        }
        // The buttons a Game Boy does not have. (Gambatte's extras for them on a controller, R2's
        // fast-forward and X and Y's turbo, are the app's own.)
        for (const char* b : {"x", "y", "l", "r", "l2", "r2", "l3", "r3"}) {
            if (shoulder_session(s) && (std::string(b) == "l" || std::string(b) == "r")) continue;
            o.push_back({std::string("input_player1_") + b, "nul"});
        }
        return o;
    }
    // A Nintendo 64 controller: A, B, Start and the D-pad are the player's Game Boy keys, Select is
    // Z; W A S D the stick, Q and E the L and R buttons, I J K L the C buttons. A fixed key the
    // player gave to a Game Boy button keeps that meaning.
    for (size_t i = 0; i < s.keys.size(); i++)
        o.push_back({std::string("input_player1_") + kN64PadButtons[i], s.keys[i] ? retroarch_key_name(s.keys[i]) : "nul"});
    auto fixed = [&](const char* name, int vk) {
        const int key = n64_fixed_key(s.keys, vk);
        o.push_back({std::string("input_player1_") + name, key ? retroarch_key_name(key) : "nul"});
    };
    fixed("l_y_minus", 'W');
    fixed("l_x_minus", 'A');
    fixed("l_y_plus", 'S');
    fixed("l_x_plus", 'D');
    fixed("l", 'Q');
    fixed("r", 'E');
    fixed("r_y_minus", 'I');
    fixed("r_x_minus", 'J');
    fixed("r_y_plus", 'K');
    fixed("r_x_plus", 'L');
    for (const char* b : {"a", "x", "select", "r2", "l3", "r3"}) o.push_back({std::string("input_player1_") + b, "nul"});
    // A controller's right trigger is the app's (fast-forward while held). The core would turn the
    // face buttons into C buttons meanwhile: a button and an axis no XInput pad has keep the
    // controller's own profile from binding it. The C buttons are the right stick.
    o.push_back({"input_player1_r2_btn", "15"});
    o.push_back({"input_player1_r2_axis", "+9"});
    return o;
}

static std::string write_settings(const Settings& settings) {
    std::string out;
    for (const auto& [k, v] : settings) out += k + " = \"" + v + "\"\r\n";
    return out;
}

std::string retroarch_cfg(const RetroArchSession& s) { return write_settings(retroarch_settings(s)); }

std::string retroarch_cfg_before_start(RetroArchSession s) {
    s.account.reset();
    s.command_port = 0;
    s.test_pad_port = 0;
    return retroarch_cfg(s);
}

Settings core_option_settings(const RetroArchSession& s) {
    Settings o;
    if (s.core == "gambatte") {
        o = {
            {"gambatte_gb_colorization", "auto"},     // the Game Boy Color's own palette for the game
            {"gambatte_gb_hwmode", "Auto"},
            {"gambatte_gb_link_mode", "Not Connected"}, // never its link server: it would listen on every address
            {"gambatte_gb_bootloader", "disabled"},
        };
    }
    if (gba_session(s) && s.core == "mgba") {
        o = {
            // No BIOS is shipped or looked for: mGBA starts the game with its own.
            {"mgba_use_bios", "OFF"},
            {"mgba_skip_bios", "OFF"},
            {"mgba_force_gbp", "OFF"}, // no Game Boy Player rumble pad
        };
    }
    if (is_link_core(s.core)) {
        o = {
            // The link cable: the Pokémon games' own cable mode, or the Wireless Adapter that an event
            // cartridge sends its gift through, both through RetroArch's netplay (the
            // host and the address come from the command line). No BIOS is shipped or looked for:
            // gpSP starts the game with its own.
            {"gpsp_serial", s.wireless ? "rfu" : "mul_poke"},
            {"gpsp_bios", "builtin"},
            {"gpsp_boot_mode", "game"},
            {"gpsp_rtc", "auto"},
        };
    }
    if (s.core == "mgba" && s.super_game_boy) {
        o = {
            // Red and Blue as on a Super Game Boy: the colours the game sets for each scene, and
            // its border (both sent by the game itself; no Super Game Boy BIOS is shipped or
            // looked for). With the border the picture is 256x224; without it (Settings) 160x144.
            {"mgba_gb_model", "Super Game Boy"},
            {"mgba_sgb_borders", s.sgb_border ? "ON" : "OFF"},
            {"mgba_use_bios", "OFF"},
            {"mgba_skip_bios", "OFF"},
        };
    }
    if (ds_session(s)) {
        o = {
            // A Nintendo DS (not a DSi: RetroAchievements accepts the DS mode only), started straight
            // into the game on the player's own BIOS and firmware when the session has them, else on
            // the core's own open BIOS and firmware; no Wi-Fi at all.
            {"melonds_console_mode", "ds"},
            {"melonds_sysfile_mode", s.ds_own_system ? "native" : "builtin"},
            {"melonds_boot_mode", "direct"},
            // With a gift waiting, the DS's Wi-Fi goes to this PC alone: the name server is the one in
            // wfcsettings.bin (any value the core does not list would send it to a server on the internet).
            {"melonds_network_mode", s.ds_wifi ? "indirect" : "disabled"},
            {"melonds_firmware_wfc_dns", "default"},
            // Slot 2 has no "empty" value ("none" came back as the default): auto, the core's
            // default, picks by the game.
            {"melonds_slot2_device", "auto"},
            // No virtual SD card images (homebrew and DSi): nothing a DS cartridge game uses.
            {"melonds_homebrew_sdcard", "disabled"},
            {"melonds_dsi_sdcard", "disabled"},
            // One firmware identity for every session (each starts with an empty system folder):
            // games that tie a save to the console's name or address find the same one each time.
            {"melonds_firmware_username", "melonDS DS"},
            {"melonds_mac_address_mode", "from-username"},
            {"melonds_render_mode", "software"},
            // The host picks the arrangement at the start; the core's own button cannot change it.
            {"melonds_number_of_screen_layouts", "1"},
            {"melonds_screen_layout1", s.ds_side ? "left-right" : "top-bottom"},
            {"melonds_screen_gap", "0"},
            {"melonds_touch_mode", "auto"},
            {"melonds_show_cursor", "timeout"},
            {"melonds_mic_input", "silence"},
            {"melonds_show_bios_warnings", "disabled"},
            {"melonds_show_current_layout", "disabled"},
            {"melonds_show_unsupported_features", "disabled"},
            {"melonds_show_lid_state", "disabled"},
            {"melonds_show_mic_state", "disabled"},
        };
        // The player's firmware, by its name in the system folder (the core lists the firmware
        // files it finds there and joins the chosen one's path to that folder).
        if (s.ds_own_system) o.push_back({"melonds_firmware_nds_path", kDsFirmwareFile});
    }
    if (is_n64_core(s.core)) {
        o = {
            // ParaLLEl on Vulkan: the other renderer breaks in Stadium's menus.
            {"mupen64plus-rdp-plugin", "parallel"},
            {"mupen64plus-rsp-plugin", "parallel"},
            {"mupen64plus-cpucore", "dynamic_recompiler"},
            {"mupen64plus-parallel-rdp-upscaling", "1x"},
            {"mupen64plus-aspect", "4:3"},
            // Stadium's 480i screens: both fields in one frame, so the picture holds still
            // instead of shaking by a line (the core's advice: only at 1x, as here).
            {"mupen64plus-parallel-rdp-deinterlace-method", "Weave"},
            // One cartridge for the whole core: only controller 1 may hold it, the others never
            // (they would write the same file).
            {"mupen64plus-pak1", s.transfer_pak ? "transfer" : "none"},
            {"mupen64plus-pak2", "none"},
            {"mupen64plus-pak3", "none"},
            {"mupen64plus-pak4", "none"},
        };
    }
    auto set = [&](const std::string& k, const std::string& v) {
        auto it = std::find_if(o.begin(), o.end(), [&](const auto& kv) { return kv.first == k; });
        if (it != o.end()) it->second = v;
        else o.push_back({k, v});
    };
    for (const auto& [k, v] : s.core_options) set(k, v);
    if (is_n64_core(s.core)) { // the catalogue cannot change the cartridge rule
        set("mupen64plus-pak1", s.transfer_pak ? "transfer" : "none");
        for (const char* k : {"mupen64plus-pak2", "mupen64plus-pak3", "mupen64plus-pak4"}) set(k, "none");
    }
    if (s.core == "gambatte" && s.link_port) {
        // The link cable: a client of the host's relay on 127.0.0.1, never a server.
        set("gambatte_gb_link_mode", "Network Client");
        set("gambatte_gb_link_network_port", std::to_string(s.link_port));
        const char* digits = "127000000001"; // 127.000.000.001, one option per digit
        for (int i = 0; i < 12; i++)
            set("gambatte_gb_link_network_server_ip_" + std::to_string(i + 1), std::string(1, digits[i]));
    }
    return o;
}

std::string core_options_cfg(const RetroArchSession& s) { return write_settings(core_option_settings(s)); }

std::string config_value(const std::string& text, const std::string& key) {
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq);
        while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.pop_back();
        if (k != key) continue;
        const size_t q1 = line.find('"', eq), q2 = q1 == std::string::npos ? q1 : line.rfind('"');
        if (q1 == std::string::npos || q2 <= q1) return {};
        return line.substr(q1 + 1, q2 - q1 - 1);
    }
    return {};
}

std::vector<std::string> ds_option_mismatches(const std::string& written_back, bool own_system) {
    std::vector<std::string> out;
    auto want = [&](const std::string& key, const std::string& value) {
        const std::string got = config_value(written_back, key);
        if (got != value) out.push_back(key + ": " + value + " set, " + (got.empty() ? "none" : got) + " came back");
    };
    want("melonds_sysfile_mode", own_system ? "native" : "builtin");
    if (own_system) want("melonds_firmware_nds_path", kDsFirmwareFile);
    return out;
}

} // namespace pv::app
