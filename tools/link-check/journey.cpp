// link-check journey: one save goes through the whole trip, with the host's own code and one
// save library from start to end. Nothing is copied or edited between the stops.
//
//   1 an empty library imports save A into Red and save B into Blue
//   2 Red and Blue start, the cable goes in, both talk to the receptionist
//   3 one Pokémon each way through the Trade Center
//   4 same sessions, cable still in: both start again (the only way out of the room), go to
//     the Colosseum and battle to the end
//   5 both are turned off and store their saves
//   6 Stadium with A in the Transfer Pak of port 1: in the Lab the Potion moves from the PC
//     to the bag, saved; then Prime Cup, Poké Ball class, with the traded Pokémon sent out
//     first, one battle; turned off
//   7 Red with A: CONTINUE, the party and the bag, saved in the game, turned off
//
// It checks the bytes at every stop and prints one line for each. A failure ends the run at
// its stop, and the data folder, the pictures and the logs stay.
#include "Common.hpp"

#include <cstdarg>
#include <random>

#include "StadiumSteps.hpp"
#include "app/Json.hpp"
#include "app/TransferPak.hpp"

namespace {

struct JourneyOptions {
    fs::path install, data, save[2], out, steps;
    uint32_t seed = 1;
};

// Gen 1 save layout
constexpr size_t kPartySave = 0x2F2C, kBagSave = 0x25C9, kBagBytes = 42, kPcItemsSave = 0x27E6, kPcItemsBytes = 102,
                 kChecksum = 0x3523;
constexpr size_t kCurrentBoxSave = 0x284C; // bit 7: the boxes were set up, which Stadium does when it writes them
constexpr uint8_t kPotion = 0x14;
constexpr uint32_t kBagRam = 0xD31D; // Red and Blue

// One Pokémon of a party block (count, species, 6 x 44 bytes, 6 OT names, 6 nicknames).
struct Mon {
    std::vector<uint8_t> data, ot, nick;
    static Mon at(const uint8_t* block, int slot) {
        Mon m;
        const uint8_t* d = block + 8 + 44 * slot;
        m.data.assign(d, d + 44);
        m.ot.assign(block + 8 + 264 + 11 * slot, block + 8 + 264 + 11 * slot + 11);
        m.nick.assign(block + 8 + 330 + 11 * slot, block + 8 + 330 + 11 * slot + 11);
        return m;
    }
    int dex_species() const { return data[0]; }
    int level() const { return data[33]; }
    unsigned ot_id() const { return (unsigned)data[12] << 8 | data[13]; }
};

// What may never change: species, moves, OT ID, experience, stat experience, DVs, level, OT
// name and nickname. Returns the fields that differ; `changing` gets HP, status and PP.
std::string fixed_differences(const Mon& a, const Mon& b, std::string* changing) {
    struct Field { const char* name; size_t from, length; bool fixed; };
    static const Field fields[] = {{"species", 0, 1, true},  {"HP", 1, 2, false},        {"status", 4, 1, false},
                                   {"moves", 8, 4, true},    {"OT ID", 12, 2, true},     {"experience", 14, 3, true},
                                   {"stat exp", 17, 10, true}, {"DVs", 27, 2, true},     {"PP", 29, 4, false},
                                   {"level", 33, 1, true}};
    std::string fixed;
    for (const Field& f : fields) {
        if (memcmp(a.data.data() + f.from, b.data.data() + f.from, f.length) == 0) continue;
        (f.fixed ? fixed : *changing) += std::string(" ") + f.name;
    }
    if (a.ot != b.ot) fixed += " OT name";
    if (a.nick != b.nick) fixed += " nickname";
    return fixed;
}

std::string hex(const std::vector<uint8_t>& v) {
    std::string s;
    char b[4];
    for (uint8_t x : v) {
        snprintf(b, sizeof b, "%02X", x);
        s += b;
    }
    return s;
}

class Journey {
public:
    explicit Journey(const JourneyOptions& o) : o(o), paths(app::DataPaths::standard()) {}

