#include "InputMap.hpp"

#include <algorithm>
#include <cstdio>

#include "../platform/PadBits.hpp"

namespace pv::app {

namespace pad = platform::pad;

uint32_t gb_button_bit(GbButton b) {
    switch (b) {
    case GbButton::A: return pad::A;
    case GbButton::B: return pad::B;
    case GbButton::Select: return pad::Select;
    case GbButton::Start: return pad::Start;
    case GbButton::Right: return pad::Right;
    case GbButton::Left: return pad::Left;
    case GbButton::Up: return pad::Up;
    case GbButton::Down: return pad::Down;
    default: return 0;
    }
}

const char* gb_button_id(GbButton b) {
    static const char* ids[] = {"a", "b", "select", "start", "right", "left", "up", "down"};
    int i = (int)b;
    return (i >= 0 && i < kGbButtonCount) ? ids[i] : "";
}

bool is_reserved_key(int c) { return c == vk::Escape || (c >= vk::F1 && c <= vk::F4); }

Bindings default_bindings() {
    Bindings b;
    // Keyboard: X/Z for A/B (A on the right, as on the handheld), Enter/Backspace for Start/Select.
    b.key = {0x58 /*X*/, 0x5A /*Z*/, vk::Backspace, vk::Enter, vk::Right, vk::Left, vk::Up, vk::Down};
    // XInput by position: the right face button is A, the bottom one is B.
    b.xinput = {xi::B, xi::A, xi::Back, xi::Start, xi::DpadRight, xi::DpadLeft, xi::DpadUp, xi::DpadDown};
    // Generic pads: the usual first buttons; directions come from the hat and stick.
    b.generic = {1, 0, 8, 9, kNoBinding, kNoBinding, kNoBinding, kNoBinding};
    return b;
}

static bool key_in_range(int c) { return c > 0 && c < 256; }
static bool pad_in_range(int c) { return c >= 0 && c < 128; }

template <typename Arr>
static bool bound_elsewhere(const Arr& arr, int button, int code) {
    for (int i = 0; i < kGbButtonCount; i++)
        if (i != button && arr[i] == code) return true;
    return false;
}

BindResult try_bind_key(Bindings& b, GbButton button, int c) {
    int i = (int)button;
    if (i < 0 || i >= kGbButtonCount || !key_in_range(c)) return BindResult::Invalid;
    if (is_reserved_key(c)) return BindResult::Reserved;
    if (bound_elsewhere(b.key, i, c)) return BindResult::Duplicate;
    b.key[i] = c;
    return BindResult::Ok;
}

BindResult try_bind_pad(Bindings& b, ControllerKind kind, GbButton button, int c) {
    int i = (int)button;
    if (i < 0 || i >= kGbButtonCount || !pad_in_range(c)) return BindResult::Invalid;
    auto& arr = b.pad(kind);
    if (bound_elsewhere(arr, i, c)) return BindResult::Duplicate;
    arr[i] = c;
    return BindResult::Ok;
}

void sanitize(Bindings& b) {
    for (int i = 0; i < kGbButtonCount; i++) {
        int c = b.key[i];
        if (!key_in_range(c) || is_reserved_key(c) || std::find(b.key.begin(), b.key.begin() + i, c) != b.key.begin() + i)
            b.key[i] = kNoBinding;
    }
    for (auto* arr : {&b.xinput, &b.generic}) {
        for (int i = 0; i < kGbButtonCount; i++) {
            int c = (*arr)[i];
            if (c == kNoBinding) continue;
            if (!pad_in_range(c) || std::find(arr->begin(), arr->begin() + i, c) != arr->begin() + i)
                (*arr)[i] = kNoBinding;
        }
    }
}

uint32_t keyboard_mask(const Bindings& b, const std::vector<int>& held) {
    uint32_t m = 0;
    for (int code : held) {
        if (is_reserved_key(code)) continue;
        for (int i = 0; i < kGbButtonCount; i++)
            if (b.key[i] == code) m |= gb_button_bit((GbButton)i);
    }
    return m & pad::GbMask;
}

uint32_t pad_mask(const Bindings& b, ControllerKind kind, const std::vector<int>& held) {
    const auto& arr = b.pad(kind);
    uint32_t m = 0;
    for (int code : held)
        for (int i = 0; i < kGbButtonCount; i++)
            if (arr[i] != kNoBinding && arr[i] == code) m |= gb_button_bit((GbButton)i);
    return m & pad::GbMask;
}

uint32_t direction_mask(double x, double y, double dz) {
    uint32_t m = 0;
    if (x > dz) m |= pad::Right;
    if (x < -dz) m |= pad::Left;
    if (y > dz) m |= pad::Down;
    if (y < -dz) m |= pad::Up;
    return m;
}

std::string key_name(int c) {
    if (c == kNoBinding) return "—";
    if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z')) return std::string(1, (char)c);
    if (c >= 0x70 && c <= 0x87) return "F" + std::to_string(c - 0x70 + 1);
    if (c >= 0x60 && c <= 0x69) return "Num " + std::to_string(c - 0x60);
    switch (c) {
    case 0x08: return "Backspace";
    case 0x09: return "Tab";
    case 0x0D: return "Enter";
    case 0x10: return "Shift";
    case 0x11: return "Ctrl";
    case 0x12: return "Alt";
    case 0x14: return "Caps Lock";
    case 0x1B: return "Esc";
    case 0x20: return "Space";
    case 0x21: return "Page Up";
    case 0x22: return "Page Down";
    case 0x23: return "End";
    case 0x24: return "Home";
    case 0x25: return "←";
    case 0x26: return "↑";
    case 0x27: return "→";
    case 0x28: return "↓";
    case 0x2D: return "Insert";
    case 0x2E: return "Delete";
    case 0xA0: return "Left Shift";
    case 0xA1: return "Right Shift";
    case 0xA2: return "Left Ctrl";
    case 0xA3: return "Right Ctrl";
    case 0xA4: return "Left Alt";
    case 0xA5: return "Right Alt";
    case 0xBA: return ";";
    case 0xBB: return "=";
    case 0xBC: return ",";
    case 0xBD: return "-";
    case 0xBE: return ".";
    case 0xBF: return "/";
    case 0xC0: return "`";
    case 0xDB: return "[";
    case 0xDC: return "\\";
    case 0xDD: return "]";
    case 0xDE: return "'";
    default: {
        char buf[16];
        snprintf(buf, sizeof buf, "Key %02X", c);
        return buf;
    }
    }
}

std::string pad_button_name(ControllerKind kind, int c) {
    if (c == kNoBinding) return "—";
    if (kind == ControllerKind::XInput) {
        switch (c) {
        case xi::DpadUp: return "D-pad ↑";
        case xi::DpadDown: return "D-pad ↓";
        case xi::DpadLeft: return "D-pad ←";
        case xi::DpadRight: return "D-pad →";
        case xi::Start: return "Menu";
        case xi::Back: return "View";
        case xi::LThumb: return "L stick";
        case xi::RThumb: return "R stick";
        case xi::LShoulder: return "LB";
        case xi::RShoulder: return "RB";
        case xi::A: return "A";
        case xi::B: return "B";
        case xi::X: return "X";
        case xi::Y: return "Y";
        default: return "Button " + std::to_string(c);
        }
    }
    return "Button " + std::to_string(c + 1);
}

} // namespace pv::app
