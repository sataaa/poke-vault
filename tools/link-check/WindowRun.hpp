// What every window check stands on: PokeVault.exe started on a desktop of its own with a data folder of the
// check's, its host.log, its pictures and its end. A check, or a family of them, derives from WindowRun and
// plays in scene(); the options are read in window.cpp.
#pragma once

#include "Common.hpp"
#include "Png.hpp"
#include "app/Json.hpp"
#include "platform/RetroArchCommands.hpp"

#include <cstdarg>
#include <cwctype>

struct WindowOptions {
    std::string what;
    fs::path app, data, out, save_a, save_b, runtime, reference_app, roms, gen2_saves, gold, gift;
    fs::path gen3_saves; // gen3: --gen3-saves DIR with firered\firered-center.srm and leafgreen\leafgreen-center.srm
    fs::path root, runtime_from, silver; // the journey: its fresh root, the offline runtime folder, Silver's save
    // menus: the two games joined by the cable, and the window's inside (at this size the old
    // background drawing turned the first glyphs of the menu labels into solid boxes)
    std::string pair = "pokegold,pokecrystal";
    int width = 1910, height = 1060;
    bool games = false;
    bool no_pad = false; // n64: no test channel is expected (no verified firewall rule here)
    int seconds = 40;
    std::string scenes;                // shelves: only these scenes (a,b)
    std::string mode = "battle-start"; // gen2-link: battle-start | battle | trade-battle
    int runs = 1;                      // gen2-link: starts in a row
    bool no_trace = false;             // gen2-link, journey: --no-trace: the app's relay writes no trace
    int late_console = 0;              // gen2-link: --late-console S: one side uses its console S seconds after the other (both seated)
    int late_side = 0;                 // gen2-link: --late-side 0|1: which one is late (0 Gold, 1 Silver)
    bool real_desktop = false;         // gamecube-gba: --real-desktop: the app on the user's own desktop, where keys can be pressed
    fs::path script;                   // script: --script FILE, the steps of one free run (see script_file())
    std::string chain;                 // script: --chain a,b,c: the --then-open steps
    std::string chain2;                // script: --chain2 a,b: the steps of the second and later starts (default: --chain)
    std::string app_args;              // script: --app-args "...": more options for the app (e.g. --play pokered)
    fs::path seed;                     // script: --seed DIR: a data folder copied in before the first start
    std::string config_set;            // script: --config k=v,k=v: set in config.json before each start (v raw JSON or a word)
    std::string shots;                 // script: --shots a,b: picture only after these steps (default: every step but wait-*)
    std::string imports;               // script: --import id=FILE;id=FILE: each save imported into that game's cartridge
    bool size_given = false;           // --size was given (script: the page's size)
    std::string exports;               // script: --export id=FILE;id=FILE: each cartridge's save exported into --out at the end
};

inline std::string text_of(const fs::path& p) {
    const auto b = read_file(p);
    return std::string(b.begin(), b.end());
}

