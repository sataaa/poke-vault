#include "InputMap.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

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

bool is_reserved_key(int c) { return c == vk::Escape || (c >= vk::F1 && c <= vk::F4) || c == vk::F11; }

int host_key_bit(int c) {
    if (c == vk::Escape) return kHostKeyEsc;
    return c >= vk::F1 && c <= vk::F4 ? c - vk::F1 : -1;
}

namespace {

// The held bit of a shortcut's key (16 and up, apart from the pressed bits), -1: none.
int shortcut_hold_bit(int c) {
    switch (c) {
    case vk::Tab: return 16;
    case vk::F11: return 17;
    case vk::Enter: return 18;
    case vk::M: return 19;
    default: return -1;
    }
}

int shortcut_bit(const HostKeyEvent& e) { return host_shortcut(e.vk, KeyMods{e.ctrl, e.alt, e.shift, e.win}); }

} // namespace

int host_shortcut(int c, const KeyMods& m) {
    if (m.win) return -1;
    if (c == vk::Tab && m.ctrl && !m.alt) return m.shift ? kHostKeyPrevGame : kHostKeyNextGame;
    if (c == vk::F11 && !m.ctrl && !m.alt && !m.shift) return kHostKeyFullscreen;
    if (c == vk::Enter && m.alt && !m.ctrl && !m.shift) return kHostKeyFullscreen;
    if (c == vk::M && m.ctrl && !m.alt && !m.shift) return kHostKeyMute;
    return -1;
}

bool plain_key(int c, const KeyMods& m) {
    if (c == vk::Enter || c == vk::Space || c == vk::Tab) return !m.ctrl && !m.alt && !m.win;
    return true;
}

bool host_watches_key(int c) { return host_key_bit(c) >= 0 || shortcut_hold_bit(c) >= 0; }

HostKeyRoute route_host_key(const HostKeyEvent& e, unsigned& held, unsigned& pressed) {
    const int index = host_key_bit(e.vk);
    if (index < 0) {
        // A shortcut: taken from a game window in front, with its release.
        const int hold = shortcut_hold_bit(e.vk);
        if (hold < 0) return HostKeyRoute::Pass;
        const unsigned hbit = 1u << hold;
        if (held & hbit) {
            if (!e.down) {
                held &= ~hbit;
                return e.game_in_front || e.host_in_front ? HostKeyRoute::Take : HostKeyRoute::Pass;
            }
            // A repeat of the shortcut is taken; a press without its modifiers means its release
            // was missed: it is a new press.
            if (shortcut_bit(e) >= 0) return e.game_in_front || e.host_in_front ? HostKeyRoute::Take : HostKeyRoute::Pass;
            held &= ~hbit;
        }
        const int shortcut = e.down && e.game_in_front ? shortcut_bit(e) : -1;
        if (shortcut < 0) return HostKeyRoute::Pass;
        held |= hbit;
        pressed |= 1u << shortcut;
        return HostKeyRoute::Take;
    }
    const unsigned bit = 1u << index;
    if (held & bit) { // its release, or a repeat while it is held
        if (!e.down) held &= ~bit;
        return e.game_in_front || e.host_in_front ? HostKeyRoute::Take : HostKeyRoute::Pass;
    }
    if (!e.down || !e.game_in_front) return HostKeyRoute::Pass;
    if (e.alt && e.vk == vk::F4 && !e.ctrl && !e.win) {
        held |= bit;
        return HostKeyRoute::Close;
    }
    if (e.ctrl || e.alt || e.win) return HostKeyRoute::Pass;
    held |= bit;
    pressed |= bit;
    return HostKeyRoute::Take;
}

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
