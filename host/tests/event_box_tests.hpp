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
    explicit Player(const ev::Gen1Gift& g) : box(std::make_shared<ev::EventBox>(g)) {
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
    ev::Gen1Gift g;
    std::string err;
    const auto file = made_up_file();
    EB_CHECK(ev::parse_pk1(file, &g, &err) && g.species == 0x99 && g.data[12] == 0xFE && g.trainer[1] == 0x81 && g.nickname[2] == 0x84);
    auto refused = [&](size_t at, uint8_t v) {
        auto f = file;
        f[at] = v;
        ev::Gen1Gift none;
        std::string why;
        return !ev::parse_pk1(f, &none, &why) && !why.empty() && none.species == 0;
    };
    EB_CHECK(refused(0, 2) && refused(1, 0x15) && refused(2, 0) && refused(3 + 33, 0) && refused(3 + 33, 101));
    EB_CHECK(refused(47, 0x50) && refused(48, 0xFE) && refused(58, 0x50) && refused(59, 0x4F));
    auto cut_short = file;
    cut_short.pop_back();
    EB_CHECK(!ev::parse_pk1(cut_short, &g, &err) && !ev::parse_pk1({}, &g, nullptr));
    auto endless = file;
    std::fill(endless.begin() + 47, endless.begin() + 58, (uint8_t)0x80);
    EB_CHECK(!ev::parse_pk1(endless, &g, &err));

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

// The list of gifts, and the mark a save keeps. `games_json`: the app's own games.json.
inline void run_gifts(const std::string& games_json, const std::filesystem::path& dir, const std::function<void(bool, int)>& check) {
    EB_CHECK(ev::url_path("a b/Pok\xC3\xA9 (1).pk1") == "a%20b/Pok%C3%A9%20%281%29.pk1");
    const auto shipped = ev::parse_event_gifts(games_json);
    EB_CHECK(shipped.size() == 2 && shipped[0].species == 151 && shipped[0].trainer == "MARIO" && shipped[1].species == 25);
    for (const auto& g : shipped) {
        EB_CHECK(g.url.rfind("https://raw.githubusercontent.com/", 0) == 0 && g.url.find(' ') == std::string::npos && g.size == 69);
        EB_CHECK(!g.name.empty() && !g.event.empty());
    }
    EB_CHECK(ev::gifts_for(shipped, "pokeyellow").size() == 2 && ev::gifts_for(shipped, "pokegold").empty());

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
