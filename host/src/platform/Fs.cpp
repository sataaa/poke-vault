#include "Fs.hpp"

#include <algorithm>
#include <atomic>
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

namespace {
std::atomic<uint64_t> g_reads{0}, g_read_bytes{0};
}

std::vector<uint8_t> read_bytes(const fs::path& p, bool* ok) {
    std::ifstream f(p, std::ios::binary);
    if (ok) *ok = (bool)f;
    if (!f) return {};
    std::vector<uint8_t> out((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    g_reads++;
    g_read_bytes += out.size();
    return out;
}

ReadCount read_count() { return ReadCount{g_reads.load(), g_read_bytes.load()}; }

bool read_tail(const fs::path& p, uint64_t max, std::vector<uint8_t>* out) {
    out->clear();
    std::ifstream f(p, std::ios::binary | std::ios::ate);
    if (!f) return false;
    const std::streamoff size = f.tellg();
    if (size < 0) return false;
    const std::streamoff n = (std::streamoff)std::min<uint64_t>((uint64_t)size, max);
    f.seekg(size - n);
    out->resize((size_t)n);
    if (n > 0 && !f.read((char*)out->data(), n)) {
        out->clear();
        return false;
    }
    return true;
}

bool read_head(const fs::path& p, size_t n, std::vector<uint8_t>* out) {
    out->assign(n, 0);
    std::ifstream f(p, std::ios::binary);
    if (!f) {
        out->clear();
        return false;
    }
    f.read((char*)out->data(), (std::streamsize)n);
    out->resize((size_t)f.gcount());
    return true;
}

bool read_range(const fs::path& p, uint64_t at, size_t n, std::vector<uint8_t>* out) {
    out->clear();
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    f.seekg((std::streamoff)at);
    if (!f) return true; // past the end: nothing
    out->assign(n, 0);
    f.read((char*)out->data(), (std::streamsize)n);
    out->resize((size_t)f.gcount());
    return true;
}

namespace {
fs::path temporary_of(const fs::path& target) {
    fs::path tmp = target;
    tmp += ".tmp";
    return tmp;
}
} // namespace

bool write_temporary(const fs::path& target, const void* data, size_t size, std::string* err) {
    std::error_code ec;
    fs::create_directories(target.parent_path(), ec);
    const fs::path tmp = temporary_of(target);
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
    const DWORD code = ok ? 0 : GetLastError();
    CloseHandle(h);
    if (!ok) {
        if (err) *err = "cannot write " + path_utf8(tmp) + " (error " + std::to_string(code) + ")";
        DeleteFileW(tmp.c_str());
        return false;
    }
#else
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    if (!f) {
        if (err) *err = "cannot create " + tmp.string();
        return false;
    }
    f.write((const char*)data, (std::streamsize)size);
    f.flush();
    if (!f) {
        if (err) *err = "cannot write " + tmp.string();
        f.close();
        fs::remove(tmp, ec);
        return false;
    }
#endif
    return true;
}

bool replace_with_temporary_once(const fs::path& target, bool* held, std::string* err) {
    const fs::path tmp = temporary_of(target);
    if (held) *held = false;
#ifdef _WIN32
    if (MoveFileExW(tmp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    const DWORD code = GetLastError();
    if (held) *held = code == ERROR_ACCESS_DENIED || code == ERROR_SHARING_VIOLATION;
    if (err) *err = "cannot replace " + path_utf8(target) + " (error " + std::to_string(code) + ")";
    return false;
#else
    std::error_code ec;
    fs::rename(tmp, target, ec);
    if (ec && err) *err = "cannot replace " + target.string() + ": " + ec.message();
    return !ec;
#endif
}

bool replace_with_temporary(const fs::path& target, std::string* err) {
    for (int attempt = 0;; attempt++) { // a virus scanner or a backup program may hold it for a moment
        bool held = false;
        if (replace_with_temporary_once(target, &held, err)) return true;
        if (!held || attempt >= 9) return false;
#ifdef _WIN32
        Sleep(20);
#endif
    }
}

void remove_temporary(const fs::path& target) {
    std::error_code ec;
    fs::remove(temporary_of(target), ec);
}

bool write_file_atomic(const fs::path& target, const void* data, size_t size, std::string* err) {
    if (!write_temporary(target, data, size, err)) return false;
    if (replace_with_temporary(target, err)) return true;
    remove_temporary(target);
    return false;
}

FilesWritten write_files_together(const std::vector<FileChange>& changes, const ReplaceStep& replace) {
    FilesWritten out;
    struct Previous {
        bool there = false;
        std::vector<uint8_t> data;
    };
    std::vector<Previous> previous(changes.size());
    auto give_up = [&](size_t at) {
        out.failed = (int)at;
        for (const FileChange& c : changes) remove_temporary(c.target);
        return out;
    };
    for (size_t i = 0; i < changes.size() && changes.size() > 1; i++) { // one alone never has to be put back
        std::error_code ec;
        previous[i].there = fs::exists(changes[i].target, ec);
        bool ok = !ec;
        if (ok && previous[i].there) previous[i].data = read_bytes(changes[i].target, &ok);
        if (!ok) {
            out.error = "cannot read " + path_utf8(changes[i].target);
            return give_up(i);
        }
    }
    for (size_t i = 0; i < changes.size(); i++)
        if (!write_temporary(changes[i].target, changes[i].data.data(), changes[i].data.size(), &out.error)) return give_up(i);
    for (size_t i = 0; i < changes.size(); i++) {
        if (replace(changes[i].target, &out.error)) continue;
        for (size_t k = i; k-- > 0;) {
            const fs::path& target = changes[k].target;
            std::error_code ec;
            const bool back = previous[k].there ? write_temporary(target, previous[k].data.data(), previous[k].data.size()) &&
                                                      replace(target, nullptr)
                                                : (fs::remove(target, ec), !ec);
            if (!back) out.not_restored.push_back((int)k);
        }
        return give_up(i);
    }
    out.ok = true;
    return out;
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
