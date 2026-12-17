// How a game starts, decided in one place: the core, the Super Game Boy, the cable it takes, its
// link port, whether a restart gives it a cable, its part in a Game Boy Advance link, whether
// hardcore is possible, and the warning told before it starts. Resolved from the game's checked
// definition (its cable, the Super Game Boy flag), the player's settings and the start asked for.
// The session and the relay are given its choices and never look a game up. The warning dialogs
// (a link's catch-'em-all, Pokémon Box) read the plan's warning; who restarts for a cable still
// comes from plan_relink and plan_gen3_start (LinkRules, Gen3Link), whose answers agree with the
// plans of the restarted games (tested). A start reads no save, so its plan's warning can differ
// from the dialog's; nothing else does.
//
// No Windows and no Siv3D code, so the plans can be tested without a game.
#pragma once

#include <string>
#include <vector>

#include "Catalogue.hpp"
#include "Gen3Link.hpp"
#include "PokemonRules.hpp"

namespace pv::app {

// How the start was asked for: alone, for the Game Boy cable (a cart started connected, a game
// restarted onto Gambatte), into a Game Boy Advance link (as host or client), or a GameCube game
// with a Game Boy Advance cartridge in port 2.
enum class LaunchMode { Solo, Cable, Gen3Link, GbaPort };
struct LaunchRequest {
    LaunchMode mode = LaunchMode::Solo;
    NetplayRole role = NetplayRole::None; // Gen3Link: its part in the link
    std::string port_game;                // GbaPort: the game in port 2
};
// The request of a start as the app asks for it: `link` given (a Game Boy Advance link start, with
// `role`), else for the cable or alone. The dialog that asks first and the start both build it here.
// A link is for Game Boy Advance games only (the Game Boy cable is `cable`): plan_launch gives a
// game without the Game Boy Advance cable its own core for a link request, never the link core.
LaunchRequest launch_request(bool cable, bool link, NetplayRole role);
// The player's settings that change a start.
struct LaunchSettings {
    bool sgb_allowed = false; // the installed runtime has mGBA and no check asked for Gambatte
    bool signed_in = false;   // an account with achievements on
};
// What the saves say, for the warnings (-1: not read, or unreadable: warned, to be safe).
struct LaunchSave {
    int owned = -1;    // Cable or Gen3Link: the game's owned Pokédex count
    int national = -1; // GbaPort: the port game's save has the National Pokédex (1) or not (0)
};
enum class LaunchWarning { None, CatchTradeBlocks, CatchNotCounted, BoxNationalDex };

struct LaunchPlan {
    std::string core;            // the core it starts on
    bool super_game_boy = false; // on mGBA as a Super Game Boy
    // On Gambatte only for the cable: without it the game would be a Super Game Boy, so an unplug
    // offers it the way back.
    bool from_sgb = false;
    LinkCable cable = LinkCable::None; // the cable its definition gives it
    bool link_port = false;            // a port on the Game Boy cable relay (when there is a relay)
    // A cable can be plugged in once it runs under a verified block rule, after a restart onto the
    // cable's core: a Super Game Boy onto Gambatte, a Game Boy Advance game onto the link core.
    bool cable_after_restart = false;
    NetplayRole netplay = NetplayRole::None; // its part in a Game Boy Advance link
    bool on_link_core = false;               // achievements are off there: never hardcore
    LaunchWarning warning = LaunchWarning::None;
    bool operator==(const LaunchPlan&) const = default;
};

LaunchPlan plan_launch(const CatalogGame& game, const LaunchRequest& request, const LaunchSettings& settings,
                       const LaunchSave& save = {});

// The mode a link asks of a game with this cable: the Game Boy Advance link or the Game Boy cable.
LaunchMode link_mode(LinkCable cable);

// --- A game held by its id while the player answers
//
// A dialog that waits for the player (a start, the cable, a link, the Transfer Pak, the Pokémon Box
// and Pokémon Center notes) and a start that waits for the running games to turn off hold their game
// by its id, never by its place among the games: the ROMs folder can be read again meanwhile, and
// the games move or go. At the answer the id is looked up among the games on the shelf then, and a
// game that went cancels the answer. Places are used within one frame only.
struct HeldGame {
    std::string id; // empty: nothing held
    bool held() const { return !id.empty(); }
    void clear() { id.clear(); }
    bool operator==(const HeldGame&) const = default;
};
// The game at `index` (nothing for a place that is not there).
HeldGame hold_game(const std::vector<InstalledGame>& games, int index);
// Where the held game is among `games` now; -1 when nothing is held or it is no longer there.
int find_game(const std::vector<InstalledGame>& games, const HeldGame& held);
// The answer to a dialog about a held game: go on with the game at `index`, nothing (none held), or
// cancel because it left the shelf.
enum class HeldAnswer { Nothing, Go, Gone };
struct Held {
    HeldAnswer answer = HeldAnswer::Nothing;
    int index = -1; // Go: where it is now
};
Held answer_for(const std::vector<InstalledGame>& games, const HeldGame& held);

// A start that waits until every running game is off (Stadium and the GameCube games run alone).
// A game that ends other than cleanly cancels it. Its game is held by id, and looked up when it
// starts.
class PendingStart {
public:
    void set(HeldGame game) { m_game = std::move(game); }
    void cancel() { m_game.clear(); }
    bool waiting() const { return m_game.held(); }
    const HeldGame& game() const { return m_game; }
    void game_ended(bool cleanly) {
        if (!cleanly) cancel();
    }
    // Once no game runs, the start is taken (only once): Go with the game's place among `games`
    // now, or Gone when it left the shelf meanwhile. Nothing while games run or none waits.
    Held take(int running, const std::vector<InstalledGame>& games);

private:
    HeldGame m_game;
};

} // namespace pv::app
