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
//                Animations off the change must be a cut. With --games (Red and Blue from --roms):
//                Red and Blue started and joined by a cable, pictured at set times of the start;
//                with --reference-app the same pictures of that app must match (the cart seat,
//                power on, shelf collapse and cable plug kept), but for the selected cart's lift
//   settings     a profile, Settings with --settings-walk (the keyboard focus goes through every row):
//                at 1280x720 (the smallest window) and 1920x720 every row must be reached and be fully
//                visible while focused, the ROMs folder and Game runtime rows among them
//   themes       the app's two theme folders and a player's one (a broken one beside it is left out): the
//                library in Poke Ball and Ultra Ball, switched while the app runs, at 1280x720 and maximised,
//                then Settings' theme row on the player's theme; config.json keeps it
//   roms         a profile and --roms (the player's ROMs folder, only read): with no ROMs folder the
//                "Choose your ROMs folder" card, whose button is the only thing to click besides the tabs
//                and the dock (--runtime-dir: with that game runtime installed); a folder of hard links (under --out) to one supported dump
//                and one other revision shows one cart and "Not recognised (1)" naming the file and the
//                game it resembles; the whole --roms folder at 1280x720 shows the top boards (no
//                edge fade at the top). Nothing in --roms may change, and no file of a ROM's size
//                may appear in the data folder
//   embed        a profile, Red's cartridge holding --save-a, and the installed game runtime (--runtime-dir):
//                Red plays in RetroArch inside the handheld screen. With --reference-app (another build of the
//                app, such as the last release) the start is pictured at 0.1 s steps in both and must match.
//                A watch on this desktop (WinEvent hooks on RetroArch's windows and a look every 16 ms) sees
//                no RetroArch window visible before the hand-over, and every visible one exactly on the drawn
//                screen, borderless, owned by the app and with the game's picture; only the app and its game
//                window are shown and only the app could have a taskbar button. Then: the save loads and comes
//                back (bytes equal, a backup made), nothing written outside the data folder, the runtime and
//                the ROMs unchanged; a start held for 3.5 s shows Booting… and still hands over; Turn off
//                while starting ends cleanly with nothing stored; a RetroArch that ends by itself is a crash
//                (copy set aside, dialog). Every run is muted.
//   looks        the handhelds as drawn (--save-a, Blue's save beside it, --runtime-dir with mGBA and gpSP, --roms),
//                each scene at 1280x720 and maximised: Red alone and Red and Blue as Super Game Boys, FireRed alone,
//                FireRed and Yellow, four games with two Game Boy Advance, FireRed and LeafGreen linked by the cable.
//                Every game window sits exactly on the screen the app logged and drew, the lens all around it, a
//                whole multiple of its picture (160x144, 256x224, 240x160); no shell over another game's picture
//                or lens, no two shells or game windows overlapping. Red and Blue's restart dialog and Super Game Boy offer are pictured with
//                the lines they hold. Every failing look is said and the rest still pictured
//   stage        a profile, Red's cartridge holding --save-a, the installed game runtime: two games under the
//                Pokédex (stills that are not blank, the live windows back within 250 ms of the uncovered stage),
//                a third game sliding in, Red, Blue, Yellow and Gold together on controller slots 0-3, the
//                volume control, and the close box asking first: Esc keeps the games, Turn off and close ends all
//   event-box    Red (--save-a) as a Super Game Boy wins the first event gift on the wheel (--gift, its file as
//                downloaded: a muted run downloads nothing) and connects it: it starts again on Gambatte, the box stands
//                beside it clear of its picture, Red is played through the trade, an unplug in the middle of it
//                is asked about, and the save is marked once it is stored. Then the wheel again: no second
//                spin that day; on another day only the other gift is on it, and says why its file cannot be had
//   dex          the live Pokédex (--test-pads, muted, achievements off): Red's cartridge holding --save-a and
//                a blank Blue. Opened over the title screens it reads nothing from either. Red is played to its
//                save, Pikachu's owned flag is set in its memory as a catch sets it, and the Pokédex opened again
//                shows exactly that catch, not saved yet, with its pop; no read while it is minimised, and at
//                most one every 2 s while open. Turned off, Red's stored save still lacks Pikachu. With
//                --gen2-saves DIR (gold_cable.sav and crystal_cable.sav, as link-check cable leaves them) the
//                same for Gold and Crystal together. Pictures at 1280x720 and 1910x1060. With --gen3-saves DIR
//                first the National Pokédex (scene national, no game running): a copy of emerald\emerald-center.srm
//                owning No.252 and No.386 in Emerald's cartridge, made-up Platinum and Black saves owning No.387 and
//                No.493, No.494 and No.649, every game of --roms on the shelf: 649 species with Black 2's pictures
//                (read on a worker), RB jumps to Johto, Hoenn, Sinnoh and Unova (lit), A opens No.494's card, Left
//                steps to No.493, B closes it, the list's end shows No.649; pictures at 1280x720 and 1910x800
//                (more columns). --scenes national,red,gen2 runs only those
//   frame        the app's own title strip (--save-a, --runtime-dir, --roms): what the window answers at each point
//                (strip, top edge and corners, the system's edges, the three buttons, the page), restored and
//                maximised; a window asked to be smaller than the smallest; the maximised inside equal to the
//                work area; one taskbar button; the other theme's strip; the strip the same with Red's window
//                in front as with the app in front, dimmed for another program (told by --then-open front-...:
//                this desktop has no foreground window; a real SetForegroundWindow is tried and reported);
//                presses released elsewhere act on nothing, two clicks in one go both act; Alt alone opens no
//                menu mode; Red's window over its drawn screen and owned after a move, the left half (as
//                snapping), maximise, restore, minimise and restore by the taskbar; Alt+Space's system menu at
//                the strip; Up from the top-row carts by a second controller; its Close and the close button
//                asking first; the buttons by controller with tooltips and hints; fullscreen without the strip
//   n64          Stadium in the game runtime (Mupen64Plus-Next on Vulkan; --save-a, --runtime-dir, --roms): Red's
//                cartridge holding --save-a in the Transfer Pak. The game window is owned, borderless, 4:3 on the TV,
//                shows a moving picture, follows the app window and gives way to a still under the host menu; the
//                stage holds the ROMs as hard links into the ROM cache and a copy of the save; a session that only
//                looked stores nothing new; No thanks has no cartridge; a held start shows Booting…; a RetroArch
//                that ends by itself sets both copies aside; the picker shows one port. With the test channel the
//                network pad's presses reach the game; a missing test channel fails unless --no-pad. Every run is muted
//   n64-interrupt the same options, --save-b (default: Blue's reference save beside --save-a): Stadium's first session
//                with Red's cartridge changed to save B; the app is ended while it stores the two saves, between
//                Stadium's and Red's (held open); RetroArch ends with it, and the next start finishes the storing
//   n64-2        Stadium 2 in the game runtime (--save-a, --gold: a Gold save, default gen2\gold_party_clock.sav
//                beside --save-a; one without a clock block is first played once in Gambatte to get one;
//                --runtime-dir, --roms): Red, then Gold, in the Transfer
//                Pak, each taken to the Game Pak Check on the test pad and pictured. The stage holds the 32 KiB
//                of RAM alone and no clock file; a look stores nothing; a change put into the staged copy comes
//                back with a good checksum and Gold's block byte for byte; a Gold save without a block comes
//                back without one. Every run is muted, achievements off
//   achievements a profile with Red's save and a pretend sign-in service on 127.0.0.1 (never the real one): the
//                sign-in card at 1280x720, a wrong password typed in (refused, the card and the name kept, nothing
//                stored), the right one (signed in, only an encrypted token kept); a muted game then starts with
//                achievements off and no account in its config, and asks the service nothing; with --inert-account
//                the stored account goes into the game's config (achievements off) and is gone from it once the
//                game runs; the token written into RetroArch's log, a failed set-aside and a crash then leave a kept
//                session folder whose config and log, the copied log and the data folder are without it; no password or token
//                in plain text in the data folder (its own APPDATA included) or the check's text output (UTF-8,
//                UTF-16 and form-encoded; pictures are not searched); session configs left by a crash (one kept
//                with a time stamp) scrubbed at the next start and still refused by the test tools, and one left
//                after the start scrubbed by Sign out; Sign out removes the token; the Game runtime page shows
//                everything at 1280x720 signed in and out. The Trainer Card asks the pretend service (the
//                token only in the request bodies) and shows Red's list at 1280x720; an unlock line written into
//                the running game's log comes up as a toast clear of every screen and marks the list; Sign out
//                removes the view's file
//   setup-ra     the first run's RetroAchievements step against a pretend sign-in service on 127.0.0.1 (never the
//                real one), both themes at 1280x720, by controller presses: signed out; Sign in with a wrong password,
//                the card closed with B and the error kept on the step; signed in (the name and the subsets note)
//                and Next; then a fresh profile: Create a free account (no browser in a muted run) and Skip for now
//   unlock-moments the unlock toasts' moments from a pretend service on 127.0.0.1 (never the real one), both themes:
//                the badge turning over at 0, 120, 240 and 360 ms, the light across a hardcore frame, a softcore
//                unlock earned again in hardcore, the game beaten, several at once on the Library at 1280x720; Red on
//                the stage (muted): the catch of a mastered game at 0, 480, 700, 1100 and 1400 ms, a softcore unlock at
//                1280x720 and maximised, the panel beside Red when maximised (no scrim, the game keeps the keys) with
//                an unlock turning its row over, a toast in the black margin of Red's whole-number fullscreen, and
//                Emerald fullscreen with Fit (a thin margin): Red's unlocks in the narrow form (the badge on top, the
//                words under it), two at once, none held, then a margin taken as 48 px: the thin toast (the badge
//                and the title's start), shown whole with its description back on the stage; the tab's +n. The last four achievements
//                have long titles and descriptions: every toast shows them whole (wrapped, taller, never cut). Every
//                toast clear of every game screen; the moments from host.log
//   gamecube     Colosseum in Dolphin (--runtime-dir with Dolphin in its dolphin folder, --roms with the discs):
//                muted, achievements off, hotkeys unbound; the TV window owned, borderless, 4:3 on the TV, only ever
//                seen there, hidden under the host menu; closing the app leaves no process or lock and stores the
//                memory card file
//   gamecube-gba Box with a copy of --save-b (a Ruby save) in port 2 (the ROMs folder holding Ruby and the BIOS), started
//                from the picker's Start: the Pokémon Center reminder first; the built-in Game Boy Advance on port 2, Ruby's
//                ROM in place, the BIOS and the -2.sav copy in the session; its window owned beside the TV under the app's
//                layer; a right-click opens no menu, a click gives it the keys; Shift+F10 and the Menu key open no menu
//                and a GameCube key is kept from it (pressed for real only with --real-desktop); Restart the Game Boy
//                Advance; the save back unchanged. Then Box alone (the console's picture) and the Saves tab with a
//                made-up memory card file of Box
//   controls     the running games' controls on screen, each scene at 1280x720 (most also maximised) with the
//                games' windows put in: Gold (the legend line for the keys, then for a controller, A lit,
//                Full's caps, Off taking everything away), FireRed, Yellow with A on K (from the config), Red as a
//                Super Game Boy, the Pokémon mini, two copies of the Trading Card Game (the legend naming the
//                second), Stadium with --save-a's Transfer Pak cart (the Nintendo 64 controller left of the TV,
//                its legend under it) and Colosseum with a copy of --save-b (Ruby) in port 2 (the GameCube
//                controller with its legend, the Game Boy Advance's under its shell, then Full's caps); host.log
//                names every pair or cap, clear of every game picture
//   shelves      every shelf tab (the Pokémon mini's and the Nintendo DS's too) with --roms (--runtime-dir with Dolphin, for the discs) on the library page and
//                in the top row (Red running), 1280x720 and maximised, both themes, the choice kept over a
//                restart; then made-up shelves of 2, 12 and 60 games (--catalogue: a games.json of the real
//                looks with small made-up dumps written under --out) at 1280x720, 1366x768, 1280x1024 and
//                maximised in both themes, and the sixty with the last game picked (its board scrolled in);
//                --scenes a,b runs only those scenes (library-light, library-dark, top-row-light, top-row-dark,
//                count-2, count-12, count-60)
//   ds           a DS game (Trozei!, from --roms) on the game runtime's melonDS DS (--runtime-dir with it):
//                alone on the stage in its own body, both screens one window at a whole multiple, Wi-Fi
//                off, achievements off; a touch through the test pad changes the picture (ds-*.png)
//   mini         a Pokémon mini game (Party mini, from --roms) on the game runtime's PokeMini (--runtime-dir with
//                it): it boots in its own body on the stage (mini-running.png), C and the shake on S and A in its
//                config, achievements off; its working copy is the core's own .eep file
//   roundup      every page at 1280x720, 1366x768 and maximised in both themes: a made-up shelf of sixty
//                games (library, Saves on the last cart, Settings, two toasts), then Red from --save-a running
//                (the top row, its menu, the Pokédex, a toast in the fullscreen margin, two toasts on the stage,
//                the close confirmation); the
//                open cart in the Saves list's view, the hint bar in its band, the menu's order and the
//                confirmation opening on Cancel come from host.log
//   readme       the pictures of the README and the home page with no game anywhere: every real game's
//                definition with small made-up dumps (under --out), new saves made here, and
//                --placeholder-games (Play starts nothing, each screen shows a neutral pattern): the
//                library, Saves, Settings, the Pokédex, four handhelds, two joined by the cable, Stadium's
//                TV, Colosseum with the Game Boy Advance beside the TV, a DS game and fullscreen, in both
//                themes at 1600x900; --roms and --save-a are not used (--scenes a,b runs only those)
//   script       a free run that judges nothing (--runtime-dir; --roms when games are played): either --chain STEPS,
//                the app driven by those --then-open steps, each pictured once host.log shows it ran (steps that log
//                nothing are timed from the one before), over --runs starts (--chain2: the steps after the first),
//                or --script FILE, one start whose step file gives the options and pictures at marks, after a
//                host.log line or each time a line comes, presses a game's test pad, keeps the sessions and saves;
//                no picture once the window is gone. Both import saves into cartridges first (--import), set
//                config.json keys (--config) and export cartridge saves at the end (--export); host.log, the saves
//                and library.json land in --out. The step file's verbs are listed at script_file()
//   (motion --games reads the games from --roms)
//
// link-check journey (the same program, below): one library from a fresh install through every leg,
// with the real PokeVault.exe on this desktop nobody sees. Under --root (a new folder): data\ (the
// app's data folder), retroarch\ (the fresh install) and evidence\ (pictures and the log).
//   1 setup        the setup steps from the first start: the name typed in, the game runtime from
//                  --runtime-from (a folder of the pinned archives, or an unpacked RetroArch) into
//                  retroarch\, the ROMs folder (--roms), and the firewall step pretended (no prompt, no
//                  rule changes), each through its step's button; the folder dialogs are answered by
//                  --pick-folder. config.json then holds the profile and the ROMs folder, the scan knows
//                  Red, Yellow, Gold, Silver, Stadium and Stadium 2, and the fresh install holds the same
//                  programs as --runtime-dir
//   2 fresh install  Red from the fresh install: without a firewall rule of its own it starts without
//                  the command interface, shows its picture and closes clean
//   3 saves        --save-a into Red's cartridge, --save-b into Yellow's (default: Yellow's Viridian save
//                  beside --save-a), --gold and --silver (default gen2\gold_cable.sav, gen2\silver_cable.sav
//                  beside --save-a) into theirs
//   From here every game runs from --runtime-dir: the firewall rule names one program path, and only
//   an administrator can add one. The same data folder throughout.
//   4 Red-Yellow, 5 Gold-Silver: both started and joined by the app's cable, played over their test
//                  channels at real speed: their first Pokemon traded, then a battle on a second visit
//                  to the Cable Club in the same start;
//                  both saves stored valid with the traded parties (every field a trade keeps), one winner
//   6 Stadium      save A in the Transfer Pak, past the title; save A comes back unchanged
//   7 Red          continues with save A: the party (the traded Pokemon) in memory as stored
//   8 Stadium 2    save A in the Transfer Pak, past the title, a Potion put into the staged copy's bag
//                  while it runs (as moving an item in its Lab leaves it): stored as save A
//   9 Red          continues with save A: the party and the Potion in memory
// Each leg's wall time is printed. Every run is muted, achievements off.
//
// Each case refuses a data folder that is not empty, and stops when PokeVault.exe or a game is
// running already; it never closes a program it did not start.
// Winsock 2 before windows.h (Common.hpp), for the pretend sign-in service.
#include "fake_account_server.hpp"
#include "Common.hpp"
#include "app/GiftWheel.hpp"
#include "app/FirewallSetup.hpp"
#include "platform/Fs.hpp"
#include "platform/Sha1.hpp"

#include <cstdarg>
#include <ctime>
#include <cwctype>
#include <iomanip>
#include <map>
#include <sstream>
#include <shellapi.h>
#include <set>
#include <tuple>

#include "Png.hpp"
#include "app/Json.hpp"
#include "platform/FirstFrame.hpp"

#include <atomic>
#include <functional>
#include <thread>

#include "Gen1Player.hpp"
#include "RuntimePad.hpp"
#include "Gen2Player.hpp"
#include "Gen3Player.hpp"
#include "app/Gen1Save.hpp"
#include "app/Gen2Save.hpp"
#include "app/DolphinSession.hpp"
#include "app/Gen3Save.hpp"
#include "app/Gen45Save.hpp"
#include "app/N64Stage.hpp"
#include "app/Pokedex.hpp"
#include "app/SaveLibrary.hpp"
#include "platform/RetroArchCommands.hpp"
#include "app/AchievementProgress.hpp"
#include "app/Achievements.hpp"
#include "app/RuntimeInstall.hpp"
#include "LinkLegs.hpp"

#include <mutex>

#include <random>

namespace {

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

int usage_window(const char* why) {
    fprintf(stderr,
            "%s\nusage: link-check window onboarding|runtime|firewall|motion|settings|themes|saves|roms|embed|gba|looks|stage|cable|event-box|sgb|menus|dex|pad|frame|fullscreen|n64|n64-interrupt|n64-2|achievements|setup-ra|badge-case|unlock-moments|gen2-link|gen3|gen3-start|gamecube|gamecube-gba|controls|shelves|mini|fixes|copies|readme|script --app DIR --data-dir DIR --out DIR\n"
            "                  [--save-a RED.sav --save-b BLUE.sav] [--seconds N]\n"
            "                  [--runtime-dir DIR] [--games [--reference-app DIR]] [--roms DIR] [--gen2-saves DIR] [--gold FILE] [--no-pad]\n"
            "                  [--silver FILE] [--mode battle-start|battle|trade-battle|trade-save-battle] [--runs N] [--late-console S [--late-side 0|1]] (gen2-link) [--no-trace] (gen2-link, journey)\n"
            "                  [--gen3-saves DIR] (gen3, gen3-start: FireRed and LeafGreen saves standing in Viridian's Center 2F)\n"
            "                  script: --script FILE | --chain STEPS [--chain2 STEPS] [--runs N] [--shots a,b] [--size WxH|max]\n"
            "                  [--import id=FILE;...] [--export id=FILE;...] [--config k=v,...] [--app-args \"...\"] [--seed DIR]\n"
            "       link-check journey --app DIR --root NEW_DIR --runtime-from DIR --runtime-dir DIR --roms DIR --save-a RED.sav\n"
            "                  [--save-b YELLOW.sav] [--gold GOLD.sav] [--silver SILVER.sav] [--no-trace]\n",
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
            if (o.what == "runtime") runtime();
            else if (o.what == "firewall") firewall();
            else if (o.what == "motion") motion();
            else if (o.what == "settings") settings();
            else if (o.what == "themes") themes();
            else if (o.what == "saves") saves();
            else if (o.what == "roms") roms();
            else if (o.what == "embed") embed();
            else if (o.what == "gba") gba();
            else if (o.what == "mini") mini();
            else if (o.what == "ds") ds();
            else if (o.what == "copies") copies();
            else if (o.what == "event-box") event_box();
            else if (o.what == "looks") looks();
            else if (o.what == "controls") controls();
            else if (o.what == "shelves") shelves();
            else if (o.what == "roundup") roundup();
            else if (o.what == "readme") readme();
            else if (o.what == "script") script();
            else if (o.what == "stage") stage();
            else if (o.what == "cable") cable();
            else if (o.what == "sgb") sgb();
            else if (o.what == "menus") menus();
            else if (o.what == "dex") dex();
            else if (o.what == "pad") pad();
            else if (o.what == "frame") frame();
            else if (o.what == "fullscreen") fullscreen();
            else if (o.what == "fixes") fixes();
            else if (o.what == "n64") n64();
            else if (o.what == "n64-interrupt") n64_interrupt();
            else if (o.what == "n64-2") n64_2();
            else if (o.what == "achievements") achievements();
            else if (o.what == "setup-ra") setup_ra();
            else if (o.what == "badge-case") badge_case();
            else if (o.what == "unlock-moments") unlock_moments();
            else if (o.what == "journey") journey();
            else if (o.what == "gen2-link") gen2_link();
            else if (o.what == "gen3") gen3();
            else if (o.what == "gen3-start") gen3_start();
            else if (o.what == "gamecube") gamecube();
            else if (o.what == "gamecube-gba") gamecube_gba();
            else if (o.what == "onboarding") {
                plain();
                enter_on_name();
            }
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

    // The two themes of the app read from their folders beside it, and a player's theme from the data
    // folder (a copy of Poke Ball with another name and accent) beside a broken one that is left out:
    // the library in each of the app's themes, switched while the app runs (the page's background
    // picture and the labels follow at once), at 1280x720 and maximised; then Settings' theme row with
    // the player's theme chosen. Nothing is played.
    void themes() {
        fresh_profile(true);
        {
            std::string text = text_of(o.app / "themes" / "pokeball" / "theme.json");
            require(!text.empty(), "the app has no themes\\pokeball\\theme.json");
            const size_t name = text.find("\"name\": \""), end = name == std::string::npos ? name : text.find('"', name + 9);
            require(end != std::string::npos, "the pokeball theme.json has no name");
            text.replace(name + 9, end - (name + 9), "Check");
            for (size_t at; (at = text.find("#E3101E")) != std::string::npos;) text.replace(at, 7, "#2E5A88");
            fs::create_directories(paths.root / "themes" / "check");
            fs::create_directories(paths.root / "themes" / "broken");
            std::ofstream(paths.root / "themes" / "check" / "theme.json", std::ios::binary) << text;
            std::ofstream(paths.root / "themes" / "broken" / "theme.json", std::ios::binary) << "{\"name\": \"Broken\", \"colours\": 3}";
        }
        const char* ids[] = {"pokeball", "ultraball"};
        std::wstring chain = L" --mute --then-open wait-scan";
        for (const char* id : ids) chain += L",theme-" + std::wstring(id, id + strlen(id)) + L",wait-7";
        const HWND w = start(chain + L",theme-check,settings-general");
        wait_since_start("themes: 3 theme(s)", 1, 30);
        const std::string found = log_since_start();
        require(found.find("themes: 3 theme(s): pokeball ultraball check (player's)") != std::string::npos, "host.log does not list the three themes");
        require(found.find("broken: left out, no \"colours\" object") != std::string::npos, "host.log does not say why the broken theme is left out");
        std::vector<std::vector<uint8_t>> shown;
        for (const char* id : ids) {
            wait_since_start(std::string("--then-open theme-") + id + ": theme " + id + " (" + id + " shown)", 1, 60);
            resize_client(w, 1280, 720);
            Sleep(1300);
            require(capture(w, std::string("themes-library-") + id + "-1280x720"), std::string("the picture of ") + id + " is empty");
            shown.push_back(m_last);
            PostMessageW(w, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
            for (const auto at = Clock::now(); !IsZoomed(w) && seconds_since(at) < 5;) Sleep(100);
            Sleep(1300);
            require(capture(w, std::string("themes-library-") + id + "-maximised"), std::string("the maximised picture of ") + id + " is empty");
            PostMessageW(w, WM_SYSCOMMAND, SC_RESTORE, 0);
            Sleep(400);
        }
        wait_since_start("--then-open settings-general: shown", 1, 30);
        resize_client(w, 1280, 720);
        Sleep(1300);
        require(capture(w, "themes-settings-check-1280x720"), "the picture of Settings is empty");
        close_normally(w, 30);
        require(shown.size() == 2 && shown[0] != shown[1], "the library looks the same in both themes");
        require(log_since_start().find("--then-open theme-check: theme check (check shown)") != std::string::npos, "the player's theme was not shown");
        std::string err;
        const std::string kept = app::Json::parse(text_of(paths.config()), &err)["theme"].as_string();
        require(kept == "check", "config.json keeps the theme \"" + kept + "\", not check");
        say("PASS window themes: Poke Ball and Ultra Ball read from the app's theme folders, the library in each at 1280x720 "
            "and maximised, switched while running; a player's theme listed and shown, a broken one left out with its reason; "
            "config.json keeps the player's theme");
    }

    // Waits for host.log to say `what` since the app started (`seconds` at most).
    void wait_since_start(const std::string& what, size_t count, int seconds) {
        const auto at = Clock::now();
        while (count_of(log_since_start(), what) < count) {
            require(seconds_since(at) < seconds, "host.log does not say \"" + what + "\" after " + std::to_string(seconds) + " s");
            Sleep(100);
        }
    }

    // The rows (and the categories of buttons) host.log says the Settings walk reached at this
    // window size, once it went round every category; each must have been fully visible.
    void settings_walk(HWND w, int width, int height) {
        resize_client(w, width, height);
        const std::string size = std::to_string(width) + "x" + std::to_string(height);
        const std::string tag = "settings walk " + size + " ";
        const auto at = Clock::now();
        std::map<std::string, std::string> seen;
        for (;;) {
            require(seconds_since(at) < 45, "the Settings walk did not go round the categories at " + size);
            Sleep(500);
            std::istringstream log(text_of(paths.host_log()));
            std::string line;
            seen.clear();
            int rounds = 0;
            while (std::getline(log, line)) {
                const size_t p = line.find(tag);
                if (p == std::string::npos) continue;
                const std::string rest = line.substr(p + tag.size());
                const size_t end = std::min({rest.find(" fully"), rest.find(" cut"), rest.find(':')});
                const std::string key = rest.substr(0, end);
                if (key == "general row 0") rounds++; // a round starts on the first row of General
                if (rounds == 1) seen[key] = line.substr(p);
            }
            if (rounds >= 2) break;
        }
        // General 6 (the licences last), Display 4 (the DS screens too), Controls 11 (the controller, the show-controls row,
        // eight buttons, reset), Folders 2, and the Game runtime & BIOS and RetroAchievements categories as a whole.
        require(seen.size() == 25, size + ": the walk reached " + std::to_string(seen.size()) + " rows and categories, not 25");
        require(seen.count("folders row 19") && seen.count("runtime") && seen.count("achievements"),
                size + ": the ROMs folder row, the Game runtime & BIOS category or the RetroAchievements category was not reached");
        for (const auto& [key, line] : seen) {
            say("  %s", line.c_str());
            require(line.find("fully visible") != std::string::npos, size + ": cut off: " + line);
        }
    }

    void settings() {
        HWND w = start(L" --mute --open settings --settings-walk");
        Sleep(2000);
        settings_walk(w, 1280, 720); // the smallest window
        settings_walk(w, 1920, 720); // wide and low
        close_normally(w, 30);
        std::string log = text_of(paths.host_log());
        for (const char* name : {"settings row folders/19: ROMs folder", "settings row display/7: Super Game Boy border", "settings row controls/8: Controller",
                                 "settings: runtime shown", "settings: achievements shown"})
            require(log.find(name) != std::string::npos, std::string("host.log does not say \"") + name + "\"");

        // Each category at 1280x720 in both themes: a picture, and where its settings end.
        const char* cats[] = {"general", "display", "controls", "folders", "runtime", "achievements"};
        std::wstring tokens = L" --mute --open settings --then-open theme-pokeball";
        for (const char* theme : {"pokeball", "ultraball"}) {
            if (std::string(theme) == "ultraball") tokens += L",theme-ultraball";
            for (const char* c : cats) tokens += L",settings-" + std::wstring(c, c + strlen(c));
        }
        w = start(tokens);
        resize_client(w, 1280, 720);
        int round = 0;
        for (const char* theme : {"light", "dark"}) {
            round++;
            for (const char* c : cats) {
                wait_since_start(std::string("--then-open settings-") + c + ": shown", (size_t)round, 20);
                Sleep(1200);
                require(capture(w, std::string("settings-") + c + "-" + theme + "-720"), std::string("the picture of ") + c + " is empty");
            }
        }
        close_normally(w, 30);
        log = log_since_start();
        for (const char* c : cats) {
            const std::string what = std::string("settings ") + c + ": content ends at ";
            const size_t p = log.rfind(what);
            require(p != std::string::npos, "host.log does not say where " + std::string(c) + "'s settings end");
            const std::string line = log.substr(p, log.find('\n', p) - p);
            say("  %s", line.c_str());
            require(line.find("(all shown)") != std::string::npos, std::string(c) + " does not fit 1280x720: " + line);
        }
        say("PASS window settings: every category's rows reached by the keys and fully visible at 1280x720 and 1920x720; each category "
            "pictured in both themes at 1280x720, all of it shown");
    }

    // The Saves page with the games of the ROMs folder: the console chips, a header per console
    // under All, a chip shown, type-to-jump; pictured at 1280x720 in both themes.
    void saves() {
        require(!o.roms.empty(), "the saves check needs --roms");
        HWND w = start(L" --mute --open saves --then-open wait-scan,theme-pokeball,savechip-gba,savechip-all,savejump-ye,theme-ultraball,savechip-gba,"
                       L"savechip-all,savejump-ye");
        resize_client(w, 1280, 720);
        auto line_with = [&](const std::string& what) {
            const std::string t = log_since_start();
            const size_t p = t.rfind(what);
            return p == std::string::npos ? std::string() : t.substr(p, t.find('\n', p) - p);
        };
        int round = 0;
        for (const char* theme : {"light", "dark"}) {
            round++;
            wait_since_start(std::string("--then-open theme-") + (round == 1 ? "pokeball" : "ultraball"), 1, 30);
            Sleep(1200);
            const std::string list = line_with("saves list: ");
            say("  %s", list.c_str());
            require(list.find("chip all of ") != std::string::npos && list.find("chip all of 0") == std::string::npos,
                    "the Saves page shows no console chips under All: " + list);
            require(list.find(" 0 header(s)") == std::string::npos, "the Saves page shows no console headers under All: " + list);
            require(list.find("OUT OF VIEW") == std::string::npos, "the open game is out of view: " + list);
            require(capture(w, std::string("saves-all-") + theme + "-720"), "the Saves picture is empty");
            wait_since_start("saves chip: gba shown", (size_t)round, 20);
            Sleep(1200);
            say("  %s", line_with("saves chip: gba shown").c_str());
            require(line_with("saves list: ").find("chip gba of") != std::string::npos, "the Game Boy Advance chip did not show its games");
            require(line_with("saves list: ").find(" 0 header(s)") != std::string::npos, "a console's own list shows headers");
            require(capture(w, std::string("saves-gba-") + theme + "-720"), "the Saves picture is empty");
            wait_since_start("saves type to jump: \"ye\"", (size_t)round, 20);
            Sleep(1200);
            const std::string jump = line_with("saves type to jump: \"ye\"");
            say("  %s", jump.c_str());
            require(jump.find(": pokeyellow") != std::string::npos, "typing ye did not open Yellow: " + jump);
            require(line_with("saves list: ").find("OUT OF VIEW") == std::string::npos, "the game typed to is out of view");
            require(capture(w, std::string("saves-jump-") + theme + "-720"), "the Saves picture is empty");
        }
        close_normally(w, 30);
        say("PASS window saves: console chips and headers under All, a console's chip, type-to-jump to Yellow in view; pictured in both "
            "themes at 1280x720");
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
        if (!m_seed_library.empty())
            std::ofstream(paths.library(), std::ios::binary).write((const char*)m_seed_library.data(), m_seed_library.size());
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
        m_frozen_strip = logged_strip();
        close_normally(w, 40);
        return m_last;
    }

    // The title strip host.log gave since the app started, without waiting (0: none described).
    int logged_strip() const {
        const std::string t = log_since_start();
        const size_t at = t.rfind("window frame: inside ");
        const size_t strip = at == std::string::npos ? at : t.find("title strip ", at);
        return strip == std::string::npos ? 0 : atoi(t.c_str() + strip + 12);
    }

    // A reference app without the title strip (a build from before it) draws its page 32 px higher
    // and taller: its pictures cannot be compared with this app's. Says so, and the caller skips them.
    bool same_strip_as_reference(int app_strip, const std::string& name) {
        if (app_strip == m_frozen_strip) return true;
        say("  %s: the reference app has a %d px title strip, this app %d px: the pages differ in place and size, "
            "the pictures are not compared", name.c_str(), m_frozen_strip, app_strip);
        return false;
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
                const int app_strip = m_frozen_strip;
                const auto ref = frozen(play, t, std::string(name) + "-reference", true, o.reference_app);
                if (!same_strip_as_reference(app_strip, name)) continue;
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
            require_app_running();
            require(seconds_since(at) < seconds, "host.log does not say \"" + what + "\" after " + std::to_string(seconds) + " s");
            Sleep(250);
        }
    }

    // Everything under HKCU\Software\Dolphin Emulator (the player's own Dolphin), read only: each key,
    // and each value with its type and bytes. Never written or removed here.
    static void registry_listing(HKEY key, const std::wstring& path, std::string* out) {
        auto narrow = [](const std::wstring& w) { return platform::path_utf8(fs::path(w)); };
        *out += "key " + narrow(path) + "\n";
        for (DWORD i = 0;; i++) {
            wchar_t name[16384];
            DWORD name_len = 16384, type = 0, size = 0;
            if (RegEnumValueW(key, i, name, &name_len, NULL, &type, NULL, &size) != ERROR_SUCCESS) break;
            std::vector<BYTE> data(size + 2);
            DWORD sz = size;
            name_len = 16384;
            RegEnumValueW(key, i, name, &name_len, NULL, &type, data.data(), &sz);
            std::string hex;
            for (DWORD b = 0; b < sz; b++) {
                char h[3];
                snprintf(h, sizeof h, "%02x", data[b]);
                hex += h;
            }
            *out += "value " + narrow(path) + "\\" + narrow(std::wstring(name, name_len)) + " " + std::to_string(type) + " " + hex + "\n";
        }
        for (DWORD i = 0;; i++) {
            wchar_t name[256];
            DWORD name_len = 256;
            if (RegEnumKeyExW(key, i, name, &name_len, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
            HKEY sub = NULL;
            if (RegOpenKeyExW(key, name, 0, KEY_READ, &sub) != ERROR_SUCCESS) continue;
            registry_listing(sub, path + L"\\" + std::wstring(name, name_len), out);
            RegCloseKey(sub);
        }
    }
    static std::string dolphin_registry() {
        HKEY key = NULL;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Dolphin Emulator", 0, KEY_READ, &key) != ERROR_SUCCESS) return "";
        std::string out;
        registry_listing(key, L"Dolphin Emulator", &out);
        RegCloseKey(key);
        return out;
    }
    // Dolphin makes the empty key HKCU\Software\Dolphin Emulator\dolphin-emu even with its own user
    // folder: that alone may be new; nothing else under the player's Dolphin key may change.
    static bool dolphin_registry_kept(const std::string& before, const std::string& after) {
        if (after == before) return true;
        const std::string added = "key Dolphin Emulator\\dolphin-emu\n";
        if (before.find(added) != std::string::npos || after.find("Dolphin Emulator\\dolphin-emu\\") != std::string::npos) return false;
        std::string b = before.empty() ? "key Dolphin Emulator\n" : before, a = after;
        const size_t at = a.find(added);
        if (at == std::string::npos) return false;
        a.erase(at, added.size());
        return a == b;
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
        // No ROMs folder yet.
        HWND w = start(L" --log-clickables");
        std::string log = wait_log("library: the Choose your ROMs folder card (no ROMs folder)", 20);
        // The card's one primary button is the only thing to click besides the tabs and the dock. The app
        // counts every enabled clickable it asked about by rectangle and the ones it notes by hand (shelf,
        // top row, quick mute, speakers, Undo); a control that only asks by key and notes nothing (the
        // Transfer Pak picker, the cable ends, none of them on this page) is not seen.
        log = wait_log("library: on the empty library page, besides the top bar and the dock: ", 20);
        const std::string clickables = last_line(log, "library: on the empty library page");
        say("  %s", clickables.c_str());
        require(clickables.find(": 1 Choose button(s), 0 other clickable(s)") != std::string::npos,
                "the empty library offers more than the Choose your ROMs folder button");
        Sleep(1500);
        require(capture(w, "roms-no-folder"), "the empty library picture is empty");
        resize_client(w, 1280, 720);
        require(capture(w, "roms-no-folder-720"), "the empty library picture is empty");
        close_normally(w, 30);
        say("  no ROMs folder: the Choose your ROMs folder card%s", o.runtime.empty() ? "" : ", with the game runtime installed");

        // One supported dump and another revision of a game, as hard links under --out.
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

        // Every game of the catalogue, at 1280x720.
        fresh_profile(true);
        w = start(L" --roms-dir " + quoted(o.roms.wstring()));
        wait_log("game(s), ", 90); // the scan finished
        resize_client(w, 1280, 720);
        Sleep(1500);
        require(capture(w, "roms-shelf-720"), "the shelf picture is empty");
        close_normally(w, 30);
        log = text_of(paths.host_log());
        std::string shelf;
        for (size_t at = log.find("shelf: "); at != std::string::npos; at = log.find("shelf: ", at + 1))
            if (const std::string l = log.substr(at, log.find('\n', at) - at); l.find(" cart(s) at 1280x720") != std::string::npos) shelf = l;
        say("  %s", shelf.c_str());
        require(!shelf.empty(), "host.log has no shelf at 1280x720");
        require(shelf.find(", 0 of ") != std::string::npos && shelf.find("edge fade top") == std::string::npos,
                "the first picture does not show the top boards");

        // Nothing in the ROMs folder changed, and nothing of a ROM's size was written.
        require(listing(o.roms) == before, "something in " + o.roms.string() + " changed");
        for (auto it = fs::recursive_directory_iterator(o.data, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            std::error_code e2;
            require(!it->is_regular_file(e2) || it->file_size(e2) < 256 * 1024,
                    it->path().string() + " is as big as a ROM: nothing of a ROM may be written");
        }
        say("PASS window roms: the Choose your ROMs folder card with no folder, its button the only clickable besides the tabs and the dock; Not recognised (1) names the other revision and the "
            "game it resembles; the carts at 1280x720 start at the top boards; the ROMs folder unchanged, "
            "no ROM bytes written");
    }

    // ---------------------------------------------------------------- embed: one game in the game runtime

    // Red's cartridge holds --save-a, in a fresh profile.
    void profile_with_save_a() {
        fresh_profile(true);
        const auto text = read_file(o.app / "games.json");
        std::string err;
        const auto catalog = app::parse_games_json(std::string(text.begin(), text.end()), &err);
        app::InstalledGame red;
        for (const auto& g : catalog)
            if (g.id == "pokered") red.game = g;
        require(red.game.id == "pokered", "games.json has no pokered");
        app::SaveLibrary library(paths);
        library.load(&err);
        library.set_installed({red});
        if (library.import_save("pokered", o.save_a, &m_red, &err) != app::SaveEdit::Ok) require(false, "cannot import " + o.save_a.string() + ": " + err); // the call first: the text reads its reason
        if (library.cartridge_save("pokered") != m_red) library.swap("pokered", m_red);
        require(library.cartridge_save("pokered") == m_red, "the imported save is not in Red's cartridge");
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

    // A game's process: RetroArch, or Dolphin for a GameCube game.
    static bool is_game_process(DWORD pid) {
        if (is_retroarch(pid)) return true;
        const HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!h) return false;
        wchar_t name[MAX_PATH] = {};
        DWORD n = MAX_PATH;
        const bool ok = QueryFullProcessImageNameW(h, 0, name, &n) != 0;
        CloseHandle(h);
        return ok && _wcsicmp(fs::path(name).filename().c_str(), L"dolphin.exe") == 0;
    }

    // The Dolphin the app started (in the app's job, so in this program's too).
    DWORD dolphin_pid(int seconds) const {
        const auto at = Clock::now();
        for (;;) {
            for (DWORD pid : job_pids())
                if (pid != m_pid && is_game_process(pid) && !is_retroarch(pid)) return pid;
            if (seconds_since(at) > seconds) return 0;
            Sleep(20);
        }
    }

    // The RetroArch the app started (it is in the app's job, so in this program's too).
    DWORD retroarch_pid(int seconds, int poll_ms = 2) const {
        const auto at = Clock::now();
        for (;;) {
            for (DWORD pid : job_pids())
                if (pid != m_pid && is_retroarch(pid)) return pid;
            if (seconds_since(at) > seconds) return 0;
            Sleep(poll_ms);
        }
    }

    static void suspend_process(DWORD pid, bool suspend) {
        const HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (list == INVALID_HANDLE_VALUE) return;
        THREADENTRY32 e = {sizeof e};
        for (BOOL ok = Thread32First(list, &e); ok; ok = Thread32Next(list, &e)) {
            if (e.th32OwnerProcessID != pid) continue;
            if (const HANDLE t = OpenThread(THREAD_SUSPEND_RESUME, FALSE, e.th32ThreadID)) {
                if (suspend) SuspendThread(t);
                else ResumeThread(t);
                CloseHandle(t);
            }
        }
        CloseHandle(list);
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

    static RECT virtual_screen() {
        const int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
        return RECT{x, y, x + GetSystemMetrics(SM_CXVIRTUALSCREEN), y + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
    }

    // Whether any of its pixels can be seen on a screen.
    static bool can_be_seen(const WinState& s) {
        RECT on{};
        const RECT screen = virtual_screen();
        return s.visible && !s.iconic && s.alpha > 0 && IntersectRect(&on, &s.r, &screen);
    }

    static std::string describe(const WinState& s) {
        char buf[256];
        snprintf(buf, sizeof buf, "%p %s rect %ld,%ld %ldx%ld alpha %d style %08llx ex %08llx owner %p", (void*)s.w,
                 s.visible ? "visible" : "hidden", s.r.left, s.r.top, s.r.right - s.r.left, s.r.bottom - s.r.top, s.alpha,
                 (unsigned long long)s.style, (unsigned long long)s.ex, (void*)s.owner);
        return buf;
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

    // Watches RetroArch's windows on the check's desktop from the start of the app: every window
    // event of a RetroArch process (WinEvent hooks), and every 16 ms each of its windows that can
    // be seen, with a picture of the first one.
    class FlashWatch {
    public:
        explicit FlashWatch(HDESK desk) : m_desk(desk) {}
        ~FlashWatch() { stop(); }
        void start() {
            m_t0 = Clock::now();
            m_thread = std::thread([this] { main(); });
            while (!m_started.load()) Sleep(1);
        }
        void stop() {
            m_stop = true;
            if (m_thread.joinable()) m_thread.join();
        }
        struct Seen {
            double t;
            WinState s;
            bool from_event;
        };
        std::vector<Seen> seen() {
            std::lock_guard<std::mutex> lock(m_mutex);
            return m_seen;
        }
        std::vector<std::string> events() {
            std::lock_guard<std::mutex> lock(m_mutex);
            return m_events;
        }
        int looks() const { return m_looks.load(); }
        bool first_picture(std::vector<uint8_t>* bgra, int* w, int* h) {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_first.empty()) return false;
            *bgra = m_first;
            *w = m_first_w;
            *h = m_first_h;
            return true;
        }

    private:
        static thread_local FlashWatch* t_self;
        HDESK m_desk;
        std::thread m_thread;
        std::atomic<bool> m_stop{false}, m_started{false};
        std::atomic<int> m_looks{0};
        Clock::time_point m_t0;
        std::mutex m_mutex;
        std::vector<Seen> m_seen;
        std::vector<std::string> m_events;
        std::vector<uint8_t> m_first;
        int m_first_w = 0, m_first_h = 0;
        std::map<DWORD, bool> m_ra;

        bool retroarch(DWORD pid) {
            auto it = m_ra.find(pid);
            if (it != m_ra.end()) return it->second;
            return m_ra[pid] = is_game_process(pid);
        }
        void note(const WinState& s, bool from_event) {
            if (!can_be_seen(s)) return;
            const double t = seconds_since(m_t0);
            std::lock_guard<std::mutex> lock(m_mutex);
            m_seen.push_back({t, s, from_event});
            if (m_first.empty()) window_picture(s.w, &m_first, &m_first_w, &m_first_h);
        }
        static void CALLBACK hook(HWINEVENTHOOK, DWORD event, HWND w, LONG obj, LONG child, DWORD, DWORD) {
            if (!t_self || obj != OBJID_WINDOW || child != CHILDID_SELF || !w || GetAncestor(w, GA_PARENT) != GetDesktopWindow()) return;
            DWORD pid = 0;
            GetWindowThreadProcessId(w, &pid);
            if (!t_self->retroarch(pid)) return;
            const WinState s = state_of(w);
            const char* name = event == EVENT_OBJECT_CREATE ? "create" : event == EVENT_OBJECT_SHOW ? "show" : event == EVENT_OBJECT_HIDE ? "hide"
                             : event == EVENT_OBJECT_LOCATIONCHANGE ? "move" : event == EVENT_OBJECT_DESTROY ? "destroy" : "other";
            if (event == EVENT_OBJECT_LOCATIONCHANGE || event == EVENT_OBJECT_SHOW || event == EVENT_OBJECT_CREATE || event == EVENT_OBJECT_HIDE) {
                char line[400];
                snprintf(line, sizeof line, "%7.3f s %-7s %s", seconds_since(t_self->m_t0), name, describe(s).c_str());
                {
                    std::lock_guard<std::mutex> lock(t_self->m_mutex);
                    t_self->m_events.push_back(line);
                }
                t_self->note(s, true);
            }
        }
        void main() {
            t_self = this;
            SetThreadDesktop(m_desk);
            const HWINEVENTHOOK h = SetWinEventHook(EVENT_OBJECT_CREATE, EVENT_OBJECT_LOCATIONCHANGE, NULL, hook, 0, 0,
                                                    WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
            m_started = true;
            while (!m_stop.load()) {
                MsgWaitForMultipleObjects(0, NULL, FALSE, 16, QS_ALLINPUT);
                MSG msg;
                while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
                m_looks++;
                EnumDesktopWindows(
                    m_desk,
                    [](HWND w, LPARAM p) -> BOOL {
                        auto* self = (FlashWatch*)p;
                        DWORD pid = 0;
                        GetWindowThreadProcessId(w, &pid);
                        if (self->retroarch(pid)) self->note(state_of(w), false);
                        return TRUE;
                    },
                    (LPARAM)this);
            }
            if (h) UnhookWinEvent(h);
            t_self = nullptr;
        }
    };

    // The drawn screen's edge: just outside the rect the host draws the lens (one colour all around),
    // just inside it does not.
    bool fits_drawn_screen(const RECT& c) {
        auto px = [&](int x, int y) -> uint32_t {
            if (x < 0 || y < 0 || x >= m_last_w || y >= m_last_h) return 0xFFFFFFFFu;
            const uint8_t* p = &m_last[((size_t)y * m_last_w + x) * 4];
            return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16;
        };
        auto close_to = [](uint32_t a, uint32_t b) {
            for (int sh = 0; sh < 24; sh += 8)
                if (std::abs((int)((a >> sh) & 255) - (int)((b >> sh) & 255)) > 3) return false;
            return true;
        };
        const uint32_t lens = px(c.left - 1, c.top - 1);
        size_t ring = 0, ring_ok = 0, inner = 0, inner_lens = 0;
        for (int x = c.left - 1; x <= c.right; x++)
            for (int y : {(int)c.top - 1, (int)c.bottom}) ring++, ring_ok += close_to(px(x, y), lens);
        for (int y = c.top; y < c.bottom; y++)
            for (int x : {(int)c.left - 1, (int)c.right}) ring++, ring_ok += close_to(px(x, y), lens);
        for (int x = c.left; x < c.right; x++)
            for (int y : {(int)c.top, (int)c.bottom - 1}) inner++, inner_lens += close_to(px(x, y), lens);
        say("  the drawn screen's edge: %zu of %zu pixels around the window are the lens colour %06x, %zu of %zu just inside",
            ring_ok, ring, lens, inner_lens, inner);
        return ring_ok == ring && inner_lens < inner / 4;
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

    void wait_live_games(HWND owner, size_t count, int seconds) const {
        const auto until = Clock::now() + std::chrono::seconds(seconds);
        while (live_games(owner).size() != count) {
            require(Clock::now() < until, "expected " + std::to_string(count) + " visible game windows");
            Sleep(15);
        }
    }

    static size_t count_of(const std::string& text, const std::string& what) {
        size_t n = 0;
        for (size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + what.size())) n++;
        return n;
    }

    void wait_log_count(const std::string& what, size_t count, int seconds) {
        const auto at = Clock::now();
        while (count_of(text_of(paths.host_log()), what) < count) {
            require(seconds_since(at) < seconds, "host.log does not say \"" + what + "\" " + std::to_string(count) + " times after " +
                                                     std::to_string(seconds) + " s");
            Sleep(15);
        }
    }

    // Whether the part of the last picture inside `r` (window coordinates) is more than one flat colour.
    bool picture_in(const RECT& r) const {
        const int left = std::max(0L, r.left), top = std::max(0L, r.top);
        const int right = std::min((long)m_last_w, r.right), bottom = std::min((long)m_last_h, r.bottom);
        if (right <= left || bottom <= top) return false;
        const uint8_t* first = &m_last[((size_t)top * m_last_w + left) * 4];
        size_t differ = 0;
        for (int y = top; y < bottom; y++)
            for (int x = left; x < right; x++) {
                const uint8_t* p = &m_last[((size_t)y * m_last_w + x) * 4];
                differ += std::abs(p[0] - first[0]) + std::abs(p[1] - first[1]) + std::abs(p[2] - first[2]) > 24;
            }
        return differ > (size_t)(right - left) * (bottom - top) / 100;
    }

    // The XInput slot a session's retroarch.cfg gives player 1, -1 without a controller.
    int joypad_slot(const std::string& game) const {
        const std::string cfg = text_of(paths.sessions() / game / "retroarch.cfg");
        if (cfg.find("input_joypad_driver = \"xinput\"") == std::string::npos) return -1;
        const std::string key = "input_player1_joypad_index = \"";
        const size_t at = cfg.find(key);
        return at == std::string::npos ? 0 : atoi(cfg.c_str() + at + key.size()); // slot 0 is RetroArch's default
    }

    // Red and Blue in the game runtime joined by the cable (each holding its Viridian save), played by
    // this program over their test channels (--test-pads: muted, achievements off). Red talks to the
    // receptionist first; Blue only 9 s later.
    void cable() {
        m_own_appdata = true;
        profile_with_save_a();
        {
            const auto text = read_file(o.app / "games.json");
            std::string err;
            const auto catalog = app::parse_games_json(std::string(text.begin(), text.end()), &err);
            app::InstalledGame red, blue;
            for (const auto& g : catalog) {
                if (g.id == "pokered") red.game = g;
                if (g.id == "pokeblue") blue.game = g;
            }
            app::SaveLibrary library(paths);
            library.load(&err);
            library.set_installed({red, blue});
            require(library.import_save("pokeblue", o.save_b, &m_blue, &err) == app::SaveEdit::Ok, "cannot import " + o.save_b.string());
            if (library.cartridge_save("pokeblue") != m_blue) library.swap("pokeblue", m_blue);
        }
        const HWND w = start(L" --play pokered,pokeblue --link pokered,pokeblue --mute --test-pads --unplug-at 150"
                             L" --then-open menu-2,cable-menu,close-menu@100");
        resize_client(w, 1280, 720);
        wait_live_games(w, 2, 30);
        auto log_has = [&](const std::string& text) { return text_of(paths.host_log()).find(text) != std::string::npos; };
        auto wait_log = [&](const std::string& text, int seconds) {
            for (const auto until = Clock::now() + std::chrono::seconds(seconds); !log_has(text);) {
                require(Clock::now() < until, "host.log never said: " + text);
                Sleep(50);
            }
        };
        wait_log("plugged in (connecting)", 40);
        wait_log("connecting, the plug ends pulse", 20);
        // The plug ends pulse while connecting (60-100 %, 1.2 s): two pictures half a period apart differ there.
        const std::string log = text_of(paths.host_log());
        const size_t at = log.find(": plug ends ");
        require(at != std::string::npos, "no plug end positions in host.log");
        double x1 = 0, y1 = 0, x2 = 0, y2 = 0, size = 0;
        require(sscanf(log.c_str() + at, ": plug ends %lf,%lf and %lf,%lf, size %lf", &x1, &y1, &x2, &y2, &size) == 5,
                "cannot read the plug end positions");
        // host.log gives page positions; the page sits below the app's title strip in the picture.
        const int strip = strip_px();
        y1 += strip;
        y2 += strip;
        auto plug_level = [&](double cx, double cy) {
            double sum = 0;
            int n = 0;
            const int h = std::max(2, (int)(size / 3));
            for (int y = (int)cy - h; y <= (int)cy + h; y++)
                for (int x = (int)cx - h; x <= (int)cx + h; x++) {
                    if (x < 0 || y < 0 || x >= m_last_w || y >= m_last_h) continue;
                    const uint8_t* p = &m_last[((size_t)y * m_last_w + x) * 4];
                    sum += p[0] + p[1] + p[2];
                    n++;
                }
            return n ? sum / n : 0.0;
        };
        double low = 1e9, high = -1;
        for (int k = 0; k < 8; k++) {
            require(capture(w, "cable-connecting-" + std::to_string(k)), "cannot capture the connecting cable");
            const double v = plug_level(x1, y1);
            low = std::min(low, v);
            high = std::max(high, v);
            Sleep(150);
        }
        require(high - low > 12, "the plug ends do not pulse while connecting (levels " + std::to_string(low) + " to " +
                                     std::to_string(high) + ")");
        say("  connecting: the plug ends pulse (plug level %.0f to %.0f over 1.2 s)", low, high);

        // Play both games to the Cable Club over their test channels.
        platform::RetroArchCommands ch[2];
        const char* instances[2] = {"pokered-1", "pokeblue-1"};
        for (int i = 0; i < 2; i++) {
            uint16_t c = 0, d = 0;
            test_ports(instances[i], &c, &d);
            require(ch[i].attach(c, d, session_cfg_file(instances[i])), "cannot reach the test channel of " + std::string(instances[i]));
        }
        std::string errors[2];
        std::atomic<int> at_counter{0}, in_room{0};
        std::thread players[2];
        for (int i = 0; i < 2; i++)
            players[i] = std::thread([&, i] {
                try {
                    linkplay::RuntimePad pad(ch[i]);
                    linkplay::Player p(pad, i ? "pokeblue" : "pokered", 11 + i);
                    p.boot();
                    p.walk_to_counter();
                    at_counter++;
                    while (at_counter < 2) p.wait_frames(2);
                    if (i == 1) p.wait_frames(60 * 9); // Red waits at the receptionist meanwhile
                    for (int tries = 0; tries < 6 && !p.talk_at_counter(); tries++) p.wait_frames(30);
                    p.choose_room(false);
                    in_room++;
                } catch (const std::exception& e) {
                    errors[i] = e.what();
                }
            });
        for (auto& t : players) t.join();
        require(errors[0].empty() && errors[1].empty(), "a game did not reach the Cable Club: " + errors[0] + " " + errors[1]);
        wait_log("the games talk", 20);
        Sleep(1500);
        require(capture(w, "cable-connected"), "cannot capture the connected cable");
        const std::string after = text_of(paths.host_log());
        require(count_of(after, "link toast 'Link cable connected'") == 1, "not exactly one 'connected' toast");
        require(after.find("COVERS A SCREEN") == std::string::npos, "a link toast covered a game screen");
        const size_t toast = after.find("link toast 'Link cable connected'");
        say("  %s", after.substr(toast, after.find('\n', toast) - toast).c_str());
        const bool waited = after.find("link toast 'Waiting for") != std::string::npos;
        say("  Red waited 9 s for Blue at the receptionist: %s", waited ? "the cable named Blue" : "the games answered at once, nothing to name");

        // The menus' labels: each glyph drawn as a glyph, never as a solid box in the text colour.
        menu_labels(w, "menu of handheld 2 open", "cable-menu-handheld", 4); // Use another controller, Fullscreen, the cable, Turn off
        menu_labels(w, "--then-open cable-menu: open", "cable-menu-cable", 1);

        // Unplugged by the test option, as the cable menu does; both games keep running.
        wait_log("--unplug-at: taking out 1 cable", 150);
        wait_log("link toast 'Link cable unplugged'", 10);
        for (int i = 0; i < 2; i++) {
            std::vector<uint8_t> a, b;
            require(ch[i].read(0xFFD3, 2, &a), std::string(instances[i]) + " does not answer after the unplug");
            Sleep(300);
            require(ch[i].read(0xFFD3, 2, &b) && a != b, std::string(instances[i]) + " stopped after the unplug");
        }
        require(capture(w, "cable-unplugged"), "cannot capture after the unplug");
        require(text_of(paths.host_log()).find("COVERS A SCREEN") == std::string::npos, "a link toast covered a game screen");
        close_normally(w, 40);
        sessions_in_log(2);
        no_locks_left();
        app::SaveLibrary reader(paths);
        std::string err;
        reader.load(&err);
        for (const std::string& id : {m_red, m_blue})
            require(app::gen1::check(read_file(reader.canonical_path(id))) == app::gen1::Check::Ok, "a save is not valid after quit");
        say("PASS window cable: plugged in, the plug ends pulsed while connecting, one 'connected' toast once both games talked, "
            "every link toast clear of the game screens, unplugged with both games running on, both saves valid after quit");
    }

    void event_box() {
        m_own_appdata = true;
        profile_with_save_a();
        const std::string runtime_before = listing(o.runtime), roms_before = listing(o.roms);
        const auto red_before = read_file(o.save_a);
        std::error_code ec;
        std::string wheel_err;
        const fs::path kept = paths.root / "event-gifts" / "gen1-mew-mario.pk1";
        fs::create_directories(kept.parent_path());
        fs::copy_file(o.gift, kept, ec);
        require(!ec, "cannot copy --gift");
        auto log_has = [&](const std::string& text) { return text_of(paths.host_log()).find(text) != std::string::npos; };
        auto wait_log = [&](const std::string& text, int seconds) {
            for (const auto until = Clock::now() + std::chrono::seconds(seconds); !log_has(text);) {
                require(Clock::now() < until, "host.log never said: " + text);
                Sleep(50);
            }
        };
        // The box as host.log placed it last, and Red's screen: one never over the other.
        auto box_clear = [&](const std::string& what) {
            const std::string log = text_of(paths.host_log());
            const size_t b = log.rfind("event box "), at = log.find(", at ", log.rfind(": '" + what)), scr = log.rfind(": screen ");
            require(b != std::string::npos && at != std::string::npos && scr != std::string::npos, "host.log does not place the box (" + what + ")");
            double x, y, w, h, sx, sy, sw, sh;
            require(sscanf(log.c_str() + at, ", at %lf,%lf,%lfx%lf", &x, &y, &w, &h) == 4 && sscanf(log.c_str() + scr, ": screen %lf,%lf,%lfx%lf", &sx, &sy, &sw, &sh) == 4,
                    "cannot read the box's place");
            require(w > 0 && (x + w <= sx || sx + sw <= x || y + h <= sy || sy + sh <= y), "the box lies over the game's picture (" + what + ")");
            say("  '%s': box %.0f,%.0f %.0fx%.0f, screen %.0f,%.0f %.0fx%.0f", what.c_str(), x, y, w, h, sx, sy, sw, sh);
        };
        HWND w = start(L" --play pokered --mute --test-pads --then-open wait-8,event-gift-1,wait-3,gift-pick-0,gift-go,wait-9,gift-go,wait-gift-trade,unplug");
        resize_client(w, 1280, 720);
        wait_live_games(w, 1, 40);
        wait_log("the wheel for pokered-1, 2 of 2 left, ready to spin", 40);
        Sleep(1200);
        require(capture(w, "event-wheel"), "cannot capture the wheel");
        wait_log("event wheel: spun for save " + m_red + ", it stops on gen1-mew-mario", 20);
        require(text_of(paths.root / "event-wheel.json").find("gen1-mew-mario") != std::string::npos, "the spin is not written down before it turns");
        Sleep(1500);
        require(capture(w, "event-wheel-turning"), "cannot capture the turning wheel");
        wait_log("event wheel: stopped on gen1-mew-mario", 20);
        Sleep(800);
        require(capture(w, "event-wheel-won"), "cannot capture the prize");
        wait_log("Gambatte for the cable", 20);
        wait_log("for save " + m_red + ", on link cable", 60);
        wait_log("Go to the Trade Center", 20);
        Sleep(1200);
        picture_with_games(w, "event-box-waiting");
        box_clear("Go to the Trade Center");
        platform::RetroArchCommands ch;
        uint16_t c = 0, d = 0;
        // Red started again: its latest session's channel.
        const std::string inst = log_has("[pokered-2] test channel") ? "pokered-2" : "pokered-1";
        test_ports(inst, &c, &d);
        require(ch.attach(c, d, session_cfg_file(inst)), "cannot reach the test channel of " + inst);
        std::string error;
        std::atomic<bool> trading{false};
        std::thread player([&] {
            try {
                linkplay::RuntimePad pad(ch);
                linkplay::Player p(pad, "pokered", 11);
                p.boot();
                p.walk_to_counter();
                std::string said;
                if (!p.talk_at_counter(&said)) throw std::runtime_error("the receptionist did not connect the game (" + said + ")");
                p.choose_room(false);
                p.sit_down();
                p.wait_for_trade_screen();
                trading = true;
                p.wait_frames(150);
                p.trade();
            } catch (const std::exception& e) {
                error = e.what();
                trading = true;
            }
        });
        while (!trading) Sleep(50);
        Sleep(400);
        picture_with_games(w, "event-box-choosing");
        for (int i = 0; i < 1200 && error.empty() && !log_has("event box: asked before the cable comes out in the middle of the trade"); i++) Sleep(100);
        Sleep(1000);
        capture(w, "event-stop");
        player.join();
        require(error.empty(), "Red did not get through the trade: " + error);
        wait_log("gen1-mew-mario is in the game, and the game has saved", 20);
        Sleep(1500);
        picture_with_games(w, "event-box-done");
        box_clear("Mew is in your game");
        require(log_has("event box: asked before the cable comes out in the middle of the trade"), "an unplug in the middle of the trade was not asked about");
        require(!log_has("its cable is out"), "the cable came out in the middle of the trade");
        require(text_of(paths.library()).find("gen1-mew-mario") == std::string::npos, "the save is marked before it is stored");
        close_normally(w, 40);
        require(text_of(paths.library()).find("gen1-mew-mario") != std::string::npos, "the stored save is not marked");
        {
            app::SaveLibrary reader(paths);
            std::string err;
            reader.load(&err);
            const auto after = read_file(reader.canonical_path(m_red));
            app::gen1::Info info;
            require(app::gen1::parse(after, &info) && info.owned[150], "the stored save does not own No.151");
        }
        // The same day, in the dark theme: no second spin.
        w = start(L" --play pokered --mute --test-pads --then-open theme-ultraball,wait-8,event-gift-1,wait-2,gift-go,wait-8");
        resize_client(w, 1280, 720);
        wait_live_games(w, 1, 40);
        wait_log("the wheel for pokered-1, 1 of 2 left, spun today", 40);
        Sleep(3500);
        require(capture(w, "event-wheel-spent"), "cannot capture the wheel after its spin");
        {
            const std::string log = text_of(paths.host_log()); // both runs': the latest start's part
            const size_t start_at = log.rfind("Poke Vault starting");
            require(start_at != std::string::npos && log.find("event wheel: spun", start_at) == std::string::npos, "the wheel turned twice in a day");
        }
        close_normally(w, 40);
        // Another day: only the other gift is left, and its file cannot be downloaded here.
        require(app::wheel::store(paths.root / "event-wheel.json", {"2020-01-01", "gen1-mew-mario", m_red}, &wheel_err), "cannot set the wheel back");
        w = start(L" --play pokered --mute --test-pads --then-open theme-ultraball,wait-8,event-gift-1,wait-3,gift-go,wait-9,gift-go,wait-30");
        resize_client(w, 1280, 720);
        wait_live_games(w, 1, 40);
        wait_log("the wheel for pokered-1, 1 of 2 left, ready to spin", 40);
        wait_log("gen1-surfing-pikachu-yoshira is not downloaded: a muted run", 30);
        Sleep(1200);
        require(capture(w, "event-wheel-offline"), "cannot capture the wheel");
        close_normally(w, 40);
        no_locks_left();
        require(read_file(o.save_a) == red_before && listing(o.runtime) == runtime_before && listing(o.roms) == roms_before,
                "the start save, the runtime or the ROMs changed");
        say("PASS window event-box: spun once, restarted for the cable, traded, asked before an unplug, marked once stored, no second spin that day");
    }

    // Red and Blue as Super Game Boys on mGBA, the cable that starts them again on Gambatte (after
    // a Cancel, then a yes), the link, the unplug and the way back. Watched for flashes all along.
    void sgb() {
        m_own_appdata = true;
        profile_with_save_a();
        {
            const auto text = read_file(o.app / "games.json");
            std::string err;
            const auto catalog = app::parse_games_json(std::string(text.begin(), text.end()), &err);
            app::InstalledGame red, blue;
            for (const auto& g : catalog) {
                if (g.id == "pokered") red.game = g;
                if (g.id == "pokeblue") blue.game = g;
            }
            app::SaveLibrary library(paths);
            library.load(&err);
            library.set_installed({red, blue});
            require(library.import_save("pokeblue", o.save_b, &m_blue, &err) == app::SaveEdit::Ok, "cannot import " + o.save_b.string());
            if (library.cartridge_save("pokeblue") != m_blue) library.swap("pokeblue", m_blue);
        }
        const auto red_before = read_file(o.save_a), blue_before = read_file(o.save_b);
        const std::string runtime_before = listing(o.runtime), roms_before = listing(o.roms);
        FlashWatch watch(m_desk ? m_desk : (m_desk = CreateDesktopW(L"pokevault-check", NULL, NULL, 0, GENERIC_ALL, NULL)));
        watch.start();
        const auto t0 = Clock::now();
        // Plugged at 15 s (answered Cancel), again at 21 s (answered Restart); unplugged at 200 s
        // (the offer answered Restart: both back on mGBA).
        const HWND w = start(L" --play pokered,pokeblue --mute --test-pads --unplug-at 200"
                             L" --then-open wait-15,plug-1-2,wait-3,plug-1-2 --answer-restart cancel,restart,restart");
        resize_client(w, 1280, 720);
        wait_live_games(w, 2, 40);
        std::string log = wait_log("[pokeblue-1] core mgba (Super Game Boy)", 5);
        require(log.find("[pokered-1] core mgba (Super Game Boy)") != std::string::npos, "Red does not run on mGBA as a Super Game Boy");
        require(log.find("[pokered-1] link port") == std::string::npos && log.find("[pokeblue-1] link port") == std::string::npos,
                "a game on mGBA has a link port");
        for (const char* inst : {"pokered-1", "pokeblue-1"}) {
            const std::string co = text_of(paths.sessions() / inst / "config" / "core-options.cfg");
            require(co.find("mgba_gb_model = \"Super Game Boy\"") != std::string::npos && co.find("mgba_sgb_borders = \"ON\"") != std::string::npos,
                    std::string(inst) + " is not set up as a Super Game Boy with its border");
            require(text_of(paths.sessions() / inst / "retroarch.cfg").find("cheevos_enable = \"false\"") != std::string::npos,
                    "achievements are not off in a muted run");
            require(!fs::exists(paths.sessions() / inst / "system" / "sgb_bios.bin"), "a Super Game Boy BIOS is in the session");
        }
        Sleep(4000); // the game sends its border and colours
        auto game_rects = [&](std::vector<RECT>* rects) {
            rects->clear();
            for (const WinState& s : live_games(w)) {
                require(!(s.style & (WS_CAPTION | WS_THICKFRAME | WS_SYSMENU)) && (s.ex & WS_EX_TOOLWINDOW), "a game window is not the app's");
                rects->push_back(s.r);
            }
        };
        std::vector<RECT> sgb_rects, gb_rects;
        game_rects(&sgb_rects);
        require(sgb_rects.size() == 2, "two game windows were expected");
        POINT origin{0, 0};
        ClientToScreen(w, &origin);
        require(capture(w, "sgb-live-host"), "the app's picture is empty");
        std::vector<uint8_t> comp = m_last;
        for (const WinState& s : live_games(w)) {
            const int gw = s.r.right - s.r.left, gh = s.r.bottom - s.r.top;
            require(std::abs(gw * 7 - gh * 8) <= 8, "a Super Game Boy window is not 8:7 (" + std::to_string(gw) + "x" + std::to_string(gh) + ")");
            const RECT c{s.r.left - origin.x, s.r.top - origin.y, s.r.right - origin.x, s.r.bottom - origin.y};
            require(fits_drawn_screen(c), "a Super Game Boy window does not sit exactly on its drawn screen");
            std::vector<uint8_t> gpx;
            int pw = 0, ph = 0;
            require(window_picture(s.w, &gpx, &pw, &ph) && platform::is_first_frame((const uint32_t*)gpx.data(), gpx.size() / 4),
                    "a Super Game Boy window shows no picture");
            // The border's colours around the game: more than the four shades of a plain Game Boy.
            std::set<uint32_t> colours;
            for (size_t i = 0; i + 3 < gpx.size(); i += 4) colours.insert((uint32_t)gpx[i] | gpx[i + 1] << 8 | gpx[i + 2] << 16);
            say("  Super Game Boy window %dx%d at %ld,%ld: %zu colours", gw, gh, c.left, c.top, colours.size());
            require(colours.size() > 4, "the Super Game Boy picture has no colours beyond a Game Boy's four");
            for (int y = 0; y < ph; y++)
                for (int x = 0; x < pw; x++) {
                    const int cx = c.left + x, cy = c.top + y;
                    if (cx < 0 || cy < 0 || cx >= m_last_w || cy >= m_last_h) continue;
                    memcpy(&comp[((size_t)cy * m_last_w + cx) * 4], &gpx[((size_t)y * pw + x) * 4], 4);
                }
        }
        pictures::write_png_bgra(o.out / "sgb-live.png", comp.data(), (uint32_t)m_last_w, (uint32_t)m_last_h, (uint32_t)m_last_w * 4);
        // The command interface on mGBA: a memory read answers (the live Pokédex reads this way).
        {
            platform::RetroArchCommands ch;
            uint16_t c = 0, d = 0;
            test_ports("pokered-1", &c, &d);
            require(ch.attach(c, d, session_cfg_file("pokered-1")), "cannot reach Red's test channel on mGBA");
            std::vector<uint8_t> a;
            require(ch.read(0xD2F7, 19, &a) && a.size() == 19, "a memory read on mGBA got no answer");
            say("  memory read on mGBA answered (19 bytes of the owned flags)");
        }

        // The first plug: the dialog, Cancel focused; Cancel changes nothing.
        log = wait_log("restart dialog: ", 30);
        require(log.find("(Cancel focused)") != std::string::npos, "the restart dialog does not open on Cancel");
        Sleep(600);
        require(capture(w, "sgb-dialog"), "cannot capture the restart dialog");
        log = wait_log("restart dialog answered: Cancel", 10);
        Sleep(1500);
        require(log.find("restart: pokered") == std::string::npos && log.find("restart: pokeblue") == std::string::npos &&
                    log.find("plugged in") == std::string::npos,
                "Cancel restarted a game or plugged a cable");
        require(live_games(w).size() == 2, "after Cancel both games are not running on");
        say("  plug 1: the dialog named both games with Cancel focused; Cancel left both on mGBA, no cable");

        // The second plug, answered Restart: both stored, started again on Gambatte, the cable plugs in.
        log = wait_log("restart dialog answered: Restart and connect", 30);
        const auto asked = Clock::now();
        log = wait_log("restart: both games run on Gambatte; the cable plugs in", 60);
        say("  restarted and back in %.1f s", seconds_since(asked));
        for (const char* inst : {"pokered-1", "pokeblue-1"}) {
            require(log.find(std::string("restart: ") + inst + " turned off in ") != std::string::npos, std::string(inst) + " did not turn off for the restart");
            require(log.find("[" + std::string(inst) + "] SAVE_FILES before WM_CLOSE: status received") != std::string::npos,
                    std::string(inst) + ": no save flush on mGBA");
        }
        require(count_of(log, "starting again on gambatte") == 2, "not both games started again on Gambatte");
        require(count_of(log, "session ended (1, problem 0), committed=1") >= 2, "the mGBA sessions did not end clean and stored");
        // The saves after a title-screen visit on mGBA: the same bytes (the cartridge RAM, raw). Read
        // as files: loading the library here would take the running games' locks for stale ones.
        {
            const auto red_after = read_file(paths.saves() / (m_red + ".sav")), blue_after = read_file(paths.saves() / (m_blue + ".sav"));
            require(red_after.size() == 32768 && blue_after.size() == 32768, "a save is not 32 KiB after mGBA");
            // The title screen decompresses its Pokemon pictures into the three sprite buffers at the
            // start of the cartridge RAM (3 x 0x188 bytes, scratch, never part of the game's save):
            // everything after them is the same.
            constexpr size_t kSpriteBuffers = 3 * 0x188; // bytes 0..0x497
            auto kept = [&](const char* name, const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
                require(a.size() == b.size(), std::string(name) + "'s save changed size on mGBA");
                size_t changed = 0, last = 0;
                for (size_t i = 0; i < a.size(); i++)
                    if (a[i] != b[i]) changed++, last = i;
                require(changed == 0 || last < kSpriteBuffers,
                        std::string(name) + ": mGBA changed a save it only booted (byte " + std::to_string(last) +
                            " is past the sprite buffers)");
                say("  %s: %zu byte(s) changed, all in the sprite buffers", name, changed);
            };
            kept("Red", red_after, red_before);
            kept("Blue", blue_after, blue_before);
            say("  saves after mGBA: 32768 bytes each, the save itself identical to the imported ones");
        }
        wait_log("plugged in (connecting)", 40);
        wait_log("connecting, the plug ends pulse", 20);
        wait_log_count("shows again ", 2, 30);
        log = text_of(paths.host_log());
        for (size_t at = log.find("restart: p"); at != std::string::npos; at = log.find("restart: p", at + 9))
            say("  %s", log.substr(at, log.find('\n', at) - at).c_str());
        game_rects(&gb_rects);
        require(gb_rects.size() == 2, "two game windows were expected after the restart");
        for (const RECT& r : gb_rects) {
            const int gw = r.right - r.left, gh = r.bottom - r.top;
            require(std::abs(gw * 9 - gh * 10) <= 10, "a Game Boy window is not 10:9 after the restart");
        }

        // Linked: both games to the Cable Club over their (new) test channels.
        platform::RetroArchCommands ch[2];
        const char* instances[2] = {"pokered-1", "pokeblue-1"};
        for (int i = 0; i < 2; i++) {
            uint16_t c = 0, d = 0;
            test_ports(instances[i], &c, &d);
            require(ch[i].attach(c, d, session_cfg_file(instances[i])), "cannot reach the test channel of " + std::string(instances[i]));
        }
        std::string errors[2];
        std::atomic<int> at_counter{0};
        std::thread players[2];
        for (int i = 0; i < 2; i++)
            players[i] = std::thread([&, i] {
                try {
                    linkplay::RuntimePad pad(ch[i]);
                    linkplay::Player p(pad, i ? "pokeblue" : "pokered", 11 + i);
                    p.boot();
                    p.walk_to_counter();
                    at_counter++;
                    while (at_counter < 2) p.wait_frames(2);
                    if (i == 1) p.wait_frames(60 * 3);
                    for (int tries = 0; tries < 6 && !p.talk_at_counter(); tries++) p.wait_frames(30);
                    p.choose_room(false);
                } catch (const std::exception& e) {
                    errors[i] = e.what();
                }
            });
        for (auto& t : players) t.join();
        require(errors[0].empty() && errors[1].empty(), "a game did not reach the Cable Club: " + errors[0] + " " + errors[1]);
        wait_log("the games talk", 20);
        Sleep(1500);
        require(capture(w, "sgb-linked"), "cannot capture the linked games");
        log = text_of(paths.host_log());
        require(count_of(log, "link toast 'Link cable connected'") == 1, "not exactly one 'connected' toast");
        require(log.find("COVERS A SCREEN") == std::string::npos, "a link toast covered a game screen");
        say("  linked after the restart: the games talk, one 'connected' toast (sgb-linked.png)");

        // The unplug offers the way back; Restart: both on mGBA again, with their border.
        wait_log("--unplug-at: taking out 1 cable", 200);
        log = wait_log("Super Game Boy offer: ", 15);
        require(log.find("(Keep playing focused)") != std::string::npos, "the offer does not open on Keep playing");
        Sleep(600);
        require(capture(w, "sgb-offer"), "cannot capture the offer");
        wait_log("Super Game Boy offer answered: Restart", 10);
        wait_log_count("starting again on mgba as a Super Game Boy", 2, 60);
        wait_log_count("shows again ", 4, 40);
        Sleep(2000);
        std::vector<RECT> back;
        game_rects(&back);
        require(back.size() == 2, "two game windows were expected after the way back");
        for (const RECT& r : back) {
            const int gw = r.right - r.left, gh = r.bottom - r.top;
            require(std::abs(gw * 7 - gh * 8) <= 8, "a game is not back at 8:7 after the way back");
        }
        require(capture(w, "sgb-back"), "cannot capture after the way back");
        say("  unplugged: the offer opened on Keep playing; Restart brought both back on mGBA at 8:7 (sgb-back.png)");
        close_normally(w, 40);
        watch.stop();

        // No flash: every RetroArch window seen was the app's, on a drawn screen, at one of its two sizes.
        std::vector<RECT> allowed = sgb_rects;
        allowed.insert(allowed.end(), gb_rects.begin(), gb_rects.end());
        allowed.insert(allowed.end(), back.begin(), back.end());
        const auto seen = watch.seen();
        require(!seen.empty(), "the watch never saw a game window");
        for (const auto& v : seen) {
            bool ok = false;
            for (const RECT& r : allowed) ok = ok || EqualRect(&v.s.r, &r);
            if (!ok || v.s.owner != w || !(v.s.ex & WS_EX_TOOLWINDOW) || (v.s.style & (WS_CAPTION | WS_THICKFRAME)))
                throw Failure("a RetroArch window could be seen at " + std::to_string(v.t) + " s outside the drawn screens or not as the app's: " +
                              describe(v.s));
        }
        say("  no flash: a RetroArch window could be seen %zu times, always on a drawn screen at its 8:7 or 10:9 size", seen.size());
        no_locks_left();
        app::SaveLibrary reader(paths);
        std::string err;
        reader.load(&err);
        for (const std::string& id : {m_red, m_blue})
            require(app::gen1::check(read_file(reader.canonical_path(id))) == app::gen1::Check::Ok, "a save is not valid after quit");
        require(!fs::exists(o.data / "appdata" / "RetroArch"), "RetroArch wrote to APPDATA");
        require(listing(o.runtime) == runtime_before, "something in the game runtime folder changed");
        require(listing(o.roms) == roms_before, "something in the ROMs folder changed");
        say("  the whole run took %.0f s", seconds_since(t0));
        say("PASS window sgb");
    }

    // After `opened` is in host.log, waits for `count` new "menu label" lines, takes a picture and
    // checks that the first glyph of each label is not a filled box: the ink of its box (the label's
    // height square at its left) must stay well under a solid fill.
    void menu_labels(HWND w, const std::string& opened, const std::string& picture, int count, bool last = false) {
        size_t from = std::string::npos;
        for (const auto until = Clock::now() + std::chrono::seconds(130);;) {
            const std::string log = text_of(paths.host_log());
            from = last ? log.rfind(opened) : log.find(opened);
            if (from != std::string::npos && count_of(log.substr(from), "menu label '") >= (size_t)count) break;
            require(Clock::now() < until, "host.log never listed the labels after: " + opened);
            Sleep(50);
        }
        Sleep(300);
        require(capture(w, picture), "cannot capture " + picture);
        const std::string log = text_of(paths.host_log()).substr(from);
        size_t at = 0;
        for (int k = 0; k < count; k++) {
            at = log.find("menu label '", at);
            const size_t q = log.find("' at ", at + 12);
            const std::string label = log.substr(at + 12, q - at - 12);
            double x = 0, y = 0, lw = 0, lh = 0;
            require(sscanf(log.c_str() + q, "' at %lf,%lf,%lfx%lf", &x, &y, &lw, &lh) == 4, "cannot read a label box");
            y += strip_px(); // a page position; the page sits below the app's title strip in the picture
            at = q;
            // The background just left of the label; ink = clearly different from it.
            auto px = [&](int X, int Y) { return &m_last[((size_t)Y * m_last_w + X) * 4]; };
            const int by = (int)(y + lh / 2), bx = (int)x - 3;
            require(bx > 0 && by > 0 && bx < m_last_w && by < m_last_h, "a label box is outside the picture");
            const uint8_t* bg = px(bx, by);
            // Over the label's whole height: a glyph leaves gaps, a filled quad does not.
            auto ink = [&](double x0, double x1) {
                int n = 0, hit = 0;
                for (int Y = (int)y; Y < (int)(y + lh); Y++)
                    for (int X = (int)x0; X < (int)x1; X++) {
                        if (X < 0 || Y < 0 || X >= m_last_w || Y >= m_last_h) continue;
                        const uint8_t* p = px(X, Y);
                        n++;
                        hit += std::abs(p[0] - bg[0]) + std::abs(p[1] - bg[1]) + std::abs(p[2] - bg[2]) > 90;
                    }
                return n ? (double)hit / n : 0.0;
            };
            const double first = ink(x, x + lh * 0.55), whole = ink(x, x + lw);
            say("  label '%s': ink %.0f %% in its first glyph box, %.0f %% over the label", label.c_str(), first * 100,
                whole * 100);
            require(first < 0.7, "the label '" + label + "' starts with a solid box (ink " + std::to_string((int)(first * 100)) +
                                     " %): its first glyphs are not drawn as text");
        }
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

    // host.log from the first `marker` on (empty when it is not there).
    std::string log_after(const std::string& marker) {
        const std::string t = text_of(paths.host_log());
        const size_t at = t.find(marker);
        return at == std::string::npos ? std::string() : t.substr(at);
    }

    void dex() {
        m_own_appdata = true;
        auto scene = [&](const char* what) { return o.scenes.empty() || ("," + o.scenes + ",").find("," + std::string(what) + ",") != std::string::npos; };
        if (scene("national")) {
            if (o.gen3_saves.empty()) say("  the National Pokédex NOT CHECKED (no --gen3-saves)");
            else dex_national();
        }
        if (!scene("red") && !scene("gen2")) {
            say("PASS window dex: the National Pokédex");
            return;
        }
        dex_pass("red", {{"pokered", o.save_a}}, {"pokeblue"}, 15);
        if (o.gen2_saves.empty()) {
            say("  Gold and Crystal NOT CHECKED (no --gen2-saves)");
            say("PASS (Gen 2 not checked) window dex: Red and Blue");
            return;
        }
        dex_pass("gen2", {{"pokegold", o.gen2_saves / "gold_cable.sav"}, {"pokecrystal", o.gen2_saves / "crystal_cable.sav"}}, {},
                 15);
        say("PASS window dex: Red and Blue, Gold and Crystal");
    }

    // A DS save as the Pokédex reads it: one whole copy owning `species` (Gen 4: the general block with its
    // footer and checksum; Gen 5: the Pokédex block and its checksum), the rest erased.
    static std::vector<uint8_t> made_ds_save(app::gen45::Layout layout, const std::vector<int>& species) {
        std::vector<uint8_t> s(app::gen45::kSaveSize, 0xFF);
        const app::gen45::Geometry g = app::gen45::geometry(layout);
        auto le = [&](size_t at, uint32_t v, int n) {
            for (int i = 0; i < n; i++) s[at + i] = (uint8_t)(v >> (8 * i));
        };
        const size_t dex = g.dex; // Gen 4: inside the general block at 0; Gen 5: the Pokédex block itself
        const size_t start = app::gen45::gen4(layout) ? 0 : g.dex, end = app::gen45::gen4(layout) ? g.block : g.dex + g.block;
        std::fill(s.begin() + start, s.begin() + end, 0);
        le(dex, 0xBEEFCAFE, 4);
        for (int n : species) s[dex + g.owned + (n - 1) / 8] |= (uint8_t)(1 << ((n - 1) % 8));
        if (app::gen45::gen4(layout)) {
            le(g.block - g.footer, 1, 4);
            le(g.block - 0xC, (uint32_t)g.block, 4);
            le(g.block - 0x8, 0x20060623, 4);
            le(g.block - 2, app::gen45::crc16(&s[0], g.block - g.footer), 2);
        } else {
            le(g.dex + g.block + 2, app::gen45::crc16(&s[g.dex], g.block), 2);
        }
        return s;
    }

    // A Game Boy Advance save as the games write it, with nothing in it but a trainer's name (A-Z) and a play
    // time: one whole copy of fourteen signed sectors with their checksums, the rest erased.
    static std::vector<uint8_t> made_gen3_save(app::gen3::Layout layout, const std::string& name, int hours) {
        std::vector<uint8_t> f(app::gen3::kFlashSize, 0xFF);
        auto le = [&](size_t at, uint32_t v, int n) {
            for (int i = 0; i < n; i++) f[at + i] = (uint8_t)(v >> (8 * i));
        };
        for (int id = 0; id < 14; id++) {
            const size_t at = (size_t)id * app::gen3::kSectorSize;
            std::fill(f.begin() + at, f.begin() + at + app::gen3::kSectorSize, (uint8_t)0);
            if (id == 0) {
                for (size_t i = 0; i < 8; i++) f[at + i] = i < name.size() ? (uint8_t)(0xBB + name[i] - 'A') : 0xFF;
                le(at + 0x0E, (uint32_t)hours, 2);
                f[at + 0x10] = 12;
                le(at + 0xAC, layout == app::gen3::Layout::FireRedLeafGreen ? 1u : layout == app::gen3::Layout::Emerald ? 0x5A3C9E17u : 0u, 4);
            }
            le(at + 0xFF4, (uint32_t)id, 2);
            le(at + 0xFF8, app::gen3::kSectorSignature, 4);
            le(at + 0xFFC, 1, 4);
            le(at + 0xFF6, app::gen3::sector_checksum(&f[at], app::gen3::sector_size(layout, id)), 2);
        }
        return f;
    }

    // The National Pokédex with no game running: Emerald's save owning No.252 and No.386 (set in a copy,
    // in both copies of the save's trainer section, resealed), every game of the ROMs folder installed.
    void dex_national() {
        fresh_profile(true);
        const std::vector<uint8_t> raw = read_file(o.gen3_saves / "emerald" / "emerald-center.srm");
        std::vector<uint8_t> sram, footer;
        require(app::gen3::split(raw, &sram, &footer) && app::gen3::detect(sram) == app::gen3::Layout::Emerald,
                "emerald-center.srm is not an Emerald save");
        const int before = app::gen3::owned_count(sram);
        for (size_t at = 0; at < app::gen3::kFlashSize; at += app::gen3::kSectorSize) {
            uint8_t* sec = &sram[at];
            const int id = sec[0xFF4] | sec[0xFF5] << 8;
            const uint32_t sig = sec[0xFF8] | sec[0xFF9] << 8 | sec[0xFFA] << 16 | (uint32_t)sec[0xFFB] << 24;
            if (id != 0 || sig != app::gen3::kSectorSignature) continue;
            for (int n : {252, 386}) sec[0x28 + (n - 1) / 8] |= (uint8_t)(1 << ((n - 1) % 8));
            const uint16_t sum = app::gen3::sector_checksum(sec, app::gen3::sector_size(app::gen3::Layout::Emerald, 0));
            sec[0xFF6] = (uint8_t)sum;
            sec[0xFF7] = (uint8_t)(sum >> 8);
        }
        app::gen1::Info info;
        require(app::gen3::parse(sram, &info) && info.owned[251] && info.owned[385], "the edited copy does not own No.252 and No.386");
        const int owned = (int)info.owned.count();
        say("  Emerald's save: owned %d, %d after the edit (No.252 and No.386)", before, owned);
        sram.insert(sram.end(), footer.begin(), footer.end());
        const fs::path copy = o.data / "emerald-national.srm";
        std::string werr;
        require(platform::write_file_atomic(copy, sram.data(), sram.size(), &werr), "cannot write the edited copy: " + werr);
        {
            const auto text = read_file(o.app / "games.json");
            std::string err;
            const auto catalog = app::parse_games_json(std::string(text.begin(), text.end()), &err);
            app::InstalledGame em;
            for (const auto& g : catalog)
                if (g.id == "pokeemerald") em.game = g;
            require(em.game.id == "pokeemerald", "games.json has no Emerald");
            app::SaveLibrary library(paths);
            library.load(&err);
            library.set_installed({em});
            std::string id;
            if (library.import_save("pokeemerald", copy, &id, &err) != app::SaveEdit::Ok) require(false, "cannot import the Emerald save: " + err);
            if (library.cartridge_save("pokeemerald") != id) library.swap("pokeemerald", id);
            // Made-up DS saves: a Platinum one owning No.387 and No.493, a Black one owning No.494 and No.649.
            for (const auto& [game_id, layout, species] :
                 std::vector<std::tuple<std::string, app::gen45::Layout, std::vector<int>>>{
                     {"pokeplatinum", app::gen45::Layout::Platinum, {387, 493}}, {"pokeblack", app::gen45::Layout::BlackWhite, {494, 649}}}) {
                app::InstalledGame ds;
                for (const auto& g : catalog)
                    if (g.id == game_id) ds.game = g;
                library.set_installed({em, ds});
                // A new save in the cartridge, its file then written as the game would.
                const std::vector<uint8_t> save = made_ds_save(layout, species);
                std::string ds_id;
                const app::SaveEdit made = library.create_save(game_id, &ds_id, &err);
                require(made == app::SaveEdit::Ok, "cannot make a save for " + game_id);
                require(platform::write_file_atomic(library.canonical_path(ds_id), save.data(), save.size(), &werr),
                        "cannot write " + game_id + "'s save");
                app::gen1::OwnedSet owned;
                require(app::gen45::read(save, &owned) == layout && (int)owned.count() == 2, game_id + "'s save does not read back");
            }
        }
        // The ROMs folder is scanned first (a fresh data folder hashes every ROM): the steps wait for it,
        // and the pictures stream out of Black 2's ROM on a worker meanwhile.
        HWND w = start(L" --mute --then-open wait-scan,wait-8,pokedex-open,wait-2,pad-1-rb,wait-2,pad-1-rb,wait-2,pad-1-rb,wait-4,"
                       L"pad-1-rb,wait-4,pad-1-a,wait-3,pad-1-left,wait-3,pad-1-b,wait-1,pokedex-end,wait-4,pokedex-close");
        resize_client(w, 1280, 720);
        wait_log("Pokedex: 649 pictures from pokeblack2", 120);
        {
            const std::string log = text_of(paths.host_log());
            const size_t at = log.find("Pokedex: 649 pictures from pokeblack2");
            say("  %s", log.substr(at, log.find('\n', at) - at).c_str()); // how long the read took, and how much it unpacked
        }
        wait_log("Pokedex view: ", 60);
        // Kanto first, then RB: Johto, Hoenn, Sinnoh, Unova.
        wait_log("Pokedex: jumped to Johto (No.152 Chikorita) by RB", 60);
        wait_log("Pokedex: jumped to Hoenn (No.252 Treecko) by RB", 10);
        wait_log("Pokedex: jumped to Sinnoh (No.387 Turtwig) by RB", 10);
        wait_log("Pokedex: Sinnoh in view", 5);
        Sleep(1500);
        require(capture(w, "dex-national-sinnoh-1280"), "cannot capture the Pokédex at Sinnoh");
        wait_log("Pokedex: jumped to Unova (No.494 Victini) by RB", 10);
        wait_log("Pokedex: Unova in view", 5);
        Sleep(1500);
        require(capture(w, "dex-national-unova-1280"), "cannot capture the Pokédex at Unova");
        wait_log("Pokedex: card No.494 Victini by Enter, in 1 save(s), with its picture", 10);
        Sleep(800);
        require(capture(w, "dex-national-card-494"), "cannot capture No.494's card");
        wait_log("Pokedex: card No.493 Arceus by Left, in 1 save(s), with its picture", 10);
        Sleep(800);
        require(capture(w, "dex-national-card-493"), "cannot capture No.493's card");
        wait_log("--then-open pokedex-end: the list's last species focused", 15);
        Sleep(1500);
        const std::string end = log_after("--then-open pokedex-end");
        require(end.find("to No.649 in view") != std::string::npos, "the list's end is not in view after End");
        require(capture(w, "dex-national-end-1280"), "cannot capture the list's end");
        // Wider: more columns.
        resize_client(w, 1910, 800);
        Sleep(1500);
        require(capture(w, "dex-national-end-1910x800"), "cannot capture the Pokédex at 1910x800");
        const std::string wide = log_after("--then-open pokedex-end");
        const size_t cols_at = wide.rfind("Pokedex view: ");
        require(cols_at != std::string::npos, "no view line at 1910x800");
        const int cols_wide = std::atoi(wide.c_str() + cols_at + 14);
        const size_t first_view = text_of(paths.host_log()).find("Pokedex view: ");
        const int cols_first = std::atoi(text_of(paths.host_log()).c_str() + first_view + 14);
        require(cols_wide > cols_first, "the columns did not follow the width (" + std::to_string(cols_first) + " and " +
                                            std::to_string(cols_wide) + ")");
        const std::string all = text_of(paths.host_log());
        require(all.find("649 species, pictures from pokeblack2") != std::string::npos, "the Pokédex is not 649 long with Black 2's pictures");
        say("  National Pokédex: 649 species, Black 2's pictures; RB to Johto, Hoenn, Sinnoh and Unova, No.494's and No.493's cards, "
            "No.649 at the end; %d columns at 1280x720, %d at 1910x800",
            cols_first, cols_wide);
        close_normally(w, 45);
    }

    // One start: the `played` games hold their saves and are played to them, the `blank` ones stay at
    // their title screens. The Pokédex opens over the title screens for 3 s, then again `wait` s later.
    void dex_pass(const std::string& tag, const std::vector<std::pair<std::string, fs::path>>& played,
                  const std::vector<std::string>& blank, int wait) {
        constexpr int kPikachu = 25;
        fresh_profile(true);
        std::map<std::string, std::string> save_of; // game -> save id
        std::map<std::string, app::gen1::OwnedSet> owned_before;
        {
            const auto text = read_file(o.app / "games.json");
            std::string err;
            const auto catalog = app::parse_games_json(std::string(text.begin(), text.end()), &err);
            std::vector<app::InstalledGame> installed;
            for (const auto& g : catalog)
                for (const auto& [game, file] : played)
                    if (g.id == game) installed.push_back(app::InstalledGame{g});
            require(installed.size() == played.size(), "games.json lacks a played game");
            app::SaveLibrary library(paths);
            library.load(&err);
            library.set_installed(installed);
            for (const auto& [game, file] : played) {
                std::string id;
                if (library.import_save(game, file, &id, &err) != app::SaveEdit::Ok) require(false, "cannot import " + file.string() + ": " + err);
                if (library.cartridge_save(game) != id) library.swap(game, id);
                require(library.cartridge_save(game) == id, "the imported save is not in the cartridge of " + game);
                save_of[game] = id;
                const app::SaveSummary sum = library.summarize(id);
                require(sum.valid, file.string() + " is not a valid save");
                require(!sum.info.owned[kPikachu - 1], file.string() + " owns Pikachu already");
                owned_before[game] = sum.info.owned;
            }
        }
        std::string list;
        for (const auto& [game, file] : played) list += (list.empty() ? "" : ",") + game;
        for (const auto& game : blank) list += "," + game;
        HWND w = start(L" --play " + std::wstring(list.begin(), list.end()) + L" --mute --test-pads --then-open pokedex,wait-" +
                       std::to_wstring(wait) + L",pokedex-open,wait-12,turn-off-1@10");
        resize_client(w, 1280, 720);

        // 1. Over the title screens: every game answers, none is readable.
        std::vector<std::string> games;
        for (const auto& [game, file] : played) games.push_back(game);
        for (const auto& game : blank) games.push_back(game);
        for (const auto& game : games) wait_log("Pokedex live: " + game + "-1 not readable", 25);
        for (const auto until = Clock::now() + std::chrono::seconds(10);
             log_after("game windows covered by host overlay").find("game windows uncovered") == std::string::npos;) {
            require(Clock::now() < until, "the Pokédex did not minimise after 3 s");
            Sleep(100);
        }
        const std::string first = log_after("Pokedex live read 1:");
        require(first.find("readable, owns") == std::string::npos, "a game at its title screen gave owned flags");
        require(first.find("Pokedex unsaved catches") == std::string::npos, "the Pokédex counted a catch at the title screens");
        const size_t reads_open = count_of(text_of(paths.host_log()), "Pokedex live read ");
        require(reads_open >= 1 && reads_open <= 3, "the Pokédex read " + std::to_string(reads_open) + " times in 3 s");
        say("  over the title screens: %zu read(s) in 3 s, no game readable", reads_open);

        // 2. The played games go to their saves (in parallel); the Pokédex is minimised meanwhile.
        const auto boot_start = Clock::now();
        std::map<std::string, std::unique_ptr<platform::RetroArchCommands>> ch;
        for (const auto& [game, file] : played) {
            uint16_t c = 0, d = 0;
            test_ports(game + "-1", &c, &d);
            ch[game] = std::make_unique<platform::RetroArchCommands>();
            require(ch[game]->attach(c, d, session_cfg_file(game + "-1")), "cannot reach the test channel of " + game);
        }
        std::map<std::string, std::string> errors;
        std::vector<std::thread> players;
        uint32_t seed = 21;
        for (const auto& [game, file] : played) {
            errors[game];
            players.emplace_back([&, game = game, seed = seed++] {
                try {
                    linkplay::RuntimePad pad(*ch[game]);
                    if (app::dex::generation_of_game(game)->number == 2) linkplay::Gen2Player(pad, game, seed).boot();
                    else linkplay::Player(pad, game, seed).boot();
                } catch (const std::exception& e) {
                    errors[game] = e.what();
                }
            });
        }
        for (auto& t : players) t.join();
        for (const auto& [game, e] : errors) require(e.empty(), game + " did not reach its save: " + e);
        say("  %s at their saves after %.1f s", tag.c_str(), seconds_since(boot_start));
        require(count_of(text_of(paths.host_log()), "Pokedex live read ") == reads_open,
                "the Pokédex read the games while it was minimised");

        // 3. A catch: the owned flag of Pikachu, set in memory where the game sets it (pret symbols).
        for (const auto& [game, file] : played) {
            const uint32_t flags = game == "pokecrystal" ? 0xDE99
                                   : game == "pokegold" || game == "pokesilver" ? 0xDBE4
                                   : game == "pokeyellow" ? 0xD2F6 : 0xD2F7;
            const uint32_t bytes = app::dex::generation_of_game(game)->number == 2 ? 32 : 19;
            std::vector<uint8_t> now;
            require(ch[game]->read(flags, bytes, &now), game + ": cannot read its owned flags");
            require(app::gen1::read_owned(now.data(), bytes == 19 ? 151 : 251) == owned_before[game],
                    game + ": the owned flags in memory are not the save's");
            const uint32_t at = flags + (kPikachu - 1) / 8;
            require(ch[game]->write(at, {(uint8_t)(now[(kPikachu - 1) / 8] | 1 << (kPikachu - 1) % 8)}), game + ": cannot write");
        }
        const std::string opened_again = "game windows covered by host overlay";
        require(count_of(text_of(paths.host_log()), opened_again) == 1,
                "the Pokédex opened again before the games were at their saves: raise the wait");

        // 4. The Pokédex opened again: exactly that catch, not saved yet, and its pop.
        wait_log("Pokedex unsaved catches: [25]", wait + 30);
        for (const auto& [game, file] : played)
            wait_log(game + "-1 readable, owns " + std::to_string(owned_before[game].count() + 1), 5);
        {
            std::istringstream lines(text_of(paths.host_log()));
            std::string line;
            while (std::getline(lines, line))
                if (line.find("Pokedex unsaved catches: [") != std::string::npos)
                    require(line.find("Pokedex unsaved catches: [25];") != std::string::npos, "a catch that was not made: " + line);
        }
        wait_log("Pokedex: unsaved catch No.025 Pikachu pops", 5);
        const auto pop_at = Clock::now();
        require(capture(w, "dex-" + tag + "-pop"), "cannot capture the pop");
        Sleep(700);
        require(capture(w, "dex-" + tag + "-1280"), "cannot capture the Pokédex");
        resize_client(w, 1910, 1060);
        Sleep(700);
        require(capture(w, "dex-" + tag + "-1910"), "cannot capture the Pokédex at 1910x1060");
        // Paced: one read on opening and one every 2 s, never one a frame.
        while (seconds_since(pop_at) < 6) Sleep(100);
        const size_t open_reads = count_of(log_after("Pokedex unsaved catches: [25]"), "Pokedex live read ");
        require(open_reads >= 2 && open_reads <= 5, "the open Pokédex read " + std::to_string(open_reads) + " times in about 6 s");
        for (const auto& game : blank) {
            const std::string after = log_after("Pokedex live: " + game + "-1 ");
            require(after.find(game + "-1 readable") == std::string::npos, game + " at its title screen gave owned flags");
        }
        const std::string covered = log_after(opened_again);
        require(covered.find("(sound level 1.00)") != std::string::npos, "the focused game did not keep its sound under the Pokédex");
        say("  opened again: Pikachu shown as caught, not saved yet, with one pop; %zu reads in about 6 s open; the focused game "
            "kept its sound",
            open_reads);

        // 5. The first game turned off (15 s after the second opening): what it said is gone.
        wait_log("--then-open turn-off-1: turning off handheld 1", 20);
        app::gen1::OwnedSet committed;
        for (const auto& [game, file] : played) committed |= owned_before[game];
        std::string want;
        if (played.size() == 1) {
            want = "Pokedex unsaved catches: []; owned " + std::to_string(committed.count()) + ";";
        } else {
            std::string rest;
            for (size_t i = 1; i < played.size(); i++) rest += (rest.empty() ? "" : ",") + played[i].first;
            committed.set(kPikachu - 1);
            want = "Pokedex unsaved catches: [25]; owned " + std::to_string(committed.count()) + "; unsaved in [" + rest + "]";
        }
        wait_log(want, 25);
        say("  %s turned off: its live catch is gone (%s)", played[0].first.c_str(), want.c_str());

        // 6. Turned off without saving in the game: the stored saves still lack Pikachu.
        close_normally(w, 45);
        sessions_in_log((int)games.size());
        no_locks_left();
        app::SaveLibrary library(paths);
        std::string err;
        library.load(&err);
        for (const auto& [game, file] : played) {
            const app::SaveSummary sum = library.summarize(save_of[game]);
            require(sum.valid && sum.info.owned == owned_before[game], game + ": the stored save changed its owned flags");
        }
        say("  turned off: the stored saves are unchanged (no Pikachu)");
    }

    // The host UI by controller alone, with simulated presses judged by the app's own rule: from the
    // shelf to Settings and the other theme, the Pokédex open and closed, a save put in Red's
    // cartridge and taken back with Y, a save deleted and brought back with a click on the toast's
    // Undo, a save put in whose Undo is gone after its toast, Red started; then, with Red on
    // controller slot 1, that controller's presses are not the host's while controller 2 still moves
    // it, Stadium's confirm cancelled with B, Yellow started and Ctrl+Tab going between the two, and
    // F11's fullscreen and back. Pictures at 1280x720 and 1910x1060.
    void pad() {
        m_own_appdata = true;
        profile_with_save_a();
        std::string other;
        size_t saves = 0;
        {
            std::string err;
            app::SaveLibrary library(paths);
            library.load(&err);
            require(library.create_save("pokered", &other, &err) == app::SaveEdit::Ok, "cannot make a second Red save: " + err);
            require(library.swap("pokered", m_red) == app::SaveEdit::Ok, "cannot put Red's save back in its cartridge");
            saves = library.saves_for_game("pokered").size();
        }
        const std::vector<std::string> steps = {
            "pad-1-rb", "pad-1-rb", "pad-1-right", "pad-1-down", "pad-1-right", "wait-5",    // Settings, the theme
            "pad-1-menu", "pad-1-right", "pad-1-right", "pad-1-a", "wait-5",                  // the profile, the Pokédex
            "pad-1-b", "pad-1-b", "pad-1-lb", "pad-1-lb", "pad-1-x", "pad-1-down", "pad-1-left", "pad-1-a", "wait-4", // put in
            "pad-1-y",                                                                        // Undo
            "pad-1-down", "pad-1-right", "pad-1-right", "pad-1-right", "pad-1-a", "wait-5",   // the delete confirm
            "pad-1-right", "pad-1-a", "click-undo",                                           // Delete, Undo clicked
            "pad-1-a", "wait-8", "undo",                                                      // put in; its Undo is gone
            "pad-1-lb", "pad-1-a", "wait-25",                                                 // Red starts
            "pad-1-rb", "pad-2-rb", "wait-4", "pad-2-lb",                                     // slot 1 is Red's
            "confirm-pokestadium", "wait-2", "pad-2-b",                                       // Stadium's confirm, B
            "play-pokeyellow", "wait-20", "key-ctrl-tab", "key-ctrl-tab", "key-ctrl-shift-tab",
            "fullscreen", "wait-4", "fullscreen", "wait-3"};
        std::wstring list;
        for (const auto& st : steps) list += (list.empty() ? L"" : L",") + std::wstring(st.begin(), st.end());
        HWND w = start(L" --mute --then-open " + list + L"@4");
        resize_client(w, 1280, 720);
        // Each step by name: the next simulated press of that name in host.log after the last step,
        // and the state of the host UI logged after it.
        size_t at = 0, press_at = 0; // after the last step; where its press is
        const std::string state = "host UI: ";
        auto after = [&](const std::string& what, int seconds) { // the position of `what` after the last step
            const auto t0 = Clock::now();
            for (;;) {
                const std::string t = text_of(paths.host_log());
                if (const size_t p = t.find(what, at); p != std::string::npos) return std::make_pair(t, p);
                require(seconds_since(t0) < seconds, "host.log does not say \"" + what + "\" after " + std::to_string(seconds) + " s");
                Sleep(50);
            }
        };
        auto step = [&](const std::string& press, const std::string& expect, const std::string& what) {
            at = press_at = after("--then-open " + press + ": controller", 40).second + 1;
            const auto [t, p] = after(state, 10);
            const std::string one = t.substr(p, t.find('\n', p) - p);
            at = p + 1;
            require(one.find(expect) != std::string::npos, what + ": expected \"" + expect + "\" in: " + one);
            return one;
        };
        auto logged = [&](const std::string& what, int seconds) {
            const auto [t, p] = after(what, seconds);
            at = p + 1;
            return t.substr(p, t.find('\n', p) - p);
        };
        auto said_by_press = [&](const std::string& what) { // a line the last step's press made, before its state
            const std::string t = text_of(paths.host_log());
            const size_t p = t.find(what, press_at);
            require(p != std::string::npos && p < at, "the press before did not log \"" + what + "\"");
            return t.substr(p, t.find('\n', p) - p);
        };
        auto pictures = [&](const std::string& name) {
            require(capture(w, "pad-" + name + "-1280"), "cannot capture " + name);
            resize_client(w, 1910, 1060);
            Sleep(700);
            require(capture(w, "pad-" + name + "-1910"), "cannot capture " + name + " at 1910x1060");
            resize_client(w, 1280, 720);
            Sleep(400);
        };
        const std::string n = std::to_string(saves), n_less = std::to_string(saves - 1);
        step("pad-1-rb", "tab saves", "RB from the shelf");
        step("pad-1-rb", "tab settings", "RB again");
        step("pad-1-right", "settings general row 0", "Right into General's settings");
        step("pad-1-down", "settings general row 1", "Down to the theme row");
        step("pad-1-right", "theme ultraball", "Right on the theme row");
        Sleep(500);
        pictures("settings");
        step("pad-1-menu", "zone tabs, tab focus 2", "Menu opens the tabs");
        step("pad-1-right", "tab focus 5", "Right to the profile");
        step("pad-1-right", "tab focus 3", "Right to the Pokédex dock");
        step("pad-1-a", "Pokedex open", "A on the dock");
        Sleep(600);
        pictures("pokedex");
        step("pad-1-b", "Pokedex closed", "B closes the Pokédex");
        step("pad-1-b", "zone content", "B leaves the tabs");
        step("pad-1-lb", "tab saves", "LB");
        const std::string shelf = step("pad-1-lb", "tab library", "LB again: the shelf");
        require(shelf.find("selected pokered") != std::string::npos, "the shelf does not start on Red: " + shelf);
        step("pad-1-x", "tab saves", "X: Manage save");
        step("pad-1-down", "tab saves", "Down to the second save");
        step("pad-1-left", "col 0", "Left to Put in cartridge");
        step("pad-1-a", "pokered=" + other, "A on Put in cartridge");
        said_by_press("offers Undo for 6 s");
        Sleep(300);
        pictures("undo");
        step("pad-1-y", "pokered=" + m_red, "Y: Undo of the swap");
        require(said_by_press("undo of the swap").find("done") != std::string::npos, "the swap was not undone");
        step("pad-1-down", "tab saves", "Down");
        step("pad-1-right", "tab saves", "Right");
        step("pad-1-right", "tab saves", "Right");
        step("pad-1-right", "tab saves", "Right to Delete");
        step("pad-1-a", "dialog 5", "A on Delete: the confirm");
        Sleep(400);
        pictures("delete-confirm");
        step("pad-1-right", "dialog 5", "Right to Delete in the confirm");
        step("pad-1-a", "saves of the selected cart " + n_less, "Delete");
        require(logged("--then-open click-undo:", 10).find("the pill is shown") != std::string::npos, "no Undo pill to click");
        require(logged("undo of the deletion of '" + other + "'", 5).find("done") != std::string::npos,
                "the click on Undo did not bring the save back");
        step("pad-1-a", "pokered=" + other, "A puts the save brought back in");
        require(logged("--then-open undo:", 15).find("no Undo offered") != std::string::npos,
                "the Undo was still offered 8 s after its toast");
        step("pad-1-lb", "tab library", "LB to the shelf");
        step("pad-1-a", "games 1", "A on the shelf starts Red");
        wait_live_games(w, 1, 30);
        // Controller 1 is Red's (slot 1): its press is not the host's, and no state follows it.
        {
            const std::string line = logged("--then-open pad-1-rb: controller 1 rb:", 60);
            require(line.find("not for the host UI") != std::string::npos, "controller 1 moved the host UI while Red reads it: " + line);
            const auto [t, theirs] = after("--then-open pad-2-rb:", 10);
            require(t.find(state, at) > theirs, "a state of the host UI followed controller 1's press");
        }
        step("pad-2-rb", "tab saves", "controller 2 RB while Red runs on slot 1");
        Sleep(400);
        pictures("saves-with-game");
        step("pad-2-lb", "tab library", "controller 2 LB back to the stage");
        require(joypad_slot("pokered-1") == 0, "Red does not read controller slot 1");
        // Stadium's confirm (opened by --then-open confirm-pokestadium, as Play opens it, so no
        // Stadium build is needed) asks first to turn Red off; B on controller 2 cancels, Red runs on.
        logged("Play: pokestadium asks first to turn off the running games", 20);
        step("pad-2-b", "dialog 0", "B cancels Stadium's confirm");
        // Yellow on slot 2; Ctrl+Tab from Yellow (focused, it started last) to Red and back, and
        // Ctrl+Shift+Tab to Red again.
        wait_live_games(w, 2, 40);
        logged("--then-open key-ctrl-tab", 40);
        require(logged("Ctrl+Tab: focus handheld ", 5).find("handheld 1") != std::string::npos, "Ctrl+Tab from Yellow does not go to Red");
        logged("--then-open key-ctrl-tab", 10);
        require(logged("Ctrl+Tab: focus handheld ", 5).find("handheld 2") != std::string::npos, "Ctrl+Tab from Red does not go to Yellow");
        logged("--then-open key-ctrl-shift-tab", 10);
        require(logged("Ctrl+Shift+Tab: focus handheld ", 5).find("handheld 1") != std::string::npos,
                "Ctrl+Shift+Tab from Yellow does not go to Red");
        // F11's toggle with both on the stage: borderless fullscreen and back, the games still running.
        logged("fullscreen on (borderless)", 20);
        Sleep(1500);
        require(capture(w, "pad-fullscreen"), "cannot capture the fullscreen window");
        logged("fullscreen off", 20);
        Sleep(1000);
        wait_live_games(w, 2, 10);
        close_normally(w, 40);
        sessions_in_log(2);
        no_locks_left();
        {
            std::string err;
            app::SaveLibrary library(paths);
            library.load(&err);
            require(library.cartridge_save("pokered") == other, "Red's cartridge does not hold the save put in last");
            const auto rec = library.record(other);
            require(rec && !rec->deleted, "the deleted save did not come back with Undo");
            require(library.saves_for_game("pokered").size() == saves, "Red has not all its saves");
        }
        say("PASS window pad: Settings and the theme, the Pokédex, Put in cartridge undone with Y, Delete undone with a click, "
            "no Undo after its toast, Red started, all by controller; controller 1 kept for Red (slot 1) while controller 2 "
            "moved the host UI and cancelled Stadium's confirm with B; Ctrl+Tab and Ctrl+Shift+Tab between Red and Yellow; "
            "fullscreen and back with both running");
    }

    // Two games of --pair in the game runtime with a cable, the window at --size: the menus of the
    // second handheld and of the cable, with every label drawn as text (no game is played).
    void menus() {
        m_own_appdata = true;
        profile_with_save_a();
        const std::wstring pair = platform::path_from_utf8(o.pair).wstring();
        const HWND w = start(L" --play " + pair + L" --link " + pair + L" --mute --then-open settings,saves,library,menu-2,cable-menu,close-menu@20");
        resize_client(w, o.width, o.height);
        wait_live_games(w, 2, 30);
        menu_labels(w, "menu of handheld 2 open", "menus-handheld", 4); // Use another controller, Fullscreen, the cable, Turn off
        menu_labels(w, "--then-open cable-menu: open", "menus-cable", 1);
        close_normally(w, 40);
        no_locks_left();
        say("PASS window menus %s at %dx%d: every label of the handheld and cable menus drawn as text", o.pair.c_str(),
            o.width, o.height);
    }

    void stage() {
        m_own_appdata = true;
        const auto two = std::wstring(L" --play pokered,pokeblue --mute");

        // The Pokédex over two games: stills of both screens, then the live windows again at once.
        profile_with_save_a();
        HWND w = start(two + L" --then-open pokedex@8");
        resize_client(w, 1280, 720);
        wait_live_games(w, 2, 7);
        POINT origin{};
        ClientToScreen(w, &origin);
        std::vector<RECT> screens;
        for (const auto until = Clock::now() + std::chrono::seconds(10);;) {
            const auto games = live_games(w);
            if (games.empty()) break;
            if (games.size() == 2) {
                screens.clear();
                for (const auto& g : games) {
                    RECT r = g.r;
                    OffsetRect(&r, -origin.x, -origin.y);
                    screens.push_back(r);
                }
            }
            require(Clock::now() < until, "the Pokédex did not hide the game windows");
            Sleep(15);
        }
        require(capture(w, "stage-pokedex"), "cannot capture the Pokédex over the stills");
        require(screens.size() == 2, "the two game screens were not seen before the Pokédex");
        for (const auto& r : screens)
            require(picture_in(r), "a game screen under the Pokédex is blank (" + std::to_string(r.left) + "," +
                                       std::to_string(r.top) + "): no still of its last picture");
        for (auto game : {"pokered-1", "pokeblue-1"})
            require(fs::exists(paths.sessions() / game / "retroarch.cfg"), "a game stopped under the Pokédex");
        // The host logs the frame it uncovers the stage; the live windows must be back right after.
        const std::string uncovered = "game windows uncovered";
        const size_t before = count_of(text_of(paths.host_log()), uncovered);
        auto said = Clock::time_point{}, shown = Clock::time_point{};
        for (const auto until = Clock::now() + std::chrono::seconds(10); said == Clock::time_point{} || shown == Clock::time_point{};) {
            require(Clock::now() < until, "the live windows did not come back after the Pokédex");
            if (shown == Clock::time_point{} && live_games(w).size() == 2) shown = Clock::now();
            if (said == Clock::time_point{} && count_of(text_of(paths.host_log()), uncovered) > before) said = Clock::now();
            Sleep(15);
        }
        const long long restore = shown <= said ? 0 : std::chrono::duration_cast<std::chrono::milliseconds>(shown - said).count();
        require(restore <= 250, "the live windows came back " + std::to_string(restore) + " ms after the stage was uncovered, not within 250 ms");
        close_normally(w, 35);
        sessions_in_log(2);
        no_locks_left();
        say("  Pokédex hid both live windows over stills that are not blank, restored them %lld ms after the stage was "
            "uncovered (polled every 15 ms), both games saved on close", restore);

        // A third game: the shells slide, no live picture outside the stage.
        profile_with_save_a();
        w = start(two + L" --then-open play-pokeyellow@8");
        resize_client(w, 1280, 720);
        wait_live_games(w, 2, 7);
        RECT client{};
        GetClientRect(w, &client);
        origin = {};
        ClientToScreen(w, &origin);
        OffsetRect(&client, origin.x, origin.y);
        bool three = false;
        const auto until = Clock::now() + std::chrono::seconds(20);
        while (Clock::now() < until) {
            const auto games = live_games(w);
            for (const auto& game : games) {
                require(game.r.left >= client.left && game.r.top >= client.top &&
                        game.r.right <= client.right && game.r.bottom <= client.bottom,
                        "a moving game window showed outside the stage");
            }
            if (games.size() == 3) { three = true; break; }
            Sleep(15);
        }
        require(three, "third game never showed");
        require(capture(w, "stage-three-games"), "cannot capture three games");
        require(joypad_slot("pokered-1") == 0 && joypad_slot("pokeblue-1") == 1 && joypad_slot("pokeyellow-1") == 2,
                "controller slots were not assigned in order");
        close_normally(w, 35);
        sessions_in_log(3);
        no_locks_left();
        say("  a third game slid in with every live window inside the stage; slots 0, 1, 2");

        // Four Game Boy games at once: Red, Blue, Yellow and Gold, each on its own controller slot.
        profile_with_save_a();
        w = start(L" --play pokered,pokeblue,pokeyellow,pokegold --mute");
        resize_client(w, 1280, 720);
        const std::vector<std::string> sessions = {"pokered-1", "pokeblue-1", "pokeyellow-1", "pokegold-1"};
        wait_live_games(w, sessions.size(), 40);
        require(text_of(paths.host_log()).find("--play pokegold:") == std::string::npos, "the app refused to play Gold");
        require(capture(w, "stage-four-games"), "cannot capture the games");
        std::set<int> slots;
        for (const auto& game : sessions) {
            const int slot = joypad_slot(game);
            require(slot >= 0 && slot <= 3, game + " has no controller slot");
            slots.insert(slot);
        }
        require(slots == std::set<int>{0, 1, 2, 3}, "the four games do not hold controller slots 0-3");
        close_normally(w, 45);
        sessions_in_log((int)sessions.size());
        no_locks_left();
        say("  four games live together (Red, Blue, Yellow, Gold), slots 0-3, all saved on close");

        // The volume control beside a handheld, clear of both screens.
        profile_with_save_a();
        w = start(two + L" --then-open volume@8");
        resize_client(w, 1280, 720);
        const auto log = wait_log("clear of 2 screens", 20);
        require(log.find("volume popup ") != std::string::npos, "no volume control positions");
        wait_live_games(w, 2, 3);
        require(capture(w, "stage-volume"), "cannot capture the volume control");
        close_normally(w, 35);
        sessions_in_log(2);
        no_locks_left();

        // Closing with games running asks first: Esc keeps both games, Turn off and close ends everything.
        profile_with_save_a();
        m_confirm_close = false;
        w = start(two + L" --answer-close esc,close");
        m_confirm_close = true;
        resize_client(w, 1280, 720);
        wait_live_games(w, 2, 20);
        const std::string opened = "close confirmation opened with Cancel focused";
        PostMessageW(w, WM_CLOSE, 0, 0);
        wait_log_count(opened, 1, 10);
        require(WaitForSingleObject(m_process, 0) == WAIT_TIMEOUT, "the app closed without asking");
        wait_live_games(w, 0, 3); // the dialog covers the stage
        require(capture(w, "stage-close-confirm"), "cannot capture the close confirmation");
        wait_log("close confirmation answered: Cancel", 5); // Esc, as the keyboard hook hands it over
        wait_live_games(w, 2, 5);
        require(WaitForSingleObject(m_process, 0) == WAIT_TIMEOUT, "Esc on the close confirmation closed the app");
        for (auto game : {"pokered-1", "pokeblue-1"})
            require(fs::exists(paths.sessions() / game / "retroarch.cfg"), "a game stopped after Cancel");
        PostMessageW(w, WM_CLOSE, 0, 0);
        wait_log_count(opened, 2, 10);
        wait_log("close confirmation answered: Turn off and close", 5);
        wait_app_ended(35);
        sessions_in_log(2);
        no_locks_left();
        say("  the close box with two games asked first (Cancel focused); Esc kept both games live; "
            "Turn off and close ended the app and its games, both saved, no lock left");
        say("PASS window stage: the Pokédex, three and four games on separate controller slots, the volume control and the "
            "close confirmation");
    }


    // ---------------------------------------------------------------- frame: the app's own title strip

    struct FrameLog {
        int strip = 0, button_w = 0, min_x = 0, page_w = 0, page_h = 0;
        std::string line;
    };

    // The last "window frame: inside ..." line of host.log since the app started.
    FrameLog frame_log() const {
        FrameLog f;
        const std::string t = log_since_start();
        const size_t at = t.rfind("window frame: inside ");
        if (at == std::string::npos) return f;
        f.line = t.substr(at, t.find('\n', at) - at);
        const size_t s = f.line.find("title strip "), b = f.line.find("buttons "), x = f.line.find(" px from x ");
        if (s != std::string::npos) f.strip = atoi(f.line.c_str() + s + 12);
        if (b != std::string::npos) f.button_w = atoi(f.line.c_str() + b + 8);
        if (x != std::string::npos) f.min_x = atoi(f.line.c_str() + x + 11);
        if (const size_t pg = f.line.find(", page "); pg != std::string::npos) sscanf(f.line.c_str() + pg + 7, "%dx%d", &f.page_w, &f.page_h);
        return f;
    }

    // Waits until host.log describes the frame with `what` in it (after a change of size or state).
    FrameLog wait_frame(const std::string& what, int seconds) const {
        const auto at = Clock::now();
        for (;;) {
            const FrameLog f = frame_log();
            if (f.line.find(what) != std::string::npos) return f;
            require(seconds_since(at) < seconds, "host.log does not describe the frame as \"" + what + "\" after " +
                                                    std::to_string(seconds) + " s (last: " + f.line + ")");
            Sleep(100);
        }
    }

    static const char* ht_name(LRESULT h) {
        switch (h) {
        case HTCLIENT: return "client";
        case HTCAPTION: return "caption";
        case HTTOP: return "top";
        case HTTOPLEFT: return "top-left";
        case HTTOPRIGHT: return "top-right";
        case HTLEFT: return "left";
        case HTRIGHT: return "right";
        case HTBOTTOM: return "bottom";
        case HTBOTTOMLEFT: return "bottom-left";
        case HTBOTTOMRIGHT: return "bottom-right";
        case HTMINBUTTON: return "minimise button";
        case HTMAXBUTTON: return "maximise button";
        case HTCLOSE: return "close button";
        case HTSYSMENU: return "system menu";
        case HTNOWHERE: return "nowhere";
        default: return "other";
        }
    }

    struct HitPoint {
        const char* what;
        POINT screen;
        LRESULT want;
    };

    // Asks the window what each point is, as the system does when the pointer is there, and logs a table.
    void hit_table(HWND w, const char* state, const std::vector<HitPoint>& points) {
        say("  what the window answers at each point (%s):", state);
        int bad = 0;
        for (const HitPoint& p : points) {
            DWORD_PTR got = 0;
            SendMessageTimeoutW(w, WM_NCHITTEST, 0, MAKELPARAM(p.screen.x, p.screen.y), SMTO_ABORTIFHUNG, 2000, &got);
            const bool ok = (LRESULT)got == p.want;
            bad += !ok;
            say("    %-34s at %5ld,%5ld  %-16s %s", p.what, p.screen.x, p.screen.y, ht_name((LRESULT)got),
                ok ? "ok" : (std::string("WRONG, expected ") + ht_name(p.want)).c_str());
        }
        require(bad == 0, std::to_string(bad) + " point(s) of the window answered wrong (" + state + ")");
    }

    static POINT on_screen(HWND w, int x, int y) {
        POINT p{x, y};
        ClientToScreen(w, &p);
        return p;
    }

    std::vector<HitPoint> frame_points(HWND w, const FrameLog& f, bool maximized) {
        RECT c{}, wr{};
        GetClientRect(w, &c);
        GetWindowRect(w, &wr);
        const int W = c.right, H = c.bottom, mid = f.strip / 2;
        std::vector<HitPoint> v = {
            {"title strip, middle", on_screen(w, W / 2, mid), HTCAPTION},
            {"title strip, left end", on_screen(w, 40, mid), HTCAPTION},
            {"title strip, just left of minimise", on_screen(w, f.min_x - 2, mid), HTCAPTION},
            {"minimise button", on_screen(w, f.min_x + f.button_w / 2, mid), HTMINBUTTON},
            {"maximise button", on_screen(w, f.min_x + f.button_w + f.button_w / 2, mid), HTMAXBUTTON},
            {"close button", on_screen(w, f.min_x + 2 * f.button_w + f.button_w / 2, mid), HTCLOSE},
            {"page, just below the strip", on_screen(w, W / 2, f.strip), HTCLIENT},
            {"page, middle", on_screen(w, W / 2, H / 2), HTCLIENT},
            {"page, bottom right inside", on_screen(w, W - 2, H - 2), HTCLIENT},
        };
        if (maximized) {
            v.push_back({"top edge (maximised: the strip)", on_screen(w, W / 2, 0), HTCAPTION});
            v.push_back({"top right corner (maximised: close)", on_screen(w, W - 1, 0), HTCLOSE});
        } else {
            v.push_back({"top edge", on_screen(w, W / 2, 1), HTTOP});
            v.push_back({"top edge over the maximise button", on_screen(w, f.min_x + f.button_w + f.button_w / 2, 1), HTTOP});
            v.push_back({"top left corner", on_screen(w, 2, 1), HTTOPLEFT});
            v.push_back({"top right corner", on_screen(w, W - 3, 1), HTTOPRIGHT});
            // The system's own frame around the inside (outside it, invisible).
            const POINT o = on_screen(w, 0, 0);
            const int left = (o.x + wr.left) / 2, right = (o.x + W + wr.right) / 2, bottom = (o.y + H + wr.bottom) / 2;
            v.push_back({"left edge", POINT{left, o.y + H / 2}, HTLEFT});
            v.push_back({"right edge", POINT{right, o.y + H / 2}, HTRIGHT});
            v.push_back({"bottom edge", POINT{o.x + W / 2, bottom}, HTBOTTOM});
            v.push_back({"bottom left corner", POINT{left, bottom}, HTBOTTOMLEFT});
            v.push_back({"bottom right corner", POINT{right, bottom}, HTBOTTOMRIGHT});
        }
        return v;
    }

    // A click on a button of the strip, as the system sends it: down and up over it.
    void strip_click(HWND w, const FrameLog& f, LRESULT code) {
        const int i = code == HTMINBUTTON ? 0 : code == HTMAXBUTTON ? 1 : 2;
        const POINT p = on_screen(w, f.min_x + i * f.button_w + f.button_w / 2, f.strip / 2);
        PostMessageW(w, WM_NCLBUTTONDOWN, (WPARAM)code, MAKELPARAM(p.x, p.y));
        PostMessageW(w, WM_NCLBUTTONUP, (WPARAM)code, MAKELPARAM(p.x, p.y));
        say("  a click on the %s (button messages at %ld,%ld)", ht_name(code), p.x, p.y);
    }

    // The rows of the strip in the last picture.
    std::vector<uint8_t> strip_pixels(int strip) const {
        return std::vector<uint8_t>(m_last.begin(), m_last.begin() + (size_t)m_last_w * std::min(strip, m_last_h) * 4);
    }

    static size_t pixels_differ(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
        if (a.size() != b.size()) return std::max(a.size(), b.size()) / 4;
        size_t n = 0;
        for (size_t i = 0; i + 3 < a.size(); i += 4)
            n += std::abs(a[i] - b[i]) + std::abs(a[i + 1] - b[i + 1]) + std::abs(a[i + 2] - b[i + 2]) > 6;
        return n;
    }

    // Windows that could have a taskbar button: only the app's own.
    void one_taskbar_button(HWND w) {
        struct All {
            std::vector<WinState> v;
        } all;
        EnumDesktopWindows(m_desk, [](HWND h, LPARAM p) -> BOOL {
            const WinState s = state_of(h);
            if (s.visible) ((All*)p)->v.push_back(s);
            return TRUE;
        }, (LPARAM)&all);
        int taskbar = 0;
        for (const WinState& s : all.v) {
            const bool button = (s.ex & WS_EX_APPWINDOW) || (!s.owner && !(s.ex & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)));
            if (!button || s.pid == 0) continue;
            bool ours = s.pid == m_pid;
            for (DWORD pid : job_pids()) ours = ours || pid == s.pid;
            if (!ours) continue;
            taskbar++;
            require(s.w == w, "a window other than Poke Vault's could have a taskbar button: " + describe(s));
        }
        require(taskbar == 1, std::to_string(taskbar) + " windows could have a taskbar button");
        say("  one window could have a taskbar button: the app's");
    }

    // The monitor's work area, and the inside a maximised window must have on it.
    struct WorkArea {
        RECT work{}, monitor{};
        unsigned autohide = 0;
        RECT expected{};
    };
    static WorkArea work_area(HWND w) {
        WorkArea a;
        MONITORINFO mi = {sizeof mi};
        GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &mi);
        a.work = mi.rcWork;
        a.monitor = mi.rcMonitor;
        APPBARDATA abd = {sizeof abd};
        if (SHAppBarMessage(ABM_GETSTATE, &abd) & ABS_AUTOHIDE) {
            const UINT edges[] = {ABE_LEFT, ABE_TOP, ABE_RIGHT, ABE_BOTTOM};
            for (int i = 0; i < 4; i++) {
                APPBARDATA q = {sizeof q};
                q.uEdge = edges[i];
                q.rc = mi.rcMonitor;
                if (SHAppBarMessage(ABM_GETAUTOHIDEBAREX, &q)) a.autohide |= 1u << i;
            }
        }
        a.expected = a.work; // a hidden taskbar's edge keeps a 2 px line free, so it can still be shown
        if (a.autohide & 1) a.expected.left += 2;
        if (a.autohide & 2) a.expected.top += 2;
        if (a.autohide & 4) a.expected.right -= 2;
        if (a.autohide & 8) a.expected.bottom -= 2;
        return a;
    }

    void maximized_bounds(HWND w) {
        const WorkArea a = work_area(w);
        RECT c{};
        GetClientRect(w, &c);
        const POINT o = on_screen(w, 0, 0);
        const RECT in{o.x, o.y, o.x + c.right, o.y + c.bottom};
        say("  maximised: inside %ld,%ld-%ld,%ld; work area %ld,%ld-%ld,%ld; monitor %ld,%ld-%ld,%ld; taskbar hidden on edges %u",
            in.left, in.top, in.right, in.bottom, a.work.left, a.work.top, a.work.right, a.work.bottom, a.monitor.left,
            a.monitor.top, a.monitor.right, a.monitor.bottom, a.autohide);
        require(EqualRect(&in, &a.expected), "the maximised window's inside is not the monitor's work area");
    }

    // The system menu (a "#32768" window of the app) shown on the desktop, or NULL.
    HWND system_menu_window() const {
        struct Find {
            DWORD pid;
            HWND found = NULL;
        } f{m_pid};
        EnumDesktopWindows(m_desk, [](HWND h, LPARAM p) -> BOOL {
            auto* f = (Find*)p;
            wchar_t cls[32] = L"";
            GetClassNameW(h, cls, 32);
            DWORD pid = 0;
            GetWindowThreadProcessId(h, &pid);
            if (pid == f->pid && wcscmp(cls, L"#32768") == 0 && IsWindowVisible(h)) f->found = h;
            return TRUE;
        }, (LPARAM)&f);
        return f.found;
    }

    // The zones the host UI logged after each controller press since the app started, in order.
    std::vector<std::string> zones_logged() const {
        std::vector<std::string> v;
        std::istringstream log(log_since_start());
        for (std::string line; std::getline(log, line);) {
            const size_t at = line.find("host UI: tab ");
            const size_t z = at == std::string::npos ? at : line.find(", zone ", at);
            if (z != std::string::npos) v.push_back(line.substr(z + 7, line.find(',', z + 7) - z - 7));
        }
        return v;
    }

    // Lines of host.log since the app started that hold `what` and not `but_not`.
    size_t lines_with(const std::string& what, const std::string& but_not = "") const {
        size_t n = 0;
        std::istringstream log(log_since_start());
        for (std::string line; std::getline(log, line);)
            n += line.find(what) != std::string::npos && (but_not.empty() || line.find(but_not) == std::string::npos);
        return n;
    }

    // Presses and releases on the strip that are not clicks: none of them may act.
    void no_click(HWND w, const FrameLog& f, const char* what, LRESULT down, LRESULT up, bool up_arrives) {
        const auto at = [&](LRESULT code) {
            const int i = code == HTMINBUTTON ? 0 : code == HTMAXBUTTON ? 1 : code == HTCLOSE ? 2 : -1;
            return i < 0 ? on_screen(w, 300, f.strip / 2) : on_screen(w, f.min_x + i * f.button_w + f.button_w / 2, f.strip / 2);
        };
        const size_t clicks = lines_with(" by click"), asks = lines_with("close confirmation opened");
        const bool zoomed = IsZoomed(w) != FALSE;
        const POINT d = at(down), u = at(up);
        PostMessageW(w, WM_NCLBUTTONDOWN, (WPARAM)down, MAKELPARAM(d.x, d.y));
        if (up_arrives) PostMessageW(w, WM_NCLBUTTONUP, (WPARAM)up, MAKELPARAM(u.x, u.y)); // at once: no time out helps
        Sleep(700);
        require(WaitForSingleObject(m_process, 0) == WAIT_TIMEOUT, std::string(what) + ": the app ended");
        require(lines_with(" by click") == clicks, std::string(what) + ": a button acted");
        require(lines_with("close confirmation opened") == asks, std::string(what) + ": the close confirmation opened");
        require((IsZoomed(w) != FALSE) == zoomed && !IsIconic(w), std::string(what) + ": the window changed");
        say("  %s: no click, the window and the app as they were", what);
    }

    void frame() {
        m_own_appdata = true;

        // 1. The shelf: what each point of the window is, restored and maximised; pictures; one taskbar button.
        fresh_profile(true);
        HWND w = start(L" --mute");
        resize_client(w, 1280, 720);
        FrameLog f = wait_frame("restored", 10);
        say("  %s", f.line.c_str());
        require(f.strip > 0 && f.button_w > 0, "host.log does not describe the title strip");
        one_taskbar_button(w);
        hit_table(w, "restored, 1280x720 page", frame_points(w, f, false));
        Sleep(500);
        require(capture(w, "frame-shelf-1280"), "cannot capture the shelf");
        require(picture_in(RECT{0, 0, (LONG)m_last_w, (LONG)f.strip}), "the title strip is one flat colour");
        {
            // Smaller than the smallest window: the system keeps the inside at 1280 x (720 + the strip).
            SetWindowPos(w, NULL, 0, 0, 800, 500, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            Sleep(800);
            RECT c{};
            GetClientRect(w, &c);
            const int min_w = 1280, min_h = 720 + f.strip;
            for (const auto t0 = Clock::now(); (f = frame_log()).page_w != c.right || f.page_h != c.bottom - f.strip;) {
                require(seconds_since(t0) < 5, "host.log does not describe the page after a resize below the smallest window");
                Sleep(100);
            }
            say("  asked for an 800x500 window: inside %ldx%ld (at least %dx%d), page %dx%d", c.right, c.bottom, min_w, min_h, f.page_w,
                f.page_h);
            require(c.right >= min_w && c.bottom >= min_h, "the window became smaller than the smallest one");
            require(f.page_w >= 1280 && f.page_h >= 720, "the page became smaller than 1280x720");
        }
        resize_client(w, 1910, 1060);
        Sleep(700);
        require(capture(w, "frame-shelf-1910"), "cannot capture the shelf at 1910x1060");
        PostMessageW(w, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
        f = wait_frame("maximised", 10);
        Sleep(700);
        say("  %s", f.line.c_str());
        maximized_bounds(w);
        hit_table(w, "maximised", frame_points(w, f, true));
        require(capture(w, "frame-shelf-maximised"), "cannot capture the maximised shelf");
        PostMessageW(w, WM_SYSCOMMAND, SC_RESTORE, 0);
        f = wait_frame("restored", 10);
        close_normally(w, 20);
        // The other theme: its strip, and the same strip dimmed.
        fresh_profile(true);
        std::ofstream(paths.config(), std::ios::binary)
            << "{\"version\":1,\"profileName\":\"Tester\",\"setupDone\":true,\"uiSounds\":false,\"uiVolume\":0,"
               "\"gameVolume\":0,\"stadiumVolume\":0,\"animations\":true,\"theme\":\"ultraball\"}";
        w = start(L" --mute --then-open front-app,front-other@2");
        resize_client(w, 1280, 720);
        f = frame_log();
        wait_log("window frame: in front: the app (title strip as for the app) [as set", 10);
        Sleep(500);
        require(capture(w, "frame-ultraball"), "cannot capture the other theme");
        const std::vector<uint8_t> ultra = strip_pixels(f.strip);
        wait_log("window frame: in front: another program (title strip dimmed) [as set", 6);
        Sleep(600);
        require(capture(w, "frame-ultraball-dimmed"), "cannot capture the other theme dimmed");
        require(pixels_differ(ultra, strip_pixels(f.strip)) > 0, "the other theme's strip does not dim");
        require(picture_in(RECT{0, 0, (LONG)m_last_w, (LONG)f.strip}), "the other theme's strip is one flat colour");
        say("  the other theme (Ultra Ball): its strip pictured, and dimmed for another program");
        close_normally(w, 20);

        // 2. Red running: the strip looks the same with the game in front as with the app in front,
        //    and dims for another program; the game follows every move, snap, maximise, minimise and
        //    restore; the system menu; its Close and the close button ask first.
        profile_with_save_a();
        m_confirm_close = false;
        // This desktop has no foreground window (nobody works on it): the app is told who is in front
        // (--then-open front-...), and the strip is pictured for each.
        w = start(L" --play pokered --mute --answer-close esc,close --then-open "
                  L"front-game,front-app,front-other,front-real,wait-6,pad-2-menu,pad-2-left,pad-2-up,pad-2-down,pad-2-left,pad-2-down@12");
        m_confirm_close = true;
        resize_client(w, 1280, 720);
        f = frame_log();
        wait_live_games(w, 1, 30);
        wait_log("window frame: in front: nobody (title strip as for the app)", 5);
        wait_log("window frame: in front: a game window (title strip as for the app) [as set", 25);
        Sleep(600);
        require(capture(w, "frame-game-in-front"), "cannot capture the app with the game in front");
        const std::vector<uint8_t> game_front = strip_pixels(f.strip);
        wait_log("window frame: in front: the app (title strip as for the app) [as set", 6);
        Sleep(600);
        require(capture(w, "frame-app-in-front"), "cannot capture the app in front");
        const std::vector<uint8_t> app_front = strip_pixels(f.strip);
        const size_t same = pixels_differ(game_front, app_front);
        say("  the title strip with the game in front and with the app in front: %zu pixel(s) differ", same);
        require(same == 0, "the title strip changes when the game window has the foreground");
        wait_log("window frame: in front: another program (title strip dimmed) [as set", 6);
        Sleep(600);
        require(capture(w, "frame-other-in-front"), "cannot capture the app behind another program");
        const size_t dimmed = pixels_differ(app_front, strip_pixels(f.strip));
        say("  another program in front: the title strip dimmed (%zu pixel(s) differ)", dimmed);
        require(dimmed > 0, "the title strip does not dim for another program");
        wait_log_count("window frame: in front: nobody (title strip as for the app)", 2, 6);
        {
            // The real foreground, with no override: the game window put in front of this desktop.
            const auto games = live_games(w);
            require(games.size() == 1, "Red's window is not shown");
            const HWND game = games[0].w;
            BOOL set = FALSE;
            HWND front = NULL;
            DWORD err = 0;
            std::thread([&] { // a thread of this desktop (the check's own thread is on the user's)
                if (!SetThreadDesktop(m_desk)) {
                    err = GetLastError();
                    return;
                }
                set = SetForegroundWindow(game);
                err = GetLastError();
                Sleep(200);
                front = GetForegroundWindow();
            }).join();
            if (front == game) {
                for (const auto t0 = Clock::now(); !lines_with("window frame: in front: a game window (title strip as for the app)", "[as set");) {
                    require(seconds_since(t0) < 5, "the game window in front (for real) is not seen as a game window");
                    Sleep(100);
                }
                say("  the game window really in front: the app logged \"in front: a game window\" with no override");
            } else {
                say("  this desktop cannot give the foreground to a window (SetForegroundWindow %s, error %lu, foreground %p): "
                    "the real foreground is not checked here; the classification has its own unit test",
                    set ? "returned TRUE" : "returned FALSE", err, (void*)front);
            }
        }
        // Every step: the game window over its drawn screen, owned by the app.
        auto placed = [&](const std::string& label) {
            const auto t0 = Clock::now();
            for (;;) {
                const auto games = live_games(w);
                if (games.size() == 1) {
                    require(games[0].owner == w, label + ": the game window is no longer owned by the app");
                    require(capture(w, "frame-" + label), "cannot capture " + label);
                    const POINT o = on_screen(w, 0, 0);
                    const RECT in{games[0].r.left - o.x, games[0].r.top - o.y, games[0].r.right - o.x, games[0].r.bottom - o.y};
                    if (fits_drawn_screen(in)) {
                        RECT wr{};
                        GetWindowRect(w, &wr);
                        say("  %-24s window %ld,%ld %ldx%ld; game window at %ld,%ld in the inside, %ldx%ld, over its drawn screen, owned",
                            label.c_str(), wr.left, wr.top, wr.right - wr.left, wr.bottom - wr.top, in.left, in.top, in.right - in.left,
                            in.bottom - in.top);
                        return;
                    }
                }
                require(seconds_since(t0) < 8, label + ": the game window is not over its drawn screen after 8 s");
                Sleep(250);
            }
        };
        placed("restored");
        // Presses that are not clicks; then two clicks in one go: both act, in order.
        no_click(w, f, "down on close, up on the strip", HTCLOSE, HTCAPTION, true);
        no_click(w, f, "down on maximise, up on close", HTMAXBUTTON, HTCLOSE, true);
        no_click(w, f, "down on minimise, up outside the window", HTMINBUTTON, HTMINBUTTON, false);
        {
            const size_t clicks = lines_with("maximise/restore by click");
            RECT before{}, after{};
            GetWindowRect(w, &before);
            strip_click(w, f, HTMAXBUTTON);
            strip_click(w, f, HTMAXBUTTON);
            for (const auto t0 = Clock::now(); lines_with("maximise/restore by click") < clicks + 2;) {
                require(seconds_since(t0) < 5, "two clicks on maximise in one go did not both act");
                Sleep(50);
            }
            Sleep(1200);
            GetWindowRect(w, &after);
            require(!IsZoomed(w) && EqualRect(&before, &after), "two clicks on maximise in one go did not leave the window as it was");
            say("  two clicks on maximise in one go: both acted (maximised, restored), the window as before at %ld,%ld %ldx%ld",
                after.left, after.top, after.right - after.left, after.bottom - after.top);
        }
        // Alt or F10 alone: no menu mode with nothing to show (the keys would seem dead).
        {
            PostMessageW(w, WM_SYSCOMMAND, SC_KEYMENU, 0);
            Sleep(500);
            GUITHREADINFO gi = {sizeof gi};
            GetGUIThreadInfo(GetWindowThreadProcessId(w, NULL), &gi);
            say("  Alt alone: the app's thread %s menu mode", (gi.flags & GUI_INMENUMODE) ? "IS IN" : "is not in");
            require(!(gi.flags & GUI_INMENUMODE) && !system_menu_window(), "Alt alone put the window in a menu mode");
        }
        {
            RECT r{};
            GetWindowRect(w, &r);
            SetWindowPos(w, NULL, r.left + 160, r.top + 90, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            placed("moved");
            // Win+Left cannot be pressed on this desktop: the window is put where snapping puts it (the
            // left half of the work area; no smaller than the smallest window).
            const WorkArea a = work_area(w);
            SetWindowPos(w, NULL, a.work.left, a.work.top, (a.work.right - a.work.left) / 2, a.work.bottom - a.work.top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            placed("left-half");
        }
        strip_click(w, f, HTMAXBUTTON);
        wait_frame("maximised", 10);
        placed("maximised");
        maximized_bounds(w);
        strip_click(w, f = frame_log(), HTMAXBUTTON);
        wait_frame("restored", 10);
        placed("restored-again");
        strip_click(w, f = frame_log(), HTMINBUTTON);
        for (const auto t0 = Clock::now(); !IsIconic(w);) {
            require(seconds_since(t0) < 5, "the minimise button did not minimise the window");
            Sleep(50);
        }
        wait_live_games(w, 0, 3);
        say("  minimised: no game window shows");
        PostMessageW(w, WM_SYSCOMMAND, SC_RESTORE, 0); // as a click on the taskbar button does
        for (const auto t0 = Clock::now(); IsIconic(w);) {
            require(seconds_since(t0) < 5, "the window did not come back");
            Sleep(50);
        }
        placed("restored-from-taskbar");
        one_taskbar_button(w);

        // The system menu by Alt+Space, under the left end of the strip.
        PostMessageW(w, WM_SYSCOMMAND, SC_KEYMENU, ' ');
        HWND menu = NULL;
        for (const auto t0 = Clock::now(); !(menu = system_menu_window());) {
            require(seconds_since(t0) < 5, "Alt+Space did not open the system menu");
            Sleep(50);
        }
        RECT mr{};
        GetWindowRect(menu, &mr);
        const POINT strip_left = on_screen(w, 0, f.strip);
        say("  Alt+Space: the system menu at %ld,%ld %ldx%ld (the strip's left end below is at %ld,%ld)", mr.left, mr.top,
            mr.right - mr.left, mr.bottom - mr.top, strip_left.x, strip_left.y);
        {
            // Whether the app's frames go on while the menu is open (the frame loop writes this line).
            const auto t0 = Clock::now();
            while (!lines_with("window frame: system menu opened by Alt+Space") && seconds_since(t0) < 1.5) Sleep(50);
            say("  while the menu is open the app's frames %s (window thread %lu, menu's thread the same)",
                lines_with("window frame: system menu opened by Alt+Space") ? "go on" : "wait for it to close",
                GetWindowThreadProcessId(w, NULL));
        }
        require(std::abs(mr.left - strip_left.x) <= 8 && std::abs(mr.top - strip_left.y) <= 8, "the system menu is not at the title strip");
        PostMessageW(w, WM_CANCELMODE, 0, 0);
        for (const auto t0 = Clock::now(); system_menu_window();) {
            require(seconds_since(t0) < 5, "the system menu did not close");
            Sleep(50);
        }
        wait_log("window frame: system menu opened by Alt+Space", 5);
        // The same from the key itself (Alt+Space arrives as a system character).
        PostMessageW(w, WM_SYSCHAR, ' ', 1 << 29);
        for (const auto t0 = Clock::now(); !system_menu_window();) {
            require(seconds_since(t0) < 5, "Alt+Space's key message did not open the system menu");
            Sleep(50);
        }
        PostMessageW(w, WM_CANCELMODE, 0, 0);
        for (const auto t0 = Clock::now(); system_menu_window();) {
            require(seconds_since(t0) < 5, "the system menu did not close");
            Sleep(50);
        }
        wait_log_count("window frame: system menu opened by Alt+Space", 2, 5);
        say("  Alt+Space's key message opened it too");
        // A right click on the strip: the menu where the pointer is.
        const POINT rc = on_screen(w, 300, f.strip / 2);
        PostMessageW(w, WM_NCRBUTTONUP, HTCAPTION, MAKELPARAM(rc.x, rc.y));
        for (const auto t0 = Clock::now(); !(menu = system_menu_window());) {
            require(seconds_since(t0) < 5, "a right click on the strip did not open the system menu");
            Sleep(50);
        }
        GetWindowRect(menu, &mr);
        PostMessageW(w, WM_CANCELMODE, 0, 0);
        for (const auto t0 = Clock::now(); system_menu_window();) {
            require(seconds_since(t0) < 5, "the system menu did not close");
            Sleep(50);
        }
        wait_log("window frame: system menu opened by a right click", 5);
        say("  a right click on the strip at %ld,%ld: the system menu at %ld,%ld", rc.x, rc.y, mr.left, mr.top);
        require(std::abs(mr.left - rc.x) <= 8 && std::abs(mr.top - rc.y) <= 8, "the right-click menu is not at the pointer");
        // Up from the top-row carts reaches the strip's buttons, Down goes back to the tabs (a second
        // controller: the first is Red's).
        {
            wait_log_count("--then-open pad-2-down: controller 2 down: host UI", 2, 40);
            Sleep(800);
            const std::vector<std::string> want = {"tabs", "row", "frame", "tabs", "row", "content"};
            const std::vector<std::string> got = zones_logged();
            std::string seen;
            for (const auto& z : got) seen += " " + z;
            require(got.size() >= want.size() && std::equal(want.begin(), want.end(), got.end() - want.size()),
                    "with Red running, Menu, Left, Up, Down, Left, Down did not go tabs, row, frame, tabs, row, content:" + seen);
            say("  with Red running, by a second controller: Menu, Left, Up, Down, Left, Down went%s", seen.c_str());
        }
        // Its Close, with a game running: the confirmation, Cancel focused; Esc keeps the game.
        const std::string opened = "close confirmation opened with Cancel focused";
        PostMessageW(w, WM_SYSCOMMAND, SC_CLOSE, 0);
        wait_log_count(opened, 1, 10);
        require(WaitForSingleObject(m_process, 0) == WAIT_TIMEOUT, "the system menu's Close closed the app without asking");
        wait_log("close confirmation answered: Cancel", 5);
        wait_live_games(w, 1, 5);
        say("  the system menu's Close asked first (Cancel focused); Esc kept the game");
        // The close button: the same confirmation; Turn off and close ends the app and the game.
        strip_click(w, f = frame_log(), HTCLOSE);
        wait_log_count(opened, 2, 10);
        wait_log("close confirmation answered: Turn off and close", 5);
        wait_app_ended(35);
        sessions_in_log(1);
        no_locks_left();
        say("  the close button asked the same; Turn off and close ended the app and its game, saved, no lock left");

        // 3. The buttons by controller, with their tooltips; fullscreen has no strip.
        fresh_profile(true);
        const std::vector<std::string> steps = {"pad-1-menu", "pad-1-up", "pad-1-right", "pad-1-right", "pad-1-left",
                                                "pad-1-a", "wait-2", "pad-1-b", "fullscreen", "wait-3", "fullscreen"};
        std::wstring list;
        for (const auto& st : steps) list += (list.empty() ? L"" : L",") + std::wstring(st.begin(), st.end());
        w = start(L" --mute --then-open " + list + L"@4");
        resize_client(w, 1280, 720);
        f = frame_log();
        wait_log("--then-open pad-1-up: controller 1 up: host UI", 20);
        wait_log("zone frame", 5);
        wait_log("tooltip 'Minimise' at", 5);
        wait_log("tooltip 'Close' at", 10);
        wait_log("hint bar: Choose, Back, Tabs", 5);
        wait_log("window frame: maximise/restore by controller", 10);
        for (const auto t0 = Clock::now(); !IsZoomed(w);) {
            require(seconds_since(t0) < 5, "A on the maximise button did not maximise the window");
            Sleep(50);
        }
        wait_log("--then-open pad-1-b", 10);
        for (const auto t0 = Clock::now(); zones_logged().empty() || zones_logged().back() != "tabs";) {
            require(seconds_since(t0) < 5, "B on the strip's buttons did not go back to the tabs");
            Sleep(100);
        }
        say("  by controller: Up from the tabs reached the strip's buttons (tooltips Minimise, Maximise, Close on focus; the "
            "hint bar Choose, Back, Tabs), A on maximise maximised the window, B went back to the tabs");
        wait_log("fullscreen on", 15);
        f = wait_frame("fullscreen", 5);
        say("  %s", f.line.c_str());
        require(f.strip == 0, "fullscreen still has a title strip");
        {
            RECT c{};
            GetClientRect(w, &c);
            DWORD_PTR got = 0;
            const POINT corner = on_screen(w, c.right - 3, 2);
            SendMessageTimeoutW(w, WM_NCHITTEST, 0, MAKELPARAM(corner.x, corner.y), SMTO_ABORTIFHUNG, 2000, &got);
            const WorkArea a = work_area(w);
            const POINT o = on_screen(w, 0, 0);
            const RECT in{o.x, o.y, o.x + c.right, o.y + c.bottom};
            say("  fullscreen: inside %ld,%ld-%ld,%ld, monitor %ld,%ld-%ld,%ld; the top right corner is %s", in.left, in.top, in.right,
                in.bottom, a.monitor.left, a.monitor.top, a.monitor.right, a.monitor.bottom, ht_name((LRESULT)got));
            require(EqualRect(&in, &a.monitor), "fullscreen does not fill the monitor");
            require((LRESULT)got == HTCLIENT, "fullscreen's top right corner is not the app's");
        }
        require(capture(w, "frame-fullscreen"), "cannot capture fullscreen");
        wait_log("fullscreen off", 10);
        for (const auto t0 = Clock::now(); (f = frame_log()).strip == 0;) {
            require(seconds_since(t0) < 5, "the title strip did not come back after fullscreen");
            Sleep(100);
        }
        for (const auto t0 = Clock::now(); (f = frame_log()).line.find("maximised") == std::string::npos;) {
            require(seconds_since(t0) < 5, "the window was maximised before fullscreen but is not after it");
            Sleep(100);
        }
        say("  after fullscreen, maximised again as before: %s", f.line.c_str());
        close_normally(w, 20);
        say("PASS window frame: the window's points (strip, edges, corners, buttons, page), the smallest window, maximised bounds "
            "on the work area, one taskbar button, both themes, the strip the same with the game in front, presses that are not "
            "clicks, two clicks in one go, Alt alone, the game window over its screen through move, snap, maximise, minimise and "
            "restore, the system menu at the strip, the strip's buttons from the top-row carts, Close and the close button asking "
            "first, the buttons by controller with tooltips and hints, and fullscreen without the strip (maximised again after it)");
    }

    // Fixes found by playing, each a scene of its own (the data folder emptied between them):
    // the shelf without Dolphin (discs identified once with --runtime-from, a runtime with Dolphin,
    // then --runtime-dir without it: no GameCube shelf, the discs under Not recognised); the Game Boy
    // Advance BIOS row's note on its own line; the link cable item greyed with its reason in a
    // runtime without the firewall rule (--runtime-from) and as before with it (--runtime-dir); the
    // RetroAchievements mark in the top row (a made-up account in memory); Red (Blue beside it) as a
    // Super Game Boy with its border hidden (the 160x144 picture) whose picture keeps moving under its menu (pictures
    // a second apart differ); Colosseum's TV the same under its menu (with Dolphin); the CPU four
    // games take with a menu open and closed. Every point is said; the run fails at the end when any failed.
    void fixes() {
        m_own_appdata = true;
        std::vector<std::string> failed;
        auto scene = [&](const std::string& what, const std::function<void()>& run) {
            // --mode a,b: only those scenes.
            if (!o.mode.empty() && ("," + o.mode + ",").find("," + what + ",") == std::string::npos) return;
            try {
                run();
            } catch (const std::exception& e) {
                say("  FAIL %s: %s", what.c_str(), e.what());
                failed.push_back(what + ": " + e.what());
                end_app();
            }
            m_runtime_override.clear();
            m_seed_library.clear();
            std::error_code ec;
            fs::copy_file(paths.host_log(), o.out / ("host-" + what + ".log"), fs::copy_options::overwrite_existing, ec);
            for (const auto at = Clock::now(); seconds_since(at) < 15; Sleep(250)) {
                fs::remove_all(paths.root, ec);
                if (!fs::exists(paths.root, ec)) break;
            }
            if (fs::exists(paths.root, ec)) say("  the data folder could not be emptied after %s", what.c_str());
        };
        const bool with_dolphin = !o.runtime_from.empty() && fs::is_directory(o.runtime_from / "dolphin");
        // The line host.log holds since this start that starts with `key` (the last one), or "".
        auto last_line = [&](const std::string& key) {
            const std::string log = log_since_start();
            const size_t at = log.rfind(key);
            return at == std::string::npos ? std::string() : log.substr(at, log.find('\n', at) - at);
        };
        auto wait_new = [&](const std::string& what, int seconds) {
            for (const auto at = Clock::now();; Sleep(200)) {
                const std::string log = log_since_start();
                if (log.find(what) != std::string::npos) return log;
                require_app_running();
                require(seconds_since(at) < seconds, "host.log does not say \"" + what + "\" after " + std::to_string(seconds) + " s");
            }
        };
        // How many of the sampled pixels inside `r` (window coordinates) differ between two pictures.
        auto differ_in = [&](const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, RECT r, size_t* all) {
            r.left = std::max<LONG>(r.left, 0), r.top = std::max<LONG>(r.top, 0);
            r.right = std::min<LONG>(r.right, m_last_w), r.bottom = std::min<LONG>(r.bottom, m_last_h);
            size_t d = 0, n = 0;
            if (a.size() != b.size()) return d;
            for (int y = r.top; y < r.bottom; y += 2)
                for (int x = r.left; x < r.right; x += 2, n++) {
                    const size_t i = ((size_t)y * m_last_w + x) * 4;
                    d += std::abs(a[i] - b[i]) + std::abs(a[i + 1] - b[i + 1]) + std::abs(a[i + 2] - b[i + 2]) > 24;
                }
            *all = n;
            return d;
        };
        // The game's screen under the open menu, pictured twice a second apart until the two differ.
        auto keeps_moving = [&](HWND w, const RECT& screen, const std::string& name) {
            for (int round = 1; round <= 6; round++) {
                require(capture(w, name + "-" + std::to_string(round) + "a"), "the picture is empty");
                const std::vector<uint8_t> a = m_last;
                Sleep(1000);
                require(capture(w, name + "-" + std::to_string(round) + "b"), "the picture is empty");
                size_t all = 0;
                const size_t d = differ_in(a, m_last, screen, &all);
                say("  %s, pictures a second apart (%d): %zu of %zu pixels of the game's screen differ", name.c_str(), round, d, all);
                if (all && d * 200 >= all) return true;
            }
            return false;
        };
        // The game window's place inside the app's window.
        auto inside = [&](HWND w, const RECT& r) {
            POINT o2{0, 0};
            ClientToScreen(w, &o2);
            return RECT{r.left - o2.x, r.top - o2.y, r.right - o2.x, r.bottom - o2.y};
        };
        // The CPU time the app and its games used, in ms.
        auto cpu_ms = [&](double* app_ms) {
            JOBOBJECT_BASIC_ACCOUNTING_INFORMATION acc = {};
            QueryInformationJobObject(m_job, JobObjectBasicAccountingInformation, &acc, sizeof acc, NULL);
            FILETIME c, e, k, u;
            *app_ms = 0;
            if (m_process && GetProcessTimes(m_process, &c, &e, &k, &u))
                *app_ms = (double)((ULARGE_INTEGER{k.dwLowDateTime, k.dwHighDateTime}.QuadPart +
                                    ULARGE_INTEGER{u.dwLowDateTime, u.dwHighDateTime}.QuadPart) / 10000);
            return (double)(acc.TotalUserTime.QuadPart + acc.TotalKernelTime.QuadPart) / 10000.0;
        };

        // --- 1. The shelf without Dolphin.
        if (!with_dolphin) {
            say("  NOT RUN shelf: --runtime-from (a runtime with Dolphin, to identify the discs once) not given");
        } else {
            scene("shelf", [&] {
                fresh_profile(true);
                m_runtime_override = o.runtime_from;
                HWND w = start(L" --mute");
                wait_new("RetroAchievements hash", 60);
                std::string log = wait_new("ROMs folder ", 60);
                for (const auto at = Clock::now(); last_line("shelves: ").find(" gc") == std::string::npos; Sleep(200))
                    require(seconds_since(at) < 30, "with Dolphin the GameCube shelf does not show: " + last_line("shelves: "));
                say("  with Dolphin: %s", last_line("shelves: ").c_str());
                close_normally(w, 30);
                m_runtime_override.clear(); // the runtime without Dolphin, the same data folder
                w = start(L" --mute --open not-recognised");
                resize_client(w, 1280, 720);
                log = wait_new("not recognised: ", 30);
                Sleep(1500);
                const std::string shelves = last_line("shelves: ");
                say("  without Dolphin: %s", shelves.c_str());
                require(!shelves.empty() && shelves.find(" gc") == std::string::npos, "the GameCube shelf shows without Dolphin");
                int discs = 0;
                for (const char* d : {"Colosseum", "XD", "Box"}) {
                    for (size_t at = log.find("not recognised: "); at != std::string::npos; at = log.find("not recognised: ", at + 1)) {
                        const std::string line = log.substr(at, log.find('\n', at) - at);
                        if (line.find(d) == std::string::npos) continue;
                        say("  %s", line.c_str());
                        discs++;
                        break;
                    }
                }
                require(discs == 3, "Colosseum, XD and Box are not all under Not recognised");
                require(capture(w, "fixes-shelf-no-dolphin"), "the picture is empty");
                close_normally(w, 30);
                say("  ok   shelf: the discs identified with Dolphin wait under Not recognised without it; no GameCube shelf");
            });
        }

        // --- 2. The Game Boy Advance BIOS row, its note on its own line.
        scene("bios", [&] {
            fresh_profile(true);
            HWND w = start(L" --mute --open settings");
            resize_client(w, 1280, 720);
            wait_new("settings: Game Boy Advance BIOS note '", 20);
            Sleep(800);
            const std::string line = last_line("settings: Game Boy Advance BIOS note '");
            say("  %s", line.c_str());
            require(line.find(" under its name") != std::string::npos, "the note is not under the row's name");
            require(capture(w, "fixes-bios-row"), "the picture is empty");
            close_normally(w, 30);
            say("  ok   bios: the note on its own line under the name, whole (fixes-bios-row.png)");
        });

        // --- 3. The cable item without the firewall rule: greyed with its reason; and the mark.
        if (!with_dolphin) {
            say("  NOT RUN cable-off: --runtime-from (the runtime copy without the firewall rule) not given");
        } else {
            scene("cable-off", [&] {
                profile_with_save_a();
                m_runtime_override = o.runtime_from;
                HWND w = start(L" --play pokered --mute --then-open ra-mark-refused,wait-20,menu-1,wait-6@6");
                resize_client(w, 1280, 720);
                wait_live_games(w, 1, 40);
                wait_new("no verified block rule; starting without commands", 10);
                wait_new("RetroAchievements mark: sign-in refused at ", 20);
                say("  %s", last_line("RetroAchievements mark: ").c_str());
                wait_new("menu item 'Connect link cable' turned off: ", 30);
                say("  %s", last_line("menu item 'Connect link cable' turned off: ").c_str());
                Sleep(500);
                require(capture(w, "fixes-cable-off-menu"), "the picture is empty");
                close_normally(w, 40);
                say("  ok   cable-off: without the rule Red's menu shows Connect link cable greyed with its reason; the "
                    "RetroAchievements mark warns of the refused sign-in");
            });
        }

        // --- 4. Red as a Super Game Boy, border hidden; the cable item as before; the picture live under its menu.
        scene("red-live", [&] {
            profile_with_save_a();
            {
                std::string err;
                app::Json j = app::Json::parse(text_of(paths.config()), &err);
                j.set("sgbBorder", "hide");
                std::ofstream(paths.config(), std::ios::binary) << j.dump();
            }
            HWND w = start(L" --play pokered,pokeblue --mute --then-open ra-mark-signed,wait-20,menu-1,wait-12,close-menu,wait-3@4");
            resize_client(w, 1280, 720);
            wait_live_games(w, 2, 40);
            wait_new("[pokered-1] core mgba (Super Game Boy, border hidden)", 20);
            const std::string opts = text_of(paths.sessions() / "pokered-1" / "config" / "core-options.cfg");
            require(opts.find("mgba_sgb_borders = \"OFF\"") != std::string::npos, "core-options.cfg does not turn the border off");
            say("  core-options.cfg: mgba_sgb_borders = \"OFF\"");
            Sleep(1500);
            auto games = live_games(w);
            require(games.size() == 2, "Red's and Blue's windows are not shown");
            // Red is handheld 1, on the left.
            const RECT screen = inside(w, games[0].r.left < games[1].r.left ? games[0].r : games[1].r);
            const int gw = screen.right - screen.left, gh = screen.bottom - screen.top;
            say("  Red's window: %dx%d at %ld,%ld", gw, gh, screen.left, screen.top);
            require(std::abs(gw * 144 - gh * 160) <= 160 * 2, "Red's window is not a 160x144 picture");
            require(capture(w, "fixes-red-border-hidden"), "the picture is empty");
            say("  %s", last_line("RetroAchievements mark: ").c_str());
            require(last_line("RetroAchievements mark: ").find("signed in at") != std::string::npos, "the mark does not show signed in");
            wait_new("--then-open menu-1: menu of handheld 1 open", 30);
            wait_new("menu label 'Connect link cable'", 10);
            require(log_since_start().find("turned off: ") == std::string::npos, "the cable item is turned off with the firewall rule");
            say("  with the firewall rule and Blue beside it: Connect link cable as before");
            for (const auto at = Clock::now(); live_games(w).size() > 1; Sleep(50)) require(seconds_since(at) < 5, "Red's window stays under the menu");
            wait_new("[pokered-1] live picture under the host's layer: on", 5);
            Sleep(400);
            require(keeps_moving(w, screen, "fixes-red-menu"), "Red's picture under the menu did not move in 6 tries");
            wait_new("[pokered-1] live picture under the host's layer: off after", 30);
            say("  %s", last_line("[pokered-1] live picture under the host's layer: off").c_str());
            close_normally(w, 40);
            say("  ok   red-live: border hidden (160x144), mark signed in, the picture live under the menu");
        });

        // --- 5. Colosseum's TV live under its menu.
        if (!with_dolphin || o.roms.empty()) {
            say("  NOT RUN colosseum-live: --runtime-from with Dolphin and --roms needed");
        } else {
            scene("colosseum-live", [&] {
                fresh_profile(true);
                m_runtime_override = o.runtime_from;
                HWND w = start(L" --play pokecolosseum --mute --then-open wait-40,menu-1,wait-10,close-menu,wait-3");
                resize_client(w, 1280, 720);
                wait_log("TV picture shown", 120);
                const DWORD dp = dolphin_pid(10);
                require(dp != 0, "no Dolphin is running");
                RECT tv{};
                for (const auto at = Clock::now();; Sleep(200)) {
                    const GcWindows gw = gamecube_windows(w, dp);
                    if (gw.tv && GetWindowRect(gw.tv, &tv)) break;
                    require(seconds_since(at) < 10, "Colosseum's TV window is not shown");
                }
                const RECT screen = inside(w, tv);
                wait_new("--then-open menu-1: menu of handheld 1 open", 60);
                wait_new("[pokecolosseum-1] live picture under the host's layer: on", 5);
                Sleep(500);
                require(keeps_moving(w, screen, "fixes-colosseum-menu"), "Colosseum's picture under the menu did not move in 6 tries");
                wait_new("[pokecolosseum-1] live picture under the host's layer: off after", 30);
                say("  %s", last_line("[pokecolosseum-1] live picture under the host's layer: off").c_str());
                close_normally(w, 60);
                say("  ok   colosseum-live: the TV window beyond every screen under the menu, its picture live");
            });
        }

        // --- 6. The CPU four games take, the menu closed and open.
        scene("cpu", [&] {
            profile_with_save_a();
            HWND w = start(L" --play pokered,pokeblue,pokeyellow,pokegold --mute --then-open wait-30,menu-1,wait-9,close-menu,wait-12@4");
            resize_client(w, 1280, 720);
            wait_live_games(w, 4, 40);
            auto measure = [&](const char* what) {
                double app0 = 0, app1 = 0;
                const double all0 = cpu_ms(&app0);
                const auto t0 = Clock::now();
                Sleep(5000);
                const double all1 = cpu_ms(&app1), secs = seconds_since(t0);
                SYSTEM_INFO si;
                GetSystemInfo(&si);
                say("  CPU over %.1f s, %s: the app %.1f%% of one core, the app and its four games %.1f%% of one core (%lu cores)", secs, what,
                    (app1 - app0) / secs / 10.0, (all1 - all0) / secs / 10.0, si.dwNumberOfProcessors);
                return (all1 - all0) / secs / 10.0;
            };
            wait_new("--then-open menu-1: menu of handheld 1 open", 50);
            Sleep(500);
            const double open = measure("menu open (one live picture)");
            wait_new("[pokered-1] live picture under the host's layer: off after", 20); // the menu closed
            Sleep(1000);
            const double closed = measure("menu closed");
            say("  the live picture's cost: %+.1f%% of one core", open - closed);
            say("  %s", last_line("[pokered-1] live picture under the host's layer: off").c_str());
            close_normally(w, 60);
        });

        if (!failed.empty()) {
            std::string all;
            for (const std::string& f : failed) all += "\n  " + f;
            throw Failure(std::to_string(failed.size()) + " scene(s) failed:" + all);
        }
        say("PASS window fixes: the shelf without Dolphin, the BIOS row, the cable item without the rule and with it, the "
            "RetroAchievements mark, Red's border hidden, the live picture under the menu (Red and Colosseum), the CPU with four games");
    }

    // One game fullscreen from its handheld's menu: the window fills the monitor with no title strip,
    // the game's window sits exactly on the picture the app logged, at the size Settings' Fullscreen
    // picture asks for (Whole-number: the largest whole multiple of the picture, the default; Fit: as
    // large as fits; a GameCube game always fitted), centred, owned, black around it. Red (a Super
    // Game Boy with its border) from a 1280x720 window: both settings, Esc and the item Back to the
    // stage return to the stage as it was. FireRed from a maximised window, Stadium, and Colosseum
    // with a Game Boy Advance in port 2 (with --save-b, a Ruby save) in its corner: both settings.
    // Every point is said; the run fails at the end when any failed. Pictures with the games'
    // own pictures put in, into --out.
    void fullscreen() {
        m_own_appdata = true;
        std::vector<std::string> failed;
        auto scene = [&](const std::string& what, const std::function<void()>& run) {
            try {
                run();
            } catch (const std::exception& e) {
                say("  FAIL %s: %s", what.c_str(), e.what());
                failed.push_back(what + ": " + e.what());
                end_app();
                // What is left in the sessions folder.
                std::error_code ec;
                if (fs::is_directory(paths.sessions(), ec))
                    for (const auto& e2 : fs::directory_iterator(paths.sessions(), ec))
                        say("  left: %s", platform::path_utf8(e2.path()).c_str());
            }
            // The scene's host.log beside the pictures; then the data folder goes, once the ended
            // games let go of it, so the next scene's log starts empty.
            std::error_code ec;
            fs::copy_file(paths.host_log(), o.out / ("host-" + what + ".log"), fs::copy_options::overwrite_existing, ec);
            for (const auto at = Clock::now(); seconds_since(at) < 15; Sleep(250)) {
                fs::remove_all(paths.root, ec);
                if (!fs::exists(paths.root, ec)) break;
            }
            if (fs::exists(paths.root, ec)) say("  the data folder could not be emptied after %s", what.c_str());
        };
        // A picture of the page with the game windows' own pictures put in where they are.
        auto picture = [&](HWND w, const std::string& name, const std::vector<HWND>& games) {
            const bool ok = capture(w, name + "-host");
            std::vector<uint8_t> comp = m_last;
            POINT origin{0, 0};
            ClientToScreen(w, &origin);
            for (HWND g : games) {
                std::vector<uint8_t> gpx;
                int pw = 0, ph = 0;
                RECT r{};
                if (!g || !GetWindowRect(g, &r) || !window_picture(g, &gpx, &pw, &ph)) continue;
                for (int y = 0; y < ph; y++)
                    for (int x = 0; x < pw; x++) {
                        const int cx = r.left - origin.x + x, cy = r.top - origin.y + y;
                        if (cx < 0 || cy < 0 || cx >= m_last_w || cy >= m_last_h) continue;
                        memcpy(&comp[((size_t)cy * m_last_w + cx) * 4], &gpx[((size_t)y * pw + x) * 4], 4);
                    }
            }
            pictures::write_png_bgra(o.out / (name + ".png"), comp.data(), (uint32_t)m_last_w, (uint32_t)m_last_h, (uint32_t)m_last_w * 4);
            say("picture %s.png (the games' pictures put in)", name.c_str());
            return ok;
        };
        // The game's windows: RetroArch's, or Dolphin's TV and Game Boy Advance.
        struct GameWindows {
            HWND game = NULL, gba = NULL;
        };
        auto game_windows = [&](HWND w, DWORD dolphin) {
            GameWindows g;
            if (!dolphin) {
                const auto games = live_games(w);
                if (games.size() == 1) g.game = games[0].w;
                return g;
            }
            struct All {
                std::vector<WinState> v;
            } all;
            EnumDesktopWindows(
                m_desk,
                [](HWND h, LPARAM p) -> BOOL {
                    const WinState s = state_of(h);
                    if (can_be_seen(s)) ((All*)p)->v.push_back(s);
                    return TRUE;
                },
                (LPARAM)&all);
            for (const WinState& s : all.v) {
                if (s.pid != dolphin || s.owner != w) continue;
                wchar_t t[128] = {};
                GetWindowTextW(s.w, t, 128);
                (wcsncmp(t, L"GBA2", 4) == 0 ? g.gba : g.game) = s.w;
            }
            return g;
        };
        // The nth "game fullscreen: <inst> picture at" line: where, on which page, which picture and how.
        struct Solo {
            double x = 0, y = 0, w = 0, h = 0;
            int page_w = 0, page_h = 0;
            std::string system, how;
            double pic_w = 0, pic_h = 0;
            int multiple = 0;
        };
        auto solo_line = [&](const std::string& inst, size_t nth) {
            const std::string key = "game fullscreen: " + inst + " picture at ";
            wait_log_count(key, nth, 40);
            const std::string log = text_of(paths.host_log());
            size_t at = std::string::npos;
            for (size_t i = 0, from = 0; i < nth; i++, from = at + 1) at = log.find(key, from);
            const std::string line = log.substr(at, log.find('\n', at) - at);
            Solo s;
            const size_t open = line.rfind(" ("), close = line.rfind(')');
            require(sscanf(line.c_str() + key.size() - 1, " %lf,%lf,%lfx%lf on a %dx%d page", &s.x, &s.y, &s.w, &s.h, &s.page_w, &s.page_h) == 6 &&
                        open != std::string::npos && close != std::string::npos && close > open,
                    "host.log does not say where the picture is: " + line);
            // "(<system> <w>x<h>, <how>)"
            const std::string inner = line.substr(open + 2, close - open - 2);
            const size_t comma = inner.find(", "), space = inner.rfind(' ', comma);
            require(comma != std::string::npos && space != std::string::npos &&
                        sscanf(inner.c_str() + space + 1, "%lfx%lf", &s.pic_w, &s.pic_h) == 2,
                    "host.log does not say which picture: " + line);
            s.system = inner.substr(0, space);
            s.how = inner.substr(comma + 2);
            if (s.how.rfind("whole-number ", 0) == 0) s.multiple = atoi(s.how.c_str() + 13);
            say("  %s", line.c_str());
            return s;
        };
        // The rect the setting asks for, worked out here on its own.
        auto expected = [](const Solo& s, bool whole) {
            const double pw = s.system == "Game Boy" ? 160 : s.system == "Super Game Boy" ? 256 : s.system == "Game Boy Advance" ? 240
                              : s.system == "Nintendo 64"                                   ? 320
                                                                                            : 640;
            const double ph = pw * (s.system == "Game Boy" ? 144.0 / 160 : s.system == "Super Game Boy" ? 224.0 / 256
                                    : s.system == "Game Boy Advance"                             ? 160.0 / 240
                                                                                                 : 0.75);
            double w = 0, h = 0;
            int n = whole && s.system != "GameCube" ? (int)std::floor(std::min(s.page_w / pw, s.page_h / ph)) : 0;
            if (n >= 2 && s.system == "Nintendo 64") n -= n % 2;
            if (n >= 1) {
                w = pw * n, h = ph * n;
            } else {
                const double k = std::min(s.page_w / pw, s.page_h / ph);
                w = std::round(pw * k), h = std::round(ph * k);
            }
            struct R {
                double x, y, w, h;
                int n;
            };
            return R{std::floor((s.page_w - w) / 2), std::floor((s.page_h - h) / 2), w, h, n};
        };
        // The game shown alone: the window fills the monitor with no strip, the picture where the
        // setting puts it and the game's window exactly there, black around it; pictured.
        auto solo_check = [&](HWND w, DWORD dolphin, const std::string& inst, const std::string& system, size_t nth, bool whole,
                              const std::string& name) {
            const Solo s = solo_line(inst, nth);
            const FrameLog f = wait_frame("fullscreen", 5);
            require(f.strip == 0, name + ": fullscreen still has a title strip");
            RECT c{};
            GetClientRect(w, &c);
            const WorkArea a = work_area(w);
            const POINT o = on_screen(w, 0, 0);
            const RECT in{o.x, o.y, o.x + c.right, o.y + c.bottom};
            require(EqualRect(&in, &a.monitor), name + ": the window does not fill the monitor");
            require(s.page_w == c.right && s.page_h == c.bottom, name + ": the page is not the whole monitor");
            require(s.system == system, name + ": the picture is a " + s.system + "'s, not a " + system + "'s");
            const auto e = expected(s, whole);
            require(std::abs(s.x - e.x) <= 1 && std::abs(s.y - e.y) <= 1 && std::abs(s.w - e.w) <= 1 && std::abs(s.h - e.h) <= 1 && s.multiple == e.n,
                    name + ": the picture is not where " + (whole ? "Whole-number" : "Fit") + " puts it (want " + std::to_string((int)e.x) + "," +
                        std::to_string((int)e.y) + " " + std::to_string((int)e.w) + "x" + std::to_string((int)e.h) + " x" + std::to_string(e.n) + ")");
            const RECT want{o.x + (LONG)s.x, o.y + (LONG)s.y, o.x + (LONG)(s.x + s.w), o.y + (LONG)(s.y + s.h)};
            GameWindows g;
            for (const auto t0 = Clock::now();;) {
                g = game_windows(w, dolphin);
                RECT r{};
                if (g.game && GetWindowRect(g.game, &r) && EqualRect(&r, &want)) {
                    require(state_of(g.game).owner == w, name + ": the game's window is no longer owned by the app");
                    break;
                }
                require(seconds_since(t0) < 8, name + ": the game's window is not on the picture after 8 s (at " + std::to_string(r.left - o.x) +
                                                   "," + std::to_string(r.top - o.y) + " " + std::to_string(r.right - r.left) + "x" +
                                                   std::to_string(r.bottom - r.top) + ")");
                Sleep(100);
            }
            std::string gba_said;
            if (dolphin) {
                // The Game Boy Advance in its corner: its window exactly on the screen the app logged.
                const std::string key = "game fullscreen: Game Boy Advance screen at ";
                const std::string log = text_of(paths.host_log());
                const size_t at = log.rfind(key);
                double gx = 0, gy = 0, gw = 0, gh = 0;
                require(at != std::string::npos && sscanf(log.c_str() + at + key.size(), "%lf,%lf,%lfx%lf", &gx, &gy, &gw, &gh) == 4,
                        name + ": host.log does not say where the Game Boy Advance screen is");
                const RECT gwant{o.x + (LONG)gx, o.y + (LONG)gy, o.x + (LONG)(gx + gw), o.y + (LONG)(gy + gh)};
                for (const auto t0 = Clock::now();;) {
                    g = game_windows(w, dolphin);
                    RECT r{};
                    if (g.gba && GetWindowRect(g.gba, &r) && EqualRect(&r, &gwant)) break;
                    require(seconds_since(t0) < 8, name + ": the Game Boy Advance window is not on its screen in the corner after 8 s");
                    Sleep(100);
                }
                RECT both{};
                const RECT tv{(LONG)s.x, (LONG)s.y, (LONG)(s.x + s.w), (LONG)(s.y + s.h)}, gr{(LONG)gx, (LONG)gy, (LONG)(gx + gw), (LONG)(gy + gh)};
                gba_said = "; the Game Boy Advance window exactly on its screen at " + std::to_string((int)gx) + "," + std::to_string((int)gy) +
                           " " + std::to_string((int)gw) + "x" + std::to_string((int)gh) +
                           (IntersectRect(&both, &tv, &gr) ? " (over the TV's corner)" : " (beside the TV)");
            }
            Sleep(700);
            require(picture(w, name, {g.game, g.gba}), "cannot capture " + name);
            auto black = [&](int X, int Y) {
                const uint8_t* p = &m_last[((size_t)Y * m_last_w + X) * 4];
                return p[0] < 8 && p[1] < 8 && p[2] < 8;
            };
            const bool corners = (s.x < 3 && s.y < 3) || black(2, 2);
            require(corners && black(m_last_w - 3, 2), name + ": the page around the picture is not black");
            // Whole-number: every picture pixel a solid n x n block in the game window's own picture.
            std::string even;
            if (e.n >= 1 && !dolphin && system != "Nintendo 64") {
                std::vector<uint8_t> px;
                int pw = 0, ph = 0;
                if (window_picture(g.game, &px, &pw, &ph) && pw == (int)s.w && ph == (int)s.h) {
                    size_t blocks = 0, uneven = 0;
                    std::set<uint32_t> colours;
                    for (int by = 0; by + e.n <= ph; by += e.n)
                        for (int bx = 0; bx + e.n <= pw; bx += e.n) {
                            blocks++;
                            const uint8_t* first = &px[((size_t)by * pw + bx) * 4];
                            colours.insert((uint32_t)first[0] | (uint32_t)first[1] << 8 | (uint32_t)first[2] << 16);
                            bool same = true;
                            for (int y = by; y < by + e.n && same; y++)
                                for (int x = bx; x < bx + e.n && same; x++) same = memcmp(&px[((size_t)y * pw + x) * 4], first, 3) == 0;
                            uneven += !same;
                        }
                    if (colours.size() < 2) {
                        even = "; its picture is one colour, so the pixel blocks are not proven";
                    } else {
                        even = "; " + std::to_string(blocks - uneven) + " of " + std::to_string(blocks) + " picture pixels are solid " +
                               std::to_string(e.n) + "x" + std::to_string(e.n) + " blocks";
                        require(uneven * 100 <= blocks, name + ": the game's picture is not drawn in whole " + std::to_string(e.n) + "x" +
                                                            std::to_string(e.n) + " pixels (" + std::to_string(uneven) + " of " +
                                                            std::to_string(blocks) + " blocks uneven)");
                    }
                } else {
                    even = "; the game window's own picture could not be read";
                }
            }
            say("  ok   %s: %s %s at %.0f,%.0f %.0fx%.0f of a %dx%d page (%s), the window fills the monitor with no strip, the game's "
                "window exactly there, owned, black around it%s%s",
                name.c_str(), system.c_str(), whole ? "Whole-number" : "Fit", s.x, s.y, s.w, s.h, s.page_w, s.page_h, s.how.c_str(),
                gba_said.c_str(), even.c_str());
        };
        auto back_to = [&](HWND w, const std::string& name, const std::string& why, size_t nth, const std::string& state) {
            wait_log_count("game fullscreen off (" + why + "): back to the stage, the window as before", nth, 20);
            FrameLog f;
            for (const auto t0 = Clock::now(); (f = frame_log()).strip == 0 || f.line.find(state) == std::string::npos;) {
                require(seconds_since(t0) < 5, name + ": the window is not " + state + " with its strip after the fullscreen game");
                Sleep(100);
            }
            say("  ok   %s: %s", name.c_str(), f.line.c_str());
            return f;
        };
        auto maximise = [&](HWND w) {
            PostMessageW(w, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
            for (const auto at = Clock::now(); !IsZoomed(w); Sleep(100))
                require(seconds_since(at) < 5, "the window did not maximise");
            wait_frame("maximised", 5);
        };

        // --- 1. Red as a Super Game Boy, from a 1280x720 window.
        scene("red", [&] {
            profile_with_save_a();
            HWND w = start(L" --play pokered --mute --then-open "
                           L"wait-6,menu-1,pick-fullscreen,wait-6,picture-fit,wait-6,picture-whole,wait-5,key-esc,wait-4,"
                           L"menu-1,pick-fullscreen,wait-4,menu-1,wait-1,pick-fullscreen,wait-3@14");
            resize_client(w, 1280, 720);
            wait_live_games(w, 1, 30);
            wait_log("[pokered-1] core mgba (Super Game Boy)", 20);
            FrameLog before = wait_frame("restored", 10);
            say("  %s", before.line.c_str());
            // Red's window over its drawn screen on the stage.
            auto on_stage = [&](const std::string& label) {
                const auto t0 = Clock::now();
                for (;;) {
                    const auto games = live_games(w);
                    if (games.size() == 1) {
                        require(games[0].owner == w, label + ": Red's window is no longer owned by the app");
                        require(picture(w, "fullscreen-" + label, {games[0].w}), "cannot capture " + label);
                        const POINT o = on_screen(w, 0, 0);
                        const RECT in{games[0].r.left - o.x, games[0].r.top - o.y, games[0].r.right - o.x, games[0].r.bottom - o.y};
                        if (fits_drawn_screen(in)) {
                            say("  ok   %-22s Red's window at %ld,%ld %ldx%ld in the inside, over its drawn screen, owned", label.c_str(),
                                in.left, in.top, in.right - in.left, in.bottom - in.top);
                            return;
                        }
                    }
                    require(seconds_since(t0) < 8, label + ": Red's window is not over its drawn screen after 8 s");
                    Sleep(250);
                }
            };
            on_stage("red-stage-1280x720");
            wait_log_count("game fullscreen on: ", 1, 30);
            solo_check(w, 0, "pokered-1", "Super Game Boy", 1, true, "fullscreen-red-whole-number");
            wait_log("fullscreen picture: fit (--then-open)", 15);
            solo_check(w, 0, "pokered-1", "Super Game Boy", 2, false, "fullscreen-red-fit");
            wait_log("fullscreen picture: whole-number (--then-open)", 15);
            solo_check(w, 0, "pokered-1", "Super Game Boy", 3, true, "fullscreen-red-whole-number-again");
            before = back_to(w, "red-after-esc", "Esc", 1, "restored");
            require(before.page_w == 1280 && before.page_h == 720, "after Esc: the page is not 1280x720 as before");
            on_stage("red-after-esc");
            wait_log_count("game fullscreen on: ", 2, 20);
            solo_check(w, 0, "pokered-1", "Super Game Boy", 4, true, "fullscreen-red-by-item-again");
            wait_log_count("--then-open menu-1: menu of handheld 1 open", 3, 20); // the third: over the fullscreen game
            m_strip = 0; // fullscreen: the page starts at the top of the picture
            menu_labels(w, "--then-open menu-1: menu of handheld 1 open", "fullscreen-menu", 3, true);
            m_strip = -1;
            {
                const std::string log = log_since_start();
                const size_t open = log.rfind("--then-open menu-1: menu of handheld 1 open");
                require(log.find("menu label 'Back to the stage'", open) != std::string::npos,
                        "the menu over the fullscreen game does not offer Back to the stage");
                say("  ok   the menu over the fullscreen game offers Back to the stage; Red's still under it");
            }
            before = back_to(w, "red-after-item", "its menu's item", 1, "restored");
            require(before.page_w == 1280 && before.page_h == 720, "after the item: the page is not 1280x720 as before");
            on_stage("red-after-item");
            close_normally(w, 30);
            sessions_in_log(1);
            no_locks_left();
        });

        // --- 2. FireRed from a maximised window: Whole-number, then Fit, then Esc back to maximised.
        scene("firered", [&] {
            fresh_profile(true);
            HWND w = start(L" --play pokefirered --mute --then-open menu-1,pick-fullscreen,wait-6,picture-fit,wait-6,key-esc@14");
            wait_live_games(w, 1, 30);
            maximise(w);
            {
                const auto games = live_games(w);
                picture(w, "fullscreen-firered-stage-maximised", {games.empty() ? (HWND)NULL : games[0].w});
            }
            wait_log_count("game fullscreen on: ", 1, 30);
            solo_check(w, 0, "pokefirered-1", "Game Boy Advance", 1, true, "fullscreen-firered-whole-number");
            wait_log("fullscreen picture: fit (--then-open)", 15);
            solo_check(w, 0, "pokefirered-1", "Game Boy Advance", 2, false, "fullscreen-firered-fit");
            back_to(w, "firered-after-esc", "Esc", 1, "maximised");
            close_normally(w, 30);
            no_locks_left();
        });

        // --- 3. Stadium (Red in its Transfer Pak), from a 1280x720 window.
        scene("stadium", [&] {
            profile_with_save_a();
            HWND w = start(L" --play pokestadium --pak " + wide(m_red) +
                           L" --mute --then-open menu-1,pick-fullscreen,wait-6,picture-fit,wait-6,key-esc@24");
            resize_client(w, 1280, 720);
            wait_log("game window shown", 60);
            wait_log_count("game fullscreen on: ", 1, 40);
            solo_check(w, 0, "pokestadium-1", "Nintendo 64", 1, true, "fullscreen-stadium-whole-number");
            wait_log("fullscreen picture: fit (--then-open)", 15);
            solo_check(w, 0, "pokestadium-1", "Nintendo 64", 2, false, "fullscreen-stadium-fit");
            back_to(w, "stadium-after-esc", "Esc", 1, "restored");
            close_normally(w, 40);
            no_locks_left();
        });

        // --- 4. Colosseum with Ruby in port 2: the TV fitted with either setting, the Game Boy
        // Advance in its corner.
        if (o.save_b.empty() || !fs::is_regular_file(o.save_b)) {
            say("  NOT RUN colosseum: --save-b (a Ruby save for port 2) not given");
        } else if (!fs::is_directory(runtime_dir() / "dolphin")) {
            say("  NOT RUN colosseum: the game runtime has no Dolphin");
        } else {
            scene("colosseum", [&] {
                fresh_profile(true);
                std::string err, ruby_save;
                {
                    const auto text = read_file(o.app / "games.json");
                    const auto catalog = app::parse_games_json(std::string(text.begin(), text.end()), &err);
                    app::InstalledGame ruby;
                    for (const auto& g : catalog)
                        if (g.id == "pokeruby") ruby.game = g;
                    app::SaveLibrary library(paths);
                    library.load(&err);
                    library.set_installed({ruby});
                    if (library.import_save("pokeruby", o.save_b, &ruby_save, &err) != app::SaveEdit::Ok) require(false,
                            "cannot import " + o.save_b.string() + ": " + err);
                    if (library.cartridge_save("pokeruby") != ruby_save) library.swap("pokeruby", ruby_save);
                }
                HWND w = start(L" --play pokecolosseum --pak " + wide(ruby_save) +
                               L" --mute --then-open menu-1,pick-fullscreen,wait-8,picture-fit,wait-8,key-esc@40");
                resize_client(w, 1280, 720);
                wait_log("Game Boy Advance screen shown", 90);
                const DWORD dp = dolphin_pid(10);
                require(dp != 0, "no Dolphin is running");
                wait_log_count("game fullscreen on: ", 1, 40);
                solo_check(w, dp, "pokecolosseum-1", "GameCube", 1, true, "fullscreen-colosseum-gba-whole-number-setting");
                wait_log("fullscreen picture: fit (--then-open)", 15);
                solo_check(w, dp, "pokecolosseum-1", "GameCube", 2, false, "fullscreen-colosseum-gba-fit");
                back_to(w, "colosseum-after-esc", "Esc", 1, "restored");
                close_normally(w, 60);
                no_locks_left();
            });
        }

        if (!failed.empty()) {
            std::string all;
            for (const std::string& f : failed) all += "\n  " + f;
            throw Failure(std::to_string(failed.size()) + " scene(s) failed:" + all);
        }
        say("PASS window fullscreen: Red as a Super Game Boy, FireRed, Stadium and Colosseum with a Game Boy Advance shown alone "
            "fill the monitor, each game's window exactly on its picture: Whole-number at the largest whole multiple (the "
            "Nintendo 64 an even one), Fit as large as fits, the GameCube fitted with both and its Game Boy Advance in the corner; "
            "Esc and the item Back to the stage return to the stage as it was (1280x720 or maximised)");
    }

    // A Game Boy Advance game: the five carts on the shelf, FireRed started on mGBA, its window on
    // the drawn 3:2 screen with no RetroArch pixel elsewhere at any time, only the app's windows
    // and one taskbar button, its cable item turned off with why, and a clean end that stores no
    // save from a look at the title screen.
    // --- looks: the handhelds as drawn, pictured for approval at 1280x720 and maximised

    struct LoggedScreen {
        std::string inst, shape;
        RECT r{};      // in the page
        RECT shell{};  // in the page
        int multiple = 0;
        int page_w = 0, page_h = 0;
    };

    // The settled screens host.log gave last for these instances on a page of that size (none missing).
    bool logged_screens(const std::vector<std::string>& insts, int page_w, int page_h, std::vector<LoggedScreen>* out) {
        out->clear();
        const std::string log = text_of(paths.host_log()).substr(std::min(m_log_from, text_of(paths.host_log()).size()));
        for (const std::string& inst : insts) {
            const std::string key = inst + ": screen ";
            const size_t at = log.rfind(key);
            if (at == std::string::npos) return false;
            const std::string line = log.substr(at + key.size(), log.find('\n', at) - at - key.size());
            LoggedScreen l;
            l.inst = inst;
            double x = 0, y = 0, w = 0, h = 0, sx = 0, sy = 0, sw = 0, sh = 0;
            char shape[40] = "";
            if (sscanf(line.c_str(), "%lf,%lf,%lfx%lf x%d on a %dx%d page, shell %lf,%lf,%lfx%lf (%39[^)])", &x, &y, &w, &h, &l.multiple,
                       &l.page_w, &l.page_h, &sx, &sy, &sw, &sh, shape) != 12)
                return false;
            if (l.page_w != page_w || l.page_h != page_h) return false;
            l.r = RECT{(LONG)x, (LONG)y, (LONG)(x + w), (LONG)(y + h)};
            l.shell = RECT{(LONG)sx, (LONG)sy, (LONG)(sx + sw), (LONG)(sy + sh)};
            l.shape = shape;
            out->push_back(l);
        }
        return true;
    }

    // One scene: the game windows exactly on the screens the app logged for this page, each a whole
    // multiple of its picture, the drawn lens all around it, no shell over another game's picture or
    // lens and no two game windows overlapping; pictured with the game windows' own pictures put in.
    void look_scene(HWND w, const std::string& name, const std::vector<std::string>& insts, int* failures) {
        RECT c{};
        GetClientRect(w, &c);
        const int strip = strip_px();
        const int page_w = c.right, page_h = c.bottom - strip;
        std::vector<LoggedScreen> screens;
        std::vector<WinState> games;
        std::string why;
        const auto until = Clock::now() + std::chrono::seconds(20);
        for (;;) {
            why.clear();
            if (!logged_screens(insts, page_w, page_h, &screens)) why = "host.log has not given every settled screen on the " +
                                                                        std::to_string(page_w) + "x" + std::to_string(page_h) + " page";
            games = live_games(w);
            if (why.empty() && games.size() != insts.size()) why = std::to_string(games.size()) + " game windows are shown";
            POINT origin{0, 0};
            ClientToScreen(w, &origin);
            for (const LoggedScreen& l : screens) {
                if (!why.empty()) break;
                bool found = false;
                for (const WinState& g : games)
                    found = found || (g.r.left - origin.x == l.r.left && g.r.top - origin.y == l.r.top + strip &&
                                      g.r.right - origin.x == l.r.right && g.r.bottom - origin.y == l.r.bottom + strip);
                if (!found) why = l.inst + "'s window is not on its logged screen";
            }
            if (why.empty() || Clock::now() > until) break;
            Sleep(100);
        }
        Sleep(400);
        const bool host_ok = capture(w, name + "-host");
        std::vector<uint8_t> comp = m_last;
        POINT origin{0, 0};
        ClientToScreen(w, &origin);
        for (const WinState& g : live_games(w)) {
            std::vector<uint8_t> gpx;
            int pw = 0, ph = 0;
            if (!window_picture(g.w, &gpx, &pw, &ph)) continue;
            const RECT cr{g.r.left - origin.x, g.r.top - origin.y, g.r.right - origin.x, g.r.bottom - origin.y};
            for (int y = 0; y < ph; y++)
                for (int x = 0; x < pw; x++) {
                    const int cx = cr.left + x, cy = cr.top + y;
                    if (cx < 0 || cy < 0 || cx >= m_last_w || cy >= m_last_h) continue;
                    memcpy(&comp[((size_t)cy * m_last_w + cx) * 4], &gpx[((size_t)y * pw + x) * 4], 4);
                }
        }
        pictures::write_png_bgra(o.out / (name + ".png"), comp.data(), (uint32_t)m_last_w, (uint32_t)m_last_h, (uint32_t)m_last_w * 4);
        auto fail = [&](const std::string& what) {
            say("  FAIL %s: %s", name.c_str(), what.c_str());
            ++*failures;
        };
        if (!host_ok) fail("the picture is empty");
        if (!why.empty()) {
            fail(why);
            return;
        }
        for (const LoggedScreen& l : screens) {
            const int gw = l.r.right - l.r.left, gh = l.r.bottom - l.r.top, m = l.multiple;
            const int bw = l.shape == "Game Boy Advance" ? 240 : l.shape == "Super Game Boy" ? 256 : 160;
            const int bh = l.shape == "Game Boy Advance" ? 160 : l.shape == "Super Game Boy" ? 224 : 144;
            const bool whole = m >= 1 && gw == bw * m && gh == bh * m;
            const RECT cr{l.r.left, l.r.top + strip, l.r.right, l.r.bottom + strip};
            const bool lens = fits_drawn_screen(cr);
            say("  %s: %s %dx%d at %ld,%ld = %dx%d x%d%s; the window exactly there; %s", name.c_str(), l.inst.c_str(), gw, gh, cr.left,
                cr.top, bw, bh, m, whole ? "" : " NOT A WHOLE MULTIPLE", lens ? "the lens all around it" : "the lens is NOT all around it");
            if (!whole) fail(l.inst + " is not drawn at a whole multiple of " + l.shape + "'s picture");
            if (!lens) fail(l.inst + "'s window does not sit exactly on its drawn screen with the lens all around it");
        }
        // Nothing of one handheld over another's picture: no shell over another's screen (with a
        // 12 px lens ring around it), no two shells overlapping, no two game windows overlapping.
        auto meet = [](const RECT& a, const RECT& b) { return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom; };
        for (size_t i = 0; i < screens.size(); i++)
            for (size_t j = 0; j < screens.size(); j++) {
                if (i == j) continue;
                const RECT ring{screens[j].r.left - 12, screens[j].r.top - 12, screens[j].r.right + 12, screens[j].r.bottom + 12};
                if (meet(screens[i].shell, ring)) fail(screens[i].inst + "'s shell is over " + screens[j].inst + "'s picture or lens");
                if (i < j && meet(screens[i].shell, screens[j].shell)) fail(screens[i].inst + "'s and " + screens[j].inst + "'s shells overlap");
                if (i < j && meet(screens[i].r, screens[j].r)) fail(screens[i].inst + "'s and " + screens[j].inst + "'s pictures overlap");
            }
        say("  %s: %zu handheld(s), no shell over another's picture or lens", name.c_str(), screens.size());
    }

    // A scene at 1280x720 and maximised.
    void look_both(HWND w, const std::string& name, const std::vector<std::string>& insts, int* failures) {
        resize_client(w, 1280, 720);
        look_scene(w, name + "-1280x720", insts, failures);
        PostMessageW(w, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
        for (const auto at = Clock::now(); !IsZoomed(w) && seconds_since(at) < 5;) Sleep(100);
        Sleep(600);
        RECT c{};
        GetClientRect(w, &c);
        say("  maximised: page %ldx%ld", c.right, c.bottom - strip_px());
        look_scene(w, name + "-maximised", insts, failures);
        PostMessageW(w, WM_SYSCOMMAND, SC_RESTORE, 0);
        Sleep(600);
    }

    void looks() {
        m_own_appdata = true;
        int failures = 0;
        auto scene = [&](const std::string& what, const std::function<void()>& run) {
            try {
                run();
            } catch (const std::exception& e) {
                say("  FAIL %s: %s", what.c_str(), e.what());
                failures++;
                end_app();
            }
        };
        // Red alone on mGBA as a Super Game Boy.
        scene("sgb-red", [&] {
            profile_with_save_a();
            const HWND w = start(L" --play pokered --mute");
            wait_live_games(w, 1, 40);
            wait_log("[pokered-1] core mgba (Super Game Boy)", 10);
            Sleep(3000); // its border
            look_both(w, "sgb-red", {"pokered-1"}, &failures);
            close_normally(w, 40);
        });
        // Red and Blue as Super Game Boys; then the two reworded dialogs: plugged (Restart and
        // connect: both on Gambatte with the cable), unplugged (the offer, Keep playing).
        scene("sgb-red-blue", [&] {
            profile_with_save_a();
            {
                const auto text = read_file(o.app / "games.json");
                std::string err;
                const auto catalog = app::parse_games_json(std::string(text.begin(), text.end()), &err);
                app::InstalledGame red, blue;
                for (const auto& g : catalog) {
                    if (g.id == "pokered") red.game = g;
                    if (g.id == "pokeblue") blue.game = g;
                }
                app::SaveLibrary library(paths);
                library.load(&err);
                library.set_installed({red, blue});
                require(library.import_save("pokeblue", o.save_b, &m_blue, &err) == app::SaveEdit::Ok, "cannot import " + o.save_b.string());
                if (library.cartridge_save("pokeblue") != m_blue) library.swap("pokeblue", m_blue);
            }
            const HWND w = start(L" --play pokered,pokeblue --mute --then-open wait-40,plug-1-2,wait-14,unplug --answer-restart restart,keep");
            wait_live_games(w, 2, 40);
            wait_log("[pokeblue-1] core mgba (Super Game Boy)", 10);
            Sleep(3000);
            look_both(w, "sgb-red-blue", {"pokered-1", "pokeblue-1"}, &failures);
            resize_client(w, 1280, 720);
            std::string log = wait_log("restart dialog: ", 40);
            Sleep(550);
            capture(w, "sgb-dialog-restart");
            log = wait_log("dialog lines: restart", 5);
            say("  %s", last_line(log, "dialog lines: restart").c_str());
            wait_log("restart: both games run on Gambatte; the cable plugs in", 40);
            log = wait_log("Super Game Boy offer: ", 40);
            Sleep(550);
            capture(w, "sgb-dialog-offer");
            log = wait_log("dialog lines: offer", 5);
            say("  %s", last_line(log, "dialog lines: offer").c_str());
            wait_log("Super Game Boy offer answered: Keep playing", 10);
            for (const char* line : {"dialog lines: restart", "dialog lines: offer"})
                if (last_line(log, line).find("mGBA") == std::string::npos && last_line(log, line).find("Gambatte") == std::string::npos) {
                    say("  FAIL %s does not name the emulators", line);
                    failures++;
                }
            close_normally(w, 40);
        });
        // FireRed alone.
        scene("gba-alone", [&] {
            fresh_profile(true);
            const HWND w = start(L" --play pokefirered --mute");
            wait_live_games(w, 1, 40);
            Sleep(1500);
            look_both(w, "gba-alone", {"pokefirered-1"}, &failures);
            close_normally(w, 40);
        });
        // FireRed and Yellow.
        scene("gba-and-gb", [&] {
            fresh_profile(true);
            const HWND w = start(L" --play pokefirered,pokeyellow --mute");
            wait_live_games(w, 2, 40);
            Sleep(1500);
            look_both(w, "gba-and-gb", {"pokefirered-1", "pokeyellow-1"}, &failures);
            close_normally(w, 40);
        });
        // Four: FireRed, Red (Super Game Boy), LeafGreen and Gold.
        scene("four", [&] {
            profile_with_save_a();
            const HWND w = start(L" --play pokefirered,pokered,pokeleafgreen,pokegold --mute");
            wait_live_games(w, 4, 60);
            Sleep(2500);
            look_both(w, "four", {"pokefirered-1", "pokered-1", "pokeleafgreen-1", "pokegold-1"}, &failures);
            close_normally(w, 40);
        });
        // FireRed and LeafGreen linked by the cable (both on gpSP).
        scene("gba-linked", [&] {
            fresh_profile(true);
            const HWND w = start(L" --play pokefirered,pokeleafgreen --mute --then-open wait-15,plug-1-2 --answer-restart restart");
            wait_live_games(w, 2, 40);
            wait_log("both games run on gpsp; the cable plugs in", 60);
            wait_live_games(w, 2, 30);
            Sleep(2500);
            look_both(w, "gba-linked", {"pokefirered-1", "pokeleafgreen-1"}, &failures);
            close_normally(w, 40);
        });
        if (failures) throw Failure(std::to_string(failures) + " look(s) failed (see above)");
        say("PASS window looks");
    }

    // --- controls: the key caps on each system's controls, pictured for approval at 1280x720 and maximised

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

    void controls() {
        m_own_appdata = true;
        int failures = 0;
        auto scene = [&](const std::string& what, const std::function<void()>& run) {
            if (!o.scenes.empty() && ("," + o.scenes + ",").find("," + what + ",") == std::string::npos) return; // --scenes a,b
            try {
                run();
            } catch (const std::exception& e) {
                say("  FAIL %s: %s", what.c_str(), e.what());
                failures++;
                end_app();
            }
        };
        // What host.log last said of an instance's controls: the words wanted in it, clear of every
        // game picture, and (Full) caps drawn.
        auto expect = [&](const std::string& page, const std::string& inst, const std::vector<std::string>& wanted) {
            std::string line;
            for (const auto until = Clock::now() + std::chrono::seconds(8);;) {
                line = last_line(log_since_start(), inst + ": controls ");
                bool all = !line.empty();
                for (const std::string& want : wanted) all = all && line.find(want) != std::string::npos;
                if (all || Clock::now() > until) break;
                Sleep(200);
            }
            say("  %s: %s", page.c_str(), line.c_str());
            bool ok = !line.empty() && line.find("caps 0 ") == std::string::npos && line.find("clear of every game picture") != std::string::npos &&
                      line.find("OVER A GAME PICTURE") == std::string::npos && line.find("in no place") == std::string::npos;
            for (const std::string& want : wanted) ok = ok && line.find(want) != std::string::npos;
            if (!ok) {
                say("  FAIL %s: %s's controls are not as wanted", page.c_str(), inst.c_str());
                failures++;
            }
        };
        // A scene at 1280x720 and maximised.
        auto both = [&](HWND w, const std::string& name, const std::string& inst, const std::vector<std::string>& wanted) {
            resize_client(w, 1280, 720);
            Sleep(1500);
            picture_with_games(w, name + "-1280x720");
            expect(name + "-1280x720", inst, wanted);
            PostMessageW(w, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
            for (const auto at = Clock::now(); !IsZoomed(w) && seconds_since(at) < 5;) Sleep(100);
            Sleep(1500);
            picture_with_games(w, name + "-maximised");
            expect(name + "-maximised", inst, wanted);
            PostMessageW(w, WM_SYSCOMMAND, SC_RESTORE, 0);
            Sleep(600);
        };
        auto differ = [](const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
            size_t n = 0;
            for (size_t i = 0; i + 3 < a.size() && i + 3 < b.size(); i += 4) n += memcmp(&a[i], &b[i], 3) != 0;
            return n;
        };
        const std::string gb_keys = "(A) X \xC2\xB7 (B) Z \xC2\xB7 (START) Enter \xC2\xB7 (SELECT) Bksp \xC2\xB7 (\xE2\x9C\x9A) Arrows";
        // A Game Boy (Gold): the legend for the keys at both sizes, then for a controller, a key's
        // light, Full (the caps), Off, and the legend again.
        scene("gameboy", [&] {
            fresh_profile(true);
            const HWND w = start(L" --play pokegold --mute --then-open wait-45,controls-pad,wait-4,controls-keys,controls-light,wait-4,controls-full,"
                                 L"wait-4,controls-off,wait-4,controls-light,wait-3,lights-off,controls-light,wait-3,lights-on,controls-legend");
            wait_live_games(w, 1, 40);
            Sleep(1500);
            both(w, "gameboy", "pokegold-1", {"keys, legend in the band", gb_keys});
            resize_client(w, 1280, 720);
            wait_log("--then-open controls-pad", 60);
            Sleep(1200);
            picture_with_games(w, "gameboy-controller-1280x720");
            {
                // The controller's line comes and goes (the keys come back 4 s later): looked for since the start.
                const std::string pad_line = last_line(log_since_start(), "pokegold-1: controls controller, legend");
                say("  gameboy-controller-1280x720: %s", pad_line.c_str());
                if (pad_line.find("(A) B \xC2\xB7 (B) A \xC2\xB7 (START) Menu") == std::string::npos ||
                    pad_line.find("clear of every game picture") == std::string::npos) {
                    say("  FAIL gameboy-controller-1280x720: no legend line for the controller");
                    failures++;
                }
            }
            wait_log("--then-open controls-light", 20);
            Sleep(300);
            picture_with_games(w, "gameboy-lit-1280x720");
            capture(w, "gameboy-legend-host");
            const std::vector<uint8_t> legend = m_last;
            const std::string lit = last_line(log_since_start(), "controls lit: ");
            say("  %s", lit.c_str());
            if (lit.find("pokegold-1 A") == std::string::npos) {
                say("  FAIL the A button is not lit");
                failures++;
            }
            wait_log("show controls on screen: full", 20);
            Sleep(1200);
            picture_with_games(w, "gameboy-full-1280x720");
            capture(w, "gameboy-full-host");
            const std::vector<uint8_t> full = m_last;
            expect("gameboy-full-1280x720", "pokegold-1", {"keys, on the shell", "A=X B=Z Start=Enter Select=Backspace Up=\xE2\x86\x91"});
            wait_log("show controls on screen: off", 20);
            const size_t off_at = log_size();
            Sleep(1200);
            capture(w, "gameboy-off-1280x720");
            const size_t off_full = differ(m_last, full), off_legend = differ(m_last, legend);
            say("  Off: %zu pixels differ from Full, %zu from the legend", off_full, off_legend);
            if (off_full < 200 || off_legend < 200) {
                say("  FAIL Off does not take the caps or the legend away");
                failures++;
            }
            // Off with the lights on: A lights with no keys shown anywhere; with the lights off it does not.
            wait_log_after(off_at, "--then-open controls-light: the focused game's A lit for 2 s", 20);
            Sleep(300);
            picture_with_games(w, "gameboy-off-lit-1280x720");
            wait_log("light buttons when pressed: off", 20);
            wait_log("light buttons when pressed: on", 20);
            {
                const std::string log = log_since_start();
                size_t lit_lines = 0;
                for (size_t at = log.find("controls lit: pokegold-1 A"); at != std::string::npos; at = log.find("controls lit: pokegold-1 A", at + 1)) lit_lines++;
                say("  lit: %zu time(s) (wanted 2: with the legend, and with Off; none with the lights off)", lit_lines);
                if (lit_lines != 2) {
                    say("  FAIL the lights do not follow their own setting");
                    failures++;
                }
            }
            wait_log("show controls on screen: legend", 20);
            close_normally(w, 40);
        });
        // A Game Boy Advance (FireRed): L and R on their keys.
        scene("gba", [&] {
            fresh_profile(true);
            const HWND w = start(L" --play pokefirered --mute");
            wait_live_games(w, 1, 40);
            Sleep(1500);
            // At 1280x720 FireRed fills the page's height: the band would cost it its 3x, so the
            // legend waits for the pointer (a card beside it); maximised it has the band.
            resize_client(w, 1280, 720);
            Sleep(1500);
            picture_with_games(w, "gba-1280x720");
            expect("gba-1280x720", "pokefirered-1", {"keys, legend on hover only (no room in the band)", "(L) A \xC2\xB7 (R) S"});
            PostMessageW(w, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
            for (const auto at = Clock::now(); !IsZoomed(w) && seconds_since(at) < 5;) Sleep(100);
            Sleep(1500);
            picture_with_games(w, "gba-maximised");
            expect("gba-maximised", "pokefirered-1", {"keys, legend in the band", "(L) A \xC2\xB7 (R) S"});
            close_normally(w, 40);
        });
        // A key remapped in Settings (A on K): Yellow's legend names K.
        scene("remap", [&] {
            fresh_profile(true);
            {
                std::string cfg = text_of(paths.config());
                cfg.insert(cfg.rfind('}'), ",\"bindings\":{\"keyboard\":{\"a\":75}}");
                std::ofstream(paths.config(), std::ios::binary) << cfg;
            }
            const HWND w = start(L" --play pokeyellow --mute");
            wait_live_games(w, 1, 40);
            resize_client(w, 1280, 720);
            Sleep(1500);
            picture_with_games(w, "remap-1280x720");
            expect("remap-1280x720", "pokeyellow-1", {"keys, legend in the band", "(A) K \xC2\xB7 (B) Z"});
            close_normally(w, 40);
        });
        // Red as a Super Game Boy: the Game Boy's buttons.
        scene("sgb", [&] {
            fresh_profile(true);
            const HWND w = start(L" --play pokered --mute");
            wait_live_games(w, 1, 40);
            resize_client(w, 1280, 720);
            Sleep(2500);
            picture_with_games(w, "sgb-1280x720");
            expect("sgb-1280x720", "pokered-1", {"keys, legend", gb_keys});
            say("  %s", last_line(log_since_start(), "pokered-1: screen ").c_str());
            close_normally(w, 40);
        });
        // The Pokémon mini: A, B, C, the power button and the shake.
        scene("mini", [&] {
            fresh_profile(true);
            const HWND w = start(L" --play pokepartymini --mute");
            wait_log("game window shown", 40);
            Sleep(6000); // past the boot screens
            both(w, "mini", "pokepartymini-1", {"keys, legend", "(C) S \xC2\xB7 (\xE2\x9C\x9A) Arrows \xC2\xB7 (POWER) Bksp \xC2\xB7 (Shake) A"});
            close_normally(w, 40);
        });
        // Two copies of the Trading Card Game: the legend follows the focus to the second copy and names it.
        scene("copies", [&] {
            const fs::path roms = o.out / "roms-tcg";
            std::error_code ec;
            fs::remove_all(roms, ec);
            fs::create_directories(roms);
            int copied = 0;
            for (auto it = fs::recursive_directory_iterator(o.roms, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if (!it->is_regular_file()) continue;
                const std::string name = platform::path_utf8(it->path().filename());
                if (name.rfind("Pokemon Trading Card Game (USA)", 0) != 0) continue;
                require(CopyFileW(it->path().c_str(), (roms / it->path().filename()).c_str(), TRUE) != 0, "cannot copy " + name);
                copied++;
            }
            require(copied == 1, "--roms needs the Trading Card Game (USA)");
            m_roms_override = roms;
            fresh_profile(true);
            const HWND w = start(L" --play poketcg --mute --then-open wait-10,second-copy-1,wait-3,copy-pick-0,copy-start,wait-30");
            resize_client(w, 1280, 720);
            wait_log("Play: poketcg#2 (save ", 40);
            wait_live_games(w, 2, 40);
            Sleep(2500);
            picture_with_games(w, "copies-1280x720");
            expect("copies-1280x720", "poketcg-2", {"keys, legend", "Trading Card Game (2): (A) X"});
            close_normally(w, 40);
            m_roms_override.clear();
        });
        // Pokémon Stadium: the Nintendo 64 controller left of the TV, its legend under it.
        scene("n64", [&] {
            profile_with_save_a();
            const HWND w = start(L" --play pokestadium --pak " + wide(m_red) + L" --mute");
            wait_log("game window shown", 60);
            Sleep(2500);
            both(w, "n64", "pokestadium-1", {"Nintendo 64 controller at", "keys, legend under it", "(Stick) W A S D \xC2\xB7 (C) I J K L"});
            close_normally(w, 60);
        });
        // Colosseum with Ruby in port 2: the GameCube controller and its legend, the Game Boy Advance's
        // keys under its shell; then Full (every cap on the controller, none over another).
        scene("gamecube", [&] {
            fresh_profile(true);
            std::string err, ruby_save;
            {
                const auto text = read_file(o.app / "games.json");
                const auto catalog = app::parse_games_json(std::string(text.begin(), text.end()), &err);
                app::InstalledGame ruby;
                for (const auto& g : catalog)
                    if (g.id == "pokeruby") ruby.game = g;
                app::SaveLibrary library(paths);
                library.load(&err);
                library.set_installed({ruby});
                if (library.import_save("pokeruby", o.save_b, &ruby_save, &err) != app::SaveEdit::Ok) require(false, "cannot import " + o.save_b.string() + ": " + err);
                if (library.cartridge_save("pokeruby") != ruby_save) library.swap("pokeruby", ruby_save);
            }
            // Full comes at 60 s, after the legend's pictures (the TV shows within about 15 s).
            const HWND w = start(L" --play pokecolosseum --pak " + wide(ruby_save) + L" --mute --then-open wait-60,controls-full");
            wait_log("Game Boy Advance screen shown", 50);
            wait_log("TV picture shown", 30);
            Sleep(2500);
            both(w, "gamecube", "pokecolosseum-1",
                 {"GameCube controller at", "keys, legend under it", "(C) I J K L", "Game Boy Advance keys at", "(\xE2\x9C\x9A) Num 8 4 5 6"});
            if (log_since_start().find("show controls on screen: full") != std::string::npos) {
                say("  FAIL Full came before the legend's pictures");
                failures++;
            }
            resize_client(w, 1280, 720);
            wait_log("show controls on screen: full", 70);
            Sleep(1500);
            picture_with_games(w, "gamecube-full-1280x720");
            expect("gamecube-full-1280x720", "pokecolosseum-1", {"GameCube controller at", "keys, caps 11 ", "Game Boy Advance keys at"});
            close_normally(w, 60);
        });
        if (failures) throw Failure(std::to_string(failures) + " check(s) failed (see above)");
        say("PASS window controls");
    }

    // The cartridge row by console: every shelf tab on the library page and in the top row (Red
    // running), at 1280x720 and maximised, in both themes; the shelf picked is there again after a
    // restart.
    // A made-up shelf of `count` games for the pictures: games.json's consoles and looks with games
    // whose dumps are small files of made-up bytes (written to `roms`; no ROM bytes anywhere). The
    // real games' ids come first (their real colours), then the rows waiting for games to come,
    // then made-up games on every console. Returns the id of the last game on the shelf's last board.
    std::string made_up_shelf(int count, const fs::path& roms, const fs::path& catalogue) {
        std::string err;
        const app::Json real = app::Json::parse(text_of(o.app / "games.json"), &err);
        require(err.empty(), "games.json: " + err);
        struct Made {
            std::string id, title, console, short_name;
            std::string save = "none"; // a real game keeps its save layout; the others are never played
            std::string cable;         // a real Game Boy game keeps its cable (all are read as Game Boy dumps)
        };
        std::vector<Made> all;
        for (const app::Json& g : real["games"].items()) {
            const std::string con = g["console"].as_string(g["system"].as_string("gb"));
            all.push_back({g["id"].as_string(), g["title"].as_string(), con, g["short"].as_string(), g["save"].as_string("none"),
                           g["cable"].as_string() == "gb" ? "gb" : ""});
        }
        if (count == 2) all = {all[0], all[1]};
        if (count == 12) {
            all.resize(std::min<size_t>(all.size(), 16)); // the sixteen games of the first catalogue
            std::vector<Made> twelve;
            for (const Made& m : all)
                if (m.id != "pokesilver" && m.id != "pokesapphire" && m.id != "pokeleafgreen" && m.id != "pokeboxrs") twelve.push_back(m);
            all = twelve;
        }
        if (count == 60) {
            // The games still to come, from their looks (name, short name, console), on their consoles.
            for (const auto& [id, look] : real["looks"].members()) {
                const std::string con = look["console"].as_string();
                bool known = false;
                for (const Made& m : all) known = known || m.id == id;
                if (!known && !con.empty() && (int)all.size() < 60) all.push_back({id, look["name"].as_string(id), con, look["short"].as_string()});
            }
            static const char* kConsoles[] = {"gb", "gbc", "gba", "mini", "nds", "n64", "gc"};
            for (int k = 0; (int)all.size() < 60; k++)
                all.push_back({"madeup" + std::to_string(k), "Pok\xC3\xA9mon Made-up " + std::to_string(k + 1), kConsoles[k % 7]});
        }
        require((int)all.size() == count, "the made-up shelf has " + std::to_string(all.size()) + " games, not " + std::to_string(count));
        app::Json games = app::Json::array();
        for (size_t k = 0; k < all.size(); k++) {
            // A small file of made-up bytes per game: its own hash, so each is recognised as that game.
            std::string bytes = "made-up dump of " + all[k].id + " ";
            while (bytes.size() < 4096) bytes += bytes;
            bytes.resize(4096 + k);
            std::ofstream((roms / (all[k].id + ".gb")), std::ios::binary) << bytes;
            app::Json acc = app::Json::object();
            acc.set("label", all[k].title);
            acc.set("romSize", (double)bytes.size());
            acc.set("romSha1", platform::sha1_hex((const uint8_t*)bytes.data(), bytes.size()));
            // A made-up MD5 too (the service is never asked about these): the achievements of a check
            // can then be held for them.
            acc.set("romMd5", platform::sha1_hex((const uint8_t*)bytes.data(), bytes.size()).substr(0, 32));
            app::Json accepted = app::Json::array();
            accepted.push_back(acc);
            app::Json g = app::Json::object();
            g.set("id", all[k].id);
            g.set("title", all[k].title);
            g.set("system", "gb"); // read as Game Boy dumps; the console puts them on their shelf and gives their shape
            g.set("console", all[k].console);
            if (!all[k].short_name.empty()) g.set("short", all[k].short_name);
            g.set("core", "gambatte");
            g.set("save", all[k].save);
            if (!all[k].cable.empty()) g.set("cable", all[k].cable);
            g.set("accepted", accepted);
            games.push_back(g);
        }
        app::Json out = app::Json::object();
        out.set("catalogVersion", 1.0);
        out.set("games", games);
        out.set("consoles", real["consoles"]);
        out.set("looks", real["looks"]);
        std::ofstream(catalogue, std::ios::binary) << out.dump();
        // The last game on the last board: the last console's latest (the order the app keeps).
        std::vector<app::InstalledGame> carts;
        for (const app::CatalogGame& g : app::parse_games_json(text_of(catalogue), &err)) carts.push_back(app::InstalledGame{.game = g});
        const auto order = app::shelf_games(carts, app::kShelfAll, app::parse_consoles(text_of(catalogue)));
        require(!order.empty(), "the made-up catalogue has no games");
        return carts[(size_t)order.back()].game.id;
    }

    void shelves() {
        m_own_appdata = true;
        int failures = 0;
        static const char* kShelves[] = {"all", "gb", "gbc", "gba", "mini", "nds", "n64", "gc"};
        auto scene = [&](const std::string& what, const std::function<void()>& run) {
            // --scenes a,b: only those scenes.
            if (!o.scenes.empty() && ("," + o.scenes + ",").find("," + what + ",") == std::string::npos) return;
            try {
                run();
            } catch (const std::exception& e) {
                say("  FAIL %s: %s", what.c_str(), e.what());
                failures++;
                end_app();
            }
        };
        // What host.log says since this start.
        auto wait_new = [&](const std::string& what, int seconds) {
            for (const auto at = Clock::now();;) {
                const std::string log = log_since_start();
                if (log.find(what) != std::string::npos) return log;
                require_app_running();
                require(seconds_since(at) < seconds, "host.log does not say \"" + what + "\" after " + std::to_string(seconds) + " s");
                Sleep(200);
            }
        };
        // The theme for the next start (the profile, its library and its shelf are kept).
        auto set_theme = [&](const char* theme) {
            std::string err;
            app::Json j = app::Json::parse(text_of(paths.config()), &err);
            j.set("theme", theme);
            std::ofstream(paths.config(), std::ios::binary) << j.dump();
        };
        // The tokens: wait for the shelf (the discs come last), then each shelf, Game Boy Advance last.
        std::wstring chain = L" --then-open select-pokecolosseum";
        for (const char* s : kShelves) chain += L",shelf-" + wide(s) + L",wait-9";
        chain += L",shelf-gba";
        // Each shelf as the app shows it, at 1280x720 and maximised.
        auto walk = [&](HWND w, const std::string& page, const std::string& theme, bool games) {
            int total = 0, sum = 0;
            for (const char* s : kShelves) {
                const std::string id = s;
                const std::string log = wait_new("--then-open shelf-" + id + ": shelf " + id + " shown", 60);
                const std::string want = "; shown " + id + " (chosen " + id + "), ";
                const size_t found = log.rfind(want);
                const std::string line = found == std::string::npos ? last_line(log, "shelves: ")
                                                                    : log.substr(found, log.find('\n', found) - found);
                say("  %s %s: %s", page.c_str(), id.c_str(), line.c_str());
                const size_t at = found == std::string::npos ? std::string::npos : 0;
                if (at == std::string::npos) {
                    say("  FAIL %s %s: the %s shelf is not shown", page.c_str(), id.c_str(), id.c_str());
                    failures++;
                } else {
                    const int n = std::atoi(line.c_str() + line.find("), ", at) + 3);
                    if (id == "all") total = n;
                    else sum += n;
                    if (n < 1) {
                        say("  FAIL %s %s: no carts on the shelf", page.c_str(), id.c_str());
                        failures++;
                    }
                }
                const std::string name = page + "-" + id + "-" + theme;
                resize_client(w, 1280, 720);
                Sleep(1300);
                if (games) picture_with_games(w, name + "-1280x720");
                else require(capture(w, name + "-1280x720"), "the picture is empty");
                PostMessageW(w, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
                for (const auto t = Clock::now(); !IsZoomed(w) && seconds_since(t) < 5;) Sleep(100);
                Sleep(1300);
                if (games) picture_with_games(w, name + "-maximised");
                else require(capture(w, name + "-maximised"), "the picture is empty");
                PostMessageW(w, WM_SYSCOMMAND, SC_RESTORE, 0);
            }
            say("  %s: All holds %d carts, the consoles' shelves %d", page.c_str(), total, sum);
            if (total < 1 || total != sum) {
                say("  FAIL %s: the consoles' shelves do not add up to All", page.c_str());
                failures++;
            }
        };
        // The library page, light: every tab of the five consoles; Game Boy Advance picked last.
        scene("library-light", [&] {
            fresh_profile(true);
            const HWND w = start(L" --mute" + chain);
            wait_new("shelves: all gb gbc gba mini nds n64 gc;", 90);
            walk(w, "library", "light", false);
            // The chain's last token picks Game Boy Advance a second time (after the GameCube).
            for (const auto at = Clock::now();;) {
                const std::string log = log_since_start();
                const size_t first = log.find("--then-open shelf-gba:");
                if (first != std::string::npos && log.find("--then-open shelf-gba:", first + 1) != std::string::npos) break;
                require_app_running();
                require(seconds_since(at) < 30, "the last shelf-gba did not come");
                Sleep(200);
            }
            close_normally(w, 40);
            std::string err;
            const std::string kept = app::Json::parse(text_of(paths.config()), &err)["shelf"].as_string();
            say("  config.json keeps the shelf: %s", kept.c_str());
            if (kept != "gba") {
                say("  FAIL the shelf picked is not kept in config.json");
                failures++;
            }
        });
        // After the restart, dark: the Game Boy Advance shelf again, then every tab.
        scene("library-dark", [&] {
            set_theme("ultraball");
            const HWND w = start(L" --mute" + chain);
            const std::string log = wait_new("shelves: all gb gbc gba mini nds n64 gc;", 90);
            const std::string first = last_line(log, "shelves: ");
            say("  after the restart: %s", first.c_str());
            if (first.find("shown gba (chosen gba)") == std::string::npos) {
                say("  FAIL the Game Boy Advance shelf is not shown again after the restart");
                failures++;
            }
            resize_client(w, 1280, 720);
            Sleep(1300);
            require(capture(w, "library-restart-gba-dark-1280x720"), "the picture is empty");
            walk(w, "library", "dark", false);
            close_normally(w, 40);
        });
        // The top row with Red running, in both themes: the switcher on each shelf.
        for (const char* theme : {"light", "dark"}) {
            scene(std::string("top-row-") + theme, [&] {
                set_theme(std::string(theme) == "dark" ? "ultraball" : "pokeball");
                const HWND w = start(L" --play pokered --mute" + chain);
                wait_live_games(w, 1, 60);
                walk(w, "top-row", theme, true);
                close_normally(w, 40);
            });
        }
        // Made-up shelves of 2, 12 and 60 games: a catalogue of the real games' looks (and the rows
        // waiting for the games to come) whose dumps are small files of made-up bytes written here
        // (no ROM bytes), at 1280x720, 1366x768, 1280x1024 and maximised, in both themes.
        for (const int count : {2, 12, 60}) {
            scene("count-" + std::to_string(count), [&] {
                const fs::path dir = o.out / ("made-up-" + std::to_string(count));
                const fs::path roms = dir / "roms", catalogue = dir / "games.json";
                std::error_code ec;
                fs::remove_all(dir, ec);
                fs::create_directories(roms);
                const std::string last = made_up_shelf(count, roms, catalogue);
                m_roms_override = roms;
                for (const char* theme : {"light", "dark"}) {
                    fresh_profile(true);
                    set_theme(std::string(theme) == "dark" ? "ultraball" : "pokeball");
                    const HWND w = start(L" --mute --catalogue " + quoted(catalogue.wstring()));
                    const std::string want = "shelf: " + std::to_string(count) + " cart(s) at ";
                    const std::string log = wait_new(want, 90);
                    say("  %d games, %s: %s", count, theme, last_line(log, want).c_str());
                    for (const auto& [cw, ch] : std::vector<std::pair<int, int>>{{1280, 720}, {1366, 768}, {1280, 1024}, {0, 0}}) {
                        std::string size = cw ? std::to_string(cw) + "x" + std::to_string(ch) : "maximised";
                        if (cw) {
                            resize_client(w, cw, ch);
                        } else {
                            PostMessageW(w, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
                            for (const auto at = Clock::now(); !IsZoomed(w) && seconds_since(at) < 5;) Sleep(100);
                        }
                        Sleep(1300);
                        const std::string name = "count-" + std::to_string(count) + "-" + theme + "-" + size;
                        require(capture(w, name), "the picture " + name + " is empty");
                        const std::string line = last_line(log_since_start(), "shelf: ");
                        say("    %s: %s", size.c_str(), line.c_str());
                        if (line.find(want) == std::string::npos) {
                            say("  FAIL %s: the shelf does not hold %d games", name.c_str(), count);
                            failures++;
                        }
                        if (!cw) PostMessageW(w, WM_SYSCOMMAND, SC_RESTORE, 0);
                    }
                    close_normally(w, 40);
                }
                // Sixty: the last game picked, so its board scrolls into view (light, 1280x720).
                if (count == 60) {
                    fresh_profile(true);
                    set_theme("pokeball");
                    const HWND w = start(L" --mute --catalogue " + quoted(catalogue.wstring()) + L" --then-open select-" + wide(last));
                    wait_new("--then-open select-" + last, 90);
                    resize_client(w, 1280, 720);
                    Sleep(1500);
                    require(capture(w, "count-60-light-1280x720-last"), "the picture is empty");
                    const std::string line = last_line(log_since_start(), "shelf: ");
                    say("    last game picked: %s", line.c_str());
                    if (line.find("edge fade top") == std::string::npos) {
                        say("  FAIL the boards did not scroll down to the last game");
                        failures++;
                    }
                    close_normally(w, 40);
                    // The Nintendo DS board in view (dark, 1280x1024): the cards still to come.
                    fresh_profile(true);
                    set_theme("ultraball");
                    const HWND d = start(L" --mute --catalogue " + quoted(catalogue.wstring()) + L" --then-open select-pokediamond");
                    wait_new("--then-open select-pokediamond", 90);
                    resize_client(d, 1280, 1024);
                    Sleep(1500);
                    require(capture(d, "count-60-dark-1280x1024-ds"), "the picture is empty");
                    say("    Nintendo DS picked: %s", last_line(log_since_start(), "shelf: ").c_str());
                    close_normally(d, 40);
                }
                m_roms_override.clear();
            });
        }
        // The achievement marks on the made-up shelf of sixty, from lists made up in memory (nothing is
        // asked of any service): strips, pins, plaques and a notched plaque at 1280x720 and maximised
        // in both themes, the selected game's card line, a board of spines, a mastery reached away from
        // the Library landing on it, the switch off, signed out (no marks), and Settings' switch.
        scene("marks", [&] {
            const fs::path dir = o.out / "made-up-60";
            const fs::path roms = dir / "roms", catalogue = dir / "games.json";
            std::error_code ec;
            fs::remove_all(dir, ec);
            fs::create_directories(roms);
            const std::string last = made_up_shelf(60, roms, catalogue);
            m_roms_override = roms;
            auto check = [&](bool ok, const std::string& what) {
                say("  %s %s", ok ? "ok  " : "FAIL", what.c_str());
                if (!ok) failures++;
            };
            auto after_mark = [&](const std::string& name, int seconds) {
                const std::string m = "--then-open mark-" + name;
                const std::string log = wait_new(m, seconds);
                Sleep(900);
                return log_since_start().substr(log.rfind(m));
            };
            auto two_sizes = [&](HWND w, const std::string& name) {
                resize_client(w, 1280, 720);
                Sleep(1200);
                require(capture(w, name + "-1280x720"), "the picture " + name + " is empty");
                PostMessageW(w, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
                for (const auto at = Clock::now(); !IsZoomed(w) && seconds_since(at) < 5;) Sleep(100);
                Sleep(1300);
                require(capture(w, name + "-maximised"), "the picture " + name + " is empty");
                PostMessageW(w, WM_SYSCOMMAND, SC_RESTORE, 0);
                Sleep(600);
                resize_client(w, 1280, 720);
            };
            for (const char* theme : {"light", "dark"}) {
                const std::string th = theme;
                fresh_profile(true);
                set_theme(th == "dark" ? "ultraball" : "pokeball");
                const HWND w = start(L" --mute --catalogue " + quoted(catalogue.wstring()) +
                                     L" --then-open select-pokered,wait-2,marks-fake,mark-marks,wait-12,select-pokesilver,mark-notched,wait-5"
                                     L",select-pokeyellow,mark-line,wait-5,select-" + wide(last) + L",mark-spines,wait-6"
                                     L",select-pokecrystal,wait-2,saves,wait-1,marks-reach-pokecrystal,mark-away,wait-4,library,mark-landed,wait-5"
                                     L",marks-off,mark-off,wait-5,marks-on,achievements-settings,mark-settings,wait-5,library"
                                     L",marks-signed-out,mark-signed-out,wait-6,mark-end");
                resize_client(w, 1280, 720);
                std::string log = after_mark("marks", 90);
                {
                    const std::string line = last_line(log_since_start(), "shelf marks: ");
                    say("  %s: %s", th.c_str(), line.c_str());
                    check(line.find("signed in") != std::string::npos && line.find("pin(s)") != std::string::npos &&
                              line.find(" 0 pin(s)") == std::string::npos && line.find(" 0 plaque(s)") == std::string::npos &&
                              line.find("(0 notched)") == std::string::npos && line.find("pokered mastered gold") != std::string::npos,
                          th + ": strips, pins, plaques and a notched plaque, Red mastered");
                    {
                        // No unlock times known in this run: "Mastered" with no day (none is kept or made up).
                        std::string cl = last_line(log_since_start(), "card line: ");
                        while (!cl.empty() && (cl.back() == '\r' || cl.back() == ' ')) cl.pop_back();
                        check(cl.size() >= 16 && cl.compare(cl.size() - 16, 16, "pokered Mastered") == 0, th + ": Red's card line, no day: " + cl);
                    }
                }
                two_sizes(w, "marks-" + th);
                after_mark("notched", 30);
                require(capture(w, "marks-notched-" + th + "-1280x720"), "empty picture");
                after_mark("line", 30);
                {
                    const std::string line = last_line(log_since_start(), "card line: ");
                    check(line.find("pokeyellow ") != std::string::npos && line.find(" / 20 · ") != std::string::npos, th + ": Yellow's card line: " + line);
                }
                require(capture(w, "marks-line-" + th + "-1280x720"), "empty picture");
                after_mark("spines", 30);
                two_sizes(w, "marks-spines-" + th);
                after_mark("landed", 30);
                {
                    const std::string since = log_after("--then-open marks-reach-pokecrystal");
                    const size_t lib = since.find("--then-open mark-away"); // still on Saves 4 s before the Library
                    const size_t lands = since.find("shelf mark lands: pokecrystal mastered");
                    check(since.find("marks-reach-pokecrystal: mastered") != std::string::npos && lands != std::string::npos &&
                              lib != std::string::npos && lands > lib,
                          th + ": Crystal mastered on the Saves page lands only once the Library shows");
                }
                require(capture(w, "marks-landed-" + th + "-1280x720"), "empty picture");
                after_mark("off", 30);
                check(last_line(log_since_start(), "shelf marks: ").find("shelf marks: off; 0 strip(s)") != std::string::npos,
                      th + ": switch off: " + last_line(log_since_start(), "shelf marks: "));
                require(capture(w, "marks-off-" + th + "-1280x720"), "empty picture");
                after_mark("settings", 30);
                require(capture(w, "marks-settings-" + th + "-1280x720"), "empty picture");
                {
                    const std::string line = last_line(log_since_start(), "settings achievements: content ends at ");
                    check(line.find("all shown") != std::string::npos, th + ": " + line);
                }
                after_mark("signed-out", 30);
                {
                    const std::string line = last_line(log_since_start(), "shelf marks: ");
                    check(line.find("signed out; 0 strip(s), 0 pin(s), 0 plaque(s)") != std::string::npos,
                          th + ": signed out, no marks at all: " + line);
                    check(last_line(log_since_start(), "card line: ").find(" none") != std::string::npos, th + ": no card line signed out");
                }
                require(capture(w, "marks-signed-out-" + th + "-1280x720"), "empty picture");
                after_mark("end", 30);
                close_normally(w, 40);
            }
            m_roms_override.clear();
        });
        // The Trainer Card over the made-up shelf of sixty, from lists made up in memory (nothing is asked of
        // any service; one game has made-up times for this run, as a session start would give): Recent (this
        // session's unlocks, then the games by their made-up last play), each section, the Refresh-all pill
        // held at its 12th game, a row opening its game's panel at the achievement, and signed out, at
        // 1280x720, 1366x768 and maximised in both themes.
        scene("trainer", [&] {
            const fs::path dir = o.out / "made-up-60";
            const fs::path roms = dir / "roms", catalogue = dir / "games.json";
            std::error_code ec;
            fs::remove_all(dir, ec);
            fs::create_directories(roms);
            made_up_shelf(60, roms, catalogue);
            m_roms_override = roms;
            auto check = [&](bool ok, const std::string& what) {
                say("  %s %s", ok ? "ok  " : "FAIL", what.c_str());
                if (!ok) failures++;
            };
            auto after_mark = [&](const std::string& name, int seconds) {
                const std::string m = "--then-open mark-" + name;
                const std::string log = wait_new(m, seconds);
                Sleep(700);
                return log_since_start().substr(log.rfind(m));
            };
            auto card_line = [&] {
                const std::string l = last_line(log_since_start(), "Trainer Card shows: ");
                return l.empty() ? l : l.substr(std::string("Trainer Card shows: ").size());
            };
            auto three_sizes = [&](HWND w, const std::string& name, std::string* wide_line) {
                resize_client(w, 1280, 720);
                Sleep(900);
                require(capture(w, name + "-1280x720"), "the picture " + name + " is empty");
                resize_client(w, 1366, 768);
                Sleep(900);
                require(capture(w, name + "-1366x768"), "the picture " + name + " is empty");
                PostMessageW(w, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
                for (const auto at = Clock::now(); !IsZoomed(w) && seconds_since(at) < 5;) Sleep(100);
                Sleep(1100);
                require(capture(w, name + "-maximised"), "the picture " + name + " is empty");
                if (wide_line) *wide_line = card_line();
                PostMessageW(w, WM_SYSCOMMAND, SC_RESTORE, 0);
                Sleep(500);
                resize_client(w, 1280, 720);
            };
            for (const char* theme : {"light", "dark"}) {
                const std::string th = theme;
                fresh_profile(true);
                set_theme(th == "dark" ? "ultraball" : "pokeball");
                const HWND w = start(L" --mute --catalogue " + quoted(catalogue.wstring()) +
                                     L" --then-open select-pokered,wait-2,card-fake,card-open,mark-recent,wait-7"
                                     L",card-section-almost,mark-almost,wait-7,card-section-dont-miss,mark-miss,wait-7"
                                     L",card-section-hall,mark-hall,wait-7,card-search-badge,mark-search,wait-7"
                                     L",card-section-recent,card-hold-queue,mark-queue,wait-7"
                                     L",card-release-queue,card-enter,mark-picked,wait-5"
                                     L",badges-close,card-open,card-section-recent,card-offline,mark-offline,wait-7,card-dpi-144,mark-dpi,wait-5,card-dpi-0"
                                     L",card-empty,mark-empty,wait-7"
                                     L",marks-signed-out,mark-signed-out,wait-7,card-close,mark-end");
                resize_client(w, 1280, 720);
                std::string wide;
                // Recent: today's unlocks first, the stars, the totals by console.
                after_mark("recent", 90);
                {
                    const std::string line = card_line();
                    say("  %s: %s", th.c_str(), line.substr(0, 400).c_str());
                    check(line.find("recent, ") == 0 && line.find(" 0 row(s)") == std::string::npos && line.find("stars 4 (gold)") != std::string::npos &&
                              line.find("site total shown") != std::string::npos && line.find("by console gb ") != std::string::npos,
                          th + ": Recent with rows, four stars (one game untouched), the site total and the totals by console");
                    check(line.find("one column") != std::string::npos && line.find("badges 48 px") != std::string::npos,
                          th + ": one column at 1280x720, badges at 48 px");
                    check(line.find("; recent 2 this session, ") != std::string::npos && line.find(" played") != std::string::npos &&
                              line.find("this week") == std::string::npos && line.find("started ") != std::string::npos,
                          th + ": Recent: this session's two unlocks, then the games by last play; no week count");
                    check(log_since_start().find("unlock times: asking") == std::string::npos, th + ": no session start sent for the card");
                }
                three_sizes(w, "card-recent-" + th, &wide);
                check(wide.find("two columns") != std::string::npos, th + ": two columns maximised: " + wide.substr(0, 160));
                for (const auto& [mk, sec] : std::vector<std::pair<std::string, std::string>>{{"almost", "almost"}, {"miss", "dont-miss"}, {"hall", "hall"}}) {
                    after_mark(mk, 30);
                    const std::string line = card_line();
                    check(line.find(sec + ", ") == 0 && line.find(sec + ", 0 row(s)") == std::string::npos, th + ": " + sec + ": " + line.substr(0, 120));
                    three_sizes(w, "card-" + mk + "-" + th, nullptr);
                }
                after_mark("search", 30);
                check(card_line().find("search, ") == 0 && card_line().find("search, 0 row(s)") == std::string::npos,
                      th + ": search for \"badge\": " + card_line().substr(0, 80));
                three_sizes(w, "card-search-" + th, nullptr);
                after_mark("queue", 30);
                check(card_line().find("checking 12 of ") != std::string::npos, th + ": the Refresh-all pill: " + card_line().substr(0, 120));
                three_sizes(w, "card-queue-" + th, nullptr);
                after_mark("picked", 30);
                {
                    const std::string since = log_after("--then-open card-enter");
                    check(since.find("Trainer Card: ") != std::string::npos && since.find(" opened on the shelf at achievement ") != std::string::npos &&
                              since.find("achievements panel opened (the Trainer Card)") != std::string::npos && since.find(", a row open") != std::string::npos,
                          th + ": Enter on this session's newest unlock opens its game's panel at that achievement");
                }
                resize_client(w, 1280, 720);
                Sleep(900);
                require(capture(w, "card-picked-" + th + "-1280x720"), "empty picture");
                after_mark("offline", 30);
                check(card_line().find("recent, ") == 0 && card_line().find(", offline") != std::string::npos,
                      th + ": offline, the lists as seen last: " + card_line().substr(0, 120));
                three_sizes(w, "card-offline-" + th, nullptr);
                // A 150 % display at 1280x720: larger text in the same room. The chips stay in the card,
                // the offline pill in the header, and the side column scrolls when it must.
                after_mark("dpi", 30);
                {
                    const std::string line = card_line();
                    say("  %s at 150 %%: %s", th.c_str(), line.substr(line.find(", one column") == std::string::npos ? 0 : line.find("rows ")).c_str());
                    check(line.find(", offline") != std::string::npos && line.find("pill in the header") != std::string::npos &&
                              line.find("chips ") != std::string::npos && line.find("side column ") != std::string::npos,
                          th + ": offline at 150 % (1280x720): the pill in the header");
                }
                require(capture(w, "card-offline-150pct-" + th + "-1280x720"), "empty picture");
                after_mark("empty", 30);
                check(card_line().find("never asked") != std::string::npos && card_line().find(" not asked") != std::string::npos,
                      th + ": nothing kept yet: " + card_line().substr(0, 120));
                three_sizes(w, "card-empty-" + th, nullptr);
                after_mark("signed-out", 30);
                check(card_line().rfind("signed out", 0) == 0, th + ": signed out: " + card_line());
                three_sizes(w, "card-signed-out-" + th, nullptr);
                after_mark("end", 30);
                check(log_since_start().find("RedAce99") == std::string::npos, th + ": the account's name is in no log line");
                close_normally(w, 40);
            }
            m_roms_override.clear();
        });
        // The ROMs folder changes while a dialog is open. The Transfer Pak picker holds Stadium by its
        // id: a game comes in (every place on the shelf after it moves) and the shelf follows at once,
        // the picker staying on Stadium; then Stadium's dump goes, and "No thanks" is cancelled with a
        // toast, nothing starting. --roms is a small folder holding Red, Blue, Gold and Stadium; they
        // are copied under --out (Gold comes in later), the folder itself is only read.
        scene("rescan-dialog", [&] {
            const fs::path roms = o.out / "roms-rescan";
            std::error_code ec;
            fs::remove_all(roms, ec);
            fs::create_directories(roms);
            const std::string before_src = listing(o.roms);
            // Red, Blue and Stadium (USA) from --roms (its subfolders too); Gold comes in later.
            fs::path gold, stadium;
            int copied = 0;
            for (auto it = fs::recursive_directory_iterator(o.roms, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if (!it->is_regular_file()) continue;
                const std::string name = platform::path_utf8(it->path().filename());
                if (name.rfind("Pokemon - Gold Version (USA, Europe)", 0) == 0) {
                    gold = it->path();
                    continue;
                }
                const bool stadium_dump = name.rfind("Pokemon Stadium (USA).", 0) == 0;
                if (!stadium_dump && name.rfind("Pokemon - Red Version (USA, Europe)", 0) != 0 &&
                    name.rfind("Pokemon - Blue Version (USA, Europe)", 0) != 0)
                    continue;
                if (stadium_dump) stadium = roms / it->path().filename();
                require(CopyFileW(it->path().c_str(), (roms / it->path().filename()).c_str(), TRUE) != 0, "cannot copy " + name);
                copied++;
            }
            require(copied == 3 && !gold.empty() && !stadium.empty(), "--roms needs Red, Blue, Gold and Stadium (USA)");
            m_roms_override = roms;
            fresh_profile(true);
            const HWND w = start(L" --mute --then-open select-pokestadium,play-pokestadium,wait-shelf-4,mark-added,wait-shelf-3,"
                                 L"mark-removed,pad-1-a,wait-3,mark-end");
            std::string log = wait_new(" save(s) offered", 90);
            say("  %s", last_line(log, "Transfer Pak: ").c_str());
            resize_client(w, 1280, 720);
            Sleep(800);
            require(CopyFileW(gold.c_str(), (roms / gold.filename()).c_str(), TRUE) != 0, "cannot copy Gold in");
            log = wait_new("--then-open mark-added", 60);
            auto check = [&](bool ok, const std::string& what) {
                say("  %s %s", ok ? "ok  " : "FAIL", what.c_str());
                if (!ok) failures++;
            };
            const size_t offered = log.find(" save(s) offered");
            const size_t four = log.find("shelf: 4 cartridge(s)", offered);
            check(four != std::string::npos, "Gold came in while the picker was open: the shelf followed at once (4 carts)");
            check(log.find("held by id: Transfer Pak, pokestadium still on the shelf", offered) != std::string::npos,
                  "the picker still holds Stadium after the places moved");
            Sleep(900);
            require(capture(w, "rescan-picker-game-added-1280x720"), "the picture is empty");
            fs::remove(stadium, ec);
            require(!ec, "cannot take Stadium's dump out of " + roms.string());
            wait_new("is no longer on the shelf, nothing happens", 60);
            Sleep(500); // the toast has come in
            require(capture(w, "rescan-picker-cancelled-1280x720"), "the picture is empty");
            log = wait_new("--then-open mark-end", 60);
            const size_t removed = log.find("--then-open mark-removed");
            check(log.find("held by id: Transfer Pak, pokestadium no longer on the shelf", offered) != std::string::npos,
                  "the shelf followed Stadium's dump going (3 carts), the picker holding its id");
            check(log.find("Transfer Pak: pokestadium is no longer on the shelf, nothing happens", removed) != std::string::npos,
                  "No thanks after Stadium left: cancelled with the toast");
            check(log.find("Play: pokestadium", offered) == std::string::npos && log.find("Play: ", removed) == std::string::npos,
                  "nothing started");
            close_normally(w, 40);
            check(listing(o.roms) == before_src, "the small ROMs folder is unchanged");
            m_roms_override.clear();
            fs::remove_all(roms, ec);
        });
        if (failures) throw Failure(std::to_string(failures) + " check(s) failed (see above)");
        say("PASS window shelves");
    }

    // The pages at the small windows: every page and the stage at 1280x720, 1366x768 and maximised in
    // both themes. A made-up shelf of sixty games (library, Saves on the last cart, Settings, two
    // toasts at once), then Red running (the top row, its menu, the Pokédex, two toasts on the stage,
    // the close confirmation). host.log says the open cart is in the Saves list's view, the hint bar
    // sits in its band, the toasts are stacked clear of the game screen, the menu has its harmless
    // item first and Turn off last, and the confirmation opens on Cancel.
    void roundup() {
        m_own_appdata = true;
        int failures = 0;
        auto check = [&](bool ok, const std::string& what) {
            say("  %s %s", ok ? "ok  " : "FAIL", what.c_str());
            if (!ok) failures++;
        };
        auto set_theme = [&](const char* theme) {
            std::string err;
            app::Json j = app::Json::parse(text_of(paths.config()), &err);
            j.set("theme", theme);
            std::ofstream(paths.config(), std::ios::binary) << j.dump();
        };
        // The three sizes, one picture each (with the game windows put in when games run).
        auto shoot = [&](HWND w, const std::string& name, bool games) {
            for (const auto& [cw, ch] : std::vector<std::pair<int, int>>{{1280, 720}, {1366, 768}, {0, 0}}) {
                const std::string size = cw ? std::to_string(cw) + "x" + std::to_string(ch) : "maximised";
                if (cw) {
                    resize_client(w, cw, ch);
                } else {
                    PostMessageW(w, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
                    for (const auto at = Clock::now(); !IsZoomed(w) && seconds_since(at) < 5;) Sleep(100);
                }
                Sleep(1300);
                if (games) picture_with_games(w, name + "-" + size);
                else require(capture(w, name + "-" + size), "the picture " + name + "-" + size + " is empty");
                if (!cw) PostMessageW(w, WM_SYSCOMMAND, SC_RESTORE, 0);
            }
            resize_client(w, 1280, 720);
        };
        // host.log after the chain's mark `name` (empty until it is there).
        auto after_mark = [&](const std::string& name, int seconds) {
            const std::string mark = "--then-open mark-" + name;
            const std::string log = wait_log(mark, seconds);
            return log.substr(log.rfind(mark));
        };
        auto hint_in_band = [&](const std::string&, const std::string& where) {
            const std::string line = last_line(log_since_start(), "hint bar: "); // said when it changes, before the mark
            check(line.find(" in a band of ") != std::string::npos || line == "hint bar: none", where + ": " + line);
        };

        const fs::path dir = o.out / "made-up-60";
        std::error_code ec;
        fs::remove_all(dir, ec);
        fs::create_directories(dir / "roms");
        const fs::path catalogue = dir / "games.json";
        const std::string last = made_up_shelf(60, dir / "roms", catalogue);
        for (const char* theme : {"light", "dark"}) {
            const std::string th = theme;
            // 1. The pages, no game running.
            m_roms_override = dir / "roms";
            fresh_profile(true);
            set_theme(th == "dark" ? "ultraball" : "pokeball");
            const HWND w = start(L" --mute --catalogue " + quoted(catalogue.wstring()) +
                                 L" --then-open wait-6,mark-library,wait-14,manage-" + wide(last) +
                                 L",mark-saves,wait-14,settings,mark-settings,wait-14,library,toast-pair,mark-toast,wait-14,mark-end");
            resize_client(w, 1280, 720);
            std::string log = after_mark("library", 90);
            hint_in_band(log, "library hint bar");
            shoot(w, "roundup-library-" + th, false);
            log = after_mark("saves", 30);
            {
                std::string line; // said once the list stands still
                for (const auto at = Clock::now(); line.empty() && seconds_since(at) < 10; Sleep(200))
                    line = last_line(log_after("--then-open manage-"), "saves list: ");
                const int n = line.empty() ? 0 : std::atoi(line.c_str() + 12);
                check(n >= 13 && line.find("in view") != std::string::npos && line.find("OUT OF VIEW") == std::string::npos,
                      "Saves with " + std::to_string(n) + " carts, the last one open: " + line);
            }
            shoot(w, "roundup-saves-" + th, false);
            {
                const std::string line = last_line(log_after("--then-open manage-"), "saves list: ");
                check(line.find("in view") != std::string::npos && line.find("OUT OF VIEW") == std::string::npos,
                      "after the sizes, the open cart is still in the list: " + line);
            }
            log = after_mark("settings", 30);
            Sleep(600);
            hint_in_band(log_after("--then-open mark-settings"), "Settings hint bar");
            shoot(w, "roundup-settings-" + th, false);
            log = after_mark("toast", 30);
            Sleep(600);
            shoot(w, "roundup-toasts-" + th, false);
            {
                const std::string t = log_after("--then-open toast-pair");
                check(t.find("(place 2 of 2") != std::string::npos && t.find("COVERS A SCREEN") == std::string::npos,
                      "two toasts stacked on the library: " + last_line(t, "link toast '"));
            }
            close_normally(w, 40);
            m_roms_override.clear();

            // 2. Red running: the top row, its menu, the Pokédex, toasts on the stage, the close confirmation.
            profile_with_save_a();
            set_theme(th == "dark" ? "ultraball" : "pokeball");
            const HWND r = start(L" --play pokered --mute --then-open wait-12,mark-top,wait-16,menu-1,mark-menu,wait-16,close-menu,"
                                 L"pokedex-open,mark-dex,wait-16,pokedex-close,wait-2,menu-1,pick-fullscreen,wait-3,toast-link,mark-margin,wait-8,key-esc,wait-3,"
                                 L"toast-pair,mark-toast,wait-16,ask-close,mark-dialog,wait-16,mark-end");
            resize_client(r, 1280, 720);
            wait_live_games(r, 1, 60);
            after_mark("top", 60);
            Sleep(600);
            shoot(r, "roundup-top-row-" + th, true);
            after_mark("menu", 30);
            Sleep(700);
            {
                const std::string m = log_after("--then-open menu-1"); // the labels come once it is open
                const std::string focus = last_line(m, "menu: ");
                std::vector<std::string> labels;
                for (size_t at = m.find("menu label '"); at != std::string::npos; at = m.find("menu label '", at + 1))
                    labels.push_back(m.substr(at + 12, m.find("' at ", at) - at - 12));
                check(!labels.empty() && labels.back() == "Turn off", "Turn off last, first item '" + (labels.empty() ? std::string("?") : labels.front()) + "'");
                const size_t fp = focus.find("focus on item ");
                const int fi = fp == std::string::npos ? 0 : std::atoi(focus.c_str() + fp + 14);
                const std::string on = fi >= 1 && fi <= (int)labels.size() ? labels[fi - 1] : "?";
                check(on != "?" && on != "Turn off" && on != "Fullscreen" && on != "Back to the stage",
                      "the cursor starts on a harmless item: '" + on + "' (" + focus + ")");
            }
            shoot(r, "roundup-menu-" + th, true);
            after_mark("dex", 30);
            Sleep(1200);
            shoot(r, "roundup-pokedex-" + th, true);
            // Red alone in fullscreen: the link toast in the black margin beside the picture, its text
            // no smaller than the floor (one picture: the view keeps the window's size).
            after_mark("margin", 30);
            Sleep(900);
            picture_with_games(r, "roundup-fullscreen-margin-" + th);
            {
                const std::string line = last_line(log_after("--then-open toast-link"), "link toast 'Link cable unplugged");
                const size_t tp = line.find(", text ");
                const double text_px = tp == std::string::npos ? 0 : std::atof(line.c_str() + tp + 7);
                check(line.find("fullscreen margin at") != std::string::npos ? text_px >= 14 && line.find("clear of every screen") != std::string::npos
                                                                            : line.find("clear of every screen") != std::string::npos,
                      "the toast over the fullscreen game: " + (line.empty() ? std::string("none (it waits: no margin holds it)") : line));
            }
            after_mark("toast", 30);
            Sleep(700);
            shoot(r, "roundup-stage-toasts-" + th, true);
            {
                const std::string t = log_after("--then-open toast-pair");
                check(t.find("link toast '") != std::string::npos && t.find("COVERS A SCREEN") == std::string::npos,
                      "toasts on the stage clear of Red's screen: " + last_line(t, "link toast '"));
            }
            after_mark("dialog", 30);
            Sleep(700);
            check(log_since_start().find("ask-close: close confirmation opened with Cancel focused") != std::string::npos,
                  "the close confirmation opens on Cancel");
            shoot(r, "roundup-dialog-" + th, true);
            close_normally(r, 40);
        }
        no_locks_left();
        if (failures) throw Failure(std::to_string(failures) + " check(s) failed (see above)");
        say("PASS window roundup");
    }

    // The pictures of the project's README and home page, with no game anywhere: a catalogue of every
    // real game (ids, names, consoles, looks) whose dumps are small files of made-up bytes written
    // under --out, new saves made here (two made-up DS saves give the Pokédex a few owned species),
    // and --placeholder-games, so Play starts nothing and every screen shows the neutral pattern.
    // --roms and --save-a are not used. Each scene in both themes at 1600x900 (the page under the
    // strip). host.log must show no game started, no ROM read for pictures and each placeholder
    // running. --scenes a,b runs only those (library, saves, settings, pokedex, stage, cable, tv,
    // gamecube, ds, fullscreen; card, dialog and badges only when named).
    void readme() {
        m_own_appdata = true;
        int failures = 0;
        const fs::path dir = o.out / "readme-data";
        std::error_code ec;
        fs::remove_all(dir, ec);
        fs::create_directories(dir / "roms");
        const fs::path roms = dir / "roms", catalogue = dir / "games.json";
        // Every real game, its definition kept whole but for the dumps it accepts.
        std::string err;
        const app::Json real = app::Json::parse(text_of(o.app / "games.json"), &err);
        require(err.empty(), "games.json: " + err);
        app::Json games = app::Json::array();
        int k = 0;
        for (const app::Json& g : real["games"].items()) {
            const std::string id = g["id"].as_string();
            std::string bytes = "made-up dump of " + id + " ";
            while (bytes.size() < 4096) bytes += bytes;
            bytes.resize(4096 + k++);
            std::ofstream((roms / (id + ".gb")), std::ios::binary) << bytes;
            app::Json acc = app::Json::object();
            acc.set("label", g["title"].as_string());
            acc.set("romSize", (double)bytes.size());
            acc.set("romSha1", platform::sha1_hex((const uint8_t*)bytes.data(), bytes.size()));
            acc.set("romMd5", platform::sha1_hex((const uint8_t*)bytes.data(), bytes.size()).substr(0, 32));
            app::Json accepted = app::Json::array();
            accepted.push_back(acc);
            app::Json copy = g;
            copy.set("accepted", accepted);
            games.push_back(copy);
        }
        app::Json cat = real;
        cat.set("games", games);
        std::ofstream(catalogue, std::ios::binary) << cat.dump();
        const std::vector<app::CatalogGame> parsed = app::parse_games_json(text_of(catalogue), &err);
        require(!parsed.empty(), "the made-up catalogue does not read: " + err);
        std::string ruby_save;
        // A profile with new saves in a few carts and the theme; the library is made once per theme.
        auto profile = [&](const char* theme) {
            std::error_code e;
            fs::remove_all(paths.root, e);
            fs::create_directories(paths.root);
            std::ofstream(paths.config(), std::ios::binary)
                << "{\"version\":1,\"profileName\":\"Player\",\"setupDone\":true,\"uiSounds\":false,\"uiVolume\":0,"
                   "\"gameVolume\":0,\"stadiumVolume\":0,\"animations\":true,\"theme\":\"" << theme << "\"}";
            app::SaveLibrary library(paths);
            std::string lerr, werr;
            library.load(&lerr);
            std::vector<app::InstalledGame> installed;
            for (const app::CatalogGame& g : parsed) installed.push_back(app::InstalledGame{.game = g});
            library.set_installed(installed);
            for (const char* id : {"pokered", "pokeblue", "pokeyellow", "pokegold", "pokecrystal", "pokeleafgreen"}) {
                std::string sid;
                require(library.create_save(id, &sid, &lerr) == app::SaveEdit::Ok, std::string("cannot make a save for ") + id + ": " + lerr);
            }
            // Made-up Game Boy Advance saves with a trainer's name and play time (Ruby's goes into port 2).
            for (const auto& [id, layout, hours] : std::vector<std::tuple<std::string, app::gen3::Layout, int>>{
                     {"pokeruby", app::gen3::Layout::RubySapphire, 31}, {"pokeemerald", app::gen3::Layout::Emerald, 54},
                     {"pokefirered", app::gen3::Layout::FireRedLeafGreen, 18}}) {
                const std::vector<uint8_t> flash = made_gen3_save(layout, "PLAYER", hours);
                const fs::path file = dir / (id + ".sav");
                require(platform::write_file_atomic(file, flash.data(), flash.size(), &werr), "cannot write " + file.string());
                std::string sid;
                if (library.import_save(id, file, &sid, &lerr) != app::SaveEdit::Ok) require(false, "cannot import the made-up " + id + " save: " + lerr);
                if (library.cartridge_save(id) != sid) library.swap(id, sid);
                if (id == "pokeruby") ruby_save = sid;
            }
            std::vector<int> sinnoh, unova;
            for (int n = 387; n <= 493; n += 3) sinnoh.push_back(n);
            for (int n = 494; n <= 649; n += 4) unova.push_back(n);
            for (const auto& [id, layout, species] : std::vector<std::tuple<std::string, app::gen45::Layout, std::vector<int>>>{
                     {"pokeplatinum", app::gen45::Layout::Platinum, sinnoh}, {"pokeblack", app::gen45::Layout::BlackWhite, unova}}) {
                const std::vector<uint8_t> save = made_ds_save(layout, species);
                std::string sid;
                require(library.create_save(id, &sid, &lerr) == app::SaveEdit::Ok, "cannot make a save for " + id + ": " + lerr);
                require(platform::write_file_atomic(library.canonical_path(sid), save.data(), save.size(), &werr), "cannot write " + id + "'s save");
            }
        };
        auto scene = [&](const std::string& what, const std::function<void(const std::string&)>& run) {
            if (!o.scenes.empty() && ("," + o.scenes + ",").find("," + what + ",") == std::string::npos) return;
            for (const char* theme : {"light", "dark"}) {
                for (int attempt = 1; attempt <= 2; attempt++) { // a second go when the first failed (said)
                    try {
                        m_roms_override = roms;
                        profile(std::string(theme) == "dark" ? "ultraball" : "pokeball");
                        run(std::string("readme-") + what + "-" + theme);
                        m_roms_override.clear();
                        break;
                    } catch (const std::exception& e) {
                        say("  %s %s (%s): %s", attempt == 1 ? "again" : "FAIL", what.c_str(), theme, e.what());
                        end_app();
                        m_roms_override.clear();
                        if (attempt == 2) failures++;
                    }
                }
            }
        };
        // One start, the steps of --then-open ending on mark-shot, and the picture at 1600x900 once it settled.
        auto shoot = [&](const std::string& name, const std::wstring& play, const std::wstring& steps, int games) {
            const HWND w = start(L" --mute --placeholder-games --catalogue " + quoted(catalogue.wstring()) + play +
                                 L" --then-open wait-scan," + steps + L",mark-shot,wait-30");
            resize_client(w, 1600, 900);
            wait_log_after(m_log_from, "--then-open mark-shot", 90); // this start's mark, not one left in an older log
            Sleep(1500);
            require(capture(w, name), "the picture " + name + " is empty");
            const std::string log = log_since_start();
            std::ofstream(o.out / (name + ".host.log"), std::ios::binary) << log;
            int running = 0;
            for (size_t at = log.find("placeholder running (no game)"); at != std::string::npos; at = log.find("placeholder running (no game)", at + 1))
                running++;
            require(running == games, name + ": " + std::to_string(running) + " placeholder(s) running, not " + std::to_string(games));
            require(log.find(" running after ") == std::string::npos, name + ": a game started");
            for (size_t at = log.find(" pictures from "); at != std::string::npos; at = log.find(" pictures from ", at + 1))
                require((at >= 3 && log.compare(at - 3, 3, " no") == 0) || log.compare(at + 15, 7, "no game") == 0,
                        name + ": the Pokédex read pictures from a ROM"); // "no pictures from X", "pictures from no game"
            close_normally(w, 40);
            say("  ok   %s", name.c_str());
        };
        scene("library", [&](const std::string& n) { shoot(n, L"", L"wait-4,select-pokefirered,wait-3", 0); });
        scene("saves", [&](const std::string& n) { shoot(n, L"", L"wait-4,manage-pokefirered,wait-4", 0); });
        scene("settings", [&](const std::string& n) { shoot(n, L"", L"wait-4,settings,wait-4", 0); });
        // Sinnoh, where the made-up Platinum save owns every third species.
        scene("pokedex", [&](const std::string& n) {
            shoot(n, L"", L"wait-4,pokedex-open,wait-3,pad-1-rb,wait-2,pad-1-rb,wait-2,pad-1-rb,wait-4", 0);
        });
        scene("stage", [&](const std::string& n) { shoot(n, L" --play pokeyellow,pokecrystal,pokeemerald,pokefirered", L"wait-14", 4); });
        scene("cable", [&](const std::string& n) { shoot(n, L" --play pokered,pokeblue --link pokered,pokeblue", L"wait-8", 2); });
        scene("tv", [&](const std::string& n) { shoot(n, L" --play pokestadium", L"wait-8", 1); });
        scene("gamecube", [&](const std::string& n) {
            shoot(n, L" --play pokecolosseum --pak " + wide(ruby_save), L"wait-8", 1);
        });
        // Started once the window has its 1600x900 page: Auto picks the DS's arrangement when it starts
        // (side by side there), and a start while the window still opened maximised picked stacked.
        scene("ds", [&](const std::string& n) { shoot(n, L"", L"wait-4,play-pokeplatinum,wait-8", 1); });
        scene("fullscreen", [&](const std::string& n) { shoot(n, L" --play pokefirered", L"wait-6,menu-1,pick-fullscreen,wait-4", 1); });
        // Not README pictures: only when --scenes names them. The hint bar over a scrim, and the signed-out
        // invitations: the Trainer Card, a dialog over the stage, the achievements panel.
        auto named_scene = [&](const std::string& what, const std::function<void(const std::string&)>& run) {
            if (("," + o.scenes + ",").find("," + what + ",") != std::string::npos) scene(what, run);
        };
        named_scene("card", [&](const std::string& n) { shoot(n, L"", L"wait-4,card-open,wait-3", 0); });
        named_scene("dialog", [&](const std::string& n) { shoot(n, L" --play pokered", L"wait-8,confirm-pokestadium,wait-3", 1); });
        named_scene("badges", [&](const std::string& n) { shoot(n, L"", L"wait-4,select-pokefirered,wait-2,badges-open,wait-3", 0); });
        if (failures) throw Failure(std::to_string(failures) + " scene(s) failed (see above)");
        say("PASS window readme");
    }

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

    // Two copies of the Trading Card Game: the first starts on its own, its menu offers a second copy,
    // the picker opens on a free save (here: the new empty one), the second starts connected to the
    // first, plays without achievements on its own save and session folder, and both show on the
    // stage, the second with its "2". The ROM is copied under --out; --roms is only read.
    void copies() {
        m_own_appdata = true;
        const fs::path roms = o.out / "roms-tcg";
        std::error_code ec;
        fs::remove_all(roms, ec);
        fs::create_directories(roms);
        const std::string roms_before = listing(o.roms), runtime_before = listing(o.runtime);
        int copied = 0;
        for (auto it = fs::recursive_directory_iterator(o.roms, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (!it->is_regular_file()) continue;
            const std::string name = platform::path_utf8(it->path().filename());
            if (name.rfind("Pokemon Trading Card Game (USA)", 0) != 0) continue;
            require(CopyFileW(it->path().c_str(), (roms / it->path().filename()).c_str(), TRUE) != 0, "cannot copy " + name);
            copied++;
        }
        require(copied == 1, "--roms needs the Trading Card Game (USA)");
        m_roms_override = roms;
        fresh_profile(true);
        HWND w = start(L" --play poketcg --mute --then-open wait-10,menu-1,wait-3,close-menu,second-copy-1,wait-3,copy-pick-0,"
                       L"copy-start-connected,wait-25,menu-2,wait-4,close-menu,wait-6");
        resize_client(w, 1280, 720);
        std::string log = wait_log("Play: poketcg (save poketcg)", 40);
        log = wait_log("menu label 'Play a second copy'", 40);
        Sleep(400);
        require(capture(w, "copies-menu-1"), "the picture is empty");
        log = wait_log("second copy (--then-open): picker for poketcg open", 30);
        say("  %s", last_line(log, "second copy (--then-open): ").c_str());
        Sleep(600);
        require(capture(w, "copies-picker"), "the picture is empty");
        log = wait_log("Play: poketcg#2 (save ", 30);
        say("  %s", last_line(log, "second copy of poketcg").c_str());
        say("  %s", last_line(log, "Play: poketcg#2").c_str());
        require(log.find("Play: poketcg#2 plays without achievements") != std::string::npos, "the second copy did not start without achievements");
        const std::string second_save = [&] {
            const std::string l = last_line(log, "Play: poketcg#2 (save ");
            const size_t a = l.find("(save ") + 6;
            return l.substr(a, l.find(')', a) - a);
        }();
        require(!second_save.empty() && second_save != "poketcg", "the second copy plays the first copy's save");
        // Two session folders, two relay ports, achievements off in the second copy's config.
        const fs::path s1 = paths.sessions() / "poketcg-1", s2 = paths.sessions() / "poketcg-2";
        log = wait_log("link cable ", 40);
        log = wait_log(" plugged in", 40);
        say("  %s", last_line(log, "link cable ").c_str());
        require(fs::is_directory(s1) && fs::is_directory(s2), "the two copies do not have a session folder each");
        const std::string c2 = text_of(s2 / "retroarch.cfg");
        require(c2.find("cheevos_enable = \"false\"") != std::string::npos, "achievements are not off in the second copy");
        auto port_of = [&](const fs::path& dir) {
            const std::string t = text_of(dir / "config" / "core-options.cfg");
            const std::string key = "gambatte_gb_link_network_port = \"";
            const size_t a = t.find(key);
            return a == std::string::npos ? std::string() : t.substr(a + key.size(), t.find('"', a + key.size()) - a - key.size());
        };
        const std::string p1 = port_of(s1), p2 = port_of(s2);
        say("  relay ports: copy 1 %s, copy 2 %s", p1.c_str(), p2.c_str());
        require(!p1.empty() && !p2.empty() && p1 != p2, "the two copies do not have a relay port each");
        // Both on the stage, the second with its number; then its menu: its name and why achievements are off.
        log = wait_log("menu label 'Trading Card Game (2)'", 60);
        require(log.find("menu item 'Achievements': 'Achievements count in one copy at a time.'") != std::string::npos,
                "the second copy's menu does not say why achievements are off");
        Sleep(400);
        require(capture(w, "copies-menu-2"), "the picture is empty");
        Sleep(6000); // the menu closes (close-menu is not logged) and the stage settles
        require(capture(w, "copies-stage"), "the picture is empty");
        say("  %s", last_line(log, "poketcg-1: screen ").c_str());
        say("  %s", last_line(log, "poketcg-2: screen ").c_str());
        close_normally(w, 60);
        log = text_of(paths.host_log());
        int ended = 0;
        for (size_t at = log.find("session ended (1, problem 0)"); at != std::string::npos; at = log.find("session ended (1, problem 0)", at + 1)) ended++;
        require(ended == 2, std::to_string(ended) + " sessions ended clean, not 2");
        no_locks_left(false);
        std::string err;
        const app::Json j = app::Json::parse(text_of(paths.library()), &err);
        require(err.empty() && j["cartridges"]["poketcg"].as_string("") == "poketcg", "the cartridge no longer holds the first copy's save");
        say("  library: cartridge poketcg, second copy's save %s kept beside it", second_save.c_str());
        require(listing(o.roms) == roms_before, "something was written in the ROMs folder");
        require(listing(o.runtime) == runtime_before, "something was written in the game runtime's folder");
        say("PASS window copies");
    }

    void mini() {
        m_own_appdata = true;
        fresh_profile(true);
        const std::string roms_before = listing(o.roms), runtime_before = listing(o.runtime);
        HWND w = start(L" --play pokepartymini --mute --turn-off-at 30");
        std::string log = wait_log("game window shown", 40);
        const fs::path session = paths.sessions() / "pokepartymini-1";
        const auto config = text_of(session / "retroarch.cfg");
        require(config.find("cheevos_enable = \"false\"") != std::string::npos, "achievements are not off in a muted run");
        require(config.find("input_player1_r = \"s\"") != std::string::npos && config.find("input_player1_l = \"a\"") != std::string::npos,
                "C and the shake are not on S and A");
        Sleep(6000); // past the boot screens
        require(capture(w, "mini-running"), "the picture is empty");
        const std::string screens = last_line(text_of(paths.host_log()), "pokepartymini-1: screen ");
        say("  %s", screens.c_str());
        require(screens.find("Pok\xC3\xA9mon mini") != std::string::npos, "the game does not stand in a Pokémon mini");
        log = wait_log("session ended", 45);
        require(log.find("session ended (1, problem 0), committed=1") != std::string::npos, "the turn off did not end clean and stored");
        close_normally(w, 40);
        // The working copy is the EEPROM file PokeMini reads and writes itself. A game that never wrote
        // its EEPROM (still at its first screen) leaves none, and the library keeps no save then.
        log = text_of(paths.host_log());
        require(last_line(log, "[pokepartymini-1] working copy ").find(".eep") != std::string::npos, "the working copy is not the .eep file");
        const auto save = read_file(paths.saves() / "pokepartymini.sav");
        say("  turned off: the working copy was the .eep file; %zu bytes in the library", save.size());
        require(listing(o.roms) == roms_before, "something was written in the ROMs folder");
        require(listing(o.runtime) == runtime_before, "something was written in the game runtime's folder");
        say("PASS window mini");
    }

    // A DS game (Trozei!, from --roms) on the game runtime's melonDS DS: it boots alone on the stage
    // in its own body, both screens in one window; its core options keep the network off and the
    // arrangement the host chose; a touch through the test pad's right-stick press (the hidden
    // desktop gives RetroArch no mouse) changes the picture.
    void ds() {
        m_own_appdata = true;
        fresh_profile(true);
        const std::string roms_before = listing(o.roms), runtime_before = listing(o.runtime);
        HWND w = start(L" --play poketrozei --mute --test-pads --turn-off-at 75");
        std::string log = wait_log("game window shown", 60);
        const fs::path session = paths.sessions() / "poketrozei-1";
        const auto config = text_of(session / "retroarch.cfg");
        const auto options = text_of(session / "config" / "core-options.cfg");
        require(config.find("cheevos_enable = \"false\"") != std::string::npos, "achievements are not off in a muted run");
        require(config.find("input_player1_r3_axis = \"+5\"") != std::string::npos, "the right trigger does not touch");
        require(options.find("melonds_network_mode = \"disabled\"") != std::string::npos, "the DS's Wi-Fi is not off");
        require(options.find("melonds_console_mode = \"ds\"") != std::string::npos, "not a DS");
        const bool side = options.find("melonds_screen_layout1 = \"left-right\"") != std::string::npos;
        say("  screens %s (the page decides with Auto)", side ? "side by side" : "stacked");
        const HWND game = only_game_window(w, retroarch_pid(1));
        require(game != NULL, "no game window");
        const WinState gs = state_of(game);
        const int gw = gs.r.right - gs.r.left, gh = gs.r.bottom - gs.r.top;
        say("  game window %dx%d", gw, gh);
        require(side ? gw * 192 == gh * 512 : gw * 384 == gh * 256, "the game window is not both screens' shape");
        require(gw % (side ? 512 : 256) == 0, "the screens are not at a whole multiple");
        Sleep(12000); // past the boot screens
        require(capture(w, "ds-running"), "the picture is empty");
        const std::string screens = last_line(text_of(paths.host_log()), "poketrozei-1: screen ");
        say("  %s", screens.c_str());
        require(screens.find("Nintendo DS") != std::string::npos, "the game does not stand in a DS");
        // The test pad needs the game runtime's firewall rule (a runtime folder of its own has none):
        // without it the touch is left to a check by hand.
        const bool channel = text_of(paths.host_log()).find("[poketrozei-1] test channel:") != std::string::npos;
        uint16_t cmd = 0, padp = 0;
        platform::RetroArchCommands ch;
        if (channel) {
            test_ports("poketrozei-1", &cmd, &padp);
            require(ch.attach(cmd, padp, session_cfg_file("poketrozei-1")), "cannot reach the test channel");
        } else {
            say("  no test channel (this runtime folder has no firewall rule): the touch is not driven");
        }
        // Touches (RetroPad R3 at the core's cursor, the middle of the touch screen) until the picture changes.
        auto before = game_picture(game, "ds-before-tap");
        bool changed = false;
        for (int i = 0; i < 6 && channel && !changed; i++) {
            for (int f = 0; f < 8; f++, Sleep(16)) ch.button(15, true);
            for (int f = 0; f < 3; f++, Sleep(5)) ch.button(15, false);
            for (int k = 0; k < 6 && !changed; k++) {
                Sleep(500);
                changed = differing(before, game_picture(game, "ds-after-tap"), 8) > before.size() / 4 / 10;
            }
        }
        require(capture(w, "ds-tapped"), "the picture is empty");
        if (channel) say("  a touch %s the picture (ds-before-tap.png, ds-after-tap.png)", changed ? "changed" : "did NOT change");
        log = wait_log("session ended", 90);
        require(log.find("committed=1") != std::string::npos, "the turn off did not end clean and stored");
        close_normally(w, 40);
        log = text_of(paths.host_log());
        say("  %s", last_line(log, "[poketrozei-1] working copy ").c_str());
        require(listing(o.roms) == roms_before, "something was written in the ROMs folder");
        require(listing(o.runtime) == runtime_before, "something was written in the game runtime's folder");
        require(changed || !channel, "a touch did not change the picture");
        say("PASS window ds");
    }

    void gba() {
        m_own_appdata = true;
        static const char* kGames[] = {"pokeruby", "pokesapphire", "pokeemerald", "pokefirered", "pokeleafgreen"};
        // The shelf: the ROMs folder's gba subfolder gives the five carts.
        fresh_profile(true);
        HWND w = start(L" --mute --then-open select-pokeemerald");
        wait_log("cartridge(s) from ", 30);
        std::string log = wait_log("--then-open select-pokeemerald: selected", 40);
        Sleep(1500); // the shelf glides to the cart
        require(capture(w, "gba-shelf"), "the shelf picture is empty");
        {
            std::string err;
            const app::Json j = app::Json::parse(text_of(paths.library()), &err);
            const std::string installed = j["installed"].dump();
            for (const char* g : kGames)
                require(installed.find(std::string("\"") + g + "\"") != std::string::npos, std::string(g) + " is not on the shelf");
        }
        require(text_of(paths.host_log()).find("shelf: 13 cart(s)") != std::string::npos, "the shelf does not hold the 13 games");
        close_normally(w, 40);
        say("  shelf: the five Game Boy Advance carts are installed from the gba folder (gba-shelf.png, Emerald selected)");

        // FireRed on mGBA, watched from the first moment.
        fresh_profile(true);
        const std::string runtime_before = listing(o.runtime), roms_before = listing(o.roms);
        FlashWatch watch(m_desk ? m_desk : (m_desk = CreateDesktopW(L"pokevault-check", NULL, NULL, 0, GENERIC_ALL, NULL)));
        watch.start();
        w = start(L" --play pokefirered --mute --then-open wait-6,menu-1");
        log = wait_log("game window shown", 40);
        const DWORD ra = retroarch_pid(1);
        require(ra != 0, "no RetroArch is running");
        const auto config = text_of(paths.sessions() / "pokefirered-1" / "retroarch.cfg");
        require(config.find("cheevos_enable = \"false\"") != std::string::npos, "achievements are not off in a muted run");
        require(text_of(paths.sessions() / "pokefirered-1" / "config" / "core-options.cfg").find("mgba_use_bios = \"OFF\"") != std::string::npos,
                "mGBA may look for a BIOS");
        Sleep(1500);
        struct All {
            std::vector<WinState> v;
        } all;
        EnumDesktopWindows(
            m_desk,
            [](HWND h, LPARAM p) -> BOOL {
                const WinState s = state_of(h);
                if (s.visible) ((All*)p)->v.push_back(s);
                return TRUE;
            },
            (LPARAM)&all);
        HWND game = NULL;
        int taskbar = 0;
        for (const WinState& s : all.v) {
            say("  visible window: pid %lu %s", s.pid, describe(s).c_str());
            require(s.pid == m_pid || s.pid == ra, "a window of another program is visible");
            const bool button = (s.ex & WS_EX_APPWINDOW) || (!s.owner && !(s.ex & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)));
            if (button) {
                taskbar++;
                require(s.w == w, "a window other than Poke Vault's could have a taskbar button");
            }
            if (s.pid == ra) {
                require(!game, "RetroArch shows more than one window");
                game = s.w;
                require(s.owner == w && (s.ex & WS_EX_TOOLWINDOW) && !(s.ex & WS_EX_APPWINDOW), "the game window is not owned by the app");
                require(!(s.style & (WS_CAPTION | WS_THICKFRAME | WS_SYSMENU)), "the game window has a border");
            }
        }
        require(game != NULL, "no game window is visible");
        require(taskbar == 1, std::to_string(taskbar) + " windows could have a taskbar button");
        const WinState gs = state_of(game);
        const int gw = gs.r.right - gs.r.left, gh = gs.r.bottom - gs.r.top;
        require(gw * 2 == gh * 3, "the game window is not 3:2 (" + std::to_string(gw) + "x" + std::to_string(gh) + ")");
        POINT origin{0, 0};
        ClientToScreen(w, &origin);
        const RECT in_client{gs.r.left - origin.x, gs.r.top - origin.y, gs.r.right - origin.x, gs.r.bottom - origin.y};
        require(capture(w, "gba-live-host"), "the app's picture is empty");
        require(fits_drawn_screen(in_client), "the game window does not sit exactly on the drawn screen");
        std::vector<uint8_t> gpx;
        int pw = 0, ph = 0;
        require(window_picture(game, &gpx, &pw, &ph) && platform::is_first_frame((const uint32_t*)gpx.data(), gpx.size() / 4),
                "the game window shows no picture of the game");
        std::vector<uint8_t> comp = m_last;
        for (int y = 0; y < ph; y++)
            for (int x = 0; x < pw; x++) {
                const int cx = in_client.left + x, cy = in_client.top + y;
                if (cx < 0 || cy < 0 || cx >= m_last_w || cy >= m_last_h) continue;
                memcpy(&comp[((size_t)cy * m_last_w + cx) * 4], &gpx[((size_t)y * pw + x) * 4], 4);
            }
        pictures::write_png_bgra(o.out / "gba-live.png", comp.data(), (uint32_t)m_last_w, (uint32_t)m_last_h, (uint32_t)m_last_w * 4);
        say("  the game window: %dx%d at %ld,%ld in the app's window, on the drawn 3:2 screen; picture gba-live.png", gw, gh,
            in_client.left, in_client.top);
        // Its menu. With gpSP in the runtime a lone Game Boy Advance game has no cable item (it links
        // once another one runs); without gpSP the item is there, turned off.
        std::error_code gec;
        const bool gpsp = fs::is_regular_file(o.runtime / "cores" / "gpsp_libretro.dll", gec);
        if (gpsp) {
            wait_log("menu label '", 20);
            Sleep(1200);
            log = text_of(paths.host_log());
            require(log.find("menu label 'Link cable'") == std::string::npos, "a lone game's menu shows a turned-off cable item though gpSP is there");
        } else {
            log = wait_log("menu label 'Link cable'", 20);
            Sleep(400);
        }
        require(capture(w, "gba-menu"), "the menu picture is empty");
        require(log.find("menu label 'Connect link cable'") == std::string::npos, "the menu offers a cable");
        say(gpsp ? "  gpSP is installed: the lone game's menu has no cable item (gba-menu.png)"
                 : "  no gpSP: the handheld menu shows the cable item turned off (gba-menu.png)");
        close_normally(w, 40);
        watch.stop();

        // No flash: a RetroArch window was only ever seen on the drawn screen, owned, borderless, showing the game.
        const auto seen = watch.seen();
        require(!seen.empty(), "the watch never saw the game window visible");
        for (const auto& v : seen) {
            const bool same = EqualRect(&v.s.r, &gs.r) != FALSE;
            if (!same || v.s.owner != w || !(v.s.ex & WS_EX_TOOLWINDOW) || (v.s.style & (WS_CAPTION | WS_THICKFRAME)))
                throw Failure("a RetroArch window could be seen at " + std::to_string(v.t) + " s outside the drawn screen or not as the app's: " +
                              describe(v.s));
        }
        std::vector<uint8_t> fp;
        int fw = 0, fh = 0;
        require(watch.first_picture(&fp, &fw, &fh), "no picture of the first visible moment");
        pictures::write_png_bgra(o.out / "gba-first-visible.png", fp.data(), (uint32_t)fw, (uint32_t)fh, (uint32_t)fw * 4);
        require(fw == gw && fh == gh && platform::is_first_frame((const uint32_t*)fp.data(), fp.size() / 4),
                "the first time a RetroArch window could be seen it did not show the game at its size");
        say("  no flash: a RetroArch window could be seen %zu times, always exactly on the drawn screen; the first picture is the game's",
            seen.size());

        // The end: clean, and a look at the title screen stores no save (the erased flash is no save).
        log = text_of(paths.host_log());
        require(log.find("session ended (1, problem 0), committed=1") != std::string::npos, "the session did not end clean (see host.log)");
        require(log.find("still empty after the session: not stored") != std::string::npos, "the erased flash was not left out");
        app::SaveLibrary after(paths);
        std::string err;
        after.load(&err);
        require(!after.has_save_data(after.cartridge_save("pokefirered")), "a save was stored from the title screen");
        no_locks_left();
        require(!fs::exists(o.data / "appdata" / "RetroArch"), "RetroArch wrote to APPDATA");
        require(listing(o.runtime) == runtime_before, "something in the game runtime folder changed");
        require(listing(o.roms) == roms_before, "something in the ROMs folder changed");
        say("PASS window gba");
    }

    void embed() {
        m_own_appdata = true;
        const std::wstring play = L" --play pokered --mute";
        // The start, pictured at 0.1 s steps with the UI clock stopped; the same pictures of
        // the reference app (another build of the app) must match.
        // The ROMs folder is looked through once first, so that each pictured start has its carts at once.
        fresh_profile(true);
        const HWND scan = start(L" --mute");
        wait_log("cartridge(s) from ", 30);
        close_normally(scan, 40);
        m_seed_library = read_file(paths.library());
        int compared = 0;
        for (int step = 0; step <= 8; step++) {
            const double t = step / 10.0;
            char name[32];
            snprintf(name, sizeof name, "embed-start-%03d", step * 100);
            const auto now = frozen(play, t, name);
            if (o.reference_app.empty()) continue;
            const int app_strip = m_frozen_strip;
            const auto ref = frozen(play, t, std::string(name) + "-reference", true, o.reference_app);
            if (!same_strip_as_reference(app_strip, name)) continue;
            const size_t d = differing(now, ref, 8), all = now.size() / 4;
            say("  %s: %zu of %zu pixels differ from the reference app", name, d, all);
            require(d <= all / 1000, std::string(name) + ": the start does not look as it does in the reference app");
            compared++;
        }

        m_seed_library.clear();
        // No flash, only the app's windows, the live start and the saves: one start, watched from the first moment. The game
        // volume is up in Settings here, so --mute alone must keep it silent.
        profile_with_save_a();
        {
            std::string c = text_of(paths.config());
            const size_t at = c.find("\"gameVolume\":0");
            require(at != std::string::npos, "the profile has no game volume");
            c.replace(at, 14, "\"gameVolume\":80");
            std::ofstream(paths.config(), std::ios::binary) << c;
        }
        app::SaveLibrary reader(paths);
        std::string err;
        reader.load(&err);
        const std::vector<uint8_t> save_a = read_file(reader.canonical_path(m_red));
        require(save_a.size() == 32768, "save A is not 32 KiB");
        const std::string runtime_before = listing(o.runtime), roms_before = listing(o.roms);
        FlashWatch watch(m_desk ? m_desk : (m_desk = CreateDesktopW(L"pokevault-check", NULL, NULL, 0, GENERIC_ALL, NULL)));
        watch.start();
        HWND w = start(play);
        std::string log = wait_log("game window shown", 30);
        const bool commands = app::commands_protected(platform::path_utf8(o.runtime / "retroarch.exe"));
        const auto config = text_of(paths.sessions() / "pokered-1" / "retroarch.cfg");
        require(config.find(commands ? "network_cmd_enable = \"true\"" : "network_cmd_enable = \"false\"") != std::string::npos,
                "command configuration does not match the runtime's firewall state");
        require(config.find("network_remote_enable = \"false\"") != std::string::npos, "unexpected network gamepad");
        const DWORD ra = retroarch_pid(1);
        require(ra != 0, "no RetroArch is running");
        Sleep(1500);
        // The game window as it is now: visible, where, and nothing else on this desktop.
        struct All {
            std::vector<WinState> v;
        } all;
        EnumDesktopWindows(
            m_desk,
            [](HWND h, LPARAM p) -> BOOL {
                const WinState s = state_of(h);
                if (s.visible) ((All*)p)->v.push_back(s);
                return TRUE;
            },
            (LPARAM)&all);
        HWND game = NULL;
        int taskbar = 0;
        for (const WinState& s : all.v) {
            say("  visible window: pid %lu %s", s.pid, describe(s).c_str());
            require(s.pid == m_pid || s.pid == ra, "a window of another program is visible");
            // The taskbar's rule: an app window always; an unowned window unless it is a tool window or never activates.
            const bool button = (s.ex & WS_EX_APPWINDOW) || (!s.owner && !(s.ex & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)));
            if (button) {
                taskbar++;
                require(s.w == w, "a window other than Poke Vault's could have a taskbar button");
            }
            if (s.pid == ra) {
                require(!game, "RetroArch shows more than one window");
                game = s.w;
                require(s.owner == w && (s.ex & WS_EX_TOOLWINDOW) && !(s.ex & WS_EX_APPWINDOW), "the game window is not owned by the app");
                require(!(s.style & (WS_CAPTION | WS_THICKFRAME | WS_SYSMENU)), "the game window has a border");
                require(s.alpha == 255, "the game window is not fully shown");
            }
        }
        require(game != NULL, "no game window is visible");
        require(taskbar == 1, std::to_string(taskbar) + " windows could have a taskbar button");
        const WinState gs = state_of(game);
        const int gw = gs.r.right - gs.r.left, gh = gs.r.bottom - gs.r.top;
        require(gw % 160 == 0 && gh % 144 == 0 && gw / 160 == gh / 144, "the game window is not an exact Game Boy scale");
        POINT origin{0, 0};
        ClientToScreen(w, &origin);
        const RECT in_client{gs.r.left - origin.x, gs.r.top - origin.y, gs.r.right - origin.x, gs.r.bottom - origin.y};
        // The live picture: the app's picture with the game window's on top, where it is.
        require(capture(w, "embed-live-host"), "the app's picture is empty");
        require(fits_drawn_screen(in_client), "the game window does not sit exactly on the drawn screen");
        std::vector<uint8_t> gpx;
        int pw = 0, ph = 0;
        require(window_picture(game, &gpx, &pw, &ph) && platform::is_first_frame((const uint32_t*)gpx.data(), gpx.size() / 4),
                "the game window shows no picture of the game");
        std::vector<uint8_t> comp = m_last;
        for (int y = 0; y < ph; y++)
            for (int x = 0; x < pw; x++) {
                const int cx = in_client.left + x, cy = in_client.top + y;
                if (cx < 0 || cy < 0 || cx >= m_last_w || cy >= m_last_h) continue;
                memcpy(&comp[((size_t)cy * m_last_w + cx) * 4], &gpx[((size_t)y * pw + x) * 4], 4);
            }
        pictures::write_png_bgra(o.out / "embed-live.png", comp.data(), (uint32_t)m_last_w, (uint32_t)m_last_h, (uint32_t)m_last_w * 4);
        say("  the game window: %dx%d (%dx) at %ld,%ld in the app's window, on the drawn screen; picture embed-live.png", gw, gh,
            gw / 160, in_client.left, in_client.top);
        Sleep(2000);
        close_normally(w, 40);
        watch.stop();

        // No flash: from the start until now, a RetroArch window could be seen only where the game window
        // is, only once it showed the game, and never with a border or unowned.
        const auto seen = watch.seen();
        const auto events = watch.events();
        {
            std::ofstream ev(o.out / "embed-window-events.txt");
            for (const auto& e : events) ev << e << "\n";
        }
        require(!events.empty(), "the watch saw no event of RetroArch's windows");
        require(!seen.empty(), "the watch never saw the game window visible");
        const double first = seen.front().t;
        for (const auto& v : seen) {
            const bool same = EqualRect(&v.s.r, &gs.r) != FALSE;
            if (!same || v.s.owner != w || !(v.s.ex & WS_EX_TOOLWINDOW) || (v.s.style & (WS_CAPTION | WS_THICKFRAME)))
                throw Failure("a RetroArch window could be seen at " + std::to_string(v.t) + " s outside the drawn screen or not as the app's: " +
                              describe(v.s));
        }
        std::vector<uint8_t> fp;
        int fw = 0, fh = 0;
        require(watch.first_picture(&fp, &fw, &fh), "no picture of the first visible moment");
        pictures::write_png_bgra(o.out / "embed-first-visible.png", fp.data(), (uint32_t)fw, (uint32_t)fh, (uint32_t)fw * 4);
        require(fw == gw && fh == gh && platform::is_first_frame((const uint32_t*)fp.data(), fp.size() / 4),
                "the first time a RetroArch window could be seen it did not show the game at its size");
        say("  no flash: %d looks at 16 ms steps and %zu window events; a RetroArch window could be seen %zu times, the first at %.3f s, "
            "always exactly on the drawn screen, owned, borderless; the first visible picture is the game's (embed-first-visible.png)",
            watch.looks(), events.size(), seen.size(), first);

        // The save came in and went back: RetroArch wrote what it loaded; a backup was made first.
        log = text_of(paths.host_log());
        require(log.find("session ended (1, problem 0), committed=1") != std::string::npos, "the session did not end clean (see host.log)");
        require(log.find("] audio: volume ") != std::string::npos && log.find("%, muted yes") != std::string::npos, "--mute did not mute the game (see host.log)");
        if (commands)
            require(log.find("SAVE_FILES before WM_CLOSE: status received") != std::string::npos,
                    "no command reply before shutdown");
        // RetroArch used the working copy the session prepared (so it loaded save A from it).
        {
            const std::string tag = "] working copy ";
            const size_t at = log.find(tag);
            require(at != std::string::npos, "host.log names no working copy");
            std::string working = log.substr(at + tag.size(), log.find('\n', at) - at - tag.size());
            if (!working.empty() && working.back() == '\r') working.pop_back();
            const std::string ra_log = text_of(paths.logs() / "pokered-1-retroarch.log");
            require(ra_log.find("Redirecting save file to \"" + working + "\"") != std::string::npos,
                    "RetroArch did not use the working copy " + working);
            say("  RetroArch's save file was the session's working copy (%s)", fs::path(working).filename().string().c_str());
        }
        app::SaveLibrary after(paths);
        after.load(&err);
        require(read_file(after.canonical_path(m_red)) == save_a, "save A is not what it was: the game did not load it, or it came back changed");
        require(!after.list_backups(m_red).empty(), "no backup of save A was made before the game started");
        no_locks_left();
        require(!fs::exists(o.data / "appdata" / "RetroArch"), "RetroArch wrote to APPDATA");
        require(listing(o.runtime) == runtime_before, "something in the game runtime folder changed");
        require(listing(o.roms) == roms_before, "something in the ROMs folder changed");
        for (const char* top : {"retroarch", "RetroArch"}) require(!fs::exists(paths.root / top), std::string("a ") + top + " folder appeared in the data folder");
        say("  saves: save A loaded and came back unchanged, backed up before; nothing in APPDATA, the runtime or the ROMs changed");

        // A start held for 3.5 s (RetroArch's threads stopped) shows Booting… and still hands over.
        profile_with_save_a();
        w = start(play);
        DWORD held = retroarch_pid(15);
        require(held != 0, "RetroArch did not start");
        suspend_process(held, true);
        log = wait_log("Booting\xE2\x80\xA6 shown", 10);
        Sleep(600);
        require(capture(w, "embed-booting"), "the Booting picture is empty");
        Sleep(800);
        suspend_process(held, false);
        log = wait_log("game window shown", 20);
        require(log.find("Booting\xE2\x80\xA6 shown") < log.find("game window shown"), "Booting… was not shown before the game");
        close_normally(w, 40);
        log = text_of(paths.host_log());
        require(log.find("session ended (1, problem 0), committed=1") != std::string::npos, "the held start did not end clean");
        say("  slow start: a start held for 3.5 s showed Booting… on the drawn screen (embed-booting.png), then the game");

        // Turn off while it starts: ends at once, nothing stored, nothing set aside. The ROMs folder
        // is read first (about 3 s on a fresh profile), so the turn-off comes well after the start.
        profile_with_save_a();
        w = start(play + L" --turn-off-at 6");
        held = retroarch_pid(15);
        require(held != 0, "RetroArch did not start");
        suspend_process(held, true);
        log = wait_log("session ended", 15);
        require(log.find("turned off while starting") != std::string::npos && log.find("session ended (1, problem 0), committed=0") != std::string::npos,
                "Turn off while starting did not end the session cleanly");
        for (int i = 0; i < 100 && retroarch_pid(0) != 0; i++) Sleep(50);
        require(retroarch_pid(0) == 0, "RetroArch is still running after Turn off");
        close_normally(w, 30);
        no_locks_left();
        say("  Turn off while starting: ended at once, RetroArch gone, nothing stored or set aside");

        // A RetroArch that ends by itself: the handheld powers off, the copy is set aside, a dialog says so.
        profile_with_save_a();
        w = start(play);
        wait_log("game window shown", 30);
        const DWORD victim = retroarch_pid(1);
        require(victim != 0, "no RetroArch is running");
        const HANDLE vh = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, victim);
        require(vh != NULL, "cannot end RetroArch");
        TerminateProcess(vh, 3);
        WaitForSingleObject(vh, 5000);
        CloseHandle(vh);
        log = wait_log("session ended (4", 10);
        Sleep(1500);
        require(capture(w, "embed-crash"), "the crash picture is empty");
        close_normally(w, 30);
        std::error_code ec;
        require(fs::exists(paths.quarantine()) && !fs::is_empty(paths.quarantine(), ec), "the working copy was not set aside");
        app::SaveLibrary crashed(paths);
        crashed.load(&err);
        require(read_file(crashed.canonical_path(m_red)) == save_a, "save A changed after the crash");
        say("  crash: RetroArch ended by itself, the session ended as a crash, the working copy set aside, save A untouched "
            "(embed-crash.png)");

        if (commands) {
            profile_with_save_a();
            w = start(play);
            wait_log("game window shown", 30);
            const DWORD stalled = retroarch_pid(1);
            require(stalled != 0, "no game to pause");
            suspend_process(stalled, true);
            log = wait_log("session ended (4", 25);
            require(retroarch_pid(1) == 0, "silent game left running");
            close_normally(w, 30);
            app::SaveLibrary hung(paths);
            hung.load(&err);
            require(!hung.list_quarantined("pokered").empty(), "silent game's save was not set aside");
            require(read_file(hung.canonical_path(m_red)) == save_a, "save A changed after silence");
            say("  commands: save flushed before close, silent game stopped and save set aside");
        } else say("  commands skipped: no verified firewall rule");

        say("PASS window embed: %s; no RetroArch window could be seen before the hand-over or outside the drawn screen; only the app "
            "and its owned game window shown, one taskbar button; save A loaded and came back with a backup; nothing written outside "
            "the data folder; Booting… on a slow start; Turn off while starting; a crash set the copy aside",
            compared ? ("the start matches the reference app at " + std::to_string(compared) + " moments").c_str()
                     : "the start pictured at 0.1 s steps");
    }

    // ---------------------------------------------------------------- n64: Stadium in the game runtime

    // The one RetroArch window that can be seen, after checking that only the app and its game
    // window are shown and that only the app could have a taskbar button.
    HWND only_game_window(HWND app, DWORD ra) {
        struct All {
            std::vector<WinState> v;
        } all;
        EnumDesktopWindows(
            m_desk,
            [](HWND h, LPARAM p) -> BOOL {
                const WinState s = state_of(h);
                if (s.visible) ((All*)p)->v.push_back(s);
                return TRUE;
            },
            (LPARAM)&all);
        HWND game = NULL;
        int taskbar = 0;
        for (const WinState& s : all.v) {
            require(s.pid == m_pid || s.pid == ra, "a window of another program is visible: " + describe(s));
            const bool button = (s.ex & WS_EX_APPWINDOW) || (!s.owner && !(s.ex & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)));
            if (button) {
                taskbar++;
                require(s.w == app, "a window other than Poke Vault's could have a taskbar button");
            }
            if (s.pid == ra && s.alpha > 0) {
                require(!game, "RetroArch shows more than one window");
                game = s.w;
                require(s.owner == app && (s.ex & WS_EX_TOOLWINDOW) && !(s.ex & WS_EX_APPWINDOW), "the game window is not owned by the app");
                require(!(s.style & (WS_CAPTION | WS_THICKFRAME | WS_SYSMENU)), "the game window has a border");
            }
        }
        require(taskbar == 1, std::to_string(taskbar) + " windows could have a taskbar button");
        return game;
    }

    // A picture of the game window that shows the game (not one colour), saved as `name`.
    std::vector<uint8_t> game_picture(HWND game, const std::string& name) {
        std::vector<uint8_t> px;
        int pw = 0, ph = 0;
        require(window_picture(game, &px, &pw, &ph), "no picture of the game window");
        pictures::write_png_bgra(o.out / (name + ".png"), px.data(), (uint32_t)pw, (uint32_t)ph, (uint32_t)pw * 4);
        return px;
    }

    // host.log once it holds `what` after its first `mark` bytes, within `seconds`.
    std::string wait_log_after(size_t mark, const std::string& what, int seconds) {
        const auto at = Clock::now();
        for (;;) {
            const std::string t = text_of(paths.host_log());
            if (t.size() > mark && t.find(what, mark) != std::string::npos) return t.substr(mark);
            require_app_running();
            require(seconds_since(at) < seconds, "host.log does not say \"" + what + "\" after " + std::to_string(seconds) + " s");
            Sleep(250);
        }
    }
    size_t log_size() { return text_of(paths.host_log()).size(); }

    // The app ended while it stored the saves of a Stadium session in the game runtime: its first
    // session, so Stadium's own save is new, with Red's cartridge changed (save B put in its staged
    // copy while the game runs, as a Lab change would leave it). While the closing app stores them,
    // Red's file is held open without allowing it to be replaced, and the app is ended right after
    // Stadium's own save was replaced. RetroArch must end with it, and the next start must finish
    // the storing with Stadium's save in the library's form (128 KiB) and Red's as save B.
    void n64_interrupt() {
        m_own_appdata = true;
        profile_with_save_a();
        std::string err;
        app::SaveLibrary reader(paths);
        reader.load(&err);
        const std::vector<uint8_t> save_b = read_file(o.save_b);
        require(save_b.size() == 32768 && app::gen1::check(save_b) == app::gen1::Check::Ok, "--save-b is no whole Gen 1 save");
        const fs::path red_file = reader.canonical_path(m_red);
        const std::vector<uint8_t> red_before = read_file(red_file);
        const HWND w = start(L" --play pokestadium --pak " + wide(m_red) + L" --mute --test-pads");
        wait_log("game window shown", 60);
        // Past the title and Game Pak Check into the menu, where Stadium writes its own save first.
        {
            uint16_t cmd = 0, padp = 0;
            test_ports("pokestadium-1", &cmd, &padp);
            platform::RetroArchCommands ch;
            require(ch.attach(cmd, padp, session_cfg_file("pokestadium-1")), "cannot reach the test channel");
            const HWND game = only_game_window(w, retroarch_pid(1));
            require(game != NULL, "no game window");
            auto press = [&](int id) {
                for (int f = 0; f < 10; f++, Sleep(16)) ch.button(id, true);
                for (int f = 0; f < 3; f++, Sleep(5)) ch.button(id, false);
            };
            // A press that must bring a new screen: again until most of the picture changed.
            auto to_next_screen = [&](int id, const char* what) {
                const auto before = game_picture(game, "n64-interrupt-step");
                for (int i = 0; i < 4; i++) {
                    press(id);
                    for (int k = 0; k < 12; k++) {
                        Sleep(500);
                        if (differing(before, game_picture(game, "n64-interrupt-step"), 8) > before.size() / 4 * 2 / 5) return;
                    }
                }
                throw Failure(std::string("Stadium did not leave ") + what + " (n64-interrupt-step.png)");
            };
            bool standing = false;
            for (int i = 0; i < 15 && !standing; i++) {
                press(3);
                Sleep(2500);
                const auto a1 = game_picture(game, "n64-interrupt-title");
                Sleep(700);
                const auto a2 = game_picture(game, "n64-interrupt-title");
                standing = platform::is_first_frame((const uint32_t*)a2.data(), a2.size() / 4) && differing(a1, a2, 8) < a1.size() / 4 / 50;
            }
            require(standing, "Stadium's title never stood still");
            to_next_screen(3, "the title");
            Sleep(4000);
            game_picture(game, "n64-interrupt-pak-check");
            to_next_screen(0, "Game Pak Check");
            Sleep(4000);
            game_picture(game, "n64-interrupt-menu");
            to_next_screen(0, "the menu"); // Pokémon Stadium: the map
            Sleep(8000);
            game_picture(game, "n64-interrupt-map");
        }
        // Stadium's own save (read from library.json: loading a library here would take the running
        // session's locks for stale ones); its file exists only after a session stored it.
        const std::string own_id = "pokestadium";
        const fs::path files[2] = {paths.gamedata(own_id) / "pokestadium.sav", red_file};
        require(!fs::exists(files[0]), "Stadium has a save already: this needs its first session");
        const fs::path sdir = paths.sessions() / "pokestadium-1";
        const fs::path sav = sdir / "stage" / "pokestadium.z64.sav", srm = sdir / "saves" / "pokestadium.srm";
        Sleep(4000); // Stadium's boot, with its own save made
        std::string werr;
        require(platform::write_file_atomic(sav, save_b.data(), save_b.size(), &werr), "cannot change the staged cartridge: " + werr);
        Sleep(1500);
        require(read_file(sav) == save_b, "the core put its own copy back over the staged cartridge while running");
        capture(w, "n64-interrupt-before");
        const uint64_t old_own = file_id(files[0]), old_red = file_id(files[1]);
        // Reading is allowed, replacing and deleting are not.
        const HANDLE hold = CreateFileW(files[1].c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        require(hold != INVALID_HANDLE_VALUE, "cannot open " + files[1].string());
        PostMessageW(w, WM_CLOSE, 0, 0);
        const auto at = Clock::now();
        bool seen = false;
        while (!seen && seconds_since(at) < 40 && WaitForSingleObject(m_process, 0) == WAIT_TIMEOUT) {
            seen = file_id(files[0]) != old_own;
            if (!seen) Sleep(1);
        }
        if (seen) TerminateProcess(m_process, 99);
        WaitForSingleObject(m_process, 10000);
        const double after = seconds_since(at);
        const auto ended_at = Clock::now();
        JOBOBJECT_BASIC_ACCOUNTING_INFORMATION acc = {};
        do {
            QueryInformationJobObject(m_job, JobObjectBasicAccountingInformation, &acc, sizeof acc, NULL);
        } while (acc.ActiveProcesses > 0 && seconds_since(ended_at) < 15 && (Sleep(50), true));
        require(acc.ActiveProcesses == 0, "RetroArch kept running after its host was ended");
        CloseHandle(hold);
        CloseHandle(m_process);
        m_process = NULL;
        require(seen, "Stadium's own save was never replaced, so the app did not get between the two files (see host.log)");
        require(file_id(files[1]) == old_red && read_file(files[1]) == red_before, "Red's held file changed");
        say("  ended PokeVault.exe %.0f ms after the close message, right after Stadium's save was replaced and while Red's was held",
            after * 1000);
        // Half stored: library.json says so, and the working copies are still there.
        const app::Json j = app::Json::parse(text_of(paths.library()), &err);
        require(err.empty(), "library.json cannot be read: " + err);
        require(j["locks"][own_id]["storing"].as_bool(false) && j["locks"][m_red]["storing"].as_bool(false),
                "library.json does not mark both saves as being stored");
        const std::vector<uint8_t> srm_bytes = read_file(srm);
        require(srm_bytes.size() == app::n64::kSrmSize && read_file(sav) == save_b, "the working copies are not there as stored");
        std::vector<uint8_t> flash;
        app::n64::flash_from_srm(srm_bytes, &flash);
        require(read_file(files[0]) == flash, "Stadium's save was replaced, but not with the session's copy in the library's form");
        // The next start finishes it.
        const HWND again = start(L"");
        wait_log("storing the saves of the last session was interrupted", 30);
        Sleep(2000);
        capture(again, "n64-interrupt-next-start");
        close_normally(again, 30);
        const std::string log = text_of(paths.host_log());
        require(log.find("storing the saves of the last session was interrupted: finished now") != std::string::npos,
                "host.log does not say that the next start finished the storing");
        {
            app::SaveLibrary done(paths);
            done.load(&err);
            require(done.canonical_path(own_id) == files[0], "Stadium's save is not where this check looked for it");
        }
        const std::vector<uint8_t> own = read_file(files[0]);
        require(own.size() == 131072 && own == flash, "Stadium's save is not the session's in the library's form (128 KiB)");
        require(read_file(files[1]) == save_b, "Red's save is not what the session stored");
        require(!fs::exists(srm) && !fs::exists(sav), "a working copy is still there");
        no_locks_left(false);
        say("PASS window n64-interrupt: the app ended between Stadium's save and Red's, RetroArch with it; the next start "
            "finished the storing, Stadium's save as 128 KiB, Red's as changed");
    }

    // Stadium 2 in the game runtime with one cartridge at a time: Red (--save-a), then Gold (--gold;
    // one without a clock block is first played once in Gambatte to get one). Each start is taken past the title to the Game Pak Check on the
    // test pad, pictured, and turned off. The stage has the 32 KiB of RAM alone and no clock file;
    // a look stores nothing; a change put into the staged copy comes back with a good checksum and the
    // library's block byte for byte; a Gold save without a block comes back without one. Every run is
    // muted, achievements off.
    void n64_2() {
        m_own_appdata = true;
        profile_with_save_a();
        std::string err;
        std::vector<uint8_t> gold_sram, gold_block;
        require(app::gen2::split(read_file(o.gold), &gold_sram, &gold_block) && app::gen2::detect(gold_sram) == app::gen2::Layout::GoldSilver,
                "--gold is no Gold save: " + o.gold.string());
        std::string gold_id;
        {
            const auto text = read_file(o.app / "games.json");
            const auto catalog = app::parse_games_json(std::string(text.begin(), text.end()), &err);
            std::vector<app::InstalledGame> installed;
            for (const auto& g : catalog)
                if (g.id == "pokered" || g.id == "pokegold") installed.push_back(app::InstalledGame{g});
            app::SaveLibrary library(paths);
            library.load(&err);
            library.set_installed(installed);
            if (library.import_save("pokegold", o.gold, &gold_id, &err) != app::SaveEdit::Ok) require(false, "cannot import " + o.gold.string() + ": " + err);
            if (library.cartridge_save("pokegold") != gold_id) library.swap("pokegold", gold_id);
        }
        app::SaveLibrary reader(paths);
        reader.load(&err);
        const fs::path red_file = reader.canonical_path(m_red), gold_path = reader.canonical_path(gold_id);
        const std::vector<uint8_t> save_a = read_file(red_file);
        // A Gold save without its clock yet gets one from Gold itself: played once in Gambatte, the
        // library stores it with the block made from Gambatte's clock. Kept as gold_party_clock.sav.
        if (gold_block.empty()) {
            const size_t mark = log_size();
            const HWND w = start(L" --play pokegold --mute");
            wait_log_after(mark, "game window shown", 60);
            Sleep(4000);
            close_normally(w, 60);
            require(app::gen2::split(read_file(gold_path), &gold_sram, &gold_block) && gold_block.size() == app::gen2::kClockBlockSize,
                    "Gold's save got no clock block from a session");
            fs::copy_file(gold_path, o.out / "gold_party_clock.sav", fs::copy_options::overwrite_existing);
            say("  Gold played once in Gambatte: its save now has a clock block (%s)", (o.out / "gold_party_clock.sav").string().c_str());
        }
        const std::vector<uint8_t> gold_file = read_file(gold_path);
        require(gold_file.size() == gold_sram.size() + gold_block.size(), "the library did not keep the Gold save with its block");
        const std::string runtime_before = listing(o.runtime), roms_before = listing(o.roms);
        const fs::path sdir = paths.sessions() / "pokestadium2-1", stage = sdir / "stage";
        const fs::path content = stage / "pokestadium2.z64", gb = stage / "pokestadium2.z64.gb", sav = stage / "pokestadium2.z64.sav";

        // One start with `save_id` in the Transfer Pak: to the Game Pak Check and its picture `name`,
        // `during` while the game runs, then turned off. Returns host.log from this start on.
        auto session = [&](const std::string& save_id, const std::string& name,
                           const std::function<void(HWND, platform::RetroArchCommands&)>& during) {
            const size_t mark = log_size();
            const HWND w = start(L" --play pokestadium2 --pak " + wide(save_id) + L" --mute --test-pads");
            wait_log_after(mark, "game window shown", 60);
            const DWORD ra = retroarch_pid(1);
            require(ra != 0, "no RetroArch is running");
            const std::string cfg = text_of(sdir / "retroarch.cfg"), co = text_of(sdir / "config" / "core-options.cfg");
            require(cfg.find("video_driver = \"vulkan\"") != std::string::npos && cfg.find("audio_mute_enable = \"true\"") != std::string::npos &&
                        cfg.find("cheevos_enable = \"false\"") != std::string::npos,
                    "the run is not Vulkan, muted, achievements off");
            require(co.find("mupen64plus-pak1 = \"transfer\"") != std::string::npos && co.find("mupen64plus-pak2 = \"none\"") != std::string::npos,
                    "controller 1 has no Transfer Pak");
            require(fs::is_regular_file(content) && fs::is_regular_file(gb) && fs::is_regular_file(sav), "the stage is incomplete");
            require(fs::hard_link_count(content) >= 2 && fs::hard_link_count(gb) >= 2 && fs::hard_link_count(sav) == 1,
                    "the staged ROMs are not hard links or the save is not a copy");
            std::error_code ec;
            for (auto it = fs::recursive_directory_iterator(sdir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
                require(it->path().extension() != ".rtc", "a clock file is in the session: " + it->path().string());
            Sleep(1500);
            const HWND game = only_game_window(w, ra);
            require(game != NULL, "no game window is visible");
            uint16_t cmd = 0, padp = 0;
            test_ports("pokestadium2-1", &cmd, &padp);
            platform::RetroArchCommands ch;
            require(ch.attach(cmd, padp, session_cfg_file("pokestadium2-1")), "cannot reach the test channel");
            auto press = [&](int id) {
                for (int f = 0; f < 10; f++, Sleep(16)) ch.button(id, true);
                for (int f = 0; f < 3; f++, Sleep(5)) ch.button(id, false);
            };
            // Start past the intro and the title: Stadium 2 stops at the Game Pak Check, which waits for A
            // (its picture keeps moving, so no still picture is waited for).
            for (int i = 0; i < 8; i++) {
                press(3);
                Sleep(2500);
            }
            const auto shown = game_picture(game, name);
            require(platform::is_first_frame((const uint32_t*)shown.data(), shown.size() / 4), "the game window shows no picture (" + name + ".png)");
            during(w, ch);
            close_normally(w, 60);
            const std::string t = text_of(paths.host_log()).substr(mark);
            require(t.find("session ended (1, problem 0), committed=1") != std::string::npos, "the session did not end clean (see host.log)");
            return t;
        };

        // 1. Red: shown in the Game Pak Check; boot bytes alone store nothing.
        // The picker offers the saves of all six games for Stadium 2, those of Red, Blue and Yellow for Stadium.
        {
            // The saves of the first generation's games and of the second's whose ROM is in --roms (an
            // accepted dump set's .zip there), as the library has them after a start.
            std::set<std::string> in_roms;
            {
                const auto text = read_file(o.app / "games.json");
                for (const auto& g : app::parse_games_json(std::string(text.begin(), text.end()), &err))
                    for (const auto& a : g.accepted)
                        if (fs::is_regular_file(o.roms / platform::path_from_utf8(a.label + ".zip"))) in_roms.insert(g.id);
            }
            size_t red_saves = 0, gold_saves = 0;
            auto count = [&] {
                app::SaveLibrary counted(paths);
                counted.load(&err);
                red_saves = gold_saves = 0;
                for (const char* g : {"pokered", "pokeblue", "pokeyellow"})
                    if (in_roms.count(g)) red_saves += counted.saves_for_game(g).size();
                for (const char* g : {"pokegold", "pokesilver", "pokecrystal"})
                    if (in_roms.count(g)) gold_saves += counted.saves_for_game(g).size();
            };
            auto offered = [&](const std::wstring& game, const std::string& picture) {
                const size_t mark = log_size();
                const HWND w = start(L" --mute --then-open wait-4,play-" + game + L",wait-2");
                const std::string t = wait_log_after(mark, " save(s) offered", 40);
                Sleep(2500);
                require(capture(w, picture), "the picker picture is empty");
                close_normally(w, 40);
                // "... Transfer Pak: <n> save(s) offered"
                const size_t end = t.find(" save(s) offered");
                const std::string tag = "Transfer Pak: ";
                const size_t at = t.rfind(tag, end);
                unsigned n = 0;
                char rest = 0;
                require(end != std::string::npos && at != std::string::npos &&
                            sscanf(t.substr(at + tag.size(), end - at - tag.size()).c_str(), "%u%c", &n, &rest) == 1,
                        "host.log does not say what the picker offered");
                return (size_t)n;
            };
            const size_t s1 = offered(L"pokestadium", "n64-2-picker-stadium"), s2 = offered(L"pokestadium2", "n64-2-picker");
            count();
            require(in_roms.count("pokegold") && gold_saves > 0, "Gold is not in --roms or the library has no Gold save");
            require(s1 == red_saves, "Stadium's picker offered " + std::to_string(s1) + " saves, not the first generation's " + std::to_string(red_saves));
            require(s2 == red_saves + gold_saves, "Stadium 2's picker offered " + std::to_string(s2) + " saves, not both generations' " +
                                                      std::to_string(red_saves + gold_saves));
            say("  picker: Stadium 2's picker offers the %zu saves of both generations (n64-2-picker.png, one port), Stadium's the %zu of "
                "the first", s2, s1);
        }

        // 1. Red: shown in the Game Pak Check; boot bytes alone store nothing. Stadium 2's own save is FlashRAM:
        // flushed, the core's .srm has nothing but the FlashRAM written (EEPROM, Controller Paks, SRAM as made).
        std::string t = session(m_red, "n64-2-red-pak-check", [&](HWND, platform::RetroArchCommands& ch) {
            const fs::path srm = sdir / "saves" / "pokestadium2.srm";
            ch.request_save_and_status();
            Sleep(1500);
            const std::vector<uint8_t> now_srm = read_file(srm), made = app::n64::srm_from_flash({});
            require(now_srm.size() == app::n64::kSrmSize, "Stadium 2's .srm is " + std::to_string(now_srm.size()) + " bytes");
            require(std::equal(made.begin(), made.begin() + app::n64::kFlashOffset, now_srm.begin()),
                    "Stadium 2 wrote outside the FlashRAM of its .srm: the library would lose it");
            const bool flash = std::any_of(now_srm.begin() + app::n64::kFlashOffset, now_srm.end(), [](uint8_t b) { return b != 0xFF; });
            say("  Stadium 2's .srm after a flush: EEPROM, Controller Paks and SRAM as made; FlashRAM %s", flash ? "written" : "still erased");
            const std::vector<uint8_t> now = read_file(sav);
            require(now.size() == save_a.size() && std::equal(save_a.begin() + 0x20, save_a.end(), now.begin() + 0x20),
                    "Stadium 2 changed more than its boot bytes of Red's save");
            std::string bytes;
            for (size_t i = 0; i < 0x20; i++)
                if (now[i] != save_a[i]) bytes += (bytes.empty() ? "" : ",") + std::to_string(i);
            say("  Red: the staged copy holds save A; Stadium 2 wrote bytes [%s] of 0x00-0x1F", bytes.c_str());
        });
        require(t.find("save '" + m_red + "' unchanged by the session: not stored") != std::string::npos && read_file(red_file) == save_a,
                "save A was stored although nothing was done");
        {
            app::SaveLibrary after(paths);
            after.load(&err);
            const auto own = read_file(after.canonical_path(after.cartridge_save("pokestadium2")));
            const bool written = own.size() == 131072 && std::any_of(own.begin(), own.end(), [](uint8_t b) { return b != 0xFF; });
            say("  Red: Game Pak Check pictured (n64-2-red-pak-check.png); save A unchanged; Stadium 2's own save %s",
                own.empty() ? "not written yet (its FlashRAM still erased)" : written ? "stored as 128 KiB FlashRAM with data" : "stored, erased");
        }

        // 2. Gold with its block, a look: the stage has the 32 KiB alone; nothing is stored.
        t = session(gold_id, "n64-2-gold-pak-check", [&](HWND, platform::RetroArchCommands&) {
            const std::vector<uint8_t> now = read_file(sav);
            require(now.size() == app::gen2::kSramSize, "the staged Gold copy is " + std::to_string(now.size()) + " bytes, not 32 KiB");
            require(std::equal(gold_sram.begin() + 0x20, gold_sram.end(), now.begin() + 0x20), "Stadium 2 changed more than its boot bytes of Gold's save");
            std::string bytes;
            for (size_t i = 0; i < 0x20; i++)
                if (now[i] != gold_sram[i]) bytes += (bytes.empty() ? "" : ",") + std::to_string(i);
            say("  Gold: the staged copy is the 32 KiB of RAM, no clock file; Stadium 2 wrote bytes [%s] of 0x00-0x1F", bytes.c_str());
        });
        require(t.find("save '" + gold_id + "' unchanged by the session: not stored") != std::string::npos && read_file(gold_path) == gold_file,
                "Gold's save changed although nothing was done");
        say("  Gold: Game Pak Check pictured (n64-2-gold-pak-check.png); the save and its block came back byte for byte");

        // 3. Gold changed while it runs (as a Lab change would leave it): the new RAM, the same block.
        std::vector<uint8_t> changed = gold_sram;
        changed[app::gen2::kPlayerName + 9] ^= 0x01; // after the name's terminator
        const uint16_t sum = app::gen2::checksum(changed.data(), app::gen2::Layout::GoldSilver);
        changed[0x2D69] = (uint8_t)sum;
        changed[0x2D6A] = (uint8_t)(sum >> 8);
        require(app::gen2::detect(changed) == app::gen2::Layout::GoldSilver, "the changed Gold save does not check out");
        auto put_change = [&](HWND, platform::RetroArchCommands&) {
            std::string werr;
            require(platform::write_file_atomic(sav, changed.data(), changed.size(), &werr), "cannot change the staged copy: " + werr);
            Sleep(1500);
            require(read_file(sav) == changed, "the core put its own copy back over the staged Gold save");
        };
        session(gold_id, "n64-2-gold-change", put_change);
        {
            const std::vector<uint8_t> stored = read_file(gold_path);
            std::vector<uint8_t> sram, block;
            require(app::gen2::split(stored, &sram, &block) && sram == changed && app::gen2::detect(sram) == app::gen2::Layout::GoldSilver,
                    "Gold's change was not stored as a whole save");
            require(block == gold_block, "Gold's clock block is not byte for byte the one it had");
            say("  Gold: a change came back with a good checksum and its block unchanged (%zu bytes)", stored.size());
        }

        // 4. Gold that never had a clock: it comes back without one.
        {
            std::string werr;
            require(platform::write_file_atomic(gold_path, gold_sram.data(), gold_sram.size(), &werr), "cannot drop the block: " + werr);
        }
        session(gold_id, "n64-2-gold-fresh", put_change);
        require(read_file(gold_path) == changed, "a Gold save without a block did not come back as 32 KiB without one");
        say("  Gold without a block: came back as the 32 KiB alone");

        no_locks_left();
        require(!fs::exists(o.data / "appdata" / "RetroArch"), "RetroArch wrote to APPDATA");
        require(listing(o.runtime) == runtime_before, "something in the game runtime folder changed");
        require(listing(o.roms) == roms_before, "something in the ROMs folder changed");
        say("PASS window n64-2: Stadium 2 in the game runtime with Red and with Gold in the Transfer Pak; the stage holds the 32 KiB "
            "alone, never a clock; looks store nothing; a change returns with a good checksum and the library's block unchanged; "
            "a save without a block returns without one");
    }

    // The windows that can be seen on the check's desktop: the app's, Dolphin's; one taskbar button.
    struct GcWindows {
        HWND tv = NULL, gba = NULL, cover = NULL;
    };
    GcWindows gamecube_windows(HWND app, DWORD dolphin) {
        struct All {
            std::vector<WinState> v;
        } all;
        EnumDesktopWindows(
            m_desk,
            [](HWND h, LPARAM p) -> BOOL {
                const WinState s = state_of(h);
                if (can_be_seen(s)) ((All*)p)->v.push_back(s);
                return TRUE;
            },
            (LPARAM)&all);
        GcWindows out;
        int taskbar = 0;
        for (const WinState& s : all.v) {
            say("  visible window: pid %lu %s", s.pid, describe(s).c_str());
            require(s.pid == m_pid || s.pid == dolphin, "a window of another program is visible: " + describe(s));
            const bool button = (s.ex & WS_EX_APPWINDOW) || (!s.owner && !(s.ex & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)));
            if (button) {
                taskbar++;
                require(s.w == app, "a window other than Poke Vault's could have a taskbar button");
            }
            wchar_t cls[64] = {};
            GetClassNameW(s.w, cls, 64);
            if (s.pid == m_pid && wcscmp(cls, L"PokeVaultGbaCover") == 0) out.cover = s.w;
            if (s.pid != dolphin) continue;
            wchar_t t[128] = {};
            GetWindowTextW(s.w, t, 128);
            require(s.owner == app && (s.ex & WS_EX_TOOLWINDOW) && !(s.style & (WS_CAPTION | WS_THICKFRAME | WS_SYSMENU)),
                    "a Dolphin window is not the app's own, borderless: " + describe(s));
            if (wcsncmp(t, L"GBA2", 4) == 0) out.gba = s.w;
            else {
                require(!out.tv, "Dolphin shows more than one TV window");
                out.tv = s.w;
            }
        }
        require(taskbar == 1, std::to_string(taskbar) + " windows could have a taskbar button");
        return out;
    }

    // A GameCube game in Dolphin (--runtime-dir with Dolphin, --roms with the discs): Colosseum alone,
    // muted, achievements off. Its window opens minimised, is the app's own, borderless, and is only
    // ever seen exactly over the TV; it gives way to a still under the host menu; Turn off by closing
    // the app leaves no process, stores the memory card file Colosseum makes and leaves no lock.
    void gamecube() {
        m_own_appdata = true;
        fresh_profile(true);
        const std::string runtime_before = listing(runtime_dir()), roms_before = listing(o.roms);
        FlashWatch watch(m_desk ? m_desk : (m_desk = CreateDesktopW(L"pokevault-check", NULL, NULL, 0, GENERIC_ALL, NULL)));
        watch.start();
        const std::string registry_before = dolphin_registry();
        HWND w = start(L" --play pokecolosseum --mute --then-open wait-45,menu-1");
        const auto t0 = Clock::now();
        std::string log = wait_log("TV picture shown", 120);
        say("  the TV picture was shown %.1f s after the app started", seconds_since(t0));
        const DWORD dp = dolphin_pid(1);
        require(dp != 0, "no Dolphin is running");
        // The disc by its game ID and hash, whatever its file is called.
        bool told = false;
        for (size_t at = log.find("disc "); at != std::string::npos && !told; at = log.find("disc ", at + 1)) {
            const std::string line = log.substr(at, log.find('\n', at) - at);
            told = line.find(": GC6E01 rev 0, RetroAchievements hash d38a3d49467f2271f8106ba340fc5b56") != std::string::npos;
        }
        require(told, "DolphinTool did not tell the Colosseum disc (GC6E01) and its hash");
        const fs::path user = paths.sessions() / "pokecolosseum-1" / "User";
        // Dolphin writes its config files again as it starts, with CRLF line ends.
        auto ini_text = [](const fs::path& f) {
            std::string t = text_of(f);
            t.erase(std::remove(t.begin(), t.end(), '\r'), t.end());
            return t;
        };
        const std::string ini = ini_text(user / "Config" / "Dolphin.ini"), ra = ini_text(user / "Config" / "RetroAchievements.ini");
        for (const char* kv : {"SIDevice0 = 6\n", "SIDevice1 = 0\n", "CPUThread = False\n", "Muted = True\n", "UsePanicHandlers = False\n",
                               "PermissionAsked = True\n", "SlotA = 8\n"})
            require(ini.find(kv) != std::string::npos, std::string("Dolphin.ini lacks ") + kv);
        require(ra.find("Enabled = False") != std::string::npos && ra.find("ApiToken") == std::string::npos, "achievements are not off");
        require(ini_text(user / "Config" / "Hotkeys.ini") == "[Hotkeys]\nDevice = DInput/0/Keyboard Mouse\nGBA Core/Reset = `F13`\n",
                "Dolphin's hotkeys other than the Game Boy Advance's reset on F13 are bound");
        Sleep(1500);
        GcWindows gw = gamecube_windows(w, dp);
        require(gw.tv != NULL && gw.gba == NULL, "not exactly one TV window");
        const WinState ts = state_of(gw.tv);
        const int tw = ts.r.right - ts.r.left, th = ts.r.bottom - ts.r.top;
        require(std::abs(tw * 3 - th * 4) <= 4, "the TV window is not 4:3");
        POINT origin{0, 0};
        ClientToScreen(w, &origin);
        RECT client{};
        GetClientRect(w, &client);
        require(std::abs(ts.r.left - origin.x + tw / 2 - client.right / 2) <= 2, "the TV window is not on the TV in the middle");
        require(capture(w, "gamecube-live-host"), "the app's picture is empty");
        game_picture(gw.tv, "gamecube-tv");
        say("  the TV window: %dx%d (4:3) owned, borderless, on the TV (gamecube-tv.png)", tw, th);
        // The host menu: the TV window gives way to its still.
        log = wait_log("menu label '", 60);
        Sleep(800);
        require(!can_be_seen(state_of(gw.tv)), "the TV window can still be seen under the host menu");
        require(capture(w, "gamecube-menu"), "the menu picture is empty");
        say("  host menu open: the TV window is hidden, the still drawn in its place (gamecube-menu.png)");
        // Closing the app turns the game off.
        close_normally(w, 60);
        watch.stop();
        const auto seen = watch.seen();
        require(!seen.empty(), "the watch never saw the TV window");
        for (const auto& v : seen)
            if (!EqualRect(&v.s.r, &ts.r) || v.s.owner != w || !(v.s.ex & WS_EX_TOOLWINDOW) || (v.s.style & (WS_CAPTION | WS_THICKFRAME)))
                throw Failure("a Dolphin window could be seen at " + std::to_string(v.t) + " s outside the TV or not as the app's: " +
                              describe(v.s));
        say("  no flash: a Dolphin window could be seen %zu times, always exactly on the TV", seen.size());
        log = text_of(paths.host_log());
        require(log.find("[pokecolosseum-1] session ended (1, problem 0), committed=1") != std::string::npos,
                "the session did not end clean (see host.log)");
        app::SaveLibrary after(paths);
        std::string err;
        after.load(&err);
        const std::string card = after.cartridge_save("pokecolosseum");
        const auto bytes = read_file(after.canonical_path(card));
        // Colosseum makes its save only when a player answers it: a stored file must be Colosseum's.
        require(bytes.empty() || (app::gci_size_ok(bytes.size()) && app::dolphin::gci_game_code(bytes) == "GC6E"),
                "the stored memory card file is not Colosseum's (" + after.canonical_path(card).string() + ")");
        no_locks_left();
        require(listing(runtime_dir()) == runtime_before, "something in the game runtime folder changed");
        require(listing(o.roms) == roms_before, "something in the ROMs folder changed");
        require(dolphin_registry_kept(registry_before, dolphin_registry()),
                "something under HKCU\\Software\\Dolphin Emulator changed beyond Dolphin's empty dolphin-emu key");
        say("  turned off by closing the app: no process left, memory card file in the library: %zu bytes, no lock", bytes.size());
        say("  the registry: nothing under HKCU\\Software\\Dolphin Emulator changed but Dolphin's empty dolphin-emu key");
        say("PASS window gamecube");
    }

    // Pokémon Box with a Game Boy Advance in port 2 (--runtime-dir with Dolphin, --roms with Box, Ruby
    // and the player's BIOS, --save-b a Ruby save to copy), in three starts of the app:
    //   1. Box started from the Game Boy Advance picker's Start (--then-open port2-pokeboxrs): the
    //      Pokémon Center reminder first (its picture), then Start. The session gets the built-in Game
    //      Boy Advance in port 2 with Ruby's ROM in place, the BIOS and a copy of the save named as
    //      Dolphin looks for it; the Game Boy Advance window is the app's own beside the TV with the
    //      app's layer over it, which keeps right-clicks from its menu; a click on the layer gives it
    //      the keys and the app leaves it in front; Shift+F10 and the Menu key open no menu; a GameCube
    //      key pressed there is kept from it; Restart the Game Boy Advance (--then-open gba-restart)
    //      sends Dolphin's reset hotkey, and the TV's pictures before and after are kept. After the app
    //      closes the save is back unchanged and unlocked, and the log names how it was stored.
    //   2. Box alone: the GameCube console without a Game Boy Advance (its picture).
    //   3. No game: a made-up memory card file of Box imported, the Saves tab open on Box (its picture).
    // Muted, achievements off. Keys are pressed for real only with --real-desktop (the user's own
    // desktop, which the run then has to itself); on the check's hidden desktop they are said to be
    // not checked. Box finding the Game Boy Advance is judged by hand from the pictures.
    void gamecube_gba() {
        m_own_appdata = true;
        require(!o.save_b.empty() && fs::is_regular_file(o.save_b), "--save-b: a Ruby save to copy");
        fresh_profile(true);
        std::string err;
        std::string ruby_save;
        app::InstalledGame ruby_game, box_game;
        {
            const auto text = read_file(o.app / "games.json");
            const auto catalog = app::parse_games_json(std::string(text.begin(), text.end()), &err);
            for (const auto& g : catalog) {
                if (g.id == "pokeruby") ruby_game.game = g;
                if (g.id == "pokeboxrs") box_game.game = g;
            }
            app::SaveLibrary library(paths);
            library.load(&err);
            library.set_installed({ruby_game});
            if (library.import_save("pokeruby", o.save_b, &ruby_save, &err) != app::SaveEdit::Ok) require(false, "cannot import " + o.save_b.string() + ": " + err);
            if (library.cartridge_save("pokeruby") != ruby_save) library.swap("pokeruby", ruby_save);
        }
        const auto before = read_file(o.save_b);
        const std::string runtime_before = listing(runtime_dir()), roms_before = listing(o.roms);
        const std::string registry_before = dolphin_registry();
        // Every point is checked and said; the run fails at the end when any failed (one run shows them all).
        std::vector<std::string> failed;
        auto check = [&](bool ok, const std::string& what) {
            say("  %s %s", ok ? "ok  " : "FAIL", what.c_str());
            if (!ok) failed.push_back(what);
            return ok;
        };
        auto ini_text = [](const fs::path& f) {
            std::string t = text_of(f); // CRLF once Dolphin has written it again
            t.erase(std::remove(t.begin(), t.end(), '\r'), t.end());
            return t;
        };
        auto try_step = [&](const std::string& what, const std::function<void()>& f) {
            try {
                f();
            } catch (const Failure& e) {
                check(false, what + ": " + e.what());
            }
        };
        // The visible windows of a process whose class says they are a menu (Qt's popups, Windows' menus).
        auto menus_of = [&](DWORD pid) {
            struct M {
                DWORD pid;
                int n = 0;
            } m{pid};
            EnumDesktopWindows(
                m_desk,
                [](HWND h, LPARAM p) -> BOOL {
                    auto* m = (M*)p;
                    DWORD wp = 0;
                    GetWindowThreadProcessId(h, &wp);
                    wchar_t c[96] = {};
                    GetClassNameW(h, c, 96);
                    if (wp == m->pid && IsWindowVisible(h) && (wcsstr(c, L"Popup") || wcscmp(c, L"#32768") == 0)) m->n++;
                    return TRUE;
                },
                (LPARAM)&m);
            return m.n;
        };
        auto key = [](WORD vk, bool up) {
            INPUT in = {};
            in.type = INPUT_KEYBOARD;
            in.ki.wVk = vk;
            in.ki.wScan = (WORD)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
            in.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
            return SendInput(1, &in, sizeof in) == 1;
        };

        // --- 1. Box from the picker's Start, with Ruby in port 2.
        size_t mark = log_size();
        HWND w = NULL;
        try_step("Box with Ruby in port 2", [&] {
        w = start(L" --pak " + wide(ruby_save) + L" --mute --then-open port2-pokeboxrs,wait-8,pad-1-a,wait-75,gba-restart");
        const auto t0 = Clock::now();
        try_step("the Pokémon Center reminder", [&] {
            wait_log_after(mark, "Pokémon Center reminder shown before pokeboxrs with pokeruby in port 2", 60);
            Sleep(700);
            check(capture(w, "gamecube-center-reminder"), "the Pokémon Center reminder is drawn (gamecube-center-reminder.png)");
            wait_log_after(mark, "Pokémon Center reminder answered: Start", 30);
            check(true, "the reminder's Start (a controller's A) starts Box");
        });
        wait_log_after(mark, "Game Boy Advance screen shown", 120);
        say("  the Game Boy Advance screen was shown %.1f s after the app started", seconds_since(t0));
        const DWORD dp = dolphin_pid(1);
        require(dp != 0, "no Dolphin is running");
        const fs::path user = paths.sessions() / "pokeboxrs-1" / "User";
        const std::string ini = ini_text(user / "Config" / "Dolphin.ini");
        check(ini.find("SIDevice1 = 13\n") != std::string::npos && ini.find("= 5\n") == std::string::npos,
              "port 2 is the built-in Game Boy Advance (13), never the one that listens (5)");
        check(ini.find("Rom2 = ") != std::string::npos && ini.find("Ruby Version") != std::string::npos, "Ruby's ROM is in port 2, in place");
        check(read_file(user / "GBA" / "gba_bios.bin").size() == 16384, "the BIOS is in the session");
        const fs::path sav = user / "GBA" / "Saves" / "Pokemon - Ruby Version (USA, Europe) (Rev 2)-2.sav";
        check(fs::is_regular_file(sav) && fs::file_size(sav) == 131072, "the save copy is " + sav.filename().string() + " (128 KiB)");
        check(ini_text(user / "Config" / "RetroAchievements.ini").find("Enabled = False") != std::string::npos, "achievements are off");
        check(ini_text(user / "Config" / "Hotkeys.ini").find("GBA Core/Reset = `F13`") != std::string::npos,
              "Dolphin's Game Boy Advance reset hotkey is bound to F13, and nothing else");
        Sleep(2000);
        // The windows that can be seen: the app's, Dolphin's TV and Game Boy Advance, the app's layer.
        struct All {
            std::vector<WinState> v;
        } all;
        EnumDesktopWindows(
            m_desk,
            [](HWND h, LPARAM p) -> BOOL {
                const WinState s = state_of(h);
                if (can_be_seen(s)) ((All*)p)->v.push_back(s);
                return TRUE;
            },
            (LPARAM)&all);
        HWND tv = NULL, gba = NULL, cover = NULL;
        int taskbar = 0;
        bool others = false;
        for (const WinState& s : all.v) {
            if (!o.real_desktop || s.pid == m_pid || s.pid == dp) say("  visible window: pid %lu %s", s.pid, describe(s).c_str());
            wchar_t t[128] = {}, cls[64] = {};
            GetWindowTextW(s.w, t, 128);
            GetClassNameW(s.w, cls, 64);
            if (s.pid != m_pid && s.pid != dp) others = true;
            if ((s.pid == m_pid || s.pid == dp) && ((s.ex & WS_EX_APPWINDOW) || (!s.owner && !(s.ex & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)))))
                taskbar++;
            if (s.pid == m_pid && wcscmp(cls, L"PokeVaultGbaCover") == 0) cover = s.w;
            if (s.pid == dp) (wcsncmp(t, L"GBA2", 4) == 0 ? gba : tv) = s.w;
        }
        if (o.real_desktop) say("  (the user's own desktop: other programs' windows are not counted)");
        else check(!others, "no window of another program is visible");
        check(taskbar == 1, "one window of the app and Dolphin could have a taskbar button (" + std::to_string(taskbar) + ")");
        check(tv && gba && cover, "the TV, the Game Boy Advance and the app's layer over it are visible");
        if (tv) {
            const WinState ts = state_of(tv);
            const int tw = ts.r.right - ts.r.left, th = ts.r.bottom - ts.r.top;
            check(ts.owner == w && (ts.ex & WS_EX_TOOLWINDOW) && !(ts.style & (WS_CAPTION | WS_THICKFRAME | WS_SYSMENU)),
                  "the TV window is the app's own, borderless");
            check(std::abs(tw * 3 - th * 4) <= 4, "the TV window is 4:3 (" + std::to_string(tw) + "x" + std::to_string(th) + ")");
            POINT origin{0, 0};
            ClientToScreen(w, &origin);
            RECT client{};
            GetClientRect(w, &client);
            check(std::abs(ts.r.left - origin.x + tw / 2 - client.right / 2) <= 2, "the TV window is on the TV in the middle");
            game_picture(tv, "gamecube-gba-tv");
        }
        check(capture(w, "gamecube-console-gba"), "the GameCube console with the Game Boy Advance in port 2 (gamecube-console-gba.png)");
        if (gba) {
            const WinState gs = state_of(gba);
            const int gwid = gs.r.right - gs.r.left, ghgt = gs.r.bottom - gs.r.top;
            check(gs.owner == w && (gs.ex & WS_EX_TOOLWINDOW) && !(gs.style & (WS_CAPTION | WS_THICKFRAME | WS_SYSMENU)),
                  "the Game Boy Advance window is the app's own, borderless");
            check(gwid * 2 == ghgt * 3, "the Game Boy Advance window is 3:2 (" + std::to_string(gwid) + "x" + std::to_string(ghgt) + ")");
            if (tv) {
                RECT tvr = state_of(tv).r, both{};
                check(!IntersectRect(&both, &tvr, &gs.r), "the Game Boy Advance screen is beside the TV, not over it");
            }
            game_picture(gba, "gamecube-gba-screen");
            if (cover) {
                const WinState cs = state_of(cover);
                check(EqualRect(&gs.r, &cs.r) && cs.owner == gba && (cs.ex & WS_EX_NOACTIVATE), "the app's layer covers the Game Boy Advance exactly");
                // A right-click on it: the layer takes it, no menu of Dolphin's opens.
                const LPARAM at = MAKELPARAM(gwid / 2, ghgt / 2);
                SendMessageW(cover, WM_RBUTTONDOWN, MK_RBUTTON, at);
                SendMessageW(cover, WM_RBUTTONUP, 0, at);
                Sleep(800);
                check(text_of(paths.host_log()).find("kept from its menu") != std::string::npos && menus_of(dp) == 0,
                      "a right-click on the Game Boy Advance screen is kept from Dolphin's menu");
                // The app in front first (as after a click on it), then a left click on the layer: the
                // Game Boy Advance gets the keys and keeps them.
                if (o.real_desktop) {
                    keybd_event(VK_MENU, 0, 0, 0), keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0); // lets this check hand the foreground over
                    SetForegroundWindow(w);
                    Sleep(800);
                    say("  in front before the click: %s", GetForegroundWindow() == w ? "the app" : GetForegroundWindow() == gba ? "the Game Boy Advance" : "another window");
                }
                SendMessageW(cover, WM_LBUTTONDOWN, MK_LBUTTON, at);
                SendMessageW(cover, WM_LBUTTONUP, 0, at);
                Sleep(1500);
                check(log_size() > mark && text_of(paths.host_log()).find("Game Boy Advance screen clicked: the keys go to it", mark) != std::string::npos,
                      "a click on the Game Boy Advance screen gives that game the keys (host.log)");
                const HWND front = GetForegroundWindow();
                if (o.real_desktop)
                    check(front == gba, "1.5 s after the click the Game Boy Advance window is still in front (the app did not take it back)");
                else
                    say("  the hidden desktop has no foreground to look at: who stays in front after the click is not checked here");
            }
            // Keys are pressed only while the Game Boy Advance window is in front (never into another program).
            auto gba_front = [&] { return GetForegroundWindow() == gba; };
            if (o.real_desktop && gba_front()) {
                // Shift+F10 and the Menu key, pressed for real with the Game Boy Advance in front.
                int after_f10 = -1, after_apps = -1;
                if (gba_front()) {
                    key(VK_SHIFT, false), key(VK_F10, false), Sleep(60), key(VK_F10, true), key(VK_SHIFT, true);
                    Sleep(900);
                    after_f10 = menus_of(dp);
                    if (after_f10) key(VK_ESCAPE, false), key(VK_ESCAPE, true), Sleep(300);
                }
                if (gba_front()) {
                    key(VK_APPS, false), Sleep(60), key(VK_APPS, true);
                    Sleep(900);
                    after_apps = menus_of(dp);
                    if (after_apps) key(VK_ESCAPE, false), key(VK_ESCAPE, true), Sleep(300);
                }
                check(after_f10 == 0, "Shift+F10 with the Game Boy Advance in front opens no menu (" + std::to_string(after_f10) + ")");
                check(after_apps == 0, "the Menu key with the Game Boy Advance in front opens no menu (" + std::to_string(after_apps) + ")");
                check(text_of(paths.host_log()).find("Shift+F10 or the Menu key kept from the Game Boy Advance window's menu", mark) != std::string::npos,
                      "host.log: the app's keyboard hook kept them");
                // A GameCube pad key (C, the pad's X button) with the Game Boy Advance in front: kept from it.
                if (gba_front()) {
                    key('C', false), Sleep(60), key('C', true);
                    Sleep(700);
                    check(text_of(paths.host_log()).find("a key of one pad kept from the other window", mark) != std::string::npos,
                          "a GameCube pad key pressed with the Game Boy Advance in front is kept from it (host.log)");
                } else {
                    say("  NOT CHECKED: the GameCube pad key (the Game Boy Advance window was no longer in front)");
                }
            } else {
                say("  NOT CHECKED: Shift+F10, the Menu key and the pads' keys need real key presses (--real-desktop)");
            }
        }
        // Restart the Game Boy Advance, from the list (as the menu item does), with Box at its prompt.
        std::vector<uint8_t> tv_before;
        try_step("Restart the Game Boy Advance", [&] {
            // The TV's picture every 3 s until the list restarts it: the last one is "before".
            for (const auto t1 = Clock::now(); text_of(paths.host_log()).find(": Restart the Game Boy Advance", mark) == std::string::npos;) {
                require_app_running();
                require(seconds_since(t1) < 150, "the Game Boy Advance was not restarted within 150 s");
                if (tv) tv_before = game_picture(tv, "gamecube-gba-tv-before-restart");
                if (gba) game_picture(gba, "gamecube-gba-screen-before-restart");
                Sleep(3000);
            }
            // Dolphin takes its reset hotkey only from the window in front. This desktop nobody sees has no
            // window in front, so there the app logs that it could not bring the Game Boy Advance forward and
            // sends no key (as it must); the key itself is judged only with --real-desktop.
            std::string l;
            size_t at = std::string::npos;
            for (const auto t2 = Clock::now(); at == std::string::npos;) {
                require(seconds_since(t2) < 15, "host.log says nothing of the Game Boy Advance restart within 15 s");
                Sleep(200);
                l = text_of(paths.host_log());
                at = l.find("Game Boy Advance restart: its reset key sent", mark);
                if (at == std::string::npos) at = l.find("Game Boy Advance not restarted: ", mark);
            }
            say("  %s", l.substr(at, l.find('\n', at) - at).c_str());
            const bool sent = l.compare(at, 44, "Game Boy Advance restart: its reset key sent") == 0 &&
                              l.find("window in front: yes, keys sent: 2", at) != std::string::npos;
            if (o.real_desktop) check(sent, "the reset key went to the Game Boy Advance window in front (press and release)");
            else {
                check(sent || l.compare(at, 76, "Game Boy Advance not restarted: its window could not be brought to the front") == 0,
                      "on the hidden desktop the restart was asked for and only the window in front was missing (host.log)");
                say("  NOT CHECKED: the reset key on the hidden desktop (%s; --real-desktop presses it)", sent ? "it says sent" : "no window in front there");
            }
            if (gba) {
                Sleep(1500);
                game_picture(gba, "gamecube-gba-screen-1s-after-restart");
            }
            size_t changed = 0;
            for (int i = 1; i <= 3 && tv; i++) {
                Sleep(6000);
                const auto px = game_picture(tv, "gamecube-gba-tv-after-restart-" + std::to_string(i));
                size_t differ = 0;
                for (size_t b = 0; b + 3 < px.size() && b + 3 < tv_before.size(); b += 4) differ += memcmp(&px[b], &tv_before[b], 3) != 0;
                say("  the TV %d s after the restart: %zu of %zu pixels differ from before", i * 6, differ, px.size() / 4);
                changed = std::max(changed, differ);
            }
            if (gba) game_picture(gba, "gamecube-gba-screen-after-restart");
            say("  Box finding the Game Boy Advance: see gamecube-gba-tv-before-restart.png and gamecube-gba-tv-after-restart-*.png");
        });
        close_normally(w, 60);
        w = NULL;
        });
        if (w) {
            say("  the app is closed after the failure");
            try_step("closing the app", [&] { close_normally(w, 60); });
        }
        {
        const std::string log = text_of(paths.host_log());
        check(log.find("[pokeboxrs-1] session ended (1, problem 0), committed=1") != std::string::npos, "the session ended clean and stored");
        check(log.find("save '" + ruby_save + "' unchanged by the session") != std::string::npos ||
                  log.find("save '" + ruby_save + "' changed by the session: stored") != std::string::npos,
              "host.log says whether Ruby's save changed and was stored");
        {
            app::SaveLibrary after(paths);
            after.load(&err);
            const auto back = read_file(after.canonical_path(ruby_save));
            std::vector<uint8_t> a, b, fa, fb;
            check(app::gen3::split(back, &a, &fa) && app::gen3::split(before, &b, &fb) && a == b, "Ruby's save is back unchanged");
            const std::string card = after.cartridge_save("pokeboxrs");
            const auto bytes = read_file(after.canonical_path(card));
            say("  Box's memory card file in the library: %s", bytes.empty() ? "none (Box made no save without a player)" :
                (std::to_string(bytes.size()) + " bytes, game code " + app::dolphin::gci_game_code(bytes)).c_str());
            if (!bytes.empty()) check(app::gci_size_ok(bytes.size()) && app::dolphin::gci_game_code(bytes).substr(0, 3) == "GPX", "the stored memory card file is Box's");
        }
        }

        // --- 2. Box alone: the console without a Game Boy Advance.
        try_step("Box alone", [&] {
            mark = log_size();
            HWND w2 = start(L" --play pokeboxrs --mute");
            wait_log_after(mark, "TV picture shown", 120);
            Sleep(2500);
            check(capture(w2, "gamecube-console-alone"), "the GameCube console alone (gamecube-console-alone.png)");
            close_normally(w2, 60);
        });

        // --- 3. The Saves tab with Box's memory card file (made-up bytes, imported as a player would).
        try_step("the Saves tab", [&] {
            std::vector<uint8_t> gci(64 + 3 * 0x2000, 0);
            const std::string head = "GPXP01";
            std::copy(head.begin(), head.end(), gci.begin());
            const std::string name = "pokemon_rs_memory_box";
            std::copy(name.begin(), name.end(), gci.begin() + 8);
            const uint32_t secs = 845000000, comment = 0;
            for (int i = 0; i < 4; i++) {
                gci[0x28 + i] = (uint8_t)(secs >> (24 - 8 * i));
                gci[0x3C + i] = (uint8_t)(comment >> (24 - 8 * i));
            }
            gci[0x39] = 3;
            const std::string c1 = "Pokemon Box", c2 = "Check run file";
            std::copy(c1.begin(), c1.end(), gci.begin() + 64);
            std::copy(c2.begin(), c2.end(), gci.begin() + 64 + 32);
            const fs::path file = o.out / "made-up-box.gci";
            std::string werr;
            require(platform::write_file_atomic(file, gci.data(), gci.size(), &werr), "cannot write the made-up file: " + werr);
            {
                app::SaveLibrary library(paths);
                library.load(&err);
                box_game.disc_id = "GPXP01";
                library.set_installed({ruby_game, box_game});
                const app::SaveEdit r = library.import_own_save("pokeboxrs", file, app::dolphin::save_disc_ids(box_game), &err);
                check(r == app::SaveEdit::Ok, "the made-up memory card file is imported into Box (" + err + ")");
            }
            mark = log_size();
            HWND w3 = start(L" --mute --then-open saves-pokeboxrs");
            wait_log_after(mark, "--then-open saves-pokeboxrs: open", 60);
            Sleep(1500);
            check(capture(w3, "gamecube-saves-tab"), "the Saves tab with Box's memory card file (gamecube-saves-tab.png)");
            close_normally(w3, 60);
        });

        try {
            no_locks_left();
            check(true, "no lock and no session folder left");
        } catch (const Failure& f) {
            check(false, std::string("locks or session folders: ") + f.what());
        }
        check(!fs::exists(o.data / "appdata" / "Dolphin Emulator"), "nothing was written to APPDATA's Dolphin Emulator");
        check(dolphin_registry_kept(registry_before, dolphin_registry()),
              "nothing under HKCU\\Software\\Dolphin Emulator changed but Dolphin's empty dolphin-emu key");
        check(listing(runtime_dir()) == runtime_before, "nothing in the game runtime folder changed");
        check(listing(o.roms) == roms_before, "nothing in the ROMs folder changed");
        require(failed.empty(), std::to_string(failed.size()) + " point(s) failed, see above");
        say("PASS window gamecube-gba");
    }

    // Stadium in the game runtime (Mupen64Plus-Next on Vulkan) with Red's save in the Transfer Pak:
    // the gate (an owned window with the game's picture, following the app, a still under the menu),
    // the stage (hard links into the ROM cache, the cartridge's copy), what is stored, No thanks,
    // Booting…, a crash, and the picker's one port.
    void n64() {
        m_own_appdata = true;
        profile_with_save_a();
        app::SaveLibrary reader(paths);
        std::string err;
        reader.load(&err);
        const std::vector<uint8_t> save_a = read_file(reader.canonical_path(m_red));
        require(save_a.size() == 32768, "save A is not 32 KiB");
        const std::string runtime_before = listing(o.runtime), roms_before = listing(o.roms);
        const std::wstring play = L" --play pokestadium --pak " + wide(m_red) + L" --mute --test-pads";

        // 1. The gate, watched from the first moment.
        FlashWatch watch(m_desk ? m_desk : (m_desk = CreateDesktopW(L"pokevault-check", NULL, NULL, 0, GENERIC_ALL, NULL)));
        watch.start();
        HWND w = start(play);
        const auto t0 = Clock::now();
        std::string log = wait_log("game window shown", 60);
        say("  the game window was shown %.1f s after the app started", seconds_since(t0));
        const DWORD ra = retroarch_pid(1);
        require(ra != 0, "no RetroArch is running");
        const fs::path sdir = paths.sessions() / "pokestadium-1";
        const std::string cfg = text_of(sdir / "retroarch.cfg"), co = text_of(sdir / "config" / "core-options.cfg");
        require(cfg.find("video_driver = \"vulkan\"") != std::string::npos, "the session does not use Vulkan");
        require(cfg.find("audio_mute_enable = \"true\"") != std::string::npos && cfg.find("cheevos_enable = \"false\"") != std::string::npos,
                "the run is not muted with achievements off");
        for (const char* kv : {"mupen64plus-rdp-plugin = \"parallel\"", "mupen64plus-rsp-plugin = \"parallel\"",
                               "mupen64plus-cpucore = \"dynamic_recompiler\"", "mupen64plus-pak1 = \"transfer\"",
                               "mupen64plus-pak2 = \"none\"", "mupen64plus-pak3 = \"none\"", "mupen64plus-pak4 = \"none\""})
            require(co.find(kv) != std::string::npos, std::string("core option missing: ") + kv);
        // The stage: ROMs as hard links into the cache under the data root, the cartridge's save as a copy.
        const fs::path stage = sdir / "stage";
        const fs::path content = stage / "pokestadium.z64", gb = stage / "pokestadium.z64.gb", sav = stage / "pokestadium.z64.sav";
        require(fs::is_regular_file(content) && fs::is_regular_file(gb) && fs::is_regular_file(sav), "the stage is incomplete");
        require(fs::hard_link_count(content) >= 2 && fs::hard_link_count(gb) >= 2, "the staged ROMs are not hard links");
        require(fs::hard_link_count(sav) == 1, "the cartridge's save is not a copy of its own");
        // The cache holds exactly the two entries this start named in host.log (the data folder is new).
        std::set<std::string> named, cached;
        for (size_t p = log.find("] ROM cache: "); p != std::string::npos; p = log.find("] ROM cache: ", p + 1)) {
            const size_t b = p + 13, e = log.find_first_of(" \r\n", b);
            named.insert(log.substr(b, e - b));
        }
        for (const auto& e : fs::directory_iterator(paths.root / "romcache"))
            if (e.is_regular_file()) cached.insert(e.path().filename().string());
        require(named.size() == 2 && cached == named, std::to_string(cached.size()) + " files in the ROM cache, not the 2 this start named");
        say("  stage: pokestadium.z64 and .z64.gb hard links into %s (2 files), .z64.sav a copy", (paths.root / "romcache").string().c_str());

        Sleep(1500);
        HWND game = only_game_window(w, ra);
        require(game != NULL, "no game window is visible");
        WinState gs = state_of(game);
        const int gw = gs.r.right - gs.r.left, gh = gs.r.bottom - gs.r.top;
        require(std::abs(gw * 3 - gh * 4) <= 4, "the game window is not 4:3");
        require(cfg.find("video_windowed_position_width = \"" + std::to_string(gw) + "\"") != std::string::npos,
                "the game window was not created at the TV screen's size");
        RECT client{};
        GetClientRect(w, &client);
        POINT origin{0, 0};
        ClientToScreen(w, &origin);
        const int cx = gs.r.left - origin.x + gw / 2;
        require(std::abs(cx - client.right / 2) <= 2, "the game window is not on the TV in the middle of the window");
        require(capture(w, "n64-live-host"), "the app's picture is empty");
        const auto p1 = game_picture(game, "n64-gate-picture-1");
        require(platform::is_first_frame((const uint32_t*)p1.data(), p1.size() / 4), "the game window shows no picture of the game");
        Sleep(2000);
        const auto p2 = game_picture(game, "n64-gate-picture-2");
        require(differing(p1, p2, 8) > p1.size() / 4 / 200, "the game window's picture does not move");
        say("  GATE picture: the owned, borderless game window shows Stadium at %dx%d (4:3) on the TV, and it moves "
            "(n64-gate-picture-1/2.png)", gw, gh);
        // The cartridge: the core loaded it beside the ROM and Stadium has already written its boot bytes.
        {
            const std::vector<uint8_t> now = read_file(sav);
            require(now.size() == save_a.size(), "the staged cartridge save changed size");
            require(std::equal(save_a.begin() + 0x20, save_a.end(), now.begin() + 0x20), "Stadium changed more than its boot bytes");
            say("  cartridge: the staged copy holds save A%s", now == save_a ? "" : "; Stadium wrote its boot bytes 0x00-0x1F");
        }

        // Keys and pad: the network test pad (when the firewall rule lets the app open the test channel).
        uint16_t cmd = 0, padp = 0;
        bool pads = text_of(paths.host_log()).find("[pokestadium-1] test channel: command port ") != std::string::npos;
        require(pads || o.no_pad, "no test channel for the game (pass --no-pad where the firewall rule is not set)");
        if (pads) {
            test_ports("pokestadium-1", &cmd, &padp);
            platform::RetroArchCommands ch;
            require(ch.attach(cmd, padp, session_cfg_file("pokestadium-1")), "cannot reach the test channel");
            std::vector<uint8_t> ram;
            const bool reads = ch.read(0x80000000, 16, &ram, 500) || ch.read(0, 16, &ram, 500);
            say("  memory reads on this core: %s", reads ? "answered" : "not answered");
            auto press = [&](int id) { // RetroPad ids: 3 Start, 0 (RetroPad B) the controller's A; held a quarter second
                for (int f = 0; f < 15; f++) {
                    ch.button(id, true);
                    Sleep(16);
                }
                ch.button(id, false);
            };
            // Start past the intro until the screen stands still (the title), then a press must change it.
            std::vector<uint8_t> still;
            bool standing = false;
            for (int i = 0; i < 12 && !standing; i++) {
                press(3);
                Sleep(2500);
                const auto a1 = game_picture(game, "n64-pad-before");
                Sleep(700);
                const auto a2 = game_picture(game, "n64-pad-before");
                standing = platform::is_first_frame((const uint32_t*)a2.data(), a2.size() / 4) && differing(a1, a2, 8) < a1.size() / 4 / 50;
                still = a2;
            }
            require(standing, "Stadium's screen never stood still after Start was pressed (n64-pad-before.png)");
            press(3); // the title takes Start
            bool changed = false;
            for (int i = 0; i < 16 && !changed; i++) {
                Sleep(500);
                const auto now = game_picture(game, "n64-pad-after");
                changed = differing(still, now, 8) > still.size() / 4 / 10;
            }
            require(changed, "a press of Start on the title changed nothing (n64-pad-before/after.png)");
            say("  GATE pad: presses on the network test pad reached the game (n64-pad-before/after.png)");
        } else {
            say("  GATE pad: no test channel (no verified firewall rule): pad and keys are hand checks");
        }

        // Move: the game window follows the app window.
        {
            RECT ar{};
            GetWindowRect(w, &ar);
            // Waits until the game window stands at `left`,`top` (a pixel of rounding allowed) and is shown.
            auto follows = [&](int left, int top) {
                WinState now{};
                for (const auto at = Clock::now(); seconds_since(at) < 5; Sleep(50)) {
                    now = state_of(game);
                    if (std::abs(now.r.left - left) <= 1 && std::abs(now.r.top - top) <= 1 && now.alpha == 255) return now;
                }
                throw Failure("the game window did not follow the app window: " + describe(now));
            };
            SetWindowPos(w, NULL, ar.left + 37, ar.top + 23, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            const WinState moved = follows(gs.r.left + 37, gs.r.top + 23);
            SetWindowPos(w, NULL, ar.left, ar.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            gs = follows(gs.r.left, gs.r.top);
            (void)moved;
            say("  GATE move: the game window followed the app window by 37,23 and back");
        }
        close_normally(w, 60);
        watch.stop();

        // No flash: a RetroArch window could only ever be seen exactly where the game window is.
        const auto seen = watch.seen();
        require(!seen.empty(), "the watch never saw the game window visible");
        RECT allowed[2] = {gs.r, gs.r};
        OffsetRect(&allowed[1], 37, 23);
        for (const auto& v : seen) {
            auto close_to = [&](const RECT& a) {
                return std::abs(v.s.r.left - a.left) <= 1 && std::abs(v.s.r.top - a.top) <= 1 && std::abs(v.s.r.right - a.right) <= 1 &&
                       std::abs(v.s.r.bottom - a.bottom) <= 1;
            };
            const bool at = close_to(allowed[0]) || close_to(allowed[1]);
            const bool moving = v.s.r.right - v.s.r.left == gw && v.s.r.bottom - v.s.r.top == gh; // between the two
            if (!(at || moving) || v.s.owner != w || !(v.s.ex & WS_EX_TOOLWINDOW) || (v.s.style & (WS_CAPTION | WS_THICKFRAME)))
                throw Failure("a RetroArch window could be seen at " + std::to_string(v.t) + " s outside the TV or not as the app's: " +
                              describe(v.s));
        }
        say("  no flash, only the app's windows: %zu sightings of a RetroArch window, all on the TV screen, owned and borderless; one taskbar button",
            seen.size());

        // No change: save A stays as it was (Stadium's boot bytes are not a change), Stadium's own save is kept.
        log = text_of(paths.host_log());
        require(log.find("session ended (1, problem 0), committed=1") != std::string::npos, "the session did not end clean (see host.log)");
        const std::string ra_log = text_of(paths.logs() / "pokestadium-1-retroarch.log");
        require(ra_log.find("pokestadium.z64.gb") != std::string::npos, "RetroArch's log does not show the cartridge's ROM beside the content");
        require(ra_log.find("Vulkan") != std::string::npos || ra_log.find("vulkan") != std::string::npos, "RetroArch's log shows no Vulkan");
        app::SaveLibrary after(paths);
        after.load(&err);
        require(read_file(after.canonical_path(m_red)) == save_a, "save A changed although nothing was done in Stadium");
        require(log.find("save '" + m_red + "' unchanged by the session: not stored") != std::string::npos,
                "the library did not decide that save A was unchanged");
        const std::string stadium_save = after.cartridge_save("pokestadium");
        const auto own = read_file(after.canonical_path(stadium_save));
        require(own.empty() || own.size() == 131072, "Stadium's own save is not 128 KiB");
        say("  no change: save A kept as it was (boot bytes ignored); Stadium's own save %s",
            own.empty() ? "not written yet" : "stored as 128 KiB FlashRAM");
        no_locks_left();
        require(!fs::exists(o.data / "appdata" / "RetroArch"), "RetroArch wrote to APPDATA");
        require(listing(o.runtime) == runtime_before, "something in the game runtime folder changed");
        require(listing(o.roms) == roms_before, "something in the ROMs folder changed");

        // 2. Stadium's own save comes back into the next start and goes back unchanged.
        if (!own.empty()) {
            const size_t mark = log_size();
            w = start(L" --play pokestadium --mute");
            wait_log_after(mark, "game window shown", 60);
            Sleep(4000);
            close_normally(w, 60);
            app::SaveLibrary again(paths);
            again.load(&err);
            say("  second start: Stadium's own save %s", read_file(again.canonical_path(stadium_save)) == own ? "came back unchanged" : "changed (Stadium wrote to it)");
        }

        // 3. No thanks: no cartridge beside the ROM, controller 1 has no Transfer Pak.
        {
            const size_t mark = log_size();
            w = start(L" --play pokestadium --mute");
            wait_log_after(mark, "game window shown", 60);
            const std::string co2 = text_of(sdir / "config" / "core-options.cfg");
            require(co2.find("mupen64plus-pak1 = \"none\"") != std::string::npos, "No thanks still has a Transfer Pak");
            require(fs::is_regular_file(content) && !fs::exists(gb) && !fs::exists(sav), "No thanks left cartridge files beside the ROM");
            Sleep(1500);
            game = only_game_window(w, retroarch_pid(1));
            require(game != NULL, "no game window without a cartridge");
            close_normally(w, 60);
            const std::string t = text_of(paths.host_log()).substr(mark);
            require(t.find("session ended (1, problem 0)") != std::string::npos, "No thanks did not end clean");
            say("  No thanks: Stadium boots with no cartridge files and no Transfer Pak");
        }

        // 4. A start held for 3.5 s shows Booting… on the TV, then the game in the same place.
        {
            const size_t mark = text_of(paths.host_log()).size();
            w = start(L" --play pokestadium --mute");
            const DWORD held = retroarch_pid(15);
            require(held != 0, "RetroArch did not start");
            suspend_process(held, true);
            wait_log_after(mark, "pokestadium-1: Booting\xE2\x80\xA6 shown", 15);
            Sleep(600);
            require(capture(w, "n64-booting"), "the Booting picture is empty");
            Sleep(800);
            suspend_process(held, false);
            for (const auto at = Clock::now();;) {
                const std::string t = text_of(paths.host_log()).substr(mark);
                if (t.find("game window shown") != std::string::npos) break;
                require(seconds_since(at) < 60, "the held start never showed the game");
                Sleep(250);
            }
            Sleep(1500);
            game = only_game_window(w, held);
            require(game != NULL, "after Booting… no game window");
            const RECT now_at = state_of(game).r;
            require(EqualRect(&now_at, &gs.r), "after Booting… the game is not where the TV is");
            say("  slow start: Booting… on the TV (n64-booting.png), then the game in the same place");
            close_normally(w, 60);
        }
        {
            const size_t mark = text_of(paths.host_log()).size();
            w = start(L" --play pokestadium --mute --then-open wait-8,menu-1,wait-3,close-menu,wait-3,menu-1,wait-3,close-menu,"
                      L"wait-3,menu-1,wait-3,close-menu,wait-3,menu-1,wait-3,close-menu,wait-3");
            wait_log_after(mark, "game window shown", 60);
            const DWORD rp = retroarch_pid(1);
            POINT org{0, 0};
            ClientToScreen(w, &org);
            RECT tv{gs.r.left - org.x, gs.r.top - org.y, gs.r.right - org.x, gs.r.bottom - org.y};
            bool still_seen = false;
            for (int round = 1; round <= 4 && !still_seen; round++) {
                const std::string open = "--then-open menu-1: menu of handheld 1 open";
                for (const auto at = Clock::now();;) {
                    const std::string t = text_of(paths.host_log()).substr(mark);
                    size_t n = 0;
                    for (size_t p = t.find(open); p != std::string::npos; p = t.find(open, p + 1)) n++;
                    if ((int)n >= round) break;
                    require(seconds_since(at) < 40, "the host menu did not open");
                    Sleep(100);
                }
                bool hidden = false;
                for (const auto at = Clock::now(); !hidden && seconds_since(at) < 5; Sleep(50)) hidden = only_game_window(w, rp) == NULL;
                require(hidden, "the game window stays visible under the host menu");
                Sleep(300); // the still is drawn in the frame after the window hid
                require(capture(w, "n64-menu-still"), "the picture with the menu is empty");
                // The TV inside the picture taken, away from its frame.
                tv.left = std::max<LONG>(tv.left, 0);
                tv.top = std::max<LONG>(tv.top, 0);
                tv.right = std::min<LONG>(tv.right, m_last_w);
                tv.bottom = std::min<LONG>(tv.bottom, m_last_h);
                require(tv.right - tv.left > 60 && tv.bottom - tv.top > 60, "the TV's screen is not inside the picture");
                // The TV's screen in the app's own picture: the game's still, not one colour.
                size_t differ = 0, all = 0;
                const uint8_t* first = &m_last[((size_t)(tv.top + 20) * m_last_w + tv.left + 20) * 4];
                for (int y = tv.top + 20; y < tv.bottom - 20; y += 3)
                    for (int x = tv.left + 20; x < tv.right - 20; x += 3, all++)
                        differ += memcmp(&m_last[((size_t)y * m_last_w + x) * 4], first, 3) != 0;
                still_seen = differ > all / 20;
                say("  menu open (%d): the TV shows %s", round, still_seen ? "the game's still" : "one colour (a dark moment of the game)");
            }
            require(still_seen, "the TV never showed the game's still under the host menu (n64-menu-still.png)");
            const std::string t = text_of(paths.host_log()).substr(mark);
            require(t.find("game screen showing still: pokestadium-1") != std::string::npos, "no still in place of the game");
            for (const auto at = Clock::now();;) {
                Sleep(250);
                if (only_game_window(w, rp) != NULL) break;
                require(seconds_since(at) < 10, "the game window did not come back after the menu closed");
            }
            say("  menu still: the host menu over the TV hides the game window and shows its still (n64-menu-still.png); it comes back after");
            close_normally(w, 60);
        }

        // 5. A crash: RetroArch ends by itself while the cartridge is in; both copies set aside, the library untouched.
        {
            app::SaveLibrary b(paths);
            b.load(&err);
            const auto own_before = read_file(b.canonical_path(stadium_save));
            const size_t mark = log_size();
            w = start(play);
            wait_log_after(mark, "game window shown", 60);
            Sleep(2000);
            const DWORD victim = retroarch_pid(1);
            const HANDLE vh = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, victim);
            require(vh != NULL, "cannot end RetroArch");
            TerminateProcess(vh, 3);
            WaitForSingleObject(vh, 5000);
            CloseHandle(vh);
            wait_log_after(mark, "session ended (4", 15);
            Sleep(1500);
            require(capture(w, "n64-crash"), "the crash picture is empty");
            close_normally(w, 30);
            app::SaveLibrary c(paths);
            c.load(&err);
            require(read_file(c.canonical_path(m_red)) == save_a, "save A changed after the crash");
            require(read_file(c.canonical_path(stadium_save)) == own_before, "Stadium's own save changed after the crash");
            require(!c.list_quarantined("pokered").empty(), "the cartridge's copy was not set aside");
            say("  crash: the session ended as a crash, the cartridge's copy set aside, save A and Stadium's save untouched");
        }


        // 6. The picker shows one port; a second cartridge is refused.
        {
            const size_t mark = text_of(paths.host_log()).size();
            w = start(L" --mute --then-open wait-4,play-pokestadium,wait-2");
            for (const auto at = Clock::now();;) {
                const std::string t = text_of(paths.host_log()).substr(mark);
                if (t.find("Transfer Pak: ") != std::string::npos) break;
                require(seconds_since(at) < 40, "the Transfer Pak picker did not open");
                Sleep(100);
            }
            Sleep(2500);
            require(capture(w, "n64-picker"), "the picker picture is empty");
            close_normally(w, 40);
            say("  picker: the picker opened for Stadium (n64-picker.png: one port)");
        }
        {
            const app::Json j = app::Json::parse(text_of(paths.library()), &err);
            require(err.empty() && j["locks"].size() == 0, "library.json still has a lock");
        }
        require(listing(o.roms) == roms_before, "something in the ROMs folder changed");
        say("PASS window n64: Vulkan Mupen64Plus-Next in an owned window on the TV (picture, %s, move, still), the stage of "
            "hard links and a copy, no change stored as none, No thanks, Booting…, the menu's still, a crash set aside, one port",
            pads ? "pad" : "no test pad");
    }

    // A bonus subset of the pretend services' Red, as the service sends one beside the game's own set
    // (a made-up name as long as real ones, its own set and game ids): four achievements, the first
    // two unlocked in the game's own unlock lists (9102 in hardcore), badges served on this PC.
    static std::string subset_json(uint16_t port) {
        struct S { int id; const char* title; const char* desc; int points; };
        const S list[] = {{9101, "Long Grass Stroll", "Walk through every patch of tall grass on Route 1", 5},
                          {9102, "Gatekeeper's Friend", "Talk to the warden at the Safari Zone gate", 10},
                          {9103, "No Bike Allowed", "Reach Fuchsia City without riding the Bicycle", 25},
                          {9104, "Ten Thousand Steps", "Walk ten thousand steps with one Pok\u00e9mon in the party", 10}};
        std::string out = R"({"AchievementSetId":70,"GameId":9900,"Title":"Safari Zone Long Walk Challenge","Type":"bonus","ImageIconUrl":"","Achievements":[)";
        for (size_t i = 0; i < std::size(list); i++) {
            const std::string badge = std::to_string(90001 + i);
            out += std::string(i ? "," : "") + R"({"ID":)" + std::to_string(list[i].id) + R"(,"MemAddr":"0=1","Title":")" + list[i].title +
                   R"(","Description":")" + list[i].desc + R"(","Points":)" + std::to_string(list[i].points) +
                   R"(,"Author":"","Modified":1,"Created":1,"BadgeName":")" + badge + R"(","Flags":3,"Type":null,"Rarity":30.0,"RarityHardcore":15.0,)"
                   R"("BadgeURL":"http://127.0.0.1:)" + std::to_string(port) + "/Badge/" + badge + R"(.png","BadgeLockedURL":""})";
        }
        return out + R"(],"Leaderboards":[]})";
    }

    // --- RetroAchievements: sign-in against a pretend service on 127.0.0.1, never the real one.
    static std::string random_word(const char* prefix) {
        std::random_device rd;
        char b[40];
        snprintf(b, sizeof b, "%s%08x%08x", prefix, rd(), rd());
        return b;
    }

    // Types `s` into the window as the keyboard's characters do.
    static void type_chars(HWND w, const std::string& s) {
        for (char c : s) {
            PostMessageW(w, WM_CHAR, (WPARAM)(unsigned char)c, 1);
            Sleep(20);
        }
    }

    // Files under `dir` holding `needle` as UTF-8, UTF-16LE or form-encoded text. Pictures are
    // left out: their compressed bytes prove nothing either way.
    static std::vector<std::string> files_holding(const fs::path& dir, const std::string& needle) {
        std::vector<std::string> forms{needle, app::cheevos::url_encode(needle)};
        std::string wide16;
        for (char c : needle) wide16 += c, wide16 += '\0';
        forms.push_back(wide16);
        std::vector<std::string> hits;
        std::error_code ec;
        for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            std::error_code e2;
            if (!it->is_regular_file(e2)) continue;
            std::wstring ext = it->path().extension().wstring();
            for (auto& c : ext) c = towlower(c);
            if (ext == L".png") continue;
            const std::string t = text_of(it->path());
            for (const std::string& f : forms)
                if (!f.empty() && t.find(f) != std::string::npos) {
                    hits.push_back(it->path().string());
                    break;
                }
        }
        return hits;
    }

    // The last "content ends" line of Settings' RetroAchievements category since the app started: all shown?
    void runtime_page_fits(const std::string& what) {
        const auto at = Clock::now();
        for (;;) {
            const std::string t = log_since_start();
            const size_t p = t.rfind("settings achievements: content ends at ");
            if (p != std::string::npos) {
                const std::string line = t.substr(p, t.find('\n', p) - p);
                say("  %s: %s", what.c_str(), line.c_str());
                require(line.find("(all shown)") != std::string::npos, what + ": the RetroAchievements settings are cut off at 1280x720");
                return;
            }
            require(seconds_since(at) < 15, what + ": host.log does not say where the RetroAchievements settings end");
            Sleep(200);
        }
    }

    // Waits until host.log says `what` since the app last started.
    void wait_since_start(const std::string& what, int seconds) {
        const auto at = Clock::now();
        while (log_since_start().find(what) == std::string::npos) {
            require(seconds_since(at) < seconds, "host.log does not say \"" + what + "\" after " + std::to_string(seconds) + " s");
            Sleep(200);
        }
    }

    // The achievements panel: a pretend service with a typed set, badge pictures served on this PC,
    // the panel docked on the Library and over Saves and the stage, its states, sorts and filters, a
    // set update, the service gone, and unlock toasts with their badges. Both themes.
    void badge_case() {
        m_own_appdata = true;
        int failures = 0;
        auto check = [&](bool ok, const std::string& what) {
            say("  %s %s", ok ? "ok  " : "FAIL", what.c_str());
            if (!ok) failures++;
        };
        const std::string red_md5 = "3d45c1ee9abd5738df46d2bdda8b57dc";
        std::atomic<int> version{1};
        std::atomic<int> badge_gets{0};
        // Badge pictures: 64 x 64, a coloured disc on a soft ground, one colour per badge.
        std::map<std::string, std::string> pngs;
        const fs::path pic_dir = o.out / "badge-pictures";
        fs::create_directories(pic_dir);
        for (int i = 1; i <= 16; i++) {
            const std::string name = std::to_string(90000 + i);
            std::vector<uint8_t> px(64 * 64 * 4);
            const int r = 60 + (i * 53) % 190, g = 60 + (i * 97) % 190, b = 60 + (i * 31) % 190;
            for (int y = 0; y < 64; y++)
                for (int x = 0; x < 64; x++) {
                    const double d = std::hypot(x - 31.5, y - 31.5);
                    uint8_t* q = &px[(y * 64 + x) * 4];
                    const bool in = d < 24, ring = d >= 24 && d < 28;
                    q[0] = (uint8_t)(in ? b : ring ? 250 : 40 + y);
                    q[1] = (uint8_t)(in ? g : ring ? 250 : 40 + y / 2);
                    q[2] = (uint8_t)(in ? r : ring ? 250 : 60);
                    q[3] = 255;
                }
            const fs::path f = pic_dir / (name + ".png");
            pictures::write_png_bgra(f, px.data(), 64, 64, 64 * 4);
            pngs[name] = text_of(f);
        }
        uint16_t port = 0;
        auto set_json = [&](int v) {
            struct A { int id; const char* title; const char* desc; int points; const char* type; double rarity; };
            std::vector<A> list = {
                {9001, "Boulder Badge", "Beat Brock in Pewter City", 10, "progression", 61.2},
                {9002, "Cascade Badge", "Beat Misty in Cerulean City", 10, "progression", 52.4},
                {9003, "Thunder Badge", "Beat Lt. Surge in Vermilion City", 10, "progression", 44.0},
                {9004, "Rainbow Badge", "Beat Erika in Celadon City", 10, "progression", 38.9},
                {9005, "Champion", "Become the Pokemon League Champion", 50, "win_condition", 21.3},
                {9006, "Old Amber", "Take the Old Amber in the Museum", 5, "missable", 47.7},
                {9007, "Lapras Gift", "Take the Lapras in Silph Co.", 5, "missable", 33.1},
                {9008, "Eevee Gift", "Take the Eevee in Celadon Mansion", 5, "missable", 35.6},
                {9009, "Bike Ride", "Ride the Bicycle", 3, "", 70.5},
                {9010, "Bug Catcher", "Catch a Caterpie in Viridian Forest", 2, "", 81.0},
                {9011, "Mew Rumour", "Look at the truck by the S.S. Anne", 1, "", 12.4},
                {9012, "Safari Trip", "Catch a Pokemon in the Safari Zone", 5, "", 29.9},
                {9013, "Fossil Fan", "Revive a fossil on Cinnabar Island", 10, "", 26.2},
                {9014, "Full Box", "Fill a box in the PC", 25, "", 4.6},
            };
            if (v >= 2) {
                list.push_back({9015, "Silph Scope", "Find the Silph Scope", 5, "progression", 40.0});
                list.push_back({9016, "Strength", "Move a boulder with Strength", 5, "", 36.0});
            }
            std::string out = R"({"Success":true,"GameId":515,"Title":"Check Red","ConsoleId":4,"ImageIconUrl":"","Sets":[{"AchievementSetId":1,"GameId":515,"Title":null,"Type":"core","ImageIconUrl":"","Achievements":[)";
            for (size_t i = 0; i < list.size(); i++) {
                const A& a = list[i];
                const std::string badge = std::to_string(90000 + (a.id - 9000));
                char b[900];
                snprintf(b, sizeof b,
                         R"(%s{"ID":%d,"MemAddr":"0=1","Title":"%s","Description":"%s","Points":%d,"Author":"","Modified":1,"Created":1,"BadgeName":"%s","Flags":3,"Type":%s,"Rarity":%.2f,"RarityHardcore":%.2f,"BadgeURL":"http://127.0.0.1:%u/Badge/%s.png","BadgeLockedURL":"http://127.0.0.1:%u/Badge/%s_lock.png"})",
                         i ? "," : "", a.id, a.title, a.desc, a.points, badge.c_str(), *a.type ? ("\"" + std::string(a.type) + "\"").c_str() : "null",
                         a.rarity, a.rarity / 2, (unsigned)port, badge.c_str(), (unsigned)port, badge.c_str());
                out += b;
            }
            return out + R"(],"Leaderboards":[]},)" + subset_json(port) + "]}";
        };

        // The library from the ROMs folder.
        fresh_profile(true);
        {
            const HWND scan = start(L" --mute");
            wait_log("cartridge(s) from ", 30);
            close_normally(scan, 40);
        }
        auto shoot = [&](HWND w, const std::string& name, bool games) {
            for (const auto& [cw, ch] : std::vector<std::pair<int, int>>{{1280, 720}, {1366, 768}, {0, 0}}) {
                const std::string size = cw ? std::to_string(cw) + "x" + std::to_string(ch) : "maximised";
                if (cw) {
                    resize_client(w, cw, ch);
                } else {
                    PostMessageW(w, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
                    for (const auto at = Clock::now(); !IsZoomed(w) && seconds_since(at) < 5;) Sleep(100);
                }
                Sleep(1300);
                if (games) picture_with_games(w, name + "-" + size);
                else require(capture(w, name + "-" + size), "the picture " + name + "-" + size + " is empty");
                if (!cw) PostMessageW(w, WM_SYSCOMMAND, SC_RESTORE, 0);
            }
            resize_client(w, 1280, 720);
            Sleep(600);
        };
        auto mark = [&](const std::string& name, int seconds) {
            // In this start's part of host.log (the first theme's marks are there too).
            const std::string m = "--then-open mark-" + name;
            for (const auto at = Clock::now(); log_since_start().find(m) == std::string::npos; Sleep(250)) {
                require_app_running();
                require(seconds_since(at) < seconds, "host.log does not say \"" + m + "\" after " + std::to_string(seconds) + " s");
            }
            Sleep(900);
        };
        // What the panel shows now: its last state line since this start (it says each change once;
        // its other lines, such as what it asks, end otherwise).
        auto state_line = [&]() {
            const std::string log = log_since_start();
            std::string found;
            for (size_t at = log.find("achievements panel: "); at != std::string::npos; at = log.find("achievements panel: ", at + 1)) {
                const std::string l = log.substr(at, log.find('\n', at) - at);
                const std::string t = l.substr(0, l.find_last_not_of("\r") + 1);
                auto ends = [&](const std::string& e) { return t.size() >= e.size() && t.compare(t.size() - e.size(), e.size(), e) == 0; };
                if (ends(", docked") || ends(", over the page") || ends(", a row open")) found = t;
            }
            return found;
        };
        auto panel_line = [&](const std::string&) { return state_line(); };
        auto wait_panel = [&](const std::string&, const std::string& part, int seconds) {
            std::string line;
            for (const auto at = Clock::now(); seconds_since(at) < seconds; Sleep(250)) {
                line = state_line();
                if (line.find(part) != std::string::npos) break;
            }
            return line;
        };

        for (const char* theme : {"light", "dark"}) {
            const std::string th = theme;
            const std::string tok = th == "dark" ? "theme-ultraball" : "theme-pokeball";
            version = 1;
            std::error_code ec;
            fs::remove(app::cheevos::progress_file(paths.root), ec);
            fs::remove_all(paths.root / "badges", ec);
            auto server_ptr = std::make_unique<fake_account::Server>([&](const fake_account::Request& r) -> fake_account::Answer {
                if (r.method == "GET" && r.path.rfind("/Badge/", 0) == 0) {
                    badge_gets++;
                    const std::string name = r.path.substr(7, r.path.find(".png") - 7);
                    const auto it = pngs.find(name);
                    if (it == pngs.end()) return {404, "", "text/plain"};
                    return {200, it->second, "image/png"};
                }
                if (r.body.rfind("r=unlocks&", 0) == 0)
                    return {200, r.body.find("&h=1") != std::string::npos ? R"({"Success":true,"GameID":515,"HardcoreMode":true,"UserUnlocks":[9001,9009,9102]})"
                                                                         : (version >= 2 ? R"({"Success":true,"GameID":515,"HardcoreMode":false,"UserUnlocks":[9001,9002,9003,9006,9009,9010,9015,9101,9102]})"
                                                                                         : R"({"Success":true,"GameID":515,"HardcoreMode":false,"UserUnlocks":[9001,9002,9003,9006,9009,9010,9101,9102]})")};
                if (r.body.rfind("r=achievementsets&", 0) == 0) {
                    if (r.body.find("&m=" + red_md5 + "&") != std::string::npos) return {200, set_json(version)};
                    return {404, R"({"Success":false,"Status":404,"Code":"not_found","Error":"Unknown game."})"};
                }
                if (r.body.rfind("r=startsession&", 0) == 0) {
                    // The unlocks with their times, as the service answers a session start: two today, one
                    // yesterday, the rest days ago; 9015 (after the set update) left without a time.
                    const long long now = (long long)time(nullptr);
                    auto at = [&](int id, long long ago) { return "{\"ID\":" + std::to_string(id) + ",\"When\":" + std::to_string(now - ago) + "}"; };
                    const std::string soft = at(9001, 5 * 86400) + "," + at(9002, 86400 + 600) + "," + at(9003, 120) + "," + at(9006, 3 * 86400) + "," +
                                             at(9009, 5 * 86400 + 60) + "," + at(9010, 300);
                    const std::string hard = at(9001, 5 * 86400) + "," + at(9009, 5 * 86400 + 60);
                    return {200, R"({"Success":true,"HardcoreUnlocks":[)" + hard + R"(],"Unlocks":[)" + soft + R"(],"ServerNow":)" + std::to_string(now) + "}"};
                }
                return {401, R"({"Success":false,"Code":"invalid_credentials","Error":"No."})"};
            });
            fake_account::Server& server = *server_ptr;
            port = server.start();
            require(port != 0, "the pretend service could not listen on 127.0.0.1");
            say("pretend service on 127.0.0.1:%u: the set, the unlocks and the badge pictures (nothing goes to the real service)", (unsigned)port);
            const std::wstring url = wide(server.url());
            const std::wstring chain =
                L" --then-open " + wide(tok) +
                L",select-pokered,badges-open,mark-signed-out,wait-6"
                L",ra-mark-signed,mark-docked,wait-50"
                L",select-pokeblue,mark-no-set,wait-6"
                L",select-pokered,badges-show-missing,mark-missing,wait-5,badges-show-unlocked,mark-unlocked,wait-5,badges-show-all"
                L",badges-type-missable,mark-missable,wait-5,badges-types-off,badges-type-progression,mark-progression,wait-5,badges-types-off"
                L",mark-toasts,badges-unlock-9004-soft,wait-6,badges-unlock-9005-hard,wait-6"
                L",badges-sort-unlocked,mark-sort-unlocked,wait-5,badges-sort-newest,mark-sort-newest,wait-5,badges-sort-points,mark-sort-points,wait-5"
                L",badges-sort-rarest,mark-sort-rarest,wait-5,badges-sort-type,mark-sort-type,wait-5,badges-sort-order,badges-sort-menu,mark-sort-menu,wait-5"
                L",badges-sort-order,badges-expand-9005,mark-expanded,wait-5,badges-expand-0"
                // The bonus subset under the game's own set: its own count, points and Show.
                L",badges-scroll-subsets,mark-subsets,wait-6,badges-sub-show-missing,badges-scroll-subsets,mark-subsets-missing,wait-5,badges-sub-show-all"
                L",mark-set-update,wait-4,badges-refresh,mark-set-updated,wait-8"
                L",badges-close,saves,badges-open,mark-saves,wait-25,badges-close,library"
                L",play-pokered,wait-4,play-pokeblue,wait-25,badges-open,mark-stage,wait-25,badges-close,mark-stage-tab,wait-8"
                L",key-ctrl-shift-tab,wait-4,badges-unlock-9007-soft,wait-6,mark-stage-tab-plus,wait-6"
                // Newest first is kept as the choice but greyed until the service gives this run's times.
                L",badges-sort-newest,badges-open,mark-newest-off,wait-8,badges-sort-menu,mark-newest-off-menu,wait-5,badges-sort-newest"
                // Yellow is not running (nothing asked); Red's RetroArch says its session started: one session start, for Red.
                L",badges-session-pokeyellow-1,badges-session-pokered-515,wait-6,mark-dates,wait-8,badges-expand-9002,mark-dates-row,wait-5,badges-expand-0"
                L",mark-stage-red,wait-25"
                L",mark-offline,wait-4,badges-refresh,mark-offline-shown,wait-8,badges-close,mark-end";
            const HWND w = start(L" --mute --achievements-server " + url + chain);
            resize_client(w, 1280, 720);
            const std::string base = "badges-" + th;

            mark("signed-out", 60);
            {
                const std::string line = wait_panel("--then-open mark-signed-out", "signed out", 5);
                check(line.find("signed out") != std::string::npos, th + ": signed out, the panel invites to sign in: " + line);
                require(capture(w, base + "-signed-out-1280x720"), "empty picture");
            }
            mark("docked", 30);
            {
                std::string line;
                for (const auto at = Clock::now(); seconds_since(at) < 25; Sleep(250)) {
                    line = panel_line("--then-open mark-docked");
                    if (line.find("16 of 16 badge") != std::string::npos || line.find("14 of 14 badge") != std::string::npos) break;
                    if (line.find("badge picture") != std::string::npos) {
                        const size_t of = line.find(" of ", line.find("online, "));
                        if (of != std::string::npos) {
                            const int a = std::atoi(line.c_str() + line.rfind(", ", of) + 2), b = std::atoi(line.c_str() + of + 4);
                            if (a > 0 && a == b) break;
                        }
                    }
                }
                check(line.find("pokered 6 of 14 (2 hardcore)") != std::string::npos && line.find("docked") != std::string::npos,
                      th + ": docked on the Library, Red 6 of 14 (2 hardcore): " + line);
                const size_t on = line.find("online, ");
                const int a = on == std::string::npos ? -1 : std::atoi(line.c_str() + on + 8);
                const size_t of = on == std::string::npos ? std::string::npos : line.find(" of ", on);
                const int b = of == std::string::npos ? -2 : std::atoi(line.c_str() + of + 4);
                check(a > 0 && a == b, th + ": every badge in view has its picture (" + std::to_string(a) + " of " + std::to_string(b) + ")");
                check(line.find("frames locked 8 softcore 4 hardcore 2") != std::string::npos, th + ": frames: 8 locked, 4 softcore, 2 hardcore");
                shoot(w, base + "-docked", false);
                const std::string tab = last_line(log_since_start(), "achievements tab: ");
                say("  %s", tab.c_str());
            }
            mark("no-set", 70);
            {
                const std::string line = wait_panel("--then-open mark-no-set", "no set", 5);
                check(line.find("no set") != std::string::npos, th + ": Blue, no set: " + line);
                require(capture(w, base + "-no-set-1280x720"), "empty picture");
            }
            for (const char* m : {"missing", "unlocked", "missable", "progression"}) {
                mark(m, 20);
                wait_panel("", std::string(m) == "missing" ? "show missing" : std::string(m) == "unlocked" ? "show unlocked" : std::string(m) == "missable" ? "types 1," : "types 2,", 5);
                const std::string line = panel_line(std::string("--then-open mark-") + m);
                say("  %s: %s", m, line.c_str());
                require(capture(w, base + "-" + m + "-1280x720"), "empty picture");
            }
            {
                const std::string l = log_since_start();
                check(l.find("6 row(s), show unlocked") != std::string::npos || l.find("show unlocked") != std::string::npos, th + ": Show Unlocked shown");
            }
            mark("toasts", 20);
            for (const char* mode : {"softcore", "hardcore"}) {
                const std::string want = std::string("achievement toast (") + mode + ", with its badge) '" +
                                         (std::string(mode) == "softcore" ? "Rainbow Badge'" : "Champion'");
                bool seen = false;
                for (const auto at = Clock::now(); !seen && seconds_since(at) < 12; Sleep(100)) seen = log_since_start().find(want) != std::string::npos;
                Sleep(300);
                require(capture(w, base + "-toast-" + (std::string(mode) == "softcore" ? "soft" : "hard") + "-1280x720"), "empty picture");
                check(seen, th + ": a " + mode + " unlock toast with its badge");
            }
            for (const char* m : {"sort-unlocked", "sort-newest", "sort-points", "sort-rarest", "sort-type", "sort-menu", "expanded"}) {
                mark(m, 20);
                say("  %s: %s", m, panel_line(std::string("--then-open mark-") + m).c_str());
                require(capture(w, base + "-" + m + "-1280x720"), "empty picture");
            }
            // The subset: its own section, counted apart (Red stays 6 of 14), its own Show.
            mark("subsets", 20);
            {
                const std::string line = wait_panel("--then-open mark-subsets", "subset 'Safari Zone Long Walk Challenge'", 6);
                // Red is 8 of 14 here (the two toasts' unlocks): its subset's two never count with it.
                check(line.find("pokered 8 of 14 (3 hardcore)") != std::string::npos &&
                          line.find("subset 'Safari Zone Long Walk Challenge' (bonus) 2 of 4 (1 hardcore), 15 of 50 pts, show all, 4 row(s)") != std::string::npos,
                      th + ": the bonus subset apart (Red still 8 of 14): " + line);
                require(capture(w, base + "-subsets-1280x720"), "empty picture");
            }
            mark("subsets-missing", 20);
            {
                const std::string line = wait_panel("--then-open mark-subsets-missing", "show missing, 2 row(s)", 6);
                check(line.find("show missing, 2 row(s)") != std::string::npos && line.find("pokered 8 of 14 (3 hardcore), 14 row(s), show all") != std::string::npos,
                      th + ": the subset's own Show (Missing) leaves the game's list as it is: " + line);
                require(capture(w, base + "-subsets-missing-1280x720"), "empty picture");
            }
            check(log_since_start().find(", sort unlocked (no dates), ") != std::string::npos && log_since_start().find(", sort newest") == std::string::npos,
                  th + ": Newest first chosen with no times known: the list is unlocked first (greyed)");
            // The set grows by two: the next look marks them new.
            mark("set-update", 20);
            version = 2;
            mark("set-updated", 20);
            {
                const std::string line = wait_panel("--then-open mark-set-updated", "set update 2", 8);
                check(line.find("set update 2") != std::string::npos && line.find("of 16") != std::string::npos, th + ": the set update shows (2 new): " + line);
                require(capture(w, base + "-set-updated-1280x720"), "empty picture");
            }
            mark("saves", 30);
            {
                const std::string line = wait_panel("--then-open mark-saves", "over the page", 6);
                check(line.find("over the page") != std::string::npos, th + ": over Saves: " + line);
                shoot(w, base + "-saves", false);
            }
            mark("stage", 90);
            {
                const std::string line = wait_panel("--then-open mark-stage", "over the page", 6);
                check(line.find("over the page") != std::string::npos, th + ": over the stage: " + line);
                shoot(w, base + "-stage", true);
            }
            mark("stage-tab", 30);
            {
                const std::string tab = last_line(log_after("--then-open mark-stage-tab"), "achievements tab: ");
                const std::string any = last_line(log_since_start(), "achievements tab: ");
                say("  stage tab: %s", (tab.empty() ? any : tab).c_str());
                picture_with_games(w, base + "-stage-tab-1280x720");
            }
            // Red focused, an unlock seen while the panel is closed: the tab counts it.
            mark("stage-tab-plus", 30);
            {
                const std::string tab = last_line(log_since_start(), "achievements tab: ");
                check(tab.find("flag +1") != std::string::npos, th + ": the tab counts an unlock seen while closed: " + tab);
                picture_with_games(w, base + "-stage-tab-plus-1280x720");
            }
            // Newest first greyed with its reason while no times are known for Red.
            mark("newest-off", 40);
            {
                const std::string line = wait_panel("--then-open mark-newest-off", "pokered", 6);
                check(line.find(", sort unlocked (no dates), ") != std::string::npos, th + ": Newest first chosen, no times yet: unlocked first: " + line);
                picture_with_games(w, base + "-newest-off-1280x720");
            }
            mark("newest-off-menu", 20);
            picture_with_games(w, base + "-newest-off-menu-1280x720");
            // Red's session started (as its RetroArch would say): one session start, the times of this run.
            mark("dates", 30);
            {
                std::string line;
                for (const auto at = Clock::now(); seconds_since(at) < 10; Sleep(250)) {
                    line = state_line();
                    if (line.find("sort newest (dates of this run)") != std::string::npos) break;
                }
                check(line.find("sort newest (dates of this run)") != std::string::npos, th + ": Newest first with this run's times: " + line);
                const std::string l = log_since_start();
                check(l.find("unlock times: asking for pokered (game 515, softcore), started in this run") != std::string::npos,
                      th + ": the session start asked for Red, started in this run");
                check(l.find("badges-session-pokeyellow-1: that game is not running: nothing to ask") != std::string::npos &&
                          l.find("unlock times: asking for pokeyellow") == std::string::npos && l.find("unlock times: asking for pokeblue") == std::string::npos,
                      th + ": nothing asked for Yellow (not running) or Blue (no session start)");
                int starts = 0;
                bool body_ok = true;
                for (const auto& r : server.requests())
                    if (r.body.rfind("r=startsession&", 0) == 0) {
                        starts++;
                        body_ok = body_ok && r.body.find("&g=515&h=0") != std::string::npos && r.path.find("Tester") == std::string::npos &&
                                  r.path.find("made-up") == std::string::npos;
                    }
                check(starts == 1 && body_ok, th + ": exactly one session start sent (" + std::to_string(starts) + "), for game 515 in softcore");
                picture_with_games(w, base + "-dates-1280x720");
            }
            mark("dates-row", 20);
            picture_with_games(w, base + "-dates-row-1280x720");
            mark("stage-red", 60);
            {
                const std::string line = wait_panel("--then-open mark-stage-red", "pokered", 6);
                check(line.find("pokered") != std::string::npos && line.find("over the page") != std::string::npos,
                      th + ": over the stage, Red with its set: " + line);
                shoot(w, base + "-stage-red", true);
            }
            // The service gone: the panel keeps what it saw and says it is offline.
            mark("offline", 20);
            server.stop();
            mark("offline-shown", 20);
            {
                const std::string line = wait_panel("--then-open mark-offline-shown", "offline", 8);
                check(line.find("offline") != std::string::npos && line.find("of 16") != std::string::npos, th + ": offline, the list as seen last: " + line);
                require(capture(w, base + "-offline-1280x720"), "empty picture");
            }
            mark("end", 30);
            close_normally(w, 60);
            {
                // No unlock date was written: the file holds none, after unlocks and a session start.
                const std::string kept_file = text_of(app::cheevos::progress_file(paths.root));
                bool dated = false;
                for (const char* key : {"\"unlockedAt\"", "\"hcAt\"", "\"unlockedSrc\"", "\"early\""}) dated = dated || kept_file.find(key) != std::string::npos;
                check(!kept_file.empty() && !dated, th + ": achievements.json holds no unlock date");
                int starts = 0;
                for (const auto& r : server.requests()) starts += r.body.rfind("r=startsession&", 0) == 0 ? 1 : 0;
                check(starts == 1, th + ": one session start in the whole run (" + std::to_string(starts) + ")");
                // Nothing of the account in the requests' paths; pictures kept under the data folder.
                bool clean = true;
                for (const auto& r : server.requests()) clean = clean && r.path.find("made-up") == std::string::npos && r.path.find("Tester") == std::string::npos;
                check(clean, th + ": no token or account name in any request's path");
                int kept = 0;
                for (const auto& e : fs::directory_iterator(paths.root / "badges", ec)) kept += e.path().extension() == ".png";
                check(kept >= 12, th + ": " + std::to_string(kept) + " badge pictures kept under the data folder");
            }
        }
        say("badge pictures served: %d", badge_gets.load());
        require(failures == 0, std::to_string(failures) + " check(s) failed");
    }

    void unlock_moments() {
        m_own_appdata = true;
        int failures = 0;
        auto check = [&](bool ok, const std::string& what) {
            say("  %s %s", ok ? "ok  " : "FAIL", what.c_str());
            if (!ok) failures++;
        };
        const std::string red_md5 = "3d45c1ee9abd5738df46d2bdda8b57dc";
        // Badge pictures: 64 x 64, a coloured disc on a soft ground, one colour per badge (made here).
        std::map<std::string, std::string> pngs;
        const fs::path pic_dir = o.out / "badge-pictures";
        fs::create_directories(pic_dir);
        for (int i = 1; i <= 14; i++) {
            const std::string name = std::to_string(90000 + i);
            std::vector<uint8_t> px(64 * 64 * 4);
            const int r = 60 + (i * 53) % 190, g = 60 + (i * 97) % 190, b = 60 + (i * 31) % 190;
            for (int y = 0; y < 64; y++)
                for (int x = 0; x < 64; x++) {
                    const double d = std::hypot(x - 31.5, y - 31.5);
                    uint8_t* q = &px[(y * 64 + x) * 4];
                    const bool in = d < 24, ring = d >= 24 && d < 28;
                    q[0] = (uint8_t)(in ? b : ring ? 250 : 40 + y);
                    q[1] = (uint8_t)(in ? g : ring ? 250 : 40 + y / 2);
                    q[2] = (uint8_t)(in ? r : ring ? 250 : 60);
                    q[3] = 255;
                }
            const fs::path f = pic_dir / (name + ".png");
            pictures::write_png_bgra(f, px.data(), 64, 64, 64 * 4);
            pngs[name] = text_of(f);
        }
        uint16_t port = 0;
        auto set_json = [&]() {
            // The last four have long titles and descriptions: the toasts show them whole, wrapped.
            struct A { int id; const char* title; int points; const char* type; const char* description; };
            const char* plain = "A made-up achievement";
            const std::vector<A> list = {
                {9001, "Boulder Badge", 10, "progression", plain}, {9002, "Cascade Badge", 10, "progression", plain},
                {9003, "Thunder Badge", 10, "progression", plain}, {9004, "Rainbow Badge", 10, "progression", plain},
                {9005, "Champion", 50, "win_condition", plain},    {9006, "Old Amber", 5, "missable", plain},
                {9007, "Lapras Gift", 5, "missable", plain},       {9008, "Eevee Gift", 5, "missable", plain},
                {9009, "Bike Ride", 3, "", plain},                 {9010, "Bug Catcher", 2, "", plain},
                {9011, "The Rumour of Mew Under the Truck by the S.S. Anne", 1, "",
                 "Check the truck by the dock after the S.S. Anne has sailed, then tell the old man in Vermilion City what you found there, "
                 "before the Elite Four and without trading for any Pok\\u00e9mon from another cartridge on the way."},
                {9012, "Safari Trip", 5, "", "Catch a Pok\\u00e9mon in the Safari Zone with nothing but the thirty Safari Balls the warden hands you at the gate."},
                {9013, "Fossil Fan of Mt. Moon and the Cinnabar Island Laboratory", 10, "",
                 "Pick a fossil in Mt. Moon, carry it all the way to the laboratory on Cinnabar Island and bring the revived Pok\\u00e9mon home to your team."},
                {9014, "Every Box in Bill's PC Full to the Last Slot", 25, "",
                 "Fill every box in the PC with Pok\\u00e9mon you caught yourself, from the first Pidgey on Route 1 to the last one you find."},
            };
            std::string out = R"({"Success":true,"GameId":515,"Title":"Check Red","ConsoleId":4,"ImageIconUrl":"","Sets":[{"AchievementSetId":1,"GameId":515,"Title":null,"Type":"core","ImageIconUrl":"","Achievements":[)";
            for (size_t i = 0; i < list.size(); i++) {
                const A& a = list[i];
                const std::string badge = std::to_string(90000 + (a.id - 9000));
                out += std::string(i ? "," : "") + R"({"ID":)" + std::to_string(a.id) + R"(,"MemAddr":"0=1","Title":")" + a.title +
                       R"(","Description":")" + a.description + R"(","Points":)" + std::to_string(a.points) +
                       R"(,"Author":"","Modified":1,"Created":1,"BadgeName":")" + badge + R"(","Flags":3,"Type":)" +
                       (*a.type ? "\"" + std::string(a.type) + "\"" : std::string("null")) +
                       R"(,"Rarity":40.0,"RarityHardcore":20.0,"BadgeURL":"http://127.0.0.1:)" + std::to_string(port) + "/Badge/" + badge +
                       R"(.png","BadgeLockedURL":""})";
            }
            return out + R"(],"Leaderboards":[]},)" + subset_json(port) + "]}";
        };

        // The library from the ROMs folder.
        fresh_profile(true);
        {
            const HWND scan = start(L" --mute");
            wait_log("cartridge(s) from ", 30);
            close_normally(scan, 40);
        }
        auto mark = [&](const std::string& name, int seconds) {
            // The whole line (mark-beside is not mark-beside-max).
            const std::string m = "--then-open mark-" + name;
            auto there = [&] {
                const std::string t = log_since_start();
                for (size_t at = t.find(m); at != std::string::npos; at = t.find(m, at + 1))
                    if (at + m.size() >= t.size() || t[at + m.size()] == '\r' || t[at + m.size()] == '\n') return true;
                return false;
            };
            for (const auto at = Clock::now(); !there(); Sleep(200)) {
                require_app_running();
                require(seconds_since(at) < seconds, "host.log does not say \"" + m + "\" after " + std::to_string(seconds) + " s");
            }
            Sleep(700);
        };
        // host.log from the last `marker` of this start on ("" when not there yet).
        auto since = [&](const std::string& marker) {
            const std::string t = log_since_start();
            const size_t at = t.rfind(marker);
            return at == std::string::npos ? std::string() : t.substr(at);
        };
        // The moment pinned for a picture, as host.log describes it after `name`'s hold.
        auto moment_line = [&](const std::string& hold_from) {
            std::string line;
            for (const auto at = Clock::now(); line.empty() && seconds_since(at) < 5; Sleep(150))
                line = last_line(since(hold_from), "toast moment ");
            return line;
        };
        auto toast_lines = [&](const std::string& from) {
            std::vector<std::string> v;
            const std::string t = since(from);
            for (size_t at = t.find("achievement "); at != std::string::npos; at = t.find("achievement ", at + 1)) {
                const size_t bol = t.rfind('\n', at);
                const std::string l = t.substr(at, t.find('\n', at) - at);
                if ((l.rfind("achievement toast", 0) == 0 || l.rfind("achievement summary toast", 0) == 0) && l.find(" queued") == std::string::npos &&
                    (bol == std::string::npos || at - bol < 40))
                    v.push_back(l.substr(0, l.find_last_not_of("\r") + 1));
            }
            return v;
        };
        auto clear_of_screens = [&](const std::string& from, const std::string& what) {
            const auto v = toast_lines(from);
            bool clear = !v.empty();
            for (const auto& l : v) clear = clear && l.find("COVERS A SCREEN") == std::string::npos;
            check(clear, what + ": every toast clear of every screen (" + std::to_string(v.size()) + " toast line(s))" + (v.empty() ? "" : ": " + v.back()));
            bool whole = !v.empty();
            for (const auto& l : v) whole = whole && l.find("all whole") != std::string::npos;
            check(whole, what + ": every toast's words whole (wrapped, none cut)");
        };
        auto shoot_both = [&](HWND w, const std::string& name, bool games) {
            for (const bool max : {false, true}) {
                if (max) {
                    PostMessageW(w, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
                    for (const auto at = Clock::now(); !IsZoomed(w) && seconds_since(at) < 5;) Sleep(100);
                } else {
                    resize_client(w, 1280, 720);
                }
                Sleep(1200);
                const std::string n = name + (max ? "-maximised" : "-1280x720");
                if (games) picture_with_games(w, n);
                else require(capture(w, n), "the picture " + n + " is empty");
            }
            PostMessageW(w, WM_SYSCOMMAND, SC_RESTORE, 0);
            Sleep(300);
            resize_client(w, 1280, 720);
            Sleep(500);
        };

        // --mode fullscreen: only the fullscreen parts (Red's margin, Emerald's narrow and thin toasts), in the light theme;
        // --mode fullscreen-both: the same in both themes.
        const bool quick = o.mode == "fullscreen" || o.mode == "fullscreen-both";
        for (const char* theme : {"light", "dark"}) {
            if (o.mode == "fullscreen" && std::string(theme) == "dark") break;
            const std::string th = theme;
            const std::string tok = th == "dark" ? "theme-ultraball" : "theme-pokeball";
            std::error_code ec;
            fs::remove(app::cheevos::progress_file(paths.root), ec);
            fs::remove_all(paths.root / "badges", ec);
            fake_account::Server server([&](const fake_account::Request& r) -> fake_account::Answer {
                if (r.method == "GET" && r.path.rfind("/Badge/", 0) == 0) {
                    const std::string name = r.path.substr(7, r.path.find(".png") - 7);
                    const auto it = pngs.find(name);
                    if (it == pngs.end()) return {404, "", "text/plain"};
                    return {200, it->second, "image/png"};
                }
                if (r.body.rfind("r=unlocks&", 0) == 0)
                    return {200, r.body.find("&h=1") != std::string::npos ? R"({"Success":true,"GameID":515,"HardcoreMode":true,"UserUnlocks":[9001,9009,9102]})"
                                                                         : R"({"Success":true,"GameID":515,"HardcoreMode":false,"UserUnlocks":[9001,9002,9003,9006,9009,9010,9101,9102]})"};
                if (r.body.rfind("r=achievementsets&", 0) == 0) {
                    if (r.body.find("&m=" + red_md5 + "&") != std::string::npos) return {200, set_json()};
                    return {404, R"({"Success":false,"Status":404,"Code":"not_found","Error":"Unknown game."})"};
                }
                return {401, R"({"Success":false,"Code":"invalid_credentials","Error":"No."})"};
            });
            port = server.start();
            require(port != 0, "the pretend service could not listen on 127.0.0.1");
            say("pretend service on 127.0.0.1:%u: the set, the unlocks and the badge pictures (nothing goes to the real service)", (unsigned)port);
            const std::wstring setup = L" --then-open " + wide(tok) + L",select-pokered,ra-mark-signed,badges-open,mark-look,wait-14,badges-close,wait-2"
                                       // A bonus subset's unlock on the Library: its tag above the title.
                                       L",toast-hold-1000,badges-unlock-9103-soft,mark-subset-wide,wait-4,toasts-clear,toast-run";
            const std::wstring library =
                // The badge turning over, on the Library.
                L",toast-hold-0,badges-unlock-9004-soft,mark-flip-0,wait-3,toast-hold-120,mark-flip-120,wait-3"
                L",toast-hold-240,mark-flip-240,wait-3,toast-hold-360,mark-flip-360,wait-3,toasts-clear"
                L",toast-hold-460,badges-unlock-9007-hard,mark-hard,wait-3,toasts-clear"
                L",toast-hold-240,badges-unlock-9002-hard,mark-upgrade,wait-3,toasts-clear"
                L",badges-fill-progression,toast-hold-480,badges-unlock-9005-soft,mark-beaten,wait-3,toast-hold-1000,mark-beaten-end,wait-3,toasts-clear"
                L",toast-hold-1000,badges-unlock-9008-soft,badges-unlock-9011-soft,badges-unlock-9012-soft,badges-unlock-9013-soft,badges-unlock-9001-hard"
                L",mark-several,wait-3,toasts-clear,toast-run";
            const std::wstring boot = L",play-pokered,mark-boot,wait-20";
            const std::wstring stage =
                // Red on the stage: the catch, a softcore unlock, the panel beside Red.
                L",badges-fill-hard-but-9014,toast-hold-0,badges-unlock-9014-hard,mark-master-0,wait-3,toast-hold-480,mark-master-480,wait-3"
                L",toast-hold-700,mark-master-700,wait-3,toast-hold-1100,mark-master-1100,wait-8,toast-hold-1400,mark-master-1400,wait-3,toasts-clear"
                L",badges-lock-9012,badges-lock-9013,toast-hold-480,badges-unlock-9013-soft,mark-stage-soft,wait-8,toasts-clear,toast-run"
                L",mark-beside-max,wait-5,badges-open,mark-beside,wait-6,toast-hold-1000,badges-unlock-9012-hard,mark-beside-unlock,wait-6"
                L",badges-close,toasts-clear,toast-run,mark-restore,wait-4";
            const std::wstring fullscreen =
                // Red alone, whole-number: a toast in the black margin.
                L",menu-1,pick-fullscreen,wait-3,badges-lock-9014,toast-hold-1100,badges-unlock-9014-hard,mark-margin,wait-6,toasts-clear,toast-run,key-esc,wait-3"
                // Emerald alone with Fit (a thin margin): Red's unlocks in the narrow form, two at once, with Red's name.
                L",picture-fit,play-pokeemerald,wait-25,menu-2,pick-fullscreen,wait-3,badges-lock-9011,badges-lock-9012,badges-lock-9013,toast-hold-1000"
                L",badges-unlock-9011-soft-for-pokered,badges-unlock-9012-soft-for-pokered,badges-unlock-9013-hard-for-pokered,mark-narrow,wait-5"
                // A margin taken as 48 px a side (thinner than any 16:9 screen leaves): the thin toast, kept
                // for the stage, where it shows whole.
                L",toasts-clear,toast-run,toast-margin-48,badges-lock-9011,toast-hold-1000,badges-unlock-9011-soft-for-pokered,mark-thin,wait-5"
                // Back on the stage the whole one stops at 1000 ms of its motion for the picture (an unlock
                // shows only a few seconds and a busy check desktop may take that long to get there).
                L",toast-margin-off,key-esc,wait-2,mark-back,wait-3,toast-run,picture-whole"
                // A subset's unlocks in Emerald's fullscreen margin, then in the 48 px one (thin: its tag cut to the margin).
                L",wait-3,menu-2,pick-fullscreen,wait-3,toast-hold-1000,badges-unlock-9104-hard-for-pokered,mark-subset-margin,wait-5,toasts-clear,toast-run"
                L",toast-margin-48,badges-lock-9103-for-pokered,toast-hold-1000,badges-unlock-9103-soft-for-pokered,mark-subset-thin,wait-5"
                L",toast-margin-off,toasts-clear,key-esc,wait-2,toast-run,mark-end";
            // --mode charms: only the achievements in play: a challenge, a count, a lost one, four at once; beside one
            // game, in fullscreen, and with a second game on the stage.
            const std::wstring charms =
                boot + L",charm-prime-9002,wait-2,charm-hold,mark-charm-words,wait-4,charm-run,wait-5,mark-charm-badge,wait-3,charm-count-9010-58-129,wait-1,charm-hold,mark-charm-count,wait-4,charm-run"
                       L",wait-4,charm-off-9002,charm-hold,mark-charm-over,wait-4,charm-run,charm-prime-9011,charm-prime-9012,charm-prime-9013,charm-prime-9014,wait-7,mark-charm-many,wait-3"
                       L",menu-1,pick-fullscreen,wait-3,charm-count-9010-59-129,wait-1,charm-hold,mark-charm-full,wait-4,charm-run,key-esc,wait-3"
                       L",play-pokeemerald,wait-25,mark-charm-two,wait-6,mark-end";
            const std::wstring chain = o.mode == "charms" ? L" --then-open " + wide(tok) + L",select-pokered,ra-mark-signed,badges-open,mark-look,wait-14,badges-close,wait-2" + charms
                                       : quick ? setup + boot + L",badges-fill-hard-but-9014,badges-unlock-9014-hard,wait-8,toasts-clear,toast-run" + fullscreen
                                             : setup + library + boot + stage + fullscreen;
            const HWND w = start(L" --mute --achievements-server " + wide(server.url()) + chain);
            resize_client(w, 1280, 720);
            const std::string base = "unlock-" + th;

            mark("look", 60);
            {
                std::string line;
                for (const auto at = Clock::now(); seconds_since(at) < 20 && line.find("pokered 6 of 14") == std::string::npos; Sleep(250))
                    line = last_line(log_since_start(), "achievements panel: pokered");
                check(line.find("pokered 6 of 14") != std::string::npos, th + ": Red's list from the pretend service: " + line);
            }
            if (o.mode == "charms") {
                auto said = [&](const std::string& what) {
                    std::string line;
                    for (const auto at = Clock::now(); line.empty() && seconds_since(at) < 5; Sleep(150)) line = last_line(log_since_start(), "charm " + what);
                    return line;
                };
                struct Step { const char* mark; const char* line; };
                for (const Step& st : {Step{"charm-words", "9002 challenge words"}, Step{"charm-badge", "9002 challenge badge"}, Step{"charm-count", "9010 count words"},
                                       Step{"charm-over", "9002 over words"}, Step{"charm-many", "9014 challenge badge"}, Step{"charm-full", "9010 count words (fullscreen)"}}) {
                    mark(st.mark, 60);
                    const std::string l = said(st.line);
                    check(!l.empty(), th + ": " + st.mark + ": " + l);
                    picture_with_games(w, "charms-" + th + "-" + std::string(st.mark).substr(6));
                }
                mark("charm-two", 90);
                picture_with_games(w, "charms-" + th + "-two");
                check(log_since_start().find(" no room") == std::string::npos, th + ": every charm found a place");
                mark("end", 30);
                close_normally(w, 60);
                server.stop();
                continue;
            }
            mark("subset-wide", 30);
            Sleep(300);
            {
                const auto v = toast_lines("badges-unlock-9103-soft");
                const std::string l = v.empty() ? std::string("(no toast line)") : v.front();
                check(log_since_start().find("toast queued: 9103 (softcore, with its badge, plain, subset 'Safari Zone Long Walk Challenge')") != std::string::npos &&
                          l.find("all whole") != std::string::npos && l.find("moment plain") != std::string::npos,
                      th + ": a subset's unlock on the Library: its tag, words whole, a plain moment: " + l);
                require(capture(w, base + "-subset-wide-1280x720"), "empty picture");
            }
            if (!quick) {
            // The turn: grey with its padlock, starting to turn, edge on with colour coming round, in colour.
            const std::pair<const char*, const char*> flips[] = {{"0", "grey"}, {"120", "turning"}, {"240", "turning"}, {"360", "still"}};
            for (const auto& [ms, phase] : flips) {
                mark(std::string("flip-") + ms, 40);
                const std::string line = moment_line(std::string("toast-hold-") + ms + ":");
                check(line.find("toast moment plain at " + std::string(ms) + " ms") != std::string::npos &&
                          (line.find(std::string(": ") + phase) != std::string::npos || (std::string(ms) == "360" && line.find(": colour") != std::string::npos)),
                      th + ": the turn at " + ms + " ms: " + line);
                require(capture(w, base + "-flip-" + ms + "ms-1280x720"), "empty picture");
            }
            const std::pair<const char*, const char*> library[] = {{"hard", "moment hardcore"}, {"upgrade", "moment upgrade"}, {"beaten", "moment beaten"}};
            for (const auto& [m, want] : library) {
                mark(m, 30);
                Sleep(300);
                const std::string from = std::string(m) == "hard" ? "badges-unlock-9007-hard" : std::string(m) == "upgrade" ? "badges-unlock-9002-hard" : "badges-unlock-9005-soft";
                const auto v = toast_lines(from);
                const std::string l = v.empty() ? std::string("(no toast line)") : v.front();
                check(l.find(want) != std::string::npos, th + ": " + m + ": " + l);
                require(capture(w, base + "-" + m + "-1280x720"), "empty picture");
            }
            mark("beaten-end", 30);
            {
                const std::string line = moment_line("toast-hold-1000:");
                check(line.find("toast moment beaten at 1000 ms: still") != std::string::npos, th + ": the pin has dropped in: " + line);
            }
            require(capture(w, base + "-beaten-end-1280x720"), "empty picture");
            mark("several", 30);
            Sleep(600);
            {
                const std::string from = since("badges-unlock-9008-soft");
                check(from.find("(place 2 of 2") != std::string::npos, th + ": several at once: two shown, the rest waiting");
                require(capture(w, base + "-several-1280x720"), "empty picture");
            }
            clear_of_screens("--then-open select-pokered", th + ": the Library toasts");
            }

            mark("boot", 30);
            wait_live_games(w, 1, 90);
            if (!quick) {
            const std::pair<const char*, const char*> master[] = {{"0", "grey"}, {"480", "wobble"}, {"700", "wobble"}, {"1100", "stars"}, {"1400", "still"}};
            for (const auto& [ms, phase] : master) {
                mark(std::string("master-") + ms, 60);
                const std::string line = moment_line(std::string("toast-hold-") + ms + ":");
                check(line.find("toast moment mastered at " + std::string(ms) + " ms: " + phase) != std::string::npos, th + ": the catch at " + ms + " ms: " + line);
                if (std::string(ms) == "1100") shoot_both(w, base + "-stage-master-1100ms", true);
                else picture_with_games(w, base + "-stage-master-" + ms + "ms-1280x720");
            }
            mark("stage-soft", 30);
            shoot_both(w, base + "-stage-soft", true);
            clear_of_screens("--then-open mark-boot", th + ": the stage toasts");
            // Beside Red, maximised: no scrim, the game keeps the keys; an unlock turns its row over.
            mark("beside-max", 30);
            PostMessageW(w, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
            for (const auto at = Clock::now(); !IsZoomed(w) && seconds_since(at) < 5;) Sleep(100);
            mark("beside", 30);
            {
                const std::string t = since("--then-open mark-beside-max");
                check(t.find("achievements panel: beside the games") != std::string::npos,
                      th + ": maximised, the panel beside Red: " + last_line(t, "achievements panel opened"));
                check(t.find("game windows covered by host overlay") == std::string::npos, th + ": Red's window not covered by the panel");
                picture_with_games(w, base + "-beside-maximised");
            }
            mark("beside-unlock", 30);
            Sleep(400);
            check(since("--then-open badges-open").find("turns over in place (beside the games)") != std::string::npos,
                  th + ": an unlock beside the game turns its row over");
            picture_with_games(w, base + "-beside-unlock-maximised");
            mark("restore", 30);
            PostMessageW(w, WM_SYSCOMMAND, SC_RESTORE, 0);
            Sleep(300);
            resize_client(w, 1280, 720);
            }
            mark("margin", 120);
            Sleep(800);
            {
                const auto v = toast_lines("--then-open badges-lock-9014");
                const std::string l = v.empty() ? std::string("(none)") : v.front();
                check(l.find("fullscreen margin at") != std::string::npos && l.find("clear of every screen") != std::string::npos && l.find("in fullscreen") != std::string::npos &&
                          l.find("with its description, all whole") != std::string::npos && l.find("narrow form") == std::string::npos,
                      th + ": the toast in the black margin of Red's whole-number fullscreen, title and description whole: " + l);
                check(log_since_start().find("for the unlock toasts asked first") != std::string::npos,
                      th + ": the unlock toasts' badge pictures are asked for first (the toast shows the badge, not a placeholder)");
                picture_with_games(w, base + "-fullscreen-margin");
            }
            mark("narrow", 90);
            Sleep(800);
            {
                // Emerald with Fit leaves a thin side margin: the narrow form, the words whole, never held.
                const std::string t = since("badges-unlock-9011-soft-for-pokered");
                const auto v = toast_lines("badges-unlock-9011-soft-for-pokered");
                bool narrow = v.size() >= 2;
                for (const auto& l : v)
                    narrow = narrow && l.find("narrow form") != std::string::npos && l.find("clear of every screen") != std::string::npos &&
                             l.find("with its description, all whole") != std::string::npos && l.find("in fullscreen") != std::string::npos;
                check(narrow && t.find("held while one game fills the screen") == std::string::npos,
                      th + ": Emerald fullscreen with Fit: Red's unlocks in the narrow form beside it, two at once, none held: " +
                          (v.empty() ? std::string("(no toast line)") : v.front()));
                picture_with_games(w, base + "-fit-narrow");
            }
            mark("thin", 60);
            Sleep(800);
            {
                // Too thin for the narrow form: the badge and the title's start, kept for the stage.
                const std::string t = since("toast-margin-48");
                const auto v = toast_lines("toast-margin-48");
                const std::string l = v.empty() ? std::string("(no toast line)") : v.front();
                check(l.find("thin form") != std::string::npos && l.find("clear of every screen") != std::string::npos &&
                          l.find("whole back on the stage") != std::string::npos && t.find("held while one game fills the screen") == std::string::npos &&
                          t.find("kept for the stage") != std::string::npos,
                      th + ": a 48 px margin: the thin toast, kept for the stage, none held: " + l);
                picture_with_games(w, base + "-fit-thin");
            }
            mark("back", 30);
            Sleep(600);
            {
                const std::string back = since("toast-margin-off");
                const auto v = toast_lines("toast-margin-off");
                bool whole = back.find("1 unlock(s) held in fullscreen, back on the stage as it was") != std::string::npos && !v.empty();
                for (const auto& l : v) whole = whole && l.find("in fullscreen") == std::string::npos && l.find("with its description, all whole") != std::string::npos;
                check(whole, th + ": back on the stage the thin one shows whole, with its description: " + (v.empty() ? std::string("(no toast line)") : v.front()));
                const std::string tab = last_line(log_since_start(), "achievements tab: ");
                check(tab.find("flag +") != std::string::npos, th + ": the tab counts them: " + tab);
                picture_with_games(w, base + "-fit-back-1280x720");
            }
            // A subset's unlocks: the tag in the margin's form, then cut to the thin margin.
            for (const char* m : {"subset-margin", "subset-thin"}) {
                mark(m, 60);
                Sleep(800);
                const std::string from = std::string(m) == "subset-thin" ? "badges-unlock-9103-soft-for-pokered" : "badges-unlock-9104-hard-for-pokered";
                const auto v = toast_lines(from);
                const std::string l = v.empty() ? std::string("(no toast line)") : v.front();
                // The queued line comes just before the step's own line: count it in the whole log (9103 shows twice by now).
                const bool thin = std::string(m) == "subset-thin";
                const std::string all = log_since_start();
                const std::string queued = thin ? "toast queued: 9103 (softcore" : "toast queued: 9104 (hardcore";
                int tagged = 0;
                for (size_t at = all.find(queued); at != std::string::npos; at = all.find(queued, at + 1)) {
                    const size_t eol = all.find('\n', at);
                    if (all.substr(at, eol == std::string::npos ? std::string::npos : eol - at).find("subset 'Safari Zone Long Walk Challenge'") != std::string::npos) ++tagged;
                }
                check(tagged >= (thin ? 2 : 1) && l.find("clear of every screen") != std::string::npos &&
                          (!thin || l.find("thin form") != std::string::npos),
                      th + ": " + m + ": the subset's unlock with its tag: " + l);
                picture_with_games(w, base + "-" + m);
            }
            mark("end", 30);
            close_normally(w, 60);
            server.stop();
        }
        no_locks_left();
        if (failures) throw Failure(std::to_string(failures) + " check(s) failed (see above)");
        say("PASS window unlock-moments");
    }

    // The first run's RetroAchievements step, by controller presses, signed in only at a pretend service.
    void setup_ra() {
        const std::string user = "TesterRA", password = random_word("Pw"), wrong = random_word("Wr"), token = random_word("Tk");
        fake_account::Server server([&](const fake_account::Request& r) -> fake_account::Answer {
            if (r.method == "POST" && r.body == app::cheevos::login_form(user, password))
                return {200, "{\"Success\":true,\"User\":\"" + user + "\",\"Token\":\"" + token + "\",\"Score\":0,\"SoftcoreScore\":0}"};
            if (r.body.rfind("r=login2&", 0) == 0)
                return {401, R"({"Success":false,"Error":"Invalid User/Password combination. Please try again","Code":"invalid_credentials"})"};
            return {404, R"({"Success":false,"Status":404,"Code":"not_found","Error":"Unknown game."})"};
        });
        const uint16_t port = server.start();
        require(port != 0, "the pretend sign-in service could not listen on 127.0.0.1");
        say("pretend sign-in service on 127.0.0.1:%u (nothing goes to the real service)", (unsigned)port);
        const std::wstring url = wide(server.url());
        int failures = 0;
        auto check = [&](bool ok, const std::string& what) {
            say("  %s %s", ok ? "ok  " : "FAIL", what.c_str());
            if (!ok) failures++;
        };
        auto profile = [&](const char* theme) {
            std::error_code ec;
            fs::remove_all(paths.root, ec);
            fs::create_directories(paths.root);
            std::ofstream(paths.config(), std::ios::binary)
                << "{\"version\":1,\"profileName\":\"Tester\",\"setupDone\":false,\"theme\":\"" << theme
                << "\",\"uiSounds\":false,\"uiVolume\":0,\"gameVolume\":0,\"stadiumVolume\":0,\"animations\":false}";
        };
        for (const char* theme : {"pokeball", "ultraball"}) {
            const std::string th = std::string(theme) == "pokeball" ? "light" : "dark";
            // 1. Signed out; a wrong password (the card closed with B, its line kept); then signed in, and Next.
            profile(theme);
            HWND w = start(L" --open setup-achievements --mute --firewall-stub missing,decline --achievements-server " + url + L" --sign-in-user " + wide(user) +
                           L" --then-open wait-5,pad-1-a,wait-8,pad-1-b,wait-5,pad-1-a,wait-10,pad-1-a");
            resize_client(w, 1280, 720);
            Sleep(3000);
            require(capture(w, "setup-ra-" + th + "-signed-out-1280x720"), "the signed-out picture is empty");
            check(log_since_start().find("sign-in card opened") == std::string::npos, th + ": the step shows by itself (no card yet)");
            wait_since_start("RetroAchievements: sign-in card opened", 1, 20);
            Sleep(400);
            type_chars(w, wrong + "\r");
            wait_since_start("RetroAchievements: sign-in failed (1)", 1, 20); // WrongPassword
            wait_since_start("RetroAchievements: sign-in card closed", 1, 20); // B
            Sleep(700);
            require(capture(w, "setup-ra-" + th + "-failed-1280x720"), "the failed picture is empty");
            check(log_since_start().find("setup steps done") == std::string::npos && log_since_start().find("achievements step:") == std::string::npos,
                  th + ": a wrong password leaves the step as it was (Skip still there)");
            wait_since_start("RetroAchievements: sign-in card opened", 2, 20);
            Sleep(400);
            type_chars(w, password + "\r");
            wait_since_start("RetroAchievements: signed in", 1, 20);
            wait_since_start("subsets note shown (once, on the achievements step)", 1, 10);
            Sleep(900);
            require(capture(w, "setup-ra-" + th + "-signed-in-1280x720"), "the signed-in picture is empty");
            check(log_since_start().find("subsets note shown (once, after the sign-in)") == std::string::npos,
                  th + ": the subsets note shows in the step, not as a dialog over it");
            wait_since_start("achievements step: Next (signed in)", 1, 20);
            auto config_flag = [&](const char* key) {
                std::string err;
                return app::Json::parse(text_of(paths.config()), &err)[key].as_bool(false);
            };
            for (const auto at = Clock::now(); !config_flag("subsetsNoteShown") && seconds_since(at) < 5;) Sleep(100);
            check(config_flag("subsetsNoteShown"), th + ": the note counts as shown (config.json)");
            check(text_of(paths.host_log()).find(password) == std::string::npos && text_of(paths.config()).find(password) == std::string::npos,
                  th + ": the password is in no log and no config");
            close_normally(w, 30);

            // 2. A fresh profile: Create a free account (a muted run opens no browser), then Skip for now, by the controller.
            profile(theme);
            w = start(L" --open setup-achievements --mute --firewall-stub missing,decline --achievements-server " + url +
                      L" --then-open wait-5,pad-1-down,pad-1-a,wait-2,pad-1-down,pad-1-a");
            resize_client(w, 1280, 720);
            wait_since_start("RetroAchievements page not opened (a muted run): https://retroachievements.org/createaccount.php", 1, 20);
            wait_since_start("achievements step: skipped for now", 1, 20);
            Sleep(800);
            require(capture(w, "setup-ra-" + th + "-skipped-1280x720"), "the picture after Skip is empty");
            check(log_since_start().find("signing in") == std::string::npos, th + ": Skip for now asks nothing of the service");
            close_normally(w, 30);
            {
                std::string err;
                check(!app::Json::parse(text_of(paths.config()), &err)["setupDone"].as_bool(true) &&
                          log_since_start().find("setup steps done") == std::string::npos,
                      th + ": Skip leads on to the next step (setup not done yet)");
            }
        }
        int sign_ins = 0;
        for (const auto& r : server.requests()) sign_ins += r.body.rfind("r=login2&", 0) == 0;
        check(sign_ins == 4, std::to_string(sign_ins) + " sign-in requests to the pretend service (2 in each theme)");
        server.stop();
        if (failures) throw Failure(std::to_string(failures) + " check(s) failed (see above)");
        say("PASS window setup-ra: the achievements step signed out, after a wrong password, signed in (name and subsets "
            "note) and Next; Create a free account and Skip for now by the controller; both themes at 1280x720");
    }

    void achievements() {
        m_own_appdata = true;
        // A profile that knows the ROMs, with Red's cartridge holding --save-a.
        fresh_profile(true);
        const HWND scan = start(L" --mute");
        wait_log("cartridge(s) from ", 30);
        close_normally(scan, 40);
        m_seed_library = read_file(paths.library());
        profile_with_save_a();
        const std::string user = "TesterRA", password = random_word("Pw"), wrong = random_word("Wr"), token = random_word("Tk");
        std::atomic<int> answered{0}, progress_asked{0};
        // The view's answers: a made-up list of three for Red's ROM (its hash from the catalogue);
        // every other ROM is unknown to this service.
        const std::string red_md5 = "3d45c1ee9abd5738df46d2bdda8b57dc";
        const std::string red_sets =
            R"({"Success":true,"GameId":515,"Title":"Check Red","ConsoleId":4,"ImageIconUrl":"","Sets":[{"AchievementSetId":1,"GameId":515,)"
            R"("Title":"","Type":"core","ImageIconUrl":"","Achievements":[)"
            R"({"ID":7001,"Title":"First Check","Description":"Seen by the check","Flags":3,"Points":5,"MemAddr":"0=1","BadgeName":"0","Author":"","Created":1,"Modified":1},)"
            R"({"ID":7002,"Title":"Second Check","Description":"Seen in casual","Flags":3,"Points":10,"MemAddr":"0=1","BadgeName":"0","Author":"","Created":1,"Modified":1},)"
            R"({"ID":7003,"Title":"Third Check","Description":"Unlocked while the game runs","Flags":3,"Points":25,"MemAddr":"0=1","BadgeName":"0","Author":"","Created":1,"Modified":1}],)"
            R"("Leaderboards":[]}]})";
        fake_account::Server server([&](const fake_account::Request& r) -> fake_account::Answer {
            const std::string with = "&u=" + user + "&t=" + token + "&";
            if (r.body.rfind("r=achievementsets&", 0) == 0 || r.body.rfind("r=unlocks&", 0) == 0) {
                progress_asked++;
                if (r.body.find(with) == std::string::npos)
                    return {401, R"({"Success":false,"Code":"invalid_credentials","Error":"Invalid user/token combination."})"};
                if (r.body.rfind("r=unlocks&", 0) == 0)
                    return {200, r.body.find("&h=1") != std::string::npos ? R"({"Success":true,"GameID":515,"UserUnlocks":[7001]})"
                                                                         : R"({"Success":true,"GameID":515,"UserUnlocks":[7001,7002]})"};
                if (r.body.find("&m=" + red_md5 + "&") != std::string::npos) return {200, red_sets};
                return {404, R"({"Success":false,"Status":404,"Code":"not_found","Error":"Unknown game."})"};
            }
            answered++;
            if (r.method == "POST" && r.body == app::cheevos::login_form(user, password))
                return {200, "{\"Success\":true,\"User\":\"" + user + "\",\"Token\":\"" + token + "\",\"Score\":0,\"SoftcoreScore\":0}"};
            return {401, R"({"Success":false,"Error":"Invalid User/Password combination. Please try again","Code":"invalid_credentials"})"};
        });
        const uint16_t port = server.start();
        require(port != 0, "the pretend sign-in service could not listen on 127.0.0.1");
        say("pretend sign-in service on 127.0.0.1:%u (nothing goes to the real service)", (unsigned)port);
        const std::wstring url = wide(server.url());
        const fs::path account = app::cheevos::account_file(paths.root);

        // 1. The card: a wrong password, then the right one, typed as keys type them.
        // At 20 s, well after the sign-in: right to the subsets note's Open RetroAchievements, then A (a muted run opens no browser).
        HWND w = start(L" --open sign-in --mute --achievements-server " + url + L" --sign-in-user " + wide(user) + L" --then-open wait-20,pad-1-right,pad-1-a");
        wait_since_start("RetroAchievements: sign-in card opened", 20);
        resize_client(w, 1280, 720);
        Sleep(800);
        require(capture(w, "ra-card-720"), "the sign-in card picture is empty");
        type_chars(w, wrong + "\r");
        wait_since_start("RetroAchievements: sign-in failed (1)", 20); // WrongPassword
        Sleep(500);
        require(capture(w, "ra-card-wrong-720"), "the wrong-password picture is empty");
        require(log_since_start().find("sign-in card closed") == std::string::npos, "the card closed after a wrong password");
        require(!fs::exists(account), "a wrong password left an account file");
        type_chars(w, password + "\r");
        wait_since_start("RetroAchievements: signed in", 20);
        Sleep(800);
        // Once, after the sign-in: subsets load with the game, and where to choose them (the note's picture).
        wait_since_start("subsets note shown (once, after the sign-in)", 10);
        require(capture(w, "ra-subsets-note-720"), "the subsets note picture is empty");
        wait_since_start("RetroAchievements page not opened (a muted run): https://retroachievements.org/settings, from the subsets note", 30);
        Sleep(800);
        require(capture(w, "ra-signed-in-720"), "the signed-in picture is empty");
        runtime_page_fits("signed in");
        const auto reqs = server.requests();
        require(reqs.size() == 2, std::to_string(reqs.size()) + " sign-in requests, not 2");
        for (const auto& r : reqs)
            require(r.method == "POST" && r.path == "/dorequest.php" && r.user_agent == app::cheevos::kUserAgent &&
                        r.body.find("r=login2&u=" + user + "&p=") == 0,
                    "a sign-in request is not the expected POST");
        require(reqs[0].body == app::cheevos::login_form(user, wrong) && reqs[1].body == app::cheevos::login_form(user, password),
                "the typed passwords did not arrive as typed");
        require(fs::exists(account), "no account file after signing in");
        say("  wrong password refused, card kept; the right one signed in; the account file is there");
        close_normally(w, 30);

        // 1b. The Trainer Card: asked of the pretend service with the saved sign-in, one game at a time.
        const fs::path progress = app::cheevos::progress_file(paths.root);
        w = start(L" --open achievement-list --mute --achievements-server " + url);
        wait_since_start("; pokered 2 of 3 (1 hardcore)", 30);
        wait_since_start("; pokeblue no set", 30);
        require(log_since_start().find("subsets note shown") == std::string::npos, "the subsets note showed again in a later start");
        resize_client(w, 1280, 720);
        Sleep(800);
        require(capture(w, "ra-list-720"), "the Trainer Card picture is empty");
        {
            const std::string shown = log_since_start();
            require(shown.find("; pokered 2 of 3 (1 hardcore)") != std::string::npos, "the card does not show Red's 2 of 3 (1 hardcore)");
            require(shown.find("; pokeblue no set") != std::string::npos, "the card does not say the service has no set for Blue's ROM");
            const auto all = server.requests();
            int asks = 0;
            for (size_t i = 2; i < all.size(); i++) {
                const auto& q = all[i];
                asks++;
                require(q.method == "POST" && q.path == "/dorequest.php" && q.user_agent == app::cheevos::kUserAgent, "a view request is not the expected POST");
                require(q.body.find("&t=" + token) != std::string::npos && q.path.find(token) == std::string::npos,
                        "a view request does not carry the token in its body only");
                require(q.body.find("&p=") == std::string::npos, "a view request carries a password");
            }
            require(asks >= 3 && asks == progress_asked.load(), "the view asked " + std::to_string(asks) + " times");
            const std::string kept = text_of(progress);
            require(kept.find("Second Check") != std::string::npos, "the view's file does not hold Red's list");
            require(kept.find(token) == std::string::npos && kept.find(user) == std::string::npos, "the view's file holds the account");
            say("  the view asked the pretend service %d times (token in the bodies only) and shows Red 2 of 3, 1 in hardcore", asks);
        }
        close_normally(w, 30);

        // 2. A muted game with the account stored: achievements off, no account in its config, no request.
        const size_t asked_before = server.requests().size();
        const fs::path red_cfg = paths.sessions() / "pokered-1" / "retroarch.cfg";
        w = start(L" --play pokered --mute --achievements-server " + url);
        wait_since_start("] running after", 60);
        {
            const std::string t = text_of(red_cfg);
            require(!t.empty(), "no session config while the game runs");
            require(!app::cheevos::config_achievements_on(t) && t.find("cheevos_enable = \"false\"") != std::string::npos,
                    "a muted game has achievements on");
            require(!app::cheevos::config_holds_account(t) && t.find(token) == std::string::npos, "a muted game's config holds the account");
        }
        close_normally(w, 40);
        require(server.requests().size() == asked_before, "a muted game asked the sign-in service");
        say("  a muted game with the account stored: achievements off, no account in its config, nothing asked of the service");

        // 3. The inert account: written into the config, gone once the game runs, in no copied log after a crash.
        w = start(L" --play pokered --mute --inert-account");
        wait_since_start("inert test account (achievements off)", 60);
        wait_since_start("] session config scrubbed", 60);
        {
            const std::string t = text_of(red_cfg);
            require(!t.empty(), "no session config while the game runs");
            require(t.find(token) == std::string::npos && !app::cheevos::config_holds_account(t), "the token is in the config of a running game");
            require(!app::cheevos::config_achievements_on(t), "the inert account turned achievements on");
        }
        // RetroArch never writes the token to its log; the check does, to see the log cleaned. The
        // set-aside is made to fail (a file where the quarantine folder goes), so the session folder
        // is kept with a time stamp, as after a failed set-aside.
        // RetroArch flushes its log as it goes: lines are there while it runs.
        require(!text_of(paths.sessions() / "pokered-1" / "logs" / "retroarch.log").empty(), "RetroArch's log is empty while the game runs");
        const DWORD victim = retroarch_pid(5);
        require(victim != 0, "no RetroArch is running");
        suspend_process(victim, true);
        // An unlock as RetroArch writes it (the inert account never signs in, so the check writes it).
        std::ofstream(paths.sessions() / "pokered-1" / "logs" / "retroarch.log", std::ios::binary | std::ios::app)
            << "[check] token " << token << "\n[INFO] [RCHEEVOS] Awarding achievement 7003: Third Check\n";
        wait_since_start("] achievement unlocked: 7003", 6);
        wait_since_start("'Third Check' at ", 6);
        {
            const std::string l = log_since_start();
            const size_t at = l.find("'Third Check' at ");
            const std::string toast_line = l.substr(at, l.find('\n', at) - at);
            require(toast_line.find("clear of every screen") != std::string::npos, "the achievement toast covers a game screen: " + toast_line);
        }
        require(capture(w, "ra-unlock-toast"), "the toast picture is empty");
        {
            std::string updated;
            bool marked = false;
            for (const auto& g : app::cheevos::load_progress(progress, user, &updated))
                for (const auto& a : g.achievements) marked = marked || (g.game == "pokered" && a.id == 7003 && a.unlocked && a.pending);
            require(marked, "the unlock is not marked (as not checked yet) in the view's file");
        }
        say("  an unlock line in the running game's log: a toast clear of every screen, and marked in the view's list until the service is asked");
        require(!fs::exists(paths.quarantine()), "the quarantine folder is there already");
        std::ofstream(paths.quarantine(), std::ios::binary) << "not a folder";
        const HANDLE vh = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, victim);
        require(vh != NULL, "cannot end RetroArch");
        TerminateProcess(vh, 3);
        WaitForSingleObject(vh, 5000);
        CloseHandle(vh);
        wait_since_start("session ended (4", 20);
        close_normally(w, 30);
        fs::remove(paths.quarantine());
        {
            const std::string copy = text_of(paths.logs() / "pokered-1-retroarch.log");
            require(copy.find("[check] token [hidden]") != std::string::npos && copy.find(token) == std::string::npos,
                    "the copied RetroArch log does not have the token replaced");
            fs::path kept;
            for (const auto& e : fs::directory_iterator(paths.sessions()))
                if (e.path().filename().string().rfind("pokered-1-", 0) == 0) kept = e.path();
            require(!kept.empty(), "the crashed session's folder was not kept (the set-aside did not fail)");
            const std::string kcfg = text_of(kept / "retroarch.cfg"), klog = text_of(kept / "logs" / "retroarch.log");
            require(!kcfg.empty() && kcfg.find(token) == std::string::npos && !app::cheevos::config_holds_account(kcfg),
                    "the kept session folder's config holds the account");
            require(klog.find("[check] token [hidden]") != std::string::npos && klog.find(token) == std::string::npos,
                    "the kept session folder's log holds the token");
            say("  kept folder %s: config without the account, its log with the token replaced; the copied log too",
                kept.filename().string().c_str());
        }
        {
            const auto in_logs = files_holding(paths.logs(), token);
            require(in_logs.empty(), "the token is in a log: " + (in_logs.empty() ? std::string() : in_logs[0]));
            const auto in_sessions = files_holding(paths.sessions(), token);
            require(in_sessions.empty(), "the token is in a session folder: " + (in_sessions.empty() ? std::string() : in_sessions[0]));
            const auto anywhere = files_holding(paths.root, token);
            require(anywhere.empty(), "the token is in " + (anywhere.empty() ? std::string() : anywhere[0]));
        }
        say("  inert account: in the config at the start, gone once the game ran; after a crash (set-aside failed, folder kept) "
            "in no log, session folder or other file of the data folder");

        // 4. Nothing of the password or the token in plain text: the data folder (its APPDATA too)
        // and the check's output (pictures left out).
        for (const fs::path& dir : {o.data, o.out})
            for (const std::string* secret : {&password, &wrong, &token}) {
                const auto hits = files_holding(dir, *secret);
                require(hits.empty(), "a " + std::string(secret == &token ? "token" : "password") + " is in " + (hits.empty() ? "" : hits[0]));
            }
        require(files_holding(paths.logs(), user).empty(), "the account name is in a log");
        say("  no password or token in the data folder (APPDATA and logs included) or the text output (UTF-8, UTF-16 and form-encoded)");

        // 5. Leftovers of a session that ended without clean-up (one kept with a time stamp).
        const std::string leftover = "cheevos_enable = \"true\"\r\ncheevos_hardcore_mode_enable = \"true\"\r\ncheevos_username = \"" +
                                     user + "\"\r\ncheevos_token = \"" + token + "\"\r\nvideo_driver = \"d3d11\"\r\n";
        for (const char* d : {"pokered-1", "pokeblue-1-20261214-010203"}) {
            fs::create_directories(paths.sessions() / d);
            std::ofstream(paths.sessions() / d / "retroarch.cfg", std::ios::binary) << leftover;
        }
        w = start(L" --open achievements --mute --sign-out-at 15");
        wait_since_start("RetroAchievements: the account was taken out of 2 leftover session config(s)", 20);
        resize_client(w, 1280, 720);
        Sleep(800);
        require(capture(w, "ra-page-signed-in-720"), "the page picture is empty");
        runtime_page_fits("signed in, after a restart");
        // The start scrubs them first, then clears the leftover session folders (their saves set aside in
        // quarantine, the config not kept): a config still there must be scrubbed; one gone must have
        // left the token nowhere in the data folder.
        int kept = 0;
        for (const char* d : {"pokered-1", "pokeblue-1-20261214-010203"}) {
            const fs::path cfg = paths.sessions() / d / "retroarch.cfg";
            if (!fs::exists(cfg)) continue;
            kept++;
            const std::string t = text_of(cfg);
            require(t.find(token) == std::string::npos && !app::cheevos::config_holds_account(t), std::string(d) + ": the leftover config still holds the account");
            require(!pv::platform::retroarch::tools_may_attach(t + "network_cmd_port = \"55355\"\r\n", 55355),
                    std::string(d) + ": the tools could drive a session with achievements");
        }
        wait_since_start("leftover session folders: ", 20);
        {
            const auto hits = files_holding(paths.root, token);
            require(hits.empty(), "the token is in " + (hits.empty() ? std::string() : hits[0]) + " after the leftovers were cleared");
        }
        say("  both leftover session configs scrubbed at the start (%d kept, the rest cleared with their folders); the token is in no file", kept);
        // One left after the start: Sign out takes the account out of it.
        require(log_since_start().find("RetroAchievements: signed out") == std::string::npos, "Sign out came too early for the check");
        fs::create_directories(paths.sessions() / "pokegold-1");
        std::ofstream(paths.sessions() / "pokegold-1" / "retroarch.cfg", std::ios::binary) << leftover;
        wait_since_start("RetroAchievements: signed out", 20);
        {
            const std::string t = text_of(paths.sessions() / "pokegold-1" / "retroarch.cfg");
            require(!t.empty() && t.find(token) == std::string::npos && !app::cheevos::config_holds_account(t),
                    "a session config left after the start still holds the account after Sign out");
        }
        say("  a session config left after the start was scrubbed by Sign out");
        Sleep(800);
        require(capture(w, "ra-page-signed-out-720"), "the signed-out picture is empty");
        runtime_page_fits("signed out");
        require(!fs::exists(account) && !fs::exists(fs::path(account).concat(".tmp")), "the account file is still there after Sign out");
        require(!fs::exists(progress), "the achievements view's file is still there after Sign out");
        close_normally(w, 30);
        w = start(L" --open settings-achievements --mute");
        wait_since_start("RetroAchievements: not signed in", 20);
        resize_client(w, 1280, 720);
        Sleep(800);
        require(capture(w, "ra-settings-720"), "the Settings picture is empty");
        close_normally(w, 30);
        for (const fs::path& dir : {o.data, o.out}) {
            const auto hits = files_holding(dir, token);
            require(hits.empty(), "the token is still in " + (hits.empty() ? std::string() : hits[0]));
        }
        server.stop();
        require(answered.load() == 2, "the pretend service was asked " + std::to_string(answered.load()) + " times, not 2");
        say("PASS window achievements: wrong password kept the name and stored nothing; sign-in stored only an encrypted token; "
            "a muted game had achievements off and no account; the inert account left its config once the game ran and no log "
            "kept it after a crash; no password or token in plain text anywhere; leftover session configs scrubbed at the "
            "start and by Sign out; Sign out removed the token and the view's file; the Game runtime page fits 1280x720 signed in "
            "and out; the achievements view showed the pretend service's list; an unlock in the log came up as a toast clear of "
            "every screen");
    }

    // --- the journey: one library from a fresh install through every leg -------------------

    std::string m_yellow, m_gold, m_silver;      // save ids of the journey's other start saves
    std::vector<std::pair<std::string, double>> m_legs; // each leg and its wall time

    void leg(const std::string& name, const std::function<void()>& body) {
        const auto t0 = Clock::now();
        say("leg %s", name.c_str());
        body();
        m_legs.push_back({name, seconds_since(t0)});
        say("  leg %s passed in %.0f s", name.c_str(), seconds_since(t0));
    }

    std::vector<app::CatalogGame> journey_catalog() const {
        const auto text = read_file(o.app / "games.json");
        std::string err;
        return app::parse_games_json(std::string(text.begin(), text.end()), &err);
    }

    // The RAM part of a stored save: a second-generation save may carry the library's clock block.
    std::vector<uint8_t> sram_of(const std::string& game, const std::string& save_id) {
        app::SaveLibrary reader(paths);
        std::string err;
        reader.load(&err);
        const std::vector<uint8_t> all = read_file(reader.canonical_path(save_id));
        if (!linklegs::gen2(game)) return all;
        std::vector<uint8_t> sram, block;
        require(app::gen2::split(all, &sram, &block), game + "'s stored save is not a save with or without a clock block");
        return sram;
    }

    // host.log since `mark`: exactly `want` sessions ended, each clean with its saves stored.
    void sessions_clean_since(size_t mark, int want) {
        std::istringstream log(text_of(paths.host_log()).substr(mark));
        std::string line, found;
        int n = 0;
        while (std::getline(log, line)) {
            if (line.find("session ended") == std::string::npos) continue;
            n++;
            found += "\n  " + line.substr(std::min<size_t>(24, line.size()));
            require(line.find("session ended (1, problem 0), committed=1") != std::string::npos, "a session did not end clean:" + found);
        }
        require(n == want, std::to_string(n) + " sessions ended, not " + std::to_string(want) + found);
    }

    // The test channel of a game the app started (its latest start).
    void attach_game(platform::RetroArchCommands& ch, const std::string& instance) {
        uint16_t c = 0, d = 0;
        test_ports(instance, &c, &d);
        require(ch.attach(c, d, session_cfg_file(instance)), "cannot reach the test channel of " + instance);
    }

    // A folder as the app logs it, for comparing: preferred separators, normalised, no trailing separator, lower case.
    static std::string folder_key(const fs::path& p) {
        std::string s = platform::path_utf8(fs::path(p).make_preferred().lexically_normal());
        while (s.size() > 3 && (s.back() == '\\' || s.back() == '/')) s.pop_back();
        for (char& c : s) c = (char)std::tolower((unsigned char)c);
        return s;
    }
    // The lines of `log` that hold `what`, each without its time stamp and line end.
    static std::vector<std::string> log_lines_with(const std::string& log, const std::string& what) {
        std::vector<std::string> out;
        std::istringstream in(log);
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const size_t at = line.find(what);
            if (at != std::string::npos) out.push_back(line.substr(at));
        }
        return out;
    }
    // A download began: "runtime: install started" with no " from <folder>" (an install from a folder names it).
    static bool download_started(const std::string& log) {
        for (const std::string& l : log_lines_with(log, "runtime: install started"))
            if (l.rfind("runtime: install started from ", 0) != 0) return true;
        return log.find("--pick-folder: no download in a check") != std::string::npos;
    }

    // 1. Setup on a fresh root: the profile name typed in, the game runtime from the offline folder,
    // the ROMs folder, the achievements step skipped (Skip for now, two presses down from Sign in), and
    // the firewall step (pretended: no prompt, no rule changes), each through its step's own button.
    // The fresh install must be complete and hold the same programs as the install the games then run from.
    void journey_setup() {
        const fs::path rt = runtime_dir();
        require(!fs::exists(rt), rt.string() + " is there already: the root is not fresh");
        const std::wstring steps = L"pad-1-a,runtime-folder,wait-runtime,pad-1-a,pad-1-a,wait-5,pad-1-a,wait-2,pad-1-down,pad-1-down,pad-1-a,wait-2,pad-1-a,wait-3,pad-1-a";
        const HWND w = start(L" --mute --firewall-stub missing,accept --pick-folder " +
                             quoted(L"runtime=" + o.runtime_from.wstring() + L"|roms=" + o.roms.wstring()) + L" --then-open " + steps + L"@6");
        // The firewall step must be pretended before anything is pressed: a real one would change a rule.
        wait_log("firewall: stubbed (missing,accept)", 20);
        Sleep(2500);
        type_chars(w, "Tester");
        const auto t0 = Clock::now();
        for (;;) {
            const std::string log = text_of(paths.host_log());
            if (log.find("setup steps done") != std::string::npos) {
                require(log.find("achievements step: skipped for now") != std::string::npos, "the setup went by the achievements step without its Skip");
                require(log.find("sign-in card opened") == std::string::npos, "a press meant for Skip opened the sign-in card");
                break;
            }
            require(log.find("the rest of the list is dropped") == std::string::npos, "the game runtime was not installed: " +
                                                                                           last_line(log, "--then-open wait-runtime"));
            // The press that submits the name must not also press the next step's Download.
            require(!download_started(log), "a press reached Download (refused: the check is offline)");
            require_app_running();
            require(seconds_since(t0) < 300, "setup did not finish within 300 s (" + last_line(log, "--then-open") + ")");
            Sleep(250);
        }
        const std::string roms = platform::path_utf8(fs::path(o.roms).make_preferred().lexically_normal());
        for (const auto until = Clock::now() + std::chrono::seconds(90);;) {
            // "shelf: <n> cartridge(s) from <folder>", the last one (other shelf lines tell its layout)
            const std::string log = text_of(paths.host_log());
            const size_t at = log.rfind(" cartridge(s) from ");
            const size_t line = at == std::string::npos ? std::string::npos : log.rfind('\n', at);
            const std::string shelf = at == std::string::npos ? "" : log.substr(line + 1, log.find('\n', at) - line - 1);
            const size_t from = shelf.find(" cartridge(s) from ");
            if (from != std::string::npos && folder_key(shelf.substr(from + 19)) == folder_key(o.roms) &&
                shelf.find("shelf: 0 ") == std::string::npos)
                break;
            require_app_running();
            require(Clock::now() < until, "the shelf never showed the ROMs folder's carts (" + shelf + ")");
            Sleep(250);
        }
        Sleep(2500);
        require(capture(w, "journey-1-shelf"), "the shelf picture is empty");
        close_normally(w, 40);
        const std::string log = text_of(paths.host_log());
        require(count_of(log, "--pick-folder: the runtime folder dialog answered with ") == 1 &&
                    count_of(log, "--pick-folder: the roms folder dialog answered with ") == 1 &&
                    log.find("answer left; the folder dialog is cancelled") == std::string::npos,
                "the two folder questions were not each answered once");
        require(log.find("--then-open wait-runtime: the game runtime is ready") != std::string::npos, "the runtime never reported ready");
        require(!download_started(log), "a download was started");
        {
            const auto started = log_lines_with(log, "runtime: install started from ");
            require(started.size() == 1 && folder_key(started[0].substr(30)) == folder_key(o.runtime_from),
                    "the game runtime was not installed once from " + o.runtime_from.string());
            // Nothing was installed before the game runtime step's own "Use a folder".
            const size_t use = log.find("--then-open runtime-folder: Use a folder"), install = log.find("runtime: install started");
            require(use != std::string::npos && install > use, "an install began before \"Use a folder\" was pressed");
        }
        // What setup stored.
        std::string err;
        const app::Json cfg = app::Json::parse(text_of(paths.config()), &err);
        require(err.empty() && cfg["profileName"].as_string("") == "Tester" && cfg["setupDone"].as_bool(false),
                "config.json has no profile or setup is not done");
        require(folder_key(platform::path_from_utf8(cfg["romsFolder"].as_string(""))) == folder_key(o.roms),
                "the ROMs folder was not stored: " + cfg["romsFolder"].as_string(""));
        // The fresh install: the marker and the same programs as the install the games run from.
        require(fs::is_regular_file(rt / app::RuntimePaths::kMarker), "the fresh install has no marker");
        for (const char* f : {"retroarch.exe", "cores/gambatte_libretro.dll", "cores/mupen64plus_next_libretro.dll"}) {
            require(fs::is_regular_file(rt / f) && fs::is_regular_file(o.runtime / f), std::string(f) + " is missing on one side");
            const auto fresh = read_file(rt / f);
            require(!fresh.empty() && fresh == read_file(o.runtime / f), std::string(f) + " of the fresh install differs from " + o.runtime.string());
        }
        // The library: the ROMs folder and every cart of the journey.
        app::SaveLibrary library(paths);
        err.clear();
        library.load(&err);
        require(err.empty(), "library.json cannot be read: " + err);
        std::string folder;
        std::set<std::string> found;
        for (const auto& e : library.rom_scan(&folder))
            if (e.recognised()) found.insert(e.game_id);
        for (const char* id : {"pokered", "pokeyellow", "pokegold", "pokesilver", "pokestadium", "pokestadium2"})
            require(found.count(id), std::string("the ROMs folder scan has no ") + id);
        say("  setup: name typed, game runtime installed from %s into %s (same programs as %s), ROMs folder %s with %zu "
            "recognised games, firewall step pretended; journey-1-shelf.png",
            o.runtime_from.string().c_str(), rt.string().c_str(), o.runtime.string().c_str(), roms.c_str(), found.size());
    }

    // 2. Red from the fresh install itself. It has no firewall rule of its own, so the app starts it
    // without the command interface (a player who skipped the rule); it must still run and close clean.
    void journey_fresh_boot() {
        const size_t mark = log_size();
        const HWND w = start(L" --play pokered --mute");
        const std::string t = wait_log_after(mark, "game window shown", 60);
        require(t.find("no verified block rule; starting without commands") != std::string::npos,
                "the fresh install's game had the command interface (a firewall rule for it?)");
        Sleep(4000);
        const DWORD ra = retroarch_pid(1);
        require(ra != 0, "no RetroArch is running");
        const HWND game = only_game_window(w, ra);
        require(game != NULL, "no game window is visible");
        const auto px = game_picture(game, "journey-2-fresh-red");
        require(platform::is_first_frame((const uint32_t*)px.data(), px.size() / 4), "Red from the fresh install shows no picture");
        close_normally(w, 40);
        require(text_of(paths.host_log()).substr(mark).find("session ended (1, problem 0)") != std::string::npos,
                "Red from the fresh install did not end clean");
        no_locks_left();
        say("  Red ran from the fresh install without commands and closed clean (journey-2-fresh-red.png)");
    }

    // 3. The start saves into the library, each into its cartridge (the Saves page's import).
    void journey_saves() {
        std::string err;
        std::vector<app::InstalledGame> installed;
        for (const auto& g : journey_catalog())
            if (g.id == "pokered" || g.id == "pokeyellow" || g.id == "pokegold" || g.id == "pokesilver") installed.push_back({g});
        require(installed.size() == 4, "games.json lacks one of Red, Yellow, Gold and Silver");
        app::SaveLibrary library(paths);
        library.load(&err);
        require(err.empty(), "library.json cannot be read: " + err);
        library.set_installed(installed);
        for (const auto& g : installed)
            require(!library.cartridge_save(g.game.id).empty(), g.game.id + " has no cartridge save after it was installed");
        std::set<std::string> ids;
        auto put = [&](const std::string& game, const fs::path& file, std::string* id) {
            const size_t before = library.saves_for_game(game).size();
            if (library.import_save(game, file, id, &err) != app::SaveEdit::Ok) require(false, "cannot import " + file.string() + ": " + err);
            require(!id->empty() && ids.insert(*id).second && library.saves_for_game(game).size() == before + 1,
                    "importing " + file.string() + " did not add one new save (" + *id + ")");
            if (library.cartridge_save(game) != *id) library.swap(game, *id);
            require(library.cartridge_save(game) == *id, "the imported save is not in " + game + "'s cartridge");
        };
        put("pokered", o.save_a, &m_red);
        put("pokeyellow", o.save_b, &m_yellow);
        put("pokegold", o.gold, &m_gold);
        put("pokesilver", o.silver, &m_silver);
        say("  saves: A in Red (%s), B in Yellow (%s), Gold (%s), Silver (%s)", m_red.c_str(), m_yellow.c_str(), m_gold.c_str(), m_silver.c_str());
    }

    int m_represses[2] = {-1, -1}; // presses again at the console of each side in the last linked start

    // The app's relay trace of the start that just ended, beside its pictures.
    void keep_trace(const std::string& picture) {
        if (o.no_trace) return;
        const fs::path from = paths.logs() / "relay-trace.log", to = o.out / (picture + "-relay-trace.log");
        std::error_code ec;
        if (!fs::exists(from, ec)) {
            say("  (no relay trace to keep: %s is missing)", from.string().c_str());
            return;
        }
        fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
        if (ec) say("  (the relay trace could not be kept: %s)", ec.message().c_str());
    }

    // Seconds since midnight of a "hh:mm:ss.mmm" stamp; -1 when it is not one.
    static double clock_of(const std::string& t) {
        unsigned h, m, sec, ms;
        return sscanf(t.c_str(), "%u:%u:%u.%u", &h, &m, &sec, &ms) == 4 ? h * 3600.0 + m * 60 + sec + ms / 1000.0 : -1;
    }

    // A press again at the console is the game's own wait running out (the other one came too late),
    // never cover for a stall: allowed only when the start was made late on purpose (--late-console of
    // at least 14 s), or when the relay's trace shows the giving up first: the game that drives the
    // clock repeated one byte for at least 10 s and the other answered only "no data" (FE), and that
    // ended before the first player stood at its console with no link.
    void represses_allowed(const std::string& picture, const char* label) {
        if (m_represses[0] <= 0 && m_represses[1] <= 0) return;
        const std::string what = std::string(label) + ": pressed again at the console (" + std::to_string(m_represses[0]) + ", " +
                                 std::to_string(m_represses[1]) + ")";
        if (o.late_console >= 14) {
            say("  %s, as asked (--late-console %d)", what.c_str(), o.late_console);
            return;
        }
        double first_idle = -1;
        {
            std::istringstream in(text_of(o.out / (picture + "-marks.log")));
            for (std::string line; std::getline(in, line);)
                if (line.find("stands at the console with no link") != std::string::npos) {
                    first_idle = clock_of(line.substr(0, 12));
                    break;
                }
        }
        require(!o.no_trace, what + " in a run without a trace: nothing shows that the game gave up first");
        const std::string trace = text_of(o.out / (picture + "-relay-trace.log"));
        double zero_clock = -1, zero_local = -1;
        {
            const size_t at = trace.find("relay clock ");
            char local[16] = {};
            if (at != std::string::npos && sscanf(trace.c_str() + at, "relay clock %lf s at %12s", &zero_clock, local) == 2)
                zero_local = clock_of(local);
        }
        require(first_idle >= 0 && zero_local >= 0, what + ": the marks or the trace's start time cannot be read");
        // Runs of one repeated request answered FE, in local time; the last one that ended before
        // the first press again.
        std::istringstream in(trace);
        double run_from = -1, run_to = -1, gave_up_local = -1;
        std::string run_byte, pending;
        auto run_ended = [&] {
            const double end = zero_local + (run_to - zero_clock);
            if (run_from >= 0 && run_to - run_from >= 10 && end <= first_idle) gave_up_local = end;
        };
        for (std::string line; std::getline(in, line);) {
            double t = 0;
            char g[8] = {}, kind[16] = {}, frame[8] = {};
            if (sscanf(line.c_str(), "%lf %7s -> %15s %7s", &t, g, kind, frame) != 4) continue;
            const std::string k = kind, f = frame;
            if (k == "request") {
                if (f.substr(0, 2) != run_byte) {
                    run_ended();
                    run_byte = f.substr(0, 2);
                    run_from = t;
                }
                pending = run_byte;
            } else if (k == "answer" && !pending.empty()) {
                if (f.substr(0, 2) == "FE") run_to = t;
                else run_from = -1, run_byte.clear();
                pending.clear();
            }
        }
        run_ended();
        require(gave_up_local >= 0,
                what + " without --late-console 14 or more, and the trace does not show the game giving up first");
        say("  %s: the game gave up waiting first (one byte answered only with no data for 10 s or more, ended %.1f s before)", what.c_str(),
            first_idle - gave_up_local);
    }

    // One start of two games joined by the app's cable (--relay-trace on), played over their test
    // channels at real speed: `mode` as play_side knows it (battle-start: both at the first FIGHT
    // menu); `then_save`: out of the room and saved. Afterwards both sessions ended clean and each
    // stored save holds `want`. The relay's trace and the players' marks are kept beside `picture`
    // in --out. Returns the first game's battle result.
    int linked_start(const std::string ids[2], const std::string saves[2], const linklegs::Party want[2], const std::string& mode,
                     bool then_save, const std::string& picture, const std::string& tag) {
        const std::string& a = ids[0];
        const std::string& b = ids[1];
        int results[2] = {2, 2};
        m_represses[0] = m_represses[1] = -1; // not known until both players are through
        const size_t mark = log_size();
        const std::wstring pair = wide(a + "," + b);
        const HWND w = start(L" --play " + pair + L" --link " + pair + L" --mute --test-pads" + (o.no_trace ? L"" : L" --relay-trace"));
        // The players' marks, in local time beside the trace's first line.
        std::ofstream marks(o.out / (picture + "-marks.log"));
        std::mutex marks_m;
        auto stamp = [] {
            SYSTEMTIME st;
            GetLocalTime(&st);
            char b[16];
            snprintf(b, sizeof b, "%02u:%02u:%02u.%03u", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
            return std::string(b);
        };
        linklegs::g_mark = [&](int side, const std::string& what) {
            std::lock_guard<std::mutex> lock(marks_m);
            marks << stamp() << " side " << side << " (" << ids[side] << "): " << what << "\n" << std::flush;
        };
        struct Unmark {
            ~Unmark() { linklegs::g_mark = nullptr; }
        } unmark;
        // Whichever way this start ends: the app closed (as the close box does, else ended with its
        // games), then the relay's trace kept in --out.
        struct Ending {
            WindowCheck& c;
            HWND w;
            std::string picture;
            ~Ending() {
                try {
                    if (c.m_process) {
                        try {
                            c.close_normally(w, 60);
                        } catch (const std::exception& e) {
                            c.say("  (the app did not close normally: %s; ended)", e.what());
                            c.end_app();
                        }
                    }
                    c.keep_trace(picture);
                } catch (...) {
                }
            }
        } ending{*this, w, picture};
        wait_live_games(w, 2, 60);
        wait_log_after(mark, "plugged in (connecting)", 60);
        platform::RetroArchCommands ch[2];
        for (int i = 0; i < 2; i++) attach_game(ch[i], ids[i] + "-1");
        linkplay::Meeting meeting;
        std::atomic<int> in_room{0}, at_center{0};
        const std::atomic<bool> plugged{true}; // the app joined them as both started
        std::mutex m;
        linkplay::Player* active[2] = {nullptr, nullptr};
        std::string errors[2];
        std::thread players[2];
        const bool battle = mode == "battle" || mode == "battle-start";
        for (int i = 0; i < 2; i++)
            players[i] = std::thread([&, i] {
                linkplay::RuntimePad pad(ch[i]);
                auto side = [&](auto& p) {
                    {
                        std::lock_guard<std::mutex> lock(m);
                        active[i] = &p;
                    }
                    try {
                        p.battle_start_only = mode == "battle-start";
                        linklegs::play_side(p, i, mode, meeting, in_room, at_center, plugged, battle, &results[i]);
                        linklegs::mark(i, "done");
                        if (then_save) {
                            p.leave_room();
                            p.save_game();
                        }
                    } catch (const linkplay::Interrupted&) {
                        errors[i] = "stopped: the other game failed\n" + p.last_screen();
                    } catch (const std::exception& e) {
                        errors[i] = std::string(e.what()) + "\n" + p.last_screen();
                        linklegs::mark(i, "FAILED: " + std::string(e.what()));
                    }
                    std::lock_guard<std::mutex> lock(m);
                    active[i] = nullptr;
                    if (!errors[i].empty()) {
                        meeting.cancel();
                        if (active[1 - i]) active[1 - i]->stop();
                    }
                };
                try {
                    if (linklegs::gen2(ids[i])) {
                        linkplay::Gen2Player p(pad, ids[i], 41 + i);
                        side(p);
                    } else {
                        linkplay::Player p(pad, ids[i], 41 + i);
                        side(p);
                    }
                } catch (const std::exception& e) {
                    // The player could not even be made: the other side must not wait for it.
                    std::lock_guard<std::mutex> lock(m);
                    errors[i] = e.what();
                    meeting.cancel();
                    if (active[1 - i]) active[1 - i]->stop();
                }
            });
        for (auto& t : players) t.join();
        require_app_running();
        if (!errors[0].empty() || !errors[1].empty()) {
            // Where each game stands, and whether it still runs (its divider moves) or is blocked.
            for (int i = 0; i < 2; i++) {
                std::vector<uint8_t> d1, d2, at;
                const bool r1 = ch[i].read(0xFF04, 1, &d1);
                Sleep(100);
                const bool r2 = ch[i].read(0xFF04, 1, &d2);
                std::string state = !r1 || !r2 ? "does not answer memory reads" : d1 != d2 ? "runs" : "is blocked (its divider stands)";
                if (linklegs::gen2(ids[i])) {
                    const linkplay::Gen2Ram r = linkplay::Gen2Ram::of(ids[i]);
                    std::vector<uint8_t> map, link, battle;
                    if (ch[i].read(r.map_group, 2, &map) && ch[i].read(r.serial_status, 1, &link) && ch[i].read(r.battle_mode, 1, &battle) &&
                        map.size() == 2 && link.size() == 1 && battle.size() == 1) {
                        char b[80];
                        snprintf(b, sizeof b, "; map %u.%u, link %02X, battle %02X", map[0], map[1], link[0], battle[0]);
                        state += b;
                    }
                }
                say("  after the failure %s %s", ids[i].c_str(), state.c_str());
                linklegs::mark(i, "after the failure: " + state);
            }
            capture(w, picture + "-failed");
            require(false, "the " + tag + " leg failed (" + mode + "):\n  " + a + ": " + errors[0] + "\n  " + b + ": " + errors[1]);
        }
        // A battle that was fought: each game saw its end (won or lost), and they agree.
        if (mode == "battle-start")
            require(results[0] == 3 && results[1] == 3, "the battle did not start on both games");
        else if (mode != "trade")
            require((results[0] == 1 || results[0] == -1) && results[0] == -results[1],
                    "the battle did not end with one winner both games agree on (" + std::to_string(results[0]) + ", " +
                        std::to_string(results[1]) + ")");
        // Both pressed again at the console as often (they meet for it); how often is checked by the caller.
        {
            const auto n = meeting.keyed_count(linklegs::kConsoleAgain);
            m_represses[0] = (int)n[0];
            m_represses[1] = (int)n[1];
            require(n[0] == n[1], "the two games pressed again at the console a different number of times (" +
                                      std::to_string(n[0]) + ", " + std::to_string(n[1]) + ")");
        }
        require(capture(w, picture), "cannot capture the games");
        close_normally(w, 60); // the guard keeps the trace
        sessions_clean_since(mark, 2);
        no_locks_left();
        // The trade is stored; a battle changes nothing a trade carries.
        for (int i = 0; i < 2; i++) {
            const std::vector<uint8_t> now = sram_of(ids[i], saves[i]);
            require(linklegs::valid_save(ids[i], now), ids[i] + "'s stored save is not valid");
            const std::string d = linklegs::party_differences(ids[i], want[i], linklegs::party_in_save(ids[i], now));
            require(d.empty(), ids[i] + "'s stored save does not hold the party of one trade (" + d + ")");
        }
        return results[0];
    }

    // 4./5. Two games joined by the app's cable, played over their test channels at real speed: a
    // trade of the first Pokémon each, then out of the room (a reset in the first generation, out of
    // the door in the second) and back in for a battle, in the same start. Afterwards the library holds both saves valid,
    // each with the other's Pokémon (everything a trade carries unchanged), and both games agree on
    // who won.
    void journey_link(const std::string& a, const std::string& sa, const std::string& b, const std::string& sb, const std::string& tag) {
        const std::string ids[2] = {a, b}, saves[2] = {sa, sb};
        linklegs::Party start_party[2];
        for (int i = 0; i < 2; i++) {
            start_party[i] = linklegs::party_in_save(ids[i], sram_of(ids[i], saves[i]));
            require(!start_party[i].mons.empty(), ids[i] + "'s save has no party");
        }
        linklegs::Party want[2] = {start_party[0], start_party[1]};
        linklegs::trade_first(want[0], want[1]);
        const int won = linked_start(ids, saves, want, "trade-battle", false, "journey-" + tag + "-after", tag);
        represses_allowed("journey-" + tag + "-after", tag.c_str());
        say("  %s and %s: traded their first Pokemon and battled (%s won) on the app's cable, the battle on a second "
            "visit in the same start; the library holds both saves valid with the traded parties; pressed again at the "
            "console: %d, %d", a.c_str(), b.c_str(), won > 0 ? a.c_str() : b.c_str(), std::max(0, m_represses[0]),
            std::max(0, m_represses[1]));
    }

    // Gold and Silver joined by the app's cable, --runs starts in a row, each from the start saves
    // (gen2\gold_cable.sav, gen2\silver_cable.sav beside --save-a, or --gold/--silver): --mode
    // battle-start (both reach the first FIGHT menu, then the app closes), battle (a whole battle),
    // or trade-battle (a trade, out of the room and back in, and a battle, in one start). Each start's
    // relay trace and marks are kept in --out. Stops at the first failure.
    // FireRed and LeafGreen linked through the app: the dialog (Cancel, then Restart and link), both
    // started again on gpSP (FireRed hosts on a free loopback port, LeafGreen joins 127.0.0.1), the
    // cable plugs in, the achievements-off badge, a trade played to its save, the unplug dialog
    // (Unplug and restart), both back on mGBA, and the traded Pokémon in both library saves.
    // A Game Boy Advance cart started connected to a running one: FireRed runs on mGBA; LeafGreen's
    // top-row menu offers Start connected to FireRed (enabled), answered Cancel (nothing starts);
    // then LeafGreen dropped on FireRed's handheld, answered Restart and link: LeafGreen starts on
    // gpSP at once and hosts, FireRed restarts on gpSP and joins. The unplug dialog is captured
    // (every line whole) and answered Keep linked.
    void gen3_start() {
        m_own_appdata = true;
        fresh_profile(true);
        const fs::path fr_file = o.gen3_saves / "firered" / "firered-center.srm", lg_file = o.gen3_saves / "leafgreen" / "leafgreen-center.srm";
        std::string fr_id, lg_id;
        import_gen3_saves(fr_file, lg_file, &fr_id, &lg_id);
        const std::string runtime_before = listing(o.runtime), roms_before = listing(o.roms);
        const auto t0 = Clock::now();
        const HWND w = start(L" --play pokefirered --mute --test-pads"
                             L" --then-open wait-12,cart-menu-pokeleafgreen,cart-connect,wait-6,drop-pokeleafgreen-1,wait-30,unplug"
                             L" --answer-restart cancel,restart,keep");
        resize_client(w, 1280, 720);
        wait_live_games(w, 1, 40);
        std::string log = wait_log("[pokefirered-1] core mgba", 5);

        // The cart menu: Start connected to FireRed is enabled; pressed, the dialog asks (Cancel focused).
        log = wait_log("--then-open cart-menu-pokeleafgreen: open", 30);
        Sleep(700);
        require(capture(w, "gen3-start-menu"), "cannot capture the cart menu");
        log = wait_log("--then-open cart-connect: ", 10);
        require(last_line(log, "--then-open cart-connect: ").find("is enabled; pressed") != std::string::npos,
                "Start connected to FireRed is not enabled in LeafGreen's menu: " + last_line(log, "--then-open cart-connect: "));
        log = wait_log("link dialog: ", 10);
        require(log.find("link dialog: pokefirered-1 would start again on gpsp and pokeleafgreen start linked to it (Cancel focused)") !=
                    std::string::npos,
                "the start-connected dialog does not name FireRed restarting and LeafGreen starting linked, on Cancel");
        Sleep(500);
        require(capture(w, "gen3-start-dialog"), "cannot capture the start-connected dialog");
        log = wait_log("link dialog answered: Cancel", 10);
        Sleep(1500);
        log = text_of(paths.host_log());
        require(log.find("Play: pokeleafgreen") == std::string::npos && log.find("restart: pokefirered") == std::string::npos,
                "Cancel started LeafGreen or restarted FireRed");
        require(live_games(w).size() == 1, "after Cancel FireRed is not running on its own");
        say("  menu: Start connected to FireRed enabled (gen3-start-menu.png); the dialog on Cancel (gen3-start-dialog.png); Cancel started nothing");

        // The drop, answered Restart and link.
        log = wait_log("top-row cart pokeleafgreen dropped: starts connected", 20);
        wait_log("link dialog answered: Restart and link", 15);
        const auto asked = Clock::now();
        log = wait_log("both games run on gpsp; the cable plugs in", 60);
        say("  both on gpSP and the cable in %.1f s after the yes", seconds_since(asked));
        require(last_line(log, "Play: pokeleafgreen").find(" on gpsp") != std::string::npos, "LeafGreen did not start on gpSP: " + last_line(log, "Play: pokeleafgreen"));
        require(log.find("[pokeleafgreen-1] core mgba") == std::string::npos, "LeafGreen started on mGBA first");
        require(count_of(log, "starting again on gpsp") == 1 && log.find("restart: pokefirered-1 turned off") != std::string::npos,
                "FireRed alone was expected to start again on gpSP");
        require(log.find("[pokeleafgreen-1] link host on port ") != std::string::npos, "LeafGreen does not host the link");
        const std::string client = last_line(log, "[pokefirered-1] link client of ");
        require(client.rfind("[pokefirered-1] link client of 127.0.0.1 port ", 0) == 0, "FireRed does not join on 127.0.0.1");
        say("  %s; %s", last_line(log, "[pokeleafgreen-1] link host on port ").c_str(), client.c_str());
        log = wait_log("the games talk", 45);
        wait_log_count("achievements-off badge at", 2, 20);
        Sleep(1500);
        require(live_games(w).size() == 2, "two game windows were expected on gpSP");
        require(capture(w, "gen3-start-linked"), "cannot capture the linked games");
        {
            const std::string lib = text_of(paths.library());
            require(count_of(lib, "\"linked\":true") + count_of(lib, "\"linked\": true") == 2, "the two saves are not marked as played linked");
        }
        log = text_of(paths.host_log());
        require(count_of(log, "link toast 'Link cable connected'") == 1, "not exactly one 'connected' toast");
        say("  linked: RetroArch says the client joined; the badge on both; both saves marked (gen3-start-linked.png)");

        // The unplug dialog, every line whole; Keep linked keeps the link.
        log = wait_log("unplug dialog: ", 45);
        require(log.find("(Keep linked focused)") != std::string::npos, "the unplug dialog does not open on Keep linked");
        Sleep(600);
        require(capture(w, "gen3-start-unplug"), "cannot capture the unplug dialog");
        wait_log("unplug dialog answered: Keep linked", 10);
        Sleep(1000);
        log = text_of(paths.host_log());
        require(log.find("starting again on mgba") == std::string::npos, "Keep linked restarted a game");
        say("  unplug dialog captured (gen3-start-unplug.png); Keep linked kept both on gpSP");
        close_normally(w, 40);
        no_locks_left();
        require(!fs::exists(o.data / "appdata" / "RetroArch"), "RetroArch wrote to APPDATA");
        require(listing(o.runtime) == runtime_before, "something in the game runtime folder changed");
        require(listing(o.roms) == roms_before, "something in the ROMs folder changed");
        say("  the whole run took %.0f s", seconds_since(t0));
        say("PASS window gen3-start");
    }

    // FireRed's and LeafGreen's Center saves imported into the fresh library, in their cartridges.
    void import_gen3_saves(const fs::path& fr_file, const fs::path& lg_file, std::string* fr_out, std::string* lg_out) {
        std::string& fr_id = *fr_out;
        std::string& lg_id = *lg_out;
        {
            const auto text = read_file(o.app / "games.json");
            std::string err;
            const auto catalog = app::parse_games_json(std::string(text.begin(), text.end()), &err);
            app::InstalledGame fr, lg;
            for (const auto& g : catalog) {
                if (g.id == "pokefirered") fr.game = g;
                if (g.id == "pokeleafgreen") lg.game = g;
            }
            require(fr.game.id == "pokefirered" && lg.game.id == "pokeleafgreen", "games.json has no FireRed or LeafGreen");
            app::SaveLibrary library(paths);
            library.load(&err);
            library.set_installed({fr, lg});
            if (library.import_save("pokefirered", fr_file, &fr_id, &err) != app::SaveEdit::Ok) require(false, "cannot import " + fr_file.string() + ": " + err);
            if (library.import_save("pokeleafgreen", lg_file, &lg_id, &err) != app::SaveEdit::Ok) require(false, "cannot import " + lg_file.string() + ": " + err);
            if (library.cartridge_save("pokefirered") != fr_id) library.swap("pokefirered", fr_id);
            if (library.cartridge_save("pokeleafgreen") != lg_id) library.swap("pokeleafgreen", lg_id);
            require(!library.record(fr_id)->linked && !library.record(lg_id)->linked, "an imported save starts marked as linked");
        }
    }

    void gen3() {
        m_own_appdata = true;
        fresh_profile(true);
        const fs::path fr_file = o.gen3_saves / "firered" / "firered-center.srm", lg_file = o.gen3_saves / "leafgreen" / "leafgreen-center.srm";
        constexpr uint32_t kFireOt = 46696u | 14875u << 16, kLeafOt = 37678u | 32754u << 16;
        std::string fr_id, lg_id;
        import_gen3_saves(fr_file, lg_file, &fr_id, &lg_id);
        const std::string runtime_before = listing(o.runtime), roms_before = listing(o.roms);
        FlashWatch watch(m_desk ? m_desk : (m_desk = CreateDesktopW(L"pokevault-check", NULL, NULL, 0, GENERIC_ALL, NULL)));
        watch.start();
        const auto t0 = Clock::now();
        // Plugged at 15 s (answered Cancel), again at 18 s (Restart and link); unplugged at 720 s
        // (answered Unplug and restart).
        const HWND w = start(L" --play pokefirered,pokeleafgreen --mute --test-pads --unplug-at 720"
                             L" --then-open wait-15,plug-1-2,wait-3,plug-1-2 --answer-restart cancel,restart,restart");
        resize_client(w, 1280, 720);
        wait_live_games(w, 2, 40);
        std::string log = wait_log("[pokeleafgreen-1] core mgba", 5);
        require(log.find("[pokefirered-1] core mgba") != std::string::npos, "FireRed does not start on mGBA");
        std::vector<RECT> mgba_rects, gpsp_rects, back_rects;
        auto game_rects = [&](std::vector<RECT>* rects) {
            rects->clear();
            for (const WinState& s : live_games(w)) {
                require(!(s.style & (WS_CAPTION | WS_THICKFRAME | WS_SYSMENU)) && (s.ex & WS_EX_TOOLWINDOW), "a game window is not the app's");
                rects->push_back(s.r);
            }
        };
        game_rects(&mgba_rects);

        // The first plug: the dialog, Cancel focused; Cancel changes nothing.
        log = wait_log("link dialog: ", 30);
        require(log.find("would start again on gpsp for the link (Cancel focused)") != std::string::npos, "the link dialog does not open on Cancel");
        Sleep(600);
        require(capture(w, "gen3-dialog"), "cannot capture the link dialog");
        log = wait_log("link dialog answered: Cancel", 10);
        Sleep(1500);
        log = text_of(paths.host_log());
        require(log.find("restart: pokefirered") == std::string::npos && log.find("restart: pokeleafgreen") == std::string::npos &&
                    log.find("plugged in") == std::string::npos,
                "Cancel restarted a game or plugged a cable");
        require(live_games(w).size() == 2, "after Cancel both games are not running on");
        say("  plug 1: the link dialog with Cancel focused (gen3-dialog.png); Cancel left both on mGBA, no cable");

        // The second plug, answered Restart and link: both on gpSP, FireRed hosting.
        wait_log("link dialog answered: Restart and link", 30);
        const auto asked = Clock::now();
        log = wait_log("both games run on gpsp; the cable plugs in", 90);
        say("  both on gpSP and the cable in %.1f s after the yes", seconds_since(asked));
        require(count_of(log, "starting again on gpsp") == 2, "not both games started again on gpSP");
        require(log.find("[pokefirered-1] link host on port ") != std::string::npos, "FireRed does not host the link");
        const std::string client = last_line(log, "[pokeleafgreen-1] link client of ");
        require(client.rfind("[pokeleafgreen-1] link client of 127.0.0.1 port ", 0) == 0, "LeafGreen does not join on 127.0.0.1");
        const std::string host = last_line(log, "[pokefirered-1] link host on port ");
        say("  %s; %s", host.c_str(), client.c_str());
        for (const char* inst : {"pokefirered-1", "pokeleafgreen-1"}) {
            const std::string co = text_of(paths.sessions() / inst / "config" / "core-options.cfg");
            require(co.find("gpsp_serial = \"mul_poke\"") != std::string::npos && co.find("gpsp_bios = \"builtin\"") != std::string::npos,
                    std::string(inst) + " is not set up for the cable on gpSP");
            const std::string cfg = text_of(session_cfg_file(inst));
            require(cfg.find("cheevos_enable = \"false\"") != std::string::npos && cfg.find("cheevos_token") == std::string::npos,
                    std::string(inst) + ": achievements are not off on gpSP");
            require(cfg.find("netplay_public_announce = \"false\"") != std::string::npos && cfg.find("netplay_use_mitm_server = \"false\"") != std::string::npos,
                    std::string(inst) + ": netplay could go online");
        }
        {
            const std::string lib = text_of(paths.library());
            require(count_of(lib, "\"linked\":true") + count_of(lib, "\"linked\": true") == 2, "the two saves are not marked as played linked");
        }
        say("  both saves marked as played linked in library.json; gpSP's cable options set; achievements off");
        wait_log("connecting, the plug ends pulse", 30);
        log = wait_log("the games talk", 60);
        wait_log_count("achievements-off badge at", 2, 20);
        Sleep(1500);
        game_rects(&gpsp_rects);
        require(gpsp_rects.size() == 2, "two game windows were expected on gpSP");
        require(capture(w, "gen3-linked"), "cannot capture the linked games");
        log = text_of(paths.host_log());
        require(count_of(log, "link toast 'Link cable connected'") == 1, "not exactly one 'connected' toast");
        require(log.find("COVERS A SCREEN") == std::string::npos, "a toast covered a game screen");
        say("  linked: RetroArch says the client joined; one 'connected' toast; the badge on both (gen3-linked.png)");

        // Where the two RetroArch talk: loopback only.
        {
            std::set<DWORD> ra;
            for (DWORD pid : job_pids())
                if (pid != m_pid && is_retroarch(pid)) ra.insert(pid);
            std::string lines;
            if (FILE* f = _popen("netstat -ano", "r")) {
                char buf[512];
                while (fgets(buf, sizeof buf, f)) {
                    std::istringstream in(buf);
                    std::string proto, local, remote, state;
                    DWORD pid = 0;
                    in >> proto >> local >> remote;
                    if (proto == "UDP") in >> pid; // UDP lines have no state
                    else in >> state >> pid;
                    if (!ra.count(pid)) continue;
                    lines += buf;
                    const bool ok = remote.rfind("127.0.0.1:", 0) == 0 || remote.rfind("0.0.0.0:", 0) == 0 || remote == "*:*" ||
                                    remote.rfind("[::]:", 0) == 0;
                    require(ok, "a RetroArch of the link talks to " + remote);
                }
                _pclose(f);
            }
            std::ofstream(o.out / "gen3-netstat.txt") << lines;
            require(lines.find("127.0.0.1:") != std::string::npos, "netstat shows no loopback connection of the link");
            say("  netstat: the linked RetroArch (pids %zu) only listen or talk on loopback (gen3-netstat.txt)", ra.size());
        }

        // The trade: both to the Trade Center, seated, the first Pokémon of each traded.
        platform::RetroArchCommands ch[2];
        const char* instances[2] = {"pokefirered-1", "pokeleafgreen-1"};
        for (int i = 0; i < 2; i++) {
            uint16_t c = 0, d = 0;
            test_ports(instances[i], &c, &d);
            require(ch[i].attach(c, d, session_cfg_file(instances[i])), "cannot reach the test channel of " + std::string(instances[i]));
        }
        std::string errors[2];
        std::atomic<int> in_center{0}, seated{0};
        std::thread players[2];
        const auto trade_t = Clock::now();
        for (int i = 0; i < 2; i++)
            players[i] = std::thread([&, i] {
                try {
                    linkplay::RuntimePad pad(ch[i]);
                    linkplay::gen3::Player p(pad, instances[i]);
                    p.boot(60);
                    say("  %s: standing at the counter after %.0f s", instances[i], seconds_since(trade_t));
                    p.to_trade_center(150);
                    say("  %s: in the Trade Center after %.0f s", instances[i], seconds_since(trade_t));
                    in_center++;
                    const linkplay::gen3::Where at = p.where();
                    p.sit(at.x <= 5 ? 4 : 7, 5, 240);
                    say("  %s: seated after %.0f s", instances[i], seconds_since(trade_t));
                    seated++;
                    // Nothing is pressed until both sit (a press while the other walks can break the link).
                    for (int w = 0; seated < 2 && w < 2400; w++) p.sleep(0.1);
                    if (seated < 2) throw std::runtime_error(std::string(instances[i]) + ": the other game never sat down");
                    p.trade_first(i == 0 ? kLeafOt : kFireOt, 240);
                    say("  %s: the trade is saved after %.0f s", instances[i], seconds_since(trade_t));
                } catch (const std::exception& e) {
                    errors[i] = e.what();
                }
            });
        for (auto& t : players) t.join();
        require(capture(w, "gen3-after-trade"), "cannot capture after the trade");
        // A trade that did not complete fails the run at its end: the unplug and the way back are
        // still checked (the library's traded Pokémon are not).
        const bool traded = errors[0].empty() && errors[1].empty();
        const std::string trade_error = traded ? std::string() : "the trade did not complete: " + errors[0] + " | " + errors[1];
        if (traded) say("  traded in %.0f s (gen3-after-trade.png)", seconds_since(trade_t));
        else say("  %s", trade_error.c_str());

        // The unplug: the dialog on Keep linked, answered Unplug and restart; both back on mGBA.
        wait_log("--unplug-at: taking out 1 cable", 720);
        log = wait_log("unplug dialog: ", 15);
        require(log.find("(Keep linked focused)") != std::string::npos, "the unplug dialog does not open on Keep linked");
        Sleep(600);
        require(capture(w, "gen3-unplug"), "cannot capture the unplug dialog");
        wait_log("unplug dialog answered: Unplug and restart", 10);
        wait_log_count("starting again on mgba", 2, 60);
        wait_log_count("shows again ", 4, 40);
        Sleep(2000);
        log = text_of(paths.host_log());
        game_rects(&back_rects);
        require(back_rects.size() == 2, "two game windows were expected back on mGBA");
        require(capture(w, "gen3-back"), "cannot capture after the way back");
        say("  unplugged: the dialog opened on Keep linked; Unplug and restart brought both back on mGBA (gen3-unplug.png, gen3-back.png)");
        close_normally(w, 40);
        watch.stop();

        std::vector<RECT> allowed = mgba_rects;
        allowed.insert(allowed.end(), gpsp_rects.begin(), gpsp_rects.end());
        allowed.insert(allowed.end(), back_rects.begin(), back_rects.end());
        const auto seen = watch.seen();
        require(!seen.empty(), "the watch never saw a game window");
        for (const auto& v : seen) {
            bool ok = false;
            for (const RECT& r : allowed) ok = ok || EqualRect(&v.s.r, &r);
            if (!ok || v.s.owner != w || !(v.s.ex & WS_EX_TOOLWINDOW) || (v.s.style & (WS_CAPTION | WS_THICKFRAME)))
                throw Failure("a RetroArch window could be seen at " + std::to_string(v.t) + " s outside the drawn screens or not as the app's: " +
                              describe(v.s));
        }
        say("  no flash: a RetroArch window could be seen %zu times, always on a drawn screen", seen.size());
        no_locks_left();

        // The library: both saves valid FireRed/LeafGreen saves holding the other trainer's Pokémon, still marked.
        app::SaveLibrary reader(paths);
        std::string err;
        reader.load(&err);
        auto party_ots = [](const std::vector<uint8_t>& file) {
            std::vector<uint8_t> flash, footer;
            std::vector<uint32_t> ids;
            if (!app::gen3::split(file, &flash, &footer) || app::gen3::detect(flash) != app::gen3::Layout::FireRedLeafGreen) return ids;
            // The newest copy's sector 1 (FireRed/LeafGreen: SaveBlock1 from its start): party count at 0x34.
            uint32_t best = 0;
            int base = -1;
            for (int copy = 0; copy < 2; copy++)
                for (int s = 0; s < 14; s++) {
                    const size_t at = (size_t)(copy * 14 + s) * app::gen3::kSectorSize;
                    const uint16_t id = flash[at + 0xFF4] | flash[at + 0xFF5] << 8;
                    const uint32_t counter = flash[at + 0xFFC] | flash[at + 0xFFD] << 8 | flash[at + 0xFFE] << 16 | (uint32_t)flash[at + 0xFFF] << 24;
                    if (id == 1 && (base < 0 || counter >= best)) best = counter, base = (int)at;
                }
            if (base < 0) return ids;
            const int count = flash[base + 0x34];
            for (int i = 0; i < count && i < 6; i++) {
                const size_t a = base + 0x38 + (size_t)i * 100 + 4;
                ids.push_back(flash[a] | flash[a + 1] << 8 | flash[a + 2] << 16 | (uint32_t)flash[a + 3] << 24);
            }
            return ids;
        };
        for (int i = 0; i < 2; i++) {
            const std::string& id = i == 0 ? fr_id : lg_id;
            require(reader.record(id) && reader.record(id)->linked, "a save lost its linked mark");
            if (!traded) continue;
            {
                std::vector<uint8_t> flash, footer;
                const auto stored = read_file(reader.canonical_path(id));
                require(app::gen3::split(stored, &flash, &footer) && flash != read_file(i == 0 ? fr_file : lg_file),
                        std::string(instances[i]) + "'s library save did not change after the trade");
            }
            const auto ots = party_ots(read_file(reader.canonical_path(id)));
            const uint32_t partner = i == 0 ? kLeafOt : kFireOt;
            require(std::find(ots.begin(), ots.end(), partner) != ots.end(), std::string(instances[i]) + "'s save holds no Pokémon of the other trainer");
            say("  %s's library save: %zu Pokémon, one from the other trainer; still marked as played linked", instances[i], ots.size());
        }
        require(!fs::exists(o.data / "appdata" / "RetroArch"), "RetroArch wrote to APPDATA");
        require(listing(o.runtime) == runtime_before, "something in the game runtime folder changed");
        require(listing(o.roms) == roms_before, "something in the ROMs folder changed");
        say("  the whole run took %.0f s", seconds_since(t0));
        require(traded, trade_error);
        say("PASS window gen3");
    }

    void gen2_link() {
        m_own_appdata = true;
        fresh_profile(true);
        const std::string ids[2] = {"pokegold", "pokesilver"};
        const fs::path files[2] = {o.gold, o.silver};
        {
            std::string err;
            std::vector<app::InstalledGame> installed;
            for (const auto& g : journey_catalog())
                if (g.id == ids[0] || g.id == ids[1]) installed.push_back({g});
            require(installed.size() == 2, "games.json lacks Gold or Silver");
            app::SaveLibrary library(paths);
            library.load(&err);
            library.set_installed(installed);
        }
        const auto t0 = Clock::now();
        std::vector<double> times;
        int represses[2] = {0, 0};
        for (int run = 1; run <= o.runs; run++) {
            std::string saves[2];
            {
                std::string err;
                app::SaveLibrary library(paths);
                library.load(&err);
                require(err.empty(), "library.json cannot be read: " + err);
                for (int i = 0; i < 2; i++) {
                    if (library.import_save(ids[i], files[i], &saves[i], &err) != app::SaveEdit::Ok) require(false,
                            "cannot import " + files[i].string() + ": " + err);
                    if (library.cartridge_save(ids[i]) != saves[i]) library.swap(ids[i], saves[i]);
                    require(library.cartridge_save(ids[i]) == saves[i], "the imported save is not in " + ids[i] + "'s cartridge");
                }
            }
            linklegs::Party want[2];
            for (int i = 0; i < 2; i++) want[i] = linklegs::party_in_save(ids[i], sram_of(ids[i], saves[i]));
            if (o.mode == "trade-battle" || o.mode == "trade-save-battle") linklegs::trade_first(want[0], want[1]);
            const auto t = Clock::now();
            const std::string name = "gen2-" + o.mode + "-" + std::to_string(run);
            // The late press of --late-console, for this run only.
            struct Late {
                Late(int side, int s) { linklegs::g_console_delay_s[side] = s; }
                ~Late() { linklegs::g_console_delay_s[0] = linklegs::g_console_delay_s[1] = 0; }
            } late{o.late_side, o.late_console};
            const std::string tag = "gold-silver run " + std::to_string(run);
            auto one = [&](const std::string& mode, bool then_save, const std::string& picture) {
                const int r = linked_start(ids, saves, want, mode, then_save, picture, tag);
                represses_allowed(picture, (tag + " " + mode).c_str());
                represses[0] += m_represses[0];
                represses[1] += m_represses[1];
                return r;
            };
            int won = 2;
            if (o.mode == "trade-save-battle") {
                // The trade, out of the door and saved; then the battle after a new start of both.
                one("trade", true, name + "-trade");
                won = one("battle", false, name + "-battle");
            } else {
                won = one(o.mode, false, name);
            }
            times.push_back(seconds_since(t));
            say("  run %d/%d passed in %.0f s%s", run, o.runs, times.back(),
                o.mode == "battle-start" ? " (both at the first FIGHT menu)" : won > 0 ? " (Gold won)" : " (Silver won)");
        }
        std::string all;
        for (double x : times) all += " " + std::to_string((int)x);
        say("PASS window gen2-link: %d %s starts in a row on the app's cable, no hang (%.0f s; per start:%s); pressed again at "
            "the console: Gold %d, Silver %d",
            o.runs, o.mode.c_str(), seconds_since(t0), all.c_str(), represses[0], represses[1]);
    }

    // 6./8. Stadium or Stadium 2 with save A in the Transfer Pak, taken past its title on the test
    // pad (its screens must change along the way). Stadium only looks: save A comes back unchanged.
    // Stadium 2's run leaves a change in the staged copy, as a Lab item move would (a Potion into the
    // empty bag): this proves the way back into the library, not the Lab itself, which is checked by
    // hand. Each keeps a save of its own.
    std::vector<uint8_t> journey_stadium(const std::string& game, bool change) {
        const std::vector<uint8_t> save_a = sram_of("pokered", m_red);
        require(app::gen1::check(save_a) == app::gen1::Check::Ok, "save A is not valid before " + game);
        std::vector<uint8_t> want = save_a;
        if (change) {
            require(want[0x25C9] == 0, "save A's bag is not empty"); // wNumBagItems
            want[0x25C9] = 1;
            want[0x25CA] = 0x14; // POTION
            want[0x25CB] = 1;
            want[0x25CC] = 0xFF;
            want[app::gen1::kChecksum] = app::gen1::checksum(want.data());
        }
        const size_t mark = log_size();
        const HWND w = start(L" --play " + wide(game) + L" --pak " + wide(m_red) + L" --mute --test-pads");
        wait_log_after(mark, "game window shown", 90);
        const DWORD ra = retroarch_pid(1);
        require(ra != 0, "no RetroArch is running");
        const fs::path sav = paths.sessions() / (game + "-1") / "stage" / (game + ".z64.sav");
        std::vector<uint8_t> staged = read_file(sav);
        require(staged.size() == save_a.size() && std::equal(save_a.begin() + 0x20, save_a.end(), staged.begin() + 0x20),
                "the Transfer Pak's staged copy is not the library's save A");
        Sleep(1500);
        const HWND game_w = only_game_window(w, ra);
        require(game_w != NULL, "no game window is visible");
        platform::RetroArchCommands ch;
        attach_game(ch, game + "-1");
        // Start past the intro and the title (RetroPad id 3); the screen must change several times.
        std::vector<uint8_t> last = game_picture(game_w, "journey-" + game + "-step");
        int changes = 0;
        for (int i = 0; i < 8; i++) {
            for (int f = 0; f < 10; f++, Sleep(16)) ch.button(3, true);
            for (int f = 0; f < 3; f++, Sleep(5)) ch.button(3, false);
            Sleep(2500);
            require_app_running();
            const std::vector<uint8_t> now = game_picture(game_w, "journey-" + game + "-step");
            if (now.size() == last.size() && differing(last, now, 8) > now.size() / 4 * 2 / 5) changes++;
            last = now;
        }
        const auto px = game_picture(game_w, "journey-" + game);
        require(platform::is_first_frame((const uint32_t*)px.data(), px.size() / 4), game + " shows no picture");
        require(changes >= 2, game + "'s screen changed only " + std::to_string(changes) + " time(s) in 8 presses of Start");
        if (change) {
            std::string werr;
            require(platform::write_file_atomic(sav, want.data(), want.size(), &werr), "cannot change the staged copy: " + werr);
            Sleep(1500);
            require(read_file(sav) == want, "the core put its own copy back over the staged save");
        }
        close_normally(w, 60);
        const std::string t = text_of(paths.host_log()).substr(mark);
        require(t.find("session ended (1, problem 0), committed=1") != std::string::npos, game + "'s session did not end clean");
        no_locks_left();
        const std::vector<uint8_t> now = sram_of("pokered", m_red);
        if (change) require(now == want, "save A in the library is not the changed copy " + game + " left");
        else require(now == save_a && t.find("save '" + m_red + "' unchanged by the session: not stored") != std::string::npos,
                     "save A changed although " + game + " only looked");
        app::SaveLibrary reader(paths);
        std::string err;
        reader.load(&err);
        const std::string own = reader.cartridge_save(game);
        // Its own save: the record always; the file once the game wrote it. Stadium 2 writes its FlashRAM
        // at the Game Pak Check; Stadium only from its menu on (the n64-interrupt check covers that).
        require(!own.empty(), game + " has no save record of its own");
        std::error_code fec;
        const fs::path own_file = paths.gamedata(game) / (game + ".sav");
        const bool written = fs::is_regular_file(own_file, fec) && fs::file_size(own_file, fec) > 0;
        if (game == "pokestadium2") require(written, "Stadium 2's own save was not stored (" + own_file.string() + ")");
        say("  %s with save A in the Transfer Pak: past its title, %d screen changes (journey-%s.png); save A %s; its own save "
            "%s as %s", game.c_str(), changes, game.c_str(), change ? "stored with the Potion (the store path)" : "unchanged",
            written ? "stored" : "not written yet (recorded)", own.c_str());
        return now;
    }

    // 7./9. Red continues with save A: CONTINUE, and its memory holds the save's party (the traded
    // Pokémon) and bag; the library's save A is the same afterwards.
    void journey_red_continues(const std::vector<uint8_t>& save_a, const std::string& tag) {
        const size_t mark = log_size();
        const HWND w = start(L" --play pokered --mute --test-pads");
        wait_log_after(mark, "game window shown", 60);
        platform::RetroArchCommands ch;
        attach_game(ch, "pokered-1");
        {
            linkplay::RuntimePad pad(ch);
            linkplay::Player player(pad, "pokered", 7);
            player.boot();
            const auto party = player.bytes(linkplay::Ram::of("pokered").party, linkplay::kPartyBytes);
            require(std::equal(party.begin(), party.end(), save_a.begin() + 0x2F2C), "Red's party in memory is not save A's");
            const auto bag = player.bytes(0xD31D, 4); // wNumBagItems and the first entry
            require(std::equal(bag.begin(), bag.end(), save_a.begin() + 0x25C9), "Red's bag in memory is not save A's");
        }
        const DWORD ra = retroarch_pid(1);
        require(ra != 0, "no RetroArch is running");
        const HWND game = only_game_window(w, ra);
        require(game != NULL, "no game window is visible");
        const auto shot = game_picture(game, "journey-" + tag);
        require(platform::is_first_frame((const uint32_t*)shot.data(), shot.size() / 4), "Red shows no picture");
        close_normally(w, 40);
        require(text_of(paths.host_log()).substr(mark).find("session ended (1, problem 0)") != std::string::npos, "Red did not end clean");
        no_locks_left();
        // Only 0x0000-0x0497 may differ: Red's three sprite decompression buffers (3 x 0x188 bytes), which
        // the game writes whenever it draws a Pokemon picture and which are outside its checksum. Every
        // byte from 0x0498 on (the player, bag, party, boxes and the checksum) must be as it was.
        const std::vector<uint8_t> after = sram_of("pokered", m_red);
        require(after.size() == save_a.size() && std::equal(save_a.begin() + 0x498, save_a.end(), after.begin() + 0x498),
                "save A changed beyond the sprite buffers when Red only continued");
        say("  Red continued with save A: party (%u, the traded Pokemon last) and bag as the library holds them (journey-%s.png)",
            (unsigned)save_a[0x2F2C], tag.c_str());
    }

    void journey() {
        m_own_appdata = true;
        m_watch_app = true;
        const auto t0 = Clock::now();
        m_runtime_override = o.root / "retroarch";
        leg("setup", [&] { journey_setup(); });
        leg("fresh-install game", [&] { journey_fresh_boot(); });
        // Every leg from here runs on the install that has the firewall rule (the rule names one
        // program path, and only an administrator can add one): the same programs, the same library.
        m_runtime_override.clear();
        leg("saves", [&] { journey_saves(); });
        leg("red-yellow", [&] { journey_link("pokered", m_red, "pokeyellow", m_yellow, "red-yellow"); });
        leg("gold-silver", [&] { journey_link("pokegold", m_gold, "pokesilver", m_silver, "gold-silver"); });
        std::vector<uint8_t> a;
        leg("stadium", [&] { a = journey_stadium("pokestadium", false); });
        leg("red-after-stadium", [&] { journey_red_continues(a, "red-after-stadium"); });
        leg("stadium2", [&] { a = journey_stadium("pokestadium2", true); });
        leg("red-after-stadium2", [&] { journey_red_continues(a, "red-after-stadium2"); });
        require(!fs::exists(o.data / "appdata" / "RetroArch"), "RetroArch wrote to APPDATA");
        std::string times;
        for (const auto& [name, s] : m_legs) times += " " + name + "=" + std::to_string((int)(s + 0.5)) + "s";
        say("PASS journey in %.0f s:%s", seconds_since(t0), times.c_str());
    }

    // onboarding, then: Enter on the name step goes to the game runtime step and presses nothing
    // there (it once also pressed Download in the same frame). Offline (--pick-folder with no answers),
    // so a press that reached Download would be refused and logged, never fetched.
    void enter_on_name() {
        const size_t mark = log_size();
        const HWND w = start(L" --mute --pick-folder none");
        wait_log_after(mark, "game runtime:", 20);
        Sleep(2500);
        type_chars(w, "Tester");
        Sleep(500);
        bool taken = false;
        for (int tries = 0; tries < 3 && !taken; tries++) {
            SetForegroundWindow(w);
            PostMessageW(w, WM_KEYDOWN, VK_RETURN, 0x001C0001);
            Sleep(120);
            PostMessageW(w, WM_KEYUP, VK_RETURN, 0xC01C0001);
            for (int k = 0; k < 8 && !taken; k++) {
                Sleep(250);
                taken = text_of(paths.host_log()).find("profile created", mark) != std::string::npos;
            }
        }
        if (!taken) {
            // The keyboard is read as raw input, which a desktop nobody sees does not deliver: the
            // controller's A, the same confirm of that step, is pressed instead.
            say("  Enter could not be delivered on this desktop; the controller's A instead");
            close_normally(w, 40);
            const size_t m2 = log_size();
            const HWND w2 = start(L" --mute --pick-folder none --then-open pad-1-a@6");
            wait_log_after(m2, "game runtime:", 20);
            Sleep(2500);
            type_chars(w2, "Tester");
            wait_log_after(m2, "profile created", 20);
            Sleep(4000);
            const std::string t = text_of(paths.host_log()).substr(m2);
            require(!download_started(t), "the press that submitted the name also reached Download");
            capture(w2, "onboarding-after-name");
            close_normally(w2, 40);
        } else {
            Sleep(4000);
            const std::string t = text_of(paths.host_log()).substr(mark);
            require(!download_started(t), "Enter on the name step also reached Download");
            capture(w, "onboarding-after-name");
            close_normally(w, 40);
        }
        no_locks_left();
        say("PASS window onboarding (name step): %s went to the game runtime step and pressed nothing there (no download)",
            taken ? "Enter" : "the controller's A");
    }

    // onboarding: the first start, pictured every 5 s.
    void plain() {
        const HWND w = start(L" --mute"); // every game run of a check is muted

        int good = 0;
        for (int t = 5; t <= o.seconds; t += 5) {
            Sleep(5000);
            char name[64];
            snprintf(name, sizeof name, "%s-%02ds", o.what.c_str(), t);
            good += capture(w, name);
        }
        require(good > 0, "every picture is empty");
        close_normally(w, 40);
        no_locks_left();
        say("PASS window %s: %d pictures with content, closed by its close message, no process left, no lock", o.what.c_str(), good);
    }
};

thread_local WindowCheck::FlashWatch* WindowCheck::FlashWatch::t_self = nullptr;

} // namespace

int window_main(int argc, char** argv) {
    WindowOptions o;
    if (argc < 3) return usage_window("which window check?");
    o.what = argv[2];
    if (o.what != "onboarding" && o.what != "runtime" && o.what != "firewall" && o.what != "motion" &&
        o.what != "n64-interrupt" && o.what != "ds" && o.what != "settings" && o.what != "themes" && o.what != "saves" && o.what != "roms" && o.what != "embed" && o.what != "stage" && o.what != "cable" && o.what != "sgb" && o.what != "menus" && o.what != "dex" && o.what != "pad" && o.what != "frame" && o.what != "fullscreen" && o.what != "n64" && o.what != "n64-2" && o.what != "achievements" && o.what != "setup-ra" && o.what != "badge-case" && o.what != "unlock-moments" && o.what != "journey" && o.what != "gen2-link" && o.what != "gba" && o.what != "gen3" && o.what != "gen3-start" && o.what != "looks" && o.what != "gamecube" && o.what != "gamecube-gba" && o.what != "controls" && o.what != "shelves" && o.what != "mini" && o.what != "roundup" && o.what != "readme" && o.what != "fixes" && o.what != "copies" && o.what != "event-box" && o.what != "script")
        return usage_window("unknown check");
    for (int i = 3; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--games") {
            o.games = true;
            continue;
        }
        if (a == "--no-trace") {
            o.no_trace = true;
            continue;
        }
        if (i + 1 >= argc) return usage_window(("missing value or unknown option: " + a).c_str());
        else if (a == "--app") o.app = argv[++i];
        else if (a == "--data-dir") o.data = argv[++i];
        else if (a == "--out") o.out = argv[++i];
        else if (a == "--seconds") o.seconds = atoi(argv[++i]);
        else if (a == "--no-pad") o.no_pad = true;
        else if (a == "--save-a") o.save_a = argv[++i];
        else if (a == "--save-b") o.save_b = argv[++i];
        else if (a == "--real-desktop") o.real_desktop = true;
        else if (a == "--runtime-dir") o.runtime = argv[++i];
        else if (a == "--reference-app") o.reference_app = argv[++i];
        else if (a == "--roms") o.roms = argv[++i];
        else if (a == "--gift") o.gift = argv[++i];
        else if (a == "--gen2-saves") o.gen2_saves = argv[++i];
        else if (a == "--gold") o.gold = argv[++i];
        else if (a == "--gen3-saves") o.gen3_saves = argv[++i];
        else if (a == "--silver") o.silver = argv[++i];
        else if (a == "--root") o.root = argv[++i];
        else if (a == "--runtime-from") o.runtime_from = argv[++i];
        else if (a == "--pair") o.pair = argv[++i];
        else if (a == "--mode") o.mode = argv[++i];
        else if (a == "--scenes") o.scenes = argv[++i];
        else if (a == "--script") o.script = argv[++i];
        else if (a == "--chain") o.chain = argv[++i];
        else if (a == "--chain2") o.chain2 = argv[++i];
        else if (a == "--app-args") o.app_args = argv[++i];
        else if (a == "--seed") o.seed = argv[++i];
        else if (a == "--config") o.config_set = argv[++i];
        else if (a == "--shots") o.shots = argv[++i];
        else if (a == "--import") o.imports = argv[++i];
        else if (a == "--export") o.exports = argv[++i];
        else if (a == "--runs") o.runs = atoi(argv[++i]);
        else if (a == "--late-console") o.late_console = atoi(argv[++i]);
        else if (a == "--late-side") o.late_side = atoi(argv[++i]);
        else if (a == "--size") {
            const std::string v = argv[++i];
            o.size_given = true;
            if (v == "max") o.width = o.height = 9999;
            else if (sscanf(v.c_str(), "%dx%d", &o.width, &o.height) != 2) return usage_window("--size is WxH or max");
        }
        else return usage_window(("unknown option: " + a).c_str());
    }
    if (o.what == "journey") {
        // One fresh root holds everything of the run: the data folder, the fresh install and the evidence.
        if (o.app.empty() || o.root.empty() || o.runtime_from.empty() || o.runtime.empty() || o.roms.empty() || o.save_a.empty())
            return usage_window("journey needs --app, --root (a new folder), --runtime-from (the offline game runtime folder), "
                                "--runtime-dir (the installed game runtime with its firewall rule), --roms and --save-a");
        if (!o.data.empty() || !o.out.empty()) return usage_window("journey keeps its data and evidence under --root");
        o.root = fs::absolute(o.root);
        std::error_code ec;
        if (fs::exists(o.root) && !fs::is_empty(o.root, ec)) {
            fprintf(stderr, "%s is not a new folder\n", o.root.string().c_str());
            return 2;
        }
        o.data = o.root / "data";
        o.out = o.root / "evidence";
        const fs::path saves = fs::path(o.save_a).parent_path();
        if (o.save_b.empty()) o.save_b = saves / "yellow_viridian_pc_pokedex.sav";
        if (o.gold.empty()) o.gold = saves / "gen2" / "gold_cable.sav";
        if (o.silver.empty()) o.silver = saves / "gen2" / "silver_cable.sav";
        // Everything the legs read, checked before the first start (fs::status never throws here).
        auto need = [&](bool ok, const std::string& what) {
            if (!ok) fprintf(stderr, "journey: %s\n", what.c_str());
            return ok;
        };
        bool ok = need(fs::is_regular_file(o.app / "PokeVault.exe", ec), "no PokeVault.exe in --app " + o.app.string());
        ok &= need(fs::is_directory(o.runtime_from, ec), "--runtime-from is not a folder: " + o.runtime_from.string());
        ok &= need(fs::is_regular_file(o.runtime / "retroarch.exe", ec), "--runtime-dir has no retroarch.exe: " + o.runtime.string());
        ok &= need(fs::is_directory(o.roms, ec), "--roms is not a folder: " + o.roms.string());
        for (const fs::path& f : {o.save_a, o.save_b, o.gold, o.silver})
            ok &= need(fs::is_regular_file(f, ec) && fs::file_size(f, ec) >= 0x8000, "not a save file: " + f.string());
        ok &= need(!fs::exists(o.root, ec) || fs::is_directory(o.root, ec), "--root is not a folder: " + o.root.string());
        if (!ok) return 2;
    }
    if (o.app.empty() || o.data.empty() || o.out.empty()) return usage_window("--app, --data-dir and --out are needed");
    if (o.seconds < 5 || o.seconds > 600) return usage_window("--seconds must be 5 to 600");
    if ((o.what == "roms" || o.what == "embed" || o.what == "stage" || o.what == "cable" || o.what == "gba" ||
         o.what == "dex" || (o.what == "motion" && o.games)) &&
        o.roms.empty())
        return usage_window("--roms is needed: the games are read from the ROMs folder");
    if (o.what == "gba" && o.runtime.empty()) return usage_window("gba needs --runtime-dir (an installed game runtime with mGBA)");
    if ((o.what == "gamecube" || o.what == "gamecube-gba") && (o.runtime.empty() || o.roms.empty()))
        return usage_window("gamecube and gamecube-gba need --runtime-dir (a game runtime with Dolphin in its dolphin folder) and --roms");
    if (o.what == "gamecube-gba" && o.save_b.empty()) return usage_window("gamecube-gba needs --save-b (a Ruby save to copy)");
    if (o.what == "controls" && (o.save_a.empty() || o.save_b.empty() || o.runtime.empty() || o.roms.empty()))
        return usage_window("controls needs --save-a (Red's save, for Stadium's Transfer Pak), --save-b (a Ruby save to copy), --runtime-dir (with Dolphin) and --roms");
    if (o.what == "fixes" && (o.save_a.empty() || o.runtime.empty() || o.roms.empty()))
        return usage_window("fixes needs --save-a (Red's save), --runtime-dir (a game runtime with the firewall rule and no "
                            "Dolphin), --roms, and --runtime-from (a copy with Dolphin and no firewall rule) for its Dolphin scenes; "
                            "--mode shelf,bios,cable-off,red-live,colosseum-live,cpu runs only those");
    if (o.what == "copies" && (o.runtime.empty() || o.roms.empty()))
        return usage_window("copies needs --runtime-dir (an installed game runtime with the firewall rule) and --roms (holding the Trading Card Game)");
    if (o.what == "event-box" && (o.save_a.empty() || o.runtime.empty() || o.roms.empty() || o.gift.empty()))
        return usage_window("event-box needs --save-a (Red's save), --runtime-dir (an installed game runtime with the firewall rule), --roms "
                            "and --gift (the first event gift's file, as downloaded)");
    if (o.what == "script" && !o.chain2.empty() && o.chain.empty())
        return usage_window("script: --chain2 gives the steps of the later starts; it needs --chain for the first");
    if (o.what == "script" && !o.script.empty() && (!o.chain2.empty() || o.runs != 1 || !o.shots.empty()))
        return usage_window("script: --chain2, --runs and --shots belong to --chain; a --script FILE is one start pictured at its marks");
    if (o.what == "script" && (o.script.empty() == o.chain.empty() || o.runtime.empty()))
        return usage_window("script needs either --script FILE or --chain STEPS (not both), and --runtime-dir");
    if (o.what == "readme" && o.runtime.empty())
        return usage_window("readme needs --runtime-dir (an installed game runtime; no game is started from it)");
    if (o.what == "roundup" && (o.save_a.empty() || o.runtime.empty() || o.roms.empty()))
        return usage_window("roundup needs --save-a (Red's save), --runtime-dir and --roms");
    if (o.what == "shelves" && (o.runtime.empty() || o.roms.empty()))
        return usage_window("shelves needs --runtime-dir (with Dolphin, so the GameCube discs are on the shelf) and --roms");
    if (o.what == "looks" && (o.save_a.empty() || o.runtime.empty() || o.roms.empty()))
        return usage_window("looks needs --save-a (Red's save, Blue's beside it unless --save-b), --runtime-dir (with mGBA and gpSP under the firewall's block rule) and --roms");
    if ((o.what == "gen3" || o.what == "gen3-start") && (o.gen3_saves.empty() || o.runtime.empty() || o.roms.empty()))
        return usage_window("gen3 and gen3-start need --gen3-saves, --runtime-dir (an installed game runtime with mGBA and gpSP, under the firewall's block rule) and --roms");
    if ((o.what == "embed" || o.what == "stage" || o.what == "cable" || o.what == "sgb" || o.what == "menus") && (o.save_a.empty() || o.runtime.empty()))
        return usage_window("embed needs --save-a (Red's save) and --runtime-dir (an installed game runtime)");
    if ((o.what == "pad" || o.what == "frame" || o.what == "fullscreen" || o.what == "n64" || o.what == "n64-interrupt" || o.what == "n64-2") && (o.save_a.empty() || o.runtime.empty() || o.roms.empty()))
        return usage_window("pad and frame need --save-a (Red's save), --runtime-dir (an installed game runtime) and --roms");
    if (o.what == "dex" && (o.save_a.empty() || o.runtime.empty()))
        return usage_window("dex needs --save-a (Red's save) and --runtime-dir (an installed game runtime); "
                            "--gen2-saves DIR adds Gold and Crystal");
    if (o.what == "gen2-link") {
        if (o.save_a.empty() || o.runtime.empty() || o.roms.empty())
            return usage_window("gen2-link needs --save-a (beside gen2\\gold_cable.sav and gen2\\silver_cable.sav), --runtime-dir and --roms");
        if (o.mode != "battle-start" && o.mode != "battle" && o.mode != "trade-battle" && o.mode != "trade-save-battle")
            return usage_window("--mode is battle-start, battle, trade-battle or trade-save-battle");
        if (o.late_console < 0 || o.late_console > 80) return usage_window("--late-console must be 0 to 80");
        if (o.late_side != 0 && o.late_side != 1) return usage_window("--late-side is 0 (Gold) or 1 (Silver)");
        if (o.runs < 1 || o.runs > 50) return usage_window("--runs must be 1 to 50");
        const fs::path saves = fs::path(o.save_a).parent_path() / "gen2";
        if (o.gold.empty()) o.gold = saves / "gold_cable.sav";
        if (o.silver.empty()) o.silver = saves / "silver_cable.sav";
    }
    // The cable check: Blue's save beside Red's unless given.
    if ((o.what == "cable" || o.what == "sgb" || o.what == "looks" || o.what == "n64-interrupt") && o.save_b.empty()) o.save_b = fs::path(o.save_a).parent_path() / "blue_viridian_pc_pokedex.sav";
    // Stadium 2's Gold save (with its clock block) beside Red's unless given.
    if (o.what == "n64-2" && o.gold.empty()) o.gold = fs::path(o.save_a).parent_path() / "gen2" / "gold_party_clock.sav";
    o.data = fs::absolute(o.data);
    o.out = fs::absolute(o.out);
    std::error_code ec;
    if (fs::exists(o.data) && !fs::is_empty(o.data, ec)) {
        fprintf(stderr, "the data folder %s is not empty\n", o.data.string().c_str());
        return 2;
    }
    if (const std::string running = running_user_programs(); !running.empty()) {
        // The link check only ever touches the programs it starts (they are in its job): another
        // RetroArch may run beside it.
        if ((o.what != "gen3" && o.what != "gen3-start" && o.what != "looks") || running.find("PokeVault.exe") != std::string::npos) {
            fprintf(stderr, "running:%s. Close it and start this again; nothing was closed.\n", running.c_str());
            return 2;
        }
        fprintf(stderr, "note: running beside this check, left alone:%s\n", running.c_str());
    }
    return WindowCheck(o).run();
}
