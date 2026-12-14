// RetroAchievements in the UI: the block on the Game runtime page (status, Sign in / Sign out,
// hardcore or casual), the sign-in card and what a game started now plays with. The password
// lives in the card's field until it is sent, and is cleared from the app's buffers then (or
// when the card goes, by any way); no line written to the log names the password, the token or
// the account.
#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"

namespace pv::ui {

namespace {

String u8(const std::string& s) { return Unicode::FromUTF8(s); }

// Overwrites the whole buffer (capacity included), then empties it.
void wipe(String& s) {
    s.resize(s.capacity());
    volatile char32* p = s.data();
    for (size_t i = 0; i < s.size(); i++) p[i] = U'\0';
    s.clear();
}

} // namespace

void HostApp::init_achievements() {
    std::string err;
    m_ra = app::cheevos::load_account(app::cheevos::account_file(m_paths.root), &err);
    if (!err.empty()) PV_LOG("RetroAchievements: %s (signed out)", err.c_str());
    m_ra_live = std::make_shared<std::atomic<bool>>(m_ra.has_value());
    // A session that ended without its clean-up (the app or the PC stopped) may have left the
    // account in its folder: it goes before anything else starts (with the token known, from
    // its log too).
    err.clear();
    const int scrubbed = app::cheevos::scrub_all_session_dirs(m_paths.sessions(), m_ra ? m_ra->token : std::string(), {}, &err);
    if (scrubbed > 0) PV_LOG("RetroAchievements: the account was taken out of %d leftover session config(s)", scrubbed);
    if (!err.empty()) PV_LOG("RetroAchievements: a leftover session folder could not be scrubbed: %s", err.c_str());
    PV_LOG("RetroAchievements: %s", m_ra ? "signed in" : "not signed in");
}

std::optional<app::SessionAccount> HostApp::session_account() const {
    if (!m_ra || m_ra_refused || m_ra_signing_out) return std::nullopt;
    // Muted runs never play with the account; a check may ask for it inert (achievements off).
    if (m_opts.mute) {
        if (!m_opts.inert_account) return std::nullopt;
        return app::SessionAccount{m_ra->user, m_ra->token, false, true};
    }
    if (!app::cheevos::session_gets_account(true, m_opts.mute)) return std::nullopt;
    return app::SessionAccount{m_ra->user, m_ra->token, m_cfg.achievements_hardcore};
}

void HostApp::clear_sign_in_card() {
    m_ra_job.reset();
    wipe(m_ra_pass);
    m_ra_line.clear();
}

void HostApp::open_sign_in() {
    if (m_ra && !m_ra_refused) return;
    m_modal = Modal::SignIn;
    m_modal_t = 0;
    wipe(m_ra_pass);
    m_ra_pass.reserve(app::cheevos::kPasswordMax + 16); // typing never moves it to a new buffer
    if (m_ra_user.isEmpty()) m_ra_user = u8(m_opts.sign_in_user);
    m_ra_field = m_ra_user.isEmpty() ? 0 : 1;
    m_ra_show = false;
    m_ra_line.clear();
    PV_LOG("RetroAchievements: sign-in card opened");
}

void HostApp::sign_out() {
    m_ra_job.reset();
    m_ra_signing_out = true;
    if (m_ra_live) *m_ra_live = false; // games still starting go without the account
    std::string err;
    if (!app::cheevos::forget_account(app::cheevos::account_file(m_paths.root), &err)) {
        // Still signed in as far as this PC goes: said so, and tried again shortly.
        PV_LOG("RetroAchievements: sign-out not finished (%s); trying again", err.c_str());
        if (m_ra_retry_t < 0) {
            show_toast(tr(Str::RaErrForget));
            g_ui.play(Sfx::Error);
        }
        m_ra_retry_t = 2.0;
        return;
    }
    std::string token = m_ra ? m_ra->token : std::string();
    if (m_ra) app::cheevos::wipe(m_ra->token);
    m_ra.reset();
    m_ra_signing_out = false;
    m_ra_refused = false;
    m_ra_retry_t = -1;
    // Leftover session folders lose the account now; games starting or running scrub their own.
    // A game already running keeps playing signed in until it is turned off (the player is told).
    std::vector<std::string> live;
    for (const auto& h : m_hh)
        if (h->session) live.push_back(h->session->instance_id());
    std::string scrub_err;
    const int scrubbed = app::cheevos::scrub_all_session_dirs(m_paths.sessions(), token, live, &scrub_err);
    app::cheevos::wipe(token);
    if (scrubbed > 0) PV_LOG("RetroAchievements: the account was taken out of %d leftover session config(s)", scrubbed);
    if (!scrub_err.empty()) PV_LOG("RetroAchievements: a leftover session folder could not be scrubbed: %s", scrub_err.c_str());
    PV_LOG("RetroAchievements: signed out%s", live.empty() ? "" : " (games already running stay signed in until turned off)");
    show_toast(tr(live.empty() ? Str::RaSignedOut : Str::RaSignedOutRunning));
    g_ui.play(Sfx::Tick);
}

void HostApp::poll_achievements() {
    // The card is gone, by whatever way (closed, another card, a tab): nothing of it stays.
    if (m_ra_card_was_open && m_modal != Modal::SignIn) clear_sign_in_card();
    m_ra_card_was_open = m_modal == Modal::SignIn;
    if (m_ra_signing_out && m_ra_retry_t >= 0) {
        m_ra_retry_t -= Scene::DeltaTime();
        if (m_ra_retry_t < 0) {
            m_ra_retry_t = 0; // not a first failure: no second toast
            sign_out();
        }
    }
    // What the games with the account have to say.
    for (auto& h : m_hh) {
        if (!h->session) continue;
        const app::AchievementsNote note = h->session->achievements_note();
        if (note == h->ra_note) continue;
        h->ra_note = note;
        switch (note) {
        case app::AchievementsNote::OffForSetting: show_toast(tr(Str::RaOffForSetting)); break;
        case app::AchievementsNote::SignedOut: show_toast(tr(Str::RaOffSignedOut)); break;
        case app::AchievementsNote::Ended: show_toast(tr(Str::RaEndedNoScrub)); break;
        case app::AchievementsNote::Refused:
            if (m_ra && !m_ra_refused) {
                m_ra_refused = true;
                PV_LOG("RetroAchievements: the saved sign-in was refused; Sign in again shown");
                show_toast(tr(Str::RaRefusedLine));
            }
            break;
        default: break;
        }
    }
    if (m_opts.sign_out_at >= 0 && Scene::Time() >= m_opts.sign_out_at) {
        m_opts.sign_out_at = -1;
        PV_LOG("--sign-out-at: Sign out");
        if (m_ra) sign_out();
    }
    if (!m_ra_job || !m_ra_job->done()) return;
    app::cheevos::LoginReply r = m_ra_job->reply();
    m_ra_job.reset();
    using app::cheevos::LoginResult;
    if (r.result == LoginResult::Ok) {
        std::string err;
        if (!app::cheevos::save_account(app::cheevos::account_file(m_paths.root), r.account, &err)) {
            r.result = LoginResult::NotStored;
            r.detail = err;
        } else {
            if (m_ra) app::cheevos::wipe(m_ra->token);
            m_ra = r.account;
            app::cheevos::wipe(r.account.token);
            m_ra_refused = false;
            m_ra_live = std::make_shared<std::atomic<bool>>(true);
            PV_LOG("RetroAchievements: signed in (%s)", r.detail.c_str());
            wipe(m_ra_pass);
            m_ra_line.clear();
            if (m_modal == Modal::SignIn) m_modal = Modal::None;
            show_toast(tr(Str::RaSignedIn).replaced(U"{}", u8(m_ra->user)));
            g_ui.play(Sfx::Chime);
            m_rt_focus = kRaSignOut;
            return;
        }
    }
    PV_LOG("RetroAchievements: sign-in failed (%d): %s", (int)r.result, r.detail.c_str());
    switch (r.result) {
    case LoginResult::WrongPassword: m_ra_line = tr(Str::RaErrWrong); break;
    case LoginResult::AccessDenied: m_ra_line = tr(Str::RaErrDenied); break;
    case LoginResult::Offline: m_ra_line = tr(Str::RaErrOffline); break;
    case LoginResult::NotStored: m_ra_line = tr(Str::RaErrStore); break;
    case LoginResult::Cancelled: m_ra_line.clear(); break;
    default: m_ra_line = tr(Str::RaErrServer); break;
    }
    // The name stays for another try; the password is typed again.
    wipe(m_ra_pass);
    m_ra_field = 1;
    if (r.result != LoginResult::Cancelled) g_ui.play(Sfx::Error);
}

// The block under the firewall row. Returns the y below it.
double HostApp::draw_achievements_row(double x0, double y, double cw, std::vector<UiButton>& buttons) {
    const Theme& t = T();
    const double row_h = px(76);
    const RectF r{x0, y, cw, row_h};
    RoundRect rr = r.rounded(px(18));
    rr.drawShadow(Vec2{0, px(4)}, px(14), 0, t.shadow);
    rr.draw(t.surface);
    text_left_center(tr(Str::RaRow), 24, Vec2{r.x + px(24), r.center().y}, t.ink);
    const bool games_on = running();
    double right = r.x + r.w - px(24);
    String pill;
    int tone = 0;
    if (m_ra && m_ra_refused) {
        const String out = tr(Str::RaSignOut), again = tr(Str::RaSignInAgain);
        const RectF ob{right - pill_width(out, 20, 26), r.center().y - px(26), pill_width(out, 20, 26), px(52)};
        buttons.push_back({ob, out, ButtonKind::Secondary, true, kRaSignOut, 20});
        const RectF ib{ob.x - px(12) - pill_width(again, 20, 26), r.center().y - px(26), pill_width(again, 20, 26), px(52)};
        buttons.push_back({ib, again, ButtonKind::Secondary, !m_ra_job, kRaSignIn, 20});
        right = ib.x - px(16);
        pill = u8(m_ra->user);
    } else if (m_ra) {
        const String out = tr(Str::RaSignOut);
        const RectF ob{right - pill_width(out, 20, 26), r.center().y - px(26), pill_width(out, 20, 26), px(52)};
        buttons.push_back({ob, out, ButtonKind::Secondary, true, kRaSignOut, 20});
        const RectF sw{ob.x - px(24) - px(64), r.center().y - px(18), px(64), px(36)};
        buttons.push_back({sw, U"", ButtonKind::Secondary, !games_on, kRaHardcore, 20, true, m_cfg.achievements_hardcore});
        const double lw = text_width(tr(Str::RaHardcore), 20);
        text_left_center(tr(Str::RaHardcore), 20, Vec2{sw.x - px(12) - lw, r.center().y}, games_on ? t.ink_muted : t.ink);
        right = sw.x - px(12) - lw - px(20);
        pill = U"✓ " + u8(m_ra->user);
        tone = 1;
    } else {
        const String in = tr(Str::RaSignIn);
        const RectF ib{right - pill_width(in, 20, 26), r.center().y - px(26), pill_width(in, 20, 26), px(52)};
        buttons.push_back({ib, in, ButtonKind::Secondary, !m_ra_job, kRaSignIn, 20});
        right = ib.x - px(16);
        pill = m_ra_job ? tr(Str::RaPillSigningIn) : tr(Str::RaPillOff);
    }
    const double pw = pill_width(pill, 18, 18);
    const RectF p{right - pw, r.center().y - px(20), pw, px(40)};
    p.rounded(p.h / 2).draw(tone > 0 ? with_alpha(t.success, 0.14) : with_alpha(t.ink_muted, 0.12));
    text_center(pill, 18, p.center(), tone > 0 ? t.success_text : t.ink_muted);
    y += row_h + px(10);
    String line = tr(Str::RaOffLine);
    if (m_ra) line = games_on ? tr(Str::RtGamesRunning) : m_cfg.achievements_hardcore ? tr(Str::RaHardcoreLine) : tr(Str::RaCasualLine);
    if (m_ra && m_ra_refused) line = tr(Str::RaRefusedLine);
    if (m_ra_signing_out) line = tr(Str::RaErrForget);
    text_left_center(line, 18, Vec2{x0 + px(8), y + px(16)}, t.ink_muted);
    return y + px(40);
}

void HostApp::achievements_page_press(int id) {
    switch (id) {
    case kRaSignIn: open_sign_in(); break;
    case kRaSignOut: sign_out(); break;
    case kRaHardcore:
        if (running() || !m_ra) break;
        m_cfg.achievements_hardcore = !m_cfg.achievements_hardcore;
        save_config();
        PV_LOG("RetroAchievements: %s from the next start", m_cfg.achievements_hardcore ? "hardcore" : "casual");
        break;
    default: break;
    }
}

void HostApp::draw_sign_in_modal(double scale) {
    const Theme& t = T();
    const double W = page_w(), H = page_h();
    const RectF card{W / 2 - px(460), H / 2 - px(290), px(920), px(580)};
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    s3d::RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const RectF body = card_with_header(card, tr(Str::RaRow), tr(Str::RaCardTitle), t.accent);
    const bool busy = m_ra_job != nullptr;
    const double x = body.x + px(40), w = body.w - px(80);
    text_box(tr(Str::RaCardBody), 19, RectF{x, body.y + px(20), w, px(60)}, t.ink_muted);

    enum { kUser = 0, kPass, kShow, kCancel, kGo, kCount };
    bool submit = false, cancel = false;
    // Typing: the focused field takes the text; Tab moves on, Enter signs in, Esc closes.
    if (!busy) {
        String raw = TextInput::GetRawInput(); // may hold typed password characters: cleared below
        if (m_ra_field == kUser || m_ra_field == kPass) {
            String& f = m_ra_field == kUser ? m_ra_user : m_ra_pass;
            TextInput::UpdateText(f, TextInputMode::AllowBackSpaceDelete);
            const size_t max = m_ra_field == kUser ? app::cheevos::kUserMax : app::cheevos::kPasswordMax;
            if (f.size() > max) f.resize(max);
            if (raw.includes(U'\r') || raw.includes(U'\n')) submit = true;
        } else if (m_modal_t > 0 && (nav_enter() || key_space())) {
            if (m_ra_field == kShow) m_ra_show = !m_ra_show;
            if (m_ra_field == kCancel) cancel = true;
            if (m_ra_field == kGo) submit = true;
        }
        if (raw.includes(U'\t')) m_ra_field = (m_ra_field + (KeyShift.pressed() ? kCount - 1 : 1)) % kCount;
        else if (m_ra_field >= kShow && (nav_left() || nav_right()))
            m_ra_field = kShow + (m_ra_field - kShow + (nav_left() ? 2 : 1)) % 3;
        else if (nav_down()) m_ra_field = std::min<int>(kGo, m_ra_field + 1);
        else if (nav_up()) m_ra_field = std::max<int>(kUser, m_ra_field - 1);
        wipe(raw);
    }
    if (m_modal_t > 0 && nav_back()) cancel = true;

    auto field = [&](double fy, const String& label, const String& value, bool masked, int id) {
        text_left_center(label, 20, Vec2{x, fy + px(26)}, t.ink);
        const RectF f{x + px(170), fy, w - px(170) - (id == kPass ? px(130) : 0), px(52)};
        RoundRect fr = f.rounded(f.h / 2);
        fr.draw(t.surface_alt);
        const bool editing = !busy && m_ra_field == id;
        String shown = masked ? String(value.size(), U'●') : value;
        if (editing) {
            const String composing = TextInput::GetEditingText(); // the IME's text: masked too
            shown += masked ? String(composing.size(), U'●') : composing;
        }
        const RectF tr3 = text_fit(shown, 22, 14, Vec2{f.x + px(20), f.center().y}, f.w - px(40), t.ink);
        if (editing) {
            if (Periodic::Square0_1(1s)) RectF{tr3.x + tr3.w + px(2), f.center().y - px(14), px(2), px(28)}.draw(t.ink);
            focus_ring(fr);
        }
        if (hovered(f)) Cursor::RequestStyle(CursorStyle::IBeam);
        if (!busy && clicked(f)) m_ra_field = id;
        return f;
    };
    double fy = body.y + px(96);
    field(fy, tr(Str::RaUser), m_ra_user, false, kUser);
    fy += px(70);
    const RectF pf = field(fy, tr(Str::RaPassword), m_ra_pass, !m_ra_show, kPass);
    const String show = m_ra_show ? tr(Str::RaHide) : tr(Str::RaShow);
    if (pill_button(RectF{pf.x + pf.w + px(14), fy, px(116), px(52)}, show, ButtonKind::Secondary, m_ra_field == kShow, !busy, 20))
        m_ra_show = !m_ra_show;
    fy += px(76);
    if (busy) text_left_center(tr(Str::RaPillSigningIn), 20, Vec2{x, fy + px(14)}, t.ink_muted);
    else if (!m_ra_line.isEmpty()) text_fit(m_ra_line, 20, 14, Vec2{x, fy + px(14)}, w, t.warning_text);

    const String go = busy ? tr(Str::RaPillSigningIn) : tr(Str::RaSignInButton), no = tr(Str::Cancel);
    const double gw = std::max(pill_width(go, 24, 40), px(180)), nw = pill_width(no, 24, 40);
    const double by = card.y + card.h - px(32 + 64);
    const RectF gr{card.x + card.w - px(40) - gw, by, gw, px(64)};
    const RectF nr{gr.x - px(16) - nw, by, nw, px(64)};
    if (pill_button(nr, no, ButtonKind::Secondary, m_ra_field == kCancel, true, 24)) cancel = true;
    if (pill_button(gr, go, ButtonKind::Primary, m_ra_field == kGo, !busy, 24)) submit = true;

    if (cancel) {
        clear_sign_in_card();
        m_modal = Modal::None;
        PV_LOG("RetroAchievements: sign-in card closed");
        return;
    }
    if (submit && !busy) {
        const String user = m_ra_user.trimmed();
        if (user.isEmpty() || m_ra_pass.isEmpty()) {
            m_ra_line = tr(Str::RaNeedBoth);
            m_ra_field = user.isEmpty() ? kUser : kPass;
            g_ui.play(Sfx::Error);
            return;
        }
        m_ra_user = user;
        const std::string url = m_opts.achievements_server.empty() ? app::cheevos::kLoginUrl : m_opts.achievements_server;
        PV_LOG("RetroAchievements: signing in%s", m_opts.achievements_server.empty() ? "" : " (the checks' pretend service on this PC)");
        std::string pass = m_ra_pass.toUTF8();
        m_ra_job = std::make_unique<app::cheevos::LoginJob>(url, user.toUTF8(), pass); // clears `pass`
        wipe(m_ra_pass);
        m_ra_line.clear();
        g_ui.play(Sfx::Tick);
    }
}

} // namespace pv::ui
