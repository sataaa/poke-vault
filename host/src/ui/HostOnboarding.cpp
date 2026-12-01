// First launch: pick the profile name, then the shelf.
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"

namespace pv::ui {

void HostApp::draw_onboarding() {
    const Theme& t = T();
    const double dt = Scene::DeltaTime();
    m_onboard_t += dt;
    const double W = Scene::Width(), H = Scene::Height();

    auto submit = [&]() {
        std::string name;
        switch (app::check_profile_name(m_name_input.toUTF8(), &name)) {
        case app::NameCheck::Empty: m_name_error = tr(Str::NameEmpty); return;
        case app::NameCheck::TooLong: m_name_error = tr(Str::NameTooLong); return;
        case app::NameCheck::Ok: break;
        }
        m_cfg.profile_name = name;
        save_config();
        PV_LOG("profile created");
        m_onboard_leaving = true;
        m_onboard_leave_t = 0;
        g_ui.play(Sfx::Tick);
    };

    if (!m_onboard_leaving) {
        TextInput::UpdateText(m_name_input, TextInputMode::AllowBackSpaceDelete);
        if (m_name_input.size() > app::kProfileNameMax) m_name_input.resize(app::kProfileNameMax);
        if (!m_name_input.isEmpty()) m_name_error.clear();
        if (KeyEnter.down() && TextInput::GetEditingText().isEmpty()) submit();
    } else {
        m_onboard_leave_t += dt;
        if (m_onboard_leave_t >= g_ui.dur(0.18)) {
            m_onboarding = false;
            m_tab_t = 0;
            for (const std::string& id : m_opts.autoplay) {
                int i = game_index(id);
                if (i >= 0) start_game(i);
            }
            return;
        }
    }

    // Card pops in (scale 0.96 -> 1 with fade), and slides left when done.
    const double in = g_ui.animations ? ease_out(m_onboard_t / 0.16) : 1.0;
    const double out = m_onboard_leaving ? (g_ui.animations ? ease_out(m_onboard_leave_t / 0.18) : 1.0) : 0.0;
    const RectF card{std::round(W / 2 - px(440)) - out * px(240), std::round(H / 2 - px(310)), px(880), px(620)};
    const ScopedColorMul2D fade{ColorF{1, in * (1.0 - out)}};
    const Transformer2D scale{Mat3x2::Scale(0.96 + 0.04 * in, card.center())};
    RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const RectF body = card_with_header(card, tr(Str::OnboardKicker), tr(Str::OnboardTitle), ball::red);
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
    const RectF nb{card.x + card.w - px(40) - nw, card.y + card.h - px(32 + 68), nw, px(68)};
    Circle{nb.x - px(60), nb.center().y, px(6)}.draw(t.accent);
    if (pill_button(nb, next, ButtonKind::Primary) && !m_onboard_leaving) submit();
}

} // namespace pv::ui