    int run() {
        const auto begin = Clock::now();
        fs::create_directories(o.out);
        m_log.open(o.out / "journey.txt");
        int stop = 0;
        try {
            std::error_code same_ec;
            if (!fs::equivalent(paths.root.parent_path(), o.data, same_ec)) throw Failure("LOCALAPPDATA is not the data folder");
            fs::create_directories(paths.logs());
            platform::log_open(paths.host_log());
            stop = 1, stop_1_import();
            stop = 2, stop_2_to_4_link();
            stop = 5, stop_5_turn_off();
            stop = 6, stop_6_stadium();
            stop = 7, stop_7_back_in_red();
            stop = 8, final_state();
        } catch (const Void& e) {
            say("VOID at stop %d: %s", stop, e.what());
            end_sessions();
            platform::log_close();
            return kVoidExit;
        } catch (const std::exception& e) {
            say("FAIL stop %d: %s", stop, e.what());
            for (Side& s : side)
                if (s.session && !s.session->finished() && s.player) say("%s shows:\n%s", s.game.game.id.c_str(), s.player->last_screen().c_str());
            end_sessions();
            platform::log_close();
            say("kept: %s and %s", o.data.string().c_str(), o.out.string().c_str());
            return 1;
        }
        platform::log_close();
        say("PASS journey seed=%u, %.1f min; evidence: %s", o.seed, seconds_since(begin) / 60, o.out.string().c_str());
        return 0;
    }

private:
    const JourneyOptions& o;
    const app::DataPaths paths;
    std::ofstream m_log;
    std::unique_ptr<app::SaveLibrary> library;
    std::vector<app::InstalledGame> games;
    PacketWatch m_watch; // declared before the broker and the sessions, so it outlives both
    app::LinkBroker links;
    Side side[2];
    std::string id[2];                 // save ids of A and B
    std::vector<uint8_t> imported[2];  // the files as they were
    Mon sent[2];                       // what each side sent in the trade, from its RAM
    std::vector<uint8_t> after_link[2];// the stored saves after stop 5
    std::vector<uint8_t> after_stadium;// A after stop 6
    std::vector<uint8_t> canonical_before; // A before its next session

    void say(const char* format, ...) {
        char buf[4000];
        va_list args;
        va_start(args, format);
        vsnprintf(buf, sizeof buf, format, args);
        va_end(args);
        printf("%s\n", buf);
        fflush(stdout);
        m_log << buf << "\n";
        m_log.flush();
    }
    void pass(int stop, const std::string& what) { say("PASS stop %d: %s", stop, what.c_str()); }

    // After a failure: the games are turned off; what does not end in time is closed with its job.
    void end_sessions() {
        for (Side& s : side)
            if (s.player) s.player->stop();
        for (Side& s : side)
            if (s.session && !s.session->finished()) s.session->request_turn_off(true);
        const auto at = Clock::now();
        for (Side& s : side)
            while (s.session && !s.session->finished() && seconds_since(at) < 10) Sleep(20);
        for (Side& s : side) s.session.reset();
    }

    const app::InstalledGame& installed(const std::string& game_id) {
        for (const auto& g : games)
            if (g.game.id == game_id) return g;
        throw Failure(game_id + " is not installed in " + o.install.string());
    }
    std::vector<uint8_t> stored(const std::string& save_id) { return read_file(library->canonical_path(save_id)); }
    void keep(const std::vector<uint8_t>& bytes, const std::string& name) {
        std::ofstream(o.out / name, std::ios::binary).write((const char*)bytes.data(), (std::streamsize)bytes.size());
    }

    // Waits for the first picture; a session that ended says why.
    void running(app::Session& session, const std::string& what) {
        const auto at = Clock::now();
        while (!session.has_frame() && !session.finished() && seconds_since(at) < 30) Sleep(10);
        if (session.has_frame()) return;
        const auto out = session.outcome();
        throw Failure(what + " does not start" +
                      (out ? ": problem " + std::to_string((int)out->problem) + " " + out->technical : std::string()));
    }

