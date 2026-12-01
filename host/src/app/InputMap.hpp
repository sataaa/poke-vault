// Maps physical input to a game's pad state. Keyboard keys are Windows
// virtual-key codes; controller buttons are the button codes of the chosen
// controller (XInput bit index, or a generic gamepad's button index).
//
// F1-F4 and Esc belong to the host: they can never be bound and never reach a game.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace pv::app {

enum class GbButton : int { A = 0, B, Select, Start, Right, Left, Up, Down, Count };
constexpr int kGbButtonCount = (int)GbButton::Count;

uint32_t gb_button_bit(GbButton b);
const char* gb_button_id(GbButton b); // "a", "b", "select", ... (config keys)

constexpr int kNoBinding = -1;

// Virtual-key codes used here (Windows values).
namespace vk {
constexpr int Backspace = 0x08, Enter = 0x0D, Escape = 0x1B, Left = 0x25, Up = 0x26, Right = 0x27, Down = 0x28;
constexpr int F1 = 0x70, F2 = 0x71, F3 = 0x72, F4 = 0x73;
} // namespace vk

// XInput button codes (bit index of XINPUT_GAMEPAD.wButtons).
namespace xi {
constexpr int DpadUp = 0, DpadDown = 1, DpadLeft = 2, DpadRight = 3, Start = 4, Back = 5, LThumb = 6, RThumb = 7,
              LShoulder = 8, RShoulder = 9, A = 12, B = 13, X = 14, Y = 15;
} // namespace xi

bool is_reserved_key(int vk_code);

enum class ControllerKind { XInput, Generic };

struct Bindings {
    std::array<int, kGbButtonCount> key{};
    std::array<int, kGbButtonCount> xinput{};
    std::array<int, kGbButtonCount> generic{};

    const std::array<int, kGbButtonCount>& pad(ControllerKind k) const {
        return k == ControllerKind::XInput ? xinput : generic;
    }
    std::array<int, kGbButtonCount>& pad(ControllerKind k) { return k == ControllerKind::XInput ? xinput : generic; }
};

Bindings default_bindings();

enum class BindResult { Ok, Reserved, Duplicate, Invalid };

// Binds `code` to `button`. Rejected: reserved keys, codes out of range, and a
// code already bound to another button (bindings are one-to-one).
BindResult try_bind_key(Bindings& b, GbButton button, int vk_code);
BindResult try_bind_pad(Bindings& b, ControllerKind kind, GbButton button, int code);

// Drops anything a hand-edited config could smuggle in: reserved keys, out of
// range codes and duplicates (the first binding wins).
void sanitize(Bindings& b);

// Pad mask from the keys currently held. Reserved keys are ignored even if
// somehow bound.
uint32_t keyboard_mask(const Bindings& b, const std::vector<int>& held_vk);
// Pad mask from the controller buttons currently held.
uint32_t pad_mask(const Bindings& b, ControllerKind kind, const std::vector<int>& held_codes);
// Direction bits from a stick or hat (x right-positive, y down-positive, -1..1).
uint32_t direction_mask(double x, double y, double deadzone = 0.5);

// Technical names for logs and for keys shown as glyphs ("X", "F5", "←", "LB").
// Names that are words (Enter, Menu, ...) are translated by the UI's string table.
std::string key_name(int vk_code);
std::string pad_button_name(ControllerKind kind, int code);

} // namespace pv::app
