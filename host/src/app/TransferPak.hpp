// The rules of the Transfer Pak picker: which saves a Nintendo 64 game can use, which controller
// port each picked one goes to, how the focus moves, and what a controller's buttons
// mean in a dialog. Plain rules, no drawing.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "../platform/GameEnvironment.hpp"
#include "Catalogue.hpp"
#include "SaveLibrary.hpp"
#include "Session.hpp"

namespace pv::app::pak {

constexpr int kPorts = 4;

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

// A Nintendo 64 game whose Transfer Pak takes cartridges: it starts with the picker,
// and --pak is accepted for it. One with an empty transferPakGames starts without.
bool offers_carts(const CatalogGame& game);

// The save in the cartridge of each game in `takes` (the Nintendo 64 game's
// transferPakGames) in shelf order, then the other saves of those games, oldest first.
// Decided by the game a save belongs to, never by its bytes. Nothing when `takes` is empty.
std::vector<Cart> offered(const SaveLibrary& library, const std::vector<InstalledGame>& games,
                          const std::vector<std::string>& takes);

enum class Pick { Picked, Unpicked, Full, Unusable };

class Picker {
public:
    enum class Row { Carts, Buttons };
    static constexpr int kNoThanks = 0, kStart = 1;

    explicit Picker(std::vector<Cart> carts = {});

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
};

// Ports as given on the command line: save ids, "" or "-" for an empty port. False with the
// reason when one of them is not a usable save of a game in `takes`; more than four are refused.
bool carts_for(const std::vector<std::string>& ports, const SaveLibrary& library, const std::vector<InstalledGame>& games,
               const std::vector<std::string>& takes, std::vector<PakCart>* out, std::string* why);

// What Stadium is told about its Transfer Paks: for each cart the ROM and the session's copy of
// the save, which is added to `uses`.
platform::GameVariables load(const std::vector<PakCart>& carts, const fs::path& session_dir, std::vector<SaveUse>* uses);

// Controllers in a dialog: what was pressed in this frame, as Game Boy buttons. What a
// controller holds when the dialog opens does nothing until it is released, and a held
// direction repeats.
class DialogPads {
public:
    static constexpr double kRepeatAfter = 0.400, kRepeatEvery = 0.120; // seconds

    void open() { m_pads.clear(); }
    uint32_t pressed(int pad, uint32_t held, double now);

private:
    struct Pad {
        uint32_t ignored = 0, held = 0;
        double repeat_at = 0;
    };
    std::map<int, Pad> m_pads;
};

} // namespace pv::app::pak
