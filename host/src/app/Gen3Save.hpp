// Reads what a Gen 3 save (Ruby, Sapphire, Emerald, FireRed, LeafGreen) says about itself, and
// the cartridge clock mGBA appends to it.
//   - The save is the cartridge's 128 KiB flash: 32 sectors of 4 KiB, two copies of the game's
//     save (sectors 0-13 and 14-27) written in turn, each sector with its own id, checksum,
//     signature and save counter.
//   - Ruby, Sapphire and Emerald have a real-time clock. mGBA keeps its state as 16 bytes after
//     the flash (a 131,088-byte file): the clock's seven BCD registers (year, month, day,
//     weekday, hour, minute, second), its control byte, and the Unix time it was last read.
//     The library keeps that footer after the flash, as mGBA does.
// Pure functions over bytes. Nothing here changes the game data of a save.
#pragma once

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <vector>

#include "Gen1Save.hpp"

namespace pv::app::gen3 {

constexpr size_t kFlashSize = 0x20000;
constexpr size_t kClockFooterSize = 16;
constexpr size_t kSectorSize = 0x1000;
constexpr uint32_t kSectorSignature = 0x08012025;

enum class Layout { None, RubySapphire, Emerald, FireRedLeafGreen };

// The game whose save this 128 KiB image holds, or None. Only a whole copy counts: its 14 sectors
// with the signature, ids 0-13 each once, one save counter and every checksum right; the newer of
// the two whole copies (the second on a tie) is the save.
Layout detect(const std::vector<uint8_t>& flash);

// Fills `out` (name, play time and the species its Pokédex owns; badges are not read) and returns
// true when the save is valid (detect() != None).
bool parse(const std::vector<uint8_t>& flash, gen1::Info* out);

// How many species the save's Pokédex marks as owned (the owned flags in the trainer section,
// 386 species, the same place in every Gen 3 game), or -1 when the save is not valid.
int owned_count(const std::vector<uint8_t>& flash);

// Whether the player has the National Pokédex (the Pokédex's National mark in the trainer section):
// 1 yes, 0 no, -1 when the save is not valid.
int national_dex(const std::vector<uint8_t>& flash);

// The Mystery Gift of FireRed, LeafGreen and Emerald, as the save has it (Ruby and Sapphire have none).
struct MysteryGift {
    bool there = false;         // a whole save of one of those games
    bool unlocked = false;      // MYSTERY GIFT is on the title menu
    int card = 0;               // the Wonder Card it holds (its number, 1000 the Aurora Ticket's); 0: none
    bool aurora_ticket = false; // the delivery man has handed the Aurora Ticket over
};
constexpr int kAuroraTicketCard = 1000;
MysteryGift mystery_gift(const std::vector<uint8_t>& flash);

// True when the flash was never written: every byte the same (an erased chip is all 0xFF).
bool never_saved(const std::vector<uint8_t>& flash);

// Splits a 128 KiB image with an optional 16-byte clock footer. `footer` comes back empty or
// 16 bytes. False for any other size.
bool split(const std::vector<uint8_t>& file, std::vector<uint8_t>* flash, std::vector<uint8_t>* footer);

// mGBA's clock footer.
struct Clock {
    int year = 0, month = 1, day = 1, weekday = 0, hour = 0, minute = 0, second = 0; // year 0..99 (2000-2099)
    uint8_t control = 0x40; // 24-hour mode
    int64_t latched = 0;    // Unix time of the last read
};
// False when the footer is not 16 bytes or a register is no valid BCD value in its range.
bool read_footer(const std::vector<uint8_t>& footer, Clock* out);
// The footer mGBA writes for a clock that shows `local` (the local time of `unix_time`), read at `unix_time`.
std::vector<uint8_t> footer_at(int64_t unix_time, const std::tm& local);

// How many bytes of sector `id` (0-13) of a copy the game sums for `layout`.
size_t sector_size(Layout layout, int id);

// The checksum the game stores for `size` bytes of a sector: the 32-bit sum of its words, folded to 16 bits.
uint16_t sector_checksum(const uint8_t* data, size_t size);

} // namespace pv::app::gen3
