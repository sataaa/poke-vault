#include "Fs.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace pv::platform {

std::string read_text(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return std::string();
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

std::vector<uint8_t> read_bytes(const fs::path& p, bool* ok) {
    std::ifstream f(p, std::ios::binary);
    if (ok) *ok = (bool)f;
    if (!f) return {};
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

bool write_file_atomic(const fs::path& target, const void* data, size_t size, std::string* err) {
    std::error_code ec;
    fs::create_directories(target.parent_path(), ec);
    fs::path tmp = target;
    tmp += ".tmp";
#ifdef _WIN32
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        if (err) *err = "cannot create " + path_utf8(tmp) + " (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    const uint8_t* p = (const uint8_t*)data;
    size_t done = 0;
    bool ok = true;
    while (done < size) {
        DWORD chunk = (DWORD)std::min<size_t>(size - done, 1u << 20), wrote = 0;
        if (!WriteFile(h, p + done, chunk, &wrote, NULL) || wrote == 0) {
            ok = false;
            break;
        }
        done += wrote;
    }
    ok = ok && FlushFileBuffers(h);
    CloseHandle(h);
    if (!ok) {
        if (err) *err = "cannot write " + path_utf8(tmp) + " (error " + std::to_string(GetLastError()) + ")";
        DeleteFileW(tmp.c_str());
        return false;
    }
    if (!MoveFileExW(tmp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        if (err) *err = "cannot replace " + path_utf8(target) + " (error " + std::to_string(GetLastError()) + ")";
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
#else
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) {
            if (err) *err = "cannot create " + tmp.string();
            return false;
        }
        f.write((const char*)data, (std::streamsize)size);
        f.flush();
        if (!f) {
            if (err) *err = "cannot write " + tmp.string();
            fs::remove(tmp, ec);
            return false;
        }
    }
    fs::rename(tmp, target, ec);
    if (ec) {
        if (err) *err = "cannot replace " + target.string() + ": " + ec.message();
        fs::remove(tmp, ec);
        return false;
    }
    return true;
#endif
}

bool write_text_atomic(const fs::path& target, const std::string& text, std::string* err) {
    return write_file_atomic(target, text.data(), text.size(), err);
}

fs::path local_app_data() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
    if (n == 0 || n >= sizeof(buf) / sizeof(buf[0])) return fs::temp_directory_path();
    return fs::path(std::wstring(buf, n));
#else
    const char* home = getenv("HOME");
    return home ? fs::path(home) / ".local" / "share" : fs::temp_directory_path();
#endif
}

fs::path exe_dir() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(NULL, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
    return fs::path(std::wstring(buf, n)).parent_path();
#else
    std::error_code ec;
    return fs::current_path(ec);
#endif
}

std::string path_utf8(const fs::path& p) {
    auto s = p.u8string();
    return std::string(s.begin(), s.end());
}

fs::path path_from_utf8(const std::string& s) {
#if defined(__cpp_char8_t)
    return fs::path(std::u8string(s.begin(), s.end()));
#else
    return fs::u8path(s);
#endif
}

static std::tm local_now() {
    std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    return tm;
}

std::string timestamp_compact() {
    std::tm tm = local_now();
    char buf[32];
    snprintf(buf, sizeof buf, "%04d%02d%02d-%02d%02d%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour,
             tm.tm_min, tm.tm_sec);
    return buf;
}

std::string timestamp_human() {
    std::tm tm = local_now();
    char buf[32];
    snprintf(buf, sizeof buf, "%04d-%02d-%02d %02d:%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour,
             tm.tm_min);
    return buf;
}

} // namespace pv::platform
