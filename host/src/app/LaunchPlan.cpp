#include "LaunchPlan.hpp"

#include "Collection.hpp"
#include "SessionPolicy.hpp"

namespace pv::app {

namespace {

LaunchWarning catch_warning(const std::string& game_id, int owned, bool signed_in) {
    switch (collection::catch_warning(game_id, owned, signed_in)) {
    case CatchWarning::TradeBlocks: return LaunchWarning::CatchTradeBlocks;
    case CatchWarning::NotCounted: return LaunchWarning::CatchNotCounted;
    case CatchWarning::None: break;
    }
    return LaunchWarning::None;
}

} // namespace

LaunchPlan plan_launch(const CatalogGame& game, const LaunchRequest& request, const LaunchSettings& settings,
                       const LaunchSave& save) {
    LaunchPlan p;
    p.cable = game.cable;
    // A Game Boy Advance game with its part in a link: the link core. Anything else: its catalogue
    // core, or mGBA as a Super Game Boy for Red and Blue with no cable.
    if (request.mode == LaunchMode::Gen3Link && request.role != NetplayRole::None && game.cable == LinkCable::GameBoyAdvance) {
        p.core = kLinkCore;
        p.netplay = request.role;
        p.on_link_core = true;
    } else {
        const bool with_cable = request.mode == LaunchMode::Cable;
        const CoreChoice choice = core_for_start(game, with_cable, settings.sgb_allowed);
        p.core = choice.core;
        p.super_game_boy = choice.super_game_boy;
        p.from_sgb = request.mode != LaunchMode::Gen3Link && on_gambatte_for_cable(game, with_cable, settings.sgb_allowed);
    }
    // The Game Boy cable runs on Gambatte only: a Super Game Boy has no port, and gets a cable by
    // starting again there. A Game Boy Advance game gets one by starting again on the link core.
    p.link_port = game.cable == LinkCable::GameBoy && !p.super_game_boy;
    p.cable_after_restart = (p.super_game_boy && game.cable == LinkCable::GameBoy) ||
                            (game.cable == LinkCable::GameBoyAdvance && !is_link_core(p.core));
    switch (request.mode) {
    case LaunchMode::Cable:
    case LaunchMode::Gen3Link: p.warning = catch_warning(game.id, save.owned, settings.signed_in); break;
    case LaunchMode::GbaPort:
        if (collection::box_warning(game.id, request.port_game, save.national, settings.signed_in))
            p.warning = LaunchWarning::BoxNationalDex;
        break;
    case LaunchMode::Solo: break;
    }
    return p;
}

LaunchRequest launch_request(bool cable, bool link, NetplayRole role) {
    LaunchRequest r;
    r.mode = link ? LaunchMode::Gen3Link : cable ? LaunchMode::Cable : LaunchMode::Solo;
    if (link) r.role = role;
    return r;
}

LaunchMode link_mode(LinkCable cable) { return cable == LinkCable::GameBoyAdvance ? LaunchMode::Gen3Link : LaunchMode::Cable; }

HeldGame hold_game(const std::vector<InstalledGame>& games, int index) {
    if (index < 0 || index >= (int)games.size()) return {};
    return HeldGame{games[(size_t)index].game.id};
}

int find_game(const std::vector<InstalledGame>& games, const HeldGame& held) {
    if (!held.held()) return -1;
    for (size_t i = 0; i < games.size(); i++)
        if (games[i].game.id == held.id) return (int)i;
    return -1;
}

Held answer_for(const std::vector<InstalledGame>& games, const HeldGame& held) {
    if (!held.held()) return {};
    const int index = find_game(games, held);
    return index >= 0 ? Held{HeldAnswer::Go, index} : Held{HeldAnswer::Gone, -1};
}

Held PendingStart::take(int running, const std::vector<InstalledGame>& games) {
    if (running > 0 || !waiting()) return {};
    const Held h = answer_for(games, m_game);
    m_game.clear();
    return h;
}

} // namespace pv::app
