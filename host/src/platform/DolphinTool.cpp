#include "DolphinTool.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>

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

bool dolphin_tool_args_isolated(const std::vector<std::string>& args) {
    if (args.empty()) return false;
    if (args[0] == "header") {
        for (const std::string& a : args)
            if (a == "-u" || a == "--user") return false; // it has none: an odd call
        return true;
    }
    for (size_t i = 1; i + 1 < args.size(); i++)
        if ((args[i] == "-u" || args[i] == "--user") && !args[i + 1].empty()) return true;
    return false;
}

std::vector<std::string> isolated_environment(const std::vector<std::string>& env, const std::string& roaming, const std::string& local) {
    auto is = [](const std::string& entry, const char* name) {
        const size_t n = std::char_traits<char>::length(name);
        if (entry.size() <= n || entry[n] != '=') return false;
        for (size_t i = 0; i < n; i++)
            if (std::toupper((unsigned char)entry[i]) != name[i]) return false;
        return true;
    };
    std::vector<std::string> out;
    for (const std::string& e : env)
        if (!is(e, "APPDATA") && !is(e, "LOCALAPPDATA")) out.push_back(e);
    out.push_back("APPDATA=" + roaming);
    out.push_back("LOCALAPPDATA=" + local);
    return out;
}

#ifdef _WIN32

namespace {

std::wstring quote_arg(const std::wstring& s) {
    std::wstring out = L"\"";
    size_t slashes = 0;
    for (wchar_t c : s) {
        if (c == L'\\') {
            slashes++;
            continue;
        }
        if (c == L'"') out.append(slashes * 2 + 1, L'\\');
        else out.append(slashes, L'\\');
        slashes = 0;
        out += c;
    }
    out.append(slashes * 2, L'\\');
    return out + L"\"";
}

std::atomic<unsigned> g_runs{0};

} // namespace

// The process's environment with APPDATA and LOCALAPPDATA inside `work`, as a sorted Unicode block.
static std::wstring tool_environment(const std::filesystem::path& work) {
    std::vector<std::string> env;
    if (wchar_t* block = GetEnvironmentStringsW()) {
        for (const wchar_t* p = block; *p; p += wcslen(p) + 1)
            if (*p != L'=') env.push_back(narrow(p)); // "=C:=C:\..." entries are the shell's
        FreeEnvironmentStringsW(block);
    }
    std::error_code ec;
    const std::filesystem::path roaming = work / "AppData" / "Roaming", local = work / "AppData" / "Local";
    std::filesystem::create_directories(roaming, ec);
    std::filesystem::create_directories(local, ec);
    std::vector<std::wstring> wide;
    for (const std::string& e : isolated_environment(env, path_utf8(roaming), path_utf8(local))) wide.push_back(widen(e));
    std::sort(wide.begin(), wide.end(), [](const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
    std::wstring out;
    for (const std::wstring& e : wide) out += e + L'\0';
    return out + L'\0';
}

ToolRun run_dolphin_tool(const std::filesystem::path& tool, const std::vector<std::string>& args, const std::filesystem::path& work,
                         unsigned timeout_ms, const std::function<bool()>& cancel) {
    ToolRun r;
    if (!dolphin_tool_args_isolated(args)) {
        r.error = "refused: DolphinTool without its own user folder";
        return r;
    }
    if (cancel && cancel()) {
        r.error = "cancelled";
        return r;
    }
    std::error_code ec;
    std::filesystem::create_directories(work, ec);
    std::wstring cmd = quote_arg(tool.wstring());
    for (const std::string& a : args) cmd += L" " + quote_arg(widen(a));
    const std::filesystem::path out_file =
        work / (L"tool-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++g_runs) + L".txt");
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE out_h = CreateFileW(out_file.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (out_h == INVALID_HANDLE_VALUE) {
        r.error = "cannot write " + path_utf8(out_file);
        return r;
    }
    // The child inherits its output file and nothing else of ours.
    SIZE_T attr_size = 0;
    InitializeProcThreadAttributeList(NULL, 1, 0, &attr_size);
    std::vector<unsigned char> attr_buf(attr_size);
    auto attrs = (LPPROC_THREAD_ATTRIBUTE_LIST)attr_buf.data();
    if (!InitializeProcThreadAttributeList(attrs, 1, 0, &attr_size) ||
        !UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &out_h, sizeof out_h, NULL, NULL)) {
        const DWORD e = GetLastError();
        CloseHandle(out_h);
        std::filesystem::remove(out_file, ec);
        r.error = "cannot limit DolphinTool's handles: " + win_error(e);
        return r;
    }
    HANDLE job = CreateJobObjectW(NULL, NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li = {};
    li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (job) SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li);
    STARTUPINFOEXW si = {};
    si.StartupInfo.cb = sizeof si;
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdOutput = out_h;
    si.StartupInfo.hStdError = out_h;
    si.lpAttributeList = attrs;
    std::wstring env = tool_environment(work);
    PROCESS_INFORMATION pi = {};
    const BOOL started =
        CreateProcessW(NULL, cmd.data(), NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT,
                       env.data(), tool.parent_path().c_str(), &si.StartupInfo, &pi);
    const DWORD start_error = GetLastError();
    DeleteProcThreadAttributeList(attrs);
    CloseHandle(out_h);
    if (!started) {
        if (job) CloseHandle(job);
        std::filesystem::remove(out_file, ec);
        r.error = "cannot start " + path_utf8(tool) + ": " + win_error(start_error);
        return r;
    }
    if (job) AssignProcessToJobObject(job, pi.hProcess);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    const ULONGLONG t0 = GetTickCount64();
    for (;;) {
        if (WaitForSingleObject(pi.hProcess, 50) == WAIT_OBJECT_0) break;
        const bool late = GetTickCount64() - t0 >= timeout_ms, cancelled = cancel && cancel();
        if (late || cancelled) {
            if (job) TerminateJobObject(job, 1);
            TerminateProcess(pi.hProcess, 1);
            WaitForSingleObject(pi.hProcess, 5000);
            r.error = cancelled ? "cancelled" : "DolphinTool did not finish within " + std::to_string(timeout_ms / 1000) + " s and was ended";
            break;
        }
    }
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    if (job) CloseHandle(job);
    r.code = code;
    r.output = read_text(out_file);
    std::filesystem::remove(out_file, ec);
    r.ok = r.error.empty() && code == 0;
    if (r.error.empty() && code != 0) r.error = "DolphinTool ended with " + std::to_string(code);
    return r;
}

#else

ToolRun run_dolphin_tool(const std::filesystem::path&, const std::vector<std::string>& args, const std::filesystem::path&, unsigned,
                         const std::function<bool()>&) {
    ToolRun r;
    r.error = dolphin_tool_args_isolated(args) ? "DolphinTool needs Windows" : "refused: DolphinTool without its own user folder";
    return r;
}

#endif

} // namespace pv::platform
