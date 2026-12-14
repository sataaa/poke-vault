// What happens to a session's save when it ends. Plain rules, no Windows
// code, so they can be tested on their own.
#pragma once

#include <cstdint>
#include <string>

#include "SaveLibrary.hpp"

namespace pv::app {

// How a cartridge plays: in the game runtime (an official RetroArch and its core), on its
// recompiled build, or not yet. The runtime takes a game when this version has a session
// layout for its system, core and save, and the ROM is in the ROMs folder: a Game Boy game on
// Gambatte whose save is the cartridge RAM (Red, Blue, Yellow) or the RAM and its clock (Gold,
// Silver, Crystal), and Stadium on Mupen64Plus-Next with one Gen 1 Transfer Pak cartridge.
enum class PlayRoute { Runtime, Build, None };
PlayRoute play_route(const std::string& system, const std::string& core, bool has_session_layout, bool has_rom,
                     bool has_build);
// Whether this version has a session layout for the game's save: Red, Blue and Yellow (the
// cartridge RAM), Gold, Silver and Crystal (the RAM and its clock), Stadium (its .srm).
bool has_session_layout(const std::string& game_id);
// The clock file a session writes beside the working copy: Gambatte's in the game runtime,
// the recompiled engine's otherwise.
ClockFile session_clock_file(bool runtime);

enum class SessionEnd {
    None,
    TurnedOff,  // clean: turned off before the game started, or its save was committed and it exited
    ForcedOff,  // turned off, but the game had to be killed or the commit failed; working copy set aside
    BootFailed, // never produced a first frame in time, or reported a fatal error while booting
    Crashed,    // exited, closed the pipe, went silent or reported a fatal error while running
};

// The game's SAVE_FLUSH reply allows a commit only when it arrived and reported success (status 0).
bool flush_allows_commit(bool acked, uint32_t status);

// Saves that depend on each other (a Transfer Pak session's) are not stored after the flush, but
// once, when the game is gone and has written all of them.
bool commits_after_flush(bool flush_ok, int paks);

// How long a game gets to save and to exit, in milliseconds.
struct OffTimes {
    int flush, exit;
};
OffTimes off_times(bool has_own_save, bool closing);
// Stadium waits this long itself for the end of a save that is being made.
constexpr OffTimes kStadiumWaits{2500, 1000};
// What closing the app allows for the whole turn off, with the time to store the saves.
int closing_budget_ms(bool has_own_save, int paks);

// After EXIT, the game's final save is committed only if it exited by itself with code 0.
bool exit_allows_commit(bool exited, uint32_t exit_code);

// How a turn off ends: clean only if the game exited cleanly and its last commit worked.
SessionEnd turn_off_end(bool exited_cleanly, bool commit_failed);

// Whether the working copy is moved to quarantine. A clean turn off never keeps it
// (it was committed); every other end keeps it, except a failed boot that left the
// copy identical to the canonical save, which holds nothing worth keeping.
bool should_quarantine(SessionEnd end, bool copy_differs_from_canonical);

} // namespace pv::app
