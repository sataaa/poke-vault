// RetroAchievements in the UI: the block on the Game runtime page (status, Sign in / Sign out,
// hardcore or casual), the sign-in card and what a game started now plays with. The password
// lives in the card's field until it is sent, and is cleared from the app's buffers then (or
// when the card goes, by any way); no line written to the log names the password, the token or
// the account.
#include "../app/BadgeCase.hpp"
#include "../app/Onboarding.hpp"
#include "../app/UnlockMoments.hpp"
#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"
#include "TipKeys.hpp"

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
    // The view's file belongs to the signed-in account; without one it goes.
    m_run_since = platform::timestamp_human();
    if (m_ra) {
        load_rp();
    } else {
        forget_progress();
    }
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
    m_onb_ra_line.clear(); // a new try: the achievements step's old error goes
    PV_LOG("RetroAchievements: sign-in card opened");
}

app::cheevos::SignInMark HostApp::sign_in_mark() const { return app::cheevos::sign_in_mark(m_ra.has_value(), m_ra_refused, m_ra_signing_out); }

// Signed in: the Trainer Card. Refused: the RetroAchievements block on the Game runtime page, with
// the sign-in card open there.
void HostApp::open_sign_in_mark() {
    const app::cheevos::SignInMark mark = sign_in_mark();
    if (mark == app::cheevos::SignInMark::None) return;
    if (mark == app::cheevos::SignInMark::SignedIn) {
        PV_LOG("RetroAchievements mark pressed (signed in): the Trainer Card");
        open_trainer_card("the RetroAchievements mark", m_mark_rect);
        return;
    }
    PV_LOG("RetroAchievements mark pressed (sign-in refused): Settings, RetroAchievements");
    g_ui.play(Sfx::Tick);
    open_settings(app::settings::Category::Achievements, "the RetroAchievements mark", true);
    if (mark == app::cheevos::SignInMark::Refused) open_sign_in();
}

// The small mark in the top bar (and the running band pill) while an account is signed in: a star
// with a green dot while the sign-in works, a warning dot when the service refused it. Nothing is
// drawn, and nothing moves, while signed out. Returns its left edge (`right` when not drawn).
double HostApp::draw_sign_in_mark(double right, double cy, bool wide) {
    const app::cheevos::SignInMark mark = sign_in_mark();
    if (mark == app::cheevos::SignInMark::None) {
        m_mark_logged.clear();
        return right;
    }
    const Theme& t = T();
    const bool refused = mark == app::cheevos::SignInMark::Refused;
    const double d = px(44);
    const String word = wide ? tr(refused ? Str::RaMarkRefused : Str::RaMarkOn) : String();
    const double w = wide ? status_pill_width(PillIcon::Star, word, d, 18) : d;
    const RectF r{right - w, cy - d / 2, w, d};
    m_mark_rect = r;
    note_clickable(r);
    const Feel f = feel(tipkey::kSignInMark, r.mouseOver());
    const RoundRect rr = r.rounded(d / 2);
    if (wide) {
        // The status pill: green signed in, amber refused, the star and its word.
        status_pill(Vec2{r.x, cy}, false, refused ? Tone::Warn : Tone::Ok, PillIcon::Star, word, d, 18, true);
        draw_feel(rr, f, true);
    } else {
        rr.draw(ColorF{1, 0.08});
        draw_feel(rr, f, true);
        const Vec2 c = r.center();
        Shape2D::Star(px(10.5), c, 0).draw(refused ? t.band_muted : t.band_ink);
        // The state dot at the lower right, ringed in the band so it reads on the star.
        const Vec2 dc = c + Vec2{px(10), px(10)};
        Circle{dc, px(7)}.draw(t.band);
        Circle{dc, px(5.5)}.draw(refused ? t.warning : t.success);
        if (refused) {
            RectF{dc.x - px(0.9), dc.y - px(3.6), px(1.8), px(4.4)}.draw(t.band);
            Circle{dc.x, dc.y + px(2.6), px(0.95)}.draw(t.band);
        }
    }
    const bool focused = m_zone == Zone::Tabs && m_tab_focus == app::nav::kTabStopMark && page_has_keys();
    if (focused) focus_ring(rr);
    const String tip = refused ? tr(Str::RaBadgeRefused) : tr(Str::RaBadgeSignedIn).replaced(U"{}", u8(m_ra->user)) + U" · " + tr(Str::TcProfileTip);
    if (f.over || focused) {
        if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
        tooltip_offer(tipkey::kSignInMark, r, tip, focused && !f.over);
    }
    if (f.fired) open_sign_in_mark();
    if (m_opts.data_dir) { // for the checks: where it is and what it says
        char line[160];
        snprintf(line, sizeof line, "RetroAchievements mark: %s at %.0f,%.0f,%.0fx%.0f", refused ? "sign-in refused" : "signed in", r.x, r.y, r.w, r.h);
        if (m_mark_logged != line) PV_LOG("%s", (m_mark_logged = line).c_str());
    }
    return r.x;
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
    forget_progress();
    forget_badge_case();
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
    poll_progress();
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
        case app::AchievementsNote::OffForDisc: show_toast(tr(Str::RaOffForDisc)); break;
        case app::AchievementsNote::OffNoHash: show_toast(tr(Str::RaOffNoHash)); break;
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
            // The same account keeps what the view held; another account's goes.
            m_rp.clear();
            m_rp_updated.clear();
            m_rp_dates.clear(); // times are of one account
            m_rt_job.reset();
            close_session_times(); // games already running started with another account (or none)
            load_rp();
            app::cheevos::wipe(r.account.token);
            m_ra_refused = false;
            m_ra_live = std::make_shared<std::atomic<bool>>(true);
            PV_LOG("RetroAchievements: signed in (%s)", r.detail.c_str());
            wipe(m_ra_pass);
            m_ra_line.clear();
            if (m_modal == Modal::SignIn) m_modal = Modal::None;
            show_toast(tr(Str::RaSignedIn).replaced(U"{}", u8(m_ra->user)), true);
            g_ui.play(Sfx::Chime);
            m_rt_focus = kRaSignOut;
            m_onb_ra_line.clear();
            if (m_onboarding) {
                // On the first run's achievements step the note shows in the step itself (no dialog over it).
                if (!m_cfg.subsets_note_shown) {
                    m_cfg.subsets_note_shown = true;
                    save_config();
                    PV_LOG("subsets note shown (once, on the achievements step)");
                }
            } else if (app::cheevos::subsets_note_due(true, m_cfg.subsets_note_shown)) {
                // Once: subsets load with the game, and where to choose them.
                m_cfg.subsets_note_shown = true;
                save_config();
                open_notice(tr(Str::RaSubsetsNoteKicker), tr(Str::RaSubsetsNoteTitle), tr(Str::RaSubsetsNote));
                m_note_link = app::cheevos::kSettingsPageUrl;
                m_note_link_label = tr(Str::RaSubsetsOpen);
                m_note_ok_label = tr(Str::RaSubsetsGotIt);
                PV_LOG("subsets note shown (once, after the sign-in)");
            }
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
    if (m_onboarding) m_onb_ra_line = m_ra_line; // the step keeps it once the card is closed
    // The name stays for another try; the password is typed again.
    wipe(m_ra_pass);
    m_ra_field = 1;
    if (r.result != LoginResult::Cancelled) g_ui.play(Sfx::Error);
}

