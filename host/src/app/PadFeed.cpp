#include "PadFeed.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

#include "RetroArchConfig.hpp"

namespace pv::app::feed {

bool core_is_fed(const std::string& core) { return !core.empty() && !is_n64_core(core) && core != "melondsds" && core != "dolphin"; }

Place place(bool game_has_keyboard, bool host_kept, bool fed, bool gba_has_keys) {
    if (!game_has_keyboard || host_kept) return Place::None;
    return gba_has_keys ? Place::Gba : fed ? Place::Game : Place::None;
}

uint32_t buttons(const Bindings& b, ControllerKind kind, const std::vector<int>& held, double x, double y, uint32_t hat) {
    uint32_t m = pad_mask(b, kind, held) | direction_mask(x, y) | hat;
    const auto& bound = b.pad(kind);
    auto free_and_held = [&](int code) {
        return std::find(bound.begin(), bound.end(), code) == bound.end() && std::find(held.begin(), held.end(), code) != held.end();
    };
    if (kind == ControllerKind::XInput) {
        if (free_and_held(xi::DpadUp)) m |= gb_button_bit(GbButton::Up);
        if (free_and_held(xi::DpadDown)) m |= gb_button_bit(GbButton::Down);
        if (free_and_held(xi::DpadLeft)) m |= gb_button_bit(GbButton::Left);
        if (free_and_held(xi::DpadRight)) m |= gb_button_bit(GbButton::Right);
        if (free_and_held(xi::X)) m |= kTurboA;
        if (free_and_held(xi::Y)) m |= kTurboB;
    }
    const bool xinput = kind == ControllerKind::XInput;
    if (free_and_held(xinput ? xi::LShoulder : 4)) m |= kL;
    if (free_and_held(xinput ? xi::RShoulder : 5)) m |= kR;
    return m;
}

Keys keys_for(const std::array<int, 8>& keys, bool shoulders, bool turbo) {
    Keys k;
    k.gb = keys;
    if (shoulders) std::tie(k.l, k.r) = gba_shoulder_keys(keys);
    k.turbo = turbo;
    return k;
}

std::set<int> keys_down(const Keys& k, uint32_t buttons, double now) {
    if (k.turbo && std::fmod(now, 2 * kTurboHalf) < kTurboHalf) {
        if (buttons & kTurboA) buttons |= gb_button_bit(GbButton::A);
        if (buttons & kTurboB) buttons |= gb_button_bit(GbButton::B);
    }
    std::set<int> out;
    for (int i = 0; i < kGbButtonCount; i++)
        if ((buttons & gb_button_bit((GbButton)i)) && k.gb[(size_t)i] > 0) out.insert(k.gb[(size_t)i]);
    if ((buttons & kL) && k.l) out.insert(k.l);
    if ((buttons & kR) && k.r) out.insert(k.r);
    return out;
}

std::vector<Sender::Key> Sender::step(uint64_t game, const Keys& k, uint32_t buttons, double now) {
    if (game != m_game) m_blocked = ~0u, m_game = game;
    m_blocked &= buttons;
    std::set<int> want = game ? keys_down(k, buttons & ~m_blocked, now) : std::set<int>{};
    if (game && k.guard) want.insert(k.guard);
    std::vector<Key> out;
    for (int vk : m_down)
        if (!want.count(vk)) out.push_back({vk, false});
    for (int vk : want)
        if (!m_down.count(vk)) out.push_back({vk, true});
    m_down = want;
    return out;
}

StickPress::Act StickPress::step(bool down, bool here, int games, double now) {
    const bool pressed = down && !m_down, let_go = !down && m_down;
    m_down = down;
    if (pressed) m_since = now, m_used = !here;
    if (!here) m_used = true;
    if (m_used || (!down && !let_go)) return Act::None;
    if (games < 2) {
        if (!down) return Act::None; // the other game went off during the press
        m_used = true;
        return Act::Menu;
    }
    if (down && now - m_since < kHold) return Act::None;
    m_used = true;
    return let_go && now - m_since < kHold ? Act::NextGame : Act::Menu;
}

int alone_slot(int chosen, const std::vector<int>& connected) {
    if (chosen >= 0 && std::find(connected.begin(), connected.end(), chosen) != connected.end()) return chosen;
    return connected.empty() ? 0 : *std::min_element(connected.begin(), connected.end());
}

} // namespace pv::app::feed
