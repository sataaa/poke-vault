// RetroAchievements in the UI: the block on the Game runtime page (status, Sign in / Sign out,
// hardcore or casual), the sign-in card and what a game started now plays with. The password
// lives in the card's field until it is sent, and is cleared from the app's buffers then (or
// when the card goes, by any way); no line written to the log names the password, the token or
// the account.
#include "../app/BadgeCase.hpp"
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
    if (m_ra) m_rp = app::cheevos::load_progress(app::cheevos::progress_file(m_paths.root), m_ra->user, &m_rp_updated, &m_rp_early);
    else forget_progress();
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

app::cheevos::SignInMark HostApp::sign_in_mark() const { return app::cheevos::sign_in_mark(m_ra.has_value(), m_ra_refused, m_ra_signing_out); }

// The RetroAchievements block on the Game runtime page; a refused sign-in opens its card there.
void HostApp::open_sign_in_mark() {
    const app::cheevos::SignInMark mark = sign_in_mark();
    if (mark == app::cheevos::SignInMark::None) return;
    PV_LOG("RetroAchievements mark pressed (%s): the Game runtime page at its block", mark == app::cheevos::SignInMark::Refused ? "sign-in refused" : "signed in");
    g_ui.play(Sfx::Tick);
    m_rt_at_ra = true;
    m_rt_return_row = kSettingsAchievementsRow;
    open_runtime_page();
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
    const String tip = refused ? tr(Str::RaBadgeRefused) : tr(Str::RaBadgeSignedIn).replaced(U"{}", u8(m_ra->user));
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
    if (m_modal == Modal::Achievements) m_modal = Modal::None;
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
            m_rp_early.clear();
            m_rp = app::cheevos::load_progress(app::cheevos::progress_file(m_paths.root), m_ra->user, &m_rp_updated, &m_rp_early);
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
        const String list = tr(Str::RaList), out = tr(Str::RaSignOut);
        const RectF lb{right - pill_width(list, 20, 26), r.center().y - px(26), pill_width(list, 20, 26), px(52)};
        buttons.push_back({lb, list, ButtonKind::Secondary, true, kRaList, 20});
        const RectF ob{lb.x - px(12) - pill_width(out, 20, 26), r.center().y - px(26), pill_width(out, 20, 26), px(52)};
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
    if (m_ra) line = games_on ? tr(Str::RtGamesRunning) : m_cfg.achievements_hardcore ? tr(Str::RaHardcoreLine) : tr(Str::RaSoftcoreLine);
    if (m_ra && m_ra_refused) line = tr(Str::RaRefusedLine);
    if (m_ra_signing_out) line = tr(Str::RaErrForget);
    text_left_center(line, 18, Vec2{x0 + px(8), y + px(16)}, t.ink_muted);
    // Settings' "Show progress on the shelf", on a line of its own (signed in or not: it also hides the grey strips).
    y += px(44);
    const String shelf = tr(Str::RaShelfSwitch);
    text_left_center(shelf, 20, Vec2{x0 + px(8), y + px(18)}, t.ink);
    const RectF sw{x0 + px(8) + text_width(shelf, 20) + px(16), y, px(64), px(36)};
    buttons.push_back({sw, U"", ButtonKind::Secondary, true, kRaShelf, 20, true, m_cfg.achievements_on_shelf});
    return y + px(40);
}

