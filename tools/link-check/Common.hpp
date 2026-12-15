// What the checks of link-check's window mode share.
#pragma once

#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "Gen1Player.hpp"
#include "app/Gen1Save.hpp"
#include "app/SaveLibrary.hpp"
#include "platform/Log.hpp"

namespace fs = std::filesystem;
using namespace pv;
using linkplay::Clock;

inline std::vector<uint8_t> read_file(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
inline double seconds_since(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }


struct Failure : std::runtime_error {
    using std::runtime_error::runtime_error;
};
// The cartridges themselves cannot play this battle (see same_random_numbers).
struct Void : std::runtime_error {
    using std::runtime_error::runtime_error;
};
inline void require(bool ok, const std::string& what) {
    if (!ok) throw Failure(what);
}

// --- child processes

// Names of programs of the user's that must not run during a check.
// When they cannot be listed, that is said too: the check never passes by default.
inline std::string running_user_programs() {
    const std::vector<std::wstring> names = {L"PokeVault.exe", L"retroarch.exe"};
    std::string found;
    const HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (list == INVALID_HANDLE_VALUE) return " (the running programs cannot be listed)";
    PROCESSENTRY32W e = {sizeof e};
    for (BOOL ok = Process32FirstW(list, &e); ok; ok = Process32NextW(list, &e))
        for (const auto& n : names)
            if (_wcsicmp(e.szExeFile, n.c_str()) == 0) found += " " + fs::path(n).string() + " (pid " + std::to_string(e.th32ProcessID) + ")";
    CloseHandle(list);
    return found;
}


inline std::wstring quoted(std::wstring s) {
    if (!s.empty() && s.back() == L'\\') s += L'\\'; // or it would escape the quote
    return L"\"" + s + L"\"";
}
inline std::wstring wide(const std::string& s) /* ASCII */ { return std::wstring(s.begin(), s.end()); }