// The RetroAchievements category of Settings: the account, hardcore, the shelf's marks and the
// Trainer Card, a row each. Returns the y below them.
double HostApp::draw_achievements_pane(double x0, double y, double cw, std::vector<UiButton>& buttons) {
    const Theme& t = T();
    const double row_h = px(76), gap = px(12);
    const bool games_on = running();
    auto row = [&](const String& label, bool dim = false) {
        const RectF r{x0, y, cw, row_h};
        RoundRect rr = r.rounded(px(18));
        rr.drawShadow(Vec2{0, px(4)}, px(14), 0, t.shadow);
        rr.draw(t.surface);
        text_left_center(label, 24, Vec2{r.x + px(24), r.center().y}, dim ? t.ink_muted : t.ink);
        return r;
    };
    auto button = [&](double right, const RectF& r, const String& label, int id, bool enabled) {
        const double w = pill_width(label, 20, 26);
        const RectF b{right - w, r.center().y - px(26), w, px(52)};
        buttons.push_back({b, label, ButtonKind::Secondary, enabled, id, 20});
        return b;
    };
    auto line = [&](const String& s, const ColorF& ink) {
        text_left_center(s, 18, Vec2{x0 + px(8), y + px(16)}, ink);
        y += px(44);
    };

    // The account: who is signed in, and Sign in or Sign out.
    {
        const RectF r = row(tr(Str::RaAccountRow));
        double right = r.x + r.w - px(24);
        String pill;
        int tone = 0; // 1 signed in, -1 refused
        if (m_ra && m_ra_refused) {
            const RectF ob = button(right, r, tr(Str::RaSignOut), kRaSignOut, true);
            const RectF ib = button(ob.x - px(12), r, tr(Str::RaSignInAgain), kRaSignIn, !m_ra_job);
            right = ib.x - px(16);
            pill = u8(m_ra->user);
            tone = -1;
        } else if (m_ra) {
            const RectF ob = button(right, r, tr(Str::RaSignOut), kRaSignOut, true);
            right = ob.x - px(16);
            pill = U"✓ " + u8(m_ra->user);
            tone = 1;
        } else {
            const RectF ib = button(right, r, tr(Str::RaSignIn), kRaSignIn, !m_ra_job);
            right = ib.x - px(16);
            pill = m_ra_job ? tr(Str::RaPillSigningIn) : tr(Str::RaPillOff);
        }
        const double pw = pill_width(pill, 18, 18);
        const RectF p{right - pw, r.center().y - px(20), pw, px(40)};
        p.rounded(p.h / 2).draw(tone > 0 ? with_alpha(t.success, 0.14) : tone < 0 ? with_alpha(t.warning, 0.16) : with_alpha(t.ink_muted, 0.12));
        text_center(pill, 18, p.center(), tone > 0 ? t.success_text : tone < 0 ? t.warning_text : t.ink_muted);
        y += row_h + px(10);
        String said = tr(Str::RaOffLine);
        if (m_ra) said = tr(Str::RaSignedInLine);
        if (m_ra && m_ra_refused) said = tr(Str::RaRefusedLine);
        if (m_ra_signing_out) said = tr(Str::RaErrForget);
        line(said, t.ink_muted);
    }
    // Hardcore: from the next start, only while signed in and no game runs.
    {
        const bool can = m_ra.has_value() && !games_on;
        const RectF r = row(tr(Str::RaHardcore), !m_ra.has_value());
        const RectF sw{r.x + r.w - px(24 + 64), r.center().y - px(18), px(64), px(36)};
        text_right_center(m_cfg.achievements_hardcore ? tr(Str::On) : tr(Str::Off), 20, Vec2{sw.x - px(14), r.center().y}, t.ink_muted);
        buttons.push_back({sw, U"", ButtonKind::Secondary, can, kRaHardcore, 20, true, m_cfg.achievements_hardcore});
        y += row_h + px(10);
        String said = m_cfg.achievements_hardcore ? tr(Str::RaHardcoreLine) : tr(Str::RaSoftcoreLine);
        if (!m_ra) said = tr(Str::RaHardcoreSignedOut);
        if (m_ra && games_on) said = tr(Str::RtGamesRunning);
        line(said, t.ink_muted);
    }
    // Show progress on the shelf (signed in or not: it also hides the grey strips).
    {
        const RectF r = row(tr(Str::RaShelfSwitch));
        const RectF sw{r.x + r.w - px(24 + 64), r.center().y - px(18), px(64), px(36)};
        text_right_center(m_cfg.achievements_on_shelf ? tr(Str::On) : tr(Str::Off), 20, Vec2{sw.x - px(14), r.center().y}, t.ink_muted);
        buttons.push_back({sw, U"", ButtonKind::Secondary, true, kRaShelf, 20, true, m_cfg.achievements_on_shelf});
        y += row_h + gap;
    }
    // The charms beside a running game.
    {
        const RectF r = row(tr(Str::RaCharmsSwitch), !m_ra.has_value());
        const RectF sw{r.x + r.w - px(24 + 64), r.center().y - px(18), px(64), px(36)};
        text_right_center(m_cfg.achievement_charms ? tr(Str::On) : tr(Str::Off), 20, Vec2{sw.x - px(14), r.center().y}, t.ink_muted);
        buttons.push_back({sw, U"", ButtonKind::Secondary, m_ra.has_value(), kRaCharms, 20, true, m_cfg.achievement_charms});
        y += row_h + gap;
    }
    // The Trainer Card: every game's achievements (signed in).
    {
        const RectF r = row(tr(Str::SetTrainerCardRow), !m_ra.has_value());
        button(r.x + r.w - px(24), r, tr(Str::SetOpen), kRaList, m_ra.has_value());
        y += row_h + gap;
    }
    // Subsets: RetroArch loads the bonus sets the account has on; they are chosen on the site.
    {
        const RectF r = row(tr(Str::RaSubsetsRow));
        button(r.x + r.w - px(24), r, tr(Str::RaSubsetsOpen), kRaSubsets, true);
        y += row_h + gap;
    }
    return y;
}

