// FireRed or LeafGreen played to a link trade in the Cable Club, through the test channel of a
// game in the game runtime: the buttons go to its network pad, and where the player stands is read
// from the game's memory (the save block the game keeps in RAM: gSaveBlock1Ptr in IWRAM points to
// it; position at +0, map group and number at +4 and +5, party count at +0x34, the party at +0x38,
// 100 bytes a Pokémon, its OT id at +4; pret pokefirered include/global.h). Under the link presses
// shorter than about 0.2 s are often lost, so every press is held 0.25 s.
// Every wait has its own limit: a stage that shows no progress fails the check soon.
#pragma once

#include <chrono>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "Gen1Player.hpp"

namespace linkplay::gen3 {

constexpr uint32_t kSaveBlock1Ptr = 0x03005008; // FireRed and LeafGreen (USA, Europe) rev 1
constexpr uint8_t kGroupViridian2F = 5, kNumViridian2F = 5, kGroupTradeCenter = 0, kNumTradeCenter = 1;

struct Where {
    bool ok = false;
    int x = 0, y = 0, group = -1, num = -1;
};

class Player {
public:
    Player(Game& game, std::string name) : g(game), m_name(std::move(name)) {}

    void sleep(double seconds) { std::this_thread::sleep_for(std::chrono::milliseconds((int)(seconds * 1000))); }
    void press(uint32_t button, double hold = 0.25, double after = 0.25) {
        g.hold(button);
        sleep(hold);
        g.hold(0);
        sleep(after);
    }
    uint32_t block() {
        std::vector<uint8_t> b;
        if (!g.read(kSaveBlock1Ptr, 4, &b) || b.size() != 4) return 0;
        const uint32_t p = b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24;
        return p >= 0x02000000 && p < 0x02040000 ? p : 0;
    }
    Where where() {
        Where w;
        const uint32_t p = block();
        std::vector<uint8_t> b;
        if (!p || !g.read(p, 6, &b) || b.size() != 6) return w;
        w.ok = true;
        w.x = (int16_t)(b[0] | b[1] << 8);
        w.y = (int16_t)(b[2] | b[3] << 8);
        w.group = b[4];
        w.num = b[5];
        return w;
    }
    // The OT ids of the party the game last put in its save block (it does so when it saves).
    std::vector<uint32_t> party_ot_ids() {
        std::vector<uint32_t> ids;
        const uint32_t p = block();
        std::vector<uint8_t> b;
        if (!p || !g.read(p + 0x34, 4 + 6 * 100, &b) || b.size() != 604) return ids;
        const int count = b[0];
        for (int i = 0; i < count && i < 6; i++) {
            const size_t at = 4 + (size_t)i * 100 + 4;
            ids.push_back(b[at] | b[at + 1] << 8 | b[at + 2] << 16 | (uint32_t)b[at + 3] << 24);
        }
        return ids;
    }
    std::string describe() {
        const Where w = where();
        if (!w.ok) return m_name + ": save block not readable";
        return m_name + ": map " + std::to_string(w.group) + "." + std::to_string(w.num) + " at " + std::to_string(w.x) + "," +
               std::to_string(w.y);
    }

    // From the title screen to standing in the Pokémon Center 2F, facing the Cable Club's counter.
    void boot(double seconds) {
        const auto t0 = std::chrono::steady_clock::now();
        // The title, then CONTINUE: A until the save block says Viridian's Center 2F, then a few more
        // A (the continue screen) and a pause for the map to come up.
        for (;;) {
            const Where w = where();
            if (w.ok && w.group == kGroupViridian2F && w.num == kNumViridian2F) break;
            if (elapsed(t0) > seconds) throw std::runtime_error(m_name + ": the save did not load (" + describe() + ")");
            press(kA, 0.25, 0.75);
        }
        for (int i = 0; i < 8; i++) press(kA, 0.25, 0.75);
        sleep(3);
        // Any text a stray A opened closes with B; then face the counter (it stands below it).
        for (int i = 0; i < 3; i++) press(kB, 0.25, 0.4);
        press(kUp, 0.25, 0.5);
    }

