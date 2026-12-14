// Pad button bits: the host's own names for a Game Boy's and a Nintendo 64 controller's buttons
// (bindings, menus, test pads). The values are the ones the earlier game protocol used.
#pragma once

#include <cstdint>

namespace pv::platform::pad {

constexpr uint32_t A = 1u << 0;
constexpr uint32_t B = 1u << 1;
constexpr uint32_t Select = 1u << 2;
constexpr uint32_t Start = 1u << 3;
constexpr uint32_t Right = 1u << 4;
constexpr uint32_t Left = 1u << 5;
constexpr uint32_t Up = 1u << 6;
constexpr uint32_t Down = 1u << 7;
constexpr uint32_t GbMask = 0x000000FFu;
// Nintendo 64 only
constexpr uint32_t L = 1u << 8;
constexpr uint32_t R = 1u << 9;
constexpr uint32_t Z = 1u << 10;
constexpr uint32_t CUp = 1u << 11;
constexpr uint32_t CDown = 1u << 12;
constexpr uint32_t CLeft = 1u << 13;
constexpr uint32_t CRight = 1u << 14;

} // namespace pv::platform::pad
