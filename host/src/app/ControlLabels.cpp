#include "ControlLabels.hpp"

#include <algorithm>
#include <cmath>
#include <map>

#include "DolphinSession.hpp"
#include "PageLayout.hpp"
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

ControlSet handheld_controls(ScreenShape shape) {
    switch (shape) {
    case ScreenShape::GameBoyAdvance: return ControlSet::GameBoyAdvance;
    case ScreenShape::PokemonMini: return ControlSet::PokemonMini;
    case ScreenShape::DsStacked:
    case ScreenShape::DsSide: return ControlSet::NintendoDs;
    default: return ControlSet::GameBoy;
    }
}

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
    case ControlSet::NintendoDs: {
        // melonDS DS on the RetroPad, as the game runtime's profile reads it: A the right face button,
        // B the bottom one, X the top one, Y the left one, L and R the shoulders; X, Y, L and R on
        // the keys ds_extra_keys gives them. The right stick moves the touch cursor and the right
        // trigger touches (the stick's press opens the game's menu); the mouse has no key cap.
        const std::array<int, 4> extra = ds_extra_keys(keys);
        return {
            one(Control::A, k(GbButton::A), PadPart::B),
            one(Control::B, k(GbButton::B), PadPart::A),
            one(Control::X, extra[0], PadPart::Y),
            one(Control::Y, extra[1], PadPart::X),
            one(Control::L, extra[2], PadPart::LB),
            one(Control::R, extra[3], PadPart::RB),
            one(Control::Start, k(GbButton::Start), PadPart::Menu),
            one(Control::Select, k(GbButton::Select), PadPart::View),
            one(Control::Up, k(GbButton::Up), PadPart::Dpad),
            one(Control::Down, k(GbButton::Down), PadPart::Dpad),
            one(Control::Left, k(GbButton::Left), PadPart::Dpad),
            one(Control::Right, k(GbButton::Right), PadPart::Dpad),
            one(Control::Cursor, 0, PadPart::RStick),
            one(Control::Touch, 0, PadPart::RT),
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

void bind_pad_caps(std::vector<ControlCap>& caps, const std::array<int, kGbButtonCount>& xinput) {
    auto part = [](int code) {
        switch (code) {
        case xi::A: return PadPart::A;
        case xi::B: return PadPart::B;
        case xi::X: return PadPart::X;
        case xi::Y: return PadPart::Y;
        case xi::LShoulder: return PadPart::LB;
        case xi::RShoulder: return PadPart::RB;
        case xi::Start: return PadPart::Menu;
        case xi::Back: return PadPart::View;
        case xi::LThumb: return PadPart::L3;
        case xi::RThumb: return PadPart::R3;
        case xi::DpadUp: case xi::DpadDown: case xi::DpadLeft: case xi::DpadRight: return PadPart::Dpad;
        default: return PadPart::None; // no button: the cap keeps its key
        }
    };
    auto taken = [&](int code) { return std::find(xinput.begin(), xinput.end(), code) != xinput.end(); };
    for (ControlCap& c : caps) {
        switch (c.control) {
        case Control::A: c.pad = part(xinput[(size_t)GbButton::A]); break;
        case Control::B: c.pad = part(xinput[(size_t)GbButton::B]); break;
        case Control::Start: c.pad = part(xinput[(size_t)GbButton::Start]); break;
        case Control::Select: case Control::Power: c.pad = part(xinput[(size_t)GbButton::Select]); break;
        case Control::L: case Control::Shake: c.pad = taken(xi::LShoulder) ? PadPart::None : PadPart::LB; break;
        case Control::R: case Control::C: c.pad = taken(xi::RShoulder) ? PadPart::None : PadPart::RB; break;
        case Control::Dpad: c.pad = PadPart::Dpad; break;
        default: break; // the directions: the D-pad and the left stick
        }
    }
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
    case PadPart::L3: return "L3";
    case PadPart::R3: return "R3";
    default: return "";
    }
}

const char* control_name(Control c) {
    static const char* names[] = {"A", "B", "X", "Y", "Z", "L", "R", "Start", "Select", "Up", "Down", "Left", "Right",
                                  "D-pad", "Stick", "C-stick", "C-up", "C-down", "C-left", "C-right", "C",
                                  "Shake", "Power", "Cursor", "Touch", "Fast-forward", "Next game"};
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

namespace {

bool arrow_keys(const std::vector<int>& keys) {
    return keys == std::vector<int>{0x26, 0x25, 0x28, 0x27}; // up, left, down, right
}

LegendPair pair_of(const ControlCap& c, const std::string& button, GlyphTone tone, bool word, bool controller, const LegendWords& w,
                   const std::function<std::string(int)>& other_key) {
    LegendPair p;
    p.control = c.control;
    p.button = button;
    p.tone = tone;
    p.word = word;
    p.key = !(controller && c.pad != PadPart::None) && arrow_keys(c.keys) ? w.arrows : cap_label_text(c, controller, w.caps, other_key);
    return p;
}

// Four caps of `caps` (up, left, down, right) as one control.
ControlCap four_of(const std::vector<ControlCap>& caps, Control as, std::initializer_list<Control> parts) {
    ControlCap d{as, {}, PadPart::None};
    for (Control c : parts)
        for (const ControlCap& k : caps)
            if (k.control == c) {
                d.keys.push_back(k.keys.empty() ? 0 : k.keys[0]);
                if (d.pad == PadPart::None) d.pad = k.pad;
            }
    return d;
}

} // namespace

std::vector<LegendPair> legend_pairs(ControlSet set, const std::vector<ControlCap>& caps, bool controller, const LegendWords& w,
                                     const std::function<std::string(int)>& other_key) {
    using G = GlyphTone;
    struct Want {
        Control c;
        std::string name;
        G tone;
        bool word;
    };
    std::vector<Want> order;
    switch (set) {
    case ControlSet::GameBoy:
        order = {{Control::A, "A", G::Face, false}, {Control::B, "B", G::Face, false}, {Control::Start, w.start, G::Pill, true},
                 {Control::Select, w.select, G::Pill, true}, {Control::Dpad, w.dpad, G::Dpad, false}};
        break;
    case ControlSet::GameBoyAdvance:
    case ControlSet::GameCubeGba:
        order = {{Control::A, "A", G::Face, false},           {Control::B, "B", G::Face, false},
                 {Control::L, "L", G::Dpad, false},           {Control::R, "R", G::Dpad, false},
                 {Control::Start, w.start, G::Pill, true},    {Control::Select, w.select, G::Pill, true},
                 {Control::Dpad, w.dpad, G::Dpad, false}};
        break;
    case ControlSet::PokemonMini:
        order = {{Control::A, "A", G::Face, false},        {Control::B, "B", G::Face, false},
                 {Control::C, w.c, G::Face, false},        {Control::Dpad, w.dpad, G::Dpad, false},
                 {Control::Power, w.power, G::Pill, true}, {Control::Shake, w.shake, G::Grey, true}};
        break;
    case ControlSet::N64:
        order = {{Control::A, "A", G::Blue, false},          {Control::B, "B", G::Green, false},
                 {Control::Z, "Z", G::Dark, false},          {Control::Start, w.start, G::Red, true},
                 {Control::L, "L", G::Dark, false},          {Control::R, "R", G::Dark, false},
                 {Control::Stick, w.stick, G::Grey, true},   {Control::CUp, w.c, G::Yellow, false},
                 {Control::Dpad, w.dpad, G::Dark, false}};
        break;
    case ControlSet::GameCube:
        order = {{Control::A, "A", G::Green, false},        {Control::B, "B", G::Red, false},
                 {Control::X, "X", G::Grey, false},         {Control::Y, "Y", G::Grey, false},
                 {Control::Z, "Z", G::Purple, false},       {Control::Start, w.start, G::Dark, true},
                 {Control::L, "L", G::Dark, false},         {Control::R, "R", G::Dark, false},
                 {Control::Stick, w.stick, G::Grey, true},  {Control::CStick, w.c, G::Yellow, false},
                 {Control::Dpad, w.dpad, G::Dark, false}};
        break;
    case ControlSet::NintendoDs:
        // Touch is the mouse on the bottom screen, or a controller's right stick moving the cursor
        // and its right trigger touching: one pair, the cursor in its key.
        order = {{Control::A, "A", G::Face, false},           {Control::B, "B", G::Face, false},
                 {Control::X, "X", G::Face, false},           {Control::Y, "Y", G::Face, false},
                 {Control::L, "L", G::Dpad, false},           {Control::R, "R", G::Dpad, false},
                 {Control::Start, w.start, G::Pill, true},    {Control::Select, w.select, G::Pill, true},
                 {Control::Dpad, w.dpad, G::Dpad, false},     {Control::Touch, w.touch, G::Grey, true}};
        break;
    }
    std::vector<LegendPair> out;
    for (const Want& want : order) {
        ControlCap cap{want.c, {}, PadPart::None};
        bool found = false;
        if (want.c == Control::Dpad && set != ControlSet::N64 && set != ControlSet::GameCube && set != ControlSet::GameCubeGba) {
            cap = four_of(caps, Control::Dpad, {Control::Up, Control::Left, Control::Down, Control::Right});
            found = !cap.keys.empty();
        } else if (want.c == Control::CUp && set == ControlSet::N64) {
            cap = four_of(caps, Control::CUp, {Control::CUp, Control::CLeft, Control::CDown, Control::CRight});
            found = !cap.keys.empty();
        } else {
            for (const ControlCap& k : caps)
                if (k.control == want.c) cap = k, found = true;
        }
        if (!found) continue;
        out.push_back(pair_of(cap, want.name, want.tone, want.word, controller, w, other_key));
        if (want.c == Control::Touch) out.back().key = controller ? w.caps.right_stick + " + " + w.caps.right_trigger : w.mouse;
    }
    return out;
}

std::optional<LegendPair> next_game_pair(bool controller, bool pad_button_free, int games, const LegendWords& w) {
    if (!controller || !pad_button_free || games < 2) return std::nullopt;
    LegendPair p;
    p.control = Control::NextGame;
    p.button = w.next;
    p.key = "R3";
    p.tone = GlyphTone::Grey;
    p.word = true;
    return p;
}

std::optional<LegendPair> fast_forward_pair(bool controller, bool pad_button_free, const LegendWords& w) {
    if (controller && !pad_button_free) return std::nullopt;
    LegendPair p;
    p.control = Control::FastForward;
    p.button = w.fast;
    p.key = controller ? "L3" : "Ctrl+F";
    p.tone = GlyphTone::Grey;
    p.word = true;
    return p;
}

std::string legend_text(const std::vector<LegendPair>& pairs) {
    std::string s;
    for (const LegendPair& p : pairs) s += (s.empty() ? "(" : " · (") + p.button + ") " + p.key;
    return s;
}

std::string legend_title(const std::string& name, int running) { return running > 1 ? name : std::string(); }

double legend_row_height(double u, double display, double line_ratio, double band_h, double margin) {
    const double natural = std::max(24 * u, page::text_px(kLegendTextRef, u, display) * line_ratio + 6 * u);
    return band_h > margin ? std::min(natural, band_h - margin) : natural;
}

std::vector<int> legend_rows(const std::vector<double>& widths, double gap, double max_w) {
    std::vector<int> rows;
    double used = 0;
    for (double w : widths) {
        if (w > max_w) return {};
        if (!rows.empty() && rows.back() > 0 && used + gap + w <= max_w) {
            rows.back()++;
            used += gap + w;
        } else {
            rows.push_back(1);
            used = w;
        }
    }
    return rows;
}

std::vector<Control> controls_held(const std::vector<ControlCap>& caps, const std::function<bool(int)>& held) {
    std::vector<Control> out;
    for (const ControlCap& c : caps) {
        bool down = false;
        for (int vk : c.keys) down = down || (vk > 0 && held(vk));
        if (down) out.push_back(c.control);
    }
    return out;
}

std::vector<Control> controls_held_pad(const std::vector<ControlCap>& caps, const PadHeld& p) {
    auto has = [&](PadPart part) { return std::find(p.parts.begin(), p.parts.end(), part) != p.parts.end(); };
    std::vector<Control> out;
    for (const ControlCap& c : caps) {
        bool down = false;
        switch (c.pad) {
        case PadPart::None: break;
        case PadPart::Dpad:
            switch (c.control) {
            case Control::Up: down = p.up; break;
            case Control::Down: down = p.down; break;
            case Control::Left: down = p.left; break;
            case Control::Right: down = p.right; break;
            default: down = p.up || p.down || p.left || p.right;
            }
            break;
        case PadPart::RStick:
            switch (c.control) {
            case Control::CUp: down = p.c_up; break;
            case Control::CDown: down = p.c_down; break;
            case Control::CLeft: down = p.c_left; break;
            case Control::CRight: down = p.c_right; break;
            default: down = p.c_up || p.c_down || p.c_left || p.c_right;
            }
            break;
        default: down = has(c.pad);
        }
        if (down) out.push_back(c.control);
    }
    return out;
}

double press_glow(double level, bool held, double dt, bool animations) {
    if (held) return 1.0;
    if (!animations) return 0.0;
    return std::max(0.0, level - dt / kPressGlow);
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

bool caps_fit(const std::vector<CapBox>& caps, const CapBox& area, const std::vector<CapBox>& keep_off, std::string* why) {
    auto meet = [](const CapBox& a, const CapBox& b) {
        return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
    };
    auto no = [&](size_t i, const std::string& what) {
        if (why) *why = "cap " + std::to_string(i) + " " + what;
        return false;
    };
    for (size_t i = 0; i < caps.size(); i++) {
        const CapBox& c = caps[i];
        if (c.x < area.x || c.y < area.y || c.x + c.w > area.x + area.w || c.y + c.h > area.y + area.h) return no(i, "is outside its area");
        for (size_t k = 0; k < keep_off.size(); k++)
            if (meet(c, keep_off[k])) return no(i, "meets keep-off box " + std::to_string(k));
        for (size_t j = i + 1; j < caps.size(); j++)
            if (meet(c, caps[j])) return no(i, "meets cap " + std::to_string(j));
    }
    return true;
}

} // namespace pv::app
