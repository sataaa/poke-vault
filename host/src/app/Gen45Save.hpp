// Reads the Pokédex of a DS game's save: Diamond, Pearl, Platinum, HeartGold and SoulSilver
// (Gen 4) and Black, White, Black 2 and White 2 (Gen 5). Only the owned flags are read; nothing
// here changes a save.
//   - Gen 4: the 512 KiB flash holds two copies of the save, one per 256 KiB half, written in
//     turn. The general block at the start of each half ends in a footer: save counters, the
//     block's size, the game's build date and a CRC-16 of the block. The newest whole copy is read.
//   - Gen 5: the Pokédex is its own block, with a CRC-16 after it; the save keeps a second copy of
//     every block further on, read when the first is not whole.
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

} // namespace pv::app::gen45
