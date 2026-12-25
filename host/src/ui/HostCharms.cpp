// Achievements in play: while a game runs, a challenge under way or a count that went up hangs from its
// handheld as a charm on a strap: the achievement's badge, its words for a moment, never over a game
// picture (app/PlayCharms). The emulator decides all of it; its state is only read.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "../app/PlayCharms.hpp"
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"

namespace pv::ui {

namespace {

namespace ch = app::charms;

app::StageRect stage_of(const RectF& r) { return {r.x, r.y, r.w, r.h}; }

std::string fmt_rect(const RectF& r) {
    char b[96];
    std::snprintf(b, sizeof b, "%.0f,%.0f,%.0fx%.0f", r.x, r.y, r.w, r.h);
    return b;
}

constexpr double kBadge = 84, kCord = 44, kBead = 10, kWordsWide = 248, kCountWide = 124;
constexpr double kTitle = 20, kDetail = 17, kCountText = 26;
constexpr int kDetailLines = 3;

String count_text(const ch::Charm& c) {
    if (c.percent) return format_str(tr(Str::CharmPercent), {Format((uint64)c.value * 100 / std::max<uint32_t>(1, c.target))});
    return format_str(tr(Str::CharmCount), {ThousandsSeparate(c.value), ThousandsSeparate(c.target)});
}

double lines_height(const String& s, double size, double w, int most) { return std::min(text_box_height(s, size, w), line_height(size) * most); }

} // namespace

// Each running game's charms: what its emulator said last, and which of them show.
void HostApp::update_charms() {
    for (auto& h : m_hh) {
        const app::cheevos::GameProgress* list = m_ra ? bc_progress(h->game) : nullptr;
        const bool plays = m_ra && !m_ra_refused && h->session && h->live() && !h->link_core && app::copies::copy_gets_account(h->copy);
        if (h->list_ask.due(plays && (!list || (list->failed && list->achievements.empty())), m_rp_job != nullptr, Scene::Time())) {
            PV_LOG("%s: its achievement list is not here yet: asked for", m_games[(size_t)h->game].game.id.c_str());
            bc_ask(h->game, false);
        }
        const bool runs = list && h->session && h->live() && app::copies::copy_gets_account(h->copy);
        const bool on = runs && m_cfg.achievement_charms;
        // A GameCube game's unlocks are told the same way, so it is read either way.
        const bool gamecube = h->game >= 0 && h->game < (int)m_games.size() && m_games[h->game].game.gamecube();
        if (h->session) h->session->watch_live(on || (runs && gamecube) ? list->ra_id : 0);
        if (!on) {
            h->charms.clear();
            h->charm_at.clear();
            continue;
        }
        if (!h->charm_hold) h->charms.step(g_ui.dt);
        std::vector<ch::Live> now;
        if (!h->charm_test.empty()) h->charms.look(h->charm_test);
        else if (h->session->take_live(now, h->live_seq)) h->charms.look(now);
    }
}

// The badges the charms need, for the picture fetcher.
std::vector<std::pair<std::string, std::string>> HostApp::charm_badges() {
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& h : m_hh) {
        const app::cheevos::GameProgress* list = h->charms.charms().empty() ? nullptr : bc_progress(h->game);
        if (!list) continue;
        for (const ch::Charm& c : h->charms.charms())
            if (const app::cheevos::Achievement* a = app::cheevos::find_achievement(*list, c.id))
                out.push_back({a->badge, app::badges::badge_url(*a, m_opts.mute && !m_opts.achievements_server.empty())});
    }
    return out;
}