void HostApp::achievements_page_press(int id) {
    switch (id) {
    case kRaSignIn: open_sign_in(); break;
    case kRaSignOut: sign_out(); break;
    case kRaList: open_trainer_card("Settings", RectF{}); break;
    case kRaSubsets: open_ra_page(app::cheevos::kSettingsPageUrl, "Settings"); return;
    case kRaShelf:
        m_cfg.achievements_on_shelf = !m_cfg.achievements_on_shelf;
        save_config();
        PV_LOG("RetroAchievements: progress on the shelf %s", m_cfg.achievements_on_shelf ? "shown" : "hidden");
        break;
    case kRaCharms:
        m_cfg.achievement_charms = !m_cfg.achievement_charms;
        save_config();
        PV_LOG("RetroAchievements: challenges and counts while playing %s", m_cfg.achievement_charms ? "shown" : "hidden");
        break;
    case kRaHardcore:
        if (running() || !m_ra) break;
        m_cfg.achievements_hardcore = !m_cfg.achievements_hardcore;
        save_config();
        PV_LOG("RetroAchievements: %s from the next start", m_cfg.achievements_hardcore ? "hardcore" : "casual");
        break;
    default: break;
    }
}

// --- the achievements view and the unlocks of running games ---------------------------------

const std::vector<app::cheevos::GameAsk>& HostApp::progress_asks() {
    if (m_rp_asks_dirty) {
        m_rp_asks_dirty = false;
        std::vector<std::string> skipped;
        m_rp_asks = app::cheevos::progress_asks(m_games, &skipped);
        for (const std::string& id : skipped) PV_LOG("achievements view: %s left out (its ROM's hash is not known)", id.c_str());
    }
    return m_rp_asks;
}

