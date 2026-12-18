// How a save's last play and play time are said on the shelf, the stage and the Saves page: the
// days as the achievements panel says them, the play time in hours and minutes.
#pragma once

#include <string>

namespace pv::app::played {

// When a save was last played ("2026-12-17 18:12", local, as the library stores it), against
// `today` ("2026-12-18"): today or yesterday with the time, the day ("16 Dec") in this year, the
// day with its year ("16 Dec 2025") in another. None: not such a time.
enum class Day { None, Today, Yesterday, Date };
struct When {
    Day day = Day::None;
    std::string text; // "18:12" (Today, Yesterday; empty when the time is not stored) or the date
};
When when(const std::string& at, const std::string& today);

// A play time with the string table's patterns: `hours_minutes` ("{}h {}m") from one hour,
// `minutes_only` ("{}m") under it. Minutes over 59 carry into the hours; negatives count as 0.
std::string time(int hours, int minutes, const std::string& hours_minutes, const std::string& minutes_only);

} // namespace pv::app::played