    // A picture of a Game Boy game.
    void picture(app::Session& session, const std::string& name) {
        app::Frame f;
        require(session.take_frame(f, 0), "no picture for " + name);
        std::vector<uint8_t> bgra(f.rgba.size());
        for (size_t i = 0; i + 3 < f.rgba.size(); i += 4) {
            bgra[i] = f.rgba[i + 2], bgra[i + 1] = f.rgba[i + 1], bgra[i + 2] = f.rgba[i], bgra[i + 3] = 255;
        }
        stadium::write_png_bgra(o.out / (name + ".png"), bgra.data(), f.width, f.height, f.width * 4);
    }

    // The save had a backup of the state it had before this session.
    void backed_up(const std::string& save_id, const std::vector<uint8_t>& before, const char* when) {
        const auto list = library->list_backups(save_id);
        require(!list.empty() && read_file(list.front().path) == before,
                save_id + ": no backup of the save as it was before " + when);
    }

    void stop_1_import() {
        std::string err;
        library = std::make_unique<app::SaveLibrary>(paths);
        library->load(&err);
        require(err.empty(), "the library cannot be read: " + err);
        const auto text = read_file(o.install / "games.json");
        const auto catalog = app::parse_games_json(std::string(text.begin(), text.end()), &err);
        require(!catalog.empty(), "no list of games in " + (o.install / "games.json").string() + " " + err);
        games = app::scan_install_root(o.install / "games", catalog).games;
        library->set_installed(games);
        const char* game[2] = {"pokered", "pokeblue"};
        for (int i = 0; i < 2; i++) {
            side[i].game = installed(game[i]);
            imported[i] = read_file(o.save[i]);
            require(imported[i].size() == 0x8000, o.save[i].string() + " is not a 32 KiB Red or Blue save");
            require(library->import_save(game[i], o.save[i], &id[i], &err) == app::SaveEdit::Ok,
                    "cannot import " + o.save[i].string() + ": " + err);
            require(library->cartridge_save(game[i]) == id[i], id[i] + " is not in the cartridge of " + game[i]);
            side[i].save_id = id[i];
            require(stored(id[i]) == imported[i], id[i] + ": the stored bytes differ from the file");
            // What the stops expect of the saves (see the README).
            require(imported[i][kPartySave] == 1, o.save[i].string() + ": the party must hold exactly one Pokémon");
        }
        const Mon b = Mon::at(imported[1].data() + kPartySave, 0);
        require(b.dex_species() == 0xB0 && b.level() == 6, o.save[1].string() + ": B's Pokémon must be a level 6 Charmander, "
                                                            "which the Prime Cup steps send out first");
        const uint8_t* pc = imported[0].data() + kPcItemsSave;
        require(imported[0][kBagSave] == 0 && pc[0] == 1 && pc[1] == kPotion && pc[2] == 1,
                o.save[0].string() + ": A's bag must be empty and its item PC must hold exactly one Potion");
        pass(1, "A is " + id[0] + " in Red's cartridge, B is " + id[1] + " in Blue's, bytes equal to the files");
    }

