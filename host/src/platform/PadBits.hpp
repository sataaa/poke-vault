// Pad button bits and port states as the games expect them. The protocol header is the only
// definition; the app layer uses these names and never the header itself.
#pragma once

#include <array>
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
// Nintendo 64 only
constexpr uint32_t L = PV_PAD_L;
constexpr uint32_t R = PV_PAD_R;
constexpr uint32_t Z = PV_PAD_Z;
constexpr uint32_t CUp = PV_PAD_C_UP;
constexpr uint32_t CDown = PV_PAD_C_DOWN;
constexpr uint32_t CLeft = PV_PAD_C_LEFT;
constexpr uint32_t CRight = PV_PAD_C_RIGHT;

constexpr int kPorts = PV_PAD_PORTS;

// What one controller port of the console sees.
struct Port {
    bool plugged = false;
    uint32_t buttons = 0;
    int8_t x = 0, y = 0; // stick, right and up positive
    bool operator==(const Port&) const = default;
};
using Ports = std::array<Port, kPorts>;

// What every game assumes before the first message: an idle controller in port 1.
inline Ports initial_ports() {
    Ports p;
    p[0].plugged = true;
    return p;
}

// The message that tells the game about it.
inline PvPad message(int port, const Port& p) {
    PvPad m = {};
    m.buttons = p.buttons;
    m.axis_x = p.x;
    m.axis_y = p.y;
    m.port = (uint8_t)port;
    m.flags = p.plugged ? 0 : PV_PAD_UNPLUGGED;
    return m;
}

} // namespace pv::platform::pad
