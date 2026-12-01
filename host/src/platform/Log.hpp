// One UTF-8 log file per process (host.log). Thread-safe, printf-style.
#pragma once

#include <filesystem>
#include <string>

namespace pv::platform {

// Opens (appends to) the log file. Until then, lines go to stderr only.
void log_open(const std::filesystem::path& file);
void log_close();
void log_line(const char* fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;
std::filesystem::path log_path();

} // namespace pv::platform

#define PV_LOG(...) ::pv::platform::log_line(__VA_ARGS__)