    void stop_2_to_4_link() {
        PacketWatch& watch = m_watch; // the relay may call it as long as the games run
        linkplay::Meeting meeting;
        std::mt19937 rng(o.seed * 2654435761u + 17u);
        const int late = (int)(rng() & 1);
        Table table{side, watch, meeting, late};
        links.observe([&](uint64_t from, uint64_t, const app::LinkPacket& p) { watch.packet((int)from - 1, p); });
        for (int i = 0; i < 2; i++) start(side[i], *library, &links, (uint64_t)i + 1, o.seed * 4 + (uint32_t)i);
        for (int i = 0; i < 2; i++) running(*side[i].session, id[i]);
        require((rng() & 1 ? links.connect(2, 1) : links.connect(1, 2)) != 0, "no cable");

        std::atomic<int> reached{0}; // 2: both at the counter, 3: trade done, 4: battle done
        std::atomic<bool> done[2] = {false, false};
        std::string error[2];
        auto play = [&](int i) {
            Side& s = side[i];
            Player& p = *s.player;
            try {
                p.boot();
                p.walk_to_counter();
                meeting.meet(i, {}, 120, "the counter");
                if (i == late) p.wait_frames((int)(o.seed % 17));
                table.connect(i);
                if (i == 0) reached = 2;
                p.wait_frames(p.random(40));
                p.choose_room(false);
                p.sit_down();
                meeting.meet(i, {}, 60, "PLEASE WAIT!");
                table.trade(i);
                // What this side holds now: the other's Pokémon as the last one of its party.
                const auto block = p.bytes(p.ram.party, linkplay::kPartyBytes);
                require(block[0] >= 1 && block[0] <= 6, "the party count is " + std::to_string(block[0]));
                sent[i] = Mon::at(s.first_party.data(), 0);
                const auto theirs = meeting.meet(i, s.first_party, 60, "the check of the trade");
                const Mon got = Mon::at(block.data(), block[0] - 1), want = Mon::at(theirs.data(), 0);
                require(got.data == want.data && got.ot == want.ot && got.nick == want.nick,
                        "the received Pokémon is not the one the other game sent");
                p.cancel_trade();
                meeting.meet(i, {}, 60, "the room after the trade");
                if (i == 0) reached = 3;
                p.soft_reset();
                p.boot();
                p.walk_to_counter();
                meeting.meet(i, {}, 120, "the counter again");
                if (i == late) p.wait_frames((int)(o.seed % 13));
                table.connect(i);
                p.wait_frames(p.random(40));
                p.choose_room(true);
                p.sit_down();
                meeting.meet(i, {}, 60, "PLEASE WAIT! in the Colosseum");
                table.battle(i);
            } catch (const linkplay::Interrupted&) {
            } catch (const std::exception& e) {
                meeting.cancel();
                error[i] = e.what();
                s.void_run = dynamic_cast<const Void*>(&e) != nullptr;
            }
            done[i] = true;
        };
        std::thread t[2] = {std::thread(play, 0), std::thread(play, 1)};
        // Frames per second of each game while both are linked and neither is starting.
        double linked_seconds = 0;
        uint64_t linked_frames[2] = {0, 0};
        uint64_t last[2] = {0, 0};
        auto at = Clock::now();
        const auto begin = at;
        while (!done[0] || !done[1]) {
            Sleep(100);
            const double dt = seconds_since(at);
            at = Clock::now();
            uint64_t f[2];
            for (int i = 0; i < 2; i++) f[i] = side[i].io->frame();
            const bool counting = reached >= 2 && side[0].player->stage() != Stage::Boot && side[1].player->stage() != Stage::Boot &&
                                  last[0] && last[1];
            if (counting) {
                linked_seconds += dt;
                for (int i = 0; i < 2; i++) linked_frames[i] += f[i] - last[i];
            }
            for (int i = 0; i < 2; i++) last[i] = f[i];
            if (seconds_since(begin) > 1500) {
                for (Side& s : side) s.player->stop();
                meeting.cancel();
            }
        }
        for (auto& x : t) x.join();
        for (int i = 0; i < 2; i++)
            if (side[i].void_run) throw Void(error[i]);
        for (int i = 0; i < 2; i++) require(error[i].empty(), side[i].game.game.id + ": " + error[i]);
        double fps[2];
        for (int i = 0; i < 2; i++) fps[i] = linked_seconds > 0 ? (double)linked_frames[i] / linked_seconds : 0;
        char buf[200];
        snprintf(buf, sizeof buf, "both linked at the counter; %.1f and %.1f frames/s on average over %.0f s linked", fps[0], fps[1],
                 linked_seconds);
        require(fps[0] >= 58 && fps[1] >= 58, buf);
        pass(2, buf);

        for (int i = 0; i < 2; i++) {
            say("  %s sent #%02X L%d OT ID %04X: %s %s %s", side[i].game.game.id.c_str(), sent[i].dex_species(), sent[i].level(), sent[i].ot_id(),
                hex(sent[i].data).c_str(), hex(sent[i].ot).c_str(), hex(sent[i].nick).c_str());
        }
        for (int i = 0; i < 2; i++) {
            const Mon was = Mon::at(imported[i].data() + kPartySave, 0);
            require(sent[i].data == was.data && sent[i].ot == was.ot && sent[i].nick == was.nick,
                    side[i].game.game.id + " did not send the Pokémon of its save");
        }
        pass(3, "each side holds what the other sent: 44 bytes, OT name and nickname, read from both games' memory");

        require(side[0].result == -side[1].result && side[0].result != 2, "the battle results do not match");
        {
            std::lock_guard<std::mutex> lock(watch.m);
            require(watch.overlaps == 0 && watch.unmatched == 0, "the relay saw overlapping transfers");
        }
        snprintf(buf, sizeof buf, "left the Trade Center by a reset with the cable in, battle of %d turns, results %d/%d, both back in the Colosseum",
                 side[0].player->turns(), side[0].result, side[1].result);
        pass(4, buf);
        for (int i = 0; i < 2; i++) picture(*side[i].session, "stop4-" + side[i].game.game.id);
    }

