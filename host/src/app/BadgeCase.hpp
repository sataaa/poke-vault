// The Badge Case: the selected game's achievements in a panel on the left edge. Its rules, apart
// from any drawing: which rows show and in what order, a game's ribbon (beaten, completed,
// mastered), the frame each badge gets, the day groups of a game whose unlock times are known in
// this run (never kept), the panel's sizes, and the
// tab on the stage (kept clear of the handhelds only when that costs no handheld a size step).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "AchievementProgress.hpp"
#include "Stage.hpp"
#include "UnlockDates.hpp"

namespace pv::app::badges {

using cheevos::Achievement;
using cheevos::AchType;
using cheevos::GameProgress;

// --- what the list shows

enum class Show { All, Missing, Unlocked };
// The type toggles, ANDed with Show (none set: every type).
constexpr unsigned kMissable = 1, kProgression = 2, kWin = 4;
// In the menu's order. Unlocked first is the default, as on a game's page on RetroAchievements.
enum class Sort { UnlockedFirst, SetOrder, Newest, Points, Rarest, ByType, Count };
const char* sort_id(Sort s);              // for config.json: "unlocked", "order", "newest", "points", "rarest", "type"
Sort sort_from_id(const std::string& id); // unknown: UnlockedFirst (also "set", which older versions wrote without a choice)

bool shown_by(const Achievement& a, Show show, unsigned types);
// How many of each type pass Show (for the toggles' counts).
int type_count(const GameProgress& g, Show show, AchType type);
// The set says what some achievements are for (progression, win, missable).
bool has_types(const GameProgress& g);
// The answer carried the players' share: some value that is not the service's default of 100.
bool has_rarity(const GameProgress& g);
// The sorts offered for this game (Rarest only with rarity).
std::vector<Sort> sorts_for(const GameProgress& g);
// Whether a sort can be picked now: Newest first only for a game whose unlock times the service gave
// in this run (it shows greyed otherwise, with its reason).
bool sort_enabled(Sort s, const dates::GameDates* d);
// The sort the list uses: the one chosen, or Unlocked first when it is not offered or not usable now (the
// choice itself is kept).
Sort sort_in_use(Sort chosen, const GameProgress& g, const dates::GameDates* d);

// One line of the list: an achievement (its index in the game's list), or a group's header.
struct Entry {
    int index = -1;    // -1: a header
    std::string group; // a header's key: "today", "yesterday", "day:2026-12-14", "nodate",
                       // "type:progression", "type:win_condition", "type:missable", "type:"
                       // (the panel adds "subset", "empty" and "choose" for the subsets' sections)
    int set = 0;       // 0: the game's own set; k: its k-th subset (the panel's subsets' sections)
};
// `today`: the local day, "2026-12-17"; `d`: the game's times known in this run. Newest first (only
// with the service's times, else Unlocked first) groups by the unlock's day (Today, Yesterday, each
// earlier day, then "Date not known" for an unlock the times do not cover); By type groups
// Progression, Win, Missable, then the others. Other sorts have no headers. Locked achievements sort
// last in Newest first, in set order, under no header.
std::vector<Entry> list_rows(const GameProgress& g, Show show, unsigned types, Sort sort, const std::string& today,
                             const dates::GameDates* d = nullptr);
// The day before "YYYY-MM-DD" (empty when it is not one).
std::string day_before(const std::string& day);

// Type to jump: the next achievement row after `from` (round the list) whose title starts with
// `prefix` (ASCII letters and digits, case ignored); `from` itself counts when `again` is false
// (a longer prefix keeps the row it is on when it still matches). -1: none.
int jump_to(const std::vector<Entry>& rows, const GameProgress& g, const std::string& prefix, int from, bool again);

// --- a game's progress

using cheevos::Ribbon;
using cheevos::ribbon_of;
// The first locked progression achievement in set order (-1: none, or the game is beaten).
int next_step(const GameProgress& g);

// The frame a badge gets: none (locked, its picture grey with a padlock), silver (softcore), gold
// with a star notch (hardcore), or the mode's frame dashed with a clock (seen in the log, the
// service not asked since).
enum class Frame { Locked, Softcore, Hardcore, PendingSoftcore, PendingHardcore };
Frame frame_of(const Achievement& a);

// "2026-12-17 21:04" -> "17 Dec 21:04" (`time`) or "17 Dec"; "" when it is not such a time.
std::string short_date(const std::string& at, bool time);

// --- sizes (physical px of the page)

struct PanelLayout {
    double w = 0;                          // clamp(34 % of the page, 440, 600)
    double header = 0, progress = 0;       // the header band, the progress block
    double control = 0;                    // each of the two control rows
    double list = 0;                       // what is left for the list
    double row = 0, badge = 0, ring = 0;   // a row, its badge, the progress ring
    double title_px = 0, desc_px = 0, small_px = 0; // the row's title, its description, chips and notes
    bool chip_words = false;               // the type toggles show their words too (wide panels)
};
// The panel from `top` to `bottom` of a page `page_w` wide, at layout scale `u` and display scale
// `display`. Badges never below 48 px; text never below the floor.
PanelLayout panel_layout(double page_w, double top, double bottom, double u, double display);
// Reference sizes the panel's text is drawn at.
constexpr double kTitleRef = 21, kDescRef = 17, kSmallRef = 17;

// --- the tab on the left edge

struct TabRect {
    double x = 0, y = 0, w = 0, h = 0;
};
// The tab: 58x230 reference px on the left edge at the Pokédex dock's height; `medal_only`: a
// 40x48 medal in the bottom-left corner of the hint band.
TabRect tab_rect(double page_w, double page_h, double u, double display, bool medal_only);
// Where the hint bar starts: right of the tab, 16 reference px from it.
double hint_left(const TabRect& tab, double u);
// The stage keeps a gutter for the full tab only when no handheld loses a size step by it
// (`dock`: the Pokédex dock kept clear on the right). Else the tab shrinks to the medal.
bool tab_fits_stage(const std::vector<ScreenShape>& shapes, int focus, double page_w, double page_h, double top,
                    const StageRect& dock, const StageRect& tab);
// The part of the stage the full tab keeps clear (with an 8 px gap beside it).
StageRect tab_keep_clear(const TabRect& tab, double u);

// --- keys

// Ctrl+A toggles the panel (taken from the games like Ctrl+M), but not while a text field has the
// keys (there it selects all).
bool toggle_key(unsigned shortcuts, bool text_field);

} // namespace pv::app::badges
