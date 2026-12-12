#include "Unpack.hpp"

#include <algorithm>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "Fs.hpp"
#include "Win32Util.hpp"
#endif

namespace pv::platform {

#ifdef _WIN32

namespace {

std::wstring quote(const std::wstring& s) { return L"\"" + s + L"\""; }

} // namespace

UnpackOutcome unpack_archive(const std::filesystem::path& archive, const std::filesystem::path& dest, int strip,
                             const std::vector<std::string>& members, const std::atomic<bool>& cancel,
                             const std::function<void()>& tick, int timeout_seconds) {
    UnpackOutcome out;
    wchar_t sys[MAX_PATH] = {};
    GetSystemDirectoryW(sys, MAX_PATH);
    const std::filesystem::path tar = std::filesystem::path(sys) / L"tar.exe";
    if (!std::filesystem::exists(tar)) {
        out.detail = "Windows has no tar.exe at " + path_utf8(tar);
        return out;
    }
    std::wstring cmd = quote(tar.wstring()) + L" -x -f " + quote(archive.wstring()) + L" -C " + quote(dest.wstring());
    if (strip > 0) cmd += L" --strip-components " + std::to_wstring(strip);
    for (const std::string& m : members) cmd += L" " + quote(widen(m));

    // What tar says goes to a file beside the destination, for the Details box.
    const std::filesystem::path log = dest.parent_path() / (dest.filename().wstring() + L".unpack.txt");
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE log_h = CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    HANDLE job = CreateJobObjectW(NULL, NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li = {};
    li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (job) SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li);

    STARTUPINFOW si = {sizeof si};
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = NULL;
    si.hStdOutput = log_h != INVALID_HANDLE_VALUE ? log_h : NULL;
    si.hStdError = si.hStdOutput;
    PROCESS_INFORMATION pi = {};
    const BOOL started = CreateProcessW(NULL, cmd.data(), NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, dest.c_str(), &si, &pi);
    const DWORD start_error = GetLastError();
    if (log_h != INVALID_HANDLE_VALUE) CloseHandle(log_h);
    if (!started) {
        if (job) CloseHandle(job);
        out.detail = "cannot start tar.exe: " + win_error(start_error);
        return out;
    }
    if (job) AssignProcessToJobObject(job, pi.hProcess);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    const ULONGLONG deadline = GetTickCount64() + (ULONGLONG)std::max(0, timeout_seconds) * 1000;
    for (;;) {
        const bool late = GetTickCount64() >= deadline;
        if (cancel || late) {
            if (job) TerminateJobObject(job, 1);
            TerminateProcess(pi.hProcess, 1);
            WaitForSingleObject(pi.hProcess, 5000);
            (cancel ? out.cancelled : out.timed_out) = true;
            break;
        }
        if (WaitForSingleObject(pi.hProcess, 100) != WAIT_TIMEOUT) break;
        if (tick) tick();
    }
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    if (job) CloseHandle(job);
    std::string said = read_text(log);
    std::error_code ec;
    std::filesystem::remove(log, ec);
    if (out.cancelled) {
        out.detail = "cancelled";
        return out;
    }
    if (out.timed_out) {
        out.detail = "tar.exe did not finish within " + std::to_string(timeout_seconds) + " s and was ended";
        return out;
    }
    out.ok = code == 0;
    if (!out.ok) {
        while (!said.empty() && (said.back() == '\n' || said.back() == '\r')) said.pop_back();
        out.detail = "tar.exe ended with " + std::to_string(code) + (said.empty() ? std::string() : ": " + said.substr(0, 2000));
    }
    return out;
}

#else

UnpackOutcome unpack_archive(const std::filesystem::path&, const std::filesystem::path&, int, const std::vector<std::string>&,
                             const std::atomic<bool>&, const std::function<void()>&, int) {
    return {false, false, "unpacking needs Windows"};
}

#endif

} // namespace pv::platform
