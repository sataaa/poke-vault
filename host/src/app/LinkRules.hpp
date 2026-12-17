// Who may be joined to whom by a link cable, and what a cable is. The cable itself is the
// relay in CableRelay (rules) and platform/LinkRelay (sockets).
//
// No Windows and no Siv3D code, so the rules can be tested without a game.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace pv::app {

struct Cable {
    uint64_t id = 0;
    uint64_t a = 0, b = 0; // the games, as the host numbers them
    bool plugged = false;  // false: waits until both games run
    bool talking = false;  // the two games have exchanged bytes
    uint64_t waiting_for = 0; // one game has waited this long for this one (see CableRelay)
    bool joins(uint64_t game) const { return a == game || b == game; }
    uint64_t other(uint64_t game) const { return a == game ? b : a; }
};

struct LinkGame {
    uint64_t game = 0; // as the host numbers it
    std::string id;    // catalogue id
    bool live = false; // booting or running, and its link port is open
};

// Whether this game can take a cable: its catalogue entry gives it one (the Game Boy cable: Red,
// Blue, Yellow, Gold, Silver and Crystal; the Game Boy Advance cable: Ruby, Sapphire, Emerald,
// FireRed, LeafGreen, see Gen3Link).
bool linkable(const LinkGame& g);
// Whether two games may be joined: the same cable and the same cable group (games.json). Two copies
// of one game only when its cable group links a game with itself (link_self: the Trading Card Games).
bool same_link_family(const std::string& a, const std::string& b);

// OtherFamily: a Game Boy game and a Game Boy Advance game, either way round.
// SameGame: the focused game is this cart, whose cable group does not link a game with itself.
enum class LinkRefusal { None, Cap, NotLinkable, FocusNotLinkable, FocusHasCable, OtherFamily, SameGame };
// Whether cart `new_id` may be started connected to the focused game
// (nullptr: no game has focus). A Game Boy cart starts connected to a Game Boy game, a Game Boy
// Advance cart to a Game Boy Advance game (its plan: plan_gen3_start in Gen3Link).
LinkRefusal start_connected_refusal(const std::string& new_id, const LinkGame* focused,
                                    const std::vector<Cable>& cables, bool at_cap);
// The running games that can be joined to `game`, in stage order.
std::vector<uint64_t> link_partners(const std::vector<LinkGame>& games, const std::vector<Cable>& cables,
                                    uint64_t game);
// The cable of `game`, or nullptr.
const Cable* cable_of(const std::vector<Cable>& cables, uint64_t game);

// Red and Blue on mGBA as a Super Game Boy have no cable: a cable plugged into one starts it again
// on Gambatte first, after the player's yes.

// A running game, as the cable rules see it.
struct CableSide {
    uint64_t game = 0;
    std::string id;
    bool live = false;            // booting or running, not turning off, no restart under way
    bool super_game_boy = false;  // on mGBA as a Super Game Boy
    bool has_port = false;        // its link port is open (Gambatte)
    bool cable_possible = false;  // on mGBA, a port would be allowed (a verified block rule)
    bool has_cable = false;
    // A Game Boy Advance game: it links on the link core (both games restart for it), when the
    // runtime has that core and the game runs with a verified block rule.
    bool link_possible = false;
    // It runs without a verified block rule for the game runtime: RetroArch started without its
    // command interface, so it can never take a cable (set once it runs, never while booting).
    bool no_rule = false;
};
// Why a game's menu shows its link cable item turned off, with a reason, instead of leaving it out:
// a Game Boy Advance game on a game runtime without the link core, or a link game that runs without
// the firewall rule (no cable can ever work for it). None: the item shows as the cable rules say.
enum class CableOff { None, NeedsLinkCore, NeedsFirewallRule };
CableOff cable_item_off(const CableSide& g, bool have_link_core);
// Whether it may take a cable now (Connect in its menu, a partner in the list).
bool can_take_cable(const CableSide& g);
// A cable between a and b: refused (either cannot take one, or a Game Boy game with a Game Boy
// Advance one), plugged now (both on Gambatte), or asked first: the games in `restart` (those on
// mGBA, Red and Blue only) start again on Gambatte. Two Game Boy Advance games are planned by
// gen3_link_refusal instead (both always restart).
struct RelinkPlan {
    bool refused = false;
    bool plug_now = false;
    std::vector<uint64_t> restart;
};
RelinkPlan plan_relink(const CableSide& a, const CableSide& b);
// A cart started connected to `partner`: the dialog comes first (nothing starts on Cancel) when the
// partner is on mGBA; otherwise it starts on Gambatte at once.
bool start_connected_asks_first(const CableSide& partner);
// After an unplug: a game that left the Super Game Boy for this cable is offered the way back while
// it runs on, has no cable and nothing else is happening to it.
bool sgb_offer_eligible(bool from_sgb, bool live, bool turning_off, bool restart_pending, bool has_cable);

} // namespace pv::app