// `anchors`: what each game's charms hang from, in the games' order (its handheld, the TV, or in
// fullscreen its picture; empty: none for it).
void HostApp::draw_charms(const std::vector<RectF>& anchors, bool fullscreen) {
    const Theme& t = T();
    const RectF whole = page_rect();
    const app::StageRect page = fullscreen ? stage_of(whole) : app::card_page(page_w(), page_h(), px(124), px(8), hint_band_h());
    std::vector<app::StageRect> avoid;
    if (!fullscreen) {
        avoid.push_back(stage_keep_clear());
        avoid.push_back(bc_keep_clear());
        if (m_hint_drawn.w > 0) avoid.push_back(stage_of(m_hint_drawn));
        for (const GiftBox& b : m_gift_boxes) avoid.push_back(stage_of(b.rect));
        if (m_volume_serial)
            for (const auto& h : m_hh)
                if (h->serial == m_volume_serial) avoid.push_back(stage_of(h->screen));
    }
    for (const RectF& a : anchors)
        if (a.w > 0) avoid.push_back(stage_of(a));
    for (const auto& h : m_hh)
        for (const RectF& s : {h->screen, h->gba_screen})
            if (s.w > 0) avoid.push_back(stage_of(s));
    for (const RectF& r : m_toast_at)
        if (r.w > 0) avoid.push_back(stage_of(r));

    for (size_t i = 0; i < m_hh.size() && i < anchors.size(); i++) {
        Handheld& h = *m_hh[i];
        const RectF& anchor = anchors[i];
        const app::cheevos::GameProgress* list = bc_progress(h.game);
        if (h.charms.charms().empty() || anchor.w <= 0 || !list || (!h.settled && !fullscreen)) {
            if (h.charms.charms().empty()) h.charm_at.clear();
            continue;
        }
        const bool cabled = std::any_of(m_cables.begin(), m_cables.end(), [&](const DrawnCable& c) { return c.a == h.serial || c.b == h.serial; });
        const double hang_y = fullscreen ? page.y : std::max(page.y, anchor.y + anchor.h * 0.12);
        int more = 0;
        const std::vector<size_t> shown = h.charms.shown(&more);
        std::vector<app::StageRect> hung; // this game's, as they are placed
        size_t more_on = SIZE_MAX; // the newest challenge that shows carries the number of the others
        for (size_t k : shown) {
            const ch::Charm& c = h.charms.charms()[k];
            const auto was = h.charm_at.find(c.id);
            if (c.age > 0 && was != h.charm_at.end() && was->second.w <= 0) more++; // no place for it: counted with the others
            else if (c.kind == ch::Kind::Primed) more_on = k;
        }
        for (size_t k : shown) {
            const ch::Charm& c = h.charms.charms()[k];
            const app::cheevos::Achievement* a = app::cheevos::find_achievement(*list, c.id);
            if (!a) continue;
            const bool counting = c.kind == ch::Kind::Counting, over = c.kind == ch::Kind::Over;
            const bool counts = c.target > 0 && (counting || c.words());
            const String title = u8(a->title), detail = over ? String() : counting ? String() : u8(a->description);
            const String head = over ? tr(Str::CharmOver) : String();
            // Its size with its words, and without.
            const double pad = px(10), inner = px(kWordsWide) - 2 * pad;
            double words_h = 2 * pad + lines_height(title, kTitle, inner, 2);
            if (over) words_h += line_height(kTitle);
            if (counts) words_h += line_height(kCountText) + px(14);
            if (!detail.isEmpty()) words_h += px(3) + lines_height(detail, kDetail, inner, kDetailLines);
            const double top = px(kCord + kBead + kBadge + 6);
            const double small_h = counting ? top + px(8) + line_height(kDetail) + px(20) : top;
            const bool words = c.words();
            app::StageRect& at = h.charm_at[c.id];
            ch::Wish wish;
            wish.was = at;
            wish.shorter = px(kCord - 18);
            wish.right_first = counting && !cabled;
            app::StageRect got;
            bool full = false;
            auto hang = [&](const std::vector<app::StageRect>& off) {
                if (words) {
                    wish.w = px(kWordsWide), wish.h = top + px(8) + words_h;
                    got = ch::hang(wish, stage_of(anchor), hang_y, fullscreen, page, off, px(8));
                    full = got.w > 0;
                }
                if (got.w <= 0) {
                    wish.w = px(counting ? kCountWide : kBadge + 8), wish.h = small_h;
                    got = ch::hang(wish, stage_of(anchor), hang_y, fullscreen, page, off, px(8));
                }
            };
            // Clear of a TV game's drawn controller and its keys; over them only when nothing else is free.
            std::vector<app::StageRect> off = avoid;
            if (!fullscreen)
                for (const RectF& r : m_tv_controls_at) off.push_back(stage_of(r));
            hang(off);
            if (got.w <= 0 && off.size() > avoid.size()) hang(avoid);
            const std::string said = std::to_string(c.id) + (over ? " over" : counting ? " count" : " challenge") + (got.w <= 0 ? " no room" : full ? " words" : " badge") + (fullscreen ? " (fullscreen)" : "");
            if (h.charm_said[c.id] != said) {
                h.charm_said[c.id] = said;
                PV_LOG("%s: charm %s%s%s", h.session ? h.session->instance_id().c_str() : "?", said.c_str(),
                       got.w > 0 && m_opts.data_dir ? (" at " + fmt_rect(RectF{got.x, got.y, got.w, got.h})).c_str() : "",
                       c.target ? (" " + std::to_string(c.value) + "/" + std::to_string(c.target)).c_str() : "");
            }
            at = got;
            if (got.w <= 0) continue;
            avoid.push_back(got);

            // In: it drops on its cord and swings to rest; a count's step gives it a nudge. Out: it fades, a
            // lost challenge falls.
            const bool moves = g_ui.animations;
            const double in = moves ? ease_out(clamp01(c.age / 0.25)) : 1.0;
            const double out = c.out >= 0 ? (moves ? clamp01(c.out / ch::kGone) : 1.0) : 0.0;
            if (out >= 1) continue;
            const double mid = got.x + got.w / 2;
            const double swing = !moves ? 0 : 0.16 * std::exp(-3 * c.age) * std::cos(7 * c.age) + (counting && c.age > c.t + 0.1 ? 0.07 * std::exp(-4 * c.t) * std::sin(9 * c.t) : 0);
            const ScopedColorMul2D fade{ColorF{1, in * (1 - out)}};
            const bool under = !fullscreen && got.y >= anchor.y + anchor.h;
            // Fullscreen: from the page's top, or from the charm above it.
            double from = under ? anchor.y + anchor.h : got.y;
            if (fullscreen) {
                from = page.y;
                for (const app::StageRect& o : hung)
                    if (o.x < mid && mid < o.x + o.w && o.y + o.h <= got.y + px(8)) from = std::max(from, o.y + o.h);
            }
            hung.push_back(got);
            const double cord = px(kCord) - (wish.h - got.h), rest = got.y + top - (wish.h - got.h); // under the handheld a shorter cord
            const double bead = got.y + cord;
            const Mat3x2 swung = Mat3x2::Rotate(swing, Vec2{mid, from}).translated(0, -px(26) * (1 - in) + (over ? px(60) * out * out : 0));
            if (!under && !fullscreen) { // the strap: out of the handheld's side, over and down to the bead
                const double side = mid < anchor.x ? anchor.x + px(4) : anchor.x + anchor.w - px(4);
                const Vec2 a{side, got.y + px(6)}, b = swung.transformPoint(Vec2{mid, bead});
                Bezier3{a, Vec2{Math::Lerp(a.x, b.x, 0.55), a.y - px(14)}, Vec2{b.x, a.y - px(16)}, b}.draw(px(5), t.accent);
            }
            const Transformer2D sway{swung};
            if (under || fullscreen) Line{mid, from, mid, bead}.draw(LineStyle::RoundCap, px(5), t.accent);
            RectF{mid - px(6), bead, px(12), px(kBead)}.rounded(px(3)).draw(t.medal_gold);
            const RectF badge{mid - px(kBadge) / 2, bead + px(kBead + 2), px(kBadge), px(kBadge)};
            const double pulse = moves ? 0.5 + 0.5 * std::sin(c.age * 3.5) : 0.7;
            const bool lit = c.kind == ch::Kind::Primed;
            const RoundRect frame = badge.rounded(px(12));
            if (lit) frame.drawShadow(Vec2{0, 0}, px(16), px(2 + 3 * pulse), with_alpha(t.medal_gold, 0.35 + 0.45 * pulse));
            else frame.drawShadow(Vec2{0, px(3)}, px(10), 0, t.shadow);
            frame.draw(t.surface);
            const RectF face = badge.stretched(-px(4));
            if (const Texture* tex = bc_picture(*a, over)) {
                const ScopedRenderStates2D smooth{SamplerState::ClampLinear};
                face.rounded(px(9))(*tex).draw();
            } else {
                face.rounded(px(9)).draw(t.surface_alt);
                Shape2D::Star(face.w * 0.26, face.center()).draw(with_alpha(t.ink_muted, 0.6));
            }
            frame.drawFrame(px(4), 0, lit ? t.medal_gold : over ? t.ink_muted : t.surface);
            if (k == more_on && more > 0) {
                const String n = format_str(tr(Str::CharmMore), {Format(more)});
                const RectF pill{badge.x + badge.w - px(20), badge.y - px(8), std::max(px(26), text_width(n, kDetail) + px(12)), px(22)};
                pill.rounded(pill.h / 2).draw(t.accent);
                text_center(n, kDetail, pill.center(), t.accent_ink);
            }
            const double share = c.target ? clamp01((double)c.value / c.target) : 0;
            auto bar = [&](const RectF& r) {
                r.rounded(r.h / 2).draw(with_alpha(t.toast_ink, 0.22));
                if (share > 0) RectF{r.pos, std::max(r.h, r.w * share), r.h}.rounded(r.h / 2).draw(t.medal_gold);
            };
            const double tag_y = rest + px(8);
            if (full) {
                const RectF tag{got.x, tag_y, got.w, got.y + got.h - tag_y};
                tag.rounded(px(10)).draw(t.toast_bg);
                tag.rounded(px(10)).drawFrame(std::max(1.0, px(1)), 0, with_alpha(t.toast_ink, 0.18));
                double y = tag.y + pad;
                if (over) {
                    text_fit(head, kTitle, 12, Vec2{tag.center().x - std::min(inner, text_width(head, kTitle)) / 2, y + line_height(kTitle) / 2}, inner, t.toast_ink);
                    y += line_height(kTitle);
                }
                if (counts) {
                    text_center(count_text(c), kCountText, Vec2{tag.center().x, y + line_height(kCountText) / 2}, t.toast_ink);
                    y += line_height(kCountText);
                    bar(RectF{tag.x + pad, y + px(2), inner, px(7)});
                    y += px(14);
                }
                const double th = lines_height(title, kTitle, inner, 2);
                text_box(title, kTitle, RectF{tag.x + pad, y, inner, th + px(1)}, over || counting ? t.toast_muted : t.toast_ink, true);
                y += th + px(3);
                if (!detail.isEmpty())
                    text_box(detail, kDetail, RectF{tag.x + pad, y, inner, lines_height(detail, kDetail, inner, kDetailLines) + px(1)}, t.toast_muted, true);
            } else if (counting) {
                const RectF tag{got.x, tag_y, got.w, got.y + got.h - tag_y};
                tag.rounded(px(8)).draw(t.toast_bg);
                const String n = count_text(c);
                const double fit = tag.w - px(12);
                text_fit(n, kDetail, 11, Vec2{tag.center().x - std::min(fit, text_width(n, kDetail)) / 2, tag.y + px(4) + line_height(kDetail) / 2}, fit, t.toast_ink);
                bar(RectF{tag.x + px(8), tag.y + tag.h - px(12), tag.w - px(16), px(6)});
            }
        }
    }
}

