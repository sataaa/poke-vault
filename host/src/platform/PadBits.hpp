// Pad button bits as the games expect them. The protocol header is the only
// definition; the app layer uses these names and never the header itself.
#pragma once

#include <cstdint>

#include "pvproto.h"

namespace pv::platform::pad {

constexpr uint32_t A = PV_PAD_A;
constexpr uint32_t B = PV_PAD_B;
constexpr uint32_t Select = PV_PAD_SELECT;
constexpr uint32_t Start = PV_PAD_START;
constexpr uint32_t Right = PV_PAD_RIGHT;
constexpr uint32_t Left = PV_PAD_LEFT;
constexpr uint32_t Up = PV_PAD_UP;
constexpr uint32_t Down = PV_PAD_DOWN;
constexpr uint32_t GbMask = PV_PAD_GB_MASK;

} // namespace pv::platform::pad