// The view's file for the signed-in account. A file from before has its unlock dates go now
// (written again without them, tried again later if that fails); a file it cannot read is kept
// aside, or, when even that fails, never written over in this run.
void HostApp::load_rp() {
    bool older = false, aside = false, held = false;
    m_rp_held = false;
    m_rp_rewrite = false;
    m_rp = app::cheevos::load_progress(app::cheevos::progress_file(m_paths.root), m_ra->user, &m_rp_updated, &older, &aside, &held);
    if (aside) PV_LOG("achievements view: its file could not be read (broken or newer); kept aside as achievements.json.bad");
    if (held) {
        m_rp_held = true;
        PV_LOG("achievements view: its file could not be read nor set aside; it is not written in this run");
    }
    if (older) {
        m_rp_rewrite = true;
        if (save_rp()) PV_LOG("achievements view: an older file read; written again without unlock dates");
    }
}

bool HostApp::save_rp() {
    if (!m_ra || m_rp_held) return false;
    std::string err;
    if (app::cheevos::save_progress(app::cheevos::progress_file(m_paths.root), m_rp, m_rp_updated, m_ra->user, &err)) {
        m_rp_rewrite = false;
        return true;
    }
    if (!m_rp_rewrite || m_rp_rewrite_at <= 0) PV_LOG("achievements view: its file not written: %s", err.c_str());
    if (m_rp_rewrite) m_rp_rewrite_at = Scene::Time() + 10.0; // the old dates are still on disk: again later
    return false;
}

void HostApp::forget_progress() {
    m_rp_job.reset();
    m_rp_job_queue = false;
    m_tc_queue.cancel();
    m_tc_auto_asked = 0;
    m_rp.clear();
    m_marks_waiting.clear(); // nothing lands for an account that has gone
    m_mark_land.clear();
    m_rp_updated.clear();
    m_rp_line.clear();
    m_rp_asked_at.clear();
    m_rp_ran.clear();
    m_rp_seen.clear();
    m_rp_dates.clear();
    m_rt_job.reset();
    m_rt_job_game.clear();
    close_session_times();
    m_rp_held = false;
    m_rp_rewrite = false;
    m_rp_job_games.clear();
    m_toasts.clear_unlocks();
    m_bc_unseen = 0;
    m_bc_turn.clear();
    m_bc_slide_from.clear();
    if (!app::cheevos::forget_progress(app::cheevos::progress_file(m_paths.root)))
        PV_LOG("achievements view: its file could not be removed");
}

void HostApp::queue_unlock_toast(app::toast::Toast tt) {
    // It waits for a free place, never takes one; its length goes with its moment.
    tt.kind = app::toast::Kind::Unlock;
    m_toasts.queue_unlock(std::move(tt), [](int n) { return format_str(tr(Str::RaUnlockMany), {Format(n)}).toUTF8(); });
}

// The unlocks a game's session reported since the last look: a toast each, and the view's list.
// True when the list changed.
bool HostApp::take_session_unlocks(Handheld& hh) {
    bool changed = false;
    const std::string game = hh.session->game_id();
    for (const app::cheevos::Unlock& u : hh.session->take_unlocks()) changed = note_unlock(game, hh.game, u) || changed;
    return changed;
}

