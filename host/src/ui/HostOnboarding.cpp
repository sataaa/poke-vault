// First launch: one card per step (the profile name, the game runtime, the ROMs folder, the
// RetroAchievements account (optional), then the Windows permission for the firewall rule), with step dots,
// Back on every step but the first, and the card sliding in the direction of travel.
#include "../app/Onboarding.hpp"
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"

namespace pv::ui {

namespace {

using app::onboard::Step;
constexpr int kSteps = app::onboard::kSteps; // Name, Game runtime, ROMs folder, Achievements, Firewall

} // namespace

void HostApp::finish_onboarding() {
    if (m_onboard_leaving) return;
    m_cfg.setup_done = true;
    save_config();
    PV_LOG("setup steps done");
    m_onboard_leaving = true;
    m_onboard_leave_t = 0;
    g_ui.play(Sfx::Tick);
}

void HostApp::draw_onboarding() {
    const Theme& t = T();
    const double dt = g_ui.dt;
    m_onboard_t += dt;
    m_step_t += dt;
    const double W = page_w(), H = page_h();

    auto go_to = [&](int step) {
        m_onboard_dir = step > m_onboard_step ? 1 : -1;
        m_onboard_step = step;
        m_step_t = 0;
        m_step_focus = 0;
        g_ui.play(Sfx::Tick);
    };
    const bool card_open = m_modal == Modal::SignIn; // the sign-in card over the achievements step takes the keys
    auto submit_name = [&]() {
        std::string name;
        switch (app::check_profile_name(m_name_input.toUTF8(), &name)) {
        case app::NameCheck::Empty: m_name_error = tr(Str::NameEmpty); return;
        case app::NameCheck::TooLong: m_name_error = tr(Str::NameTooLong); return;
        case app::NameCheck::Ok: break;
        }
        m_cfg.profile_name = name;
        save_config();
        PV_LOG("profile created");
        go_to(1);
    };

    if (m_onboard_leaving) {
        m_onboard_leave_t += dt;
        if (m_onboard_leave_t >= g_ui.dur(0.18)) {
            m_onboarding = false;
            m_tab_t = 0;
            autostart();
            start_arrival(); // the found carts drop onto the shelf
            return;
        }
    }
    bool keys = !m_onboard_leaving && m_step_t > 0.05 && !card_open;
    const int step_before = m_onboard_step;
    // Esc is Back; on the first step it does nothing.
    if (keys && nav_back() && m_onboard_step > 0 && TextInput::GetEditingText().isEmpty()) {
        go_to(app::onboard::back_step(m_onboard_step));
        return;
    }
    if (keys && m_onboard_step == 0) {
        TextInput::UpdateText(m_name_input, TextInputMode::AllowBackSpaceDelete);
        if (m_name_input.size() > app::kProfileNameMax) m_name_input.resize(app::kProfileNameMax);
        if (!m_name_input.isEmpty()) m_name_error.clear();
        if (nav_enter() && TextInput::GetEditingText().isEmpty()) submit_name();
    }
    // The press that left the name step must not also press the next step's button.
    if (m_onboard_step != step_before) keys = false;

    // The card pops in on first show (scale 0.96 -> 1 with fade); later steps slide in from the
    // side they come from, and the last one slides left when done.
    const double in = g_ui.animations ? ease_out(m_onboard_t / 0.16) : 1.0;
    const double slide = g_ui.animations ? 1.0 - ease_out(std::min(1.0, m_step_t / 0.18)) : 0.0;
    const double out = m_onboard_leaving ? (g_ui.animations ? ease_out(m_onboard_leave_t / 0.18) : 1.0) : 0.0;
    const RectF card{std::round(W / 2 - px(440)) + m_onboard_dir * slide * px(240) - out * px(240), std::round(H / 2 - px(340)),
                     px(880), px(680)};
    const ScopedColorMul2D fade{ColorF{1, in * (1.0 - out) * (1.0 - 0.6 * slide)}};
    const Transformer2D scale{Mat3x2::Scale(0.96 + 0.04 * in, card.center())};
    RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const Step step = app::onboard::step_at(m_onboard_step);
    const String title = step == Step::Name           ? tr(Str::OnboardTitle)
                         : step == Step::Runtime      ? tr(Str::RtStepTitle)
                         : step == Step::Roms         ? tr(Str::RomsStepTitle)
                         : step == Step::Achievements ? tr(Str::RaStepTitle)
                                                      : tr(Str::FwStepTitle);
    const RectF body = card_with_header(card, tr(Str::OnboardKicker), title, ball::red);

    // Footer: Back on the left; the step dots, "Step n of N" and the primary on the right.
    const RectF primary_slot{card.x + px(40), card.y + card.h - px(32 + 68), card.w - px(80), px(68)};
    bool leave = false;
    g_ui.mouse_consumed = card_open;
    if (step == Step::Name) {
        const double x = body.x + px(40), w = body.w - px(80);
        text_box(tr(Str::OnboardBody), 26, RectF{x, body.y + px(30), w, px(80)}, t.ink);
        text(tr(Str::OnboardHint), 20, Vec2{x, body.y + px(118)}, t.ink_muted);
        text(tr(Str::OnboardFieldLabel), 20, Vec2{x, body.y + px(168)}, t.ink);
        const RectF field{x, body.y + px(200), w, px(72)};
        RoundRect fr = field.rounded(field.h / 2);
        fr.draw(t.surface_alt);
        const String shown = m_name_input + TextInput::GetEditingText();
        const RectF tr2 = text_left_center(shown, 32, Vec2{field.x + px(28), field.center().y}, t.ink);
        if (Periodic::Square0_1(1s))
            RectF{tr2.x + tr2.w + px(3), field.center().y - px(20), px(3), px(40)}.draw(t.ink);
        focus_ring(fr);
        text_right_center(U"{} / {}"_fmt(m_name_input.size(), app::kProfileNameMax), 17,
                          Vec2{field.x + field.w - px(28), field.center().y}, t.ink_muted);
        if (!m_name_error.isEmpty())
            text(m_name_error, 20, Vec2{x, field.y + field.h + px(12)}, t.warning_text);
        else
            text(tr(Str::OnboardLater), 17, Vec2{x, field.y + field.h + px(12)}, t.ink_muted);
        const String next = tr(Str::OnboardNext);
        const double nw = pill_width(next, 24, 40);
        const RectF nb{primary_slot.x + primary_slot.w - nw, primary_slot.y, nw, primary_slot.h};
        m_step_primary_x = nb.x;
        if (pill_button(nb, next, ButtonKind::Primary) && !m_onboard_leaving) submit_name();
    } else {
        if (step == Step::Runtime) draw_runtime_step(body, primary_slot, keys, &leave);
        else if (step == Step::Roms) draw_roms_step(body, primary_slot, keys, &leave);
        else if (step == Step::Achievements) draw_achievements_step(body, primary_slot, keys, &leave);
        else draw_firewall_step(body, primary_slot, keys, &leave);
        const String back = tr(Str::OnboardBack);
        const RectF bb{primary_slot.x, primary_slot.center().y - px(26), pill_width(back, 20, 26), px(52)};
        if (pill_button(bb, back, ButtonKind::Secondary, false, !m_onboard_leaving, 20)) go_to(app::onboard::back_step(m_onboard_step));
    }
    // Step dots and their caption, left of the primary.
    const double dot = px(12), gap = px(12);
    const double dots_w = kSteps * dot + (kSteps - 1) * gap;
    const double dx = m_step_primary_x - px(28) - dots_w;
    for (int i = 0; i < kSteps; i++)
        Circle{dx + dot / 2 + i * (dot + gap), primary_slot.center().y - px(10), dot / 2}.draw(
            i <= m_onboard_step ? t.accent : with_alpha(t.ink_muted, 0.30));
    text_right_center(tr(Str::OnboardStepOf).replaced(U"{0}", Format(m_onboard_step + 1)).replaced(U"{1}", Format(kSteps)), 17,
                      Vec2{dx + dots_w, primary_slot.center().y + px(16)}, t.ink_muted);
    g_ui.mouse_consumed = false;
    if (leave && app::onboard::next_step(m_onboard_step) >= 0) go_to(app::onboard::next_step(m_onboard_step));
    else if (leave) finish_onboarding();
}

} // namespace pv::ui