    void stop_5_turn_off() {
        const std::string instance[2] = {side[0].session->instance_id(), side[1].session->instance_id()};
        turn_off_both(side);
        for (const auto& inst : instance) {
            const auto st = link_stats(paths.logs() / (inst + ".log"));
            auto v = [&](const char* k) { return st.count(k) ? st.at(k) : 0; };
            require(st.count("sent") && v("overlap") == 0 && v("dropped") == 0 && v("timeouts") == 0 && v("stale") == 0,
                    inst + ": the engine counted overlapping, dropped or late packets");
        }
        for (Side& s : side) s.session.reset();
        for (int i = 0; i < 2; i++) {
            require(!library->is_locked(id[i]), id[i] + " is still locked");
            after_link[i] = stored(id[i]);
            require(app::gen1::check(after_link[i]) == app::gen1::Check::Ok, id[i] + ": the stored save is not valid");
            backed_up(id[i], imported[i], "the link session");
            keep(after_link[i], "stop5-" + side[i].game.game.id + ".sav");
        }
        // Each holds the other's Pokémon, unchanged, and only that one.
        for (int i = 0; i < 2; i++) {
            const uint8_t* block = after_link[i].data() + kPartySave;
            require(block[0] == 1, id[i] + ": the party should hold one Pokémon");
            const Mon now = Mon::at(block, 0), was = Mon::at(imported[1 - i].data() + kPartySave, 0);
            require(now.data == sent[1 - i].data && now.ot == sent[1 - i].ot && now.nick == sent[1 - i].nick,
                    id[i] + ": the stored Pokémon is not the one that was sent");
            std::string changing;
            const std::string fixed = fixed_differences(was, now, &changing);
            require(fixed.empty(), id[i] + ": the traded Pokémon changed:" + fixed);
            if (!changing.empty()) say("  %s: changed through play:%s", id[i].c_str(), changing.c_str());
        }
        pass(5, "saves stored, A holds B's former L6 Charmander and B holds A's former L8 one, no locks, backups of the imported saves");
    }

