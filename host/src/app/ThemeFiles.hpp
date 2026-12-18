// Themes as folders: each theme is a sub-folder named after its id holding a theme.json (its name,
// its emblem, light or dark, and a colour for each role the widgets draw with) and, if it wants one,
// a mark.png emblem. The app's own themes are in <app folder>\themes; a player adds one by copying a
// folder into <data folder>\themes. A theme is data only: nothing in it runs, nothing is fetched.
//
// Every file is checked: its size, its JSON, each colour, its id and name, and the contrast of the
// text roles on their backgrounds. A theme that fails is left out and the reason is given; a theme
// asked for that is not there gives the default one. The Poké Ball theme is also built in, so the
// app has a theme even with no folder at all.
//
// No Windows and no Siv3D code, so the rules can be tested without a window.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace pv::app::themes {

namespace fs = std::filesystem;

inline constexpr size_t kMaxFile = 64 * 1024;      // theme.json
inline constexpr size_t kMaxPicture = 256 * 1024;  // mark.png
inline constexpr size_t kMaxThemes = 32;           // found in both folders together
inline constexpr size_t kMaxName = 24;             // code points
inline constexpr size_t kMaxId = 32;               // the folder name
inline constexpr size_t kMaxFolders = 64;          // folders looked at in each themes folder
inline constexpr int kMaxPictureSide = 512;        // mark.png, in pixels (read from its header before it is decoded)
inline constexpr double kMinTextContrast = 4.5;    // WCAG AA for the text roles
inline constexpr double kMinMutedContrast = 3.0;   // the muted roles (hints, secondary lines)
inline constexpr const char* kDefault = "pokeball";

// The emblem a theme draws: a Poké Ball, an Ultra Ball, or a plain disc of its accent (mark.png,
// when the folder has one, is drawn instead).
enum class Mark { PokeBall, UltraBall, Disc };

// The colour roles, in the order of their values (theme.json "colours" keys).
const std::vector<std::string>& roles();
int role_index(const std::string& role); // -1: no such role

struct ThemeFile {
    std::string id;   // its folder's name
    std::string name; // shown in Settings
    bool dark = false;
    Mark mark = Mark::Disc;
    std::vector<uint32_t> colours; // 0xRRGGBBAA, one per role
    bool builtin = false;          // from the app's own folder (or compiled in)
    fs::path folder;               // empty: compiled in
    fs::path picture;              // its mark.png; empty: none
    std::vector<uint8_t> picture_png; // that file's bytes, checked (a PNG of at most 512 x 512): decoded from here
    int defaulted = 0;             // roles the file left out (the default theme's colours)
    uint32_t colour(const std::string& role) const;
};

// The Poké Ball theme as compiled in: what the app shows with no theme folder at all.
const ThemeFile& fallback();

// A theme folder's name: 1 to kMaxId of a-z, 0-9, - and _.
bool valid_id(const std::string& id);
// "#RRGGBB" or "#RRGGBBAA" -> 0xRRGGBBAA; false when it is neither.
bool parse_colour(const std::string& s, uint32_t* out);
// WCAG contrast of two colours (their alpha is not looked at).
double contrast(uint32_t a, uint32_t b);
// A PNG's width and height from its header (signature and IHDR), without decoding it; false when
// the bytes are not a PNG.
bool png_size(const std::vector<uint8_t>& bytes, int* w, int* h);
// A theme from its theme.json text; false and `err` when it is refused.
bool parse_theme(const std::string& id, const std::string& text, ThemeFile* out, std::string* err);

// Folder names in reading order: runs of digits compare as numbers, so "mine2" comes before "mine10".
bool natural_less(const std::string& a, const std::string& b);

struct Found {
    std::vector<ThemeFile> themes;     // the app's own first, then the player's; the default is always there
    std::vector<std::string> problems; // why a folder was left out, one line each
};
// Every theme in the app's folder, then in the player's (either may be missing). A player theme with
// the id of one of the app's is left out.
Found load(const fs::path& app_dir, const fs::path& player_dir);

// The ids of the themes found, in their order.
std::vector<std::string> ids(const std::vector<ThemeFile>& found);
// The theme to show for a stored id: that id when it was found, else the default.
std::string theme_for(const std::vector<std::string>& found, const std::string& stored);
// Settings' theme row: Right (+1) the next one, Left (-1) the one before (the ends stay), Enter (0)
// the next one round.
std::string theme_step(const std::vector<std::string>& found, const std::string& id, int dir);

} // namespace pv::app::themes
