// The controller in the games that share the stage. The app reads it and passes its buttons on as
// the focused game's own keys, so it plays one game at a time, the one that has the keyboard: the
// game runtime itself is given no button of it. (A game that runs alone reads its controller
// itself: no other game is open.) Plain rules, tested on their own; platform/PadFeeder sends the keys.
#pragma once

#include <array>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "InputMap.hpp"

namespace pv::app::feed {

// What a controller holds, for a game: the eight Game Boy buttons (gb_button_bit), then these.
constexpr uint32_t kL = 1u << 8, kR = 1u << 9;            // a Game Boy Advance's shoulders, a Pokémon mini's shake and C
constexpr uint32_t kTurboA = 1u << 10, kTurboB = 1u << 11; // X and Y on a Game Boy: A and B pressed again and again
constexpr double kTurboHalf = 0.034;                       // a turbo button is down this long, then up as long

// The game core gets its controller from the app (false: it reads one itself, and runs alone).
bool core_is_fed(const std::string& core);

// Where the app sends the controller while the focused game has the keyboard (`host_kept`: the player
// left the keys with the app): the game, a GameCube game's Game Boy Advance when that has the keys, or
// nowhere (a game that runs alone reads the controller itself: `fed` false).
enum class Place { None, Game, Gba };
Place place(bool game_has_keyboard, bool host_kept, bool fed, bool gba_has_keys);

// The buttons a controller holds, by the player's bindings. The D-pad (`hat` on a generic
// controller) and the left stick are the directions too; a button the player gave to a Game Boy
// button is no shoulder and no turbo.
uint32_t buttons(const Bindings& b, ControllerKind kind, const std::vector<int>& held, double x, double y, uint32_t hat = 0);

// The keys of a game: A, B, Select, Start, Right, Left, Up, Down, then L and R (0: none).
struct Keys {
    std::array<int, 8> gb{};
    int l = 0, r = 0;
    bool turbo = false;
    int guard = 0; // a key held down for as long as this game has the controller (dolphin::pad_guard_key)
};
// `shoulders`: the game has L and R (a Game Boy Advance, a Pokémon mini); `turbo`: a Game Boy.
Keys keys_for(const std::array<int, 8>& keys, bool shoulders, bool turbo);
std::set<int> keys_down(const Keys& k, uint32_t buttons, double now);

// The keys sent to the game in front. A button held while another game (or nothing) had the
// controller does nothing in the next one until it is let go.
class Sender {
public:
    struct Key {
        int vk;
        bool down;
        bool operator==(const Key& o) const { return vk == o.vk && down == o.down; }
    };
    // `game`: whose keys these are, 0: no game gets the controller now (every key goes up).
    std::vector<Key> step(uint64_t game, const Keys& k, uint32_t buttons, double now);
    const std::set<int>& down() const { return m_down; }

private:
    uint64_t m_game = 0;
    uint32_t m_blocked = 0;
    std::set<int> m_down;
};

// The right stick's press (R3). One game open: its menu, at once. Two or more: let go again, the next
// game; held for kHold, the menu.
class StickPress {
public:
    static constexpr double kHold = 0.5;
    enum class Act { None, NextGame, Menu };
    // `here`: the app or a game of its own is in front, with nothing over the stage. A press begun elsewhere does nothing.
    Act step(bool down, bool here, int games, double now);
    void spend() { m_used = true; } // this press did its work (it closed the menu)

private:
    bool m_down = false, m_used = false;
    double m_since = 0;
};

// The one controller a game that runs alone reads: the player's choice in Settings when it is an
// XInput one and connected, else the first connected one, else slot 0.
int alone_slot(int chosen, const std::vector<int>& connected);

} // namespace pv::app::feed
