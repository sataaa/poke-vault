// link-check window: PokeVault.exe itself, on a desktop of its own that nobody sees, with
// LOCALAPPDATA pointing at a test folder. It takes pictures of the window and closes it
// with the normal close message, as a click on its close box does.
//
//   onboarding   only a config.json that turns the sounds off: the first start
//   runtime      a profile, no game runtime: the setup step, Settings -> Game runtime and
//                Settings, with the window at 1280x720 (--runtime-dir: show that install instead);
//                nothing may be written to the runtime folder without a press of Download
//   firewall     a profile and a pretended firewall (--firewall-stub: no prompt, no rule is changed):
//                the firewall setup step as it opens, after the prompt was declined, refused and
//                accepted, and the Game runtime page with the rule missing, set and stale (1280x720)
//   motion       a profile, the UI clock in fixed steps and stopped at set times (--ui-step, --ui-freeze):
//                a tab change pictured before, halfway and after, and the new tab opened directly;
//                halfway must blend the two pages, after must equal the direct picture, and with
//                Animations off the change must be a cut. With --games (Red and Blue in <app>\games):
//                Red and Blue started and joined by a cable, pictured at set times of the start;
//                with --reference-app the same pictures of that app must match (the cart seat,
//                power on, shelf collapse and cable plug kept), but for the selected cart's lift
//   settings     a profile, Settings with --settings-walk (the keyboard focus goes through every row):
//                at 1280x720 (the smallest window) and 1920x720 every row must be reached and be fully
//                visible while focused, the ROMs folder and Game runtime rows among them
//   roms         a profile and --roms (the player's ROMs folder, only read): with no ROMs folder the
//                "Choose your ROMs folder" card; a folder of hard links (under --out) to one supported dump
//                and one other revision shows one cart and "Not recognised (1)" naming the file and the
//                game it resembles; the whole --roms folder at 1280x720 shows the leftmost carts with an
//                edge fade on the right only. Nothing in --roms may change, and no file of a ROM's size
//                may appear in the data folder
//   link         a copy of a data folder, --play pokered,pokeblue --link pokered,pokeblue
//                (link, stadium, interrupt and motion --games read the games from --roms)
//   stadium      a copy of a data folder, --play pokestadium --pak <the save in Red's cartridge>
//   interrupt    Stadium with Red's save in port 1 and Blue's in port 2, in a copy of a data folder
//                (--from: Stadium's own save, Red's and Blue's are stored), or in an empty library that
//                imports --save-a into Red and --save-b into Blue as a player does (only the two carts).
//                While the closing app stores the saves, this program holds one of the files
//                open without allowing it to be replaced (the app tries again for 200 ms), sees
//                the file before it replaced, and ends the app. The next start must finish the
//                storing. Nothing in the app is changed for this.
//
// Each case refuses a data folder that is not empty, and stops when PokeVault.exe or a game is
// running already; it never closes a program it did not start.
#include "Common.hpp"

#include <cstdarg>

#include "StadiumSteps.hpp"
#include "app/Json.hpp"

