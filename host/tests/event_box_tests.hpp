// The event box (app::events): the gift file, and a whole trade as a game that drives the clock sends
// it, over the relay's rules. The Pokémon here is made up.
#pragma once

#include <memory>

#include "app/CableRelay.hpp"
#include "app/EventBox.hpp"
#include "app/EventGifts.hpp"
#include "app/SaveLibrary.hpp"
#include "platform/Sha256.hpp"

namespace event_box_tests {

namespace ev = pv::app::events;

inline std::vector<uint8_t> made_up_file() {
    std::vector<uint8_t> f(69, 0x50);
    f[0] = 1, f[1] = 0x99, f[2] = 0xFF;
    for (int i = 0; i < 44; i++) f[3 + i] = (uint8_t)(i + 1);
    f[3] = 0x99;
    f[3 + 12] = 0xFE; // two bytes that cannot be sent as they are
    f[3 + 27] = 0xFE;
    f[3 + 33] = 5;
    f[47] = 0x80, f[48] = 0x81;
    f[58] = 0x82, f[59] = 0x83, f[60] = 0x84;
    return f;
}

// The game's side of the cable, over the relay.
struct Player {
    pv::app::CableRelay relay;
    std::shared_ptr<ev::EventBox> box;
    uint64_t cable = 0;
    double t = 1;
    explicit Player(const ev::Gift& g) : box(std::make_shared<ev::EventBox>(g)) {
        relay.add_game(1);
        relay.connected(1, 11);
        relay.add_device(2, box);
        cable = relay.connect(1, 2);
    }
    int send(uint8_t b) {
        t += 0.016;
        std::vector<pv::app::RelayWrite> out;
        const uint8_t frame[2] = {b, 0};
        relay.received(11, frame, 2, t, &out);
        return out.size() == 1 && out[0].conn == 11 && out[0].flag == pv::app::CableRelay::kAnswer ? out[0].data : -1;
    }
    int choose(uint8_t n) { // repeats its choice, then the zeros after it
        int got = -1;
        for (int i = 0; i < 5; i++) got = send(0x60 | n);
        for (int i = 0; i < 10; i++) send(0);
        return got;
    }
    std::vector<uint8_t> block(size_t n) { // the preamble, then n bytes; what came with those
        for (int i = 0; i < 8; i++)
            if (send(0xFD) != 0xFD) return {};
        std::vector<uint8_t> got;
        for (size_t i = 0; i < n; i++) got.push_back((uint8_t)send(i % 7 == 3 ? 0xFD : 0x01)); // any byte but at the start
        return got;
    }
    void to_console() {
        send(1);
        send(0);
        choose(0);
        for (int i = 0; i < 4; i++) send(0xD0);
        send(0);
        choose(0);
    }
    std::vector<uint8_t> party() {
        block(ev::EventBox::kRandom);
        std::vector<uint8_t> p = block(ev::EventBox::kParty), patch = block(ev::EventBox::kPatch);
        // The game puts FE back where the list says.
        for (size_t i = 7; i < patch.size() && patch[i] != 0xFF; i++)
            if (p.size() == ev::EventBox::kParty) p[19 + patch[i] - 1] = 0xFE;
        return p;
    }
};

inline void run(const std::function<void(bool, int)>& check) {
#define EB_CHECK(x) check((x), __LINE__)
    ev::Gift g;
    std::string err;
    const auto file = made_up_file();
    EB_CHECK(ev::parse_gift(file, {}, &g, &err) && g.species == 0x99 && g.data[12] == 0xFE && g.trainer[1] == 0x81 && g.nickname[2] == 0x84);
    auto refused = [&](size_t at, uint8_t v) {
        auto f = file;
        f[at] = v;
        ev::Gift none;
        std::string why;
        return !ev::parse_gift(f, {}, &none, &why) && !why.empty() && none.species == 0;
    };
    EB_CHECK(refused(0, 2) && refused(1, 0x15) && refused(2, 0) && refused(3 + 33, 0) && refused(3 + 33, 101));
    EB_CHECK(refused(47, 0x50) && refused(48, 0xFE) && refused(58, 0x50) && refused(59, 0x4F));
    auto cut_short = file;
    cut_short.pop_back();
    EB_CHECK(!ev::parse_gift(cut_short, {}, &g, &err) && !ev::parse_gift({}, {}, &g, nullptr));
    auto endless = file;
    std::fill(endless.begin() + 47, endless.begin() + 58, (uint8_t)0x80);
    EB_CHECK(!ev::parse_gift(endless, {}, &g, &err));

    // A whole visit.
    Player p(g);
    EB_CHECK(p.cable != 0 && p.box->stage() == ev::BoxStage::Waiting);
    EB_CHECK(p.send(1) == 2 && p.box->stage() == ev::BoxStage::Connected); // the game drives the clock
    EB_CHECK(p.send(0) == 0 && p.choose(0) == 0x60);
    EB_CHECK(p.send(0xD0) == 0xD4 && p.send(0xD5) == 0xD4); // the Trade Center, whatever the player is on
    p.send(0);
    EB_CHECK(p.choose(0) == 0x60);
    const auto party = p.party();
    EB_CHECK(party.size() == 418 && party[0] == 0x80 && party[11] == 1 && party[12] == 0x99 && party[13] == 0xFF);
    EB_CHECK(std::equal(g.data.begin(), g.data.end(), party.begin() + 19)); // with both FE back in their places
    EB_CHECK(std::equal(g.trainer.begin(), g.trainer.end(), party.begin() + 283) &&
             std::equal(g.nickname.begin(), g.nickname.end(), party.begin() + 349));
    EB_CHECK(p.box->stage() == ev::BoxStage::Choosing && !p.box->agreed());
    // Not after all: back to the choice. Then the trade.
    EB_CHECK(p.choose(3) == 0x60 && p.choose(1) == 0x62 && p.box->stage() == ev::BoxStage::Choosing);
    EB_CHECK(p.choose(3) == 0x60 && p.choose(2) == 0x62 && p.box->agreed() && !p.box->given());
    EB_CHECK(p.choose(2) == 0x62 && !p.box->given()); // completed, not saved yet
    EB_CHECK(p.choose(2) == 0x62 && p.box->given() && p.box->stage() == ev::BoxStage::Done);
    // The parties cross again: a second one is refused, now and on a later visit.
    EB_CHECK(p.party().size() == 418 && p.choose(0) == 0x60 && p.choose(2) == 0x61);
    EB_CHECK(p.choose(0) == 0x60 && p.choose(2) == 0x61 && p.choose(0x0F) == 0x6F); // asked again; the way out
    p.to_console();
    p.party();
    EB_CHECK(p.choose(0) == 0x60 && p.choose(2) == 0x61 && !p.box->agreed() && p.box->stage() == ev::BoxStage::Done);

    // The player cancels: back in the room, and the console works again.
    Player c(g);
    c.to_console();
    c.party();
    EB_CHECK(c.choose(0x0F) == 0x6F && c.box->stage() == ev::BoxStage::Connected && !c.box->given());
    c.choose(0);
    EB_CHECK(c.party().size() == 418 && c.box->stage() == ev::BoxStage::Choosing);

    // A reset in the middle of the parties: after a silence the next visit starts afresh.
    Player r(g);
    r.to_console();
    r.block(ev::EventBox::kRandom);
    for (int i = 0; i < 8; i++) r.send(0xFD);
    for (int i = 0; i < 100; i++) r.send(0x01);
    r.t += 10;
    EB_CHECK(r.send(1) == 2);
    r.send(0);
    r.choose(0);
    r.choose(0);
    EB_CHECK(r.party() == party);

    // The cable's end: the box forgets the visit, not that the gift was given.
    r.relay.unplug(r.cable);
    EB_CHECK(r.box->stage() == ev::BoxStage::Waiting && r.relay.cables(r.t).empty());
    p.relay.remove_game(2);
    EB_CHECK(p.relay.cables(p.t).empty() && p.box->given() && p.box->stage() == ev::BoxStage::Done);

    // Numbers: no two alike, and two boxes cannot be joined.
    Player n(g);
    EB_CHECK(!n.relay.add_device(1, n.box) && !n.relay.add_device(2, n.box) && !n.relay.add_device(3, nullptr) && !n.relay.add_game(2));
    EB_CHECK(n.relay.add_device(3, n.box) && n.relay.add_device(4, n.box) && n.relay.connect(3, 4) == 0);
    // The relay never waits for a box: a clock tick long after gives the game nothing.
    std::vector<pv::app::RelayWrite> out;
    n.send(1);
    n.relay.tick(n.t + 100, &out);
    EB_CHECK(out.empty() && n.relay.cables(n.t + 100).size() == 1 && n.relay.cables(n.t + 100)[0].talking &&
             n.relay.cables(n.t + 100)[0].waiting_for == 0);
}

// The second generation: its file, the stats it leaves out, and a whole visit as Gold sends it. The
// Pokémon here is made up.
inline void run_second(const std::function<void(bool, int)>& check) {
#define EB_CHECK(x) check((x), __LINE__)
    std::vector<uint8_t> f(73, 0x50);
    std::fill(f.begin() + 3, f.begin() + 51, (uint8_t)0);
    f[0] = 1, f[1] = f[3] = 0x99, f[2] = 0xFF;
    f[3 + 2] = 33, f[3 + 6] = 0x12, f[3 + 7] = 0xFE; // the trainer's number, with a byte that cannot be sent
    f[3 + 11] = 0x27, f[3 + 12] = 0x10;              // 10000 of HP experience
    f[3 + 21] = 0xFA, f[3 + 22] = 0xAA, f[3 + 31] = 50;
    f[51] = 0x80, f[55] = 0xFE; // a leftover after the name's end
    f[62] = 0x82;
    const ev::BaseStats base{100, 80, 60, 40, 20, 10};
    ev::Gift g;
    std::string err;
    EB_CHECK(!ev::parse_gift(f, {}, &g, &err) && !err.empty()); // no stats, and nothing to work them out from
    EB_CHECK(ev::parse_gift(f, base, &g, &err) && g.generation == 2 && g.data.size() == 48 && g.trainer[4] == 0x50);
    auto stat = [&](size_t i) { return g.data[34 + 2 * i] << 8 | g.data[35 + 2 * i]; };
    // DVs 15, 10, 10, 10 and so 8 for HP; the root of 10000 is 100. HP now and at most, then the five.
    EB_CHECK(stat(0) == 180 && stat(1) == 180 && stat(2) == 100 && stat(3) == 75 && stat(4) == 55 && stat(5) == 35 && stat(6) == 25);
    auto with = f;
    with[3 + 34] = with[3 + 36] = 0, with[3 + 35] = 7, with[3 + 37] = 9;
    EB_CHECK(ev::parse_gift(with, base, &g, &err) && stat(0) == 7 && stat(1) == 9 && stat(2) == 0); // its own stats stay
    auto egg = f;
    egg[1] = 0xFD;
    EB_CHECK(ev::parse_gift(egg, base, &g, &err) && g.species == 0xFD && g.data[0] == 0x99 && stat(0) == 0 && stat(1) == 180);
    egg[1] = 0x98;
    EB_CHECK(!ev::parse_gift(egg, base, &g, &err));

    EB_CHECK(ev::parse_gift(f, base, &g, &err));
    Player p(g);
    auto choose = [&](uint8_t kind, uint8_t n) {
        int got = -1;
        for (int i = 0; i < 12; i++) got = p.send(kind | n);
        for (int i = 0; i < 10; i++) p.send(0);
        return got;
    };
    auto to_table = [&] { return choose(0x70, 5) == 0x75 && choose(0x70, 6) == 0x76; };
    std::vector<uint8_t> party, patch, mail;
    auto cross = [&] {
        p.block(ev::EventBox::kRandom);
        party = p.block(ev::EventBox::kParty2);
        patch = p.block(ev::EventBox::kPatch2);
        mail.clear();
        bool preamble = true;
        for (int i = 0; i < 6; i++) preamble = p.send(0x20) == 0x20 && preamble;
        for (int i = 0; i < 384; i++) mail.push_back((uint8_t)p.send(i < 200 ? 0x7F : 0)); // text, as a real message has
        return preamble;
    };
    EB_CHECK(p.send(1) == 2 && p.send(0) == 0 && choose(0x60, 1) == 0x61); // not a first-generation game
    EB_CHECK(p.send(0xD1) == 0xD1 && p.send(0xD2) == 0xD1);                // the Trade Center only
    for (int i = 0; i < 4; i++) p.send(0);
    EB_CHECK(to_table() && cross());
    EB_CHECK(party.size() == 444 && party[0] == 0x80 && party[11] == 1 && party[12] == 0x99 && party[13] == 0xFF);
    // The trainer's number twice, each with its FE sent as FF and listed; the list's two ends.
    EB_CHECK(party[19] == 0x12 && party[20] == 0xFF && party[21] == 0x99 && party[21 + 7] == 0xFF);
    EB_CHECK(patch[6] == 0 && patch[7] == 2 && patch[8] == 10 && patch[9] == 0xFF && patch[10] == 0xFF && patch[11] == 0);
    EB_CHECK(party[309] == 0x80 && party[375] == 0x82 && party[320] == 0x50 && party[443] == 0);
    EB_CHECK(std::all_of(mail.begin(), mail.begin() + 282, [](uint8_t c) { return c == 0; }) && mail[282] == 0xFF && mail[283] == 0);
    EB_CHECK(p.box->stage() == ev::BoxStage::Choosing);
    // Not after all, then the trade. It has the gift when it comes back after saving, not before.
    EB_CHECK(choose(0x70, 1) == 0x70 && choose(0x70, 1) == 0x72 && p.box->stage() == ev::BoxStage::Choosing);
    EB_CHECK(choose(0x70, 0) == 0x70 && choose(0x70, 2) == 0x72 && p.box->agreed());
    EB_CHECK(choose(0x70, 2) == 0x72 && p.box->agreed() && !p.box->given()); // a Celebi in it: both have to say so
    EB_CHECK(to_table() && p.box->given() && p.box->stage() == ev::BoxStage::Done);
    // A second one is refused; the way out, and the next visit too.
    EB_CHECK(cross() && choose(0x70, 0) == 0x70 && choose(0x70, 2) == 0x71 && choose(0x70, 0x0F) == 0x7F);
    EB_CHECK(to_table() && cross() && choose(0x70, 0) == 0x70 && choose(0x70, 2) == 0x71 && !p.box->agreed());
}

// The list of gifts, and the mark a save keeps. `games_json`: the app's own games.json.
inline void run_gifts(const std::string& games_json, const std::filesystem::path& dir, const std::function<void(bool, int)>& check) {
#define EB_CHECK(x) check((x), __LINE__)
    EB_CHECK(ev::url_path("a b/Pok\xC3\xA9 (1).pk1") == "a%20b/Pok%C3%A9%20%281%29.pk1");
    const auto shipped = ev::parse_event_gifts(games_json);
    EB_CHECK(shipped.size() == 71 && shipped[0].species == 151 && shipped[0].trainer == "MARIO" && shipped[1].species == 25);
    for (const auto& g : shipped) {
        if (!g.cart.empty()) { // an event cartridge's: nothing to download
            EB_CHECK(g.url.empty() && g.sha256.empty() && g.size == 0 && g.cart.size() == 40 && !ev::gift_file_ok(g, {}));
            continue;
        }
        EB_CHECK(g.url.rfind("https://raw.githubusercontent.com/", 0) == 0 && g.url.find(' ') == std::string::npos);
        if (g.wifi()) { // a DS game's Wonder Card, whose number the save keeps: one gift a number
            const bool gen5 = g.games.front() == "pokeblack";
            EB_CHECK(g.size == (gen5 ? 720u : 856u) && (gen5 ? g.games.size() == 2 || g.games.size() == 4 : g.id.rfind("gen4-", 0) == 0));
            EB_CHECK(g.locks.empty() == !(g.species >= 243 && g.species <= 245)); // HeartGold counts the last beast caught
            for (const std::string& game : g.games)
                EB_CHECK(std::count_if(shipped.begin(), shipped.end(), [&](const auto& o) { return o.card == g.card && std::count(o.games.begin(), o.games.end(), game); }) == 1);
            continue;
        }
        const bool second = g.games.front() == "pokegold"; // whose files may leave the stats out
        EB_CHECK(g.size == (second ? 73u : 69u) && std::all_of(g.base.begin(), g.base.end(), [&](int b) { return second ? b > 0 && b < 256 : b == 0; }));
        EB_CHECK(!g.name.empty() && !g.event.empty());
    }
    // What each gift locks: Mew almost all of Blue's set; elsewhere the "catch it" ones that ask for the
    // save's first, and Silver's one starter line.
    EB_CHECK(ev::gifts_for(shipped, "pokeblue").size() == 2);
    for (const auto& g : shipped)
        for (const std::string& game : g.games) {
            const int n = g.species;
            const bool starter = n == 154 || n == 157 || n == 160;
            const bool locks = (game == "pokeblue" && n == 151) || (game == "pokered" && n == 25) || (game == "pokegold" && n == 249) ||
                               (game == "pokesilver" && (n == 249 || starter)) || ((game == "pokecrystal" || game == "pokeheartgold") && n >= 243 && n <= 245) || (game == "pokecrystal" && n == 249);
            const auto* l = ev::lock_for(g, game);
            EB_CHECK((l != nullptr) == locks);
            EB_CHECK(!l || l->achievements.empty() == (game == "pokeblue"));
        }
    EB_CHECK(ev::gifts_for(shipped, "pokeyellow").size() == 2 && ev::gifts_for(shipped, "pokegold").size() == 30 &&
             ev::gifts_for(shipped, "pokecrystal").size() == 30 && ev::gifts_for(shipped, "pokefirered").size() == 1 &&
             ev::gifts_for(shipped, "pokeleafgreen").size() == 1 && ev::gifts_for(shipped, "pokeemerald").empty() && ev::gifts_for(shipped, "pokeruby").empty());
    EB_CHECK(ev::gifts_for(shipped, "pokeblack").size() == 11 && ev::gifts_for(shipped, "pokewhite").size() == 11 &&
             ev::gifts_for(shipped, "pokeblack2").size() == 4 && ev::gifts_for(shipped, "pokewhite2").size() == 4 && ev::gifts_for(shipped, "pokeplatinum").size() == 14);
    EB_CHECK(ev::gifts_for(shipped, "pokediamond").size() == 19 && ev::gifts_for(shipped, "pokepearl").size() == 19 &&
             ev::gifts_for(shipped, "pokeheartgold").size() == 10 && ev::gifts_for(shipped, "pokesoulsilver").size() == 10);

    const std::string sha = pv::platform::sha256_hex("abc", 3);
    auto list = [&](const std::string& source, const std::string& gifts) {
        return ev::parse_event_gifts("{\"eventGifts\":{\"source\":\"" + source + "\",\"gifts\":[" + gifts + "]}}");
    };
    const std::string good = "{\"id\":\"a-1\",\"species\":1,\"name\":\"N\",\"trainer\":\"T\",\"event\":\"E\",\"games\":[\"g\"],"
                             "\"path\":\"x y\",\"size\":3,\"sha256\":\"" + sha + "\"}";
    const auto one = list("https://h/", good + "," + good); // the same id twice
    EB_CHECK(one.size() == 1 && one[0].url == "https://h/x%20y");
    EB_CHECK(ev::gift_file_ok(one[0], {'a', 'b', 'c'}) && !ev::gift_file_ok(one[0], {'a', 'b', 'd'}) && !ev::gift_file_ok(one[0], {'a', 'b'}));
    EB_CHECK(list("http://h/", good).empty() && list("https://h", good).empty() && ev::parse_event_gifts("no").empty() && ev::parse_event_gifts("{}").empty());
    auto without = [&](const std::string& from, const std::string& to) {
        std::string s = good;
        s.replace(s.find(from), from.size(), to);
        return list("https://h/", s).empty();
    };
    EB_CHECK(without("a-1", "A,1") && without("\"species\":1", "\"species\":0") && without("\"size\":3", "\"size\":99999") &&
             without(sha, "12") && without("[\"g\"]", "[]") && without("x y", ""));

    // From an event cartridge: its SHA-1, and none of a file's fields.
    const std::string cart = "{\"id\":\"c\",\"species\":1,\"name\":\"N\",\"event\":\"E\",\"games\":[\"g\"],\"cart\":\"" + std::string(39, '1') + "A\"}";
    const auto carts = list("https://h/", cart);
    EB_CHECK(carts.size() == 1 && carts[0].cart == std::string(39, '1') + "a" && carts[0].url.empty());
    EB_CHECK(list("https://h/", "{\"id\":\"c\",\"species\":1,\"name\":\"N\",\"event\":\"E\",\"games\":[\"g\"],\"cart\":\"12\"}").empty());
    EB_CHECK(list("https://h/", good.substr(0, good.size() - 1) + ",\"cart\":\"" + std::string(40, '1') + "\"}").empty()); // both

    // The mark: once, kept in library.json, and through a set-aside copy's note and a restored backup.
    namespace fs = std::filesystem;
    std::string err;
    const pv::app::DataPaths paths{dir};
    {
        fs::create_directories(dir);
        std::ofstream(paths.library()) << "{\"saves\":[{\"id\":\"pokered\",\"gameId\":\"pokered\",\"file\":\"pokered.sav\"}]}";
        pv::app::SaveLibrary lib(paths);
        lib.load(&err);
        EB_CHECK(lib.record("pokered") && lib.record("pokered")->gifts.empty());
        EB_CHECK(lib.mark_gift("pokered", "a-1", &err) && lib.mark_gift("pokered", "a-1", &err) && lib.mark_gift("pokered", "b-2", &err));
        EB_CHECK(!lib.mark_gift("nosuch", "a-1", &err) && !lib.mark_gift("pokered", "", &err) && !lib.mark_gift("pokered", "a,b", &err));
    }
    pv::app::SaveLibrary again(paths);
    again.load(&err);
    EB_CHECK(again.record("pokered") && again.record("pokered")->gifts == std::vector<std::string>({"a-1", "b-2"}));
    // A gift taken in a session: the save has it at once, and the mark once it is stored. A working copy
    // set aside instead brings the mark back with it.
    EB_CHECK(!again.has_gift("pokered", "c-3") && again.has_gift("pokered", "a-1"));
    again.expect_gift("pokered", "c-3");
    EB_CHECK(again.has_gift("pokered", "c-3") && again.record("pokered")->gifts.size() == 2);
    const fs::path working = dir / "working.sav";
    std::ofstream(working, std::ios::binary) << std::string(0x8000, 'y');
    const fs::path aside = again.quarantine("pokered", "pokered-0", working, &err);
    again.settle_gifts("pokered", false);
    EB_CHECK(!aside.empty() && !again.has_gift("pokered", "c-3"));
    {
        std::ifstream info((fs::is_directory(aside) ? aside : aside.parent_path()) / "INFO.txt");
        const std::string text((std::istreambuf_iterator<char>(info)), std::istreambuf_iterator<char>());
        EB_CHECK(text.find("gifts=a-1,b-2,c-3\n") != std::string::npos);
    }
    again.expect_gift("pokered", "d-4");
    again.settle_gifts("pokered", true);
    again.settle_gifts("pokered", true);
    EB_CHECK(again.record("pokered")->gifts == std::vector<std::string>({"a-1", "b-2", "d-4"}));
    const fs::path backup = dir / "old.sav";
    std::ofstream(backup, std::ios::binary) << std::string(0x8000, 'x');
    std::string id;
    EB_CHECK(again.restore_deleted("pokered", backup, &id, &err) == pv::app::SaveEdit::Ok && again.record(id) && again.record(id)->gifts.size() == 3);
#undef EB_CHECK
}

} // namespace event_box_tests
