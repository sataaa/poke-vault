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

#include "../platform/PadBits.hpp"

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
constexpr int Shift = 0x10, LeftShift = 0xA0;
constexpr int Tab = 0x09, F11 = 0x7A, M = 0x4D, Space = 0x20, A = 0x41, F = 0x46;
} // namespace vk

// XInput button codes (bit index of XINPUT_GAMEPAD.wButtons).
namespace xi {
constexpr int DpadUp = 0, DpadDown = 1, DpadLeft = 2, DpadRight = 3, Start = 4, Back = 5, LThumb = 6, RThumb = 7,
              LShoulder = 8, RShoulder = 9, A = 12, B = 13, X = 14, Y = 15;
} // namespace xi

// Keys no Game Boy button can be bound to: F1-F4 and Esc (focus, the host menu) and F11 (fullscreen).
bool is_reserved_key(int vk_code);

// --- the host's keys while a game window is in front
//
// A game window in front gets the keyboard from Windows, so the host watches the keys.
// F1-F4 and Esc pressed there never reach the game: the host takes them. With Ctrl, Alt or
// Win held they stay Windows' (Ctrl+Esc, Alt+Esc...), but Alt+F4 closes the app, as it does
// over the app's own window. A key taken on its press is taken on its release too.

constexpr int kHostKeyEsc = 4; // bit of Esc; F1-F4 are bits 0-3
// Shortcuts the host also takes from a game window in front (pressed bits only):
constexpr int kHostKeyNextGame = 5;   // Ctrl+Tab: focus the next running game
constexpr int kHostKeyPrevGame = 6;   // Ctrl+Shift+Tab: the previous one
constexpr int kHostKeyFullscreen = 7; // F11 or Alt+Enter
constexpr int kHostKeyMute = 8;       // Ctrl+M: the UI sounds on or off
constexpr int kHostKeyAchievements = 9; // Ctrl+A: the achievements panel opens or closes
constexpr int kHostKeyFastForward = 10; // Ctrl+F: the focused game's fast-forward on or off
int host_key_bit(int vk_code); // -1 for keys that are not the host's
// The keys the host watches while a game window is in front (F1-F4, Esc, and the keys of its shortcuts).
bool host_watches_key(int vk_code);

// Modifier keys held with a press.
struct KeyMods {
    bool ctrl = false, alt = false, shift = false, win = false;
};
// The shortcut (kHostKeyNextGame...kHostKeyMute) a press makes, -1: none. The one rule for a
// press over the app's own window and one taken from a game window: Ctrl+Tab, Ctrl+Shift+Tab,
// F11 alone, Alt+Enter, Ctrl+M, Ctrl+A, Ctrl+F.
int host_shortcut(int vk_code, const KeyMods& m);
// Whether a press of Enter, Space or Tab means itself in the host UI (Enter confirms, Tab moves):
// not with Ctrl, Alt or Win (Alt+Enter is fullscreen, Ctrl+Tab the next game). Shift+Tab moves
// back. Other keys: always.
bool plain_key(int vk_code, const KeyMods& m);

enum class HostKeyRoute { Pass, Take, Close };
struct HostKeyEvent {
    int vk = 0;
    bool down = false;
    bool ctrl = false, alt = false, win = false, shift = false;
    bool game_in_front = false; // a game window has the keyboard (false too when no game window exists)
    bool host_in_front = false; // the app's own window has it
};
// `held`: the keys taken and not released yet. `pressed` gets the bit of a key the host takes
// on its press (the app acts on it on its next frame). A shortcut's key held from a press whose
// release was missed does not take the next plain press of that key.
HostKeyRoute route_host_key(const HostKeyEvent& e, unsigned& held, unsigned& pressed);

// A key pressed over the app's own window (Enter answering a dialog, Space, an arrow) stays the
// app's until it is released, whatever comes to the front meanwhile: with a game window in front
// its repeats are taken, so the game never sees it held, and the buttons it works do not light.
// Its release passes as it is. Whether an event is a repeat is told by what the hook itself saw
// (`down`: every press it saw, each cleared by the release it saw) and by `os_down` (Windows' state
// of the key before this event): both must say held. A release the hook swallowed elsewhere leaves
// Windows thinking the key is down, and a release the hook missed leaves its own bit set; neither
// makes the next press a repeat. Shift, Ctrl, Alt and Win are left alone (Windows' own shortcuts use
// them). By virtual-key code; true: take this event.
struct HostHeldKeys {
    std::array<uint64_t, 4> bits{}; // pressed over the app, not yet released
    std::array<uint64_t, 4> down{}; // every key the hook saw pressed and not yet released
    bool has(int vk_code) const;
    void clear() { bits = {}, down = {}; }
};
bool take_host_held_key(int vk_code, bool down, bool os_down, bool host_in_front, bool game_in_front, HostHeldKeys& held);

