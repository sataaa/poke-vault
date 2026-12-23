// Poke Vault host entry point.
//
//   PokeVault.exe [--data-dir DIR] [--play <gameId>[,<gameId>...]] [--link <gameA>,<gameB>]
//                 [--pak <saveId>] [--runtime-dir DIR]
//                 [--open setup-runtime|setup-achievements|setup-firewall|setup-firewall-continue|game-runtime|settings|saves
//                         |achievements|sign-in|achievement-list]
//                 [--firewall-stub ok|missing|stale,accept|decline|refuse] [--ui-step S [--ui-freeze T]]
//                 [--roms-dir DIR] [--mute] [--turn-off-at S] [--unplug-at S] [--test-pads] [--relay-trace]
//                 [--log-clickables]
//                 [--achievements-server URL] [--sign-in-user NAME] [--sign-out-at S] [--inert-account]
//                 [--pick-folder runtime=DIR|roms=DIR]
//
// --data-dir       keep config, saves and logs under DIR instead of %LOCALAPPDATA%\PokeVault
// --play           start those cartridges, left to right, as soon as the shelf is shown
// --link           with --play: join those two with a link cable once both run
// --pak            with --play pokestadium or pokestadium2: the save in the Transfer Pak of controller 1
// --runtime-dir    keep the game runtime in DIR instead of <exe dir>\..\retroarch
// --open           start on the game runtime setup step, the firewall setup step (-continue: and press
//                  Continue once), on Settings -> Game runtime, on Settings, on Saves, or with the
//                  Not recognised list of the ROMs folder open (not-recognised); on the Game runtime
//                  page at its RetroAchievements block (achievements), with the sign-in card open
//                  (sign-in) or with the Trainer Card open (achievement-list)
// --roms-dir       read the games from DIR in this run, without storing it as the ROMs folder
// --catalogue      test option (with --data-dir): read the games from this games.json instead of the
//                  one beside the app (a made-up shelf for the checks)
// --firewall-stub  test option: the firewall rules and Windows' prompt are pretended (the rule there
//                  at start, and the prompt's answer); nothing is elevated and no rule changes
// --ui-step        test option: every frame moves the animations by S seconds, whatever the frame took,
//                  and the game screens show no pictures, so a picture of the window shows the same
//                  moment every time
// --ui-freeze      with --ui-step: the animations stop at T seconds
// --then-open      test option: <tab>@T changes to that tab (library, saves, settings) when the UI clock
//                  reaches T seconds, as a click on the tab does; a comma list opens the next one 3 s
//                  later; with --mute and --data-dir also menu-N (handheld N's menu), cable-menu (the
//                  first cable's menu), close-menu, pokedex (open for 3 s), pokedex-open (stays open),
//                  pokedex-end (the open Pokédex's last species focused, as End) and pokedex-close, wait-scan (the
//                  list waits until the first ROMs folder scan has ended), turn-off-N (handheld N), front-app|game|other (the title strip as if
//                  that were in front; front-real: as it is); wait-S in the list waits S seconds more
//                  before the next one. The setup steps take pad-N-... presses too, runtime-folder (the
//                  game runtime step's "Use a folder") and wait-runtime (the list waits while the game
//                  runtime is being installed; when the install did not end ready, the rest is dropped);
//                  other steps wait until setup is done. A press the setup step does not take, or
//                  runtime-folder off the game runtime step, drops the rest of the list
// --mute           every game is muted, whatever Settings say (checks and other unattended runs)
// --turn-off-at    test option: every game is turned off S seconds after the app started (as Turn off in
//                  its menu does)
// --unplug-at      test option (with --mute and --data-dir): every link cable is taken out S seconds after the app started (as Unplug in
//                  its menu does)
// --test-pads      test option (with --mute and --data-dir): every game in the game runtime gets the test
//                  channel (memory reads and a network pad, achievements off); host.log names its ports
// --relay-trace    test option (with --mute and --data-dir): the link cable relay writes every frame,
//                  read, connection, reset and decision to logs\relay-trace.log (new at each start)
// --log-clickables test option: the empty library page writes to host.log what can be clicked on it
//                  besides the top bar and the Pokedex dock (it changes nothing else)
// --achievements-server  test option (with --mute and --data-dir): sign in and ask for the achievements
//                  view at http://127.0.0.1:<port>/... (a pretend service of the checks) instead of
//                  RetroAchievements; nothing else is accepted. Without it a muted run asks nothing
//                  for the view
// --sign-in-user   test option (with --mute and --data-dir): the sign-in card opens with this name filled in
// --sign-out-at    test option (with --mute and --data-dir): Sign out is pressed S seconds after the start
// --inert-account  test option (with --mute and --data-dir): games get the stored account in their
//                  config with achievements off, so its clean-up can be checked (RetroArch never signs in);
//                  their log is read for unlocks as with the account
// --pick-folder    test option (with --mute and --data-dir): "runtime=DIR|roms=DIR": the game runtime's
//                  "Use a folder" dialog and the ROMs folder dialog are answered from the list instead of
//                  being shown (the setup steps of a check); a dialog with no answer left is cancelled, no
//                  real dialog opens, and nothing is downloaded
// --settings-walk  test option: on Settings the keyboard focus goes through every row, one every
//                  0.4 s, and host.log says whether each row was fully visible
// --confirm-close  test option (with --mute and --data-dir): the close box closes without asking
// --answer-close   test option (with --mute and --data-dir): esc,close,... answers each close confirmation
//                  in turn, 1 s after it opened: esc as Esc handed over by the keyboard hook, close as
//                  Right and Enter on Turn off and close
// --no-sgb        test option (with --mute and --data-dir): Red and Blue start on Gambatte, as before the
//                  Super Game Boy colours (the checks of other things)
// --answer-restart test option (with --mute and --data-dir): cancel,restart,keep,... answers each
//                  dialog that restarts a game on the other core (plugging a cable into a Super Game Boy
//                  game, and the offer back after the unplug) in turn, 1 s after it opened
#include <Siv3D.hpp>

