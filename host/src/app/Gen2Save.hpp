// Reads what a Gen 2 save (Gold, Silver, Crystal) says about itself, and
// converts the cartridge clock between the two forms it is kept in:
//   - the block emulators (BGB, VBA-M, mGBA) append to the 32 KiB SRAM, which
//     is how the save library, its backups and its exports store it;
//   - the .rtc file a running game reads and writes beside its working copy:
//     the recompiled engine's 40-byte state, or Gambatte's 8-byte time base.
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
constexpr size_t kGambatteClockSize = 8;    // the Unix time at which the clock read zero
constexpr int64_t kDay = 86400;

enum class Layout { None, GoldSilver, Crystal };

// Offsets into the SRAM image. The player data starts with the trainer ID; the game keeps
// the same bytes, in the same order, in its work RAM while it runs.
constexpr size_t kPlayerData = 0x2009;
constexpr size_t kPlayerName = 0x200B; // 11 bytes, as in Gen 1
// Where the Pokédex caught flags are (32 bytes, bit n-1 = species n); `layout` must not be None.
size_t caught_offset(Layout layout);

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

// Gambatte keeps only a time base (signed 64-bit, little-endian): the clock reads now - base.
// Block -> .rtc at Unix time `now`: the block's clock, advanced by the time since its
// timestamp unless halted (never backwards; not at all when the timestamp is 0, later than now
// or more than 2^40 s old), with 512 days added when its day carry is set. Gambatte, on its
// first read past day 511, moves on 511 days and keeps the carry only while running: the game
// sees the carry and one day more, and the block stored after that session has no carry.
// False when `block` has another size.
bool gambatte_from_block(const std::vector<uint8_t>& block, int64_t now, std::vector<uint8_t>* rtc);
// .rtc -> block at `now`: the clock now - base (0 if negative) as registers, both current and
// latched, halt clear, the day carry set past day 511 (days wrap at 512), timestamp `now`.
// False when `rtc` is not 8 bytes.
bool block_from_gambatte(const std::vector<uint8_t>& rtc, int64_t now, std::vector<uint8_t>* block);
// Whichever clock file a session left: the engine's (by its size and magic) or Gambatte's (by
// its size). False for anything else.
bool block_from_clock_file(const std::vector<uint8_t>& rtc, int64_t now, std::vector<uint8_t>* block);

// The clock value of a 48-byte block in seconds (days counted to 511, the carry adds 512 days)
// and its flags. For tests and tools; false when `block` has another size.
struct BlockClock {
    int64_t seconds = 0; // s + 60 m + 3600 h + 86400 d
    bool halted = false, carry = false;
    uint64_t timestamp = 0;
};
bool read_block(const std::vector<uint8_t>& block, BlockClock* out);
// A 48-byte block holding `seconds` (days past 511 wrap and set the carry), both register sets.
std::vector<uint8_t> make_block(int64_t seconds, bool halted, uint64_t timestamp);

} // namespace pv::app::gen2
