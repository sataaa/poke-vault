// link-check window script: a free run of the app (described in the list of window.cpp).
#include "WindowRun.hpp"
#include "RuntimePad.hpp"

#include <iomanip>
#include <set>

namespace {

class WindowScript : public WindowRun {
public:
    using WindowRun::WindowRun;

private:
    void scene() override { script(); }

    // script: a free run of the app that judges nothing; the pictures and host.log are for a person to look at.
    // Two forms, one of them per run:
    //   --chain a,b,c   one or more starts (--runs; --chain2 for the second and later) driven by --then-open
    //                   steps, each step pictured once it was logged (--shots a,b: only after those; default
    //                   every step but wait-*), the window at --size (WxH or max)
    //   --script FILE   one start described by a step file, pictured at marks the app logs (see script_file())
    // Both take --import id=FILE;id=FILE (saves put into those games' cartridges before the start), --config
    // k=v,k=v (set in config.json; the sounds stay off), --app-args "..." (more PokeVault.exe options),
    // --seed DIR (a data folder copied in) and --export id=FILE;id=FILE (the cartridges' saves exported into
    // --out at the end). The games get their own APPDATA under the data folder. host.log, the saves,
    // library.json and config.json are copied into --out.
    struct ScriptImport {
        std::string game;
        fs::path save;
        bool second = false; // kept beside the cartridge's save, not put in
    };

    static std::vector<std::pair<std::string, std::string>> script_pairs(const std::string& text, char sep) {
        std::vector<std::pair<std::string, std::string>> v;
        std::string item;
        for (size_t at = 0; at <= text.size(); at++) {
            if (at == text.size() || text[at] == sep) {
                const size_t eq = item.find('=');
                if (eq != std::string::npos) v.push_back({item.substr(0, eq), item.substr(eq + 1)});
                item.clear();
            } else item += text[at];
        }
        return v;
    }

    static std::vector<std::string> script_list(const std::string& text) {
        std::vector<std::string> v;
        std::string cur;
        for (char ch : text) {
            if (ch == ',') {
                if (!cur.empty()) v.push_back(cur);
                cur.clear();
            } else cur += ch;
        }
        if (!cur.empty()) v.push_back(cur);
        return v;
    }

    // The catalogue's games of `ids` as installed (all of them when `ids` is empty).
    std::vector<app::InstalledGame> script_installed(const std::set<std::string>& ids) {
        const auto text = read_file(o.app / "games.json");
        std::string err;
        std::vector<app::InstalledGame> installed;
        for (const auto& g : app::parse_games_json(std::string(text.begin(), text.end()), &err))
            if (ids.empty() || ids.count(g.id)) {
                app::InstalledGame ig;
                ig.game = g;
                installed.push_back(ig);
            }
        return installed;
    }

