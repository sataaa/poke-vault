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
    case vk::A: return 20;
    case vk::F: return 21;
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
    if (c == vk::A && m.ctrl && !m.alt && !m.shift) return kHostKeyAchievements;
    if (c == vk::F && m.ctrl && !m.alt && !m.shift) return kHostKeyFastForward;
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
    // Pressed in the app's own window: its repeats are the app's even if a game comes to the front
    // while it is held down (Esc giving the keys back to a game beside the achievements panel), so
    // they reach neither the game nor the app as a new press; its release passes as it is.
    const unsigned app_bit = 1u << (24 + index);
    if (held & app_bit) {
        if (!e.down) {
            held &= ~app_bit;
            return HostKeyRoute::Pass;
        }
        return e.game_in_front ? HostKeyRoute::Take : HostKeyRoute::Pass;
    }
    if (e.down && e.host_in_front && !e.ctrl && !e.alt && !e.win && !(held & bit)) {
        held |= app_bit;
        return HostKeyRoute::Pass;
    }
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

bool HostHeldKeys::has(int c) const { return c > 0 && c < 256 && (bits[(size_t)c / 64] >> (c % 64) & 1); }

bool take_host_held_key(int c, bool down, bool os_down, bool host_in_front, bool game_in_front, HostHeldKeys& held) {
    if (c <= 0 || c >= 256) return false;
    switch (c) {
    case 0x10: case 0x11: case 0x12: case 0x5B: case 0x5C: // Shift, Ctrl, Alt, the Win keys
    case 0xA0: case 0xA1: case 0xA2: case 0xA3: case 0xA4: case 0xA5: return false;
    default: break;
    }
    const size_t w = (size_t)c / 64;
    const uint64_t bit = 1ull << (c % 64);
    const bool was_down = (held.down[w] & bit) && os_down;
    if (down) held.down[w] |= bit;
    else held.down[w] &= ~bit;
    uint64_t& word = held.bits[w];
    if (word & bit) {
        if (!down) {
            word &= ~bit;
            return false;
        }
        if (was_down) return game_in_front; // a repeat while it is held
        word &= ~bit;                       // its release was missed: a new press
    }
    if (down && !was_down && host_in_front && !game_in_front) word |= bit; // pressed over the app (not held into it)
    return false;
}

void set_key_bit(KeyBits& bits, int c) {
    if (c > 0 && c < 256) bits[(size_t)c / 64] |= 1ull << (c % 64);
}

bool key_bit(const KeyBits& bits, int c) { return c > 0 && c < 256 && (bits[(size_t)c / 64] >> (c % 64) & 1); }

int dinput_key(int vk) {
    // Set 1 scan codes, +0x80 for the extended keys (DirectInput's DIK_ codes).
    static constexpr unsigned char letters[26] = {0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32,
                                                  0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C};
    static constexpr unsigned char numpad[10] = {0x52, 0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47, 0x48, 0x49};
    if (vk >= 'A' && vk <= 'Z') return letters[vk - 'A'];
    if (vk >= '1' && vk <= '9') return 0x02 + (vk - '1');
    if (vk == '0') return 0x0B;
    if (vk >= 0x60 && vk <= 0x69) return numpad[vk - 0x60];
    if (vk >= 0x70 && vk <= 0x79) return 0x3B + (vk - 0x70); // F1-F10
    switch (vk) {
    case 0x7A: return 0x57; // F11
    case 0x7B: return 0x58; // F12
    case 0x08: return 0x0E;
    case 0x09: return 0x0F;
    case 0x0D: return 0x1C;
    case 0x10: case 0xA0: return 0x2A; // Shift, left Shift
    case 0xA1: return 0x36;
    case 0x11: case 0xA2: return 0x1D; // Ctrl, left Ctrl
    case 0xA3: return 0x9D;
    case 0x20: return 0x39;
    case 0x21: return 0xC9;
    case 0x22: return 0xD1;
    case 0x23: return 0xCF;
    case 0x24: return 0xC7;
    case 0x25: return 0xCB;
    case 0x26: return 0xC8;
    case 0x27: return 0xCD;
    case 0x28: return 0xD0;
    case 0x2D: return 0xD2;
    case 0x2E: return 0xD3;
    case 0x5D: return kDikApps;
    case 0x6A: return 0x37;
    case 0x6B: return 0x4E;
    case 0x6D: return 0x4A;
    case 0x6E: return 0x53;
    case 0x6F: return 0xB5;
    case 0xBA: return 0x27;
    case 0xBB: return 0x0D;
    case 0xBC: return 0x33;
    case 0xBD: return 0x0C;
    case 0xBE: return 0x34;
    case 0xBF: return 0x35;
    case 0xC0: return 0x29;
    case 0xDB: return 0x1A;
    case 0xDC: return 0x2B;
    case 0xDD: return 0x1B;
    case 0xDE: return 0x28;
    default: return -1;
    }
}

