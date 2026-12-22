// Reads the Pokédex and the trainer of a DS game's save: Diamond, Pearl, Platinum, HeartGold and
// SoulSilver (Gen 4) and Black, White, Black 2 and White 2 (Gen 5). The owned flags, the player's
// name, play time and badges are read; nothing here changes a save.
//   - Gen 4: the 512 KiB flash holds two copies of the save, one per 256 KiB half, written in
//     turn. The general block at the start of each half ends in a footer: save counters, the
//     block's size, the game's build date and a CRC-16 of the block. The newest whole copy is read.
//     The trainer (name, badges, play time) is in the same general block.
//   - Gen 5: the Pokédex is its own block, with a CRC-16 after it; the save keeps a second copy of
//     every block further on, read when the first is not whole. The trainer's name and play time are
//     in one block and the badges in another, each with its own CRC-16: both are read from one copy.
// Pure functions over bytes, checked at every read: a damaged save gives nothing, never a wild access.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "Gen1Save.hpp"

namespace pv::app::gen45 {

constexpr size_t kSaveSize = 0x80000;

enum class Layout { None, DiamondPearl, Platinum, HeartGoldSoulSilver, BlackWhite, Black2White2 };

// Where a layout keeps what is read. Gen 4: the general block (`block` bytes at the start of each
// half, ending in a `footer`-byte footer) and the Pokédex in it. Gen 5: the Pokédex block at
// `dex` (`block` bytes, its CRC-16 two bytes after its end) and its second copy at `dex + backup`.
struct Geometry {
    size_t block = 0, footer = 0, dex = 0, backup = 0;
    size_t owned = 0; // the owned flags, from the start of the Pokédex
    int species = 0;  // how many species they cover
};
Geometry geometry(Layout layout);
bool gen4(Layout layout);

// CRC-16/CCITT as the games use it: polynomial 0x1021, starting from 0xFFFF.
uint16_t crc16(const uint8_t* data, size_t size);

// The game whose save `save` holds (its first 512 KiB; a file may carry an emulator's footer after
// them), or None when no copy of its Pokédex is whole. Fills `owned` (optional) from that copy.
Layout read(const std::vector<uint8_t>& save, gen1::OwnedSet* owned);

// The trainer of a save of `layout`: name (UTF-8), badges (HeartGold and SoulSilver: Johto's and
// Kanto's, 0 to 16) and play time, from the copy read() takes its Pokédex from in Gen 4, and from
// the first copy whose two blocks are whole in Gen 5. False, `out` unchanged, when none is whole.
// Gen 4 names use the game's own characters: the digits, the letters A to Z and a to z and the
// space are read, any other character shows as "?". Gen 5 names are UTF-16, with controls,
// direction marks and noncharacters shown as "?". A play time past 999:59 is none read.
bool read_trainer(const std::vector<uint8_t>& save, Layout layout, gen1::Info* out);
// The Wonder Cards a save has ever received (their numbers, in order), by the games' own record of them.
// Empty for no such save and when no copy of that block is whole.
std::vector<int> received_cards(const std::vector<uint8_t>& save, Layout layout);
// Whether a Gen 4 game's menu has MYSTERY GIFT yet (true for any other save).
bool mystery_gift_open(const std::vector<uint8_t>& save, Layout layout);
// One Gen 4 character as UTF-8 ("?" for one not read).
std::string gen4_char(uint16_t c);

} // namespace pv::app::gen45