// One unlock a game reported: kept in the list (its time held for this run only) and a toast with its badge, its moment
// (plain, hardcore, upgraded, the game beaten, completed or mastered) told by what the list held before.
bool HostApp::note_unlock(const std::string& game, int game_index, const app::cheevos::Unlock& u) {
    if (!m_ra) return false; // signed out since: nothing of it is shown or kept
    namespace mo = app::moments;
    const app::cheevos::GameProgress* held = nullptr;
    for (const auto& g : m_rp)
        if (g.game == game) held = &g;
    const mo::Before before = mo::before_unlock(held, u.id);
    const uint64 seq = ++m_rp_seq;
    m_rp_seen.push_back({seq, {game, u}});
    m_rp_ran[game] = seq;
    // Its time is held in memory for this run only (never written).
    m_rp_dates.seen(game, u.id, u.hardcore, before.listed && before.unlocked, before.listed && before.hardcore, platform::timestamp_human());
    bool changed = app::cheevos::apply_unlock(m_rp, game, u);
    const String title = game_index >= 0 && game_index < (int)m_games.size() ? u8(m_games[game_index].game.title) : String();
    // The toast: the achievement's title, its whole description under it, and the game only when two
    // or more games run (asked as the unlock comes in). No points and no mode: the badge's silver or
    // gold frame says the mode.
    const String detail = m_hh.size() >= 2 ? title : String();
    std::string badge, badge_url, description, subset_kind, subset_name, name = u.title;
    int of = 0, total = 0;
    app::badges::Ribbon after = app::badges::Ribbon::None;
    for (const auto& g : m_rp)
        if (g.game == game) {
            of = g.unlocked();
            total = (int)g.achievements.size();
            after = app::badges::ribbon_of(g);
            if (const app::cheevos::Achievement* a = app::cheevos::find_achievement(g, u.id)) {
                badge = a->badge;
                badge_url = app::badges::badge_url(*a, m_opts.mute && !m_opts.achievements_server.empty());
                description = a->description;
                if (name.empty()) name = a->title;
            }
            // An unlock of a subset: its tag on the toast, and the subset's own count on the bar (never the game's).
            if (const app::cheevos::Subset* sub = app::cheevos::subset_of(g, u.id)) {
                subset_kind = tr(subset_kind_str(sub->type)).toUTF8();
                subset_name = sub->title;
                of = sub->unlocked();
                total = (int)sub->achievements.size();
            }
        }
    // A subset's unlock never celebrates the game: the game's ribbon does not move by it.
    const mo::Moment moment = mo::moment_of(before, u.hardcore, after);
    // A game beaten, completed or mastered: its mark lands on the shelf the next time the Library shows.
    if (moment == mo::Moment::Beaten || moment == mo::Moment::Completed || moment == mo::Moment::Mastered)
        app::marks::note_reached(m_marks_waiting, game, after);
    app::toast::Toast tt{0, app::toast::Kind::Unlock, format_str(tr(Str::RaUnlockToast), {u8(name)}).toUTF8(), detail.toUTF8(),
                         mo::toast_length(moment, (int)m_toasts.waiting.size())};
    tt.badge = badge;
    tt.description = description;
    tt.badge_url = badge_url;
    tt.hardcore = u.hardcore;
    tt.of = of;
    tt.total = total;
    tt.moment = (int)moment;
    tt.celebration = mo::celebrates(moment);
    tt.game = game;
    tt.subset_kind = subset_kind;
    tt.subset_name = subset_name;
    if (moment == mo::Moment::Upgrade) {
        tt.detail = format_str(tr(Str::BcToastUpgrade), {title}).toUTF8();
        tt.of = tt.total = 0; // the count does not move
    } else if (moment == mo::Moment::Beaten) {
        tt.message2 = tt.message;
        tt.detail2 = format_str(tr(Str::BcToastBeaten), {title}).toUTF8();
    } else if (moment == mo::Moment::Completed || moment == mo::Moment::Mastered) {
        tt.message2 = format_str(tr(moment == mo::Moment::Mastered ? Str::BcToastMastered : Str::BcToastCompleted), {title}).toUTF8();
        tt.detail2 = format_str(tr(Str::BcToastAll), {Format(of), Format(total)}).toUTF8();
    }
    queue_unlock_toast(std::move(tt));
    if (!m_bc_open) m_bc_unseen++;
    // The panel shows it: the row's badge turns over in place (and in Newest first it rises to the top);
    // one earned again in hardcore turns silver to gold; the same unlock again does nothing.
    const bool fresh = !before.listed || !before.unlocked;
    const bool upgrade = before.listed && before.unlocked && !before.hardcore && u.hardcore;
    if (fresh || upgrade) m_bc_turn[u.id] = {g_ui.clock, upgrade};
    if (m_bc_open && (fresh || upgrade)) {
        m_bc_slide_t = 0;
        m_bc_slide_from = m_bc_row_y;
        PV_LOG("achievements panel: the row of %u turns over in place (%s)", (unsigned)u.id, m_bc_beside ? "beside the games" : "open");
    }
    PV_LOG("achievement toast queued: %u (%s%s, %s%s%s%s)", (unsigned)u.id, u.hardcore ? "hardcore" : "softcore", badge.empty() ? "" : ", with its badge",
           mo::moment_name(moment), subset_name.empty() ? "" : ", subset '", subset_name.c_str(), subset_name.empty() ? "" : "'");
    return changed;
}