// The checks: --then-open charm-prime-<id>, charm-off-<id>, charm-count-<id>-<value>-<target>, for the
// focused game, as if its emulator said so.
bool HostApp::charm_hook(const std::string& w) {
    if (!m_opts.mute || !m_opts.data_dir || w.rfind("charm-", 0) != 0 || m_focus < 0 || m_focus >= (int)m_hh.size()) return false;
    Handheld& h = *m_hh[(size_t)m_focus];
    const app::cheevos::GameProgress* list = bc_progress(h.game);
    if (!list) return false;
    if (w == "charm-hold" || w == "charm-run") { // what shows stays as it is, for a picture
        h.charm_hold = w == "charm-hold";
        PV_LOG("--then-open %s", w.c_str());
        return true;
    }
    std::vector<std::string> part(1);
    for (const char c : w.substr(6)) {
        if (c == '-') part.push_back("");
        else part.back() += c;
    }
    auto number = [&](size_t i) { return i < part.size() ? (uint32_t)std::strtoul(part[i].c_str(), nullptr, 10) : 0u; };
    const std::string& v = part[0];
    const uint32_t id = number(1), value = number(2), target = number(3);
    if (!id) return false;
    if (h.charm_test.empty())
        for (const auto& a : list->achievements) h.charm_test.push_back({a.id, true});
    for (ch::Live& l : h.charm_test) {
        if (l.id != id) continue;
        if (v == "count") {
            l.target = target, l.value = value - 1;
            h.charms.look(h.charm_test);
            l.value = value;
        } else l.primed = v == "prime";
    }
    PV_LOG("--then-open %s", w.c_str());
    return true;
}

} // namespace pv::ui