void set_pad_key(KeyBits& bits, int vk) {
    if (vk == 0x10) set_key_bit(bits, 0x36); // the generic Shift and Ctrl: the right keys as well
    if (vk == 0x11) set_key_bit(bits, 0x9D);
    set_key_bit(bits, dinput_key(vk));
}

int dinput_key_of_scan(unsigned scan, bool extended) { return (int)(scan & 0x7F) | (extended ? 0x80 : 0); }

bool take_gc_window_key(int c, bool down, bool shift, GcFront front, const KeyBits& tv_keys, const KeyBits& gba_keys, bool& f10_held) {
    // Any F10 release ends a held Shift+F10, whichever window is in front; only the Game Boy
    // Advance's own is taken.
    if (!down && c == kDikF10) {
        const bool held = f10_held;
        f10_held = false;
        if (held && front == GcFront::Gba) return true;
    }
    if (front == GcFront::None) return false;
    if (front == GcFront::Gba) {
        if (c == kDikApps) return true;
        if (c == kDikF10 && down && (shift || f10_held)) {
            f10_held = true;
            return true;
        }
    }
    if (!down) return false;
    if (front == GcFront::Tv) return key_bit(gba_keys, c) && !key_bit(tv_keys, c);
    return key_bit(tv_keys, c) && !key_bit(gba_keys, c);
}

bool game_sees_key(int vk, bool os_down, const HostHeldKeys& held) { return os_down && !held.has(vk); }

HookKeyResult hook_key(const HookKeyEvent& e, HookKeyState& s) {
    HookKeyResult r;
    if (!e.any_game_window) s.host_held.clear();
    if (!e.injected && take_host_held_key(e.vk, e.down, e.os_down, e.host_in_front, e.game_in_front, s.host_held)) {
        r.take = true;
        return r;
    }
    if (e.gc_running && !e.injected &&
        take_gc_window_key(e.gc_code, e.down, e.shift, e.gc_front, e.gc_tv_keys, e.gc_gba_keys, s.gc_f10_held)) {
        r.take = true;
        if (e.down) r.gc = e.gc_code == kDikApps || e.gc_code == kDikF10 ? HookGcTake::Menu : HookGcTake::Pad;
        return r;
    }
    if (!e.any_game_window) {
        s.held = 0;
        return r;
    }
    if (!host_watches_key(e.vk)) return r;
    HostKeyEvent k;
    k.vk = e.vk;
    k.down = e.down;
    k.ctrl = e.ctrl, k.alt = e.alt, k.win = e.win, k.shift = e.shift;
    k.game_in_front = e.game_in_front;
    k.host_in_front = e.host_in_front;
    const HostKeyRoute route = route_host_key(k, s.held, r.pressed);
    r.close = route == HostKeyRoute::Close;
    r.take = route != HostKeyRoute::Pass;
    return r;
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