    void stop_6_stadium() {
        canonical_before = after_link[0];
        std::vector<app::PakCart> carts;
        std::string why;
        require(app::pak::carts_for({id[0]}, *library, games, installed("pokestadium").game.transfer_pak_games, &carts, &why),
                "port 1: " + why);
        require(carts.size() == 1 && carts[0].port == 1, "A is not in port 1");
        app::SessionSettings set;
        set.game = installed("pokestadium");
        set.save_id = library->cartridge_save("pokestadium");
        set.paks = carts;
        set.volume = 0;
        set.muted = true;
        app::Session session(*library, set);
        struct TurnOffOnFailure { // the game is turned off before the session closes it
            app::Session& s;
            ~TurnOffOnFailure() {
                if (s.finished()) return;
                s.request_turn_off(true);
                const auto at = Clock::now();
                while (!s.finished() && seconds_since(at) < 10) Sleep(20);
            }
        } turn_off_on_failure{session};
        session.start();
        running(session, "Stadium");

        struct Io : stadium::Game {
            app::Session& s;
            Journey& j;
            platform::pad::Ports ports = platform::pad::initial_ports();
            app::Frame last;
            int failed = 0;
            Io(app::Session& session, Journey& journey) : s(session), j(journey) {}
            bool read(bool cartridge, uint32_t address, uint32_t length, std::vector<uint8_t>* out) override {
                return s.read_ram(cartridge, address, length, out);
            }
            void send(const PvPad& pad) override {
                auto& p = ports[pad.port % platform::pad::kPorts];
                p.plugged = !(pad.flags & PV_PAD_UNPLUGGED);
                p.buttons = pad.buttons;
                p.x = pad.axis_x;
                p.y = pad.axis_y;
                s.set_ports(ports);
            }
            bool picture(stadium::Picture* out) override {
                app::Frame f;
                if (s.take_frame(f, last.sequence)) last = std::move(f);
                if (last.rgba.empty()) return false;
                out->width = last.width, out->height = last.height, out->stride = last.width * 4;
                out->bgra.resize(last.rgba.size());
                for (size_t i = 0; i + 3 < last.rgba.size(); i += 4) {
                    out->bgra[i] = last.rgba[i + 2], out->bgra[i + 1] = last.rgba[i + 1], out->bgra[i + 2] = last.rgba[i];
                    out->bgra[i + 3] = 255;
                }
                return true;
            }
            bool alive() override { return !s.finished(); }
            void check(bool ok, const std::string& what) override {
                if (!ok) failed++;
                j.say("  %s %s", ok ? "ok" : "FAILED", what.c_str());
            }
            void log(const std::string& text) override { j.say("  %s", text.c_str()); }
        } io(session, *this);
        stadium::Steps steps(io);
        steps.out_dir = o.out;
        steps.refs = o.out; // no reference pictures: the checks read memory
        steps.gen1_rom = installed("pokered").rom;
        steps.paks_before[1] = canonical_before;
        const bool ran = steps.run_file(o.steps / "journey-stadium.txt");
        require(ran && io.failed == 0, "the Stadium steps failed (see above)");
        const stadium::Mon& first = steps.battles().first_out();
        require(first.dex == 4 && first.level == 6,
                "the first own Pokémon on the field was #" + std::to_string(first.dex) + " L" + std::to_string(first.level));
        session.request_turn_off();
        const auto at = Clock::now();
        while (!session.finished() && seconds_since(at) < 30) Sleep(10);
        const auto out = session.outcome();
        require(out && out->end == app::SessionEnd::TurnedOff && out->committed && out->commit_error.empty(),
                "Stadium did not turn off and store its saves");
        require(!library->is_locked(id[0]) && !library->is_locked(set.save_id), "a save of the Stadium session is still locked");
        backed_up(id[0], canonical_before, "the Stadium session");
        after_stadium = stored(id[0]);
        keep(after_stadium, "stop6-pokered.sav");
        require(app::gen1::check(after_stadium) == app::gen1::Check::Ok, "A: the stored save is not valid");
        // Only what Stadium may change: bank 0 scratch, box banks 2 and 3, the items, the flag that the
        // boxes were set up and the checksum.
        std::string other;
        for (size_t i = 0; i < after_stadium.size() && i < canonical_before.size(); i++) {
            const bool allowed = i < 0x2000 || (i >= 0x4000 && i < 0x8000) || (i >= kBagSave && i < kBagSave + kBagBytes) ||
                                 (i >= kPcItemsSave && i < kPcItemsSave + kPcItemsBytes) || i == kChecksum ||
                                 (i == kCurrentBoxSave && ((after_stadium[i] ^ canonical_before[i]) & 0x7F) == 0);
            if (!allowed && after_stadium[i] != canonical_before[i] && other.size() < 200) {
                char b[16];
                snprintf(b, sizeof b, " %04zX", i);
                other += b;
            }
        }
        require(other.empty() && after_stadium.size() == canonical_before.size(), "Stadium changed bytes it should not:" + other);
        const uint8_t* bag = after_stadium.data() + kBagSave;
        require(bag[0] == 1 && bag[1] == kPotion && bag[2] == 1 && after_stadium[kPcItemsSave] == 0,
                "the Potion is not in A's bag, or the PC still holds items");
        const auto& own = steps.battles();
        pass(6, "Lab: Potion from the PC to the bag, saved; Prime Cup round 1 with #4 L6 sent out first, " +
                    std::string(own.won() ? "won" : "lost") + "; A stored, only bank 0, boxes 2-3, items, the boxes-set-up flag and checksum changed");
    }