#include "app/Achievements.hpp"
#include "app/Paths.hpp"
#include "platform/Fs.hpp"
#include "platform/Log.hpp"
#include "platform/Win32Util.hpp"
#include "platform/HostWindow.hpp"
#include "ui/HostApp.hpp"
#include "ui/Strings.hpp"
#include "ui/Widgets.hpp"

using namespace pv;

namespace {

ui::StartupOptions parse_args() {
    ui::StartupOptions o;
    const auto& args = System::GetCommandLineArgs();
    for (size_t i = 0; i < args.size(); i++) {
        const String& a = args[i];
        const bool has_value = i + 1 < args.size();
        if (a == U"--data-dir" && has_value) o.data_dir = platform::path_from_utf8(args[++i].toUTF8());
        else if (a == U"--play" && has_value) {
            for (const String& id : args[++i].split(U','))
                if (!id.trimmed().isEmpty()) o.autoplay.push_back(id.trimmed().toUTF8());
        }
        else if (a == U"--link" && has_value) {
            for (const String& id : args[++i].split(U','))
                if (!id.trimmed().isEmpty()) o.autolink.push_back(id.trimmed().toUTF8());
        }
        else if (a == U"--pak" && has_value) {
            for (const String& id : args[++i].split(U',')) o.pak.push_back(id.trimmed().toUTF8());
        }
        else if (a == U"--runtime-dir" && has_value) o.runtime_dir = platform::path_from_utf8(args[++i].toUTF8());
        else if (a == U"--roms-dir" && has_value) o.roms_dir = platform::path_from_utf8(args[++i].toUTF8());
        else if (a == U"--catalogue" && has_value) o.catalogue = platform::path_from_utf8(args[++i].toUTF8());
        else if (a == U"--pick-folder" && has_value) {
            o.pick_folder_given = true;
            for (const String& item : args[++i].split(U'|')) {
                const String t = item.trimmed();
                const size_t eq = t.indexOf(U'=');
                if (t.isEmpty() || eq == String::npos) continue; // only purpose=DIR answers
                const String dir = t.substr(eq + 1).trimmed();
                if (!dir.isEmpty()) o.pick_folder.emplace_back(t.substr(0, eq).toUTF8(), platform::path_from_utf8(dir.toUTF8()));
            }
        }
        else if (a == U"--open" && has_value) o.open = args[++i].toUTF8();
        else if (a == U"--firewall-stub" && has_value) o.firewall_stub = args[++i].toUTF8();
        else if (a == U"--ui-step" && has_value) o.ui_step = std::max(0.0, ParseOr<double>(args[++i], 0.0));
        else if (a == U"--confirm-close") o.confirm_close = true;
        else if (a == U"--answer-close" && has_value) {
            for (const String& answer : args[++i].split(U','))
                if (!answer.trimmed().isEmpty()) o.answer_close.push_back(answer.trimmed().toUTF8());
        }
        else if (a == U"--answer-restart" && has_value) {
            for (const String& answer : args[++i].split(U','))
                if (!answer.trimmed().isEmpty()) o.answer_restart.push_back(answer.trimmed().toUTF8());
        }
        else if (a == U"--settings-walk") o.settings_walk = true;
        else if (a == U"--mute") o.mute = true;
        else if (a == U"--placeholder-games") o.placeholder_games = true;
        else if (a == U"--no-sgb") o.no_sgb = true;
        else if (a == U"--turn-off-at" && has_value) o.turn_off_at = ParseOr<double>(args[++i], -1.0);
        else if (a == U"--unplug-at" && has_value) o.unplug_at = ParseOr<double>(args[++i], -1.0);
        else if (a == U"--test-pads") o.test_pads = true;
        else if (a == U"--relay-trace") o.relay_trace = true;
        else if (a == U"--log-clickables") o.log_clickables = true;
        else if (a == U"--achievements-server" && has_value) o.achievements_server = args[++i].toUTF8();
        else if (a == U"--sign-in-user" && has_value) o.sign_in_user = args[++i].toUTF8();
        else if (a == U"--sign-out-at" && has_value) o.sign_out_at = ParseOr<double>(args[++i], -1.0);
        else if (a == U"--inert-account") o.inert_account = true;
        else if (a == U"--ui-freeze" && has_value) o.ui_freeze = ParseOr<double>(args[++i], -1.0);
        else if (a == U"--then-open" && has_value) {
            const Array<String> parts = args[++i].split(U'@');
            o.then_open = parts[0].toUTF8();
            o.then_open_at = parts.size() > 1 ? ParseOr<double>(parts[1], 0.0) : 0.0;
        }
    }
    o.confirm_close = o.confirm_close && o.mute && o.data_dir.has_value();
    if (!o.mute || !o.data_dir) {
        o.answer_close.clear();
        o.answer_restart.clear();
        o.pick_folder.clear();
        o.pick_folder_given = false;
    }
    o.test_pads = o.test_pads && o.mute && o.data_dir.has_value();
    o.no_sgb = o.no_sgb && o.mute && o.data_dir.has_value();
    o.placeholder_games = o.placeholder_games && o.mute && o.data_dir.has_value();
    o.relay_trace = o.relay_trace && o.mute && o.data_dir.has_value();
    if (!(o.mute && o.data_dir.has_value())) o.unplug_at = -1; // test option, like --test-pads
    // The pretend sign-in service of the checks: on this PC only, for muted runs on their own data.
    if (!app::cheevos::test_server_allowed(o.achievements_server, o.mute, o.data_dir.has_value())) o.achievements_server.clear();
    if (!(o.mute && o.data_dir.has_value())) o.sign_out_at = -1, o.sign_in_user.clear(), o.inert_account = false;
    return o;
}

String to_s3d(const std::filesystem::path& p) { return Unicode::FromWstring(p.wstring()); }

void load_assets() {
    const std::filesystem::path assets = platform::exe_dir() / "assets";
    const std::filesystem::path font = assets / "fonts" / "KosugiMaru-Regular.ttf";
    // Kosugi Maru has no Latin-1 accents (the é of Pokémon), so the engine's
    // built-in M+ face fills in the glyphs it lacks.
    ui::g_ui.fallback_ptr = std::make_unique<Font>(FontMethod::MSDF, 48, Typeface::Regular);
    if (std::filesystem::exists(font)) {
        ui::g_ui.font_ptr = std::make_unique<Font>(FontMethod::MSDF, 48, to_s3d(font));
        ui::g_ui.font_ptr->addFallback(*ui::g_ui.fallback_ptr);
    } else {
        PV_LOG("font missing: %s (built-in face used)", platform::path_utf8(font).c_str());
        ui::g_ui.font_ptr = std::make_unique<Font>(FontMethod::MSDF, 48, Typeface::Regular);
    }
    const char* names[] = {"tick", "seat", "power-on", "power-off", "prompt", "chime", "error"};
    ui::g_ui.sfx.clear();
    for (const char* n : names) {
        const std::filesystem::path p = assets / "sounds" / (std::string(n) + ".ogg");
        if (std::filesystem::exists(p)) ui::g_ui.sfx.push_back(Audio{to_s3d(p)});
        else ui::g_ui.sfx.push_back(Audio{});
    }
}

} // namespace

