#include "LinkRules.hpp"

#include <algorithm>

#include "CableRelay.hpp"
#include "Gen3Link.hpp"
#include "Collection.hpp"
#include "PokemonRules.hpp"

namespace pv::app {

const Cable* cable_of(const std::vector<Cable>& cables, uint64_t game) {
    for (const Cable& c : cables)
        if (c.joins(game)) return &c;
    return nullptr;
}

bool linkable(const LinkGame& g) { return runtime_link_game(g.id) || gen3_link_game(g.id); }

bool same_link_family(const std::string& a, const std::string& b) {
    if (a == b) return link_self(a); // two copies of one game: only a group that says so
    const LinkCable cable = link_cable_of(a);
    return cable != LinkCable::None && cable == link_cable_of(b) && link_group_of(a) == link_group_of(b);
}

LinkRefusal start_connected_refusal(const std::string& new_id, const LinkGame* focused,
                                    const std::vector<Cable>& cables, bool at_cap) {
    if (!runtime_link_game(new_id) && !gen3_link_game(new_id)) return LinkRefusal::NotLinkable;
    if (focused && focused->id == new_id && !link_self(new_id)) return LinkRefusal::SameGame;
    if (at_cap) return LinkRefusal::Cap;
    const bool focus_links = focused && (runtime_link_game(focused->id) || gen3_link_game(focused->id));
    if (focus_links && !same_link_family(new_id, focused->id)) return LinkRefusal::OtherFamily;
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
        if (g.game != game && g.live && linkable(g) && same_link_family(self->id, g.id) && !cable_of(cables, g.game))
            out.push_back(g.game);
    return out;
}

bool can_take_cable(const CableSide& g) {
    if (!g.live || g.has_cable) return false;
    if (gen3_link_game(g.id)) return g.link_possible;
    if (!runtime_link_game(g.id)) return false;
    return g.super_game_boy ? g.cable_possible : g.has_port;
}

CableOff cable_item_off(const CableSide& g, bool have_link_core) {
    if (gen3_link_game(g.id) && !have_link_core) return CableOff::NeedsLinkCore;
    if (!g.live || g.has_cable || !g.no_rule) return CableOff::None;
    return runtime_link_game(g.id) || gen3_link_game(g.id) ? CableOff::NeedsFirewallRule : CableOff::None;
}

RelinkPlan plan_relink(const CableSide& a, const CableSide& b) {
    RelinkPlan p;
    if (a.game == b.game || !can_take_cable(a) || !can_take_cable(b) || !same_link_family(a.id, b.id) ||
        gen3_link_game(a.id)) {
        p.refused = true;
        return p;
    }
    for (const CableSide* g : {&a, &b})
        if (g->super_game_boy && collection::super_game_boy_title(g->id)) p.restart.push_back(g->game);
    p.plug_now = p.restart.empty();
    return p;
}

bool start_connected_asks_first(const CableSide& partner) { return partner.super_game_boy; }

bool sgb_offer_eligible(bool from_sgb, bool live, bool turning_off, bool restart_pending, bool has_cable) {
    return from_sgb && live && !turning_off && !restart_pending && !has_cable;
}

} // namespace pv::app
