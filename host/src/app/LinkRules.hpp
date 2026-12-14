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

// Whether this game can take a cable: Red, Blue, Yellow, Gold, Silver and Crystal.
bool linkable(const LinkGame& g);

enum class LinkRefusal { None, Cap, NotLinkable, FocusNotLinkable, FocusHasCable };
// Whether cart `new_id` may be started connected to the focused game
// (nullptr: no game has focus).
LinkRefusal start_connected_refusal(const std::string& new_id, const LinkGame* focused,
                                    const std::vector<Cable>& cables, bool at_cap);
// The running games that can be joined to `game`, in stage order.
std::vector<uint64_t> link_partners(const std::vector<LinkGame>& games, const std::vector<Cable>& cables,
                                    uint64_t game);
// The cable of `game`, or nullptr.
const Cable* cable_of(const std::vector<Cable>& cables, uint64_t game);

} // namespace pv::app