void HostApp::achievements_page_press(int id) {
    switch (id) {
    case kRaSignIn: open_sign_in(); break;
    case kRaSignOut: sign_out(); break;
    case kRaList: open_achievement_list(); break;
    case kRaShelf:
        m_cfg.achievements_on_shelf = !m_cfg.achievements_on_shelf;
        save_config();
        PV_LOG("RetroAchievements: progress on the shelf %s", m_cfg.achievements_on_shelf ? "shown" : "hidden");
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

namespace {

// A check mark, drawn (no font glyph needed).
void check_mark(const Vec2& c, double r, const ColorF& color) {
    const Vec2 a = c + Vec2{-r * 0.45, 0.0}, b = c + Vec2{-r * 0.1, r * 0.36}, d = c + Vec2{r * 0.5, -r * 0.36};
    Line{a, b}.draw(LineStyle::RoundCap, r * 0.24, color);
    Line{b, d}.draw(LineStyle::RoundCap, r * 0.24, color);
}

} // namespace

const std::vector<app::cheevos::GameAsk>& HostApp::progress_asks() {
    if (m_rp_asks_dirty) {
        m_rp_asks_dirty = false;
        std::vector<std::string> skipped;
        m_rp_asks = app::cheevos::progress_asks(m_games, &skipped);
        for (const std::string& id : skipped) PV_LOG("achievements view: %s left out (its ROM's hash is not known)", id.c_str());
    }
    return m_rp_asks;
}

void HostApp::forget_progress() {
    m_rp_job.reset();
    m_rp.clear();
    m_marks_waiting.clear(); // nothing lands for an account that has gone
    m_mark_land.clear();
    m_rp_updated.clear();
    m_rp_line.clear();
    m_rp_logged.clear();
    m_rp_asked_at.clear();
    m_rp_ran.clear();
    m_rp_seen.clear();
    m_rp_early.clear();
    m_rp_job_games.clear();
    m_toasts.clear_unlocks();
    m_bc_unseen = 0;
    m_bc_turn.clear();
    m_bc_slide_from.clear();
    if (!app::cheevos::forget_progress(app::cheevos::progress_file(m_paths.root)))
        PV_LOG("achievements view: its file could not be removed");
}

void HostApp::open_achievement_list() {
    if (!m_ra || m_ra_refused) return;
    m_modal = Modal::Achievements;
    m_modal_t = 0;
    m_rp_focus = 0;
    m_rp_sel = std::clamp(m_rp_sel, 0, std::max(0, (int)progress_asks().size() - 1));
    m_rp_list_sc.s.jump(0);
    m_rp_logged.clear();
    PV_LOG("achievements view opened");
    m_rp_auto = true; // poll_progress asks once the shelf's games are known
}

void HostApp::refresh_progress(bool all) {
    if (!m_ra || m_rp_job) return;
    m_rp_line_warn = true;
    if (m_ra_refused) {
        m_rp_line = tr(Str::RaRefusedLine);
        return;
    }
    const std::vector<app::cheevos::GameAsk>& asks = progress_asks();
    if (asks.empty()) { // the view says to put games on the shelf
        m_rp_line.clear();
        return;
    }
    // An unattended run never asks the real service: only the checks' pretend one, on this PC.
    std::string url = app::cheevos::kLoginUrl;
    if (m_opts.mute) {
        if (m_opts.achievements_server.empty()) {
            PV_LOG("achievements view: not asked (a muted run asks only a pretend service)");
            m_rp_line = tr(Str::RaListNotAskedRun);
            m_rp_line_warn = false;
            return;
        }
        url = m_opts.achievements_server;
    }
    // Every game on Refresh; otherwise those that may have changed: never read, another ROM, not
    // read last time, or played since. None asked again within a minute (10 s on Refresh).
    const double now = Scene::Time(), gap = all ? 10.0 : 60.0;
    std::vector<app::cheevos::GameAsk> want;
    for (const auto& a : asks) {
        const auto held = std::find_if(m_rp.begin(), m_rp.end(), [&](const auto& g) { return g.game == a.game; });
        const bool changed = all || m_rp_updated.empty() || held == m_rp.end() || held->md5 != a.md5 || held->failed || m_rp_ran.count(a.game);
        const auto at = m_rp_asked_at.find(a.game);
        if (changed && (at == m_rp_asked_at.end() || now - at->second >= gap)) want.push_back(a);
    }
    if (want.empty()) {
        if (all) {
            m_rp_line = tr(Str::RaListJustAsked);
            m_rp_line_warn = false;
        }
        PV_LOG("achievements view: nothing to ask (%s)", all ? "asked a moment ago" : "nothing changed");
        return;
    }
    std::string names;
    m_rp_job_games.clear();
    for (const auto& a : want) {
        names += (names.empty() ? "" : ",") + a.game;
        m_rp_asked_at[a.game] = now;
        m_rp_job_games.push_back(a.game);
    }
    PV_LOG("achievements view: asking%s about %zu game(s): %s", m_opts.mute ? " the checks' pretend service" : " RetroAchievements",
           want.size(), names.c_str());
    m_rp_line.clear();
    m_rp_job_seq = m_rp_seq;
    m_rp_job = std::make_unique<app::cheevos::ProgressJob>(url, *m_ra, std::move(want));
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

// One unlock a game reported: kept in the list (dated now) and a toast with its badge, its moment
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
    const std::string now = platform::timestamp_human();
    bool changed = app::cheevos::apply_unlock(m_rp, game, u, now);
    // No list of the game yet (before its first look): the moment is kept and dated once it comes.
    if (!changed && app::cheevos::keep_early(m_rp_early, m_rp, game, u, now)) changed = true;
    const String title = game_index >= 0 && game_index < (int)m_games.size() ? u8(m_games[game_index].game.title) : String();
    const String mode = tr(u.hardcore ? Str::BcHardcore : Str::BcSoftcore);
    String detail = format_str(U"{0} · {1}", {title, mode});
    std::string badge;
    int of = 0, total = 0;
    uint32_t pts = 0;
    app::badges::Ribbon after = app::badges::Ribbon::None;
    for (const auto& g : m_rp)
        if (g.game == game) {
            of = g.unlocked();
            total = (int)g.achievements.size();
            pts = g.points_unlocked();
            after = app::badges::ribbon_of(g);
            for (const auto& a : g.achievements)
                if (a.id == u.id) {
                    detail = a.points == 1 ? format_str(tr(Str::BcToastDetailOne), {title, mode})
                                           : format_str(tr(Str::BcToastDetail), {title, Format(a.points), mode});
                    badge = a.badge;
                }
        }
    const mo::Moment moment = mo::moment_of(before, u.hardcore, after);
    // A game beaten, completed or mastered: its mark lands on the shelf the next time the Library shows.
    if (moment == mo::Moment::Beaten || moment == mo::Moment::Completed || moment == mo::Moment::Mastered)
        app::marks::note_reached(m_marks_waiting, game, after);
    app::toast::Toast tt{0, app::toast::Kind::Unlock, format_str(tr(Str::RaUnlockToast), {u8(u.title)}).toUTF8(), detail.toUTF8(),
                         mo::toast_length(moment, (int)m_toasts.waiting.size())};
    tt.badge = badge;
    tt.hardcore = u.hardcore;
    tt.of = of;
    tt.total = total;
    tt.moment = (int)moment;
    tt.celebration = mo::celebrates(moment);
    tt.game = game;
    if (moment == mo::Moment::Upgrade) {
        tt.detail = format_str(tr(Str::BcToastUpgrade), {title}).toUTF8();
        tt.of = tt.total = 0; // the count does not move
    } else if (moment == mo::Moment::Beaten) {
        tt.message2 = tt.message;
        tt.detail2 = format_str(tr(Str::BcToastBeaten), {title}).toUTF8();
    } else if (moment == mo::Moment::Completed || moment == mo::Moment::Mastered) {
        tt.message2 = format_str(tr(moment == mo::Moment::Mastered ? Str::BcToastMastered : Str::BcToastCompleted), {title}).toUTF8();
        tt.detail2 = format_str(tr(Str::BcToastAll), {Format(of), Format(total), Format(pts)}).toUTF8();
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
    PV_LOG("achievement toast queued: %u (%s%s, %s)", (unsigned)u.id, u.hardcore ? "hardcore" : "softcore", badge.empty() ? "" : ", with its badge",
           mo::moment_name(moment));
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
            if (m_ra) m_rp_ran[h->session->game_id()] = ++m_rp_seq;
        }
    }
    if (changed && m_ra) {
        std::string err;
        if (!app::cheevos::save_progress(app::cheevos::progress_file(m_paths.root), m_rp, m_rp_updated, m_ra->user, &err, &m_rp_early))
            PV_LOG("achievements view: its file not written: %s", err.c_str());
    }
    // The waiting unlocks show as places free up (m_toasts.step), each with its chime.

    // The view just opened: it asks about what may have changed, once the shelf's games are known.
    if (m_rp_auto && m_modal == Modal::Achievements && !m_rp_job && !progress_asks().empty()) {
        m_rp_auto = false;
        refresh_progress(false);
    }
    if (m_modal != Modal::Achievements) m_rp_auto = false;

    if (!m_rp_job || !m_rp_job->done()) return;
    app::cheevos::ProgressReply r = m_rp_job->reply();
    m_rp_job.reset();
    PV_LOG("achievements view: answer %d (%s)", (int)r.result, r.detail.c_str());
    if (r.result == FetchResult::Cancelled || !m_ra) return;
    if (r.result == FetchResult::Refused) {
        // The same as a refused sign-in in a game's log: Sign in again (the view says so too).
        if (!m_ra_refused) {
            m_ra_refused = true;
            PV_LOG("RetroAchievements: the saved sign-in was refused; Sign in again shown");
            if (m_modal != Modal::Achievements) show_toast(tr(Str::RaRefusedLine));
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
    const std::string now = platform::timestamp_human();
    const std::vector<app::cheevos::GameProgress> held_before = m_rp;
    app::cheevos::merge_progress(m_rp, std::move(r.games), since, now);
    // A level the service shows for the first time (reached on another device) lands on the shelf too.
    app::marks::note_raised(m_marks_waiting, held_before, m_rp);
    app::cheevos::apply_early(m_rp_early, m_rp, now);
    // A look that took too long or was asked to slow down is not offline.
    const bool was_offline = m_bc_offline;
    m_bc_offline = r.result == FetchResult::Offline || r.result == FetchResult::Secure;
    if (was_offline && !m_bc_offline && m_bc_fetch) { // reached again: the pictures that failed are asked again
        m_bc_fetch->forget_failures();
        m_bc_want_sig.clear();
    }
    m_rp_seen.erase(std::remove_if(m_rp_seen.begin(), m_rp_seen.end(), [&](const auto& e) { return e.first <= m_rp_job_seq; }), m_rp_seen.end());
    if (read_ok > 0) m_rp_updated = platform::timestamp_human();
    m_rp_line.clear();
    m_rp_line_warn = true;
    switch (r.result) {
    case FetchResult::Ok:
        if (failed > 0) m_rp_line = tr(r.game_failure == FetchResult::TooLong ? Str::RaListTooLong : Str::RaListSomeFailed);
        break;
    case FetchResult::Offline: m_rp_line = tr(Str::RaListOffline); break;
    case FetchResult::Secure: m_rp_line = tr(Str::RaListSecure); break;
    case FetchResult::TimedOut: m_rp_line = tr(Str::RaListTimedOut); break;
    case FetchResult::TooLong: m_rp_line = tr(Str::RaListTooLong); break;
    default: m_rp_line = tr(Str::RaListServer); break;
    }
    std::string err;
    if (!app::cheevos::save_progress(app::cheevos::progress_file(m_paths.root), m_rp, m_rp_updated, m_ra->user, &err, &m_rp_early))
        PV_LOG("achievements view: its file not written: %s", err.c_str());
}

void HostApp::draw_achievement_list_modal(double scale) {
    using app::cheevos::GameProgress;
    const Theme& t = T();
    const double W = page_w(), H = page_h();
    const RectF card{W / 2 - px(560), H / 2 - px(330), px(1120), px(660)};
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const RectF body = card_with_header(card, tr(Str::RaRow), tr(Str::RaListTitle), t.accent);
    const double x = body.x + px(40), w = body.w - px(80);

    // The shelf's games, each with what the service said of it (none: not asked yet).
    struct Row {
        String name;
        std::string game;
        const GameProgress* p = nullptr;
    };
    std::vector<Row> rows;
    for (const auto& a : progress_asks()) {
        Row row;
        row.game = a.game;
        const int gi = game_index(a.game);
        row.name = gi >= 0 ? u8(m_games[gi].game.title) : u8(a.game);
        for (const auto& g : m_rp)
            if (g.game == a.game && g.md5 == a.md5) row.p = &g;
        rows.push_back(row);
    }
    m_rp_sel = std::clamp(m_rp_sel, 0, std::max(0, (int)rows.size() - 1));

    String line;
    bool warn = false;
    if (m_ra_refused) line = tr(Str::RaRefusedLine), warn = true;
    else if (m_rp_job) line = tr(Str::RaListUpdating);
    else if (!m_rp_line.isEmpty()) line = m_rp_line, warn = m_rp_line_warn;
    else if (!m_rp_updated.empty()) line = format_str(tr(Str::RaListUpdated), {u8(m_rp_updated)});
    else line = tr(Str::RaListNever);
    text_fit(line, 20, 14, Vec2{x, body.y + px(28)}, w, warn ? t.warning_text : t.ink_muted);

    // Keys: Left/Right/Tab move between the games, the list and the buttons; Up/Down pick a game
    // or scroll the list; Page Up/Down scroll the list; Enter presses; Esc closes.
    const String action = m_ra_refused ? tr(Str::RaSignInAgain) : tr(Str::RaListRefresh), close = tr(Str::Close);
    bool do_action = false, do_close = false;
    const double list_row = 76;
    const double top = body.y + px(58), bottom = card.y + card.h - px(32 + 68 + 18);
    const RectF lv{x, top, px(390), bottom - top};
    const RectF rv{lv.x + lv.w + px(24), top, w - lv.w - px(24), bottom - top};
    if (m_modal_t > 0) {
        const int before = m_rp_sel;
        if (nav_right() || (KeyTab.down() && !KeyShift.pressed())) m_rp_focus = std::min(3, m_rp_focus + 1);
        if (nav_left() || (KeyTab.down() && KeyShift.pressed())) m_rp_focus = std::max(0, m_rp_focus - 1);
        const bool down = nav_down(), up = nav_up();
        if (m_rp_focus == 0) {
            if (down) m_rp_sel = std::max(0, std::min((int)rows.size() - 1, m_rp_sel + 1));
            if (up) m_rp_sel = std::max(0, m_rp_sel - 1);
        } else if (m_rp_focus == 1) {
            if (down) m_rp_list_sc.s.scroll_to(m_rp_list_sc.s.settled() + list_row, g_ui.animations);
            if (up) m_rp_list_sc.s.scroll_to(std::max(0.0, m_rp_list_sc.s.settled() - list_row), g_ui.animations);
        } else if (up || down) {
            m_rp_focus = 0;
        }
        if (m_rp_sel != before) {
            m_rp_list_sc.s.jump(0);
            g_ui.play(Sfx::Tick);
        }
        if (KeyPageDown.down()) m_rp_list_sc.s.scroll_to(m_rp_list_sc.s.settled() + rv.h / px(1) * 0.8, g_ui.animations);
        if (KeyPageUp.down()) m_rp_list_sc.s.scroll_to(std::max(0.0, m_rp_list_sc.s.settled() - rv.h / px(1) * 0.8), g_ui.animations);
        if (nav_enter() && m_rp_focus == 2) do_action = true;
        if (nav_enter() && m_rp_focus == 3) do_close = true;
        if (nav_back()) do_close = true;
    }

    if (rows.empty()) {
        text_box(tr(Str::RaListNoGames), 22, RectF{x, top + px(20), w, px(80)}, t.ink);
    } else {
        // The games, on the left.
        const double game_row = 92;
        const double lv_h = lv.h / px(1);
        const double lmax = std::max(0.0, rows.size() * game_row - lv_h);
        if (m_rp_sel * game_row < m_rp_games_sc.s.settled()) m_rp_games_sc.s.scroll_to(m_rp_sel * game_row, g_ui.animations);
        else if ((m_rp_sel + 1) * game_row > m_rp_games_sc.s.settled() + lv_h)
            m_rp_games_sc.s.scroll_to((m_rp_sel + 1) * game_row - lv_h, g_ui.animations);
        m_rp_games_sc.update(lv, lmax, Axis::Y, game_row, true);
        {
            const Rect old_clip = Graphics2D::GetScissorRect();
            const ScopedRenderStates2D clip_state{RasterizerState::SolidCullNoneScissor};
            Graphics2D::SetScissorRect(lv.asRect());
            for (size_t i = 0; i < rows.size(); i++) {
                const double y = lv.y + px(i * game_row) - px(m_rp_games_sc.offset());
                if (y > lv.y + lv.h || y + px(game_row) < lv.y) continue;
                const RectF r{lv.x + px(4), y + px(5), lv.w - px(20), px(game_row - 10)};
                const RoundRect rr = r.rounded(px(16));
                const bool sel = (int)i == m_rp_sel;
                rr.draw(sel ? t.surface : t.surface_alt);
                if (sel) selection_ring(rr);
                if (sel && m_rp_focus == 0) focus_ring(rr);
                text_fit(rows[i].name, 20, 14, Vec2{r.x + px(18), r.y + px(22)}, r.w - px(36), t.ink);
                const GameProgress* p = rows[i].p;
                String sub = tr(Str::RaListNotAsked);
                double k = 0, kh = 0;
                if (p && p->failed && !p->unlocks_known) sub = tr(Str::RaListGameFailed);
                else if (p && (p->ra_id == 0 || p->achievements.empty())) sub = tr(Str::RaListNoSet);
                else if (p) {
                    const double n = (double)p->achievements.size();
                    k = p->unlocked() / n;
                    kh = p->unlocked_hardcore() / n;
                    sub = format_str(tr(Str::RaListCount), {Format(p->unlocked()), Format(p->achievements.size())});
                }
                const RectF bar{r.x + px(18), r.y + px(44), r.w - px(36), px(8)};
                bar.rounded(bar.h / 2).draw(with_alpha(t.ink_muted, 0.18));
                if (k > 0) RectF{bar.x, bar.y, bar.w * k, bar.h}.rounded(bar.h / 2).draw(t.success);
                if (kh > 0) RectF{bar.x, bar.y, bar.w * kh, bar.h}.rounded(bar.h / 2).draw(t.focus);
                text_fit(sub, 16, 12, Vec2{r.x + px(18), r.y + px(66)}, r.w - px(36), t.ink_muted);
                if (clicked(r) && !m_rp_games_sc.s.held()) {
                    if (m_rp_sel != (int)i) m_rp_list_sc.s.jump(0);
                    m_rp_sel = (int)i;
                    m_rp_focus = 0;
                }
            }
            Graphics2D::SetScissorRect(old_clip);
        }
        edge_fades(lv, Axis::Y, m_rp_games_sc.offset(), lmax, t.surface);

        // The picked game's achievements, on the right.
        const GameProgress* p = rows[m_rp_sel].p;
        if (!p || p->ra_id == 0 || p->achievements.empty()) {
            String why = tr(Str::RaListNoSet);
            if (!p) why = m_rp_job ? tr(Str::RaListUpdating) : tr(Str::RaListNever);
            else if (p->failed && !p->unlocks_known) why = tr(Str::RaListGameFailed);
            text_box(why, 20, RectF{rv.x + px(12), rv.y + px(12), rv.w - px(24), px(80)}, t.ink_muted);
        } else {
            // The game's totals above its list.
            const String totals = format_str(tr(Str::RaListTotals), {Format(p->points_unlocked()), Format(p->points()), Format(p->unlocked_hardcore())});
            text_fit(totals, 18, 13, Vec2{rv.x + px(8), rv.y + px(14)}, rv.w - px(16), t.ink);
            const RectF lst{rv.x, rv.y + px(34), rv.w, rv.h - px(34)};
            const double lst_h = lst.h / px(1);
            const double max = std::max(0.0, p->achievements.size() * list_row - lst_h);
            m_rp_list_sc.update(lst, max, Axis::Y, list_row, true);
            if (m_rp_focus == 1) focus_ring(lst.rounded(px(14)));
            const Rect old_clip = Graphics2D::GetScissorRect();
            const ScopedRenderStates2D clip_state{RasterizerState::SolidCullNoneScissor};
            Graphics2D::SetScissorRect(lst.asRect());
            for (size_t i = 0; i < p->achievements.size(); i++) {
                const double y = lst.y + px(i * list_row) - px(m_rp_list_sc.offset());
                if (y > lst.y + lst.h || y + px(list_row) < lst.y) continue;
                const app::cheevos::Achievement& a = p->achievements[i];
                const RectF r{lst.x, y + px(4), lst.w - px(20), px(list_row - 8)};
                r.rounded(px(14)).draw(a.unlocked ? t.surface : t.surface_alt);
                const Vec2 c{r.x + px(30), r.center().y};
                const ColorF mark = a.hardcore ? t.focus : t.success;
                if (a.unlocked) {
                    Circle{c, px(15)}.draw(with_alpha(mark, a.pending ? 0.55 : 1.0));
                    check_mark(c, px(15), t.surface);
                } else {
                    Circle{c, px(14)}.drawFrame(px(2.5), with_alpha(t.ink_muted, 0.6));
                }
                const double tx = c.x + px(30), tw = r.w - (tx - r.x) - px(90);
                text_fit(u8(a.title), 20, 14, Vec2{tx, r.y + px(22)}, tw, a.unlocked ? t.ink : t.ink_muted);
                const String desc = a.pending ? format_str(tr(Str::RaListPendingLine), {u8(a.description)}) : u8(a.description);
                text_fit(desc, 16, 12, Vec2{tx, r.y + px(48)}, tw, t.ink_muted);
                const String pts = Format(a.points);
                const double pw = pill_width(pts, 17, 14);
                const RectF pr{r.x + r.w - px(16) - pw, r.center().y - px(16), pw, px(32)};
                pr.rounded(pr.h / 2).draw(with_alpha(a.unlocked ? mark : t.ink_muted, 0.16));
                text_center(pts, 17, pr.center(), a.unlocked ? t.ink : t.ink_muted);
            }
            Graphics2D::SetScissorRect(old_clip);
            edge_fades(lst, Axis::Y, m_rp_list_sc.offset(), max, t.surface);
            if (max > 0) scrollbar(RectF{lst.x + lst.w - px(12), lst.y, px(10), lst.h}, m_rp_list_sc, lst_h, true);
        }
    }

    // The legend and the buttons.
    const double by = card.y + card.h - px(32 + 68);
    {
        double lx = x;
        for (int hc = 1; hc >= 0; hc--) {
            const Vec2 c{lx + px(10), by + px(34)};
            Circle{c, px(9)}.draw(hc ? t.focus : t.success);
            const String label = tr(hc ? Str::RaListLegendHardcore : Str::RaListLegendSoftcore);
            text_left_center(label, 16, Vec2{c.x + px(16), c.y}, t.ink_muted);
            lx = c.x + px(16) + text_width(label, 16) + px(24);
        }
    }
    const double ow = std::max(pill_width(close, 24, 40), px(160)), aw = pill_width(action, 24, 40);
    const RectF cr{card.x + card.w - px(40) - ow, by, ow, px(68)};
    const RectF ar{cr.x - px(16) - aw, by, aw, px(68)};
    const bool action_on = m_ra_refused || (m_rp_job == nullptr && !rows.empty());
    if (pill_button(ar, action, m_ra_refused ? ButtonKind::Primary : ButtonKind::Secondary, m_rp_focus == 2, action_on)) do_action = true;
    if (pill_button(cr, close, m_ra_refused ? ButtonKind::Secondary : ButtonKind::Primary, m_rp_focus == 3)) do_close = true;

    // For the checks: what the view shows, once each time it changes.
    {
        std::string said = line.toUTF8();
        for (const Row& row : rows) {
            said += "; " + row.game;
            if (!row.p) said += " not asked";
            else if (row.p->failed && !row.p->unlocks_known) said += " not read";
            else if (row.p->ra_id == 0 || row.p->achievements.empty()) said += " no set";
            else {
                int pending = 0;
                for (const auto& a : row.p->achievements) pending += a.pending ? 1 : 0;
                said += " " + std::to_string(row.p->unlocked()) + " of " + std::to_string(row.p->achievements.size()) + " (" +
                        std::to_string(row.p->unlocked_hardcore()) + " hardcore" + (pending ? ", " + std::to_string(pending) + " pending" : "") + ")";
            }
        }
        if (said != m_rp_logged) {
            m_rp_logged = said;
            PV_LOG("achievements view shows: %s", said.c_str());
        }
    }

    if (do_action && action_on) {
        g_ui.play(Sfx::Tick);
        if (m_ra_refused) {
            PV_LOG("achievements view: Sign in again");
            open_sign_in();
            return;
        }
        refresh_progress(true);
    }
    if (do_close) {
        m_modal = Modal::None;
        g_ui.play(Sfx::Tick);
        PV_LOG("achievements view closed");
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