// --- a GameCube game's two windows (Dolphin's TV and its Game Boy Advance)
//
// Dolphin reads the keyboard for every pad while any of its windows is in front, so the host's
// keyboard hook keeps each pad's keys from the other window: a press of a Game Boy Advance key with
// the TV in front, or of a GameCube pad key with the Game Boy Advance in front, is taken. Releases
// always go on (a key pressed before the focus moved must not stay down). Shift+F10 and the Menu
// key would open the Game Boy Advance window's menu (Load ROM, Reset, Save State...): with that
// window in front they are taken, press and release. Every other key goes on.
//
// Keys are matched as Dolphin reads them, by DirectInput key code (the scan code, +0x80 for an
// extended key), not by virtual-key code: a number pad key with Num Lock off reports VK_UP and
// the like but is still Dolphin's NUMPAD8, never the arrow key.
enum class GcFront { None, Tv, Gba };
using KeyBits = std::array<uint64_t, 4>; // one bit per DirectInput key code 0-255
void set_key_bit(KeyBits& bits, int code);
bool key_bit(const KeyBits& bits, int code);
// The DirectInput key code of a virtual-key code, as Dolphin names it (key_name); -1 for none.
// The generic Shift and Ctrl codes count as the left keys.
int dinput_key(int vk_code);
// A pad's key into `bits`: its DirectInput code; the generic Shift or Ctrl both left and right.
void set_pad_key(KeyBits& bits, int vk_code);
// The DirectInput key code of a key event (the low-level hook's scan code and extended flag).
int dinput_key_of_scan(unsigned scan_code, bool extended);
constexpr int kDikApps = 0xDD, kDikF10 = 0x44;
// `f10_held`: a Shift+F10 press was taken and its F10 not released yet (cleared by any F10 release).
bool take_gc_window_key(int code, bool down, bool shift, GcFront front, const KeyBits& tv_keys, const KeyBits& gba_keys,
                        bool& f10_held);

// Whether a running game counts a key as held (its drawn button lights): Windows has it down and it
// is not still held from a press over the app's own window (take_host_held_key).
bool game_sees_key(int vk_code, bool os_down, const HostHeldKeys& held);

// --- the keyboard hook: one key event, every rule above in their order
//
// 1. With no game window nothing stays held from the app (only this event counts).
// 2. A key held from a press over the app (take_host_held_key) sees every event first, even those
//    a later rule swallows; injected keys (the host's own) skip it and rule 3.
// 3. A running GameCube game: each pad's keys kept from its other window (take_gc_window_key).
// 4. With no game window every key goes on, and no host key stays held for a later one.
// 5. Otherwise F1-F4, Esc and the host's shortcuts (route_host_key).
// No allocation and no logging: it runs on the hook's own thread.
struct HookKeyEvent {
    int vk = 0;               // virtual-key code
    bool down = false;        // a press (or a repeat); false: a release
    bool injected = false;    // sent by a program (the host's own keys), not typed
    bool os_down = false;     // Windows had the key down before this event
    bool ctrl = false, alt = false, win = false, shift = false;
    bool host_in_front = false; // the app's own window has the keyboard
    bool game_in_front = false; // a game window has it
    bool any_game_window = false; // some game window exists
    bool gc_running = false;  // a GameCube game's TV window exists
    int gc_code = -1;         // the key's DirectInput code (dinput_key_of_scan)
    GcFront gc_front = GcFront::None;
    KeyBits gc_tv_keys{}, gc_gba_keys{};
};
// What the hook keeps between events (only its own thread touches it).
struct HookKeyState {
    unsigned held = 0;        // route_host_key's keys taken and not released
    HostHeldKeys host_held;   // take_host_held_key's keys
    bool gc_f10_held = false; // take_gc_window_key's Shift+F10
};
enum class HookGcTake { None, Menu, Pad }; // a GameCube window's key taken on its press: a menu key or a pad's
struct HookKeyResult {
    bool take = false;        // swallow the event
    unsigned pressed = 0;     // host key bits pressed (route_host_key)
    bool close = false;       // Alt+F4 over a game window: close the app
    HookGcTake gc = HookGcTake::None;
};
HookKeyResult hook_key(const HookKeyEvent& e, HookKeyState& s);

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

// Pad mask from the controller buttons currently held.
uint32_t pad_mask(const Bindings& b, ControllerKind kind, const std::vector<int>& held_codes);
// Direction bits from a stick or hat (x right-positive, y down-positive, -1..1).
uint32_t direction_mask(double x, double y, double deadzone = 0.5);

// A controller as it is right now. Sticks: -1..1, right and down positive.
struct ControllerState {
    std::vector<int> held; // button codes
    double left_x = 0, left_y = 0;
    double right_x = 0, right_y = 0;
    double left_trigger = 0, right_trigger = 0; // 0..1
    uint32_t hat = 0;      // Game Boy direction bits
};

// Technical names for logs and for keys shown as glyphs ("X", "F5", "←", "LB").
// Names that are words (Enter, Menu, ...) are translated by the UI's string table.
std::string key_name(int vk_code);
std::string pad_button_name(ControllerKind kind, int code);

} // namespace pv::app
