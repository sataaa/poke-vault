// Reads what a Gen 2 save (Gold, Silver, Crystal) says about itself, and
// converts the cartridge clock between the two forms it is kept in:
//   - the block emulators (BGB, VBA-M, mGBA) append to the 32 KiB SRAM, which
//     is how the save library, its backups and its exports store it;
//   - the engine's .rtc file, which a running game reads and writes beside its
//     working copy.
// Pure functions over bytes. Nothing here changes the game data of a save.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "Gen1Save.hpp"

namespace pv::app::gen2 {

constexpr size_t kSramSize = 0x8000;
constexpr size_t kClockBlockSize = 48;      // ten u32 registers, u64 unix time
constexpr size_t kShortClockBlockSize = 44; // the older variant, with a u32 time
constexpr size_t kEngineClockSize = 40;     // GBRTCPersistedState

enum class Layout { None, GoldSilver, Crystal };

// The 16-bit sum the game would store for this image. `sram` must hold
// kSramSize bytes; `layout` must not be None.
uint16_t checksum(const uint8_t* sram, Layout layout);

// The layout whose check bytes and checksum fit this 32 KiB image, or None.
Layout detect(const std::vector<uint8_t>& sram);

// Fills `out` and returns true when the save is valid (detect() != None).
// Johto and Kanto badges are counted together (0..16).
bool parse(const std::vector<uint8_t>& sram, gen1::Info* out);

// True when the save area was never written, even if the game has used the
// rest of the SRAM as scratch space: it was played, but not saved.
bool never_saved(const std::vector<uint8_t>& sram);

// Splits a 32 KiB image with an optional 44- or 48-byte clock block. `block`
// comes back empty or in the 48-byte form. False for any other size.
bool split(const std::vector<uint8_t>& file, std::vector<uint8_t>* sram, std::vector<uint8_t>* block);

// 48-byte block -> engine .rtc. False when `block` has another size.
bool engine_from_block(const std::vector<uint8_t>& block, std::vector<uint8_t>* rtc);
// Engine .rtc -> 48-byte block. False when `rtc` is not a valid engine clock.
bool block_from_engine(const std::vector<uint8_t>& rtc, std::vector<uint8_t>* block);

} // namespace pv::app::gen2
