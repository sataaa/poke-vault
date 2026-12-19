// The Trainer Card: every owned game's achievements in one place, over the page like the Pokédex.
// The side column is the player's card (points, counts, stars, the totals by console); the
// sections are the recent unlocks by day, the games closest to done, the missables still locked
// in games under way, the Hall of Fame and a search across every held set. Any row or card opens
// that game's achievements panel at the achievement. It draws from the lists already held and asks
// the service one game at a time (Refresh all), never all at once.
#include <optional>
#include <unordered_map>

#include "../app/TrainerCard.hpp"
#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"
#include "TipKeys.hpp"

namespace pv::ui {

namespace card = app::card;
using app::cheevos::Achievement;
using app::cheevos::GameProgress;
using app::cheevos::Ribbon;

namespace {

String u8(const std::string& s) { return Unicode::FromUTF8(s); }

// 1240 -> "1,240".
String grouped(int64 n) {
    std::string s = std::to_string(n < 0 ? -n : n), out;
    for (size_t i = 0; i < s.size(); i++) {
        if (i > 0 && (s.size() - i) % 3 == 0) out += ',';
        out += s[i];
    }
    return u8((n < 0 ? "-" : "") + out);
}

// The card's colour by its stars (drawn original: plain, bronze, copper, silver, gold, black).
ColorF tier_colour(card::Tier t, const Theme& th) {
    switch (t) {
    case card::Tier::Bronze: return hex6(0xC08A5A);
    case card::Tier::Copper: return hex6(0xC8683E);
    case card::Tier::Silver: return th.medal_silver;
    case card::Tier::Gold: return th.medal_gold;
    case card::Tier::Black: return hex6(0x232026);
    default: return th.surface_alt;
    }
}

constexpr double kFlip = 0.18, kGrow = 0.20; // the card turns over, then grows (s)

// A small gold or silver plaque (the Hall of Fame's mark): gold with a star, silver with a dot, a pin for beaten.
void plaque_mark(const RectF& r, Ribbon level, bool faint, const Theme& t) {
    const ScopedColorMul2D dim{ColorF{1, faint ? 0.45 : 1.0}};
    if (level == Ribbon::Beaten) {
        const Vec2 c = r.center();
        const double s = std::min(r.w, r.h) * 0.32;
        Line{c.movedBy(0, s * 0.3), c.movedBy(0, s * 1.4)}.draw(LineStyle::RoundCap, std::max(2.0, s * 0.22), t.medal_silver_edge);
        Circle{c.movedBy(0, -s * 0.2), s}.draw(t.medal_silver);
        Circle{c.movedBy(0, -s * 0.2), s}.drawFrame(std::max(1.0, s * 0.14), t.medal_silver_edge);
        return;
    }
    const bool gold = level == Ribbon::Mastered;
    const RoundRect rr = r.rounded(std::min(r.w, r.h) * 0.2);
    rr.draw(gold ? t.medal_gold : t.medal_silver);
    rr.drawFrame(std::max(1.5, r.h * 0.06), 0, gold ? t.medal_gold_edge : t.medal_silver_edge);
    if (gold) Shape2D::Star(r.h * 0.26, r.center()).draw(t.medal_gold_edge);
    else Circle{r.center(), r.h * 0.12}.draw(t.medal_silver_edge);
}

} // namespace

// --- what the card reads ------------------------------------------------------------------------

std::vector<card::Owned> HostApp::tc_owned() {
    // Each game's list found by id and ROM hash (one look-up each).
    std::vector<card::Owned> out;
    const card::HeldIndex held(m_rp);
    std::unordered_map<std::string, const std::string*> md5_of;
    for (const auto& a : progress_asks()) md5_of[a.game] = &a.md5;
    for (int gi : app::shelf_games(m_games, app::kShelfAll, m_consoles)) {
        const auto& g = m_games[(size_t)gi].game;
        card::Owned o;
        o.game = g.id;
        o.shelf = app::shelf_of(g);
        if (const auto it = md5_of.find(g.id); it != md5_of.end()) o.p = held.find(g.id, *it->second);
        o.dates = m_rp_dates.of(g.id);
        // Its last play on this PC: the latest of its saves' (the checks may make one up).
        if (const auto f = m_tc_fake_played.find(g.id); f != m_tc_fake_played.end()) o.played = f->second;
        else if (m_library)
            for (const auto& rec : m_library->saves_for_game(g.id)) o.played = std::max(o.played, rec.last_played);
        out.push_back(o);
    }
    return out;
}

// --- opening and closing ------------------------------------------------------------------------

void HostApp::open_trainer_card(const char* how, const RectF& from) {
    if (m_modal == Modal::TrainerCard || m_onboarding) return;
    if (m_modal != Modal::None) return; // never over another dialog
    if (m_solo_serial) leave_solo("the Trainer Card");
    close_dex();
    close_badge_case("the Trainer Card opened");
    close_handheld_menu();
    m_cable_menu = 0;
    m_cart_menu = -1;
    close_volume();
    m_modal = Modal::TrainerCard;
    m_modal_t = 0;
    m_tc_from = from;
    m_tc_ctl = -1;
    m_tc_row = 0;
    m_tc_scroll_to = 0;
    m_tc_sc.s.jump(0);
    m_tc_logged.clear();
    m_tc_auto = true; // asks about what may have changed, once the shelf's games are known
    m_keys_used_frame = Scene::FrameCount();
    g_ui.play(Sfx::Prompt);
    PV_LOG("Trainer Card opened (%s)", how);
}

void HostApp::close_trainer_card(const char* how) {
    if (m_modal != Modal::TrainerCard) return;
    m_modal = Modal::None;
    m_tc_auto = false;
    m_tc_typed_early.clear();
    m_tc_want_sig.clear(); // pictures that failed are asked again next time
    m_keys_used_frame = Scene::FrameCount();
    g_ui.play(Sfx::Tick);
    // Refresh all never runs unseen: it stops with the card (what it read so far is kept).
    if (m_tc_queue.active()) {
        PV_LOG("achievements view: Refresh all stopped at %d of %d (the card closed)", m_tc_queue.done(), m_tc_queue.total());
        tc_cancel_queue();
    }
    PV_LOG("Trainer Card closed (%s)", how);
}

void HostApp::tc_cancel_queue() {
    m_tc_queue.cancel();
    m_tc_hold = false;
    if (m_rp_job_queue) { // only the queue's own look closes; another (the panel's) keeps going
        m_rp_job.reset();
        m_rp_job_games.clear();
        m_rp_job_queue = false;
    }
}

// The card closes; the game's panel opens at that achievement: on the shelf (the cart selected), on
// the stage over the game when it runs, or over its saves while other games run.
void HostApp::tc_open_game(int gi, uint32_t ach) {
    if (gi < 0 || gi >= (int)m_games.size()) return;
    const std::string id = m_games[(size_t)gi].game.id;
    close_trainer_card("a game opened");
    m_bc_show = app::badges::Show::All;
    m_bc_types = 0;
    m_bc_expand_pending = ach;
    m_bc_expand_game = id;
    const int hh = handheld_of_game(gi);
    const char* where = "on the shelf";
    if (hh >= 0) {
        if (m_tab != Tab::Library) switch_tab(Tab::Library);
        set_focus(hh);
        where = "over its running game";
    } else if (running()) {
        open_saves_on(gi);
        where = "over its saves (other games run)";
    } else {
        if (m_tab != Tab::Library) switch_tab(Tab::Library);
        if (shelf_pos(gi) < 0) set_shelf(app::kShelfAll, "the Trainer Card");
        m_selected = gi;
        m_detail_focus = -1;
    }
    open_badge_case("the Trainer Card");
    PV_LOG("Trainer Card: %s opened %s at achievement %u", id.c_str(), where, (unsigned)ach);
}

// --- asking the service, one game at a time -----------------------------------------------------

void HostApp::tc_refresh(bool all) {
    if (!m_ra || m_tc_queue.active()) return;
    m_rp_line_warn = true;
    if (m_ra_refused) {
        m_rp_line = tr(Str::RaRefusedLine);
        return;
    }
    const std::vector<app::cheevos::GameAsk>& asks = progress_asks();
    if (asks.empty()) {
        m_rp_line.clear();
        return;
    }
    // An unattended run never asks the real service: only the checks' pretend one, on this PC.
    if (m_opts.mute && m_opts.achievements_server.empty()) {
        PV_LOG("achievements view: not asked (a muted run asks only a pretend service)");
        m_rp_line = tr(Str::RaListNotAskedRun);
        m_rp_line_warn = false;
        return;
    }
    std::set<std::string> ran;
    for (const auto& [g, seq] : m_rp_ran) ran.insert(g);
    const std::vector<std::string> order = card::refresh_order(asks, m_rp, ran);
    // Every game on Refresh all; on opening, those that may have changed (within the session's cap).
    // None asked again within a minute (10 s on Refresh all).
    const double now = Scene::Time(), gap = all ? 10.0 : 60.0;
    std::vector<std::string> want;
    for (const std::string& id : order) {
        const auto a = std::find_if(asks.begin(), asks.end(), [&](const auto& x) { return x.game == id; });
        const GameProgress* held = nullptr;
        for (const auto& g : m_rp)
            if (g.game == id) held = &g;
        if (!all && !card::may_have_changed(*a, held, ran.count(id) > 0, m_rp_updated.empty())) continue;
        if (const auto at = m_rp_asked_at.find(id); at != m_rp_asked_at.end() && now - at->second < gap) continue;
        want.push_back(id);
    }
    if (!all) {
        const size_t before = want.size();
        want = card::open_asks(want, m_tc_auto_asked);
        m_tc_auto_asked += (int)want.size();
        if (want.size() < before) PV_LOG("achievements view: %zu game(s) left for Refresh all (the cap on asking when the card opens)", before - want.size());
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
    for (const std::string& id : want) names += (names.empty() ? "" : ",") + id;
    PV_LOG("achievements view: asking%s about %zu game(s), one at a time: %s", m_opts.mute ? " the checks' pretend service" : " RetroAchievements",
           want.size(), names.c_str());
    m_rp_line.clear();
    m_tc_failed = 0;
    m_tc_queue.start(want, all);
    tc_next_look();
}

void HostApp::tc_next_look() {
    while (m_tc_queue.active() && !m_rp_job && !m_tc_hold) {
        if (!m_ra || m_ra_refused) {
            m_tc_queue.cancel();
            return;
        }
        const std::string id = m_tc_queue.current();
        const auto& asks = progress_asks();
        const auto it = std::find_if(asks.begin(), asks.end(), [&](const auto& a) { return a.game == id; });
        if (it == asks.end()) { // gone from the shelf since
            m_tc_queue.answered(app::cheevos::FetchResult::Ok);
            continue;
        }
        std::string url = app::cheevos::kLoginUrl;
        if (m_opts.mute) {
            if (m_opts.achievements_server.empty()) {
                m_tc_queue.cancel();
                return;
            }
            url = m_opts.achievements_server;
        }
        app::cheevos::GameAsk ask = *it;
        const GameProgress* held = nullptr;
        for (const auto& g : m_rp)
            if (g.game == id) held = &g;
        const std::string today = platform::timestamp_human().substr(0, 10);
        if (!card::ask_for(ask, held, today, false)) { // no set for this ROM, known today
            m_tc_queue.answered(app::cheevos::FetchResult::Ok);
            continue;
        }
        m_rp_asked_at[id] = Scene::Time();
        m_rp_job_games = {id};
        m_rp_job_seq = m_rp_seq;
        m_rp_job_queue = true;
        PV_LOG("achievements view: asking about %s (%d of %d; %s)", id.c_str(), m_tc_queue.position(), m_tc_queue.total(),
               ask.set.empty() ? "its set and unlocks" : "its unlocks; the set was read today");
        m_rp_job = std::make_unique<app::cheevos::ProgressJob>(url, *m_ra, std::vector<app::cheevos::GameAsk>{ask});
    }
}

void HostApp::tc_want_pictures(const std::vector<const Achievement*>& want_list) {
    if (!bc_may_fetch()) return;
    std::vector<std::pair<std::string, std::string>> want;
    std::string sig;
    const bool loopback = m_opts.mute && !m_opts.achievements_server.empty();
    for (const Achievement* a : want_list) {
        const std::string key = app::badges::badge_key(a->badge);
        if (key.empty()) continue;
        const auto it = m_bc_pics.find(key);
        if (it != m_bc_pics.end() && (it->second.colour || it->second.failed)) continue;
        const std::string url = app::badges::badge_url(*a, loopback);
        if (url.empty() || (m_opts.mute && url.rfind("http://127.0.0.1:", 0) != 0)) continue; // checks: never the real host
        want.push_back({key, url});
        sig += key + ",";
    }
    if (sig == m_tc_want_sig) return;
    m_tc_want_sig = sig;
    if (want.empty()) return;
    if (!m_bc_fetch) m_bc_fetch = std::make_unique<app::badges::Fetcher>(app::badges::cache_dir(m_paths.root));
    m_bc_fetch->want(want);
}

// --- the card -----------------------------------------------------------------------------------

void HostApp::draw_trainer_card(double scale) {
    (void)scale;
    const Theme& t = T();
    const double W = page_w(), H = page_h();
    const card::CardLayout L = card::card_layout(W, 0, H - hint_band_h(), g_ui.u);
    const RectF cr{L.x, L.y, L.w, L.h};

    // The card turns over from the profile badge (180 ms), then grows to its place (200 ms).
    const double at = g_ui.animations ? m_modal_t : 1.0;
    if (at < kFlip + kGrow) {
        const RectF from = m_tc_from.w > 0 ? m_tc_from : RectF{Arg::center(cr.center()), px(52), px(52)};
        if (at < kFlip) {
            const double k = at / kFlip;
            const double sx = std::max(0.04, std::abs(std::cos(k * Math::Pi)));
            const RectF r{from.center().x - from.w * sx / 2, from.y, from.w * sx, from.h};
            r.rounded(std::min(r.h / 2, px(12))).draw(k < 0.5 ? t.accent : t.band);
            if (k >= 0.5) r.rounded(std::min(r.h / 2, px(12))).drawFrame(px(2), 0, t.medal_gold);
        } else {
            const double k = ease_out((at - kFlip) / kGrow);
            const RectF r{Math::Lerp(from.x, cr.x, k), Math::Lerp(from.y, cr.y, k), Math::Lerp(from.w, cr.w, k), Math::Lerp(from.h, cr.h, k)};
            r.rounded(px(24)).drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
            r.rounded(px(24)).draw(t.surface);
            RectF{r.x, r.y, r.w, std::min(r.h, L.header)}.rounded(px(24), px(24), 0, 0).draw(t.band);
        }
        // Letters typed while it turns over are kept: they start the search once it is open.
        if (m_ra && !KeyControl.pressed() && !KeyAlt.pressed())
            for (char32 c : TextInput::GetRawInput())
                if (IsAlnum(c) && m_tc_typed_early.size() < 40) m_tc_typed_early.push_back(c);
        return;
    }
    const bool live = m_modal == Modal::TrainerCard && Scene::FrameCount() != m_keys_used_frame;

    // What it shows: the games and their lists are found again only when the lists, the shelf or the
    // ROMs change, and every section's lists are worked out once per change (or of the words).
    const bool signed_in = m_ra.has_value();
    const auto& asks_now = progress_asks();
    uint64_t stamp = card::progress_stamp(m_rp);
    {
        auto mix = [&](uint64_t v) { stamp = (stamp ^ v) * 0x100000001B3ull; };
        mix((uint64_t)(uintptr_t)asks_now.data());
        mix(asks_now.size());
        for (const auto& a : asks_now) mix(std::hash<std::string>{}(a.md5));
        mix(m_consoles.size());
        for (const auto& g : m_games) mix(std::hash<std::string>{}(g.game.id));
        mix(m_rp_dates.version()); // unlock times of this run (not in the lists)
        mix(m_played_rev);         // a game ended: its saves' last play moved
        mix(m_tc_fake_played.size());
    }
    if (!m_tc_owned_ok || stamp != m_tc_owned_stamp) {
        m_tc_owned = tc_owned();
        m_tc_gi.clear();
        for (const card::Owned& o : m_tc_owned) m_tc_gi.push_back(game_index(o.game));
        m_tc_owned_stamp = stamp;
        m_tc_owned_ok = true;
    }
    static const std::vector<card::Owned> kNoGames;
    static const card::Derived kNothing;
    const std::vector<card::Owned>& owned = signed_in ? m_tc_owned : kNoGames; // signed out: nothing of an account shown
    const std::vector<int>& gi_of = m_tc_gi;
    std::vector<std::string> console_order;
    for (const auto& c : m_consoles) console_order.push_back(c.id);
    auto derived = [&]() -> const card::Derived& {
        return signed_in ? m_tc_cache.get(owned, stamp, m_run_since, m_tc_query.toUTF8(), console_order) : kNothing;
    };
    const card::Derived& dv = derived();
    const card::Totals tot = dv.tot;
    const card::Stars stars = dv.stars;
    const card::Tier tier = card::tier_of(stars.count);
    int not_asked = 0;
    for (const card::Owned& o : owned) not_asked += o.p ? 0 : 1;

    // Asked on opening: the games that may have changed, once the shelf's games are known.
    if (m_tc_auto && signed_in && !m_ra_refused && !progress_asks().empty()) {
        m_tc_auto = false;
        tc_refresh(false);
    }

    // --- the shell and its header band
    cr.rounded(px(24)).drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    cr.rounded(px(24)).draw(t.surface);
    const RectF head{cr.x, cr.y, cr.w, L.header};
    head.rounded(px(24), px(24), 0, 0).draw(t.band);
    draw_texture_pattern(RectF{head.x + px(24), head.y, head.w - px(48), head.h}, t.band_texture);
    if (t.dark) h_bar(RectF{head.x + px(24), head.y + head.h - px(6), head.w - px(48), px(6)});
    const double hx = head.x + px(28);
    const String name = signed_in ? u8(m_ra->user) : String();
    {
        const Vec2 ac{hx + head.h * 0.3, head.center().y};
        Circle{ac, head.h * 0.3}.draw(t.accent);
        text_center(name.isEmpty() ? U"?" : name.substr(0, 1).uppercased(), 22, ac, t.accent_ink);
    }
    const double tx = hx + head.h * 0.6 + px(16);
    // The close button, then Refresh all (or the progress pill with Cancel) on the right.
    int pressed = -1; // 0 Refresh all / Cancel, 1 close, 2 sign in or Settings
    const double close_d = std::min(head.h - px(16), px(52));
    const RectF close_r{head.x + head.w - px(20) - close_d, head.center().y - close_d / 2, close_d, close_d};
    {
        const Feel f = feel(close_r);
        close_r.rounded(close_d / 2).draw(ColorF{1, 0.1});
        draw_feel(close_r.rounded(close_d / 2), f, true);
        const double a = close_d * 0.18;
        for (int sg : {-1, 1}) Line{close_r.center().movedBy(-a, -a * sg), close_r.center().movedBy(a, a * sg)}.draw(LineStyle::RoundCap, px(3), t.band_ink);
        if (m_tc_ctl == 1) focus_ring(close_r.rounded(close_d / 2));
        if (f.over) {
            Cursor::RequestStyle(CursorStyle::Hand);
            tooltip_offer(key_of(close_r), close_r, tr(Str::Close), false);
        }
        if (f.fired) pressed = 1;
    }
    double head_right = close_r.x - px(14);
    std::string pill_said;
    if (signed_in && !m_ra_refused) {
        const double bh = std::min(head.h - px(20), px(48));
        if (m_tc_queue.active()) {
            // "Checking 12 of 60 games · Cancel"
            const String what = format_str(tr(Str::TcChecking), {Format(m_tc_queue.position()), Format(m_tc_queue.total())});
            const String cancel = tr(Str::Cancel);
            const double cw = pill_width(cancel, 17, 18);
            const double ww = text_width(what, 17) + px(44);
            const RectF pr{head_right - ww - cw - px(6), head.center().y - bh / 2, ww + cw + px(6), bh};
            pr.rounded(bh / 2).draw(ColorF{1, 0.14});
            const double k = (double)m_tc_queue.done() / std::max(1, m_tc_queue.total());
            RectF{pr.x + px(14), pr.y + pr.h - px(9), (pr.w - cw - px(34)) * k, px(4)}.rounded(px(2)).draw(t.medal_gold);
            text_left_center(what, 17, Vec2{pr.x + px(18), pr.center().y - px(2)}, t.band_ink);
            const RectF cb{pr.x + pr.w - cw - px(4), pr.y + px(4), cw, bh - px(8)};
            if (pill_button(cb, cancel, ButtonKind::Secondary, m_tc_ctl == 0, true, 17)) pressed = 0;
            head_right = pr.x - px(12);
            pill_said = "checking " + std::to_string(m_tc_queue.position()) + " of " + std::to_string(m_tc_queue.total());
        } else {
            const String label = tr(Str::TcRefreshAll);
            const double bw = pill_width(label, 18, 22);
            const RectF br{head_right - bw, head.center().y - bh / 2, bw, bh};
            if (pill_button(br, label, ButtonKind::Secondary, m_tc_ctl == 0, !m_rp_job, 18)) pressed = 0;
            head_right = br.x - px(12);
        }
    }
    // Refused, offline or a line about the last look: a pill in the header, left of its buttons (the
    // title gives way), so it never covers the sections.
    std::string state_said = m_rp_updated.empty() ? "never asked" : "updated";
    if (signed_in) {
        String pill;
        bool warn = true;
        if (m_ra_refused) pill = tr(Str::RaSignInAgain), state_said = "sign-in refused";
        else if (m_bc_offline) pill = format_str(tr(Str::BcOffline), {m_rp_updated.size() >= 16 ? u8(m_rp_updated.substr(0, 16)) : String(U"–")}), state_said = "offline";
        else if (!m_rp_line.isEmpty() && !m_tc_queue.active()) pill = m_rp_line, warn = m_rp_line_warn;
        const double room = head_right - tx;
        if (!pill.isEmpty() && room > px(160)) {
            const double ph = std::min(head.h - px(24), std::max(px(36), line_height(15) + px(12)));
            const double pw = std::min(room * 0.5, text_width(pill, 15) + px(28));
            const RectF pr{head_right - pw, head.center().y - ph / 2, pw, ph};
            const Feel f = feel(pr, m_ra_refused);
            pr.rounded(ph / 2).draw(warn ? t.warning.lerp(t.band, 0.35) : ColorF{1, 0.14});
            draw_feel(pr.rounded(ph / 2), f, false);
            text_fit(pill, 15, 12, Vec2{pr.x + px(14), pr.center().y}, pr.w - px(28), warn ? label_ink_on(t.warning.lerp(t.band, 0.35)) : t.band_ink);
            if (f.over) {
                tooltip_offer(key_of(pr), pr, pill, false);
                if (m_ra_refused) Cursor::RequestStyle(CursorStyle::Hand);
            }
            if (f.fired && m_ra_refused) pressed = 3;
            head_right = pr.x - px(12);
            pill_said += std::string(pill_said.empty() ? "" : ", ") + "pill in the header";
        }
    }
    text_fit(tr(Str::TcKicker), 16, 12, Vec2{tx, head.y + head.h * 0.32}, head_right - tx, t.band_muted);
    text_fit(signed_in ? format_str(tr(Str::TcTitle), {name}) : tr(Str::TcTitleNone), 26, 16, Vec2{tx, head.y + head.h * 0.68}, head_right - tx,
             t.band_ink);

    const RectF body{cr.x, head.y + head.h, cr.w, cr.h - head.h};
    const double pad = px(20);

    // --- signed out: an invitation (nothing is fetched)
    if (!signed_in) {
        const Vec2 mc{body.center().x, body.y + body.h * 0.3};
        Circle{mc, px(48)}.draw(t.surface_alt);
        Circle{mc, px(36)}.draw(ColorF{0.6, 0.6, 0.63});
        Shape2D::Star(px(20), mc).draw(ColorF{0.42, 0.42, 0.46});
        const double tw = std::min(body.w - 2 * pad, px(720));
        const String line = tr(Str::BcSignedOut);
        text_box(line, 22, RectF{body.center().x - tw / 2, mc.y + px(70), tw, px(120)}, t.ink);
        const String why = tr(Str::BcSignedOutWhy);
        const double why_y = mc.y + px(70) + text_box_height(line, 22, tw) + px(10);
        text_box(why, 18, RectF{body.center().x - tw / 2, why_y, tw, px(120)}, t.ink_muted);
        const String open = tr(Str::BcOpenSettings);
        const double bw = std::min(tw, pill_width(open, 20, 28));
        const RectF br{body.center().x - bw / 2, why_y + text_box_height(why, 18, tw) + px(24), bw, px(56)};
        if (pill_button(br, open, ButtonKind::Primary, m_tc_ctl != 1, true, 20)) pressed = 2;
        if (live) {
            if (nav_left() || nav_up()) m_tc_ctl = m_tc_ctl == 1 ? -1 : 1;
            if (nav_right() || nav_down()) m_tc_ctl = m_tc_ctl == 1 ? -1 : 1;
            if (nav_enter() || key_space()) pressed = m_tc_ctl == 1 ? 1 : 2;
        }
        if (m_tc_logged != "signed out") PV_LOG("Trainer Card shows: %s", (m_tc_logged = "signed out").c_str());
        if (pressed == 1) close_trainer_card("its close button");
        if (pressed == 2) {
            close_trainer_card("Open Settings");
            open_settings(app::settings::Category::Achievements, "the Trainer Card's Open Settings", true);
        }
        return;
    }

    // --- the side column: the card itself, then the totals by console
    // On a low window (or large text) it scrolls with the wheel; its console rows close up first.
    const RectF side{body.x + pad, body.y + pad, L.side_w - pad, body.h - 2 * pad};
    const double lh = std::max(px(24), line_height(17) * 1.3);
    const double ch = px(16) + px(56) + px(10) + px(26) + px(8) + lh * 5 + px(16);
    const std::vector<card::ConsoleTotal>& consoles = dv.consoles;
    double rh = std::max(px(34), line_height(16) + px(10));
    const auto side_len = [&] { return ch + px(18) + px(30) + rh * (double)consoles.size() + px(8); };
    if (side_len() > side.h) rh = std::max(px(26), line_height(16) + px(4));
    const double side_max = std::max(0.0, (side_len() - side.h) / px(1));
    m_tc_side_sc.update(side, side_max, Axis::Y, 40, live);
    const double side_off = px(m_tc_side_sc.offset());
    const Rect side_clip_old = Graphics2D::GetScissorRect();
    std::optional<ScopedRenderStates2D> side_clip_state{std::in_place, RasterizerState::SolidCullNoneScissor};
    Graphics2D::SetScissorRect(side.stretched(px(12), px(12), 0, px(12)).asRect());
    double sy = side.y - side_off;
    {
        const ColorF face = tier_colour(tier, t);
        const ColorF ink = tier == card::Tier::Plain ? t.ink : label_ink_on(face);
        const ColorF muted = tier == card::Tier::Plain ? t.ink_muted : ink.lerp(face, 0.3);
        const RectF cardf{side.x, sy, side.w, ch};
        const RoundRect cfr = cardf.rounded(px(18));
        cfr.drawShadow(Vec2{0, px(4)}, px(14), 0, t.shadow);
        cfr.draw(face);
        if (tier == card::Tier::Black) cfr.drawFrame(px(3), 0, t.medal_gold);
        else cfr.drawFrame(px(1.5), 0, with_alpha(t.ink, 0.12));
        // The avatar (the account's initial) and the name.
        const Vec2 ac{cardf.x + px(16) + px(28), cardf.y + px(16) + px(28)};
        Circle{ac, px(28)}.draw(t.accent);
        Circle{ac, px(28)}.drawFrame(px(2), with_alpha(ink, 0.25));
        text_center(name.substr(0, 1).uppercased(), 26, ac, t.accent_ink);
        const double nx = ac.x + px(28) + px(14);
        text_fit(name, 22, 14, Vec2{nx, ac.y - px(12)}, cardf.x + cardf.w - px(14) - nx, ink);
        // The stars (each with its rule in a tooltip) and the card's colour name.
        const Str rules[5] = {Str::TcStar1, Str::TcStar2, Str::TcStar3, Str::TcStar4, Str::TcStar5};
        const double sr = std::max(px(11), line_height(15) * 0.42);
        // Earned stars stand out on every card: gold on the plain, bronze, copper and silver cards, white
        // edged in gold on the gold and black ones (gold on gold would not show).
        const bool light_stars = tier == card::Tier::Gold || tier == card::Tier::Black;
        m_tc_star_rects.clear();
        for (int i = 0; i < 5; i++) {
            const Vec2 c{nx + sr + i * (sr * 2 + px(4)), ac.y + px(14)};
            const auto star = Shape2D::Star(sr, c);
            if (stars.earned[i]) {
                star.draw(light_stars ? ColorF{1.0, 0.98, 0.9} : t.medal_gold);
                star.drawFrame(px(1.5), t.medal_gold_edge);
            } else {
                star.drawFrame(px(1.5), with_alpha(ink, 0.45));
            }
            const RectF hr{c.x - sr, c.y - sr, sr * 2, sr * 2};
            m_tc_star_rects.push_back(hr);
            if (hr.mouseOver()) tooltip_offer(key_of(hr), hr, tr(rules[i]) + (stars.earned[i] ? U" ✓" : U""), false);
        }
        const Str tiers[6] = {Str::TcTierPlain, Str::TcTierBronze, Str::TcTierCopper, Str::TcTierSilver, Str::TcTierGold, Str::TcTierBlack};
        const double tx0 = nx + 5 * (sr * 2 + px(4)) + px(6);
        text_fit(tr(tiers[(int)tier]), 15, 12, Vec2{tx0, ac.y + px(14)}, cardf.x + cardf.w - px(14) - tx0, muted);
        double ly = cardf.y + px(16) + px(56) + px(10);
        const double lx = cardf.x + px(18), lw = cardf.w - px(36);
        auto line = [&](const String& s, const ColorF& c, double size = 17) {
            text_fit(s, size, 12, Vec2{lx, ly + lh / 2}, lw, c);
            ly += lh;
        };
        // Points: gold for hardcore, silver for softcore.
        {
            const double d = px(9);
            Circle{Vec2{lx + d, ly + px(13)}, d}.draw(t.medal_gold).drawFrame(px(1.5), t.medal_gold_edge);
            text_fit(format_str(tr(Str::TcHardcorePts), {grouped(tot.hardcore_points)}), 20, 13, Vec2{lx + d * 2 + px(8), ly + px(13)},
                     lw - d * 2 - px(8), ink);
            ly += px(26) + px(8);
        }
        {
            const double d = px(7);
            Circle{Vec2{lx + px(9), ly + lh / 2}, d}.draw(t.medal_silver).drawFrame(px(1.2), t.medal_silver_edge);
            text_fit(format_str(tr(Str::TcSoftcorePts), {grouped(tot.softcore_points)}), 17, 12, Vec2{lx + px(26), ly + lh / 2}, lw - px(26), ink);
            ly += lh;
        }
        if (m_ra->score >= 0) line(format_str(tr(Str::TcSiteTotal), {grouped(m_ra->score)}), muted);
        else ly += 0;
        line(format_str(tr(Str::TcUnlocked), {grouped(tot.unlocked)}), ink);
        line(format_str(tr(Str::TcStartedGames), {Format(tot.started), Format(tot.with_set)}), ink);
        line(format_str(tr(Str::TcBeatenMastered), {Format(tot.beaten), Format(tot.mastered)}), ink);
        if (tot.subset_total > 0) // the subsets apart, in a line of their own
            line(format_str(tr(Str::TcSubsetsLine), {grouped(tot.subset_unlocked), grouped(tot.subset_total), grouped(tot.subset_points)}), muted);
        sy = std::max(cardf.y + cardf.h, ly + px(10)) + px(18);
    }
    // By console: one bar each.
    const char* names_said = "";
    {
        text_left_center(tr(Str::TcByConsole), 17, Vec2{side.x + px(4), sy + px(12)}, t.ink_muted);
        sy += px(30);
        // The consoles' full names in a wide column, else their short ones. With large text (a 150 %
        // display) the names cannot shrink far, so the column takes what its widest name needs, up to
        // leaving the bar some room; a full name that would still be cut gives the short names.
        const double pcw = px(52);
        const double name_room = std::max(px(64), side.w - pcw - px(8) - px(72));
        auto widest = [&](bool full, double size) {
            double w = 0;
            for (const card::ConsoleTotal& c : consoles) {
                const app::ConsoleInfo info = app::console_info(m_consoles, c.shelf);
                w = std::max(w, text_width(u8(full || info.short_name.empty() ? info.name : info.short_name), size));
            }
            return w + px(6);
        };
        const bool wide_names = side.w >= px(440) && widest(true, 12) <= std::max(px(170), name_room);
        const double name_w = wide_names ? std::clamp(widest(true, 16), px(170), std::max(px(170), name_room))
                                         : std::clamp(widest(false, 16), px(64), name_room);
        names_said = !wide_names ? "short console names" : name_w > px(170) + 0.5 ? "full console names, widened" : "full console names";
        for (const card::ConsoleTotal& c : consoles) {
            const app::ConsoleInfo info = app::console_info(m_consoles, c.shelf);
            const String nm = u8(wide_names || info.short_name.empty() ? info.name : info.short_name);
            text_fit(nm, 16, 12, Vec2{side.x + px(4), sy + rh / 2}, name_w - px(6), t.ink);
            const String pc = c.total > 0 ? U"{}%"_fmt(c.percent()) : String(U"–");
            const RectF bar{side.x + name_w, sy + rh / 2 - px(5), side.w - name_w - pcw - px(8), px(10)};
            bar.rounded(px(5)).draw(t.surface_alt.lerp(t.ink_muted, 0.15));
            if (c.total > 0 && c.got > 0) RectF{bar.x, bar.y, std::max(px(10), bar.w * c.got / c.total), bar.h}.rounded(px(5)).draw(t.success);
            text_left_center(pc, 16, Vec2{bar.x + bar.w + px(10), sy + rh / 2}, t.ink_muted);
            sy += rh;
        }
    }
    Graphics2D::SetScissorRect(side_clip_old);
    side_clip_state.reset(); // the rest of the card is not clipped
    if (side_max > 0) {
        edge_fades(side, Axis::Y, m_tc_side_sc.offset(), side_max, t.surface);
        scrollbar(RectF{side.x + side.w - px(2), side.y + px(4), px(6), side.h - px(8)}, m_tc_side_sc, side.h / px(1), live);
    }

    // --- the sections: chips, then the list
    const double sx0 = body.x + L.side_w + px(12);
    const RectF area{sx0, body.y + px(12), body.x + body.w - pad - sx0, body.h - px(24)};
    const card::Section sections[5] = {card::Section::Recent, card::Section::Almost, card::Section::DontMiss, card::Section::Hall, card::Section::Search};
    const Str section_words[5] = {Str::TcRecent, Str::TcAlmost, Str::TcDontMiss, Str::TcHall, Str::TcSearch};
    card::Section want_section = m_tc_section;
    bool chips_squeezed = false;
    {
        // Their words at 18, or each chip an equal share of the row when that does not fit (the words
        // shrink to the floor, then end in "…"): never past the card.
        const double chh = std::min(L.chips - px(10), std::max(px(40), line_height(18) + px(12)));
        const double gap = px(8);
        double natural = 4 * gap;
        for (int i = 0; i < 5; i++) natural += text_width(tr(section_words[i]), 18) + px(32);
        const bool squeeze = natural > area.w;
        const double share = (area.w - 4 * gap) / 5;
        chips_squeezed = squeeze;
        double x = area.x;
        for (int i = 0; i < 5; i++) {
            const String w = tr(section_words[i]);
            const RectF r{x, area.y + (L.chips - chh) / 2, squeeze ? share : text_width(w, 18) + px(32), chh};
            const bool on = m_tc_section == sections[i];
            const Feel f = feel(r);
            r.rounded(chh / 2).draw(on ? t.accent : t.surface_alt);
            draw_feel(r.rounded(chh / 2), f, on);
            if (squeeze) {
                const double pad2 = std::min(px(16), r.w * 0.1);
                const RectF tr5 = text_fit(w, 18, 12, Vec2{-10000, 0}, r.w - 2 * pad2, ColorF{0, 0}); // measured, not seen
                text_fit(w, 18, 12, Vec2{r.center().x - tr5.w / 2, r.center().y}, r.w - 2 * pad2, on ? t.accent_ink : t.ink);
            } else {
                text_center(w, 18, r.center(), on ? t.accent_ink : t.ink);
            }
            if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
            if (f.fired) want_section = sections[i];
            x += r.w + gap;
        }
    }
    const RectF view{area.x, area.y + L.chips + px(4), area.w, area.y + area.h - (area.y + L.chips + px(4))};

    // The section's lines, laid out top to bottom (or in two columns of cards).
    enum Kind { Header, Unlock, PlayedGame, Note, AlmostTile, MissHeader, Miss, PlaqueTile, SearchBox, Empty };
    struct Item {
        Kind kind;
        int game = -1, ach = -1; // owned index; achievement index
        std::string group;
        RectF r;                 // in list coordinates (y from the list's top, physical px)
        card::Almost almost;
        card::Plaque plaque;
        bool opens() const { return kind == Unlock || kind == AlmostTile || kind == Miss || kind == PlaqueTile || kind == PlayedGame; }
    };
    std::vector<Item> items;
    const double rw = view.w - px(14);
    double y = 0;
    auto add = [&](Item it, double h) {
        it.r = RectF{0, y, rw, h};
        y += h;
        items.push_back(std::move(it));
    };
    const double header_h = std::max(px(36), line_height(17) + px(14));
    const double note_h = std::max(px(44), line_height(16) * 2 + px(12));
    auto tiles = [&](std::vector<Item> list) {
        const int cols = L.two_columns ? 2 : 1;
        const double gap = px(12), tw = (rw - gap * (cols - 1)) / cols;
        for (size_t i = 0; i < list.size(); i++) {
            const int c = (int)i % cols;
            list[i].r = RectF{c * (tw + gap), y, tw, L.tile};
            items.push_back(list[i]);
            if (c == cols - 1 || i + 1 == list.size()) y += L.tile + gap;
        }
    };
    int search_hits = 0;
    std::vector<int> stops; // the items that open something, in key order
    // Laid out from the cached lists; again in the same frame when the section or the words change.
    auto build_list = [&] {
        items.clear();
        y = 0;
        const card::Derived& lists = derived();
        switch (m_tc_section) {
        case card::Section::Recent: {
            // This session's unlocks with their times (known in this run only), then the games by their
            // last play on this PC, each with its count. No date is ever kept or made up.
            const card::Recent& r = lists.recent;
            if (r.session == 0) add({Note}, note_h);
            for (const auto& row : r.rows) {
                if (!row.group.empty()) {
                    Item h{Header};
                    h.group = row.group;
                    add(h, header_h);
                } else if (row.ach >= 0) {
                    Item u{Unlock, row.game, row.ach};
                    u.group = row.at;
                    add(u, L.row);
                } else {
                    Item g{PlayedGame, row.game};
                    g.group = row.at;
                    add(g, std::max(L.row * 0.8, line_height(19) + line_height(16) + px(16)));
                }
            }
            if (r.rows.empty()) add({Empty}, note_h);
            break;
        }
        case card::Section::Almost: {
            std::vector<Item> list;
            for (const card::Almost& a : lists.almost) {
                Item it{AlmostTile, a.game};
                it.almost = a;
                list.push_back(it);
            }
            if (list.empty()) add({Empty}, note_h);
            tiles(list);
            break;
        }
        case card::Section::DontMiss: {
            add({Note}, note_h);
            const auto& rows = lists.miss;
            for (const card::MissRow& m : rows) {
                if (m.ach < 0) add({MissHeader, m.game}, header_h + px(6));
                else add({Miss, m.game, m.ach}, L.row);
            }
            if (rows.empty()) add({Empty}, note_h);
            break;
        }
        case card::Section::Hall: {
            std::vector<Item> list;
            for (const card::Plaque& p : lists.hall) {
                Item it{PlaqueTile, p.game};
                it.plaque = p;
                list.push_back(it);
            }
            if (list.empty()) add({Empty}, note_h);
            tiles(list);
            break;
        }
        case card::Section::Search: {
            add({SearchBox}, std::max(px(56), line_height(20) + px(22)) + px(8));
            const std::vector<card::Hit>& hits = lists.hits;
            search_hits = (int)hits.size();
            for (const card::Hit& h : hits) add({Unlock, h.game, h.ach}, L.row);
            if (hits.empty()) add({Empty}, note_h);
            break;
        }
        default: break;
        }
        stops.clear();
        for (int i = 0; i < (int)items.size(); i++)
            if (items[(size_t)i].opens()) stops.push_back(i);
        m_tc_row = stops.empty() ? 0 : std::clamp(m_tc_row, 0, (int)stops.size() - 1);
    };
    // Letters typed while it was opening start the search.
    if (live && !m_tc_typed_early.isEmpty()) {
        m_tc_section = card::Section::Search;
        m_tc_query = std::exchange(m_tc_typed_early, String());
        m_tc_row = 0;
        m_tc_sc.s.jump(0);
        PV_LOG("Trainer Card: typed while opening, kept for the search (%zu letter(s))", m_tc_query.size());
    }
    build_list();

    // --- keys
    bool activate = false;
    bool relay = false; // the words changed: laid out again in this frame
    const bool refresh_shown = signed_in && !m_ra_refused; // Refresh all (or Cancel) is in the header
    if (!refresh_shown && m_tc_ctl == 0) m_tc_ctl = 1;
    if (live) {
        int step = pad_pressed(app::nav::Button::TabNext) - pad_pressed(app::nav::Button::TabPrev);
        if (key_tab()) step = 1;
        if (KeyTab.down() && KeyShift.pressed() && !KeyControl.pressed() && !KeyAlt.pressed()) step = -1;
        if (step) want_section = card::step_section(m_tc_section, step);
        // Type to search: in Search the words change; elsewhere a letter or digit starts it.
        const String raw = TextInput::GetRawInput();
        if (m_tc_section == card::Section::Search) {
            const String before = m_tc_query;
            TextInput::UpdateText(m_tc_query, TextInputMode::AllowBackSpaceDelete);
            m_tc_query.remove_if([](char32 c) { return c < 0x20; });
            if (m_tc_query.size() > 40) m_tc_query.resize(40);
            if (m_tc_query != before) m_tc_row = 0, m_tc_sc.s.jump(0), relay = true;
        } else if (!step) {
            String typed;
            for (char32 c : raw)
                if (IsAlnum(c)) typed.push_back(c);
            if (!typed.isEmpty() && !KeyControl.pressed() && !KeyAlt.pressed()) {
                want_section = card::Section::Search;
                m_tc_query = typed;
            }
        }
        if (m_tc_ctl >= 0) {
            if (nav_left()) m_tc_ctl = refresh_shown ? 0 : 1;
            if (nav_right()) m_tc_ctl = 1;
            if (nav_down()) m_tc_ctl = -1;
            // In Search a space is a letter of the words, never a press.
            if (nav_enter() || (key_space() && m_tc_section != card::Section::Search)) pressed = m_tc_ctl;
        } else if (!stops.empty()) {
            const Item& cur = items[(size_t)stops[(size_t)m_tc_row]];
            const bool tile = cur.kind == AlmostTile || cur.kind == PlaqueTile;
            const int vert = tile && L.two_columns ? 2 : 1;
            const int before = m_tc_row;
            if (nav_down()) m_tc_row = std::min((int)stops.size() - 1, m_tc_row + vert);
            if (nav_up()) {
                if (m_tc_row - vert < 0) m_tc_ctl = refresh_shown ? 0 : 1;
                else m_tc_row -= vert;
            }
            if (tile && L.two_columns && nav_right()) m_tc_row = std::min((int)stops.size() - 1, m_tc_row + 1);
            if (tile && L.two_columns && nav_left()) m_tc_row = std::max(0, m_tc_row - 1);
            if (KeyPageDown.down()) m_tc_row = std::min((int)stops.size() - 1, m_tc_row + 6);
            if (KeyPageUp.down()) m_tc_row = std::max(0, m_tc_row - 6);
            if (KeyHome.down() && m_tc_section != card::Section::Search) m_tc_row = 0;
            if (KeyEnd.down() && m_tc_section != card::Section::Search) m_tc_row = (int)stops.size() - 1;
            if (m_tc_row != before) {
                m_tc_scroll_to = m_tc_row;
                g_ui.play(Sfx::Tick);
            }
            if (nav_enter() || (key_space() && m_tc_section != card::Section::Search)) activate = true;
        } else if (nav_up()) {
            m_tc_ctl = refresh_shown ? 0 : 1;
        }
    }
    if (want_section != m_tc_section) {
        m_tc_section = want_section;
        m_tc_row = 0;
        m_tc_ctl = -1;
        m_tc_sc.s.jump(0);
        g_ui.play(Sfx::Tick);
        PV_LOG("Trainer Card: section %s", card::section_id(m_tc_section));
        relay = true;
    }
    if (relay) build_list(); // never a frame without the section's list

    // --- the list
    const double max_ref = std::max(0.0, (y - view.h) / px(1));
    if (m_tc_scroll_to >= 0 && !stops.empty()) {
        const RectF& r = items[(size_t)stops[(size_t)std::min(m_tc_scroll_to, (int)stops.size() - 1)]].r;
        m_tc_sc.s.bring_into_view(r.y / px(1), (r.y + r.h) / px(1), view.h / px(1), 12, g_ui.animations);
        m_tc_scroll_to = -1;
    }
    m_tc_sc.update(view, max_ref, Axis::Y, L.row / px(1), live);
    const double off = px(m_tc_sc.offset());
    std::vector<const Achievement*> wanted, ahead;
    int open_item = -1;
    const Rect old_clip = Graphics2D::GetScissorRect();
    {
        const ScopedRenderStates2D clip_state{RasterizerState::SolidCullNoneScissor};
        Graphics2D::SetScissorRect(view.asRect());
        for (int i = 0; i < (int)items.size(); i++) {
            const Item& it = items[(size_t)i];
            const RectF r = it.r.movedBy(view.x, view.y - off);
            if (r.y > view.y + view.h * 2 || r.y + r.h < view.y) continue;
            const bool in_view = r.y < view.y + view.h && r.y + r.h > view.y;
            const GameProgress* p = it.game >= 0 ? owned[(size_t)it.game].p : nullptr;
            const Achievement* a = p && it.ach >= 0 ? &p->achievements[(size_t)it.ach] : nullptr;
            if (a) (in_view ? wanted : ahead).push_back(a);
            if (!in_view) continue;
            const int gi = it.game >= 0 ? gi_of[(size_t)it.game] : -1;
            const String gname = gi >= 0 ? u8(m_games[(size_t)gi].game.title) : String();
            const int stop = (int)(std::find(stops.begin(), stops.end(), i) - stops.begin());
            const bool focused = stop < (int)stops.size() && stop == m_tc_row && m_tc_ctl < 0;
            const RectF rr = r.stretched(-px(2));
            Feel f;
            if (it.opens() && view.mouseOver()) f = feel(rr);
            switch (it.kind) {
            case Header: {
                const String label = tr(it.group == "session" ? Str::TcThisSession : Str::TcRecentlyPlayed);
                const double lw = text_width(label, 17);
                text_left_center(label, 17, Vec2{r.x + px(8), r.y + r.h * 0.6}, t.ink_muted);
                RectF{r.x + px(8) + lw + px(12), r.y + r.h * 0.6, r.w - lw - px(28), px(1)}.draw(with_alpha(t.ink_muted, 0.3));
                break;
            }
            case Note: {
                const String note = m_tc_section == card::Section::DontMiss ? tr(Str::TcMissNote) : tr(Str::TcRecentNote);
                text_box(note, 16, RectF{r.x + px(8), r.y + px(6), r.w - px(16), r.h}, t.ink_muted);
                break;
            }
            case Empty: {
                String s = tr(Str::RaListNoGames);
                if (!owned.empty() && not_asked == (int)owned.size()) s = tr(Str::TcNothingAsked);
                else if (m_tc_section == card::Section::Almost) s = tr(Str::TcAlmostEmpty);
                else if (m_tc_section == card::Section::DontMiss) s = tr(Str::TcMissEmpty);
                else if (m_tc_section == card::Section::Hall) s = tr(Str::TcHallEmpty);
                else if (m_tc_section == card::Section::Search) s = m_tc_query.isEmpty() ? tr(Str::TcSearchHint) : format_str(tr(Str::TcSearchNone), {m_tc_query});
                text_box(s, 18, RectF{r.x + px(8), r.y + px(8), r.w - px(16), r.h}, t.ink_muted);
                break;
            }
            case SearchBox: {
                const RectF fr{r.x + px(4), r.y + px(4), r.w - px(8), r.h - px(12)};
                fr.rounded(fr.h / 2).draw(t.surface_alt);
                // A drawn magnifier, then the words and the caret.
                const Vec2 mc{fr.x + px(26), fr.center().y - px(2)};
                Circle{mc, px(8)}.drawFrame(px(2.5), t.ink_muted);
                Line{mc.movedBy(px(6), px(6)), mc.movedBy(px(12), px(12))}.draw(LineStyle::RoundCap, px(3), t.ink_muted);
                const String shown = m_tc_query + TextInput::GetEditingText();
                const RectF tr3 = text_fit(shown.isEmpty() ? tr(Str::TcSearchHint) : shown, 20, 14, Vec2{fr.x + px(48), fr.center().y},
                                           fr.w - px(160), shown.isEmpty() ? t.ink_muted : t.ink);
                if (!shown.isEmpty() && Periodic::Square0_1(1s)) RectF{tr3.x + tr3.w + px(2), fr.center().y - px(13), px(2), px(26)}.draw(t.ink);
                if (!m_tc_query.isEmpty())
                    text_left_center(format_str(tr(Str::TcSearchCount), {Format(search_hits)}), 15, Vec2{fr.x + fr.w - px(110), fr.center().y},
                                     t.ink_muted);
                if (m_tc_ctl < 0) focus_ring(fr.rounded(fr.h / 2));
                if (hovered(fr)) Cursor::RequestStyle(CursorStyle::IBeam);
                break;
            }
            case PlayedGame: {
                // The game's ball, its name, its count and its last play on this PC (a play, not an unlock).
                if (f.hover > 0) rr.rounded(px(14)).draw(with_alpha(t.surface_alt, f.hover));
                draw_pressed(rr.rounded(px(14)), f);
                ball_icon(Vec2{r.x + px(26), r.center().y}, px(13), game_color(owned[(size_t)it.game].game));
                const double x0 = r.x + px(52), w0 = r.w - px(66);
                const int got = p ? p->unlocked() : 0, total = p ? (int)p->achievements.size() : 0;
                const String cnt = format_str(tr(Str::TcPlayedCount), {Format(got), Format(total)});
                const double cw = text_width(cnt, 16) + px(8);
                text_fit(gname, 19, 14, Vec2{x0, r.y + r.h * 0.34}, w0 - cw, t.ink);
                text_left_center(cnt, 16, Vec2{r.x + r.w - px(14) - cw + px(8), r.y + r.h * 0.34}, t.ink);
                const String when = it.group.empty() ? tr(Str::TcNotPlayedHere)
                                                     : last_played_line(it.group);
                text_fit(when, 16, 12, Vec2{x0, r.y + r.h * 0.72}, w0, t.ink_muted);
                if (focused) focus_ring(rr.rounded(px(14)));
                break;
            }
            case MissHeader: {
                ball_icon(Vec2{r.x + px(20), r.y + r.h * 0.55}, px(11), game_color(owned[(size_t)it.game].game));
                int left = 0;
                for (const Achievement& x : p->achievements) left += x.type == app::cheevos::AchType::Missable && !x.unlocked ? 1 : 0;
                const String cnt = format_str(tr(Str::TcMissLeft), {Format(left)});
                const double cw = text_width(cnt, 15) + px(8);
                text_fit(gname, 19, 14, Vec2{r.x + px(40), r.y + r.h * 0.55}, r.w - px(56) - cw, t.ink);
                text_left_center(cnt, 15, Vec2{r.x + r.w - cw, r.y + r.h * 0.55}, t.warning_text);
                break;
            }
            case Unlock:
            case Miss: {
                if (f.hover > 0) rr.rounded(px(14)).draw(with_alpha(t.surface_alt, f.hover));
                draw_pressed(rr.rounded(px(14)), f);
                const RectF br{r.x + px(8), r.y + (r.h - L.badge) / 2, L.badge, L.badge};
                draw_badge(br, *a);
                const double tx2 = br.x + br.w + px(14);
                // The game's name as a little cart label, the points and the time, on the right.
                double right = rr.x + rr.w - px(10);
                String when;
                if (it.kind == Unlock && m_tc_section == card::Section::Recent && it.group.size() >= 16) when = u8(it.group.substr(11, 5));
                if (!when.isEmpty()) {
                    const double ww = text_width(when, 15);
                    text_left_center(when, 15, Vec2{right - ww, r.y + r.h * 0.32}, t.ink_muted);
                    right -= ww + px(10);
                }
                const String pts = format_str(tr(Str::BcPointsShort), {Format(a->points)});
                const double pw = text_width(pts, 15);
                text_left_center(pts, 15, Vec2{right - pw, r.y + r.h * 0.32}, t.ink_muted);
                right -= pw + px(10);
                if (it.kind == Unlock) {
                    const std::string& gid = owned[(size_t)it.game].game;
                    const std::string sn = gi >= 0 && !m_games[(size_t)gi].game.short_name.empty() ? m_games[(size_t)gi].game.short_name
                                                                                                   : app::cart_label(gi >= 0 ? m_games[(size_t)gi].game.title : gid).name;
                    const String lab = u8(sn).uppercased();
                    const double lw = std::min(text_width(lab, 13) + px(14), px(150));
                    const double lbh = std::max(px(22), line_height(13) + px(4));
                    const RectF lr{right - lw, r.y + r.h * 0.32 - lbh / 2, lw, lbh};
                    lr.rounded(px(4)).draw(game_color(gid));
                    text_fit(lab, 13, 12, Vec2{lr.x + px(7), lr.center().y}, lr.w - px(13), game_label_ink(gid)); // a pixel spare: the width measured above must fit
                    right = lr.x - px(10);
                }
                text_fit(u8(a->title), 20, 14, Vec2{tx2, r.y + r.h * 0.32}, right - tx2, a->unlocked ? t.ink : t.ink_muted);
                text_fit(u8(a->description), 16, 12, Vec2{tx2, r.y + r.h * 0.70}, rr.x + rr.w - px(10) - tx2, t.ink_muted);
                if (focused) focus_ring(rr.rounded(px(14)));
                break;
            }
            case AlmostTile:
            case PlaqueTile: {
                const std::string& gid = owned[(size_t)it.game].game;
                const RoundRect tr4 = rr.rounded(px(16));
                tr4.draw(t.surface_alt);
                if (f.hover > 0) tr4.draw(with_alpha(t.ink, 0.04 * f.hover));
                draw_pressed(tr4, f);
                // The game's label colour as a swatch down the left edge.
                RectF{rr.x, rr.y, px(10), rr.h}.rounded(px(16), 0, 0, px(16)).draw(game_color(gid));
                const double x0 = rr.x + px(26), w0 = rr.w - px(40);
                const double l1 = rr.y + rr.h * 0.27, l2 = rr.y + rr.h * 0.55, l3 = rr.y + rr.h * 0.80;
                if (it.kind == AlmostTile) {
                    const card::Almost& al = it.almost;
                    text_fit(gname, 20, 14, Vec2{x0, l1}, w0, t.ink);
                    // A bar: gold for hardcore, silver for softcore only.
                    const RectF bar{x0, l2 - px(6), w0 * 0.5, px(12)};
                    bar.rounded(px(6)).draw(t.surface.lerp(t.ink_muted, 0.15));
                    const int hcn = p->unlocked_hardcore(), got = al.got;
                    if (got > 0) RectF{bar.x, bar.y, bar.w * got / al.total, bar.h}.rounded(px(6)).draw(t.medal_silver);
                    if (hcn > 0) RectF{bar.x, bar.y, bar.w * hcn / al.total, bar.h}.rounded(px(6)).draw(t.medal_gold);
                    const String line = al.to_master ? format_str(tr(Str::TcAlmostMaster), {Format(al.got), Format(al.total), Format(al.left)})
                                                     : format_str(tr(Str::TcAlmostLine), {Format(al.got), Format(al.total), Format(al.left), Format(al.points_left)});
                    text_fit(line, 16, 12, Vec2{bar.x + bar.w + px(12), l2}, w0 - bar.w - px(12), t.ink);
                    if (al.next >= 0)
                        text_fit(format_str(tr(Str::BcNext), {u8(p->achievements[(size_t)al.next].title)}), 16, 12, Vec2{x0, l3}, w0, t.accent_text);
                } else {
                    const card::Plaque& pl = it.plaque;
                    const RectF mark{x0, rr.center().y - px(22), px(64), px(44)};
                    plaque_mark(mark, pl.level, pl.reopened > 0, t);
                    const double x1 = mark.x + mark.w + px(16), w1 = rr.x + rr.w - px(14) - x1;
                    text_fit(gname, 20, 14, Vec2{x1, l1}, w1, t.ink);
                    const Str lv = pl.level == Ribbon::Mastered ? Str::BcMastered : pl.level == Ribbon::Completed ? Str::BcCompleted : Str::BcBeaten;
                    String line = tr(lv);
                    if (pl.reopened > 0 && pl.level >= Ribbon::Completed)
                        line = tr(pl.level == Ribbon::Mastered ? Str::TcMasteredBefore : Str::TcCompletedBefore);
                    if (!pl.at.empty()) line = format_str(U"{0} · {1}", {line, u8(app::badges::short_date(pl.at, false))});
                    text_fit(line, 16, 12, Vec2{x1, l2}, w1, t.ink_muted);
                    if (pl.reopened > 0) {
                        const String nw = format_str(tr(Str::TcHallNew), {Format(pl.reopened)});
                        const double nwid = text_width(nw, 14) + px(16);
                        const RectF nr{x1, l3 - px(11), nwid, px(22)};
                        nr.rounded(px(11)).draw(with_alpha(t.toast_link, 0.25));
                        text_center(nw, 14, nr.center(), t.ink);
                    }
                }
                if (focused) focus_ring(tr4);
                break;
            }
            default: break;
            }
            if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
            if (f.fired && !m_tc_sc.s.held()) {
                m_tc_row = stop;
                m_tc_ctl = -1;
                open_item = i;
            }
        }
        Graphics2D::SetScissorRect(old_clip);
    }
    edge_fades(view, Axis::Y, m_tc_sc.offset(), max_ref, t.surface);
    if (max_ref > 0) scrollbar(RectF{view.x + view.w - px(10), view.y + px(4), px(8), view.h - px(8)}, m_tc_sc, view.h / px(1), live);
    wanted.insert(wanted.end(), ahead.begin(), ahead.end());
    tc_want_pictures(wanted);
    if (std::exchange(m_tc_test_enter, false)) activate = true;
    if (activate && !stops.empty()) open_item = stops[(size_t)m_tc_row];

    // For the checks: what the card shows, once each time it changes (never the account's name).
    {
        char b[768];
        std::string cons;
        for (const auto& c : consoles) cons += " " + c.shelf + " " + std::to_string(c.percent()) + "%";
        snprintf(b, sizeof b,
                 "%s, %zu row(s), %s%s%s, stars %d (%s), hardcore %u pts, softcore %u pts, site total %s, unlocked %d, started %d of %d, "
                 "beaten %d, mastered %d, subsets %d of %d, by console%s, card %.0fx%.0f, side %.0f, badges %.0f px, rows %.0f px, %s, %s, %s",
                 card::section_id(m_tc_section), stops.size(), state_said.c_str(), pill_said.empty() ? "" : ", ", pill_said.c_str(),
                 stars.count, card::tier_name(tier), tot.hardcore_points, tot.softcore_points, m_ra->score >= 0 ? "shown" : "none", tot.unlocked,
                 tot.started, tot.with_set, tot.beaten, tot.mastered, tot.subset_unlocked, tot.subset_total, cons.c_str(), cr.w, cr.h, L.side_w, L.badge, L.row, L.two_columns ? "two columns" : "one column",
                 chips_squeezed ? "chips share the row" : "chips at their size", side_max > 0 ? "side column scrolls" : "side column fits");
        std::string said = b;
        {
            int played = 0;
            for (const auto& row : dv.recent.rows) played += row.group.empty() && row.ach < 0 && !row.at.empty() ? 1 : 0;
            said += "; recent " + std::to_string(dv.recent.session) + " this session, " + std::to_string(played) + " played";
            if (*names_said) said += ", " + std::string(names_said);
        }
        for (const card::Owned& o : owned) {
            said += "; " + o.game;
            if (!o.p) said += " not asked";
            else if (o.p->failed && !o.p->unlocks_known) said += " not read";
            else if (o.p->ra_id == 0 || o.p->achievements.empty()) said += " no set";
            else said += " " + std::to_string(o.p->unlocked()) + " of " + std::to_string(o.p->achievements.size()) + " (" +
                         std::to_string(o.p->unlocked_hardcore()) + " hardcore)";
        }
        if (said != m_tc_logged) PV_LOG("Trainer Card shows: %s", (m_tc_logged = said).c_str());
    }

    if (open_item >= 0) {
        const Item& it = items[(size_t)open_item];
        if (it.game >= 0 && gi_of[(size_t)it.game] >= 0) {
            g_ui.play(Sfx::Tick);
            uint32_t id = 0;
            const GameProgress* p = owned[(size_t)it.game].p;
            if (it.ach >= 0) id = p->achievements[(size_t)it.ach].id;
            else if (it.kind == AlmostTile && it.almost.next >= 0) id = p->achievements[(size_t)it.almost.next].id;
            tc_open_game(gi_of[(size_t)it.game], id);
            return;
        }
    }
    if (pressed == 0) {
        g_ui.play(Sfx::Tick);
        if (m_tc_queue.active()) {
            tc_cancel_queue(); // the queue's look on its way closes at once
            PV_LOG("achievements view: Refresh all cancelled");
        } else {
            tc_refresh(true);
        }
    }
    if (pressed == 3) {
        close_trainer_card("Sign in again");
        open_sign_in_mark();
        return;
    }
    if (pressed == 1) close_trainer_card("its close button");
}

} // namespace pv::ui
