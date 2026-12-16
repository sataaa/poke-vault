// What happens to a session's save when it ends. Plain rules, no Windows
// code, so they can be tested on their own.
#pragma once

#include <cstdint>
#include <string>

#include "Catalogue.hpp"
#include "SaveLibrary.hpp"

namespace pv::app {

// How a cartridge plays: in the game runtime (an official RetroArch and its core), or not yet.
// The runtime takes a game when this version has a session layout for its system, core and
// save, and the ROM is in the ROMs folder: a Game Boy game on Gambatte whose save is the
// cartridge RAM (Red, Blue, Yellow) or the RAM and its clock (Gold, Silver, Crystal), a Game
// Boy Advance game on mGBA (Ruby, Sapphire, Emerald, FireRed, LeafGreen: the 128 KiB flash), and
// Stadium and Stadium 2 on Mupen64Plus-Next with one Transfer Pak cartridge.
enum class PlayRoute { Runtime, None };
PlayRoute play_route(const std::string& system, const std::string& core, bool has_session_layout, bool has_rom);
// Whether this version has a session layout for the game's save: Red, Blue and Yellow (the
// cartridge RAM), Gold, Silver and Crystal (the RAM and its clock), the Gen 3 games (the flash),
// Stadium (its .srm).
bool has_session_layout(const std::string& game_id);

// Red and Blue only: the games that may run on mGBA as on a Super Game Boy (their own colours for
// each scene, and their border). Yellow, Gold, Silver and Crystal never do.
bool super_game_boy_game(const std::string& game_id);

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

// Whether a session opens a link port on the relay: a linkable game on Gambatte, with a relay.
bool wants_link_port(const std::string& game_id, bool super_game_boy, bool has_relay);

enum class SessionEnd {
    None,
    TurnedOff,  // clean: turned off before the game started, or its save was committed and it exited
    ForcedOff,  // turned off, but the game had to be killed or the commit failed; working copy set aside
    BootFailed, // never showed a first frame in time, or ended while booting
    Crashed,    // exited by itself or went silent while running
};

// How long a game gets to save and to exit, in milliseconds.
struct OffTimes {
    int flush, exit;
};
OffTimes off_times(bool has_own_save, bool closing);
// What closing the app allows for the whole turn off, with the time to store the saves.
int closing_budget_ms(bool has_own_save, int paks);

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