void HostApp::poll_progress() {
    using app::cheevos::FetchResult;
    // What the games with the account report: a toast each, and the view's list follows.
    bool changed = false;
    for (auto& h : m_hh) {
        if (!h->session) continue;
        const bool finished = h->session->finished();
        changed = take_session_unlocks(*h) || changed;
        if (finished && !h->ra_end_seen) {
            changed = take_session_unlocks(*h) || changed; // the last ones, written as it ended
            h->ra_end_seen = true;
            if (m_ra && app::copies::copy_gets_account(h->copy)) m_rp_ran[h->session->game_id()] = ++m_rp_seq; // a second copy played without
            m_played_rev++; // its saves' last play moved (the Trainer Card's Recent)
        }
    }
    if (changed && m_ra) save_rp();
    // A rewrite without the old unlock dates that failed: tried again now and then.
    if (m_rp_rewrite && m_ra && Scene::Time() >= m_rp_rewrite_at) save_rp();
    // The waiting unlocks show as places free up (m_toasts.step), each with its chime.

    poll_session_times();
    // The Trainer Card's queue: its next game once no look is on its way.
    tc_next_look();
    if (!m_rp_job || !m_rp_job->done()) return;
    app::cheevos::ProgressReply r = m_rp_job->reply();
    m_rp_job.reset();
    PV_LOG("achievements view: answer %d (%s)", (int)r.result, r.detail.c_str());
    // One game of the queue answered: it moves on, asks again after the shared pause, or stops.
    bool queue_done = false;
    if (std::exchange(m_rp_job_queue, false) && m_tc_queue.active()) {
        for (const auto& g : r.games) m_tc_failed += g.failed ? 1 : 0;
        using Step = app::card::RefreshQueue::Step;
        const Step step = m_tc_queue.answered(r.result);
        if (step == Step::Again) PV_LOG("achievements view: asked to slow down; %s again after the pause", m_rp_job_games.empty() ? "" : m_rp_job_games[0].c_str());
        if (step == Step::Stop) {
            queue_done = true;
            PV_LOG("achievements view: the look ended (%d of %d game(s) asked%s)", m_tc_queue.done(), m_tc_queue.total(),
                   m_tc_queue.stopped_by() == FetchResult::Ok ? "" : ", stopped early");
        }
    }
    if (r.result == FetchResult::Cancelled || !m_ra) return;
    if (r.result == FetchResult::Refused) {
        // The same as a refused sign-in in a game's log: Sign in again (the view says so too).
        if (!m_ra_refused) {
            m_ra_refused = true;
            PV_LOG("RetroAchievements: the saved sign-in was refused; Sign in again shown");
            if (m_modal != Modal::TrainerCard) show_toast(tr(Str::RaRefusedLine));
        }
        m_rp_line = tr(Str::RaRefusedLine);
        m_rp_line_warn = true;
        return;
    }
    // What was read goes in, also when the look ended early; unlocks seen since it began go on top.
    std::vector<app::cheevos::SeenUnlock> since;
    for (const auto& [seq, seen] : m_rp_seen)
        if (seq > m_rp_job_seq) since.push_back(seen);
    int read_ok = 0, failed = 0;
    for (const auto& g : r.games) (g.failed ? failed : read_ok)++;
    for (const auto& g : r.games)
        if (!g.failed)
            if (const auto it = m_rp_ran.find(g.game); it != m_rp_ran.end() && it->second <= m_rp_job_seq) m_rp_ran.erase(it);
    const std::vector<app::cheevos::GameProgress> held_before = m_rp;
    app::cheevos::merge_progress(m_rp, std::move(r.games), since, platform::timestamp_human().substr(0, 10));
    // A level the service shows for the first time (reached on another device) lands on the shelf too.
    app::marks::note_raised(m_marks_waiting, held_before, m_rp);
    // A look that took too long or was asked to slow down is not offline.
    const bool was_offline = m_bc_offline;
    m_bc_offline = r.result == FetchResult::Offline || r.result == FetchResult::Secure;
    if (was_offline && !m_bc_offline && m_bc_fetch) { // reached again: the pictures that failed are asked again
        m_bc_fetch->forget_failures();
        m_bc_want_sig.clear();
        m_tc_want_sig.clear();
    }
    m_rp_seen.erase(std::remove_if(m_rp_seen.begin(), m_rp_seen.end(), [&](const auto& e) { return e.first <= m_rp_job_seq; }), m_rp_seen.end());
    if (read_ok > 0) m_rp_updated = platform::timestamp_human();
    m_rp_line.clear();
    m_rp_line_warn = true;
    switch (r.result) {
    case FetchResult::Ok:
        if (failed > 0) m_rp_line = tr(r.game_failure == FetchResult::TooLong ? Str::RaListTooLong : Str::RaListSomeFailed);
        if (queue_done && m_tc_failed > 0) m_rp_line = tr(Str::RaListSomeFailed);
        break;
    case FetchResult::Busy: m_rp_line = tr(Str::TcSlowDown); break;
    case FetchResult::Offline: m_rp_line = tr(Str::RaListOffline); break;
    case FetchResult::Secure: m_rp_line = tr(Str::RaListSecure); break;
    case FetchResult::TimedOut: m_rp_line = tr(Str::RaListTimedOut); break;
    case FetchResult::TooLong: m_rp_line = tr(Str::RaListTooLong); break;
    default: m_rp_line = tr(Str::RaListServer); break;
    }
    save_rp();
}