    // A fresh profile with the imports, the seed folder and the config keys (raw JSON values).
    void script_profile(const std::vector<ScriptImport>& imports, const std::vector<std::pair<std::string, std::string>>& config) {
        m_own_appdata = true;
        fresh_profile(true);
        if (!imports.empty()) {
            std::set<std::string> ids;
            for (const ScriptImport& im : imports) ids.insert(im.game);
            std::string err;
            app::SaveLibrary library(paths);
            library.load(&err);
            library.set_installed(script_installed(ids));
            for (const ScriptImport& im : imports) {
                std::string id;
                err.clear();
                require(library.import_save(im.game, im.save, &id, &err) == app::SaveEdit::Ok,
                        "cannot import " + im.save.string() + " into " + im.game + ": " + err);
                if (!im.second && library.cartridge_save(im.game) != id) library.swap(im.game, id);
                say("  imported %s into %s as %s%s", im.save.string().c_str(), im.game.c_str(), id.c_str(),
                    im.second ? " (beside the cartridge's save)" : " (in the cartridge)");
            }
        }
        if (!o.seed.empty()) {
            std::error_code ec;
            fs::copy(o.seed, paths.root, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
            require(!ec, "cannot copy the seed folder: " + ec.message());
        }
        script_config(config);
    }

    // Sets the keys in config.json (each value raw JSON, or a bare word taken as a string); the sounds stay off.
    void script_config(const std::vector<std::pair<std::string, std::string>>& config) {
        std::string err;
        app::Json j = app::Json::parse(text_of(paths.config()), &err);
        for (const auto& [k, v] : config) {
            std::string verr;
            const app::Json value = app::Json::parse(v, &verr);
            j.set(k, verr.empty() ? value : app::Json(v));
        }
        j.set("uiSounds", false);
        j.set("uiVolume", 0);
        j.set("gameVolume", 0);
        j.set("stadiumVolume", 0);
        std::ofstream(paths.config(), std::ios::binary) << j.dump();
    }

    void script_size(HWND w, const std::string& size) {
        if (size == "max") {
            PostMessageW(w, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
            for (const auto at = Clock::now(); !IsZoomed(w) && seconds_since(at) < 5;) Sleep(100);
            Sleep(600);
            return;
        }
        int sw = 0, sh = 0;
        if (sscanf(size.c_str(), "%dx%d", &sw, &sh) == 2) resize_client(w, sw, sh);
    }

    // The window with the games' own pictures put in (NAME.png, and NAME-host.png without them); none
    // once the window or the app is gone.
    void script_picture(HWND w, const std::string& name) {
        if (!IsWindow(w) || !m_process || WaitForSingleObject(m_process, 0) != WAIT_TIMEOUT) {
            say("  no picture %s: the window is gone", name.c_str());
            return;
        }
        try {
            picture_with_games(w, name);
            say("  picture %s.png (%zu game window(s) put in)", name.c_str(), live_games(w).size());
        } catch (const std::exception& e) {
            say("  no picture %s: %s", name.c_str(), e.what());
        }
    }

    // After the run: host.log (as host-<tag>.log), and with `last` the saves, library.json, config.json and the exports.
    void script_keep(const std::string& tag, bool last, const std::vector<std::pair<std::string, std::string>>& exports) {
        std::error_code ec;
        fs::copy_file(paths.host_log(), o.out / ("host" + tag + ".log"), fs::copy_options::overwrite_existing, ec);
        if (!last) return;
        fs::copy(paths.saves(), o.out / "saves-end", fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        fs::copy_file(paths.library(), o.out / "library-end.json", fs::copy_options::overwrite_existing, ec);
        fs::copy_file(paths.config(), o.out / "config-end.json", fs::copy_options::overwrite_existing, ec);
        if (exports.empty()) return;
        std::string err;
        app::SaveLibrary library(paths);
        library.load(&err);
        library.set_installed(script_installed({}));
        for (const auto& [game, file] : exports) {
            const std::string id = library.cartridge_save(game);
            err.clear();
            const auto r = id.empty() ? app::SaveEdit::NoSuchSave : library.export_save(id, o.out / file, &err);
            say("  exported %s's cartridge save (%s) to %s: %s %s", game.c_str(), id.empty() ? "none" : id.c_str(), file.c_str(),
                r == app::SaveEdit::Ok ? "ok" : "FAILED", err.c_str());
        }
    }

    void script() {
        if (!o.script.empty()) script_file();
        else script_chain();
    }

    std::vector<ScriptImport> script_option_imports() const {
        std::vector<ScriptImport> v;
        for (const auto& [game, file] : script_pairs(o.imports, ';')) v.push_back({game, fs::path(file), false});
        return v;
    }

    // --chain: wait-N, library, saves and settings write nothing to host.log, so their moment is reckoned from
    // the step before (the app runs the next step 3 s later, 0.4 s after a press, N s after wait-N); every
    // other step is waited for in host.log.
    void script_chain() {
        script_profile(script_option_imports(), script_pairs(o.config_set, ','));
        const std::vector<std::string> shots = script_list(o.shots);
        const bool games = o.app_args.find("--play") != std::string::npos;
        for (int run = 1; run <= std::max(1, o.runs); run++) {
            std::string chain = run > 1 && !o.chain2.empty() ? o.chain2 : o.chain;
            // As start() does it: a list that opens with a fixed wait or a play step waits for the scan first,
            // and wait-scan is then a step of its own (waited for in host.log).
            if (!o.roms.empty() && !chain.empty()) {
                const std::wstring w = after_scan(L"--then-open " + wide(chain));
                chain.clear();
                for (size_t i = 12; i < w.size(); i++) chain += (char)w[i]; // ASCII
            }
            const std::vector<std::string> steps = script_list(chain);
            if (run > 1) script_config(script_pairs(o.config_set, ','));
            std::wstring opts = L" --mute" + (o.app_args.empty() ? std::wstring() : L" " + wide(o.app_args));
            if (!steps.empty()) opts += L" --then-open " + wide(chain);
            const HWND w = start(opts);
            script_size(w, o.width == 9999 ? "max" : std::to_string(o.width) + "x" + std::to_string(o.height));
            const std::string pre = "r" + std::to_string(run) + "-";
            auto shot = [&](const std::string& name) {
                if (games) script_picture(w, pre + name);
                else if (IsWindow(w) && WaitForSingleObject(m_process, 0) == WAIT_TIMEOUT) capture(w, pre + name);
            };
            Sleep(2500);
            shot("00-start");
            std::map<std::string, size_t> seen;
            int n = 0;
            auto anchor = Clock::now();
            double gap = 0;
            for (const std::string& st : steps) {
                n++;
                const bool plain_wait = st.rfind("wait-", 0) == 0 && st != "wait-scan" && st.rfind("wait-shelf-", 0) != 0;
                const bool silent = plain_wait || st == "library" || st == "saves" || st == "settings";
                if (WaitForSingleObject(m_process, 0) != WAIT_TIMEOUT) break;
                if (silent) {
                    while (seconds_since(anchor) < gap) Sleep(50);
                    anchor = Clock::now();
                } else {
                    const size_t want = ++seen[st];
                    const bool long_wait = st == "wait-scan" || st.rfind("wait-shelf-", 0) == 0 || n == 1;
                    const double limit = long_wait ? std::max(o.seconds, 120) : gap + 8;
                    bool came = true;
                    while (count_of(log_since_start(), "--then-open " + st) < want) {
                        if (seconds_since(anchor) > limit || WaitForSingleObject(m_process, 0) != WAIT_TIMEOUT) {
                            came = false;
                            break;
                        }
                        Sleep(50);
                    }
                    if (!came) say("  step %s not logged; going on as if it ran", st.c_str());
                    anchor = Clock::now();
                }
                say("  step %d %s", n, st.c_str());
                gap = plain_wait ? atof(st.c_str() + 5) : st.rfind("pad-", 0) == 0 ? 0.4 : 3.0;
                const bool wanted = shots.empty() ? st.rfind("wait-", 0) != 0 : std::find(shots.begin(), shots.end(), st) != shots.end();
                if (wanted) {
                    Sleep(1200);
                    char name[160];
                    snprintf(name, sizeof name, "%02d-%s", n, st.c_str());
                    shot(name);
                }
            }
            Sleep(2000);
            if (WaitForSingleObject(m_process, 0) == WAIT_TIMEOUT) {
                shot("99-end");
                close_normally(w, 60);
            }
            script_keep("-" + std::to_string(run), run == std::max(1, o.runs), script_pairs(o.exports, ';'));
        }
        say("PASS window script (pictures only; judge them)");
    }

    // --script FILE: one step per line ('#' starts a comment):
    //   import <game> <save> [second]   the save into the game's cartridge (second: kept beside its save)
    //   config <key> <json>             a key of config.json (the sounds stay off)
    //   size <W>x<H> | max              the page's size once the window shows
    //   own-appdata                     (always so now: the app and its games get their own APPDATA)
    //   ask-close                       the close box asks first (as for a player)
    //   options <PokeVault.exe options> (--mute and --data-dir are added; --then-open with mark-... steps)
    //   timeout <S>                     the run ends after S seconds at most (default 300)
    //   watch <ms> <name> <text>        NAME-<n>.png <ms> after host.log says <text> the n-th time
    //   export-after <game> <file>      the game's cartridge save exported into --out at the end
    // In the --then-open list: mark-shot-NAME takes NAME.png (the game windows' own pictures put in),
    // mark-burst-N-MS-NAME takes N pictures MS apart, mark-press-INSTANCE-BUTTON[+BUTTON]-MS holds those
    // buttons on that game's test pad (--test-pads) for MS, mark-keep-sessions-TAG and mark-keep-saves-TAG
    // copy the session folders, or the saves and library.json, into --out, mark-max maximises, mark-restore
    // restores, mark-size-WxH sizes the page, mark-close closes the window as its close box does, mark-end
    // ends the run. --import, --config, --app-args, --seed and --export add to the file's own.
    void script_file() {
        std::ifstream in(o.script);
        require(in.good(), "cannot read " + o.script.string());
        std::vector<ScriptImport> imports = script_option_imports();
        std::vector<std::pair<std::string, std::string>> config = script_pairs(o.config_set, ','), exports = script_pairs(o.exports, ';');
        // --size gives the page's size (the file's own size line wins); 1280x720 without either.
        std::string size = o.width == 9999 ? "max" : o.size_given ? std::to_string(o.width) + "x" + std::to_string(o.height) : "1280x720",
                    options = o.app_args;
        int timeout = 300;
        bool ask_close = false;
        struct Watch {
            int ms = 0;
            std::string name, text;
            size_t fired = 0;
        };
        std::vector<Watch> watches;
        for (std::string line; std::getline(in, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty() || line[0] == '#') continue;
            std::istringstream ls(line);
            std::string verb, rest;
            ls >> verb;
            std::getline(ls, rest);
            while (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
            if (verb == "import") {
                std::istringstream rs(rest);
                ScriptImport im;
                std::string path, flag;
                rs >> im.game >> std::quoted(path, '"', '\x01') >> flag;
                im.save = path;
                im.second = flag == "second";
                imports.push_back(im);
            } else if (verb == "config") {
                const size_t sp = rest.find(' ');
                require(sp != std::string::npos, "config needs a key and a value: " + line);
                config.push_back({rest.substr(0, sp), rest.substr(sp + 1)});
            } else if (verb == "size") size = rest;
            else if (verb == "own-appdata") {
            } else if (verb == "ask-close") ask_close = true;
            else if (verb == "options") options += (options.empty() ? "" : " ") + rest;
            else if (verb == "timeout") timeout = atoi(rest.c_str());
            else if (verb == "watch") {
                std::istringstream ws(rest);
                Watch wt;
                ws >> wt.ms >> wt.name;
                std::getline(ws, wt.text);
                while (!wt.text.empty() && wt.text[0] == ' ') wt.text.erase(0, 1);
                require(!wt.name.empty() && !wt.text.empty(), "watch needs <ms> <name> <text>: " + line);
                watches.push_back(wt);
            } else if (verb == "export-after") {
                const size_t sp = rest.find(' ');
                require(sp != std::string::npos, "export-after needs a game and a file name: " + line);
                exports.push_back({rest.substr(0, sp), rest.substr(sp + 1)});
            } else throw Failure("unknown script step: " + line);
        }
        script_profile(imports, config);
        m_confirm_close = !ask_close;
        const HWND w = start(L" --mute " + wide(options));
        script_size(w, size);
        size_t seen = 0;
        bool ended = false;
        const auto t0 = Clock::now();
        while (!ended && seconds_since(t0) < timeout) {
            if (WaitForSingleObject(m_process, 0) != WAIT_TIMEOUT) {
                say("  the app ended by itself");
                for (int k = 0; k < 20 && !job_pids().empty(); k++) Sleep(500);
                const auto left = job_pids();
                say("  processes of the app left 10 s after it ended: %zu%s", left.size(), left.empty() ? "" : " (a game outlived the app)");
                for (DWORD pid : left) say("    pid %lu%s", pid, is_retroarch(pid) ? " retroarch.exe" : "");
                break;
            }
            const std::string log = log_since_start();
            for (Watch& wt : watches)
                if (count_of(log, wt.text) > wt.fired) {
                    wt.fired++;
                    Sleep(wt.ms);
                    say("  watch '%s' seen (%zu) at %.1f s", wt.text.c_str(), wt.fired, seconds_since(t0));
                    script_picture(w, wt.name + "-" + std::to_string(wt.fired));
                }
            for (size_t at = log.find("--then-open mark-", seen); at != std::string::npos; at = log.find("--then-open mark-", seen)) {
                const size_t eol = log.find('\n', at);
                if (eol == std::string::npos) break;
                std::string mark = log.substr(at + 17, eol - at - 17);
                while (!mark.empty() && (mark.back() == '\r' || mark.back() == ' ')) mark.pop_back();
                seen = eol;
                say("  mark %s at %.1f s", mark.c_str(), seconds_since(t0));
                // keep-saves-TAG and keep-sessions-TAG: the tag without its dash
                auto tag_of = [&](size_t from) { return mark.substr(from + (mark.size() > from && mark[from] == '-')); };
                if (mark.rfind("shot-", 0) == 0) script_picture(w, mark.substr(5));
                else if (mark.rfind("burst-", 0) == 0) { // burst-<count>-<ms>-<name>: pictures in a row
                    int count = 0, ms = 0;
                    char name[64] = "";
                    if (sscanf(mark.c_str() + 6, "%d-%d-%63s", &count, &ms, name) == 3)
                        for (int k = 0; k < count; k++) {
                            char each[96];
                            snprintf(each, sizeof each, "%s%03d-%.2fs", name, k, seconds_since(t0));
                            script_picture(w, each);
                            Sleep(ms);
                        }
                } else if (mark.rfind("keep-sessions", 0) == 0) {
                    std::error_code ec;
                    fs::copy(paths.sessions(), o.out / ("sessions-" + tag_of(13)), fs::copy_options::recursive | fs::copy_options::skip_existing, ec);
                    say("  sessions copied%s", ec ? (" with an error: " + ec.message()).c_str() : "");
                } else if (mark.rfind("keep-saves", 0) == 0) {
                    std::error_code ec;
                    fs::copy(paths.saves(), o.out / ("saves-" + tag_of(10)), fs::copy_options::recursive | fs::copy_options::skip_existing, ec);
                    fs::copy_file(paths.library(), o.out / ("library-" + tag_of(10) + ".json"), fs::copy_options::overwrite_existing, ec);
                } else if (mark.rfind("press-", 0) == 0) { // press-<instance>-<button>[+<button>]-<ms>
                    const size_t last = mark.rfind('-'), mid = last == std::string::npos || last < 7 ? std::string::npos : mark.rfind('-', last - 1);
                    if (mid == std::string::npos || mid < 6) {
                        say("  press needs press-<instance>-<buttons>-<ms>: %s", mark.c_str());
                        continue;
                    }
                    const std::string inst = mark.substr(6, mid - 6), buttons = mark.substr(mid + 1, last - mid - 1);
                    const int ms = atoi(mark.c_str() + last + 1);
                    uint32_t bits = 0;
                    for (size_t b = 0; b <= buttons.size();) {
                        size_t e = buttons.find('+', b);
                        if (e == std::string::npos) e = buttons.size();
                        const std::string one = buttons.substr(b, e - b);
                        bits |= one == "a" ? 1u : one == "b" ? 2u : one == "select" ? 4u : one == "start" ? 8u : one == "right" ? 16u
                              : one == "left" ? 32u : one == "up" ? 64u : one == "down" ? 128u : 0u;
                        b = e + 1;
                    }
                    try {
                        platform::RetroArchCommands ch;
                        uint16_t c = 0, d = 0;
                        test_ports(inst, &c, &d);
                        if (ch.attach(c, d, session_cfg_file(inst))) {
                            linkplay::RuntimePad pad(ch);
                            Sleep(50);
                            pad.hold(bits);
                            Sleep(ms);
                            pad.hold(0);
                            Sleep(120);
                            say("  pressed %s on %s for %d ms", buttons.c_str(), inst.c_str(), ms);
                        } else say("  cannot reach %s's test channel", inst.c_str());
                    } catch (const std::exception& e) {
                        say("  press failed: %s", e.what());
                    }
                } else if (mark == "max") script_size(w, "max");
                else if (mark == "restore") {
                    PostMessageW(w, WM_SYSCOMMAND, SC_RESTORE, 0);
                    Sleep(600);
                } else if (mark.rfind("size-", 0) == 0) script_size(w, mark.substr(5));
                else if (mark == "close") PostMessageW(w, WM_CLOSE, 0, 0);
                else if (mark == "end") ended = true;
            }
            Sleep(100);
        }
        if (m_process && WaitForSingleObject(m_process, 0) == WAIT_TIMEOUT) {
            PostMessageW(w, WM_CLOSE, 0, 0);
            if (WaitForSingleObject(m_process, 60000) == WAIT_TIMEOUT) say("  the app did not end after its close message");
        }
        end_app();
        script_keep("", true, exports);
        say("PASS window script: %.0f s, host.log in --out (pictures only; judge them)", seconds_since(t0));
    }
};

} // namespace

int window_script(const WindowOptions& o) { return WindowScript(o).run(); }