    void stop_7_back_in_red() {
        canonical_before = after_stadium;
        Side& s = side[0];
        start(s, *library, nullptr, 0, o.seed + 7);
        running(*s.session, id[0]);
        Player& p = *s.player;
        p.boot();
        const auto block = p.bytes(p.ram.party, linkplay::kPartyBytes);
        const Mon now = Mon::at(block.data(), 0), was = Mon::at(after_link[0].data() + kPartySave, 0);
        require(block[0] == 1, "Red's party should hold one Pokémon");
        std::string changing;
        const std::string fixed = fixed_differences(was, now, &changing);
        require(fixed.empty(), "the Charmander changed:" + fixed);
        if (!changing.empty()) say("  changed between stops 5 and 7:%s", changing.c_str());
        require(now.data == sent[1].data && now.ot == sent[1].ot && now.nick == sent[1].nick, "Red's Pokémon is not B's former one");
        const auto bag = p.bytes(kBagRam, 3);
        require(bag[0] == 1 && bag[1] == kPotion && bag[2] == 1, "Red's bag does not hold one Potion");
        p.start_menu("POK#MON", "Choose a POK#MON");
        picture(*s.session, "stop7-party");
        p.leave_menus();
        p.start_menu("ITEM", "CANCEL");
        picture(*s.session, "stop7-bag");
        p.leave_menus();
        p.save_game();
        turn_off(s);
        s.session.reset();
        backed_up(id[0], canonical_before, "the last Red session");
        const auto last = stored(id[0]);
        keep(last, "stop7-pokered.sav");
        require(app::gen1::check(last) == app::gen1::Check::Ok, "A: the stored save is not valid");
        const Mon kept = Mon::at(last.data() + kPartySave, 0);
        require(kept.data == now.data && kept.ot == now.ot && kept.nick == now.nick, "the stored Pokémon is not the one in the game");
        require(last[kBagSave] == 1 && last[kBagSave + 1] == kPotion, "the stored bag has no Potion");
        pass(7, "CONTINUE: B's former Charmander L6 and the Potion in the bag (RAM, pictures stop7-party and stop7-bag); saved in the game, stored, checksum valid");
    }

