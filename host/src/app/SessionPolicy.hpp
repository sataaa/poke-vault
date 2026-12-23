// What happens to a session's save when it ends. Plain rules, no Windows
// code, so they can be tested on their own.
#pragma once

#include <cstdint>
#include <string>

#include "Catalogue.hpp"
#include "PokemonRules.hpp"
#include "SaveLibrary.hpp"

namespace pv::app {

// How a cartridge plays: in the game runtime (an official RetroArch and its core), or not yet.
// The runtime takes a game when its system and core are one of supported_runtimes(), this version
// has a session layout for its save, and the ROM is in the ROMs folder.
enum class PlayRoute { Runtime, None };
PlayRoute play_route(const std::string& system, const std::string& core, bool has_session_layout, bool has_rom);
// Whether the game's definition has a save layout a session can play on (any but "none").
bool has_session_layout(const std::string& game_id);

// The core a cartridge starts on. Red or Blue with no cable: mGBA as a Super Game Boy (when its
// catalogue entry says so and `sgb_allowed`: the installed runtime has mGBA and no check asked for
// Gambatte). With a cable, and every other game: its catalogue core (Gambatte for the Game Boy
// games, whose link cable only Gambatte has).
struct CoreChoice {
    std::string core;
    bool super_game_boy = false;
};
CoreChoice core_for_start(const CatalogGame& game, bool with_cable, bool sgb_allowed);
// A cart started on Gambatte only because of the cable (started connected): without the cable it
// would have been a Super Game Boy, so an unplug offers it the way back, as a game restarted for it.
bool on_gambatte_for_cable(const CatalogGame& game, bool with_cable, bool sgb_allowed);

enum class SessionEnd {
    None,
    TurnedOff,  // clean: turned off before the game started, or its save was committed and it exited
    ForcedOff,  // turned off, but the game had to be killed or the commit failed; working copy set aside
    BootFailed, // never showed a first frame in time, or ended while booting
    Crashed,    // exited by itself or went silent while running
};

// Why a session ended badly. The UI turns this into words.
enum class SessionProblem {
    None,
    NoConnectionObjects, // technical: OS error
    RomMissing,          // technical: ROM path and OS error
    SaveInUse,           // technical: save id
    SavePrepareFailed,   // technical: error
    SpawnFailed,         // technical: error
    NoConnect,           // technical: error
    Exited,              // the process ended unexpectedly; see exit_code
    NoHeartbeat,
    NoPicture,
    ExitFailed,          // turned off, but the game did not exit cleanly
    NoBios,              // a Game Boy Advance in port 2 without the player's BIOS; technical: why
    SaveNotRecorded,     // library.json could not be written, so the save was not locked; technical: error
    SaveWaiting,         // an earlier session left the save half stored; the next app start finishes it. technical: save id
};

// How long a game gets to save and to exit, in milliseconds.
struct OffTimes {
    int flush, exit;
};
OffTimes off_times(bool has_own_save, bool closing);
// What closing the app allows for the whole turn off, with the time to store the saves: the
// usual limit, the extra time a slow but working quit may take (quit_wait), and the store.
// `hurry`: Windows is ending the session, so no extra time.
int closing_budget_ms(bool has_own_save, int paks, bool hurry = false);

// A game asked to quit that is slow but still working is waited for past the usual limit (its
// flush and exit times), up to this much more. One that shows no work is given up at the usual
// limit: it is killed and its working copy is set aside, as before.
constexpr int kSlowQuitExtraMs = 5000;
// No sign of work for this long, past the usual limit: the game is stuck.
constexpr int kQuitQuietMs = 1000;
// What the host sees of a game while it quits.
struct QuitSigns {
    int64_t elapsed_ms = 0;     // since the turn off
    int64_t since_work_ms = -1; // since its log or its save file last changed; -1: not since the turn off
    bool past_save = false;     // its log shows every save write finished and the game unloading
    bool kill_asked = false;    // the player (or the app's own budget) asked to end it now
    bool hurry = false;         // Windows is ending the session: no extra time past the usual limit
};
enum class QuitWait { Wait, GiveUp };
// Keep waiting for a quitting game, or give up on it (it is then killed and never committed).
QuitWait quit_wait(const OffTimes& times, const QuitSigns& signs);
// Whether RetroArch's log shows the game past its save while it quits: the game unloading, and the
// last save write it began reported as done. `log` is only what it logged since the turn off.
bool quit_log_past_save(const std::string& log);

// After the close, the game's final save is committed only if it exited by itself with code 0.
bool exit_allows_commit(bool exited, uint32_t exit_code);

// How a turn off ends: clean only if the game exited cleanly and its last commit worked.
SessionEnd turn_off_end(bool exited_cleanly, bool commit_failed);

// Whether the working copy is moved to quarantine. A clean turn off never keeps it
// (it was committed); every other end keeps it, except a failed boot that left the
// copy identical to the canonical save, which holds nothing worth keeping.
bool should_quarantine(SessionEnd end, bool copy_differs_from_canonical);

// A GameCube game (Dolphin). Its saves are set aside as with should_quarantine, except when the
// game never ran (turned off while Dolphin was starting): then only saves that changed are.
bool dolphin_set_aside(SessionEnd end, bool ran, bool changed);
// Dolphin ending by itself while the game runs: exit code 0 is the player closing it (its saves
// are stored as on a turn off), anything else a crash.
bool dolphin_closed_by_player(uint32_t exit_code);
// Once Dolphin has ended, its session folder is removed only when the account was scrubbed from
// it and nothing in it is kept; otherwise it stays for the scrub at the next start.
bool dolphin_remove_folder(bool scrubbed, bool keep);
// Achievements end (the note says so) when the account could not be scrubbed or the folder that
// held it could not be removed.
bool dolphin_achievements_ended(bool had_account, bool scrubbed, bool removed);
// "Restart the Game Boy Advance?" stays open only while the game it asks about is still on the
// stage, not turning off, with a Game Boy Advance in port 2; otherwise it closes unanswered.
bool gba_restart_ask_stands(bool game_on_stage, bool turning_off, bool has_gba);
// After Restart: the Game Boy Advance's window is put away while a dialog covers the stage, and its
// reset key reaches it only once it is shown again and has settled (brought to the front at once it
// refuses). The reset brings that window to the front, so it is sent only while the app or one of
// this game's two windows is in front: never taken from another program. Each frame: restart once
// the window has been back kGbaRestartSettleS with ours in front; drop it when the game left or
// turns off, another dialog opened, the window went again after it came back, or nothing of this
// came within kGbaRestartWaitS; else wait.
struct GbaRestartWait {
    bool game_on_stage = false, turning_off = false;
    bool dialog_open = false;  // any dialog (the restart's own has closed by then)
    double shown_s = -1;       // how long its window has been shown again, -1: not shown
    bool was_shown = false;    // it had been shown again since Restart
    bool ours_in_front = false; // the app's window, the game's TV or its Game Boy Advance in front
    double waited_s = 0;        // since Restart
};
enum class GbaRestartStep { Wait, Restart, Drop };
constexpr double kGbaRestartWaitS = 5.0, kGbaRestartSettleS = 0.5;
GbaRestartStep gba_restart_step(const GbaRestartWait& w);
// What the player is told of a Game Boy Advance restart: nothing yet while its reset key is still
// on its way, that it turns off and on again once the key was sent, that it could not be restarted
// when it was not (or nothing came back within kGbaResetNoteWaitS). Counts as before the restart
// and now.
enum class GbaResetNote { Wait, Restarted, Failed };
constexpr double kGbaResetNoteWaitS = 4.0; // the reset itself takes about 430 ms, ticks come every 20 ms
GbaResetNote gba_reset_note(int sent_before, int sent_now, int failed_before, int failed_now, double waited_s);

// A game turned off to start again on the other core (for the cable, or back to the Super Game
// Boy) starts again only after a clean turn off (its save stored, or turned off before it ran):
// a failed store, a killed game or a crash ends it as any other turn off would, and nothing starts.
bool restart_allowed(SessionEnd end, const std::string& commit_error);

// What happens to a handheld whose session has ended while it was to start again on the other core:
// Wait (its last unlocks are not taken yet), Start the new session, or End it as any turn off
// (not clean, the app is closing or asks to close, or the player turned it off meanwhile).
enum class RelaunchStep { Wait, Start, End };
RelaunchStep relaunch_step(SessionEnd end, const std::string& commit_error, bool unlocks_taken, bool closing,
                           bool turn_off_wanted);

} // namespace pv::app
