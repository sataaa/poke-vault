// What happens to a session's save when it ends. Plain rules, no Windows
// code, so they can be tested on their own.
#pragma once

#include <cstdint>
#include <string>

namespace pv::app {

// How a cartridge plays: in the game runtime (an official RetroArch and its core), on its
// recompiled build, or not yet. The runtime takes a game when this version has a session
// layout for its system, core and save: a Game Boy game on Gambatte whose save is the
// cartridge RAM alone, found in the ROMs folder. Games with a clock in their save follow later.
enum class PlayRoute { Runtime, Build, None };
PlayRoute play_route(const std::string& system, const std::string& core, bool save_is_ram_only, bool has_rom,
                     bool has_build);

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