namespace {

struct WindowOptions {
    std::string what;
    fs::path app, data, out, from, save_a, save_b, runtime, reference_app, roms;
    bool games = false;
    int seconds = 40;
    int block = 3; // interrupt: the file held open, 2 = port 1, 3 = port 2 (1 is Stadium's own save)
};

int usage_window(const char* why) {
    fprintf(stderr,
            "%s\nusage: link-check window onboarding|runtime|firewall|motion|settings|roms|link|stadium|interrupt --app DIR --data-dir DIR --out DIR\n"
            "                  [--from DATA_DIR] [--save-a RED.sav --save-b BLUE.sav] [--seconds N] [--block 2|3]\n"
            "                  [--runtime-dir DIR] [--games [--reference-app DIR]] [--roms DIR]\n",
            why);
    return 2;
}

std::string text_of(const fs::path& p) {
    const auto b = read_file(p);
    return std::string(b.begin(), b.end());
}

// The identity of a file: a replaced file is a new one.
uint64_t file_id(const fs::path& p) {
    const HANDLE h = CreateFileW(p.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    BY_HANDLE_FILE_INFORMATION info = {};
    GetFileInformationByHandle(h, &info);
    CloseHandle(h);
    return (uint64_t)info.nFileIndexHigh << 32 | info.nFileIndexLow;
}

class WindowCheck {
public:
    explicit WindowCheck(const WindowOptions& o) : o(o) {}

    int run() {
        fs::create_directories(o.out);
        m_log.open(o.out / ("window-" + o.what + ".txt"));
        try {
            prepare();
            if (o.what == "interrupt") interrupt();
            else if (o.what == "runtime") runtime();
            else if (o.what == "firewall") firewall();
            else if (o.what == "motion") motion();
            else if (o.what == "settings") settings();
            else if (o.what == "roms") roms();
            else plain();
        } catch (const std::exception& e) {
            say("FAIL window %s: %s", o.what.c_str(), e.what());
            end_app();
            say("kept: %s and %s", o.data.string().c_str(), o.out.string().c_str());
            return 1;
        }
        return 0;
    }

private:
    const WindowOptions& o;
    std::ofstream m_log;
    app::DataPaths paths{{}};
    HANDLE m_job = NULL, m_process = NULL;
    DWORD m_pid = 0;
    HDESK m_desk = NULL;
    std::string m_red, m_blue, m_stadium; // save ids in the copied library
    std::vector<uint8_t> m_last;          // the last picture, BGRA
    int m_last_w = 0, m_last_h = 0;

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
        if (o.what == "runtime" || o.what == "firewall" || o.what == "motion" || o.what == "settings" || o.what == "roms") {
            config = profile;
        } else if (o.what == "interrupt" && o.from.empty()) {
            config = profile;
            const auto text = read_file(o.app / "games.json");
            std::string err;
            const auto catalog = app::parse_games_json(std::string(text.begin(), text.end()), &err);
            app::SaveLibrary library(paths);
            library.load(&err);
            library.set_installed(app::scan_install_root(o.app / "games", catalog).games);
            require(library.import_save("pokered", o.save_a, &m_red, &err) == app::SaveEdit::Ok, "cannot import " + o.save_a.string());
            require(library.import_save("pokeblue", o.save_b, &m_blue, &err) == app::SaveEdit::Ok, "cannot import " + o.save_b.string());
            m_stadium = library.cartridge_save("pokestadium");
        } else if (o.what != "onboarding") {
            require(fs::exists(o.from / "PokeVault" / "library.json"), "--from needs the data folder of a journey");
            fs::copy(o.from / "PokeVault", paths.root, fs::copy_options::recursive, ec);
            require(!ec, "cannot copy " + o.from.string() + ": " + ec.message());
            fs::remove_all(paths.logs(), ec);
            config = profile;
            app::SaveLibrary library(paths);
            std::string err;
            library.load(&err);
            m_red = library.cartridge_save("pokered");
            m_blue = library.cartridge_save("pokeblue");
            m_stadium = library.cartridge_save("pokestadium");
        }
        std::ofstream(paths.config(), std::ios::binary) << config;
    }

    // Starts PokeVault.exe on the hidden desktop and waits for its window.
    HWND start(const std::wstring& options, const fs::path& app_dir = {}) {
        const fs::path app = app_dir.empty() ? o.app : app_dir;
        if (!m_desk) m_desk = CreateDesktopW(L"pokevault-check", NULL, NULL, 0, GENERIC_ALL, NULL);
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
            if (_wcsnicmp(p, L"LOCALAPPDATA=", 13) != 0) env += std::wstring(p) + L'\0';
        FreeEnvironmentStringsW(all);
        env += L"LOCALAPPDATA=" + o.data.wstring() + L'\0';
        env += L'\0';
        std::wstring cmd = quoted((app / "PokeVault.exe").wstring()) + L" --runtime-dir " + quoted(runtime_dir().wstring()) + options;
        // The cases that start games read them from the ROMs folder.
        if (!o.roms.empty() && o.what != "roms") cmd += L" --roms-dir " + quoted(o.roms.wstring());
        std::wstring desk = L"pokevault-check";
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
        std::string narrow;
        for (wchar_t c : options) narrow += (char)c; // ASCII
        say("started PokeVault.exe%s (pid %lu)", narrow.c_str(), m_pid);
        const auto at = Clock::now();
        for (;;) {
            if (HWND w = window(); w && f_area(w) >= 320L * 240) return w;
            require(WaitForSingleObject(m_process, 100) == WAIT_TIMEOUT, "PokeVault.exe ended before it showed a window");
            require(seconds_since(at) < 30, "no window after 30 s");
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
        stadium::write_png_bgra(o.out / (name + ".png"), bgra.data(), (uint32_t)width, (uint32_t)height, (uint32_t)width * 4);
        size_t differ = 0;
        for (size_t i = 4; i < bgra.size(); i += 4) differ += memcmp(&bgra[i], &bgra[0], 3) != 0;
        say("picture %s.png %dx%d%s", name.c_str(), width, height, ok ? "" : " (PrintWindow failed)");
        return ok && differ > bgra.size() / 400;
    }

    // Closes the window as its close box does and waits until every process of it ended.
    void close_normally(HWND w, int seconds) {
        PostMessageW(w, WM_CLOSE, 0, 0);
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
            CloseHandle(m_job); // ends what is left of this program's own app and games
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
    fs::path runtime_dir() const { return o.runtime.empty() ? o.data / "retroarch" : o.runtime; }

    // Makes the window's inside exactly w x h pixels.
    void resize_client(HWND w, int width, int height) {
        ShowWindow(w, SW_RESTORE);
        Sleep(300);
        RECT r = {0, 0, width, height};
        AdjustWindowRectEx(&r, (DWORD)GetWindowLongPtrW(w, GWL_STYLE), FALSE, (DWORD)GetWindowLongPtrW(w, GWL_EXSTYLE));
        SetWindowPos(w, NULL, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
        Sleep(800);
        RECT c;
        GetClientRect(w, &c);
        say("window inside: %ldx%ld", c.right, c.bottom);
        require(c.right == width && c.bottom == height, "the window could not be made " + std::to_string(width) + "x" + std::to_string(height));
    }

    void runtime() {
        const fs::path rt = runtime_dir(), setup = fs::path(rt).concat("-setup");
        const bool given = !o.runtime.empty();
        HWND w = start(L" --open setup-runtime");
        Sleep(4000);
        require(capture(w, "runtime-setup-step"), "the setup step picture is empty");
        resize_client(w, 1280, 720);
        require(capture(w, "runtime-setup-step-720"), "the setup step picture is empty");
        close_normally(w, 30);
        w = start(L" --open game-runtime");
        Sleep(3000);
        resize_client(w, 1280, 720);
        Sleep(1000);
        require(capture(w, "runtime-page-720"), "the Game runtime page picture is empty");
        close_normally(w, 30);
        w = start(L" --open settings");
        Sleep(3000);
        resize_client(w, 1280, 720);
        Sleep(1000);
        require(capture(w, "settings-720"), "the Settings picture is empty");
        close_normally(w, 30);
        std::error_code ec;
        if (!given) require(!fs::exists(rt, ec) && !fs::exists(setup, ec), "something was written to the runtime folder without Download");
        else require(!fs::exists(setup, ec), "a check of an installed runtime wrote to " + setup.string());
        const std::string log = text_of(paths.host_log());
        require(log.find("game runtime: RetroArch") != std::string::npos, "host.log does not report the game runtime");
        say("PASS window runtime: setup step and Game runtime page pictured (1280x720), nothing downloaded or written%s",
            given ? " (installed runtime shown)" : "");
    }

    // The rows host.log says the Settings walk reached at this window size, once it went round
    // the page; each must have been fully visible.
    void settings_walk(HWND w, int width, int height) {
        resize_client(w, width, height);
        const std::string size = std::to_string(width) + "x" + std::to_string(height);
        const std::string tag = "settings walk " + size + " row ";
        const auto at = Clock::now();
        std::map<int, std::string> rows;
        int rounds = 0;
        for (;;) {
            require(seconds_since(at) < 40, "the Settings walk did not go round the page at " + size);
            Sleep(500);
            std::istringstream log(text_of(paths.host_log()));
            std::string line;
            rows.clear();
            rounds = 0;
            int last = -1;
            while (std::getline(log, line)) {
                const size_t p = line.find(tag);
                if (p == std::string::npos) continue;
                const int row = atoi(line.c_str() + p + tag.size());
                if (row < last) rounds++;
                last = row;
                if (rounds == 1) rows[row] = line.substr(p); // the first whole round after the resize settled
            }
            if (rounds >= 2) break;
        }
        require(rows.size() >= 20, size + ": the walk reached " + std::to_string(rows.size()) + " rows, not 20");
        require(rows.count(8) && rows.count(9), size + ": the ROMs folder row (8) or the Game runtime row (9) was not reached");
        for (const auto& [row, line] : rows) {
            say("  %s", line.c_str());
            require(line.find("fully visible") != std::string::npos, size + ": a focused row was cut off: " + line);
        }
        require(capture(w, "settings-walk-" + size), "the Settings picture is empty");
    }

    void settings() {
        HWND w = start(L" --open settings --settings-walk");
        Sleep(2000);
        settings_walk(w, 1280, 720); // the smallest window
        settings_walk(w, 1920, 720); // wide and low
        close_normally(w, 30);
        const std::string log = text_of(paths.host_log());
        require(log.find("settings row 8: ROMs folder") != std::string::npos && log.find("settings row 9: Game runtime") != std::string::npos,
                "host.log does not name the ROMs folder and Game runtime rows");
        say("PASS window settings: every Settings row (ROMs folder and Game runtime among them) reached by the keys and fully "
            "visible at 1280x720 and 1920x720");
    }

    // Pictures of one start of the app; true when host.log then holds `expect`.
    void firewall_picture(const std::wstring& options, const std::string& name, bool at_720, const std::string& expect) {
        std::error_code ec;
        fs::remove(paths.host_log(), ec);
        HWND w = start(options);
        Sleep(3000);
        if (at_720) {
            resize_client(w, 1280, 720);
            Sleep(1000);
        } else {
            Sleep(1500); // Continue is pressed after a second; the stubbed prompt answers 0.6 s later
        }
        require(capture(w, name), "the picture " + name + " is empty");
        close_normally(w, 30);
        const std::string log = text_of(paths.host_log());
        require(log.find("firewall: stubbed") != std::string::npos, "the firewall was not stubbed: a real prompt could have shown");
        require(log.find(expect) != std::string::npos, name + ": host.log does not say \"" + expect + "\"");
        say("  %s: host.log says \"%s\"", name.c_str(), expect.c_str());
    }

    void firewall() {
        firewall_picture(L" --open setup-firewall --firewall-stub missing,decline", "firewall-step", false, "firewall: rule missing");
        firewall_picture(L" --open setup-firewall-continue --firewall-stub missing,decline", "firewall-step-declined", false,
                         "firewall: add declined at the prompt");
        firewall_picture(L" --open setup-firewall-continue --firewall-stub missing,refuse", "firewall-step-refused", false,
                         "firewall: add not allowed");
        firewall_picture(L" --open setup-firewall-continue --firewall-stub missing,accept", "firewall-step-done", false, "firewall: add done");
        firewall_picture(L" --open setup-firewall --firewall-stub missing,decline", "firewall-step-720", true, "firewall: rule missing");
        firewall_picture(L" --open game-runtime --firewall-stub missing,decline", "firewall-page-missing-720", true, "firewall: rule missing");
        firewall_picture(L" --open game-runtime --firewall-stub ok,decline", "firewall-page-ok-720", true, "firewall: rule ok");
        firewall_picture(L" --open game-runtime --firewall-stub stale,decline", "firewall-page-stale-720", true, "firewall: rule stale");
        say("PASS window firewall: the step (start, declined, refused, done) and the page (missing, set, stale) pictured, stubbed");
    }

    // A fresh profile for the next start (Animations on or off).
    void fresh_profile(bool animations) {
        std::error_code ec;
        fs::remove_all(paths.root, ec);
        fs::create_directories(paths.root);
        std::ofstream(paths.config(), std::ios::binary)
            << "{\"version\":1,\"profileName\":\"Tester\",\"setupDone\":true,\"uiSounds\":false,\"uiVolume\":0,"
               "\"gameVolume\":0,\"stadiumVolume\":0,\"animations\":"
            << (animations ? "true" : "false") << "}";
    }

    // One start with the UI clock stopped at `freeze` seconds; its picture.
    std::vector<uint8_t> frozen(const std::wstring& options, double freeze, const std::string& name, bool animations = true,
                                const fs::path& app = {}) {
        fresh_profile(animations);
        wchar_t clock[64];
        swprintf(clock, 64, L" --ui-step 0.01 --ui-freeze %.2f", freeze);
        const HWND w = start(clock + options, app);
        // Taken before a game screen with no picture yet starts pulsing "Booting..." (after 2 s, on the wall clock).
        Sleep(1800);
        require(capture(w, name), "the picture " + name + " is empty");
        close_normally(w, 40);
        return m_last;
    }

    // Pixels (of 3 channels) that differ by more than `tolerance` in any channel.
    static size_t differing(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, int tolerance = 2) {
        if (a.size() != b.size()) return SIZE_MAX;
        size_t n = 0;
        for (size_t i = 0; i < a.size(); i += 4)
            for (int c = 0; c < 3; c++)
                if (std::abs((int)a[i + c] - (int)b[i + c]) > tolerance) {
                    n++;
                    break;
                }
        return n;
    }

    // The size of the box around the differing pixels.
    std::pair<int, int> differing_box(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, int tolerance) const {
        int x0 = m_last_w, y0 = m_last_h, x1 = -1, y1 = -1;
        for (int y = 0; y < m_last_h; y++)
            for (int x = 0; x < m_last_w; x++) {
                const size_t i = ((size_t)y * m_last_w + x) * 4;
                for (int c = 0; c < 3; c++)
                    if (std::abs((int)a[i + c] - (int)b[i + c]) > tolerance) {
                        x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
                        break;
                    }
            }
        return x1 < 0 ? std::pair{0, 0} : std::pair{x1 - x0 + 1, y1 - y0 + 1};
    }

    void motion() {
        const std::wstring change = L" --then-open saves@0.5";
        const auto old_page = frozen(change, 0.45, "tab-old");
        const auto mid = frozen(change, 0.58, "tab-mid");
        const auto after = frozen(change, 0.70, "tab-after");
        const auto direct = frozen(L" --open saves", 0.70, "tab-direct");
        const size_t all = old_page.size() / 4;
        const size_t pages = differing(old_page, direct), mid_old = differing(mid, old_page), mid_new = differing(mid, direct);
        const size_t after_new = differing(after, direct);
        // Where the two pages differ, a blended picture lies between them.
        size_t between = 0, changed = 0;
        for (size_t i = 0; i < old_page.size(); i += 4) {
            int a = 0, b = 0, m = 0;
            for (int c = 0; c < 3; c++) a += old_page[i + c], b += direct[i + c], m += mid[i + c];
            if (std::abs(a - b) < 60) continue;
            changed++;
            between += m > std::min(a, b) + 6 && m < std::max(a, b) - 6;
        }
        say("tab change: the pages differ in %zu of %zu pixels; halfway differs from the old page in %zu and from the new in %zu; "
            "%zu of %zu changed pixels lie between the pages; after the change %zu differ from the direct picture",
            pages, all, mid_old, mid_new, between, changed, after_new);
        require(pages > all / 50, "the two pages look the same: nothing to see");
        require(mid_old > pages / 4 && mid_new > pages / 4, "halfway shows one page, not both");
        require(between > changed / 2, "halfway is not a blend of the two pages");
        require(after_new <= all / 1000, "after 160 ms the picture is not the new page alone");
        const auto off_mid = frozen(change, 0.52, "tab-off-mid", false);
        const auto off_direct = frozen(L" --open saves", 0.52, "tab-off-direct", false);
        const size_t off = differing(off_mid, off_direct);
        say("Animations off: 20 ms after the change %zu pixels differ from the new page", off);
        require(off <= all / 1000, "with Animations off the tab change is not a cut");
        std::string games;
        if (o.games) {
            const std::wstring play = L" --play pokered,pokeblue --link pokered,pokeblue";
            int compared = 0;
            for (const double t : {0.05, 0.10, 0.13, 0.20, 0.29, 0.43, 0.50}) {
                char name[32];
                snprintf(name, sizeof name, "games-%03d", (int)std::lround(t * 1000));
                const auto now = frozen(play, t, name);
                if (o.reference_app.empty()) continue;
                const auto ref = frozen(play, t, std::string(name) + "-reference", true, o.reference_app);
                // The selected cart on the collapsing shelf now rises on a spring instead of a straight
                // ramp: the only change allowed, inside one cart-sized box. Everything else must match.
                const size_t d = differing(now, ref, 8);
                const auto [bw, bh] = differing_box(now, ref, 8);
                say("  %s: %zu of %zu pixels differ from the reference app, within a %dx%d box", name, d, all, bw, bh);
                require(d <= all / 50 && bw <= m_last_w / 5 && bh <= m_last_h / 3,
                        std::string(name) + " does not match the reference app beyond the selected cart's lift");
                compared++;
            }
            games = compared ? "; the start of two linked games matches the reference app at " + std::to_string(compared) + " moments"
                             : "; the start of two linked games pictured";
        }
        say("PASS window motion: the tab change blends both pages halfway and shows the new page alone after 160 ms; "
            "a cut with Animations off%s",
            games.c_str());
    }

    // host.log once it holds `what`, within `seconds`.
    std::string wait_log(const std::string& what, int seconds) {
        const auto at = Clock::now();
        for (;;) {
            const std::string log = text_of(paths.host_log());
            if (log.find(what) != std::string::npos) return log;
            require(seconds_since(at) < seconds, "host.log does not say \"" + what + "\" after " + std::to_string(seconds) + " s");
            Sleep(250);
        }
    }

    // Every file under `dir`: name, size and time, to see that nothing changed.
    static std::string listing(const fs::path& dir) {
        std::string s;
        std::error_code ec;
        for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            std::error_code e2;
            s += it->path().string() + " " + std::to_string(it->is_regular_file(e2) ? it->file_size(e2) : 0) + " " +
                 std::to_string(it->last_write_time(e2).time_since_epoch().count()) + "\n";
        }
        return s;
    }

    // The last line of host.log that starts with `prefix` after `tag` (empty when none).
    static std::string last_line(const std::string& log, const std::string& prefix) {
        std::istringstream in(log);
        std::string line, found;
        while (std::getline(in, line))
            if (const size_t p = line.find(prefix); p != std::string::npos) found = line.substr(p);
        return found;
    }

    void roms() {
        const std::string before = listing(o.roms);
        require(!before.empty(), o.roms.string() + " holds no files");
        // UX-R1: no ROMs folder yet.
        HWND w = start(L"");
        std::string log = wait_log("library: the Choose your ROMs folder card (no ROMs folder)", 20);
        Sleep(1500);
        require(capture(w, "roms-no-folder"), "the empty library picture is empty");
        resize_client(w, 1280, 720);
        require(capture(w, "roms-no-folder-720"), "the empty library picture is empty");
        close_normally(w, 30);
        say("  no ROMs folder: the Choose your ROMs folder card");

        // UX-R3: one supported dump and another revision of a game, as hard links under --out.
        const fs::path links = o.out / "roms-one-bad";
        std::error_code ec;
        fs::remove_all(links, ec);
        fs::create_directories(links);
        const char* good = "Pokemon - Red Version (USA, Europe) (SGB Enhanced).zip";
        const char* bad = "Pokemon - Crystal Version (USA, Europe).zip";
        for (const char* name : {good, bad})
            require(CreateHardLinkW((links / name).c_str(), (o.roms / name).c_str(), NULL) != 0,
                    std::string("cannot make a hard link to ") + name + " under " + links.string());
        fresh_profile(true);
        w = start(L" --roms-dir " + quoted(links.wstring()) + L" --open not-recognised");
        log = wait_log("not recognised: ", 30);
        Sleep(1500);
        require(capture(w, "roms-not-recognised"), "the Not recognised picture is empty");
        close_normally(w, 30);
        size_t listed = 0;
        for (size_t p = log.find("not recognised: "); p != std::string::npos; p = log.find("not recognised: ", p + 1)) listed++;
        const std::string line = last_line(log, "not recognised: ");
        say("  %s", line.c_str());
        require(listed == 1, std::to_string(listed) + " files listed as not recognised, not 1");
        require(line.find(bad) != std::string::npos && line.find("Looks like Pok\xC3\xA9mon Crystal Version") != std::string::npos,
                "the list does not name the file and the game it resembles");
        require(log.find("shelf: 1 cartridge(s)") != std::string::npos, "the shelf does not hold the one supported cart");
        fs::remove_all(links, ec);

        // UX-SH6: every game of the catalogue, at 1280x720.
        fresh_profile(true);
        w = start(L" --roms-dir " + quoted(o.roms.wstring()));
        wait_log("game(s), ", 90); // the scan finished
        resize_client(w, 1280, 720);
        Sleep(1500);
        require(capture(w, "roms-shelf-720"), "the shelf picture is empty");
        close_normally(w, 30);
        log = text_of(paths.host_log());
        const std::string shelf = last_line(log, "shelf: 8 cart(s) at 1280x720");
        say("  %s", shelf.c_str());
        require(!shelf.empty(), "host.log has no shelf of 8 carts at 1280x720");
        require(shelf.find(", 0 of ") != std::string::npos && shelf.find("edge fade right") != std::string::npos &&
                    shelf.find("left") == std::string::npos,
                "the first picture does not show the leftmost carts with an edge fade on the right only");

        // Nothing in the ROMs folder changed, and nothing of a ROM's size was written.
        require(listing(o.roms) == before, "something in " + o.roms.string() + " changed");
        for (auto it = fs::recursive_directory_iterator(o.data, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            std::error_code e2;
            require(!it->is_regular_file(e2) || it->file_size(e2) < 256 * 1024,
                    it->path().string() + " is as big as a ROM: nothing of a ROM may be written");
        }
        say("PASS window roms: the Choose your ROMs folder card with no folder; Not recognised (1) names the other revision and the "
            "game it resembles; 8 carts at 1280x720 start at the left with an edge fade on the right; the ROMs folder unchanged, "
            "no ROM bytes written");
    }

    void plain() {
        std::wstring options;
        int sessions = 0;
        if (o.what == "link") options = L" --play pokered,pokeblue --link pokered,pokeblue", sessions = 2;
        if (o.what == "stadium") options = L" --play pokestadium --pak " + wide(m_red), sessions = 1;
        std::vector<uint8_t> red_before;
        app::SaveLibrary reader(paths);
        std::string load_error;
        if (o.what == "stadium") {
            reader.load(&load_error);
            red_before = read_file(reader.canonical_path(m_red));
        }
        const HWND w = start(options);
        int good = 0;
        for (int t = 5; t <= o.seconds; t += 5) {
            Sleep(5000);
            char name[64];
            snprintf(name, sizeof name, "%s-%02ds", o.what.c_str(), t);
            good += capture(w, name);
        }
        require(good > 0, "every picture is empty");
        const std::string log = text_of(paths.host_log());
        if (o.what == "link")
            require(log.find("--link") == std::string::npos && log.find("link cable 1 plugged in") != std::string::npos &&
                        log.find("could not be connected") == std::string::npos,
                    "the cable was not plugged in (see host.log)");
        if (o.what == "stadium") require(log.find("--pak") == std::string::npos, "the Transfer Pak was refused (see host.log)");
        close_normally(w, 40);
        // Stadium checks the Game Pak in port 1 and writes to it, so the stored save has new bytes.
        if (o.what == "stadium")
            require(!red_before.empty() && read_file(reader.canonical_path(m_red)) != red_before,
                    "Red's save has no new bytes: Stadium did not use the cartridge in port 1");
        const std::string ended = sessions ? sessions_in_log(sessions) : "";
        no_locks_left();
        say("PASS window %s: %d pictures with content, closed by its close message, no process left, no lock%s", o.what.c_str(), good,
            ended.c_str());
    }

    void interrupt() {
        require(!m_red.empty() && !m_blue.empty() && !m_stadium.empty(), "the library has no Red, Blue or Stadium save");
        app::SaveLibrary reader(paths);
        std::string load_error;
        reader.load(&load_error);
        const fs::path files[3] = {reader.canonical_path(m_stadium), reader.canonical_path(m_red), reader.canonical_path(m_blue)};
        const std::string ids[3] = {m_stadium, m_red, m_blue};
        require(o.block == 2 || o.block == 3, "--block 2 or 3");
        const int held = o.block - 1, before = held - 1;
        require(fs::exists(files[held]), files[held].string() + " is not there");
        const HWND w = start(L" --play pokestadium --pak " + wide(m_red) + L"," + wide(m_blue));
        Sleep((DWORD)o.seconds * 1000);
        capture(w, "interrupt-before");
        std::vector<uint8_t> old_bytes[3];
        uint64_t old_id[3];
        for (int i = 0; i < 3; i++) old_bytes[i] = read_file(files[i]), old_id[i] = file_id(files[i]);
        // Reading is allowed, replacing and deleting are not.
        const HANDLE hold = CreateFileW(files[held].c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        require(hold != INVALID_HANDLE_VALUE, "cannot open " + files[held].string());
        PostMessageW(w, WM_CLOSE, 0, 0);
        const auto at = Clock::now();
        bool seen = false;
        while (!seen && seconds_since(at) < 40 && WaitForSingleObject(m_process, 0) == WAIT_TIMEOUT) {
            seen = file_id(files[before]) != old_id[before];
            if (!seen) Sleep(1);
        }
        if (seen) TerminateProcess(m_process, 99);
        WaitForSingleObject(m_process, 10000);
        const double after = seconds_since(at);
        // The game ends when its host is gone; the next start must not meet it.
        const auto ended_at = Clock::now();
        JOBOBJECT_BASIC_ACCOUNTING_INFORMATION acc = {};
        do {
            QueryInformationJobObject(m_job, JobObjectBasicAccountingInformation, &acc, sizeof acc, NULL);
        } while (acc.ActiveProcesses > 0 && seconds_since(ended_at) < 15 && (Sleep(50), true));
        require(acc.ActiveProcesses == 0, "Stadium kept running after its host was ended");
        CloseHandle(hold);
        CloseHandle(m_process);
        m_process = NULL;
        require(seen, "the file before the held one was never replaced, so the app did not get between two files");
        say("ended PokeVault.exe %.0f ms after the close message, right after %s was replaced and while %s was held", after * 1000,
            files[before].filename().string().c_str(), files[held].filename().string().c_str());

        // Half stored: library.json says so, and the working copies are still there.
        std::string err;
        const app::Json j = app::Json::parse(text_of(paths.library()), &err);
        require(err.empty(), "library.json cannot be read: " + err);
        std::vector<uint8_t> working[3];
        int storing = 0;
        for (int i = 0; i < 3; i++) {
            const app::Json& l = j["locks"][ids[i]];
            if (!l["storing"].as_bool(false)) continue;
            storing++;
            working[i] = read_file(platform::path_from_utf8(l["working"].as_string()));
            std::ofstream(o.out / ("working-" + ids[i] + ".sav"), std::ios::binary)
                .write((const char*)working[i].data(), (std::streamsize)working[i].size());
        }
        require(storing >= 2, "library.json does not mark the saves of the session as being stored");
        // Both cartridges were in the Transfer Paks: Stadium wrote to them, so they are stored with new bytes.
        for (int i = 1; i < 3; i++)
            require(!working[i].empty() && working[i] != old_bytes[i], ids[i] + " is not being stored with new bytes");
        require(file_id(files[held]) == old_id[held] && read_file(files[held]) == old_bytes[held], "the held file changed");
        for (int i = 0; i < held; i++)
            require(working[i].empty() || read_file(files[i]) == working[i], ids[i] + " was replaced, but not with the session's copy");
        for (int i = 0; i < 3; i++)
            say("  %s: %s, %s%s", ids[i].c_str(), working[i].empty() ? "not stored by this session" : "being stored",
                i < held ? "replaced" : "as before", working[i].empty() || working[i] == old_bytes[i] ? "" : ", new bytes");

        // The next start finishes it.
        const HWND again = start(L"");
        Sleep(8000);
        capture(again, "interrupt-next-start");
        close_normally(again, 30);
        const std::string log = text_of(paths.host_log());
        require(log.find("storing the saves of the last session was interrupted: finished now") != std::string::npos,
                "host.log does not say that the next start finished the storing");
        std::vector<fs::path> copies;
        for (int i = 0; i < 3; i++) {
            if (working[i].empty()) continue;
            require(read_file(files[i]) == working[i], ids[i] + " is not what the session stored");
            copies.push_back(platform::path_from_utf8(j["locks"][ids[i]]["working"].as_string()));
            require(!fs::exists(copies.back()), "the working copy " + copies.back().string() + " is still there");
        }
        // The session's folder (its copy of the ROM) stays until that game starts again, as after any end of the app.
        no_locks_left(false);
        say("PASS window interrupt (held file %d of 3): the next start finished the storing, every save is what the session "
            "stored, both cartridges with new bytes, no lock",
            o.block);
    }
};

} // namespace

int window_main(int argc, char** argv) {
    WindowOptions o;
    if (argc < 3) return usage_window("which window check?");
    o.what = argv[2];
    if (o.what != "onboarding" && o.what != "runtime" && o.what != "firewall" && o.what != "motion" && o.what != "link" &&
        o.what != "stadium" && o.what != "interrupt" && o.what != "settings" && o.what != "roms")
        return usage_window("unknown check");
    for (int i = 3; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--games") {
            o.games = true;
            continue;
        }
        if (i + 1 >= argc) return usage_window(("missing value or unknown option: " + a).c_str());
        else if (a == "--app") o.app = argv[++i];
        else if (a == "--data-dir") o.data = argv[++i];
        else if (a == "--out") o.out = argv[++i];
        else if (a == "--from") o.from = argv[++i];
        else if (a == "--seconds") o.seconds = atoi(argv[++i]);
        else if (a == "--block") o.block = atoi(argv[++i]);
        else if (a == "--save-a") o.save_a = argv[++i];
        else if (a == "--save-b") o.save_b = argv[++i];
        else if (a == "--runtime-dir") o.runtime = argv[++i];
        else if (a == "--reference-app") o.reference_app = argv[++i];
        else if (a == "--roms") o.roms = argv[++i];
        else return usage_window(("unknown option: " + a).c_str());
    }
    if (o.app.empty() || o.data.empty() || o.out.empty()) return usage_window("--app, --data-dir and --out are needed");
    if (o.seconds < 5 || o.seconds > 600) return usage_window("--seconds must be 5 to 600");
    if ((o.what == "link" || o.what == "stadium") && o.from.empty()) return usage_window("--from is needed");
    if ((o.what == "link" || o.what == "stadium" || o.what == "interrupt" || o.what == "roms" || (o.what == "motion" && o.games)) &&
        o.roms.empty())
        return usage_window("--roms is needed: the games are read from the ROMs folder");
    if (o.what == "interrupt" && o.from.empty() && (o.save_a.empty() || o.save_b.empty()))
        return usage_window("--from, or --save-a and --save-b, are needed");
    o.data = fs::absolute(o.data);
    o.out = fs::absolute(o.out);
    std::error_code ec;
    if (fs::exists(o.data) && !fs::is_empty(o.data, ec)) {
        fprintf(stderr, "the data folder %s is not empty\n", o.data.string().c_str());
        return 2;
    }
    if (const std::string running = running_user_programs(o.app); !running.empty()) {
        fprintf(stderr, "running:%s. Close it and start this again; nothing was closed.\n", running.c_str());
        return 2;
    }
    return WindowCheck(o).run();
}