    // Talks to the receptionist, picks the Trade Center, saves, and waits for the link; the host's
    // game confirms. A until the game warps both players into the Trade Center.
    void to_trade_center(double seconds) {
        const auto t0 = std::chrono::steady_clock::now();
        for (;;) {
            const Where w = where();
            if (w.ok && w.group == kGroupTradeCenter && w.num == kNumTradeCenter) return;
            if (elapsed(t0) > seconds) throw std::runtime_error(m_name + ": not in the Trade Center (" + describe() + ")");
            press(kA, 0.25, 1.25);
        }
    }

    // Holds a direction until the player stands on another tile (up to 2 s), then lets go. In the
    // Cable Club rooms both games move in step over the link, so a step can take much longer than
    // on its own; a short press there often only turns the player.
    void step(uint32_t dir) {
        const Where from = where();
        g.hold(dir);
        for (int i = 0; i < 20; i++) {
            sleep(0.1);
            const Where n = where();
            if (n.ok && (n.x != from.x || n.y != from.y)) break;
        }
        g.hold(0);
        sleep(0.35);
    }

    // Walks onto the chair at (cx, cy): across first, then up or down; when both are blocked, a
    // step down (away from the table) and across again. Every press and where it led is kept in
    // the trail, which a failure reports.
    void sit(int cx, int cy, double seconds) {
        const auto t0 = std::chrono::steady_clock::now();
        sleep(4); // the warp's fade and the walk in
        bool across_first = true;
        int still = 0, switches = 0;
        Where last = where();
        while (elapsed(t0) < seconds) {
            const Where w = where();
            if (!w.ok) throw std::runtime_error(m_name + ": save block not readable in the Trade Center");
            if (w.group != kGroupTradeCenter || w.num != kNumTradeCenter) throw std::runtime_error(m_name + ": left the Trade Center");
            if (w.x == cx && w.y == cy) return;
            uint32_t dir = 0;
            const bool across = across_first ? w.x != cx : w.y == cy;
            if (switches >= 2) dir = kDown, switches = 0; // stuck both ways: one step back
            else if (across) dir = w.x < cx ? kRight : kLeft;
            else dir = w.y < cy ? kDown : kUp;
            step(dir);
            const Where n = where();
            trail(dir, n);
            if (n.x == last.x && n.y == last.y) {
                // A first press only turns the player; twice in place: blocked, try the other axis.
                if (++still >= 2) {
                    across_first = !across_first;
                    still = 0;
                    switches++;
                }
            } else {
                still = 0;
                switches = 0;
            }
            last = n;
        }
        throw std::runtime_error(m_name + ": did not reach the chair at " + std::to_string(cx) + "," + std::to_string(cy) + " (" +
                                 describe() + "; last steps:" + m_trail + ")");
    }

    // On the trade screen (the cursor starts on the first own Pokémon): it, TRADE, then yes to the
    // offer, until the save block holds a Pokémon of `partner_ot`.
    void trade_first(uint32_t partner_ot, double seconds) {
        const auto t0 = std::chrono::steady_clock::now();
        sleep(40); // both seated: "Communication standby...", then the trade screen (about half a minute in the linked runs)
        press(kA, 0.25, 1.0);    // the first Pokémon: SUMMARY / TRADE
        press(kDown, 0.25, 0.6); // TRADE
        press(kA, 0.25, 2.0);
        int presses = 0;
        for (;;) {
            for (uint32_t id : party_ot_ids())
                if (id == partner_ot) return;
            if (elapsed(t0) > seconds)
                throw std::runtime_error(m_name + ": the trade did not reach its save (" + describe() + ")");
            // The offer ("Is this trade okay?") and any text: A now and then, never B (it would cancel).
            sleep(3);
            if (presses++ < 40) press(kA, 0.25, 0.25);
        }
    }

private:
    void trail(uint32_t dir, const Where& w) {
        const char* n = dir == kLeft ? "L" : dir == kRight ? "R" : dir == kUp ? "U" : dir == kDown ? "D" : "?";
        m_trail += std::string(" ") + n + ">" + std::to_string(w.x) + "," + std::to_string(w.y);
        if (m_trail.size() > 240) m_trail.erase(0, m_trail.size() - 240);
    }
    static double elapsed(std::chrono::steady_clock::time_point t0) {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    }
    Game& g;
    std::string m_name;
    std::string m_trail;
};

} // namespace linkplay::gen3
