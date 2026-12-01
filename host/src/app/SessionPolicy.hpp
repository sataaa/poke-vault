// What happens to a session's save when it ends. Plain rules, no Windows
// code, so they can be tested on their own.
#pragma once

#include <cstdint>

namespace pv::app {

enum class SessionEnd {
    None,
    TurnedOff,  // clean: turned off before the game started, or its save was committed and it exited
    ForcedOff,  // turned off, but the game had to be killed or the commit failed; working copy set aside
    BootFailed, // never produced a first frame in time, or reported a fatal error while booting
    Crashed,    // exited, closed the pipe, went silent or reported a fatal error while running
};

// The game's SAVE_FLUSH reply allows a commit only when it arrived and reported success (status 0).
bool flush_allows_commit(bool acked, uint32_t status);

// After EXIT, the game's final save is committed only if it exited by itself with code 0.
bool exit_allows_commit(bool exited, uint32_t exit_code);

// How a turn off ends: clean only if the game exited cleanly and its last commit worked.
SessionEnd turn_off_end(bool exited_cleanly, bool commit_failed);

// Whether the working copy is moved to quarantine. A clean turn off never keeps it
// (it was committed); every other end keeps it, except a failed boot that left the
// copy identical to the canonical save, which holds nothing worth keeping.
bool should_quarantine(SessionEnd end, bool copy_differs_from_canonical);

} // namespace pv::app
