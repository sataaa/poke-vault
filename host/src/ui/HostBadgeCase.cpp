// The Badge Case: the selected game's achievements in a panel that slides out of a tab on the left
// window edge (the mirror of the Pokédex dock). On the Library it docks beside the shelf and
// follows the selection; on Saves and the stage it opens over the page. The badges come from
// RetroAchievements' media host while the player is signed in, kept on this PC. Unlock dates show
// only for a game whose times this run knows (never kept).
#include <algorithm>
#include <cmath>

#include "../app/BadgeCase.hpp"
#include "../app/UnlockMoments.hpp"
#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"
#include "TipKeys.hpp"

namespace pv::ui {

namespace bc = app::badges;
using app::cheevos::Achievement;
using app::cheevos::AchType;
using app::cheevos::GameProgress;

namespace {

String u8(const std::string& s) { return Unicode::FromUTF8(s); }
String fill(const String& pattern, const String& arg) { return pattern.replaced(U"{}", arg); }

constexpr double kSlide = 0.2; // the panel slides out in 200 ms

// The control stops: the Show segments, the refresh, the type toggles, Sort, Next and Close.
enum Stop { kAll = 0, kMissing, kUnlocked, kRefresh, kMissableChip, kProgressionChip, kWinChip, kSortStop, kNextStop, kCloseStop, kStops };

ColorF metal(const Theme& t, bool hard) { return hard ? t.medal_gold : t.medal_silver; }
ColorF metal_edge(const Theme& t, bool hard) { return hard ? t.medal_gold_edge : t.medal_silver_edge; }

// A padlock, `s` wide, its body's top left near `at`.
void padlock(const Vec2& c, double s, const ColorF& body, const ColorF& ink) {
    Circle{c, s * 0.62}.draw(ColorF{0, 0, 0, 0.35});
    Circle{c.movedBy(0, -s * 0.12), s * 0.22}.drawFrame(s * 0.09, ink);
    RectF{Arg::center = c.movedBy(0, s * 0.12), s * 0.56, s * 0.42}.rounded(s * 0.08).draw(body);
    Circle{c.movedBy(0, s * 0.1), s * 0.06}.draw(ink);
}

// A small clock (an unlock not confirmed yet).
void clock_mark(const Vec2& c, double r, const ColorF& face, const ColorF& ink) {
    Circle{c, r}.draw(face);
    Circle{c, r}.drawFrame(r * 0.18, ink);
    Line{c, c.movedBy(0, -r * 0.55)}.draw(LineStyle::RoundCap, r * 0.18, ink);
    Line{c, c.movedBy(r * 0.45, 0)}.draw(LineStyle::RoundCap, r * 0.18, ink);
}

// The type marks: a triangle with "!", a double chevron, a flag. Never colour alone.
void type_icon(AchType type, const Vec2& c, double s, const ColorF& ink, const ColorF& warn) {
    if (type == AchType::Missable) {
        Triangle{c.movedBy(0, -s * 0.5), c.movedBy(s * 0.55, s * 0.42), c.movedBy(-s * 0.55, s * 0.42)}.draw(warn);
        RectF{Arg::center = c.movedBy(0, -s * 0.02), s * 0.12, s * 0.38}.draw(ColorF{1, 1, 1});
        Circle{c.movedBy(0, s * 0.28), s * 0.07}.draw(ColorF{1, 1, 1});
    } else if (type == AchType::Progression) {
        for (double dx : {-0.22, 0.2}) {
            const Vec2 a = c.movedBy((dx - 0.16) * s, -s * 0.36), b = c.movedBy((dx + 0.16) * s, 0), d = c.movedBy((dx - 0.16) * s, s * 0.36);
            LineString{a, b, d}.draw(LineStyle::RoundCap, s * 0.14, ink);
        }
    } else if (type == AchType::Win) {
        Line{c.movedBy(-s * 0.32, -s * 0.46), c.movedBy(-s * 0.32, s * 0.48)}.draw(LineStyle::RoundCap, s * 0.12, ink);
        Quad{c.movedBy(-s * 0.3, -s * 0.46), c.movedBy(s * 0.42, -s * 0.3), c.movedBy(s * 0.42, -s * 0.3), c.movedBy(-s * 0.3, -s * 0.04)}.draw(ink);
    }
}

// A dashed frame around `r` (an unlock seen in the log, not confirmed yet).
void dashed_frame(const RectF& r, double w, const ColorF& c) {
    const Vec2 a = r.tl(), b = r.tr(), d = r.br(), e = r.bl();
    for (const Line& l : {Line{a, b}, Line{b, d}, Line{d, e}, Line{e, a}}) l.draw(LineStyle::SquareDot, w, c);
}

// A refresh mark: an open circle with an arrow head (no font glyph needed).
void refresh_mark(const Vec2& c, double r, const ColorF& ink) {
    Circle{c, r}.drawArc(40_deg, 290_deg, r * 0.12, r * 0.12, ink);
    const Vec2 tip = c + Vec2{std::sin(40_deg), -std::cos(40_deg)} * r;
    Triangle{tip + Vec2{r * 0.45, -r * 0.05}, tip + Vec2{-r * 0.2, -r * 0.45}, tip + Vec2{-r * 0.1, r * 0.35}}.draw(ink);
}

// A small down-pointing triangle (a menu that opens).
void menu_caret(const Vec2& c, double s, const ColorF& ink) {
    Triangle{c + Vec2{-s, -s * 0.5}, c + Vec2{s, -s * 0.5}, c + Vec2{0, s * 0.6}}.draw(ink);
}

constexpr double kTitle = bc::kTitleRef, kDesc = bc::kDescRef;

} // namespace

// --- which game, where --------------------------------------------------------------------------

bool HostApp::bc_docked() const { return m_tab == Tab::Library && !running() && !m_games.empty(); }

bool HostApp::bc_overlay() const { return m_bc_open && !bc_docked() && !m_bc_beside; }

app::panelkeys::Place HostApp::bc_place() const {
    app::panelkeys::Place p;
    p.open = m_bc_open;
    p.shown = m_bc_k > 0;
    p.pressed_recently = Scene::FrameCount() - m_bc_press_frame < 30;
    p.hysteresis = px(16);
    // Only on the stage of handhelds (a TV and console never), at the places they are going to.
    if (!running() || m_tab != Tab::Library || solo() || stadium() || m_onboarding) {
        p.slots_known = true; // over the page: never beside
        return p;
    }
    const auto& c = m_stage_cache[0];
    if (c.slots.empty() || c.slots.size() != m_hh.size()) return p; // a handheld starting or ending: as it was
    p.slots_known = true;
    const double top = px(124), bottom = page_h() - hint_band_h();
    const bc::PanelLayout L = bc::panel_layout(page_w(), top, bottom, g_ui.u, g_ui.display);
    std::vector<app::StageRect> devices;
    for (const app::StageSlot& sl : c.slots) devices.push_back({sl.x, sl.y, sl.w, sl.h});
    // Narrowed a little when a handheld is close (never below the panel's smallest width).
    p.full_w = L.w;
    p.min_w = std::min(L.w, 440.0);
    p.room = app::moments::beside_room({0, top, L.w, bottom - top}, devices, px(16));
    return p;
}

void HostApp::bc_keys_to_game() {
    if (m_focus >= 0 && m_focus < (int)m_hh.size() && m_hh[m_focus]->live()) m_pending_game_focus = m_hh[m_focus]->serial;
}

void HostApp::update_bc_beside() {
    app::panelkeys::State s = bc_keys_state();
    const app::panelkeys::Change ch = app::panelkeys::place(s, bc_place());
    bc_keys_apply(s);
    if (ch == app::panelkeys::Change::None) return;
    if (ch == app::panelkeys::Change::ToBeside && !m_bc_keys) bc_keys_to_game(); // nothing of a game is covered
    PV_LOG("achievements panel: %s", ch == app::panelkeys::Change::ToBeside ? "beside the games (no scrim; the game keeps the keys)" : "over the stage");
}

bool HostApp::bc_panel_keys() const { return m_bc_open && (bc_overlay() || m_bc_keys) && m_modal == Modal::None && !m_dex_open; }

int HostApp::bc_target() const {
    if (m_tab == Tab::Saves) return m_sv_cart >= 0 && m_sv_cart < (int)m_games.size() ? m_sv_cart : -1;
    if (running()) {
        const Handheld* s = solo();
        const int f = s ? solo_index() : m_focus;
        return f >= 0 && f < (int)m_hh.size() ? m_hh[f]->game : -1;
    }
    return m_selected >= 0 && m_selected < (int)m_games.size() ? m_selected : -1;
}

bool HostApp::bc_tab_shown() const {
    return !m_onboarding && !solo() && m_tab != Tab::Settings && !m_dex_open && m_dex_k <= 0 && m_modal == Modal::None;
}

RectF HostApp::bc_tab_rect() const {
    const bc::TabRect r = bc::tab_rect(page_w(), page_h(), g_ui.u, g_ui.display, running() && m_tab == Tab::Library && m_bc_medal_only);
    return RectF{r.x, r.y, r.w, r.h};
}

app::StageRect HostApp::bc_keep_clear() const {
    if (solo() || m_onboarding) return {};
    const bc::TabRect r = bc::tab_rect(page_w(), page_h(), g_ui.u, g_ui.display, false);
    return bc::tab_keep_clear(r, g_ui.u);
}

double HostApp::bc_width() const {
    return bc::panel_layout(page_w(), 0, page_h(), g_ui.u, g_ui.display).w;
}

const GameProgress* HostApp::bc_progress(int game) {
    if (game < 0 || game >= (int)m_games.size()) return nullptr;
    for (const auto& a : progress_asks())
        if (a.game == m_games[game].game.id)
            for (const auto& g : m_rp)
                if (g.game == a.game && g.md5 == a.md5) return &g;
    return nullptr;
}

bool HostApp::bc_hash_known(int game) {
    if (game < 0 || game >= (int)m_games.size()) return false;
    for (const auto& a : progress_asks())
        if (a.game == m_games[game].game.id) return true;
    return false;
}

// --- opening and closing ------------------------------------------------------------------------

void HostApp::open_badge_case(const char* how) {
    if (m_bc_open) return;
    if (m_solo_serial) leave_solo("the achievements panel"); // never drawn into a fullscreen game
    if (m_tab == Tab::Settings) switch_tab(Tab::Library);
    close_dex();
    close_handheld_menu();
    m_cable_menu = 0;
    m_cart_menu = -1;
    close_volume();
    m_bc_open = true;
    // Opened again while it was still closing beside the games: it stays there, the game's keys too.
    m_bc_keys = !(m_bc_beside && m_bc_k > 0);
    if (m_bc_k <= 0) m_bc_beside = false;
    m_bc_open_frame = Scene::FrameCount();
    m_bc_zone = BcZone::List;
    m_bc_sort_open = false;
    m_bc_unseen = 0;
    m_bc_shown_game = -2; // follow the target from scratch
    m_zone = Zone::Content;
    m_keys_used_frame = Scene::FrameCount();
    g_ui.play(Sfx::Seat);
    PV_LOG("achievements panel opened (%s): %s", how, bc_docked() ? "docked beside the shelf" : "over the page");
    update_bc_beside(); // on the stage, beside the games when it touches none
}

void HostApp::close_badge_case(const char* how) {
    if (!m_bc_open) return;
    m_bc_open = false;
    m_bc_keys = false;
    m_bc_sort_open = false;
    // Beside the games it stays beside them (no scrim) until it has gone.
    if (m_bc_beside) bc_keys_to_game();
    m_keys_used_frame = Scene::FrameCount();
    g_ui.play(Sfx::Seat);
    bc_seen(m_bc_shown_game);
    m_bc_shown_game = -2;
    save_badge_case_state();
    PV_LOG("achievements panel closed (%s)", how);
}

void HostApp::toggle_badge_case(const char* how) {
    if (m_bc_open) close_badge_case(how);
    else open_badge_case(how);
}

void HostApp::bc_seen(int game) {
    // The NEW tags and the set-update chip the panel showed are seen now (they stay while it shows the game).
    if (game < 0 || game >= (int)m_games.size()) return;
    for (GameProgress& g : m_rp) {
        if (g.game != m_games[game].game.id) continue;
        if (app::cheevos::mark_seen(g)) m_bc_seen_dirty = true; // its subsets' rows too
    }
}

void HostApp::save_badge_case_state() {
    // NEW tags the panel has shown are kept as seen.
    if (!m_bc_seen_dirty || !m_ra) return;
    m_bc_seen_dirty = false;
    save_rp();
}

// --- asking the service -------------------------------------------------------------------------

void HostApp::bc_ask(int game, bool force) {
    if (!m_ra || m_ra_refused || game < 0 || game >= (int)m_games.size()) return;
    const std::string id = m_games[game].game.id;
    if (force && m_bc_fetch) { // Refresh: pictures that failed are asked again
        m_bc_fetch->forget_failures();
        m_bc_want_sig.clear();
    }
    if (m_rp_job) {
        m_bc_ask_wait = force ? -2 - game : game; // after the look on its way
        return;
    }
    const auto& asks = progress_asks();
    auto it = std::find_if(asks.begin(), asks.end(), [&](const auto& a) { return a.game == id; });
    if (it == asks.end()) return;
    std::string url = app::cheevos::kLoginUrl;
    if (m_opts.mute) {
        if (m_opts.achievements_server.empty()) return; // a muted run asks only its pretend service
        url = m_opts.achievements_server;
    }
    const double now = Scene::Time();
    if (const auto at = m_rp_asked_at.find(id); at != m_rp_asked_at.end() && now - at->second < (force ? 10.0 : 60.0) && !m_rp_ran.count(id)) return;
    app::cheevos::GameAsk ask = *it;
    const GameProgress* held = bc_progress(game);
    const std::string today = platform::timestamp_human().substr(0, 10);
    // No set for this ROM (the service does not know it): kept for the day like a set, unless Refresh.
    if (!force && held && !held->failed && held->ra_id == 0 && held->unlocks_known && held->set_fetched == today) return;
    // Sets at most once a day (or on Refresh): otherwise only the unlocks are asked.
    if (!force && held && !held->failed && held->ra_id != 0 && held->set_fetched == today && !held->achievements.empty() &&
        held->subsets_known) {
        ask.set = held->achievements;
        ask.subsets = held->subsets;
        ask.ra_id = held->ra_id;
        ask.title = held->title;
    }
    m_rp_asked_at[id] = now;
    m_rp_job_games = {id};
    m_rp_job_seq = m_rp_seq;
    m_rp_line.clear();
    PV_LOG("achievements panel: asking%s about %s (%s)", m_opts.mute ? " the checks' pretend service" : " RetroAchievements", id.c_str(),
           ask.set.empty() ? "its set and unlocks" : "its unlocks; the set was read today");
    m_rp_job = std::make_unique<app::cheevos::ProgressJob>(url, *m_ra, std::vector<app::cheevos::GameAsk>{ask});
}

// --- badge pictures -----------------------------------------------------------------------------

bool HostApp::bc_may_fetch() const {
    // A muted run fetches only from the checks' pretend service on this PC.
    if (m_opts.mute && m_opts.achievements_server.empty()) return false;
    return bc::may_fetch(m_ra.has_value(), m_ra_refused, true);
}

const Texture* HostApp::bc_picture(const Achievement& a, bool grey) {
    const std::string key = bc::badge_key(a.badge);
    if (key.empty()) return nullptr;
    if (!m_bc_cache) m_bc_cache = std::make_unique<bc::Cache>(bc::cache_dir(m_paths.root));
    BadgePic& p = m_bc_pics[key];
    if (!p.colour && !p.tried) {
        p.tried = true;
        if (m_bc_cache->has(key)) {
            Image img{Unicode::Widen(platform::path_utf8(m_bc_cache->file_of(key)))};
            if (img.isEmpty()) {
                // A damaged picture: it goes, and is fetched again once; after that a placeholder for the run.
                const bool again = m_bc_cache->damaged(key);
                PV_LOG("badge %s: the stored picture could not be read%s", key.c_str(), again ? "; fetched again" : "; a placeholder for this run");
                if (again) {
                    if (m_bc_fetch) m_bc_fetch->retry(key);
                    p.tried = false;
                    m_bc_want_sig.clear();
                } else {
                    p.failed = true;
                    if (m_bc_fetch) m_bc_fetch->fail(key);
                }
            } else {
                m_bc_cache->touch(key);
                p.colour = Texture{img};
                // Locked: the same picture made grey here (no second download), at 60 % brightness.
                for (auto& px_ : img) {
                    const double l = (0.299 * px_.r + 0.587 * px_.g + 0.114 * px_.b) * 0.6;
                    px_.r = px_.g = px_.b = (uint8)std::clamp(l + 40, 0.0, 255.0);
                }
                p.grey = Texture{img};
            }
        }
    }
    const Texture& t = grey ? p.grey : p.colour;
    return t ? &t : nullptr;
}

void HostApp::bc_want_pictures(const GameProgress& g, const std::vector<int>& order) {
    if (!bc_may_fetch()) return;
    std::vector<std::pair<std::string, std::string>> want;
    std::string sig;
    const bool loopback = m_opts.mute && !m_opts.achievements_server.empty();
    for (int i : order) {
        if (i < 0 || i >= (int)g.achievements.size()) continue;
        const Achievement& a = g.achievements[(size_t)i];
        const std::string key = bc::badge_key(a.badge);
        if (key.empty()) continue;
        const auto it = m_bc_pics.find(key);
        if (it != m_bc_pics.end() && (it->second.colour || it->second.failed)) continue;
        const std::string url = bc::badge_url(a, loopback);
        if (url.empty() || (m_opts.mute && url.rfind("http://127.0.0.1:", 0) != 0)) continue; // checks: never the real host
        want.push_back({key, url});
        sig += key + ",";
    }
    (void)sig;
    m_bc_panel_wants = std::move(want);
    bc_send_wants();
}

void HostApp::bc_send_wants() {
    // The unlock toasts' badges first (shown or waiting: each shows only a few seconds, and its game
    // may never have been listed in the panel), then the panel's.
    if (!bc_may_fetch()) return;
    std::vector<std::pair<std::string, std::string>> toasts;
    auto add = [&](const app::toast::Toast& t) {
        if (t.kind != app::toast::Kind::Unlock || t.badge.empty() || t.badge_url.empty()) return;
        const std::string key = bc::badge_key(t.badge);
        if (key.empty()) return;
        const auto it = m_bc_pics.find(key);
        if (it != m_bc_pics.end() && (it->second.colour || it->second.failed)) return;
        if (m_opts.mute && t.badge_url.rfind("http://127.0.0.1:", 0) != 0) return; // checks: never the real host
        toasts.push_back({key, t.badge_url});
    };
    for (const auto& t : m_toasts.shown) add(t);
    for (const auto& t : m_toasts.waiting) add(t);
    for (const auto& [badge, url] : charm_badges()) {
        app::toast::Toast t{0, app::toast::Kind::Unlock, "", "", 0};
        t.badge = badge;
        t.badge_url = url;
        add(t);
    }
    const auto want = bc::merge_wants(toasts, m_bc_panel_wants);
    std::string sig;
    for (const auto& w : want) sig += w.first + ",";
    if (sig == m_bc_want_sig) return;
    m_bc_want_sig = sig;
    if (want.empty()) return;
    if (!m_bc_fetch) m_bc_fetch = std::make_unique<bc::Fetcher>(bc::cache_dir(m_paths.root));
    if (!toasts.empty()) PV_LOG("badge pictures: %zu for the unlock toasts asked first", toasts.size());
    m_bc_fetch->want(want);
}

void HostApp::poll_badge_case() {
    bc_send_wants();
    if (m_bc_fetch) {
        for (const std::string& key : m_bc_fetch->take_done()) {
            auto it = m_bc_pics.find(key);
            if (it != m_bc_pics.end()) it->second.tried = false; // read it on the next draw
        }
        if (const std::string note = m_bc_fetch->take_failure_note(); !note.empty()) PV_LOG("achievements panel: %s", note.c_str());
    }
    // The game the panel shows, once it stayed picked a moment.
    if (m_bc_ask_game >= 0 && Scene::Time() >= m_bc_ask_at) {
        const int g = m_bc_ask_game;
        m_bc_ask_game = -1;
        if (m_bc_open && g == m_bc_shown_game) bc_ask(g, false);
    }
    // A look that waited for the one on its way.
    if (m_bc_ask_wait != -1 && !m_rp_job) {
        const int w = m_bc_ask_wait;
        m_bc_ask_wait = -1;
        bc_ask(w <= -2 ? -2 - w : w, w <= -2);
    }
}

void HostApp::forget_badge_case() {
    m_bc_fetch.reset();
    m_bc_pics.clear();
    m_bc_want_sig.clear();
    m_bc_panel_wants.clear();
    m_bc_unseen = 0;
    bc::Cache cache(bc::cache_dir(m_paths.root));
    if (!cache.forget_all()) PV_LOG("achievements panel: the badge pictures could not all be removed");
}

// A badge in its frame: the picture (or a same-size placeholder), the frame its unlock earned, and
// the mark that tells the frames apart without colour (padlock, star notch, clock). As an unlock
// plays: the frame drawn `frame_k` of the way on, its metal `gold` of the way from silver to gold
// (-1: the mode's), and a light `sweep` of the way across it (-1: none).
void HostApp::draw_badge(const RectF& r, const Achievement& a, double frame_k, double gold, double sweep) {
    const Theme& t = T();
    const bc::Frame fr = bc::frame_of(a);
    const bool locked = fr == bc::Frame::Locked;
    const bool hard = gold >= 0 ? gold >= 0.5 : fr == bc::Frame::Hardcore || fr == bc::Frame::PendingHardcore;
    const bool pending = fr == bc::Frame::PendingSoftcore || fr == bc::Frame::PendingHardcore;
    const double rad = r.w * 0.16;
    const Texture* tex = bc_picture(a, locked);
    const RectF in = locked ? r : r.stretched(-std::max(2.0, r.w * 0.06));
    if (tex) {
        const ScopedRenderStates2D smooth{SamplerState::ClampLinear};
        in.rounded(rad * 0.8)(*tex).draw();
    } else {
        in.rounded(rad * 0.8).draw(t.surface_alt);
        Shape2D::Star(in.w * 0.24, in.center()).draw(with_alpha(t.ink_muted, locked ? 0.35 : 0.6));
    }
    const double fw = std::max(2.0, r.w * 0.05);
    if (locked) {
        r.rounded(rad).drawFrame(std::max(1.5, r.w * 0.035), 0, with_alpha(t.ink_muted, 0.3));
        padlock(Vec2{r.x + r.w * 0.8, r.y + r.h * 0.8}, r.w * 0.3, ColorF{0.97}, hex6(0x3A2A31)); // light on either theme
        return;
    }
    if (pending) {
        dashed_frame(r.stretched(-fw / 2), fw, with_alpha(metal(t, hard), 0.6));
        clock_mark(Vec2{r.x + r.w * 0.82, r.y + r.h * 0.82}, r.w * 0.13, t.surface, t.ink);
        return;
    }
    if (frame_k <= 0) return;
    const ColorF face = gold >= 0 ? t.medal_silver.lerp(t.medal_gold, clamp01(gold)) : metal(t, hard);
    const ColorF edge = gold >= 0 ? t.medal_silver_edge.lerp(t.medal_gold_edge, clamp01(gold)) : metal_edge(t, hard);
    const double k = clamp01(frame_k);
    r.rounded(rad).drawFrame(fw * (0.4 + 0.6 * k), 0, with_alpha(face, k));
    r.stretched(px(0.5)).rounded(rad).drawFrame(std::max(1.0, fw * 0.3), 0, with_alpha(edge, k));
    if (hard) { // the star notch on the frame's top edge
        const Vec2 c{r.center().x, r.y + fw * 0.4};
        Circle{c, r.w * 0.12 * k}.draw(with_alpha(face, k));
        Shape2D::Star(r.w * 0.1 * k, c).draw(with_alpha(edge, k));
    }
    if (sweep >= 0 && sweep <= 1) {
        // One light across the frame, left to right, slanted.
        const double x = r.x - r.w * 0.35 + sweep * r.w * 1.7, w = r.w * 0.22;
        const Rect old = Graphics2D::GetScissorRect();
        const ScopedRenderStates2D clip{RasterizerState::SolidCullNoneScissor};
        const Mat3x2 m = Graphics2D::GetLocalTransform();
        const RectF on = RectF{r.x + m._31, r.y + m._32, r.w, r.h};
        Graphics2D::SetScissorRect(on.asRect());
        Quad{Vec2{x, r.y}, Vec2{x + w, r.y}, Vec2{x + w - r.w * 0.3, r.y + r.h}, Vec2{x - r.w * 0.3, r.y + r.h}}.draw(
            ColorF{1, 1, 1, 0.55 * std::sin(sweep * 3.14159265)});
        Graphics2D::SetScissorRect(old);
    }
}

void HostApp::draw_badge_moment(const RectF& r, const Achievement& a, const app::moments::Look& l, const std::string& game) {
    if (l.ball > 0) {
        // The catch: the app's own ball in the badge's place, in the game's colour.
        catch_ball(r.center(), r.w * 0.4, game_color(game), l.tilt, l.ball_turn, l.stars >= 0 ? 1 - l.stars : 0.0);
        return;
    }
    // It turns on its upright axis: grey with its padlock, then in colour as its frame draws on.
    const Transformer2D turn{Mat3x2::Scale(std::max(0.001, l.flip), 1.0, r.center())};
    Achievement grey = a, on = a;
    grey.unlocked = grey.hardcore = grey.pending = false;
    on.unlocked = true;
    on.pending = false;
    if (l.colour < 1) draw_badge(r, grey);
    if (l.colour > 0) {
        const Float4 was = Graphics2D::GetColorMul();
        const ScopedColorMul2D fade{ColorF{was.x, was.y, was.z, was.w * clamp01(l.colour)}};
        draw_badge(r, on, l.frame, l.gold, l.sweep);
    }
}

// --- the tab ------------------------------------------------------------------------------------

void HostApp::draw_badge_case_tab() {
    if (!bc_tab_shown() || m_bc_k > 0) return;
    const Theme& t = T();
    const RectF r = bc_tab_rect();
    const bool medal_only = r.h < px(100);
    const int game = bc_target();
    const GameProgress* p = m_ra ? bc_progress(game) : nullptr;
    const bool has_set = p && p->ra_id != 0 && !p->achievements.empty();
    const int got = has_set ? p->unlocked() : 0, hc = has_set ? p->unlocked_hardcore() : 0, total = has_set ? (int)p->achievements.size() : 0;
    note_clickable(r);
    const Feel f = feel(tipkey::kBadgeTab, r.mouseOver() && !g_ui.mouse_consumed);
    // Rounded on its right side only: the left corners lie past the window's edge.
    const RoundRect rr = medal_only ? RoundRect{r.x - r.h / 2, r.y, r.w + r.h / 2, r.h, r.h / 2} : RoundRect{r.x - px(26), r.y, r.w + px(26), r.h, px(26)};
    rr.drawShadow(Vec2{px(6), px(8)}, px(22), 0, hex(0x5A1E3240));
    rr.draw(t.badge_case);
    draw_texture_pattern(r, t.band_texture);
    draw_feel(rr, f, true);
    // The medal: grey without a set (or signed out), silver with softcore unlocks only, gold with any hardcore one.
    const ColorF m = !has_set || got == 0 ? ColorF{0.55, 0.55, 0.58} : hc > 0 ? t.medal_gold : t.medal_silver;
    const double mr = medal_only ? std::min(r.h, r.w) * 0.32 : px(18);
    const Vec2 mc = medal_only ? Vec2{r.x + r.w * 0.45, r.center().y} : Vec2{r.x + px(12 + 18), r.y + px(14 + 18)};
    Circle{mc, mr + px(4)}.draw(t.dark ? t.focus : ball::white);
    Circle{mc, mr}.draw(m);
    Shape2D::Star(mr * 0.55, mc).draw(has_set && got > 0 ? (hc > 0 ? t.medal_gold_edge : t.medal_silver_edge) : ColorF{0.4, 0.4, 0.44});
    if (m_ra && m_ra_refused) { // the refused mark
        const Vec2 dc = mc + Vec2{mr * 0.8, mr * 0.8};
        Circle{dc, px(7)}.draw(t.warning);
        text_center(U"!", 12, dc, t.band);
    }
    if (!medal_only) {
        RectF{r.x, r.y + px(66), r.w, px(4)}.draw(ColorF{0, 0.35});
        const String label = !m_ra || !has_set ? (p && p->ra_id == 0 ? tr(Str::BcTabNoSet) : tr(Str::BcKicker))
                                               : U"{} {}/{}"_fmt(tr(Str::BcKicker), got, total);
        const double size = std::min(17.0, 17.0 * px(134) / text_width(label, 17));
        const Vec2 pivot{r.x + px(14) + px(17 * 1.2), r.y + px(82)};
        const Transformer2D rot{Mat3x2::Rotate(90_deg, pivot)};
        text(label, size, pivot, t.band_ink);
    }
    // Unlocks the panel has not shown yet, or a set update.
    String flag;
    if (m_bc_unseen > 0) flag = U"+{}"_fmt(m_bc_unseen);
    else if (has_set && p->set_added > 0) flag = tr(Str::BcNew);
    if (!flag.isEmpty()) {
        const double fw = std::max(px(30), text_width(flag, 13) + px(10));
        const RectF fr2{r.x + r.w - fw * 0.6, r.y - px(8), fw, px(22)};
        fr2.rounded(px(11)).draw(t.accent);
        text_center(flag, 13, fr2.center(), t.accent_ink);
    }
    if (f.over) {
        Cursor::RequestStyle(CursorStyle::Hand);
        const String tip = game >= 0 ? fill(tr(Str::BcTabTip), u8(m_games[game].game.title)) : tr(Str::BcTabTipNone);
        tooltip_offer(tipkey::kBadgeTab, r, tip, false);
    }
    if (f.fired) open_badge_case("its tab");
    if (m_opts.data_dir) {
        char line[240];
        snprintf(line, sizeof line, "achievements tab: %s at %.0f,%.0f,%.0fx%.0f, %d of %d (%d hardcore)%s", medal_only ? "medal only" : "whole",
                 r.x, r.y, r.w, r.h, got, total, hc, flag.isEmpty() ? "" : (", flag " + flag.toUTF8()).c_str());
        if (m_bc_tab_logged != line) PV_LOG("%s", (m_bc_tab_logged = line).c_str());
    }
}

// --- the panel ----------------------------------------------------------------------------------

bool HostApp::badge_case_takes_pointer() {
    if (m_onboarding) return false;
    // Beside the games: a press beside the panel leaves the keys to the page (a game picked by it).
    if (m_bc_open && m_bc_beside && m_bc_k > 0 && mouse_down()) {
        app::panelkeys::State s = bc_keys_state();
        if (app::panelkeys::press(s, m_bc_rect.mouseOver())) PV_LOG("achievements panel: a press in it, the keys to it (Esc gives them back to the game)");
        bc_keys_apply(s);
        if (m_bc_rect.mouseOver()) m_bc_press_frame = Scene::FrameCount();
    }
    if (m_bc_k > 0 && (bc_overlay() || m_bc_rect.mouseOver())) {
        // A press in the docked panel gives it the keys.
        if (mouse_down() && m_bc_rect.mouseOver()) {
            m_bc_keys = true;
            m_bc_press_frame = Scene::FrameCount();
        }
        return true;
    }
    return bc_tab_shown() && m_bc_k <= 0 && bc_tab_rect().mouseOver();
}

Achievement* HostApp::bc_achievement(int game, int index) {
    if (game < 0 || game >= (int)m_games.size()) return nullptr;
    for (GameProgress& g : m_rp)
        if (g.game == m_games[game].game.id && index >= 0 && index < (int)g.achievements.size()) return &g.achievements[(size_t)index];
    return nullptr;
}

void HostApp::bc_log(const std::string& said) {
    if (!m_opts.data_dir || said == m_bc_logged) return;
    m_bc_logged = said;
    PV_LOG("achievements panel: %s", said.c_str());
}

void HostApp::bc_keys_simple(bool& close) {
    // A panel with no list (signed out, no set, the first look): only closing.
    if (!bc_panel_keys() || Scene::FrameCount() == m_keys_used_frame) return;
    if (bc_docked() && nav_right()) {
        m_bc_keys = false;
        m_zone = Zone::Content;
        m_keys_used_frame = Scene::FrameCount();
        g_ui.play(Sfx::Tick);
    }
    (void)close;
}

void HostApp::bc_list_keys(const GameProgress& g, const std::vector<bc::Entry>& rows, const std::vector<double>& ys, const RectF& view,
                           int& pressed, bool& jump_next, int next, bc::Sort& sort, const std::vector<bc::Sort>& sorts, bool& close) {
    (void)close;
    const bool keys = bc_panel_keys() && Scene::FrameCount() != m_keys_used_frame && m_bc_k >= 1;
    // A subset's header (its own Show) and Choose subsets take the focus like a row.
    auto is_row = [&](int i) {
        return i >= 0 && i < (int)rows.size() && (rows[(size_t)i].index >= 0 || rows[(size_t)i].group == "subset" || rows[(size_t)i].group == "choose");
    };
    auto set_of = [&](int i) -> uint32_t {
        const int k = i >= 0 && i < (int)rows.size() ? rows[(size_t)i].set : 0;
        return k > 0 && k <= (int)m_bc_list_sets.size() ? m_bc_list_sets[(size_t)k - 1] : 0;
    };
    auto first_row = [&] {
        for (int i = 0; i < (int)rows.size(); i++)
            if (is_row(i)) return i;
        return -1;
    };
    if (!is_row(m_bc_row)) {
        // The focused row went (a filter): the nearest row after it, else before.
        int r = -1;
        for (int i = std::max(0, m_bc_row); i < (int)rows.size() && r < 0; i++)
            if (is_row(i)) r = i;
        for (int i = std::min(m_bc_row, (int)rows.size() - 1); i >= 0 && r < 0; i--)
            if (is_row(i)) r = i;
        m_bc_row = r < 0 ? 0 : r;
    }
    auto follow = [&](bool force) {
        // The focused row in view, when it moved or a key asked: the wheel and a drag scroll freely
        // past it, and only a new focus, a key, or the row changing place brings it back.
        if (!is_row(m_bc_row)) return;
        const double top = ys[(size_t)m_bc_row], bottom = ys[(size_t)m_bc_row + 1], off = px(m_bc_sc.offset());
        const bool moved = m_bc_row != m_bc_follow_row || top != m_bc_follow_top || bottom != m_bc_follow_bottom;
        m_bc_follow_row = m_bc_row, m_bc_follow_top = top, m_bc_follow_bottom = bottom;
        if (!moved && !force) return;
        double want = off;
        if (top - px(40) < off) want = std::max(0.0, top - px(40));
        else if (bottom > off + view.h) want = bottom - view.h;
        if (std::abs(want - off) > 0.5) m_bc_sc.s.jump(want / px(1));
    };
    auto step_show = [&](int d) {
        // In a subset's section: that subset's own Show.
        if (const uint32_t set = m_bc_zone == BcZone::List ? set_of(m_bc_row) : 0) {
            bc_step_sub_show(set, d);
            return;
        }
        m_bc_show = (bc::Show)(((int)m_bc_show + d + 3) % 3);
        g_ui.play(Sfx::Tick);
    };
    // The clicks of this frame.
    if (pressed >= kAll && pressed <= kUnlocked) {
        m_bc_show = (bc::Show)pressed;
        g_ui.play(Sfx::Tick);
    } else if (pressed == kRefresh) {
        bc_ask(m_bc_shown_game, true);
        g_ui.play(Sfx::Tick);
    } else if (pressed >= kMissableChip && pressed <= kWinChip) {
        m_bc_types ^= 1u << (pressed - kMissableChip);
        g_ui.play(Sfx::Tick);
    } else if (pressed == kSortStop) {
        m_bc_sort_open = !m_bc_sort_open;
        m_bc_sort_focus = (int)(std::find(sorts.begin(), sorts.end(), sort) - sorts.begin());
        g_ui.play(Sfx::Tick);
    } else if (pressed == kCloseStop) {
        close_badge_case("its close button");
        return;
    }
    auto do_jump = [&] {
        // Next: the list shows that achievement, open.
        if (next < 0) return;
        bool shown = false;
        for (int i = 0; i < (int)rows.size(); i++)
            if (rows[(size_t)i].index == next) m_bc_row = i, shown = true;
        if (!shown) { // hidden by the filters: all of them shown again (the row is found next frame)
            m_bc_show = bc::Show::All;
            m_bc_types = 0;
            m_bc_row = 0;
        }
        m_bc_expanded = g.achievements[(size_t)next].id;
        m_bc_zone = BcZone::List;
        g_ui.play(Sfx::Tick);
    };
    if (jump_next) do_jump();
    if (!keys || m_bc_sort_open) {
        follow(jump_next);
        return;
    }
    bool used = false;
    // Type to jump: letters go to the next title starting with them (a second's buffer).
    m_bc_jump_t += g_ui.dt;
    if (m_bc_jump_t > 1.0) m_bc_jump.clear();
    for (const char32 ch : TextInput::GetRawInput()) {
        if (!IsAlnum(ch) && ch != U' ') continue;
        const bool again = m_bc_jump.size() == 1 && (char)ToLower(ch) == m_bc_jump[0];
        if (!again) m_bc_jump.push_back((char)ToLower(ch));
        m_bc_jump_t = 0;
        const int to = bc::jump_to(rows, g, m_bc_jump, std::max(0, m_bc_row), again);
        if (to >= 0) {
            m_bc_row = to;
            m_bc_zone = BcZone::List;
            g_ui.play(Sfx::Tick);
        }
        used = true;
    }
    // Show steps by LB/RB, or Tab / Shift+Tab (letters are type-to-jump here).
    const bool tab = KeyTab.down() && !KeyControl.pressed(); // Ctrl+Tab: the next game
    const bool pad_show_prev = pad_pressed(app::nav::Button::TabPrev) || (tab && KeyShift.pressed()),
               pad_show_next = pad_pressed(app::nav::Button::TabNext) || (tab && !KeyShift.pressed());
    if (pad_show_prev || pad_show_next) step_show(pad_show_next ? 1 : -1), used = true;
    if (pad_pressed(app::nav::Button::Extra)) {
        m_bc_sort_open = true;
        m_bc_sort_focus = (int)(std::find(sorts.begin(), sorts.end(), sort) - sorts.begin());
        g_ui.play(Sfx::Tick);
        used = true;
    }
    if (KeyF5.down() || (pad_pressed(app::nav::Button::Undo) && !undo_acts())) {
        bc_ask(m_bc_shown_game, true);
        g_ui.play(Sfx::Tick);
        used = true;
    }
    if (m_bc_zone == BcZone::List) {
        const int page_rows = std::max(1, (int)(view.h / std::max(1.0, ys.size() > 1 ? (ys.back() / std::max<size_t>(1, rows.size())) : 1.0)));
        auto move = [&](int d, int count) {
            int r = m_bc_row, moved = 0;
            for (int i = m_bc_row + d; i >= 0 && i < (int)rows.size() && moved < count; i += d)
                if (is_row(i)) r = i, moved++;
            if (r != m_bc_row) {
                m_bc_row = r;
                g_ui.play(Sfx::Tick);
            }
            return moved > 0;
        };
        if (nav_down()) move(1, 1), used = true;
        if (nav_up()) {
            if (!move(-1, 1)) { // above the first row: the controls
                m_bc_zone = BcZone::Controls;
                m_bc_ctl = (int)m_bc_show;
                g_ui.play(Sfx::Tick);
            }
            used = true;
        }
        if (KeyPageDown.down() || pad_pressed(app::nav::Button::PageNext)) move(1, page_rows), used = true;
        if (KeyPageUp.down() || pad_pressed(app::nav::Button::PagePrev)) move(-1, page_rows), used = true;
        if (KeyHome.down()) m_bc_row = std::max(0, first_row()), used = true;
        if (KeyEnd.down()) {
            for (int i = (int)rows.size() - 1; i >= 0; i--)
                if (is_row(i)) {
                    m_bc_row = i;
                    break;
                }
            used = true;
        }
        if ((nav_enter() || key_space()) && is_row(m_bc_row) && rows[(size_t)m_bc_row].index < 0) {
            if (rows[(size_t)m_bc_row].group == "subset") bc_step_sub_show(set_of(m_bc_row), 1);
            else open_ra_page(app::cheevos::game_page_url(m_bc_list_ra_id), "the achievements panel's Choose subsets (Enter)");
            used = true;
        } else if ((nav_enter() || key_space()) && is_row(m_bc_row)) {
            const uint32_t id = g.achievements[(size_t)rows[(size_t)m_bc_row].index].id;
            m_bc_expanded = m_bc_expanded == id ? 0 : id;
            g_ui.play(Sfx::Tick);
            used = true;
        }
        if (nav_right() && bc_docked()) { // to the shelf
            m_bc_keys = false;
            m_zone = Zone::Content;
            g_ui.play(Sfx::Tick);
            used = true;
        }
    } else {
        // The control stops in reading order; the type toggles only when the set has types.
        std::vector<int> stops = {kAll, kMissing, kUnlocked, kRefresh};
        if (bc::has_types(g)) stops.insert(stops.end(), {kMissableChip, kProgressionChip, kWinChip});
        stops.push_back(kSortStop);
        if (next >= 0) stops.push_back(kNextStop);
        stops.push_back(kCloseStop);
        int at = (int)(std::find(stops.begin(), stops.end(), m_bc_ctl) - stops.begin());
        if (at >= (int)stops.size()) at = 0;
        if (nav_right() && at + 1 < (int)stops.size()) m_bc_ctl = stops[(size_t)at + 1], g_ui.play(Sfx::Tick), used = true;
        if (nav_left() && at > 0) m_bc_ctl = stops[(size_t)at - 1], g_ui.play(Sfx::Tick), used = true;
        if (nav_down()) {
            m_bc_zone = BcZone::List;
            m_bc_row = std::max(0, first_row());
            g_ui.play(Sfx::Tick);
            used = true;
        }
        if (nav_enter() || key_space()) {
            used = true;
            const int c = m_bc_ctl;
            if (c >= kAll && c <= kUnlocked) m_bc_show = (bc::Show)c, g_ui.play(Sfx::Tick);
            else if (c == kRefresh) bc_ask(m_bc_shown_game, true), g_ui.play(Sfx::Tick);
            else if (c >= kMissableChip && c <= kWinChip) m_bc_types ^= 1u << (c - kMissableChip), g_ui.play(Sfx::Tick);
            else if (c == kSortStop) {
                m_bc_sort_open = true;
                m_bc_sort_focus = (int)(std::find(sorts.begin(), sorts.end(), sort) - sorts.begin());
                g_ui.play(Sfx::Tick);
            } else if (c == kNextStop) {
                do_jump();
            } else if (c == kCloseStop) {
                close_badge_case("its close button (Enter)");
                return;
            }
        }
    }
    if (used) m_keys_used_frame = Scene::FrameCount();
    follow(used || jump_next);
}

bc::Show HostApp::bc_sub_show(uint32_t set_id) const {
    const auto it = m_bc_sub_show.find(set_id);
    return it == m_bc_sub_show.end() ? bc::Show::All : it->second;
}

void HostApp::bc_step_sub_show(uint32_t set_id, int d) {
    if (set_id == 0) return;
    m_bc_sub_show[set_id] = (bc::Show)(((int)bc_sub_show(set_id) + d + 3) % 3);
    g_ui.play(Sfx::Tick);
}

void HostApp::draw_bc_subset_header(const app::cheevos::Subset& sub, const RectF& r, double pad, int row, bool pointer) {
    const Theme& t = T();
    const bool focused = row == m_bc_row && m_bc_zone == BcZone::List && bc_panel_keys();
    RectF{r.x + pad, r.y + px(6), r.w - 2 * pad, px(1)}.draw(with_alpha(t.ink_muted, 0.3));
    // Its tag (its kind and name, as the site marks a subset), then its count and points on the right.
    const int n = (int)sub.achievements.size(), got = sub.unlocked(), hc = sub.unlocked_hardcore();
    const String count = format_str(tr(Str::BcSubsetCount), {Format(got), Format(n), Format(sub.points_unlocked()), Format(sub.points())});
    const double l1 = r.y + px(14) + line_height(16) / 2 + px(4);
    const double cw = text_width(count, 16);
    text_right_center(count, 16, Vec2{r.x + r.w - pad, l1}, t.ink_muted);
    subset_tag(Vec2{r.x + pad, l1}, tr(subset_kind_str(sub.type)), u8(sub.title), 16, r.w - 2 * pad - cw - px(14));
    // Its own Show: All · Missing · Unlocked, small; then a bar of its progress (gold hardcore, silver softcore).
    const double ch = px(32), y2 = r.y + r.h - px(10) - ch;
    const Str words[3] = {Str::BcShowAll, Str::BcShowMissing, Str::BcShowUnlocked};
    const bc::Show show = bc_sub_show(sub.set_id);
    double x = r.x + pad, total_w = 0;
    for (Str w : words) total_w += text_width(tr(w), 15) + px(22);
    const RectF whole{x, y2, total_w, ch};
    whole.rounded(ch / 2).draw(t.surface_alt);
    for (int i = 0; i < 3; i++) {
        const String w = tr(words[i]);
        const RectF sr{x, y2, text_width(w, 15) + px(22), ch};
        const bool on = (int)show == i;
        const Feel f = feel(pointer ? sr : RectF{});
        if (on) sr.rounded(ch / 2).draw(t.accent);
        draw_feel(sr.rounded(ch / 2), f, on);
        text_center(w, 15, sr.center(), on ? t.accent_ink : t.ink);
        if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
        if (f.fired) {
            m_bc_sub_show[sub.set_id] = (bc::Show)i;
            m_bc_row = row;
            m_bc_zone = BcZone::List;
            m_bc_keys = true;
            g_ui.play(Sfx::Tick);
        }
        x += sr.w;
    }
    const double bx = whole.x + whole.w + px(16), bw = r.x + r.w - pad - bx;
    if (bw > px(24) && n > 0) {
        const RectF bar{bx, y2 + ch / 2 - px(4), bw, px(8)};
        bar.rounded(px(4)).draw(t.surface_alt.lerp(t.ink_muted, 0.12));
        if (got > 0) RectF{bar.x, bar.y, bar.w * got / n, bar.h}.rounded(px(4)).draw(t.medal_silver);
        if (hc > 0) RectF{bar.x, bar.y, bar.w * hc / n, bar.h}.rounded(px(4)).draw(t.medal_gold);
    }
    if (focused) {
        const RectF fr{r.x + px(8), r.y + px(10), r.w - px(16), r.h - px(12)};
        focus_ring(fr.rounded(px(14)));
        tooltip_offer(key_of(fr), fr, tr(Str::BcSubsetShowTip), true);
    }
}

void HostApp::draw_bc_sort_menu(const std::vector<bc::Sort>& sorts, bc::Sort sort, const app::dates::GameDates* d) {
    const Theme& t = T();
    static const Str names[] = {Str::BcSortUnlocked, Str::BcSortSet, Str::BcSortNewest, Str::BcSortPoints, Str::BcSortRarest, Str::BcSortType};
    // Newest first without this run's times: shown greyed with its reason, never picked.
    auto usable = [&](size_t i) { return bc::sort_enabled(sorts[i], d); };
    const double pad_w = px(8);
    double w = px(220);
    for (bc::Sort s : sorts) w = std::max(w, text_width(tr(names[(int)s]), 18) + px(64));
    for (size_t i = 0; i < sorts.size(); i++)
        if (!usable(i)) w = std::max(w, text_width(tr(Str::BcNewestOff), 14) + px(42) + pad_w * 2 + px(4));
    const double ih = std::max(px(44), line_height(18) + px(16)), pad = px(8);
    const double ih_off = std::max(ih, line_height(18) + line_height(14) + px(14)); // a greyed row with its reason
    double menu_h = pad * 2;
    for (size_t i = 0; i < sorts.size(); i++) menu_h += usable(i) ? ih : ih_off;
    const RectF menu{m_bc_sort_anchor.x + m_bc_sort_anchor.w - w, m_bc_sort_anchor.y + m_bc_sort_anchor.h + px(6), w, menu_h};
    const RoundRect mr = menu.rounded(px(14));
    mr.drawShadow(Vec2{0, px(8)}, px(20), 0, t.modal_shadow);
    mr.draw(t.surface);
    mr.drawFrame(px(1.5), 0, with_alpha(t.ink_muted, 0.3));
    const bool keys = bc_panel_keys() && Scene::FrameCount() != m_keys_used_frame;
    // The focus never rests on a greyed row: the keys step over it.
    auto step = [&](int from, int dir) {
        for (int i = from + dir; i >= 0 && i < (int)sorts.size(); i += dir)
            if (usable((size_t)i)) return i;
        return from;
    };
    if (m_bc_sort_focus < 0 || m_bc_sort_focus >= (int)sorts.size() || !usable((size_t)m_bc_sort_focus)) {
        const int fwd = step(std::max(-1, std::min(m_bc_sort_focus, (int)sorts.size() - 1)), 1);
        m_bc_sort_focus = fwd >= 0 && fwd < (int)sorts.size() && usable((size_t)fwd) ? fwd : 0;
    }
    if (keys) {
        if (nav_down()) {
            const int to = step(m_bc_sort_focus, 1);
            if (to != m_bc_sort_focus) m_bc_sort_focus = to, g_ui.play(Sfx::Tick);
        }
        if (nav_up()) {
            const int to = step(m_bc_sort_focus, -1);
            if (to != m_bc_sort_focus) m_bc_sort_focus = to, g_ui.play(Sfx::Tick);
        }
    }
    int chosen = -1;
    if (keys && (nav_enter() || key_space()) && usable((size_t)m_bc_sort_focus)) chosen = m_bc_sort_focus;
    double ry = menu.y + pad;
    for (size_t i = 0; i < sorts.size(); i++) {
        const bool ok = usable(i);
        const RectF r{menu.x + pad, ry, menu.w - 2 * pad, ok ? ih : ih_off};
        ry += r.h;
        const Feel f = feel(ok ? r : RectF{});
        const bool on = sorts[i] == sort;
        if (f.hover > 0) r.rounded(px(10)).draw(with_alpha(t.surface_alt, f.hover));
        if (on) Circle{r.x + px(18), r.center().y, px(5)}.draw(t.accent);
        if (ok) {
            text_left_center(tr(names[(int)sorts[i]]), 18, Vec2{r.x + px(34), r.center().y}, t.ink);
        } else {
            const double l1 = line_height(18), l2 = line_height(14), top = r.center().y - (l1 + l2) / 2;
            text_left_center(tr(names[(int)sorts[i]]), 18, Vec2{r.x + px(34), top + l1 / 2}, with_alpha(t.ink_muted, 0.75));
            text_fit(tr(Str::BcNewestOff), 14, 12, Vec2{r.x + px(34), top + l1 + l2 / 2}, r.w - px(42), t.ink_muted);
        }
        if ((int)i == m_bc_sort_focus && keys) focus_ring(r.rounded(px(10)));
        if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
        if (f.fired) chosen = (int)i;
    }
    if (chosen >= 0 && chosen < (int)sorts.size()) {
        m_cfg.achievements_sort = bc::sort_id(sorts[(size_t)chosen]);
        m_save_config_later = true;
        m_bc_sort_open = false;
        m_bc_row = 0;
        m_bc_sc.s.jump(0);
        m_keys_used_frame = Scene::FrameCount();
        g_ui.play(Sfx::Tick);
        PV_LOG("achievements panel: sorted by %s", bc::sort_id(sorts[(size_t)chosen]));
    } else if (mouse_down() && !menu.mouseOver() && !m_bc_sort_anchor.mouseOver()) {
        m_bc_sort_open = false;
    }
}

void HostApp::draw_badge_case() {
    m_bc_k = g_ui.animations ? std::clamp(m_bc_k + (m_bc_open ? 1 : -1) * g_ui.dt / kSlide, 0.0, 1.0) : (m_bc_open ? 1.0 : 0.0);
    if (m_bc_open && (m_onboarding || m_tab == Tab::Settings || solo())) close_badge_case("the page changed");
    if (m_bc_k <= 0) {
        m_bc_rect = RectF{};
        return;
    }
    const Theme& t = T();
    const bool docked = bc_docked();
    const double top = running() && !docked ? px(124) : px(72);
    const double bottom = running() && m_tab == Tab::Library ? page_h() - hint_band_h() : content_bottom();
    bc::PanelLayout L = bc::panel_layout(page_w(), top, bottom, g_ui.u, g_ui.display);
    if (m_bc_beside && m_bc_beside_w > 0) {
        L.w = m_bc_beside_w;
        L.chip_words = L.w >= 560;
    }
    const double k = ease_out(m_bc_k);
    const bool live = m_bc_open && m_bc_k >= 1 && m_modal == Modal::None && !m_dex_open;
    const bool modal = g_ui.mouse_consumed;
    if (!docked && !m_bc_beside) {
        // Over the page (Saves, the stage): a scrim; a press beside the panel closes it.
        RectF{0, 0, (double)page_w(), (double)page_h()}.draw(with_alpha(t.scrim, k));
        if (live && !modal && mouse_down() && Cursor::PosF().x > L.w && Scene::FrameCount() != m_bc_open_frame && !m_bc_sort_open) {
            close_badge_case("a press beside it");
            return;
        }
    }
    // It slides out of the tab: 24 px and a fade.
    const RectF panel{-px(24) * (1 - k), top, L.w, bottom - top};
    m_bc_rect = panel;
    const ScopedColorMul2D fade{ColorF{1, k}};
    RoundRect{panel.x - px(18), panel.y, panel.w + px(18), panel.h, px(18)}.drawShadow(Vec2{px(6), 0}, px(24), 0, t.shadow);
    RoundRect{panel.x - px(18), panel.y, panel.w + px(18), panel.h, px(18)}.draw(t.surface);
    g_ui.mouse_consumed = modal || !live;
    const bool over_panel = panel.mouseOver();
    const Rect old_clip = Graphics2D::GetScissorRect();
    const ScopedRenderStates2D clip_state{RasterizerState::SolidCullNoneScissor};
    Graphics2D::SetScissorRect(RectF{0, panel.y, panel.x + panel.w, panel.h}.asRect());
    auto done = [&] {
        Graphics2D::SetScissorRect(old_clip);
        g_ui.mouse_consumed = modal || (live && (over_panel || (!docked && !m_bc_beside)));
    };

    // Which game: it follows the selection, the open cart, the focused game (asked again after a sign-in).
    if (m_ra.has_value() != m_bc_had_ra) {
        m_bc_had_ra = m_ra.has_value();
        if (m_bc_shown_game != -2) m_bc_shown_game = -3;
    }
    const int game = bc_target();
    if (game != m_bc_shown_game) {
        const bool first = m_bc_shown_game <= -2;
        bc_seen(m_bc_shown_game);
        save_badge_case_state();
        m_bc_shown_game = game;
        m_bc_row = 0;
        m_bc_expanded = 0;
        m_bc_sc.s.jump(0);
        m_bc_swap_t = first ? 1.0 : 0.0;
        m_bc_jump.clear();
        // Walking the shelf asks nothing until a game stays picked a moment (the first one at once).
        m_bc_ask_game = game;
        m_bc_ask_at = Scene::Time() + (first ? 0.0 : 0.4);
        if (game >= 0) PV_LOG("achievements panel shows %s", m_games[game].game.id.c_str());
    }
    // Opened from the Trainer Card: at that achievement (the list scrolls to it once laid out).
    // Shown for another game (the target changed on the way): the pending row is dropped.
    if (m_bc_expand_pending && game >= 0 && m_games[game].game.id == m_bc_expand_game) {
        m_bc_expanded = m_bc_expand_pending;
        m_bc_expand_pending = 0;
        m_bc_expand_scroll = true;
        m_bc_zone = BcZone::List;
    } else if (m_bc_expand_pending && game >= 0) {
        m_bc_expand_pending = 0;
        m_bc_expand_game.clear();
    }
    m_bc_swap_t += g_ui.dt;
    const double swap = g_ui.animations ? clamp01(m_bc_swap_t / 0.12) : 1.0;

    // The header band: kicker, the game's name, the close button.
    const RectF head{panel.x, panel.y, panel.w, L.header};
    RoundRect{head.x - px(18), head.y, head.w + px(18), head.h + px(18), px(18)}.draw(t.band);
    RectF{head.x, head.y + head.h, head.w, px(18)}.draw(t.surface);
    draw_texture_pattern(head, t.band_texture);
    if (t.dark) h_bar(RectF{head.x, head.y + head.h - px(6), head.w, px(6)});
    const double hx = head.x + px(20);
    const String name = game >= 0 ? u8(m_games[game].game.title) : String();
    if (game >= 0) ball_icon(Vec2{hx + px(14), head.center().y}, px(14), game_color(m_games[game].game.id));
    const double tx = hx + (game >= 0 ? px(38) : 0);
    const double close_d = std::min(L.header - px(14), px(52));
    const RectF close_r{head.x + head.w - px(14) - close_d, head.center().y - close_d / 2, close_d, close_d};
    // "All games ▶": the Trainer Card, on the kicker's line (no room taken from the list).
    double kicker_right = close_r.x - px(8);
    bool all_games = false;
    {
        const String link = tr(Str::TcAllGames);
        const double lw = text_width(link, 15);
        const RectF lr{close_r.x - px(12) - lw, head.y + L.header * 0.3 - px(11), lw, px(22)};
        if (lr.x > tx + px(60)) {
            const Feel f = feel(lr.stretched(px(4)));
            text_left_center(link, 15, Vec2{lr.x, lr.center().y}, f.over ? t.band_ink : t.band_muted);
            if (f.over) {
                RectF{lr.x, lr.y + lr.h - px(2), lr.w, px(1.5)}.draw(t.band_ink);
                Cursor::RequestStyle(CursorStyle::Hand);
                tooltip_offer(key_of(lr), lr, tr(Str::TcAllGamesTip), false);
            }
            all_games = f.fired;
            kicker_right = lr.x - px(12);
        }
    }
    text_fit(tr(Str::BcKicker), 15, 12, Vec2{tx, head.y + L.header * 0.3}, kicker_right - tx, t.band_muted);
    text_fit(name.isEmpty() ? tr(Str::BcKicker) : name, 24, 14, Vec2{tx, head.y + L.header * 0.66}, close_r.x - tx - px(8), t.band_ink);
    int pressed = -1;
    {
        const Feel f = feel(close_r);
        close_r.rounded(close_d / 2).draw(ColorF{1, 0.1});
        draw_feel(close_r.rounded(close_d / 2), f, true);
        const double a = close_d * 0.18;
        for (int sg : {-1, 1}) Line{close_r.center().movedBy(-a, -a * sg), close_r.center().movedBy(a, a * sg)}.draw(LineStyle::RoundCap, px(3), t.band_ink);
        if (m_bc_zone == BcZone::Controls && m_bc_ctl == kCloseStop && bc_panel_keys()) focus_ring(close_r.rounded(close_d / 2));
        if (f.over) {
            Cursor::RequestStyle(CursorStyle::Hand);
            tooltip_offer(key_of(close_r), close_r, tr(Str::BcCloseTip), false);
        }
        if (f.fired) pressed = kCloseStop;
    }

    if (all_games) {
        done();
        close_badge_case("All games");
        open_trainer_card("the panel's All games", RectF{});
        return;
    }
    const RectF body{panel.x, head.y + head.h, panel.w, panel.h - head.h};
    const GameProgress* p = m_ra && game >= 0 ? bc_progress(game) : nullptr;
    const bool asking = m_rp_job && game >= 0 &&
                        std::find(m_rp_job_games.begin(), m_rp_job_games.end(), m_games[game].game.id) != m_rp_job_games.end();
    const bool list_ok = p && p->ra_id != 0 && !p->achievements.empty() && !(p->failed && !p->unlocks_known);
    std::string said; // for the checks: what the panel shows
    const ScopedColorMul2D cross{ColorF{1, 0.25 + 0.75 * swap}};
    const double pad = px(20);

    auto calm = [&](const String& line, const String& muted, double y) {
        const double w = body.w - 2 * pad;
        text_box(line, 22, RectF{body.x + pad, y, w, px(120)}, t.ink);
        if (!muted.isEmpty())
            text_box(muted, 18, RectF{body.x + pad, y + text_box_height(line, 22, w) + px(12), w, px(100)}, t.ink_muted);
    };

    if (!m_ra || !list_ok || m_ra_refused) {
        if (m_ra && m_ra_refused) {
            // The saved sign-in was refused: what was seen stays on this PC; Sign in again.
            said = "sign-in refused";
            calm(tr(Str::RaRefusedLine), String(), body.y + pad);
            const String again = tr(Str::RaSignInAgain);
            const double bw = std::min(body.w - 2 * pad, pill_width(again, 20, 28));
            const RectF br{body.x + pad, body.y + pad + text_box_height(tr(Str::RaRefusedLine), 22, body.w - 2 * pad) + px(24), bw, px(56)};
            const bool focused = bc_panel_keys();
            if (pill_button(br, again, ButtonKind::Primary, focused, true, 20) ||
                (focused && live && (nav_enter() || key_space()) && Scene::FrameCount() != m_keys_used_frame)) {
                close_badge_case("Sign in again");
                done();
                open_sign_in_mark();
                return;
            }
        } else if (!m_ra) {
            // Signed out: an invitation; nothing is fetched.
            said = "signed out";
            const Vec2 mc{body.x + pad + px(40), body.y + px(80)};
            Circle{mc, px(40)}.draw(t.surface_alt);
            Circle{mc, px(30)}.draw(ColorF{0.6, 0.6, 0.63});
            Shape2D::Star(px(17), mc).draw(ColorF{0.42, 0.42, 0.46});
            const double tw = body.w - 2 * pad;
            text_box(tr(Str::BcSignedOut), 22, RectF{body.x + pad, mc.y + px(60), tw, px(120)}, t.ink);
            // Why it is worth it, in one muted line: badges for every game, and the account is free.
            const double why_y = mc.y + px(60) + text_box_height(tr(Str::BcSignedOut), 22, tw) + px(10);
            text_box(tr(Str::BcSignedOutWhy), 18, RectF{body.x + pad, why_y, tw, px(120)}, t.ink_muted);
            const String open = tr(Str::BcOpenSettings);
            const double bw = std::min(tw, pill_width(open, 20, 28));
            const RectF br{body.x + pad, why_y + text_box_height(tr(Str::BcSignedOutWhy), 18, tw) + px(20), bw, px(56)};
            const bool focused = bc_panel_keys();
            if (pill_button(br, open, ButtonKind::Primary, focused, true, 20) ||
                (focused && live && (nav_enter() || key_space()) && Scene::FrameCount() != m_keys_used_frame)) {
                close_badge_case("Open Settings");
                done();
                g_ui.play(Sfx::Tick);
                open_settings(app::settings::Category::Achievements, "the achievements panel's Open Settings", true);
                return;
            }
        } else if (game < 0) {
            said = "no game";
            calm(tr(Str::BcNoGame), String(), body.y + pad);
        } else if (!bc_hash_known(game)) {
            said = "rom unknown";
            calm(tr(Str::BcUnknownRom), String(), body.y + pad);
        } else if (p && p->ra_id == 0 && !p->failed) {
            said = "no set";
            calm(tr(Str::BcNoSet), tr(Str::BcNoSetMuted), body.y + pad);
        } else {
            // The first look: skeleton rows (never a spinner); or not read, or not asked yet.
            said = asking ? "first load" : p && p->failed ? "not read" : "not asked";
            text_fit(asking ? tr(Str::BcLoading) : p && p->failed ? tr(Str::BcNotRead) : tr(Str::BcNotAsked), 18, 14,
                     Vec2{body.x + pad, body.y + px(28)}, body.w - 2 * pad, t.ink_muted);
            const double shimmer = g_ui.animations ? 0.5 + 0.5 * std::sin(g_ui.clock * 4) : 0.5;
            for (int i = 0; i < 6; i++) {
                const double y = body.y + px(56) + i * L.row;
                if (y + L.row > body.y + body.h) break;
                const RectF b{body.x + pad, y + (L.row - L.badge) / 2, L.badge, L.badge};
                b.rounded(L.badge * 0.16).draw(t.surface_alt.lerp(t.ink_muted, 0.06 + 0.06 * shimmer));
                RectF{b.x + b.w + px(16), b.y + px(8), body.w * 0.45, px(16)}.rounded(px(8)).draw(t.surface_alt);
                RectF{b.x + b.w + px(16), b.y + px(36), body.w * 0.6, px(12)}.rounded(px(6)).draw(t.surface_alt);
            }
        }
        bool unused = false;
        bc_keys_simple(unused);
        bc_log(said + (docked ? ", docked" : ", over the page"));
        done();
        if (pressed == kCloseStop) close_badge_case("its close button");
        return;
    }

    // --- the progress block
    const int n = (int)p->achievements.size(), got = p->unlocked(), hc = p->unlocked_hardcore();
    const RectF prog{body.x, body.y, body.w, L.progress};
    const double ring_d = std::min(L.ring, L.progress - px(24));
    const Vec2 rc{prog.x + pad + ring_d / 2, prog.center().y};
    {
        // A Poké Ball outline: a gold arc for hardcore, then a silver arc for softcore only, the rest the track.
        const double rr = ring_d / 2, w = std::max(6.0, ring_d * 0.11);
        Circle{rc, rr - w / 2}.drawArc(0_deg, 360_deg, w / 2, w / 2, t.surface_alt.lerp(t.ink_muted, 0.12));
        const double fh = n ? (double)hc / n : 0, fs = n ? (double)(got - hc) / n : 0;
        if (fh > 0) Circle{rc, rr - w / 2}.drawArc(0_deg, fh * 360_deg, w / 2, w / 2, t.medal_gold);
        if (fs > 0) Circle{rc, rr - w / 2}.drawArc(fh * 360_deg, fs * 360_deg, w / 2, w / 2, t.medal_silver);
        const double inner = rr - w - px(3);
        Line{rc.movedBy(-inner, 0), rc.movedBy(inner, 0)}.draw(std::max(2.0, w * 0.35), with_alpha(t.ink, 0.25));
        Circle{rc, inner * 0.5}.draw(t.surface);
        Circle{rc, inner * 0.5}.drawFrame(std::max(2.0, w * 0.35), with_alpha(t.ink, 0.25));
        text_center(U"{}%"_fmt(n ? (int)std::floor(100.0 * got / n) : 0), 15, rc, t.ink);
    }
    const double cx = rc.x + ring_d / 2 + px(20), cw = prog.x + prog.w - pad - cx;
    const bc::Ribbon ribbon = bc::ribbon_of(*p);
    const int next = bc::next_step(*p);
    const double lh1 = line_height(26), lh2 = std::max(line_height(18), px(34)), lh3 = line_height(17);
    double ly = prog.center().y - (lh1 + lh2 + (next >= 0 ? lh3 : 0) + px(8)) / 2;
    text_fit(format_str(tr(Str::BcCount), {Format(got), Format(n)}), 26, 16, Vec2{cx, ly + lh1 / 2}, cw, t.ink);
    ly += lh1 + px(4);
    {
        const RectF pts = text_fit(format_str(tr(Str::BcPoints), {Format(p->points_unlocked()), Format(p->points())}), 18, 14,
                                   Vec2{cx, ly + lh2 / 2}, cw * 0.5, t.ink_muted);
        double px0 = pts.x + pts.w + px(10);
        // The mode pill: the mode the games play in now, so the player knows the frame an unlock gets.
        const bool hard_mode = m_cfg.achievements_hardcore;
        auto pill = [&](const String& word, bool gold, bool filled) {
            const double ph = px(32), pw = text_width(word, 16) + ph + px(6);
            if (px0 + pw > prog.x + prog.w - pad) return;
            const RectF r{px0, ly + (lh2 - ph) / 2, pw, ph};
            r.rounded(ph / 2).draw(filled ? metal(t, gold) : t.surface_alt);
            r.rounded(ph / 2).drawFrame(px(1.5), 0, metal_edge(t, gold));
            const Vec2 ic{r.x + ph * 0.5, r.center().y};
            if (gold) Shape2D::Star(ph * 0.26, ic).draw(filled ? t.medal_gold_edge : t.medal_gold);
            else Circle{ic, ph * 0.18}.draw(filled ? t.medal_silver_edge : t.medal_silver);
            text_left_center(word, 16, Vec2{r.x + ph * 0.85, r.center().y}, filled ? hex6(0x2B1F26) : t.ink);
            px0 = r.x + r.w + px(6);
        };
        pill(tr(hard_mode ? Str::BcHardcore : Str::BcSoftcore), hard_mode, false);
        if (ribbon == bc::Ribbon::Mastered) pill(tr(Str::BcMastered), true, true);
        else if (ribbon == bc::Ribbon::Completed) pill(tr(Str::BcCompleted), false, true);
        else if (ribbon == bc::Ribbon::Beaten) pill(tr(Str::BcBeaten), hc > 0, true);
    }
    ly += lh2 + px(4);
    bool jump_next = false;
    if (next >= 0) {
        const String line = fill(tr(Str::BcNext), u8(p->achievements[(size_t)next].title));
        const RectF nr = text_fit(line, 17, 13, Vec2{cx, ly + lh3 / 2}, cw, t.accent_text);
        const Feel f = feel(nr);
        if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
        if (f.fired) jump_next = true;
        if (m_bc_zone == BcZone::Controls && m_bc_ctl == kNextStop && bc_panel_keys()) focus_ring(nr.stretched(px(6), px(3)).rounded(px(8)));
    }
    if (p->set_added > 0) { // a set update: a chip on the block's top right corner
        const String chip_s = fill(tr(Str::BcSetUpdated), Format(p->set_added));
        const double cwid = text_width(chip_s, 15) + px(20);
        const RectF cr{prog.x + prog.w - pad - cwid, prog.y + px(6), cwid, px(26)};
        cr.rounded(px(13)).draw(with_alpha(t.toast_link, 0.25));
        text_center(chip_s, 15, cr.center(), t.ink);
    }

    // --- the control rows
    const std::vector<bc::Sort> sorts = bc::sorts_for(*p);
    // The unlock times known in this run (never kept): Newest first only with the service's.
    const app::dates::GameDates* const bd = m_rp_dates.of(m_games[game].game.id);
    bc::Sort sort = bc::sort_in_use(bc::sort_from_id(m_cfg.achievements_sort), *p, bd);
    const bool types_shown = bc::has_types(*p);
    const RectF row1{body.x + pad, prog.y + prog.h, body.w - 2 * pad, L.control};
    const RectF row2{row1.x, row1.y + L.control, row1.w, L.control};
    const double ch = std::min(L.control - px(8), px(44));
    auto ctl_focused = [&](int stop) { return m_bc_zone == BcZone::Controls && m_bc_ctl == stop && bc_panel_keys(); };
    {
        // Show: All · Missing · Unlocked, one segmented control.
        const Str words[3] = {Str::BcShowAll, Str::BcShowMissing, Str::BcShowUnlocked};
        double x = row1.x, total_w = 0;
        for (Str w : words) total_w += text_width(tr(w), 17) + px(28);
        const RectF whole{x, row1.center().y - ch / 2, total_w, ch};
        whole.rounded(ch / 2).draw(t.surface_alt);
        for (int i = 0; i < 3; i++) {
            const String w = tr(words[i]);
            const RectF sr{x, whole.y, text_width(w, 17) + px(28), ch};
            const bool on = (int)m_bc_show == i;
            const Feel f = feel(sr);
            if (on) sr.rounded(ch / 2).draw(t.accent);
            draw_feel(sr.rounded(ch / 2), f, on);
            text_center(w, 17, sr.center(), on ? t.accent_ink : t.ink);
            if (ctl_focused(i)) focus_ring(sr.rounded(ch / 2));
            if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
            if (f.fired) pressed = i;
            x += sr.w;
        }
        // The time of the last look and the refresh mark (or the offline pill) at the right end.
        const String at = m_rp_updated.size() >= 16 ? u8(m_rp_updated.substr(11, 5)) : String(U"–");
        const String label = asking ? tr(Str::BcLoading) : m_bc_offline ? fill(tr(Str::BcOffline), at) : at;
        const double w = std::min(row1.x + row1.w - x - px(8), text_width(label, 16) + ch + px(18));
        const RectF r{row1.x + row1.w - w, row1.center().y - ch / 2, w, ch};
        const Feel f = feel(r);
        r.rounded(ch / 2).draw(m_bc_offline ? with_alpha(t.warning, 0.16) : t.surface_alt);
        draw_feel(r.rounded(ch / 2), f, false);
        text_fit(label, 16, 12, Vec2{r.x + px(14), r.center().y}, r.w - ch - px(14), m_bc_offline ? t.warning_text : t.ink_muted);
        if (!asking) refresh_mark(Vec2{r.x + r.w - ch * 0.5, r.center().y}, ch * 0.22, t.ink_muted);
        if (ctl_focused(kRefresh)) focus_ring(r.rounded(ch / 2));
        if (f.over || ctl_focused(kRefresh)) {
            if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
            tooltip_offer(key_of(r), r, fill(tr(Str::BcRefreshTip), at), !f.over);
        }
        if (f.fired) pressed = kRefresh;
    }
    {
        // The type toggles (mark and count; words too on a wide panel), with Show; then Sort.
        double x = row2.x;
        if (types_shown) {
            const AchType kinds[3] = {AchType::Missable, AchType::Progression, AchType::Win};
            const unsigned bits[3] = {bc::kMissable, bc::kProgression, bc::kWin};
            const Str words[3] = {Str::BcMissable, Str::BcProgression, Str::BcWin};
            const Str tips[3] = {Str::BcMissableTip, Str::BcProgressionTip, Str::BcWinTip};
            for (int i = 0; i < 3; i++) {
                const int count = bc::type_count(*p, m_bc_show, kinds[i]);
                const String label = L.chip_words ? tr(words[i]) + U" " + Format(count) : Format(count);
                const RectF r{x, row2.center().y - ch / 2, ch * 0.8 + text_width(label, 16) + px(16), ch};
                const bool on = (m_bc_types & bits[i]) != 0;
                const Feel f = feel(r);
                r.rounded(ch / 2).draw(on ? t.accent : t.surface_alt);
                draw_feel(r.rounded(ch / 2), f, on);
                type_icon(kinds[i], Vec2{r.x + ch * 0.48, r.center().y}, ch * 0.42, on ? t.accent_ink : t.ink_muted, t.warning_text);
                text_left_center(label, 16, Vec2{r.x + ch * 0.82, r.center().y}, on ? t.accent_ink : t.ink);
                if (ctl_focused(kMissableChip + i)) focus_ring(r.rounded(ch / 2));
                if (f.over || ctl_focused(kMissableChip + i)) {
                    if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
                    tooltip_offer(key_of(r), r, fill(tr(tips[i]), Format(count)), !f.over);
                }
                if (f.fired) pressed = kMissableChip + i;
                x += r.w + px(8);
            }
        }
        static const Str names[] = {Str::BcSortUnlocked, Str::BcSortSet, Str::BcSortNewest, Str::BcSortPoints, Str::BcSortRarest, Str::BcSortType};
        const String sl = sort == bc::Sort::UnlockedFirst ? tr(Str::BcSort) : tr(names[(int)sort]);
        const double w = std::min(row2.x + row2.w - x, text_width(sl, 16) + px(52));
        const RectF r{row2.x + row2.w - w, row2.center().y - ch / 2, w, ch};
        const Feel f = feel(r);
        r.rounded(ch / 2).draw(t.surface_alt);
        draw_feel(r.rounded(ch / 2), f, false);
        text_fit(sl, 16, 12, Vec2{r.x + px(16), r.center().y}, r.w - px(44), t.ink);
        menu_caret(Vec2{r.x + r.w - px(20), r.center().y}, px(6), t.ink_muted);
        if (ctl_focused(kSortStop)) focus_ring(r.rounded(ch / 2));
        if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
        if (f.fired) pressed = kSortStop;
        m_bc_sort_anchor = r;
    }

    // --- the list
    const std::string today = platform::timestamp_human().substr(0, 10);
    // The game's own set, then each subset under a header of its own (its tag, its count and points,
    // its own Show), then the link to choose them on the site. The rows' indices go into `lp`: the
    // game's own achievements, then each subset's in turn (never counted with the game's).
    const bool subs = !p->subsets.empty();
    GameProgress joined;
    if (subs) {
        joined.achievements = p->achievements;
        for (const auto& sub : p->subsets) joined.achievements.insert(joined.achievements.end(), sub.achievements.begin(), sub.achievements.end());
    }
    const GameProgress& lp = subs ? joined : *p;
    std::vector<bc::Entry> rows = bc::list_rows(*p, m_bc_show, m_bc_types, sort, today, bd);
    if (subs) {
        if (rows.empty()) rows.push_back({-1, "empty", 0});
        int offset = (int)p->achievements.size();
        for (size_t k = 0; k < p->subsets.size(); k++) {
            const auto& sub = p->subsets[k];
            GameProgress sg;
            sg.achievements = sub.achievements;
            rows.push_back({-1, "subset", (int)k + 1});
            std::vector<bc::Entry> its = bc::list_rows(sg, bc_sub_show(sub.set_id), bc::has_types(sg) ? m_bc_types : 0, sort, today, bd);
            if (its.empty()) rows.push_back({-1, "empty", (int)k + 1});
            for (bc::Entry e : its) {
                if (e.index >= 0) e.index += offset;
                e.set = (int)k + 1;
                rows.push_back(std::move(e));
            }
            offset += (int)sub.achievements.size();
        }
        rows.push_back({-1, "choose", (int)p->subsets.size()});
    }
    const double sub_h = std::max(px(96), line_height(16) * 2 + px(44));
    const double list_y = row2.y + row2.h + px(6);
    const RectF view{body.x, list_y, body.w - px(14), body.y + body.h - list_y - px(8)};
    const double header_h = std::max(px(34), line_height(17) + px(12));
    const double text_x = pad + L.badge + px(14);
    const double right_w = px(84); // the points pill and the type mark
    std::vector<double> ys(rows.size() + 1, 0.0);
    std::vector<String> extra(rows.size());
    for (size_t i = 0; i < rows.size(); i++) {
        double h = rows[i].index < 0 ? (rows[i].group == "subset" ? sub_h : rows[i].group == "choose" ? header_h + px(10) : header_h) : L.row;
        if (rows[i].index >= 0 && lp.achievements[(size_t)rows[i].index].id == m_bc_expanded) {
            // The open row: the whole description, when and how it was unlocked, its type, its rarity.
            const Achievement& a = lp.achievements[(size_t)rows[i].index];
            String lines = u8(a.description);
            const String mode = tr(a.hardcore ? Str::BcHardcore : Str::BcSoftcore);
            if (a.unlocked) {
                // A time only when this run knows it (the service's, or seen as it happened); never kept.
                const std::string when = app::dates::latest(a, bd);
                String date;
                if (!when.empty()) date = format_str(tr(Str::BcUnlockedAt), {u8(bc::short_date(when, true)), mode});
                else if (a.pending) date = tr(Str::BcPendingLine);
                else date = fill(tr(Str::BcUnlockedUnknown), mode);
                if (a.pending && !when.empty()) date += U"\n" + tr(Str::BcPendingLine);
                lines += U"\n" + date;
            }
            if (a.type == AchType::Missable) lines += U"\n" + tr(Str::BcTypeMissable);
            if (a.type == AchType::Progression) lines += U"\n" + tr(Str::BcTypeProgression);
            if (a.type == AchType::Win) lines += U"\n" + tr(Str::BcTypeWin);
            if (bc::has_rarity(*p) && a.rarity >= 0)
                lines += U"\n" + (a.rarity_hc >= 0 ? format_str(tr(Str::BcRarityHc), {U"{:.1f}"_fmt(a.rarity), U"{:.1f}"_fmt(a.rarity_hc)})
                                                   : fill(tr(Str::BcRarity), U"{:.1f}"_fmt(a.rarity)));
            extra[i] = lines;
            const double tw = view.w - text_x - px(16);
            h = std::max(L.row, px(14) + line_height(kTitle) + px(6) + text_box_height(lines, kDesc, tw) + px(14));
        }
        ys[i + 1] = ys[i] + h;
    }
    // An unlock while open: the rows slide from where they were to their new places (160 ms).
    m_bc_slide_t += g_ui.dt;
    const double slide = g_ui.animations ? ease_out(clamp01(m_bc_slide_t / 0.16)) : 1.0;
    if (slide >= 1) m_bc_slide_from.clear();
    m_bc_row_y.clear();
    for (size_t i = 0; i < rows.size(); i++)
        if (rows[i].index >= 0) m_bc_row_y[lp.achievements[(size_t)rows[i].index].id] = ys[i];
    for (auto it = m_bc_turn.begin(); it != m_bc_turn.end();)
        it = g_ui.clock - it->second.at > 2.0 ? m_bc_turn.erase(it) : std::next(it);
    const double max_ref = std::max(0.0, (ys.back() - view.h) / px(1));
    if (m_bc_expand_scroll) { // opened at an achievement: its row focused and in view
        m_bc_expand_scroll = false;
        for (size_t i = 0; i < rows.size(); i++)
            if (rows[i].index >= 0 && lp.achievements[(size_t)rows[i].index].id == m_bc_expanded) {
                m_bc_row = (int)i;
                m_bc_sc.s.jump(std::min(max_ref, std::max(0.0, ys[i] / px(1) - 12)));
            }
    }
    if (m_bc_scroll_subsets) { // checks: the first subset's header at the top of the list
        m_bc_scroll_subsets = false;
        for (size_t i = 0; i < rows.size(); i++)
            if (rows[i].group == "subset") {
                m_bc_sc.s.jump(std::min(max_ref, std::max(0.0, ys[i] / px(1))));
                break;
            }
    }
    // Keys before drawing: the row moves and the list follows it.
    bool close = false;
    m_bc_list_sets.clear();
    for (const auto& sub : p->subsets) m_bc_list_sets.push_back(sub.set_id);
    m_bc_list_ra_id = p->ra_id;
    bc_list_keys(lp, rows, ys, view, pressed, jump_next, next, sort, sorts, close);
    if (!m_bc_open) {
        done();
        return;
    }
    m_bc_sc.update(view, max_ref, Axis::Y, L.row / px(1), live && !m_bc_sort_open);
    const double off = px(m_bc_sc.offset());
    std::vector<int> wanted; // the badges wanted: the rows in view, then a screen ahead
    std::vector<int> ahead;
    {
        Graphics2D::SetScissorRect(view.asRect());
        for (size_t i = 0; i < rows.size(); i++) {
            double y = view.y + ys[i] - off;
            const double h = ys[i + 1] - ys[i];
            if (rows[i].index >= 0 && slide < 1)
                if (const auto from = m_bc_slide_from.find(lp.achievements[(size_t)rows[i].index].id); from != m_bc_slide_from.end())
                    y = view.y + from->second + (ys[i] - from->second) * slide - off;
            if (y > view.y + view.h * 2 || y + h < view.y) continue;
            const bool in_view = y < view.y + view.h && y + h > view.y;
            if (rows[i].index < 0 && rows[i].group == "subset") {
                if (!in_view) continue;
                draw_bc_subset_header(p->subsets[(size_t)rows[i].set - 1], RectF{view.x, y, view.w, h}, pad, (int)i, over_panel && !m_bc_sort_open);
                continue;
            }
            if (rows[i].index < 0 && rows[i].group == "choose") {
                if (!in_view) continue;
                // Choose subsets: the game's page on the site, where its Subset Configuration button is.
                const String link = tr(Str::BcChooseSubsets) + U" ↗";
                const double lw = text_width(link, 17);
                const RectF lr{view.x + pad, y + px(8), lw + px(12), h - px(12)};
                const Feel f = feel(over_panel && !m_bc_sort_open ? lr : RectF{});
                const bool focused = (int)i == m_bc_row && m_bc_zone == BcZone::List && bc_panel_keys();
                text_left_center(link, 17, Vec2{lr.x + px(6), lr.center().y}, t.accent_text);
                if (f.over || focused) RectF{lr.x + px(6), lr.center().y + line_height(17) / 2 - px(2), lw, px(1.5)}.draw(t.accent_text);
                if (focused) focus_ring(lr.rounded(px(10)));
                if (f.over || focused) {
                    if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
                    tooltip_offer(key_of(lr), lr, tr(Str::BcChooseSubsetsTip), !f.over);
                }
                if (f.fired) {
                    m_bc_row = (int)i;
                    m_bc_zone = BcZone::List;
                    open_ra_page(app::cheevos::game_page_url(p->ra_id), "the achievements panel's Choose subsets");
                }
                continue;
            }
            if (rows[i].index < 0 && rows[i].group == "empty") {
                if (in_view) text_left_center(tr(Str::BcEmptyFilter), 16, Vec2{view.x + pad, y + h * 0.55}, t.ink_muted);
                continue;
            }
            if (rows[i].index < 0) {
                if (!in_view) continue;
                const std::string& g = rows[i].group;
                String label;
                if (g == "today") label = tr(Str::BcToday);
                else if (g == "yesterday") label = tr(Str::BcYesterday);
                else if (g == "nodate") label = tr(Str::BcDateUnknown);
                else if (g.rfind("day:", 0) == 0) label = u8(bc::short_date(g.substr(4), false));
                else if (g == "type:progression") label = tr(Str::BcProgression);
                else if (g == "type:win_condition") label = tr(Str::BcWin);
                else if (g == "type:missable") label = tr(Str::BcMissable);
                else label = tr(Str::BcOthers);
                const double lw = text_width(label, 17);
                text_left_center(label, 17, Vec2{view.x + pad, y + h * 0.6}, t.ink_muted);
                RectF{view.x + pad + lw + px(12), y + h * 0.6, view.w - 2 * pad - lw - px(12), px(1)}.draw(with_alpha(t.ink_muted, 0.3));
                continue;
            }
            const Achievement& a = lp.achievements[(size_t)rows[i].index];
            (in_view ? wanted : ahead).push_back(rows[i].index);
            if (!in_view) continue;
            const RectF rr{view.x + px(8), y + px(2), view.w - px(16), h - px(4)};
            const bool focused = (int)i == m_bc_row && m_bc_zone == BcZone::List && bc_panel_keys();
            const Feel f = feel(over_panel && !m_bc_sort_open ? rr : RectF{});
            if (f.hover > 0 || a.id == m_bc_expanded) rr.rounded(px(14)).draw(with_alpha(t.surface_alt, a.id == m_bc_expanded ? 1.0 : f.hover));
            draw_pressed(rr.rounded(px(14)), f);
            const RectF br{view.x + pad, y + (L.row - L.badge) / 2, L.badge, L.badge};
            namespace mo = app::moments;
            const auto turning = m_bc_turn.find(a.id);
            const bool up = turning != m_bc_turn.end() && turning->second.upgrade;
            const mo::Moment rm = up ? mo::Moment::Upgrade : a.hardcore ? mo::Moment::Hardcore : mo::Moment::Plain;
            const double age = turning != m_bc_turn.end() ? g_ui.clock - turning->second.at : 1e9;
            if (a.unlocked && age < mo::motion_end(rm, a.hardcore, g_ui.animations))
                draw_badge_moment(br, a, mo::look_at(rm, a.hardcore, age, g_ui.animations), m_games[game].game.id);
            else draw_badge(br, a);
            const double tx2 = view.x + text_x;
            // The points pill and the type mark on the right.
            const String pts = Format(a.points);
            const double pw = std::max(px(40), text_width(pts, 16) + px(16));
            const RectF pr{rr.x + rr.w - px(10) - pw, y + L.row * 0.32 - px(13), pw, px(26)};
            pr.rounded(px(13)).draw(a.unlocked ? with_alpha(metal(t, a.hardcore), 0.5) : t.surface_alt);
            text_center(pts, 16, pr.center(), a.unlocked ? t.ink : t.ink_muted);
            if (a.type != AchType::Standard) type_icon(a.type, Vec2{pr.x - px(18), pr.center().y}, px(22), t.ink_muted, t.warning_text);
            double title_right = pr.x - (a.type != AchType::Standard ? px(36) : px(10));
            if (a.is_new) {
                const String nw = tr(Str::BcNew);
                const double nwid = text_width(nw, 13) + px(12);
                const RectF nr{title_right - nwid, y + L.row * 0.32 - px(10), nwid, px(20)};
                nr.rounded(px(10)).draw(t.accent);
                text_center(nw, 13, nr.center(), t.accent_ink);
                title_right = nr.x - px(6);
            }
            text_fit(u8(a.title), kTitle, kTitle, Vec2{tx2, y + L.row * 0.32}, title_right - tx2, a.unlocked ? t.ink : t.ink_muted);
            if (a.id == m_bc_expanded) {
                text_box(extra[i], kDesc, RectF{tx2, y + px(14) + line_height(kTitle) + px(6), rr.x + rr.w - px(8) - tx2, h}, t.ink_muted);
            } else {
                const String desc = a.pending ? format_str(tr(Str::RaListPendingLine), {u8(a.description)}) : u8(a.description);
                text_fit(desc, kDesc, kDesc, Vec2{tx2, y + L.row * 0.68}, rr.x + rr.w - px(10) - tx2 - (right_w - pw > 0 ? 0 : 0), t.ink_muted);
            }
            // The focus ring goes round the whole row, never the badge (gold would read as hardcore).
            if (focused) focus_ring(rr.rounded(px(14)));
            if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
            if (f.fired) {
                m_bc_row = (int)i;
                m_bc_zone = BcZone::List;
                m_bc_keys = true;
                m_bc_expanded = m_bc_expanded == a.id ? 0 : a.id;
                g_ui.play(Sfx::Tick);
            }
        }
        Graphics2D::SetScissorRect(RectF{0, panel.y, panel.x + panel.w, panel.h}.asRect());
    }
    if (rows.empty()) text_box(tr(Str::BcEmptyFilter), 20, RectF{view.x + pad, view.y + px(20), view.w - 2 * pad, px(80)}, t.ink_muted);
    edge_fades(view, Axis::Y, m_bc_sc.offset(), max_ref, t.surface);
    if (max_ref > 0) scrollbar(RectF{view.x + view.w, view.y + px(4), px(8), view.h - px(8)}, m_bc_sc, view.h / px(1), live);
    wanted.insert(wanted.end(), ahead.begin(), ahead.end());
    bc_want_pictures(lp, wanted);
    if (m_bc_sort_open) draw_bc_sort_menu(sorts, sort, bd);

    // For the checks: what the panel shows, once each time it changes.
    {
        static const char* show_names[] = {"all", "missing", "unlocked"};
        int frames[5] = {};
        for (const Achievement& a : p->achievements) frames[(int)bc::frame_of(a)]++;
        int pictures = 0;
        for (int i : wanted)
            if (bc_picture(lp.achievements[(size_t)i], false)) pictures++;
        char b[1400];
        // Each subset apart: its name, kind, count and what its own Show shows.
        size_t own_rows = 0; // the game's own set's rows (the subsets' are said apart)
        for (const auto& e : rows) own_rows += e.set == 0 && e.group != "empty" ? 1 : 0;
        std::string subs_said;
        for (const auto& sub : p->subsets) {
            const bc::Show ss = bc_sub_show(sub.set_id);
            int rows_of = 0;
            for (const auto& e : rows) rows_of += e.index >= 0 && e.set > 0 && p->subsets[(size_t)e.set - 1].set_id == sub.set_id ? 1 : 0;
            subs_said += ", subset '" + sub.title + "' (" + sub.type + ") " + std::to_string(sub.unlocked()) + " of " +
                         std::to_string(sub.achievements.size()) + " (" + std::to_string(sub.unlocked_hardcore()) + " hardcore), " +
                         std::to_string(sub.points_unlocked()) + " of " + std::to_string(sub.points()) + " pts, show " + show_names[(int)ss] + ", " +
                         std::to_string(rows_of) + " row(s)";
        }
        snprintf(b, sizeof b,
                 "%s %d of %d (%d hardcore), %zu row(s), show %s, types %u, sort %s%s, ribbon %d, next %d, frames locked %d softcore %d "
                 "hardcore %d pending %d, set update %d, %s, %d of %zu badge picture(s), panel %.0fx%.0f, badges %.0f px, rows %.0f px, "
                 "title %.1f px, text %.1f px%s%s%s",
                 m_games[game].game.id.c_str(), got, n, hc, own_rows, show_names[(int)m_bc_show], m_bc_types, bc::sort_id(sort),
                 app::dates::has_dates(bd) ? " (dates of this run)" : " (no dates)", (int)ribbon,
                 next, frames[0], frames[1], frames[2], frames[3] + frames[4], p->set_added, m_bc_offline ? "offline" : "online", pictures,
                 wanted.size(), panel.w, panel.h, L.badge, L.row, L.title_px, L.desc_px, subs_said.c_str(), docked ? ", docked" : ", over the page",
                 m_bc_expanded ? ", a row open" : "");
        said = b;
    }
    bc_log(said);
    done();
    (void)close;
}

} // namespace pv::ui
