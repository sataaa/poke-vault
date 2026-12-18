#include "PlayedLine.hpp"

#include <algorithm>

#include "BadgeCase.hpp"

namespace pv::app::played {

namespace {

std::string fill(std::string pattern, const std::string& value) {
    const size_t at = pattern.find("{}");
    if (at != std::string::npos) pattern.replace(at, 2, value);
    return pattern;
}

} // namespace

When when(const std::string& at, const std::string& today) {
    When w;
    const std::string date = badges::short_date(at, false);
    if (date.empty()) return w;
    const std::string day = at.substr(0, 10);
    const bool timed = at.size() >= 16 && at[10] == ' ' && at[13] == ':';
    if (day == today || day == badges::day_before(today)) {
        w.day = day == today ? Day::Today : Day::Yesterday;
        if (timed) w.text = at.substr(11, 5);
        return w;
    }
    w.day = Day::Date;
    w.text = date;
    if (today.size() < 4 || day.compare(0, 4, today, 0, 4) != 0) w.text += " " + day.substr(0, 4);
    return w;
}

std::string time(int hours, int minutes, const std::string& hours_minutes, const std::string& minutes_only) {
    hours = std::max(0, hours);
    minutes = std::max(0, minutes);
    hours += minutes / 60;
    minutes %= 60;
    if (hours == 0) return fill(minutes_only, std::to_string(minutes));
    return fill(fill(hours_minutes, std::to_string(hours)), std::to_string(minutes));
}

} // namespace pv::app::played
