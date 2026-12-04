// Reads what a Gen 1 save (Red, Blue, Yellow) says about itself: the player's
// name, badges and play time. Pure functions over the raw 32 KiB SRAM, exactly
// as the games and emulators store it. Nothing here ever changes a save.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace pv::app::gen1 {

constexpr size_t kSramSize = 0x8000;

// Offsets into the SRAM image (bank 1 holds the main data).
constexpr size_t kPlayerName = 0x2598;
constexpr size_t kPlayerNameLength = 11; // including the 0x50 terminator
constexpr size_t kBadges = 0x2602;
constexpr size_t kPlayHours = 0x2CED;
constexpr size_t kPlayMinutes = 0x2CEF;
constexpr size_t kPlaySeconds = 0x2CF0;
constexpr size_t kChecksumStart = 0x2598;
constexpr size_t kChecksumEnd = 0x3522; // inclusive
constexpr size_t kChecksum = 0x3523;

enum class Check {
    Ok,
    WrongSize,   // not 32 KiB
    BadChecksum, // the main data does not add up: empty, damaged or not a Gen 1 save
};

struct Info {
    std::string name; // UTF-8, as the game shows it
    int badges = 0;   // 0..8 (Gen 2: 0..16)
    int hours = 0, minutes = 0, seconds = 0;
};

// The checksum the game would store for this image: the complement of the
// byte sum over 0x2598..0x3522. `sram` must hold kSramSize bytes.
uint8_t checksum(const uint8_t* sram);

Check check(const std::vector<uint8_t>& sram);

// Fills `out` and returns true when the save is valid (check() == Ok).
bool parse(const std::vector<uint8_t>& sram, Info* out);

// True when every byte is the same (blank cartridge RAM, such as all 0xFF or
// all 0x00): no save has been written yet.
bool is_blank(const std::vector<uint8_t>& sram);

// Decodes a name in the Gen 1 character set (stops at 0x50).
std::string decode_name(const uint8_t* p, size_t max_len);

} // namespace pv::app::gen1