// A game the player started in this run, once RetroArch has made its own session start with the
// service: one session start of ours for that game, for its unlock times (held in memory for this
// run only). Never for any other game, and never twice for one session.
// The account changed or went: no running game asks any more (they started with the other one).
void HostApp::close_session_times() {
    for (auto& h : m_hh)
        if (h->session) h->ra_times_asked = true;
}

void HostApp::poll_session_times() {
    if (m_rt_job && m_rt_job->done()) {
        app::cheevos::SessionTimesReply r = m_rt_job->reply();
        m_rt_job.reset();
        PV_LOG("unlock times: %s answered %d (%s)", m_rt_job_game.c_str(), (int)r.result, r.detail.c_str());
        if (m_ra && r.result == app::cheevos::FetchResult::Ok) {
            if (r.times.dated) m_rp_dates.set_service(m_rt_job_game, r.times);
            else PV_LOG("unlock times: %s: the answer had no times; no dates shown", m_rt_job_game.c_str());
        } else if (m_ra && r.result == app::cheevos::FetchResult::Refused && !m_ra_refused) {
            m_ra_refused = true;
            PV_LOG("RetroAchievements: the saved sign-in was refused; Sign in again shown");
            show_toast(tr(Str::RaRefusedLine));
        }
        m_rt_job_game.clear();
    }
    if (m_rt_job) return; // one at a time
    if (m_opts.mute && m_opts.achievements_server.empty()) return; // a muted run asks only its pretend service
    const bool test_server = m_opts.mute;
    for (auto& h : m_hh) {
        if (!h->session || h->ra_times_asked) continue;
        app::dates::StartedGame s;
        s.game = h->session->game_id();
        const app::cheevos::GameLoaded loaded = h->session->ra_loaded();
        s.ra_id = loaded.ra_id;
        s.hardcore = loaded.hardcore;
        s.session_account = loaded.ra_id != 0; // only a game with the account reads that line
        s.started_user = h->session->started_user();
        if (test_server && h->ra_test_loaded != 0) s.ra_id = h->ra_test_loaded, s.session_account = true, s.started_user = h->ra_test_user;
        s.running = !h->session->finished() && !h->session->turn_off_requested();
        if (s.ra_id == 0) continue;
        h->ra_times_asked = true; // once a session, whatever the answer
        if (!app::dates::may_ask(s, m_ra ? &m_ra->user : nullptr, m_ra_refused)) {
            PV_LOG("unlock times: %s not asked (signed out, refused, another account or no longer running)", s.game.c_str());
            continue;
        }
        std::string md5;
        for (const auto& a : progress_asks())
            if (a.game == s.game) md5 = a.md5;
        const std::string url = test_server ? m_opts.achievements_server : std::string(app::cheevos::kLoginUrl);
        m_rt_job = std::make_unique<app::cheevos::SessionTimesJob>(url, *m_ra, s.ra_id, s.hardcore, md5);
        m_rt_job_game = s.game;
        PV_LOG("unlock times: asking for %s (game %u, %s), started in this run", s.game.c_str(), (unsigned)s.ra_id,
               s.hardcore ? "hardcore" : "softcore");
        return;
    }
}

