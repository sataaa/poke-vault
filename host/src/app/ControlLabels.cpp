#include "ControlLabels.hpp"

#include <algorithm>
#include <cmath>
#include <map>

#include "DolphinSession.hpp"
#include "RetroArchConfig.hpp"

namespace pv::app {

namespace {

int key_of(const std::array<int, kGbButtonCount>& keys, GbButton b) { return keys[(size_t)b] > 0 ? keys[(size_t)b] : 0; }

ControlCap one(Control c, int vk, PadPart pad) { return {c, {vk}, pad}; }

// Dolphin's XInput control as a part of the controller.
PadPart dolphin_part(const std::string& pad) {
    if (pad.empty()) return PadPart::None;
    if (pad == "Button A") return PadPart::A;
    if (pad == "Button B") return PadPart::B;
    if (pad == "Button X") return PadPart::X;
    if (pad == "Button Y") return PadPart::Y;
    if (pad == "Shoulder L") return PadPart::LB;
    if (pad == "Shoulder R") return PadPart::RB;
    if (pad == "Trigger L") return PadPart::LT;
    if (pad == "Trigger R") return PadPart::RT;
    if (pad == "Start") return PadPart::Menu;
    if (pad == "Back") return PadPart::View;
    if (pad.rfind("Pad ", 0) == 0) return PadPart::Dpad;
    if (pad.rfind("Left ", 0) == 0) return PadPart::LStick;
    if (pad.rfind("Right ", 0) == 0) return PadPart::RStick;
    return PadPart::None;
}

std::vector<ControlCap> gamecube(const std::array<int, kGbButtonCount>& keys) {
    dolphin::SessionConfig c;
    c.keys = keys;
    std::map<std::string, dolphin::PadBinding> by;
    for (const auto& b : dolphin::gc_pad_bindings(c)) by[b.control] = b;
    auto single = [&](Control ctl, const char* name) { return ControlCap{ctl, {by[name].vk}, dolphin_part(by[name].pad)}; };
    auto four = [&](Control ctl, const std::string& group) {
        return ControlCap{ctl,
                          {by[group + "/Up"].vk, by[group + "/Left"].vk, by[group + "/Down"].vk, by[group + "/Right"].vk},
                          dolphin_part(by[group + "/Up"].pad)};
    };
    return {
        single(Control::A, "Buttons/A"),     single(Control::B, "Buttons/B"),     single(Control::X, "Buttons/X"),
        single(Control::Y, "Buttons/Y"),     single(Control::Z, "Buttons/Z"),     single(Control::Start, "Buttons/Start"),
        single(Control::L, "Triggers/L"),    single(Control::R, "Triggers/R"),    four(Control::Stick, "Main Stick"),
        four(Control::CStick, "C-Stick"),    four(Control::Dpad, "D-Pad"),
    };
}

std::vector<ControlCap> gamecube_gba(const std::array<int, kGbButtonCount>& keys) {
    dolphin::SessionConfig c;
    c.keys = keys;
    std::map<std::string, int> by;
    for (const auto& b : dolphin::gba_pad_bindings(c)) by[b.control] = b.vk;
    return {
        one(Control::A, by["Buttons/A"], PadPart::None),
        one(Control::B, by["Buttons/B"], PadPart::None),
        one(Control::L, by["Buttons/L"], PadPart::None),
        one(Control::R, by["Buttons/R"], PadPart::None),
        one(Control::Start, by["Buttons/START"], PadPart::None),
        one(Control::Select, by["Buttons/SELECT"], PadPart::None),
        ControlCap{Control::Dpad, {by["D-Pad/Up"], by["D-Pad/Left"], by["D-Pad/Down"], by["D-Pad/Right"]}, PadPart::None},
    };
}

} // namespace

std::vector<ControlCap> control_caps(ControlSet set, const std::array<int, kGbButtonCount>& keys) {
    auto k = [&](GbButton b) { return key_of(keys, b); };
    switch (set) {
    case ControlSet::GameBoy:
    case ControlSet::GameBoyAdvance: {
        // The game runtime's controller profile: the RetroPad's A is the right face button (XInput
        // B), its B the bottom one (XInput A), as the buttons sit on the handheld.
        std::vector<ControlCap> out{
            one(Control::A, k(GbButton::A), PadPart::B),
            one(Control::B, k(GbButton::B), PadPart::A),
            one(Control::Start, k(GbButton::Start), PadPart::Menu),
            one(Control::Select, k(GbButton::Select), PadPart::View),
            one(Control::Up, k(GbButton::Up), PadPart::Dpad),
            one(Control::Down, k(GbButton::Down), PadPart::Dpad),
            one(Control::Left, k(GbButton::Left), PadPart::Dpad),
            one(Control::Right, k(GbButton::Right), PadPart::Dpad),
        };
        if (set == ControlSet::GameBoyAdvance) {
            const auto [l, r] = gba_shoulder_keys(keys);
            out.push_back(one(Control::L, l, PadPart::LB));
            out.push_back(one(Control::R, r, PadPart::RB));
        }
        return out;
    }
    case ControlSet::PokemonMini: {
        // PokeMini on the RetroPad: A and B as on a Game Boy, C its R, the shake its L, the power
        // button its Select (the keys of the Game Boy Advance's shoulders for C and the shake).
        const auto [l, r] = gba_shoulder_keys(keys);
        return {
            one(Control::A, k(GbButton::A), PadPart::B),
            one(Control::B, k(GbButton::B), PadPart::A),
            one(Control::C, r, PadPart::RB),
            one(Control::Shake, l, PadPart::LB),
            one(Control::Power, k(GbButton::Select), PadPart::View),
            one(Control::Up, k(GbButton::Up), PadPart::Dpad),
            one(Control::Down, k(GbButton::Down), PadPart::Dpad),
            one(Control::Left, k(GbButton::Left), PadPart::Dpad),
            one(Control::Right, k(GbButton::Right), PadPart::Dpad),
        };
    }
    case ControlSet::N64: {
        // Mupen64Plus-Next on the RetroPad: A the bottom face button, B the left one, Z the left
        // trigger, the C buttons the right stick.
        auto fixed = [&](int vk) { return n64_fixed_key(keys, vk); };
        return {
            one(Control::A, k(GbButton::A), PadPart::A),
            one(Control::B, k(GbButton::B), PadPart::X),
            one(Control::Z, k(GbButton::Select), PadPart::LT),
            one(Control::Start, k(GbButton::Start), PadPart::Menu),
            one(Control::L, fixed('Q'), PadPart::LB),
            one(Control::R, fixed('E'), PadPart::RB),
            ControlCap{Control::Dpad, {k(GbButton::Up), k(GbButton::Left), k(GbButton::Down), k(GbButton::Right)}, PadPart::Dpad},
            ControlCap{Control::Stick, {fixed('W'), fixed('A'), fixed('S'), fixed('D')}, PadPart::LStick},
            one(Control::CUp, fixed('I'), PadPart::RStick),
            one(Control::CDown, fixed('K'), PadPart::RStick),
            one(Control::CLeft, fixed('J'), PadPart::RStick),
            one(Control::CRight, fixed('L'), PadPart::RStick),
        };
    }
    case ControlSet::GameCube: return gamecube(keys);
    case ControlSet::GameCubeGba: return gamecube_gba(keys);
    }
    return {};
}

const char* pad_part_name(PadPart p) {
    switch (p) {
    case PadPart::A: return "A";
    case PadPart::B: return "B";
    case PadPart::X: return "X";
    case PadPart::Y: return "Y";
    case PadPart::LB: return "LB";
    case PadPart::RB: return "RB";
    case PadPart::LT: return "LT";
    case PadPart::RT: return "RT";
    case PadPart::Menu: return "Menu";
    case PadPart::View: return "View";
    case PadPart::Dpad: return "D-pad";
    case PadPart::LStick: return "L stick";
    case PadPart::RStick: return "R stick";
    default: return "";
    }
}

const char* control_name(Control c) {
    static const char* names[] = {"A", "B", "X", "Y", "Z", "L", "R", "Start", "Select", "Up", "Down", "Left", "Right",
                                  "D-pad", "Stick", "C-stick", "C-up", "C-down", "C-left", "C-right", "C",
                                  "Shake", "Power"};
    const int i = (int)c;
    return i >= 0 && i < (int)(sizeof names / sizeof names[0]) ? names[i] : "?";
}

std::string cap_text(const ControlCap& c, bool controller) {
    if (controller && c.pad != PadPart::None) return pad_part_name(c.pad);
    bool any = false;
    std::string out;
    for (int vk : c.keys) {
        if (!out.empty()) out += " ";
        out += vk > 0 ? key_name(vk) : "—";
        any = any || vk > 0;
    }
    return any ? out : "—";
}

std::string cap_label_text(const ControlCap& c, bool controller, const CapWords& w, const std::function<std::string(int)>& other_key) {
    auto num = [&](const std::string& digits) {
        std::string s = w.num;
        const size_t at = s.find("{}");
        return at == std::string::npos ? s + digits : s.replace(at, 2, digits);
    };
    if (controller && c.pad != PadPart::None) {
        switch (c.pad) {
        case PadPart::Dpad: return w.dpad;
        case PadPart::LStick: return w.left_stick;
        case PadPart::RStick: return w.right_stick;
        case PadPart::Menu: return w.menu;
        case PadPart::View: return w.view;
        case PadPart::LT: return w.left_trigger;
        case PadPart::RT: return w.right_trigger;
        default: return pad_part_name(c.pad);
        }
    }
    auto is_num = [](int vk) { return vk >= 0x60 && vk <= 0x69; };
    if (c.keys.size() > 1 && std::all_of(c.keys.begin(), c.keys.end(), is_num)) {
        std::string digits;
        for (int vk : c.keys) digits += " " + std::to_string(vk - 0x60);
        return num(digits);
    }
    std::string out;
    for (int vk : c.keys) {
        if (!out.empty()) out += " ";
        if (vk <= 0) out += "—";
        else if (vk == 0x08) out += w.backspace;
        else if (vk == 0x0D) out += w.enter;
        else if (vk == 0x20) out += w.space;
        else if (is_num(vk)) out += num(std::to_string(vk - 0x60));
        else out += other_key ? other_key(vk) : key_name(vk);
    }
    return out.empty() ? "—" : out;
}

bool pad_reading_active(const PadReading& r, double dz) {
    return r.button || r.hat || std::abs(r.left_x) > dz || std::abs(r.left_y) > dz || std::abs(r.right_x) > dz ||
           std::abs(r.right_y) > dz || r.left_trigger > 0.5 || r.right_trigger > 0.5;
}

bool pad_pressed_now(std::vector<std::pair<int, bool>>& held, const std::vector<std::pair<int, bool>>& now) {
    bool pressed = false;
    for (const auto& [key, active] : now) {
        const auto was = std::find_if(held.begin(), held.end(), [&](const auto& h) { return h.first == key; });
        if (was != held.end() && active && !was->second) pressed = true;
    }
    held = now;
    return pressed;
}

bool caps_fit(const std::vector<CapBox>& caps, const CapBox& area, const std::vector<CapBox>& keep_off) {
    auto meet = [](const CapBox& a, const CapBox& b) {
        return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
    };
    for (size_t i = 0; i < caps.size(); i++) {
        const CapBox& c = caps[i];
        if (c.x < area.x || c.y < area.y || c.x + c.w > area.x + area.w || c.y + c.h > area.y + area.h) return false;
        for (const CapBox& k : keep_off)
            if (meet(c, k)) return false;
        for (size_t j = i + 1; j < caps.size(); j++)
            if (meet(c, caps[j])) return false;
    }
    return true;
}

} // namespace pv::app