    void final_state() {
        const auto text = read_file(paths.library());
        std::string err;
        const app::Json j = app::Json::parse(std::string(text.begin(), text.end()), &err);
        require(err.empty() && j["locks"].is_object() && j["locks"].size() == 0, "library.json still has a lock " + err);
        for (const fs::path& dir : {paths.sessions(), paths.quarantine()}) {
            std::error_code ec;
            require(!fs::exists(dir) || fs::is_empty(dir, ec), dir.string() + " is not empty");
        }
        pass(8, "library.json has no lock; sessions and quarantine are empty");
    }
};

int usage_journey(const char* why) {
    fprintf(stderr,
            "%s\nusage: link-check journey --install-root DIR --data-dir DIR --save-a RED.sav --save-b BLUE.sav --out DIR\n"
            "                  [--seed N] [--steps DIR]\n",
            why);
    return 2;
}

} // namespace

int journey_main(int argc, char** argv) {
    JourneyOptions o;
    bool one = false;
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(NULL, self, MAX_PATH);
    o.steps = fs::path(self).parent_path() / "scripts";
    for (int i = 2; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--one") one = true;
        else if (i + 1 >= argc) return usage_journey(("missing value or unknown option: " + a).c_str());
        else if (a == "--install-root") o.install = argv[++i];
        else if (a == "--data-dir") o.data = argv[++i];
        else if (a == "--save-a") o.save[0] = argv[++i];
        else if (a == "--save-b") o.save[1] = argv[++i];
        else if (a == "--out") o.out = argv[++i];
        else if (a == "--steps") o.steps = argv[++i];
        else if (a == "--seed") o.seed = (uint32_t)strtoul(argv[++i], NULL, 10);
        else return usage_journey(("unknown option: " + a).c_str());
    }
    if (o.install.empty() || o.data.empty() || o.save[0].empty() || o.save[1].empty() || o.out.empty())
        return usage_journey("--install-root, --data-dir, --save-a, --save-b and --out are needed");
    o.data = fs::absolute(o.data);
    o.out = fs::absolute(o.out);
    if (one) return Journey(o).run();

    std::error_code ec;
    if (fs::exists(o.data) && !fs::is_empty(o.data, ec)) {
        fprintf(stderr, "the data folder %s is not empty\n", o.data.string().c_str());
        return 2;
    }
    if (const std::string running = running_user_programs(o.install); !running.empty()) {
        fprintf(stderr, "running:%s. Close it and start this again; nothing was closed.\n", running.c_str());
        return 2;
    }
    HANDLE job = CreateJobObjectW(NULL, NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li = {};
    li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li);
    int code = 1;
    for (int attempt = 0; attempt < 4; attempt++) {
        const uint32_t seed = o.seed + 1000000u * (uint32_t)attempt;
        fs::create_directories(o.data);
        const fs::path out = attempt ? o.out / ("seed-" + std::to_string(seed)) : o.out;
        std::wstring cmd = quoted(self) + L" journey --one --install-root " + quoted(o.install.wstring()) + L" --data-dir " +
                           quoted(o.data.wstring()) + L" --save-a " + quoted(o.save[0].wstring()) + L" --save-b " +
                           quoted(o.save[1].wstring()) + L" --out " + quoted(out.wstring()) + L" --steps " + quoted(o.steps.wstring()) +
                           L" --seed " + std::to_wstring(seed);
        std::string output;
        // A whole journey takes about 10 minutes; the longest step, the Stadium battle, gives up after 25.
        code = run_child(cmd, o.data, &output, job, 90 * 60, true);
        if (code == -2) printf("FAIL: the journey did not end within 90 minutes; its games were ended\n");
        if (code != kVoidExit) break;
        // The cartridges could not play this battle: the run is made again from the start.
        const fs::path aside = o.out / ("void-data-" + std::to_string(seed));
        fs::rename(o.data, aside, ec);
        if (ec) {
            printf("VOID, and the data folder cannot be moved to %s (%s): stopped\n", aside.string().c_str(), ec.message().c_str());
            code = 1;
            break;
        }
        printf("VOID: data folder moved to %s, again with another seed\n", aside.string().c_str());
    }
    CloseHandle(job);
    printf("%s\n", code == 0 ? "JOURNEY PASSED" : "JOURNEY FAILED");
    return code == 0 ? 0 : 1;
}
