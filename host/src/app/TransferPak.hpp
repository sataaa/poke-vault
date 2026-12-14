// The rules of the Transfer Pak picker: which saves Stadium can use, which controller
// port each picked one goes to, how the focus moves, and what a controller's buttons
// mean in a dialog. Plain rules, no drawing.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "../platform/GameEnvironment.hpp"
#include "Catalogue.hpp"
#include "SaveLibrary.hpp"
#include "Session.hpp"

namespace pv::app::pak {

constexpr int kPorts = 4;        // controller ports of a Nintendo 64
constexpr int kRuntimePorts = 1; // Transfer Pak cartridges the game runtime's core takes: one

enum class CartState {
    Ready,
    NoData,  // nothing saved yet
    Damaged, // it does not add up
    InUse,   // a running game has it
};

// A save that is offered, shown as a cartridge of its game.
struct Cart {
    std::string save_id, game_id;
    int game = -1;             // index into the installed games
    bool in_cartridge = false; // the save in that game's cartridge, not another one of its saves
    CartState state = CartState::Ready;
};

// The games the first Stadium's Transfer Pak takes: the list when none is given.
const std::vector<std::string>& gen1_games();
// Whether `takes` holds a game of the second generation (Gold, Silver, Crystal).
bool takes_gen2(const std::vector<std::string>& takes);
// Whether `game` is in `takes`.
bool takes_game(const std::vector<std::string>& takes, const std::string& game);

// What the picker shows for a Nintendo 64 game: its ports (one in the game runtime, four for a
// build) and, when nothing can be picked, which text says so.
enum class NothingText { Gen1, AnyGameBoy };
struct PickerShape {
    int ports = kPorts;
    NothingText nothing = NothingText::Gen1;
};
PickerShape picker_shape(bool runtime, const std::vector<std::string>& takes);

// The save in the cartridge of each game the Transfer Pak takes (`takes`: the Nintendo 64 game's
// transferPakGames; an empty list takes nothing) in shelf order, then the other saves of those
// games, oldest first. Decided by the game a save belongs to, never by its bytes. Only games
// whose ROM the Stadium that runs can be given: a known dump in the ROMs folder for the game
// runtime (`runtime`), a build's own copy for a build.
std::vector<Cart> offered(const SaveLibrary& library, const std::vector<InstalledGame>& games, bool runtime = false,
                          const std::vector<std::string>& takes = gen1_games());

enum class Pick { Picked, Unpicked, Full, Unusable };

class Picker {
public:
    enum class Row { Carts, Buttons };
    static constexpr int kNoThanks = 0, kStart = 1;

    // `ports`: how many Transfer Paks can hold a cartridge (1 to kPorts).
    explicit Picker(std::vector<Cart> carts = {}, int ports = kPorts);
    int port_count() const { return m_port_count; }

    const std::vector<Cart>& carts() const { return m_carts; }
    // The save in a port (0-3), empty when there is none.
    const std::string& in_port(int port) const { return m_ports[(size_t)port]; }
    int port_of(const std::string& save_id) const; // -1: not picked
    const Cart* cart(const std::string& save_id) const;
    bool any_picked() const;
    bool any_ready() const;

    // Puts a cart in the lowest empty port, or takes it out. The others keep their ports.
    Pick toggle(int cart);
    void empty_port(int port);
    // The saves have changed: shows the new list and takes out what can no longer be used.
    // Returns the saves that were taken out.
    std::vector<std::string> refresh(std::vector<Cart> carts);

    Row row() const { return m_row; }
    int focused_cart() const { return m_cart; } // also while the buttons have the focus; -1: no carts
    int focused_button() const { return m_button; }
    void focus_cart(int cart);
    void focus_button(int button);
    // One step; false when there is nothing in that direction.
    bool move(int dx, int dy);

    // What the session needs. The ROM is the installed ROM of the save's own game.
    std::vector<PakCart> session_carts(const std::vector<InstalledGame>& games) const;

private:
    std::vector<Cart> m_carts;
    std::array<std::string, kPorts> m_ports;
    Row m_row = Row::Carts;
    int m_cart = -1, m_button = kNoThanks;
    int m_port_count = kPorts;
};

// Ports as given on the command line: save ids, "" or "-" for an empty port. False with the
// reason when one of them is not a usable save. More than four are refused, and in the game
// runtime (`runtime`) any save beyond port 1. `takes` as for offered().
bool carts_for(const std::vector<std::string>& ports, const SaveLibrary& library, const std::vector<InstalledGame>& games,
               std::vector<PakCart>* out, std::string* why, bool runtime = false,
               const std::vector<std::string>& takes = gen1_games());

// What Stadium is told about its Transfer Paks: for each cart the ROM and the session's copy of
// the save, which is added to `uses`.
platform::GameVariables load(const std::vector<PakCart>& carts, const fs::path& session_dir, std::vector<SaveUse>* uses);

} // namespace pv::app::pak
