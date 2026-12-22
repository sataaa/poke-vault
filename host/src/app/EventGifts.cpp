#include "EventGifts.hpp"

#include <algorithm>
#include <cctype>

#include "../platform/Sha256.hpp"
#include "Json.hpp"

namespace pv::app::events {

std::string url_path(const std::string& path) {
    static const char hex[] = "0123456789ABCDEF";
    std::string out;
    for (const unsigned char c : path) {
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.' ||
                           c == '_' || c == '~' || c == '/';
        if (plain) out += (char)c;
        else out += {'%', hex[c >> 4], hex[c & 15]};
    }
    return out;
}

std::vector<EventGift> parse_event_gifts(const std::string& text) {
    std::vector<EventGift> out;
    std::string perr;
    const Json j = Json::parse(text, &perr);
    if (!perr.empty()) return out;
    const Json& list = j["eventGifts"];
    const std::string source = list["source"].as_string("");
    if (source.rfind("https://", 0) != 0 || source.back() != '/') return out;
    for (const Json& e : list["gifts"].items()) {
        EventGift g;
        g.id = e["id"].as_string("");
        g.species = (int)e["species"].as_number(0);
        g.name = e["name"].as_string("");
        g.trainer = e["trainer"].as_string("");
        g.event = e["event"].as_string("");
        for (const Json& game : e["games"].items())
            if (game.is_string()) g.games.push_back(game.as_string());
        for (const auto& [game, titles] : e["locks"].members()) {
            EventGift::Lock l{game, {}};
            for (const Json& t : titles.items())
                if (t.is_string()) l.achievements.push_back(t.as_string());
            g.locks.push_back(std::move(l));
        }
        const auto& base = e["base"].items();
        for (size_t i = 0; i < g.base.size() && base.size() == g.base.size(); i++) g.base[i] = (int)base[i].as_number(0);
        g.cart = e["cart"].as_string("");
        for (char& c : g.cart) c = (char)std::tolower((unsigned char)c);
        const double card = e["card"].as_number(0);
        g.card = card >= 1 && card < 2048 ? (int)card : 0;
        if (e.has("card") && !g.card) continue;
        const std::string path = e["path"].as_string("");
        if (g.cart.empty()) g.url = source + url_path(path);
        g.sha256 = e["sha256"].as_string("");
        for (char& c : g.sha256) c = (char)std::tolower((unsigned char)c);
        const double size = e["size"].as_number(0);
        const bool id_ok = !g.id.empty() && std::all_of(g.id.begin(), g.id.end(), [](unsigned char c) {
            return std::islower(c) || std::isdigit(c) || c == '-';
        });
        if (!id_ok || g.species < 1 || g.name.empty() || g.event.empty() || g.games.empty()) continue;
        const bool from_file = !g.trainer.empty() && !path.empty() && g.sha256.size() == 64 && size >= 1 && size <= 4096;
        const bool from_cart = g.cart.size() == 40 && g.cart.find_first_not_of("0123456789abcdef") == std::string::npos &&
                               path.empty() && g.sha256.empty();
        if (g.cart.empty() ? !from_file : !from_cart || g.card) continue;
        if (std::any_of(out.begin(), out.end(), [&](const EventGift& o) { return o.id == g.id; })) continue;
        g.size = (uint64_t)size;
        out.push_back(std::move(g));
    }
    return out;
}

std::vector<EventGift> gifts_for(const std::vector<EventGift>& all, const std::string& game_id) {
    std::vector<EventGift> out;
    for (const EventGift& g : all)
        if (std::find(g.games.begin(), g.games.end(), game_id) != g.games.end()) out.push_back(g);
    return out;
}

const EventGift::Lock* lock_for(const EventGift& gift, const std::string& game_id) {
    const auto it = std::find_if(gift.locks.begin(), gift.locks.end(), [&](const EventGift::Lock& l) { return l.game == game_id; });
    return it == gift.locks.end() ? nullptr : &*it;
}

bool gift_file_ok(const EventGift& gift, const std::vector<uint8_t>& bytes) {
    return gift.cart.empty() && bytes.size() == gift.size && platform::sha256_hex(bytes.data(), bytes.size()) == gift.sha256;
}

} // namespace pv::app::events