// The identity of a file: a replaced file is a new one.
inline uint64_t file_id(const fs::path& p) {
    const HANDLE h = CreateFileW(p.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    BY_HANDLE_FILE_INFORMATION info = {};
    GetFileInformationByHandle(h, &info);
    CloseHandle(h);
    return (uint64_t)info.nFileIndexHigh << 32 | info.nFileIndexLow;
}

class WindowRun {
public:
    explicit WindowRun(const WindowOptions& o) : o(o) {}
    virtual ~WindowRun() = default;

    int run() {
        fs::create_directories(o.out);
        m_log.open(o.out / ("window-" + o.what + ".txt"));
        try {
            prepare();
            scene();
        } catch (const std::exception& e) {
            say("FAIL window %s: %s", o.what.c_str(), e.what());
            end_app();
            say("kept: %s and %s", o.data.string().c_str(), o.out.string().c_str());
            return 1;
        }
        return 0;
    }

protected:
    virtual void scene() = 0;

    const WindowOptions& o;
    std::ofstream m_log;
    app::DataPaths paths{{}};
    HANDLE m_job = NULL, m_process = NULL;
    DWORD m_pid = 0;
    HDESK m_desk = NULL;
    std::string m_red, m_blue; // save ids of the imported saves
    std::vector<uint8_t> m_last;          // the last picture, BGRA
    int m_last_w = 0, m_last_h = 0;
    std::vector<uint8_t> m_seed_library; // when set, each fresh profile starts with this library (a finished ROMs scan)
    bool m_own_appdata = false;           // the app (and its games) get their own APPDATA under the data folder
    fs::path m_roms_override;             // when set: the ROMs folder the app reads instead of --roms
    bool m_confirm_close = true;          // muted runs close without the confirmation (stage turns it on once)
    size_t m_log_from = 0;                // how long host.log was when the app last started: its lines come after
    int m_strip = -1;                     // the title strip of the app last started, in pixels (-1: not known yet)
    int m_frozen_strip = 0;               // the title strip of the app of the last frozen() picture
    fs::path m_runtime_override;          // the journey's fresh install, while the app runs on it
    bool m_watch_app = false;             // waits fail at once when the app ended by itself (the journey)

    // While m_watch_app: the app started last must still run.
    void require_app_running() {
        if (!m_watch_app || !m_process) return;
        if (WaitForSingleObject(m_process, 0) == WAIT_TIMEOUT) return;
        DWORD code = 0;
        GetExitCodeProcess(m_process, &code);
        throw Failure("PokeVault.exe ended by itself (code " + std::to_string(code) + ")");
    }

    void say(const char* format, ...) {
        char buf[3000];
        va_list args;
        va_start(args, format);
        vsnprintf(buf, sizeof buf, format, args);
        va_end(args);
        printf("%s\n", buf);
        fflush(stdout);
        m_log << buf << "\n";
        m_log.flush();
    }

    void prepare() {
        paths.root = o.data / "PokeVault";
        std::error_code ec;
        require(!fs::exists(o.data) || fs::is_empty(o.data, ec), "the data folder " + o.data.string() + " is not empty");
        fs::create_directories(paths.root);
        std::string config = "{\"uiSounds\":false,\"uiVolume\":0,\"gameVolume\":0,\"stadiumVolume\":0}";
        const std::string profile =
            "{\"version\":1,\"profileName\":\"Tester\",\"setupDone\":true,\"uiSounds\":false,\"uiVolume\":0,\"gameVolume\":0,\"stadiumVolume\":0}";
        if (o.what != "onboarding" && o.what != "journey") config = profile; // the journey goes through setup
        std::ofstream(paths.config(), std::ios::binary) << config;
    }

    // Starts PokeVault.exe on the hidden desktop and waits for its window.
    HWND start(const std::wstring& given, const fs::path& app_dir = {}) {
        const fs::path app = app_dir.empty() ? o.app : app_dir;
        const bool roms = !m_roms_override.empty() || (!o.roms.empty() && o.what != "roms" && o.what != "journey");
        const std::wstring options = roms ? after_scan(given) : given;
        if (!m_desk)
            m_desk = o.real_desktop ? OpenDesktopW(L"Default", 0, FALSE, DESKTOP_READOBJECTS | DESKTOP_ENUMERATE)
                                    : CreateDesktopW(L"pokevault-check", NULL, NULL, 0, GENERIC_ALL, NULL);
        require(m_desk != NULL, "cannot create a desktop");
        if (!m_job) {
            m_job = CreateJobObjectW(NULL, NULL);
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION li = {};
            li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            SetInformationJobObject(m_job, JobObjectExtendedLimitInformation, &li, sizeof li);
        }
        std::wstring env;
        wchar_t* all = GetEnvironmentStringsW();
        for (const wchar_t* p = all; *p; p += wcslen(p) + 1)
            if (_wcsnicmp(p, L"LOCALAPPDATA=", 13) != 0 && !(m_own_appdata && _wcsnicmp(p, L"APPDATA=", 8) == 0))
                env += std::wstring(p) + L'\0';
        FreeEnvironmentStringsW(all);
        env += L"LOCALAPPDATA=" + o.data.wstring() + L'\0';
        if (m_own_appdata) env += L"APPDATA=" + (o.data / "appdata").wstring() + L'\0';
        env += L'\0';
        std::wstring cmd = quoted((app / "PokeVault.exe").wstring()) + L" --runtime-dir " + quoted(runtime_dir().wstring()) + options;
        if (options.find(L"--mute") != std::wstring::npos)
            cmd += (m_confirm_close ? L" --confirm-close" : L"") + std::wstring(L" --data-dir ") + quoted(paths.root.wstring());
        // Every check but sgb and looks keeps Red and Blue on Gambatte, as they were tested before the Super Game
        // Boy colours (only a muted run with its own data folder takes the option). A script runs as a player
        // would; --app-args --no-sgb asks for Gambatte there.
        if (options.find(L"--mute") != std::wstring::npos && o.what != "sgb" && o.what != "looks" && o.what != "fullscreen" &&
            o.what != "fixes" && o.what != "controls" && o.what != "script" && o.what != "event-box")
            cmd += L" --no-sgb";
        // The cases that start games read them from the ROMs folder (the journey from the one setup stored).
        if (!m_roms_override.empty()) cmd += L" --roms-dir " + quoted(m_roms_override.wstring());
        else if (!o.roms.empty() && o.what != "roms" && o.what != "journey") cmd += L" --roms-dir " + quoted(o.roms.wstring());
        std::wstring desk = o.real_desktop ? L"winsta0\\default" : L"pokevault-check";
        {
            std::error_code ec;
            const auto size = fs::file_size(paths.host_log(), ec);
            m_log_from = ec ? 0 : (size_t)size;
        }
        STARTUPINFOW si = {sizeof si};
        si.lpDesktop = desk.data();
        PROCESS_INFORMATION pi = {};
        require(CreateProcessW(NULL, cmd.data(), NULL, NULL, FALSE, CREATE_UNICODE_ENVIRONMENT | CREATE_SUSPENDED, env.data(),
                               app.wstring().c_str(), &si, &pi),
                "cannot start PokeVault.exe");
        if (!m_job || !AssignProcessToJobObject(m_job, pi.hProcess)) {
            TerminateProcess(pi.hProcess, 1);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            throw Failure("cannot keep PokeVault.exe in a job, so its games could outlive this check");
        }
        ResumeThread(pi.hThread);
        CloseHandle(pi.hThread);
        m_process = pi.hProcess;
        m_pid = pi.dwProcessId;
        m_strip = -1;
        std::string narrow;
        for (wchar_t c : options) narrow += (char)c; // ASCII
        say("started PokeVault.exe%s (pid %lu)", narrow.c_str(), m_pid);
        const auto at = Clock::now();
        for (;;) {
            if (HWND w = window(); w && f_area(w) >= 320L * 240) {
                // --play starts nothing before the ROMs folder was looked through: the check's own waits for
                // the games count from the end of that first look.
                if (roms && options.find(L"--play ") != std::wstring::npos) wait_first_scan(180);
                return w;
            }
            require(WaitForSingleObject(m_process, 100) == WAIT_TIMEOUT, "PokeVault.exe ended before it showed a window");
            require(seconds_since(at) < 30, "no window after 30 s");
        }
    }

    // A --then-open list that opens with a fixed wait or a play-<id> waits for the first look through the
    // ROMs folder first (a full folder is hashed in 15 s and more on a fresh data folder): wait-scan put
    // in front of it.
    static std::wstring after_scan(const std::wstring& options) {
        const std::wstring key = L"--then-open ";
        const size_t at = options.find(key);
        if (at == std::wstring::npos) return options;
        const size_t first = at + key.size();
        const bool fixed_wait = options.compare(first, 5, L"wait-") == 0 && first + 5 < options.size() && iswdigit(options[first + 5]);
        if (!fixed_wait && options.compare(first, 5, L"play-") != 0) return options;
        return options.substr(0, first) + L"wait-scan," + options.substr(first);
    }

    // Until host.log says the first look through the ROMs folder ended (the app logs it once per start:
    // the files read, found as known from before, no folder chosen, or the folder not there).
    void wait_first_scan(int seconds) {
        const auto t0 = Clock::now();
        for (;;) {
            const std::string log = log_since_start();
            const size_t at = log.find("ROMs folder: first look done");
            if (at != std::string::npos) {
                const size_t eol = log.find('\n', at);
                say("  %s after %.1f s", log.substr(at, (eol == std::string::npos ? log.size() : eol) - at).c_str(), seconds_since(t0));
                return;
            }
            require(WaitForSingleObject(m_process, 0) == WAIT_TIMEOUT, "PokeVault.exe ended during the first look through the ROMs folder");
            require(seconds_since(t0) < seconds, "the first look through the ROMs folder did not end within " + std::to_string(seconds) + " s");
            Sleep(200);
        }
    }

    static long f_area(HWND w) {
        RECT r;
        return GetClientRect(w, &r) ? (long)r.right * r.bottom : 0;
    }

    HWND window() {
        struct Find {
            DWORD pid;
            HWND found = NULL;
            long area = 0;
        } f{m_pid};
        EnumDesktopWindows(
            m_desk,
            [](HWND w, LPARAM p) -> BOOL {
                auto* f = (Find*)p;
                DWORD pid = 0;
                GetWindowThreadProcessId(w, &pid);
                RECT r;
                if (pid == f->pid && IsWindowVisible(w) && GetWindow(w, GW_OWNER) == NULL && GetClientRect(w, &r) &&
                    (long)r.right * r.bottom > f->area) { // the biggest: Siv3D has small helper windows too
                    f->found = w;
                    f->area = (long)r.right * r.bottom;
                }
                return TRUE;
            },
            (LPARAM)&f);
        return f.found;
    }

    // A picture of the window as it draws itself. False when it is all one colour.
    bool capture(HWND w, const std::string& name) {
        RECT r;
        GetClientRect(w, &r);
        const int width = r.right, height = r.bottom;
        require(width > 0 && height > 0, "the window has no size");
        HDC screen = GetDC(w);
        HDC mem = CreateCompatibleDC(screen);
        BITMAPINFO bi = {};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB};
        void* bits = nullptr;
        HBITMAP bmp = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
        if (!bmp || !bits) {
            if (bmp) DeleteObject(bmp);
            DeleteDC(mem);
            ReleaseDC(w, screen);
            throw Failure("cannot make a picture of the window");
        }
        HGDIOBJ old = SelectObject(mem, bmp);
        const BOOL ok = PrintWindow(w, mem, PW_CLIENTONLY | 2 /* PW_RENDERFULLCONTENT */);
        GdiFlush();
        const uint8_t* px = (const uint8_t*)bits;
        std::vector<uint8_t> bgra(px, px + (size_t)width * height * 4);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        ReleaseDC(w, screen);
        for (size_t i = 3; i < bgra.size(); i += 4) bgra[i] = 255;
        m_last = bgra;
        m_last_w = width;
        m_last_h = height;
        pictures::write_png_bgra(o.out / (name + ".png"), bgra.data(), (uint32_t)width, (uint32_t)height, (uint32_t)width * 4);
        size_t differ = 0;
        for (size_t i = 4; i < bgra.size(); i += 4) differ += memcmp(&bgra[i], &bgra[0], 3) != 0;
        say("picture %s.png %dx%d%s", name.c_str(), width, height, ok ? "" : " (PrintWindow failed)");
        return ok && differ > bgra.size() / 400;
    }

    // Closes the window as its close box does and waits until every process of it ended.
    void close_normally(HWND w, int seconds) {
        PostMessageW(w, WM_CLOSE, 0, 0);
        wait_app_ended(seconds);
    }

    // Waits until the app ended by itself with code 0 and every process of it is gone.
    void wait_app_ended(int seconds) {
        require(WaitForSingleObject(m_process, seconds * 1000) == WAIT_OBJECT_0, "PokeVault.exe did not end after the close message");
        DWORD code = 1;
        GetExitCodeProcess(m_process, &code);
        CloseHandle(m_process);
        m_process = NULL;
        require(code == 0, "PokeVault.exe ended with code " + std::to_string(code));
        const auto at = Clock::now();
        JOBOBJECT_BASIC_ACCOUNTING_INFORMATION acc = {};
        do {
            QueryInformationJobObject(m_job, JobObjectBasicAccountingInformation, &acc, sizeof acc, NULL);
        } while (acc.ActiveProcesses > 0 && seconds_since(at) < 10 && (Sleep(50), true));
        require(acc.ActiveProcesses == 0, std::to_string(acc.ActiveProcesses) + " processes of the app are still running");
    }

    void end_app() {
        if (m_job) {
            TerminateJobObject(m_job, 1); // ends what is left of this program's own app and games, even
            CloseHandle(m_job);           // when another handle to the job keeps it open
            m_job = NULL;
        }
        if (m_process) CloseHandle(m_process);
        m_process = NULL;
    }

    void no_locks_left(bool sessions_too = true) {
        std::string err;
        const app::Json j = app::Json::parse(text_of(paths.library()), &err);
        require(err.empty() && j["locks"].size() == 0, "library.json still has a lock");
        std::error_code ec;
        for (const fs::path& dir : {paths.sessions(), paths.quarantine()})
            if (sessions_too || dir == paths.quarantine())
                require(!fs::exists(dir) || fs::is_empty(dir, ec), dir.string() + " is not empty");
    }

    // Every session in host.log ended clean and stored its saves.
    std::string sessions_in_log(int want) {
        std::istringstream log(text_of(paths.host_log()));
        std::string line, found;
        int n = 0;
        while (std::getline(log, line)) {
            if (line.find("session ended") == std::string::npos) continue;
            n++;
            found += "\n  " + line.substr(std::min<size_t>(24, line.size()));
            require(line.find("session ended (1, problem 0), committed=1") != std::string::npos, "a session did not end clean:" + found);
        }
        require(n == want, std::to_string(n) + " sessions ended, not " + std::to_string(want) + found);
        return found;
    }

    // The game runtime folder this check gives the app: its own, unless --runtime-dir names one.
    fs::path runtime_dir() const {
        if (!m_runtime_override.empty()) return m_runtime_override;
        return o.runtime.empty() ? o.data / "retroarch" : o.runtime;
    }

    // What the app last started wrote to host.log (not the lines of an earlier start).
    std::string log_since_start() const {
        const std::string t = text_of(paths.host_log());
        return m_log_from <= t.size() ? t.substr(m_log_from) : t;
    }

    // The app's title strip in pixels, as host.log gave it since the app started (0: an app without
    // one). Waited for once per start, 15 s at most.
    int strip_px() {
        if (m_strip >= 0) return m_strip;
        const auto t0 = Clock::now();
        for (;;) {
            const std::string t = log_since_start();
            const size_t at = t.rfind("window frame: inside ");
            if (at != std::string::npos) {
                const size_t strip = t.find("title strip ", at);
                if (strip != std::string::npos) return m_strip = atoi(t.c_str() + strip + 12);
            }
            // An app without a strip of its own shows its shelf without ever describing one.
            if (seconds_since(t0) > 15 || (seconds_since(t0) > 3 && t.find("shelf:") != std::string::npos)) {
                say("  (host.log describes no title strip: none)");
                return m_strip = 0;
            }
            Sleep(200);
        }
    }

    // Makes the page (the window's inside below the app's title strip) exactly w x h pixels.
    void resize_client(HWND w, int width, int height) {
        ShowWindow(w, SW_RESTORE);
        Sleep(300);
        RECT c{};
        int strip = 0;
        for (int attempt = 0; attempt < 4; attempt++) { // a window still settling may take the size late
            strip = strip_px();
            if (IsZoomed(w) || IsIconic(w)) { // the app may maximise itself late in its start
                ShowWindow(w, SW_RESTORE);
                Sleep(300);
            }
            RECT wr{};
            GetWindowRect(w, &wr);
            GetClientRect(w, &c);
            // The frame the system keeps around the inside (the app's own strip is in it).
            const int fx = (wr.right - wr.left) - c.right, fy = (wr.bottom - wr.top) - c.bottom;
            SetWindowPos(w, NULL, 0, 0, width + fx, height + strip + fy, SWP_NOZORDER | SWP_NOACTIVATE);
            Sleep(800);
            GetClientRect(w, &c);
            if (c.right == width && c.bottom == height + strip) break;
        }
        say("window inside: %ldx%ld (page %ldx%ld below a %d px title strip)", c.right, c.bottom, c.right, c.bottom - strip, strip);
        require(c.right == width && c.bottom == height + strip, "the window could not be made " + std::to_string(width) + "x" + std::to_string(height));
    }

    // A fresh profile for the next start (Animations on or off).
    void fresh_profile(bool animations) {
        std::error_code ec;
        fs::remove_all(paths.root, ec);
        fs::create_directories(paths.root);
        if (!m_seed_library.empty())
            std::ofstream(paths.library(), std::ios::binary).write((const char*)m_seed_library.data(), m_seed_library.size());
        std::ofstream(paths.config(), std::ios::binary)
            << "{\"version\":1,\"profileName\":\"Tester\",\"setupDone\":true,\"uiSounds\":false,\"uiVolume\":0,"
               "\"gameVolume\":0,\"stadiumVolume\":0,\"animations\":"
            << (animations ? "true" : "false") << "}";
    }

    std::vector<DWORD> job_pids() const {
        std::vector<uint8_t> buf(sizeof(JOBOBJECT_BASIC_PROCESS_ID_LIST) + 256 * sizeof(ULONG_PTR));
        auto* list = (JOBOBJECT_BASIC_PROCESS_ID_LIST*)buf.data();
        std::vector<DWORD> out;
        if (m_job && QueryInformationJobObject(m_job, JobObjectBasicProcessIdList, list, (DWORD)buf.size(), NULL))
            for (DWORD i = 0; i < list->NumberOfProcessIdsInList; i++) out.push_back((DWORD)list->ProcessIdList[i]);
        return out;
    }

    static bool is_retroarch(DWORD pid) {
        const HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!h) return false;
        wchar_t name[MAX_PATH] = {};
        DWORD n = MAX_PATH;
        const bool ok = QueryFullProcessImageNameW(h, 0, name, &n) != 0;
        CloseHandle(h);
        return ok && _wcsicmp(fs::path(name).filename().c_str(), L"retroarch.exe") == 0;
    }

    struct WinState {
        HWND w = NULL;
        DWORD pid = 0;
        RECT r{};
        bool visible = false, iconic = false;
        int alpha = 255;
        LONG_PTR style = 0, ex = 0;
        HWND owner = NULL;
    };

    static WinState state_of(HWND w) {
        WinState s;
        s.w = w;
        GetWindowThreadProcessId(w, &s.pid);
        GetWindowRect(w, &s.r);
        s.visible = IsWindowVisible(w) != FALSE;
        s.iconic = IsIconic(w) != FALSE;
        s.style = GetWindowLongPtrW(w, GWL_STYLE);
        s.ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
        s.owner = GetWindow(w, GW_OWNER);
        if (s.ex & WS_EX_LAYERED) {
            BYTE a = 255;
            DWORD flags = 0;
            COLORREF key = 0;
            if (GetLayeredWindowAttributes(w, &key, &a, &flags) && (flags & LWA_ALPHA)) s.alpha = a;
        }
        return s;
    }

    // A picture of one window (PrintWindow), BGRA.
    static bool window_picture(HWND w, std::vector<uint8_t>* bgra, int* width, int* height) {
        RECT r;
        if (!GetClientRect(w, &r) || r.right <= 0 || r.bottom <= 0) return false;
        *width = r.right;
        *height = r.bottom;
        HDC wdc = GetDC(w);
        HDC mem = CreateCompatibleDC(wdc);
        BITMAPINFO bi = {};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), *width, -*height, 1, 32, BI_RGB};
        void* bits = nullptr;
        HBITMAP bmp = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
        bool ok = false;
        if (bmp && bits) {
            HGDIOBJ old = SelectObject(mem, bmp);
            ok = PrintWindow(w, mem, PW_CLIENTONLY | 2) != FALSE;
            GdiFlush();
            const uint8_t* px = (const uint8_t*)bits;
            bgra->assign(px, px + (size_t)*width * *height * 4);
            for (size_t i = 3; i < bgra->size(); i += 4) (*bgra)[i] = 255;
            SelectObject(mem, old);
        }
        if (bmp) DeleteObject(bmp);
        DeleteDC(mem);
        ReleaseDC(w, wdc);
        return ok;
    }

    std::vector<WinState> live_games(HWND owner) const {
        struct Result {
            HWND owner;
            std::vector<WinState> windows;
        } result{owner, {}};
        EnumDesktopWindows(m_desk, [](HWND w, LPARAM param) -> BOOL {
            auto& found = *reinterpret_cast<Result*>(param);
            const auto state = state_of(w);
            if (state.owner == found.owner && state.visible && state.alpha > 0 && is_retroarch(state.pid))
                found.windows.push_back(state);
            return TRUE;
        }, reinterpret_cast<LPARAM>(&result));
        return result.windows;
    }

    static size_t count_of(const std::string& text, const std::string& what) {
        size_t n = 0;
        for (size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + what.size())) n++;
        return n;
    }

    // The command and pad ports host.log gives a game with --test-pads (its latest start).
    // The config a game of the app runs with: the test channel is only for one without achievements.
    fs::path session_cfg_file(const std::string& instance) const { return paths.sessions() / instance / "retroarch.cfg"; }

    void test_ports(const std::string& instance, uint16_t* cmd, uint16_t* pad) {
        const std::string t = text_of(paths.host_log());
        const size_t p = t.rfind("[" + instance + "] test channel: command port "); // the latest start's
        require(p != std::string::npos, instance + " has no test channel");
        unsigned c = 0, d = 0;
        require(sscanf(t.c_str() + p + instance.size() + 3, "test channel: command port %u, pad port %u", &c, &d) == 2,
                "cannot read the test ports of " + instance);
        *cmd = (uint16_t)c;
        *pad = (uint16_t)d;
    }


    // The page with the games' own windows put in where they are (RetroArch's, Dolphin's TV and Game Boy
    // Advance): every visible window of another process the app's window owns.
    void picture_with_games(HWND w, const std::string& name) {
        const bool host_ok = capture(w, name + "-host");
        std::vector<uint8_t> comp = m_last;
        POINT origin{0, 0};
        ClientToScreen(w, &origin);
        struct All {
            HWND owner;
            DWORD pid;
            std::vector<WinState> v;
        } all{w, m_pid, {}};
        EnumDesktopWindows(
            m_desk,
            [](HWND h, LPARAM p) -> BOOL {
                auto& a = *(All*)p;
                const WinState s = state_of(h);
                if (s.owner == a.owner && s.visible && s.alpha > 0 && s.pid != a.pid) a.v.push_back(s);
                return TRUE;
            },
            (LPARAM)&all);
        for (const WinState& g : all.v) {
            std::vector<uint8_t> gpx;
            int pw = 0, ph = 0;
            if (!window_picture(g.w, &gpx, &pw, &ph)) continue;
            const int left = g.r.left - origin.x, top = g.r.top - origin.y;
            for (int y = 0; y < ph; y++)
                for (int x = 0; x < pw; x++) {
                    const int cx = left + x, cy = top + y;
                    if (cx < 0 || cy < 0 || cx >= m_last_w || cy >= m_last_h) continue;
                    memcpy(&comp[((size_t)cy * m_last_w + cx) * 4], &gpx[((size_t)y * pw + x) * 4], 4);
                }
        }
        pictures::write_png_bgra(o.out / (name + ".png"), comp.data(), (uint32_t)m_last_w, (uint32_t)m_last_h, (uint32_t)m_last_w * 4);
        require(host_ok, "the picture " + name + " is empty");
    }
};

int window_script(const WindowOptions& o); // window_script.cpp
