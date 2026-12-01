#ifdef _WIN32
#include <share.h>
#endif
#include "Log.hpp"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <mutex>

namespace pv::platform {

namespace {
std::mutex g_mutex;
FILE* g_file = nullptr;
std::filesystem::path g_path;
} // namespace

void log_open(const std::filesystem::path& file) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_file) fclose(g_file);
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
#ifdef _WIN32
    g_file = _wfsopen(file.c_str(), L"ab", _SH_DENYNO); // readable while the host runs
#else
    g_file = fopen(file.c_str(), "ab");
#endif
    g_path = file;
}

void log_close() {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_file) fclose(g_file);
    g_file = nullptr;
}

std::filesystem::path log_path() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_path;
}

void log_line(const char* fmt, ...) {
    char msg[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);

    using namespace std::chrono;
    auto now = system_clock::now();
    std::time_t t = system_clock::to_time_t(now);
    int ms = (int)(duration_cast<milliseconds>(now.time_since_epoch()).count() % 1000);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char stamp[32];
    snprintf(stamp, sizeof stamp, "%04d-%02d-%02d %02d:%02d:%02d.%03d", tm.tm_year + 1900, tm.tm_mon + 1,
             tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, ms);

    std::lock_guard<std::mutex> lock(g_mutex);
    FILE* out = g_file ? g_file : stderr;
    fprintf(out, "%s %s\n", stamp, msg);
    fflush(out);
}

} // namespace pv::platform
