#include "LinkRules.hpp"

#include <algorithm>

#include "CableRelay.hpp"

namespace pv::app {

const Cable* cable_of(const std::vector<Cable>& cables, uint64_t game) {
    for (const Cable& c : cables)
        if (c.joins(game)) return &c;
    return nullptr;
}

bool linkable(const LinkGame& g) { return runtime_link_game(g.id); }

LinkRefusal start_connected_refusal(const std::string& new_id, const LinkGame* focused,
                                    const std::vector<Cable>& cables, bool at_cap) {
    if (!runtime_link_game(new_id)) return LinkRefusal::NotLinkable;
    if (at_cap) return LinkRefusal::Cap;
    if (!focused || !focused->live || !linkable(*focused)) return LinkRefusal::FocusNotLinkable;
    if (cable_of(cables, focused->game)) return LinkRefusal::FocusHasCable;
    return LinkRefusal::None;
}

std::vector<uint64_t> link_partners(const std::vector<LinkGame>& games, const std::vector<Cable>& cables,
                                    uint64_t game) {
    const auto self = std::find_if(games.begin(), games.end(), [&](const LinkGame& g) { return g.game == game; });
    std::vector<uint64_t> out;
    if (self == games.end() || !self->live || !linkable(*self) || cable_of(cables, game)) return out;
    for (const LinkGame& g : games)
        if (g.game != game && g.live && linkable(g) && !cable_of(cables, g.game)) out.push_back(g.game);
    return out;
}

} // namespace pv::app
