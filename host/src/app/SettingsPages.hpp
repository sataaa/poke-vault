// The Settings page as an options screen: a column of categories on the left, the chosen
// category's settings on the right. LB/RB (and Up/Down in the column) change the category; the
// keys go into its settings with Right or Enter and come back with Esc or B. Each category fits a
// 1280x720 window. Pure rules, no drawing.
#pragma once

#include <optional>
#include <string>
#include <vector>

namespace pv::app::settings {

enum class Category { General, Display, Controls, Folders, Runtime, Achievements, Count };
constexpr int kCategories = (int)Category::Count;
// Its id in host.log and the checks' tokens ("general", "display", "controls", "folders",
// "runtime", "achievements").
const char* category_id(Category c);
std::optional<Category> category_from_id(const std::string& id);
// LB/RB: the category before (-1) or after (+1); the ends stay (as the Pokédex's generations).
Category step(Category c, int dir);

// Every setting, and the category it is found in.
enum class Setting {
    ProfileName, Theme, UiSounds, Animations, AppVolume, FastSpeed, Licences, // General
    ShowControls, FullscreenPicture, SgbBorder, DsLayout,              // Display
    Controller, ButtonMap, ResetButtons, LightButtons,                 // Controls
    SavesFolder, RomsFolder,                                           // Folders
    GameRuntime, Cores, Firewall, GbaBios, RuntimeCredits,             // Game runtime & BIOS
    RaAccount, RaHardcore, RaTrainerCard, RaOnShelf,                   // RetroAchievements
    Count
};
const char* setting_id(Setting s); // for host.log
Category category_of(Setting s);
std::vector<Setting> settings_in(Category c);

// The rows the keys stop on in a category that has rows (General, Display, Controls, Folders):
// each row's place is fixed; the Game runtime and RetroAchievements categories walk their buttons
// instead (rows() is empty for them).
enum class Row {
    ProfileName, Theme, UiSounds, Animations, AppVolume,
    ShowControls, FullscreenPicture, SgbBorder,
    Controller, Map0, Map1, Map2, Map3, Map4, Map5, Map6, Map7, ResetButtons,
    SavesFolder, RomsFolder,
    Licences, // General's last row (after the others so their numbers stay)
    LightButtons, // Controls' "Light buttons when pressed", under the controller row
    DsLayout, // Display's last row: the Nintendo DS's two screens
    FastSpeed, // General: fast-forward's speed, under the volume
    Count
};
constexpr int kRows = (int)Row::Count;
std::vector<Row> rows(Category c);
// Whether Left and Right change the row's value (a choice, a switch, a slider, the two columns of
// the button table) rather than going back to the column of categories.
bool row_takes_sides(Row r);

// --- the keys
struct Focus {
    Category category = Category::General;
    bool in_pane = false; // on the category's settings (else on the column of categories)
    int row = 0;          // the row (rows(category)[row]) while in_pane
};
enum class Key { Up, Down, Left, Right, Enter, Back, Home, End, Prev, Next };
struct Step {
    Focus focus;
    bool to_tabs = false;     // the keys go up to the page tabs
    bool activate = false;    // Enter on a row
    int adjust = 0;           // Left (-1) or Right (+1) on a row that takes them
    bool category_changed = false;
};
// One key on the page. A category with buttons in place of rows (rows() empty) takes the keys
// itself once they are in its pane; only Prev/Next and Back are answered here then.
Step key(Focus f, Key k);

// --- the layout, in reference pixels (a 1920x1080 page)
constexpr double kWidth = 1344;         // the page's content, centred
constexpr double kColumnW = 300;        // the column of categories
constexpr double kPaneGap = 40;         // between the column and the pane
constexpr double kTop = 30;             // the heading's top, from the content's top
constexpr double kRowsTop = 96;         // the first row's top (the category's title above it)
constexpr double kCategoryH = 60, kCategoryGap = 10;
constexpr double kRowH = 76, kRowGap = 12;
constexpr double kSlimRowH = 56;        // a switch row where a category is tight (Controls' "Light buttons when pressed")
constexpr double kNoteH = 24;           // a muted note line under a row
constexpr double kMapHeadH = 52, kMapRowH = 52, kMapRowGap = 8, kResetH = 66;
struct Columns {
    double x = 0;      // the content's left edge
    double list_w = 0; // the column of categories
    double pane_x = 0, pane_w = 0;
};
Columns columns(double page_w);
// The height a category's settings take (from the content's top, the heading included), with a
// note under the controller row when no controller is connected, and the BIOS note in its lines.
// The Game runtime category as when it is ready (installed, the firewall rule set), the most it
// shows in its ordinary state; a failure with its details open may take more and scrolls.
struct State {
    bool no_controllers = false;
    int bios_note_lines = 1;
    bool firewall_line = false; // a line under the firewall row (missing, stale or declined)
    bool runtime_busy = false;  // a download or check under way: the progress and its buttons
};
double pane_height(Category c, const State& s);
// The room the page gives its content (reference px), for a page `page_h` physical px high at
// layout scale `u`: the top bar (and the top row while games run) above it, the hint band below.
double room(double page_h, double u, double display, bool running);

} // namespace pv::app::settings
