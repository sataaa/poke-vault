// Keys of the controls that offer a tooltip and are not found by their rectangle alone, in one
// place so that two never share one. The top 16 bits name the kind; the rest tell instances apart.
#pragma once

#include <cstdint>

namespace pv::ui::tipkey {

constexpr uint64_t kSpeaker = 0xAB05ull << 48;   // | the handheld's serial; also the badge's press key
constexpr uint64_t kShell = 0xAB20ull << 48;     // | the handheld's serial
constexpr uint64_t kQuickMute = 0xAB21ull << 48; // the top bar's sound button; also its press key
constexpr uint64_t kDock = 0xAB22ull << 48;      // the Pokédex in its dock
constexpr uint64_t kFrame = 0xAB23ull << 48;     // | the title strip's button (0 minimise, 1 maximise, 2 close)
constexpr uint64_t kNoCable = 0xAB24ull << 48;   // | the handheld's serial: its cable item, turned off
constexpr uint64_t kShelves = 0xAB25ull << 48;   // the top row's shelf switcher
constexpr uint64_t kSignInMark = 0xAB26ull << 48; // the top bar's RetroAchievements mark; also its press key
constexpr uint64_t kProfile = 0xAB27ull << 48;    // the profile badge showing its avatar alone (its name in the tip)
constexpr uint64_t kBadgeTab = 0xAB28ull << 48;  // the achievements tab on the left edge; also its press key
constexpr uint64_t kBadgeCtl = 0xAB29ull << 48;  // | the achievements panel's control (its stop number)
constexpr uint64_t kSummaryToast = 0xAB2Aull << 48; // the toast summing up unlocks held in fullscreen; also its press key
constexpr uint64_t kDexTile = 0xAB2Bull << 48;   // | the species number: its tile in the Pokédex
constexpr uint64_t kDexSection = 0xAB2Cull << 48; // | the generation: its jump chip
constexpr uint64_t kGbaRestart = 0xAB2Dull << 48; // | the handheld's serial: the Game Boy Advance's restart button; also its press key
constexpr uint64_t kNoFast = 0xAB2Eull << 48;    // | the handheld's serial: its fast-forward item, turned off

constexpr bool same_kind(uint64_t a, uint64_t b) { return (a >> 48) == (b >> 48); }

} // namespace pv::ui::tipkey
