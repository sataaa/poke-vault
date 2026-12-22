// Player preferences, stored in config.json. Preferences only: game and save
// data live in the save library.
#pragma once

#include <filesystem>
#include <string>

#include "InputMap.hpp"

namespace pv::app {

namespace fs = std::filesystem;

constexpr size_t kProfileNameMax = 12; // characters (code points)

struct ControllerChoice {
    ControllerKind kind = ControllerKind::XInput;
    int index = -1;   // -1: keyboard only / none chosen
    std::string name; // last seen device name, to show while unplugged
};

// How the running games' controls are shown: one line pairing each button of the game's system
// with its key (Legend), nothing (Off), or a cap with the key on each drawn button (Full).
enum class ControlsShown { Legend, Off, Full };
const char* controls_shown_id(ControlsShown c); // "legend", "off", "full"
// The stored value: "controlsOnScreen" ("legend", "off", "full"); a config from before the three
// choices has only the switch "showControls" (on: Legend, off: Off), read only when the new value
// is missing. Missing (and no switch) or unknown: Legend.
ControlsShown controls_shown_from(const std::string& id, bool has_old_switch, bool old_switch);

// Fast-forward's speeds (times the normal speed), in the order Settings shows them; 4x by default.
// Any other stored value reads as the default.
constexpr int kFastSpeeds[] = {2, 3, 4, 6, 8};
constexpr int kDefaultFastSpeed = 4;
int fast_speed_from(int stored);

struct Config {
    std::string profile_name;
    std::string theme = "pokeball"; // a theme folder's id (ThemeFiles.hpp); "pokeball" and "ultraball" ship with the app
    bool ui_sounds = true;
    bool animations = true;
    int app_volume = 80; // 0..100, games and interface sounds
    int last_app_volume = 80; // restored after unmuting
    ControllerChoice controller;
    Bindings bindings = default_bindings();
    std::string saves_dir; // empty: the default saves folder under the data root
    std::string roms_folder;  // the player's ROM dumps, read in place; empty: not chosen yet
    std::string gba_bios;     // the player's Game Boy Advance BIOS chosen in Settings (a file or a .zip); empty: the scan's
    std::string old_games_folder; // read from an older version's "installRoot", never written back
    bool setup_done = false;  // the setup steps after the name were gone through once
    bool achievements_hardcore = true; // with a RetroAchievements account: hardcore (true) or softcore
    std::string achievements_sort = "unlocked"; // the achievements panel's sort (app::badges::sort_id)
    bool achievements_on_shelf = true;     // the shelf shows achievement progress (strips, pins, plaques)
    bool achievement_charms = true;        // challenges under way and counts show beside a running game
    bool subsets_note_shown = false;       // the note about RetroAchievements' subsets was shown after a sign-in
    int shell_tips = 0;       // times the "click the screen" tip beside a handheld has shown (it stops at 3)
    ControlsShown show_controls = ControlsShown::Legend; // Settings' "Show controls on screen"
    bool light_buttons = true; // Settings' "Light buttons when pressed": a drawn button lights while its key or controller button is held
    bool fullscreen_whole = true; // a game shown alone: at a whole multiple of its picture (true) or as large as fits
    int fast_speed = kDefaultFastSpeed; // fast-forward's speed for games started from now on (kFastSpeeds)
    std::string ds_layout = "auto"; // the Nintendo DS's two screens: "auto", "stacked" or "side" (games started from now on)
    bool sgb_border = true;       // Red and Blue as a Super Game Boy: with its border (true), or the colours alone at 160x144
    bool center_reminder_off = false; // "Don't show again" on the Pokémon Center reminder before a GameCube game with a Game Boy Advance
    std::string shelf = "all"; // the cartridge row's shelf: "all" or a console id of games.json ("gb", "gba", "gc", ...)
};

// Loads config.json. Returns false when onboarding is needed:
//  - the file does not exist (first launch): `out` holds the defaults;
//  - the file cannot be parsed: it is moved aside as config.json.broken-<timestamp>,
//    `err` says so and `out` holds the defaults;
//  - the profile name is missing or invalid: `out` holds the values that were
//    loaded, so onboarding only asks for the name.
bool load_config(const fs::path& file, Config* out, std::string* err);
bool save_config(const fs::path& file, const Config& c, std::string* err);

// Trims the name and checks it: not empty, at most kProfileNameMax characters.
enum class NameCheck { Ok, Empty, TooLong };
NameCheck check_profile_name(const std::string& utf8, std::string* trimmed);
size_t utf8_length(const std::string& s);

} // namespace pv::app