void Main() {
    platform::set_quiet_error_mode(); // inherited by the games
    const ui::StartupOptions opts = parse_args();
    const app::DataPaths paths = opts.data_dir ? app::DataPaths{*opts.data_dir} : app::DataPaths::standard();
    platform::log_open(paths.host_log());
    PV_LOG("Poke Vault starting (data %s)", platform::path_utf8(paths.root).c_str());

    platform::SingleInstance single;
    if (!single.acquired()) {
        PV_LOG("another Poke Vault is already running");
        platform::SingleInstance::activate_existing(L"Poke Vault");
        return;
    }

    Window::SetTitle(ui::tr(ui::Str::AppName));
    void* const hwnd = s3d::Platform::Windows::Window::GetHWND();
    // A sizable window keeps what the system gives such a window (snap, snap layouts, the system
    // menu, the taskbar button); the app draws its own title strip in it (platform/HostWindow).
    Window::SetStyle(WindowStyle::Sizable);
    platform::frame::install(hwnd);
    Scene::SetResizeMode(ResizeMode::Actual);
    {
        // The smallest window keeps a page of 1280 x 720 below the title strip.
        const app::frame::Size min = app::frame::min_inside(platform::frame::dpi(hwnd));
        Window::SetMinimumFrameBufferSize(Size{min.w, min.h});
    }
    DragDrop::AcceptFilePaths(true); // a folder dropped onto the window can become the ROMs folder
    Window::Maximize();
    // F11 and Alt+Enter toggle fullscreen through the host (also while a game window has the keys).
    Window::SetToggleFullscreenEnabled(false);
    // Only the window's close button ends the app; Esc belongs to the host menu.
    System::SetTerminationTriggers(UserAction::NoAction);
    Graphics::SetVSyncEnabled(true);
    // F1-F4 belong to the host: no built-in licence page on F1, no screenshot keys.
    LicenseManager::DisableDefaultTrigger();
    // The first entry of the page Settings > Licences opens.
    LicenseManager::SetApplicationLicense(U"Poke Vault", {U"Poke Vault", U"Copyright (C) 2026 Rodrigo Godoy (Sata) and the Poke Vault contributors",
        U"This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public "
        U"License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later "
        U"version.\n\n"
        U"This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied "
        U"warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more "
        U"details.\n\n"
        U"The licence is in LICENSE.txt beside PokeVault.exe and at https://www.gnu.org/licenses/. "
        U"The source is at https://github.com/sataaa/poke-vault."});
    ScreenCapture::SetShortcutKeys({});
    Scene::SetBackground(ui::theme_pokeball().bg);

    load_assets();
    {
        ui::HostApp app{opts};
        app.init();
        while (System::Update()) {
            if (System::GetUserActions() & UserAction::CloseButtonClicked) app.request_close();
            app.frame();
        }
        app.shutdown();
    }
    ui::g_ui.sfx.clear();
    ui::g_ui.background.reset();
    ui::g_ui.t = &ui::theme_pokeball(); // the themes read from folders hold pictures: dropped with the engine still up
    ui::release_themes();
    ui::g_ui.font_ptr.reset();
    ui::g_ui.fallback_ptr.reset();
    PV_LOG("Poke Vault closed");
    platform::log_close();
}
