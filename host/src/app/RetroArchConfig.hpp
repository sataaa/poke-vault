// The one place that writes RetroArch's configuration for a game session. Everything is
// generated from code for each start: RetroArch reads it with --config and never writes it
// back. Every path RetroArch could write to points into the session folder, nothing goes
// online, a local port is used when protected by the firewall, RetroArch's own menu and hotkeys are unbound, and its window
// starts fully transparent and off the screen, so the host decides when and where it appears.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace pv::app {

namespace fs = std::filesystem;

using Settings = std::vector<std::pair<std::string, std::string>>;

// The RetroAchievements account a session plays with (the player signed in). An inert one (the
// checks' pretend account, muted runs only) is written like a real one but with achievements
// off, so the clean-up of the config can be checked without RetroArch ever signing in.
struct SessionAccount {
    std::string user, token;
    bool hardcore = true;
    bool inert = false;
    bool achievements() const { return !inert; }
};

// A value a config line can hold between its quotes: no quote, backslash or control character.
bool config_value_ok(const std::string& v);

struct RetroArchSession {
    fs::path runtime;                 // the installed game runtime (read only)
    fs::path dir;                     // the session folder: <data>\sessions\<instanceId>
    std::string core;                 // the catalogue's core id: "gambatte"
    std::string video_driver = "d3d11"; // Mupen64Plus-Next always gets "vulkan" (its ParaLLEl renderer)
    int width = 480, height = 432;    // the window, as big as the drawn screen (physical pixels)
    int spawn_x = 0, spawn_y = 0;     // where it is created: beyond every screen
    int controller_index = 0;         // XInput slot, -1 disables controller input
    int volume = 80;                  // 0..100, from Settings
    bool muted = false;
    uint16_t command_port = 0;        // 0 when the firewall rule is absent
    uint16_t test_pad_port = 0;       // only for muted checks without achievements
    uint16_t link_port = 0;           // the link cable relay's port for this game (56400-56420), 0 = no cable
    // Fast-forward's speed (fastforward_ratio, 2..8; 1 = none), used only while the app turns it on.
    // A game linked for its whole run (the link core) and a Nintendo 64 game with a Transfer Pak
    // cartridge always get 1. A Game Boy game with a relay port keeps it: the app turns fast-forward
    // off before a cable connects and refuses it while one is in.
    int fast_ratio = 1;
    bool wireless = false;            // the link core: the Wireless Adapter in place of the cable (an event cartridge)
    std::array<int, 8> keys{};        // Windows key codes for A, B, Select, Start, Right, Left, Up, Down; 0 = none
    Settings core_options;            // the catalogue entry's own, on top of the core's defaults
    bool transfer_pak = false;        // Nintendo 64: a Game Boy cartridge in controller 1's Transfer Pak
    bool super_game_boy = false;      // a Game Boy game on mGBA as a Super Game Boy (Red, Blue): no L and R
    bool sgb_border = true;           // as a Super Game Boy: its border (256x224), or the colours alone (160x144)
    bool ds_wifi = false;             // Nintendo DS: its Wi-Fi reaches this PC (the local gift service); else off
    bool ds_side = false;             // Nintendo DS: the two screens side by side (512x192), else stacked (256x384)
    // Nintendo DS: the player's own BIOS (both halves) and firmware are in the session's system
    // folder. Without them, melonDS DS's built-in BIOS and firmware.
    bool ds_own_system = false;
    // Achievements on: exactly the four cheevos_ settings change, and no test pad is ever written.
    // Never on the link core (gpSP): its config gets neither achievements nor the account.
    std::optional<SessionAccount> account;
};

