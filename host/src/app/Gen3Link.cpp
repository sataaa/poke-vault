#include "Gen3Link.hpp"

namespace pv::app {

bool gen3_link_game(const std::string& id) {
    return id == "pokeruby" || id == "pokesapphire" || id == "pokeemerald" || id == "pokefirered" || id == "pokeleafgreen";
}

bool is_link_core(const std::string& core) { return core == kLinkCore; }

std::vector<std::string> netplay_arguments(NetplayRole role, uint16_t port) {
    if (role == NetplayRole::None || port == 0) return {};
    const std::string p = std::to_string(port);
    if (role == NetplayRole::Host) return {"-H", "--port", p, "--nick", "host"};
    return {"-C", kNetplayAddress, "--port", p, "--nick", "client"};
}

NetplayState netplay_state_in_log(NetplayRole role, const std::string& lines, NetplayState current) {
    if (role == NetplayRole::None) return current;
    NetplayState s = current;
    size_t start = 0;
    while (start < lines.size()) {
        size_t end = lines.find('\n', start);
        if (end == std::string::npos) end = lines.size();
        const std::string line = lines.substr(start, end - start);
        start = end + 1;
        if (line.find("[Netplay]") == std::string::npos) continue;
        const bool joined_line = line.find(" has joined as player") != std::string::npos;
        const bool own_join = line.find("You have joined as player") != std::string::npos;
        if (role == NetplayRole::Host) {
            if (line.find("Failed to set up netplay sockets") != std::string::npos ||
                line.find("Failed to listen on both") != std::string::npos ||
                line.find("Failed to set a hosting address") != std::string::npos) {
                if (s != NetplayState::Joined) s = NetplayState::Failed;
            } else if (own_join) {
                if (s == NetplayState::Waiting) s = NetplayState::Listening;
            } else if (joined_line) {
                s = NetplayState::Joined;
            } else if (line.find(" has disconnected") != std::string::npos) {
                s = NetplayState::Left;
            }
        } else {
            if (own_join || line.find("Connected to:") != std::string::npos)
                s = NetplayState::Joined;
            else if (line.find("Failed to") != std::string::npos)
                s = s == NetplayState::Joined ? NetplayState::Left : NetplayState::Failed;
            else if (line.find("disconnected") != std::string::npos)
                s = s == NetplayState::Joined ? NetplayState::Left : NetplayState::Failed;
        }
    }
    return s;
}

bool host_listening(NetplayState s) { return s == NetplayState::Listening || s == NetplayState::Joined; }

std::string save_file_in_log(const std::string& log) {
    static const std::string kMark = "Redirecting save file to \"";
    const size_t at = log.rfind(kMark);
    if (at == std::string::npos) return {};
    const size_t from = at + kMark.size();
    const size_t to = log.find('"', from);
    const size_t eol = log.find('\n', from);
    if (to == std::string::npos || (eol != std::string::npos && to > eol)) return {};
    return log.substr(from, to - from);
}

bool session_hardcore(bool wants_hardcore, bool on_link_core) { return wants_hardcore && !on_link_core; }

LinkStep gen3_link_step(const LinkView& l, const LinkSideView& host, const LinkSideView& client) {
    if (host.gone || client.gone) return l.joined ? LinkStep::PartnerLeft : LinkStep::Failed;
    auto failed = [](NetplayState s) { return s == NetplayState::Failed; };
    auto left = [](NetplayState s) { return s == NetplayState::Left; };
    if (!l.joined) {
        if (host.missed || client.missed) return LinkStep::Failed;
        if (failed(host.state) || failed(client.state) || left(client.state) || left(host.state)) return LinkStep::Failed;
        if (l.since_yes > kLinkOuterTimeout) return LinkStep::Failed;
        if (l.since_host_run >= 0 && l.since_host_run > kLinkTalkTimeout) return LinkStep::Failed;
        if (host.on_link && client.on_link) return LinkStep::Join;
        return LinkStep::Keep;
    }
    if (left(host.state) || left(client.state) || failed(host.state) || failed(client.state))
        return l.talking ? LinkStep::Lost : LinkStep::Failed;
    if (!l.talking) {
        if (host.state == NetplayState::Joined && client.state == NetplayState::Joined) return LinkStep::Talk;
        if ((l.since_host_run >= 0 && l.since_host_run > kLinkTalkTimeout) || l.since_yes > kLinkOuterTimeout)
            return LinkStep::Failed;
    }
    return LinkStep::Keep;
}

bool link_wait_starts(bool host_on_link, bool client_started_on_link, bool cart_hosted) {
    return host_on_link && (!cart_hosted || client_started_on_link);
}

Gen3Refusal gen3_link_refusal(const Gen3Side& a, const Gen3Side& b, bool have_link_core) {
    if (!gen3_link_game(a.id) || !gen3_link_game(b.id)) return Gen3Refusal::NotGen3;
    if (a.game == b.game) return Gen3Refusal::Same;
    if (!a.live || !b.live) return Gen3Refusal::NotLive;
    if (a.has_cable || b.has_cable) return Gen3Refusal::HasCable;
    if (!have_link_core) return Gen3Refusal::NoCore;
    if (!a.commands || !b.commands) return Gen3Refusal::NoBlockRule;
    return Gen3Refusal::None;
}

Gen3StartPlan plan_gen3_start(const std::string& cart_id, const Gen3Side& partner, bool have_link_core) {
    Gen3StartPlan p;
    if (!gen3_link_game(cart_id) || !gen3_link_game(partner.id)) p.refusal = Gen3Refusal::NotGen3;
    else if (partner.game == 0 || !partner.live) p.refusal = Gen3Refusal::NotLive;
    else if (partner.has_cable) p.refusal = Gen3Refusal::HasCable;
    else if (!have_link_core) p.refusal = Gen3Refusal::NoCore;
    else if (!partner.commands) p.refusal = Gen3Refusal::NoBlockRule;
    if (p.refusal == Gen3Refusal::None) {
        p.cart = NetplayRole::Host;
        p.partner = NetplayRole::Client;
    }
    return p;
}

Gen3Pair gen3_start_pair(const Gen3StartPlan& plan, uint64_t cart, uint64_t partner) {
    if (plan.refusal != Gen3Refusal::None || cart == 0 || partner == 0 || cart == partner) return {};
    Gen3Pair p;
    (plan.cart == NetplayRole::Host ? p.host : p.client) = cart;
    (plan.partner == NetplayRole::Host ? p.host : p.client) = partner;
    return p;
}

bool partner_returns(bool partner_live, bool partner_on_link_core, bool partner_turning_off, bool closing) {
    return partner_live && partner_on_link_core && !partner_turning_off && !closing;
}

int catch_em_all_target(const std::string& id) {
    if (id == "pokefirered") return 170;
    if (id == "pokeruby") return 177;
    if (id == "pokeemerald") return 212;
    return 0;
}

bool trade_blocks_catch_em_all(const std::string& id) { return id == "pokeblue" || id == "pokesilver" || id == "pokeleafgreen"; }

CatchWarning catch_em_all_warning(const std::string& id, int owned, bool signed_in) {
    if (!signed_in) return CatchWarning::None;
    if (trade_blocks_catch_em_all(id)) return CatchWarning::TradeBlocks;
    const int target = catch_em_all_target(id);
    if (target > 0 && (owned < 0 || owned >= target - kCatchMargin)) return CatchWarning::NotCounted;
    return CatchWarning::None;
}

std::vector<CatchGame> catch_questions(const std::vector<CatchGame>& games, const std::vector<std::string>& told) {
    std::vector<CatchGame> out;
    for (const CatchGame& g : games) {
        if (g.game.empty() || g.save.empty() || gen3_link_game(g.game)) continue;
        bool was_told = false;
        for (const std::string& t : told) was_told = was_told || t == g.save;
        bool twice = false;
        for (const CatchGame& o : out) twice = twice || o.save == g.save;
        if (!was_told && !twice) out.push_back(g);
    }
    return out;
}

} // namespace pv::app