// The first run's RetroAchievements step: the pitch, Sign in (the sign-in card, over the step),
// Create a free account (the site), and Skip for now; once signed in, the account and the subsets
// note, and Next. Never blocks: Skip is there whatever happened (offline, a wrong password).
void HostApp::draw_achievements_step(const RectF& body, const RectF& primary_slot, bool keys, bool* leave) {
    namespace ob = app::onboard;
    const Theme& t = T();
    const double x = body.x + px(40), w = body.w - px(80);
    const ob::RaView view = ob::ra_view(m_ra.has_value() && !m_ra_refused, m_ra_job != nullptr, !m_onb_ra_line.isEmpty());
    text_box(tr(Str::RaStepBody), 24, RectF{x, body.y + px(26), w, px(110)}, t.ink);

    enum { kPrimary = 1, kCreate, kSkip, kSubsets };
    std::vector<UiButton> buttons;
    const String primary = ob::ra_primary(view) == ob::RaPrimary::Next ? tr(Str::OnboardNext)
                           : view == ob::RaView::SigningIn               ? tr(Str::RaPillSigningIn)
                                                                         : tr(Str::RaSignInButton);
    const double pw = std::max(pill_width(primary, 24, 40), px(180));
    const RectF pr{primary_slot.x + primary_slot.w - pw, primary_slot.y, pw, primary_slot.h};
    m_step_primary_x = pr.x;

    double y = body.y + px(150);
    if (view == ob::RaView::SignedIn) {
        // The account: its initial in a circle (as on the Trainer Card) and its name.
        const String name = u8(m_ra->user);
        const Vec2 ac{x + px(28), y + px(28)};
        Circle{ac, px(28)}.draw(t.accent);
        text_center(name.substr(0, 1).uppercased(), 26, ac, t.accent_ink);
        text_fit(tr(Str::RaStepSignedIn).replaced(U"{}", name), 26, 16, Vec2{ac.x + px(44), ac.y}, w - px(72), t.ink);
        // The subsets note, with its button to the account's settings on the site.
        const RectF box{x, y + px(72), w, px(178)};
        box.rounded(px(16)).draw(t.surface_alt);
        text(tr(Str::RaSubsetsNoteTitle), 20, Vec2{box.x + px(20), box.y + px(14)}, t.ink);
        text_box(tr(Str::RaSubsetsNote), 18, RectF{box.x + px(20), box.y + px(46), box.w - px(40), px(52)}, t.ink_muted);
        const String open = tr(Str::RaSubsetsOpen) + U" ↗";
        buttons.push_back({RectF{box.x + px(20), box.y + box.h - px(48 + 16), pill_width(open, 18, 24), px(48)}, open,
                           ButtonKind::Secondary, true, kSubsets, 18});
    } else {
        // The line for "Signing in…" or the last error only when there is one: else the link sits under the pitch.
        if (view == ob::RaView::SigningIn) text(tr(Str::RaPillSigningIn), 20, Vec2{x, y}, t.ink_muted);
        else if (view == ob::RaView::Failed) text_box(m_onb_ra_line, 20, RectF{x, y - px(4), w, px(52)}, t.warning_text);
        else y -= px(56);
        const String create = tr(Str::RaStepCreate) + U" ↗";
        // Every button stays usable while a request is out (the card covers the step then), so the focus
        // never jumps to another one under the card.
        UiButton link{RectF{x - px(6), y + px(56), text_width(create, 22) + px(12), px(44)}, create, ButtonKind::Secondary, true, kCreate, 22};
        link.link = true;
        buttons.push_back(link);
        const String skip = tr(Str::RaStepSkip);
        const RectF k{x, y + px(124), pill_width(skip, 20, 26), px(52)};
        buttons.push_back({k, skip, ButtonKind::Secondary, true, kSkip, 20});
        text_box(tr(Str::RaStepLater), 18, RectF{x, k.y + k.h + px(10), w, px(56)}, t.ink_muted);
    }
    buttons.push_back({pr, primary, ButtonKind::Primary, true, kPrimary, 24}); // a press while signing in does nothing
    if (m_step_focus == 0) m_step_focus = kPrimary;
    const int pressed = run_buttons(buttons, m_step_focus, keys);
    if (pressed == kSubsets) {
        open_ra_page(app::cheevos::kSettingsPageUrl, "the achievements step's subsets note");
        return;
    }
    const ob::RaPress press = pressed == kCreate ? ob::RaPress::CreateAccount : pressed == kSkip ? ob::RaPress::Skip : ob::RaPress::Primary;
    if (pressed < 0) return;
    switch (ob::ra_action(view, press)) {
    case ob::RaAction::OpenSignIn: open_sign_in(); break;
    case ob::RaAction::OpenCreatePage: open_ra_page(ob::kCreateAccountUrl, "the achievements step's Create a free account"); break;
    case ob::RaAction::Leave:
        PV_LOG("achievements step: %s", view == ob::RaView::SignedIn ? "Next (signed in)" : "skipped for now");
        if (view != ob::RaView::SignedIn && m_ra_job) clear_sign_in_card(); // a request still out is dropped
        *leave = true;
        break;
    case ob::RaAction::None: break;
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