// Whether a core is a Nintendo 64 one (its controller, its renderer, its Transfer Pak).
bool is_n64_core(const std::string& core);
// Whether a core is a Game Boy Advance one: mGBA, or gpSP for the link cable. mGBA also plays
// Red and Blue as a Super Game Boy; gba_session tells the two apart.
bool is_gba_core(const std::string& core);
// A Game Boy Advance game: mGBA without the Super Game Boy (its L and R buttons, its options).
bool gba_session(const RetroArchSession& s);
// The keys of a Game Boy Advance game's L and R buttons for the player's keys (A, B, Select, Start,
// Right, Left, Up, Down; 0: none): A and S, or the next free key of Q, W, Z, 1 and E, D, C, 2 when
// the player gave one to another button. 0: no key.
std::pair<int, int> gba_shoulder_keys(const std::array<int, 8>& keys);
// A Nintendo 64 button's fixed key (W A S D the stick, Q and E L and R, I J K L the C buttons):
// `vk`, or 0 when the player gave it to a Game Boy button.
int n64_fixed_key(const std::array<int, 8>& keys, int vk);
// A Nintendo DS game (melonDS DS).
bool ds_session(const RetroArchSession& s);
// The Nintendo DS's X, Y, L and R on the keyboard: S, A, Q and W (as melonDS has them), or the next
// free key of S D 3, A F 4, Q E 1, W R 2 when the player gave one to another button.
std::array<int, 4> ds_extra_keys(const std::array<int, 8>& keys);

// The session folder's parts, created before the start.
std::vector<std::string> session_subfolders();
fs::path session_config_file(const fs::path& dir); // <dir>\retroarch.cfg
fs::path session_core_options_file(const fs::path& dir);
fs::path session_log_file(const fs::path& dir);
fs::path session_system_dir(const fs::path& dir); // <dir>\system: RetroArch's system folder for the core
// The names melonDS DS reads the DS BIOS and firmware by, at the top of the system folder (as its
// core info file lists them).
constexpr const char* kDsBios7File = "bios7.bin";
constexpr const char* kDsBios9File = "bios9.bin";
constexpr const char* kDsFirmwareFile = "firmware.bin";
// RetroArch names a game's save after its content file: <dir>\saves\<content stem>.srm.
fs::path session_save_file(const fs::path& dir, const fs::path& content, const std::string& core = {});
// The save file a core writes: ".srm" (RetroArch's), ".eep" for PokeMini (its own EEPROM file).
const char* save_file_extension(const std::string& core);
// The file the save is named after: for "game.zip#folder/Red.gb" RetroArch takes the file inside
// the zip (measured with 1.22.2: outer.zip#inner.gb saves inner.srm), otherwise the ROM itself.
fs::path save_content_name(const fs::path& rom_file, const fs::path& inner);

// The settings in the order they are written.
Settings retroarch_settings(const RetroArchSession& s);
std::string retroarch_cfg(const RetroArchSession& s);
// The config a session folder holds from the moment it is made until RetroArch is started with
// the full one: achievements off, no account, no command or pad port. Whatever looks at the folder
// in between (a cable plugged in as the game starts) finds a config with achievements off.
std::string retroarch_cfg_before_start(RetroArchSession s);
// The core's options: the defaults this app wants for that core, then the entry's own.
Settings core_option_settings(const RetroArchSession& s);
std::string core_options_cfg(const RetroArchSession& s);

// The value of `key` in a config RetroArch wrote (key = "value"); empty when it is not there.
std::string config_value(const std::string& text, const std::string& key);
// A DS session's core options as RetroArch wrote them back at its end: the BIOS and firmware
// options that did not keep the value the session set (each "key: wanted, got"). A value the core
// does not offer comes back as its default, so the player's own files were not used then.
std::vector<std::string> ds_option_mismatches(const std::string& written_back, bool own_system);

// Settings' volume (0..100) as RetroArch's gain in dB.
std::string audio_volume_db(int percent);
// RetroArch's name of a Windows key, "nul" when it has none.
std::string retroarch_key_name(int vk_code);

// The fast-forward ratio a session's config gets: its fast_ratio (1..8, anything else 1), or 1 on
// the link core and for a Nintendo 64 game with a Transfer Pak cartridge.
int session_fast_ratio(const RetroArchSession& s);

// What in a config would break hardcore or send input from outside: the keys that hold a
// forbidden value (a network pad, frame delay, swap interval above 1, black frame insertion,
// slow motion, rewind, run-ahead, a state loaded at start). Fast-forward is allowed (the
// RetroAchievements rules permit it in hardcore). Empty: none.
std::vector<std::string> hardcore_conflicts(const Settings& settings);

// Keys that stay off in a player config: everything that reaches the network or opens another
// port, and what would keep state outside the save (config written back, history, save states,
// rewind, run-ahead). Only a signed-in player's session turns achievements on (cheevos_enable,
// cheevos_hardcore_mode_enable); the tests check the rest.
const std::vector<std::string>& online_keys();

} // namespace pv::app
