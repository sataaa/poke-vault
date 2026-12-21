// An event distribution: a box at the other end of the link cable that trades one gift Pokémon to a
// first-generation game (Red, Blue, Yellow), as the machines at Nintendo's events did. The game goes
// through its own Cable Club trade; the box plays the other Game Boy, byte for byte.
//
// The box only ever answers. It tells the game to drive the clock (0x02 to its 0x01), and from then
// on every byte the box sends is the answer to one the game sent, so it needs no timing of its own.
//
// What a trade is, as the game that drives the clock sends it (seen in this app's own relay traces
// of two games trading):
//   01                 who drives the clock
//   6n, then 00        a choice both must make: n is the choice, repeated until the other's comes
//   Dn                 the Cable Club menu: bit 2 is the A button, the low two bits the line
//   FD.. + 10 bytes    random numbers
//   FD.. + 418 bytes   the trainer's name, the party, the trainers' and Pokémon's names
//   FD.. + 196 bytes   where the party held FE, which cannot be sent
//   6n, then 00        the Pokémon to trade (n = its place, F = Cancel, which both have to choose)
//   6n, then 00        2 = trade, 1 = not after all (either can say so)
//   6n, then 00, twice after the trade: "Trade completed", then the game has saved
//   FD.. again         the parties cross once more, for another trade
//
// Plain rules, no sockets: CableRelay gives it the bytes.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace pv::app::events {

// One Pokémon as a first-generation game sends it in a trade.
struct Gen1Gift {
    uint8_t species = 0;             // the games' internal number
    std::array<uint8_t, 44> data{};  // the party structure
    std::array<uint8_t, 11> trainer{}, nickname{}; // in the games' characters, 0x50 ends them
};
// Reads a .pk1 file (one Pokémon of the international games: a list of one, 69 bytes). False, with
// the reason in `err`, for anything else, or a Pokémon a game could not have sent.
bool parse_pk1(const std::vector<uint8_t>& file, Gen1Gift* out, std::string* err);

// What is at the other end of a cable that is not a game: it answers each byte at once.
class CableDevice {
public:
    virtual ~CableDevice() = default;
    // The byte that goes back for the one the game sent. `now` in seconds.
    virtual uint8_t exchange(uint8_t in, double now) = 0;
    // The cable was taken out, or the game's connection ended.
    virtual void cut() = 0;
};

enum class BoxStage {
    Waiting,   // no game talks yet
    Connected, // the receptionist, the room, the walk to the console
    Block,     // the parties cross
    Choosing,  // the player picks the Pokémon to send
    Trading,   // agreed: the animation, until the game has saved
    Done,      // the gift is in the game and the game has saved
};

class EventBox : public CableDevice {
public:
    explicit EventBox(const Gen1Gift& gift);
    uint8_t exchange(uint8_t in, double now) override;
    void cut() override;

    // Safe to read from any thread while the relay's thread trades.
    BoxStage stage() const { return m_stage; }
    uint64_t bytes() const { return m_bytes; }   // exchanged so far (the box's light blinks with them)
    // Set once, when the game has saved after the trade: the gift is given, and the box refuses
    // any other trade.
    bool given() const { return m_given; }
    // The player agreed to the trade: from here the cable must stay in until given().
    bool agreed() const { return m_stage == BoxStage::Trading; }

    static constexpr size_t kRandom = 10, kParty = 418, kPatch = 196;
    static constexpr double kGone = 5.0; // silent this long within a block: the game was reset

private:
    enum class Step { Link, Random, Party, Patch, Select, Confirm, Traded };
    uint8_t block(uint8_t in);
    void chosen(uint8_t n);
    void restart();

    std::array<uint8_t, kRandom> m_random{};
    std::array<uint8_t, kParty> m_party{};
    std::array<uint8_t, kPatch> m_patch{};
    Step m_step = Step::Link;
    size_t m_at = 0;        // bytes of the block sent
    bool m_preamble = false; // FD seen: the block's first other byte starts it
    int m_choice = -1;      // the game's choice being repeated, -1: none
    int m_after = 0;        // choices seen since the trade
    double m_last = -1;
    std::atomic<BoxStage> m_stage{BoxStage::Waiting};
    std::atomic<uint64_t> m_bytes{0};
    std::atomic<bool> m_given{false};
};

} // namespace pv::app::events
