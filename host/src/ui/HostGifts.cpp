// Event gifts: a Pokémon that was given out at one of Nintendo's events, traded to a running Game
// Boy game by a box at the other end of the link cable (app/EventBox). The game's menu offers
// it; the dialog lists the gifts, says what the trade costs and downloads the one picked; the box
// then stands beside its game with the Pokémon's picture and a light that blinks with the bytes
// that cross. A gift is marked on its save once the save with it is stored: one of each per save.
#include <algorithm>
#include <optional>
#include <utility>

#include "../platform/Fs.hpp"
#include "../platform/Http.hpp"
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"

namespace pv::ui {

namespace {

namespace ev = app::events;

String u8(const std::string& s) { return Unicode::FromUTF8(s); }

constexpr double kGiftRestartTimeout = 90.0; // seconds for the game to run on Gambatte after the yes
constexpr uint64 kGiftBoxKey = 0xE7B0ull << 48; // press keys of the boxes
constexpr double kLampOn = 0.05, kLampOff = 0.05; // the light's shortest blink, as a drive's

// The second generation's Trade Center is upstairs, and has a way out.
bool second_generation(const ev::EventGift& g) { return g.size == 73; }

app::StageRect stage_of(const RectF& r) { return {r.x, r.y, r.w, r.h}; }

Str stage_text(ev::BoxStage s) {
    switch (s) {
    case ev::BoxStage::Waiting: return Str::GiftBoxWaiting;
    case ev::BoxStage::Connected:
    case ev::BoxStage::Block: return Str::GiftBoxConnected;
    case ev::BoxStage::Choosing: return Str::GiftBoxChoosing;
    case ev::BoxStage::Trading: return Str::GiftBoxTrading;
    case ev::BoxStage::Done: return Str::GiftBoxDone;
    }
    return Str::GiftBoxWaiting;
}

} // namespace

// ---------------------------------------------------------------------------
// the dialog
// ---------------------------------------------------------------------------

bool HostApp::gifts_offered(const Handheld& h) const {
    if (h.game < 0 || h.game >= (int)m_games.size() || !h.session || !m_library) return false;
    return !ev::gifts_for(m_gifts, m_games[h.game].game.id).empty() && app::can_take_cable(cable_side(h));
}

std::filesystem::path HostApp::gift_file(const ev::EventGift& gift) const {
    return m_paths.root / "event-gifts" / platform::path_from_utf8(gift.id + (second_generation(gift) ? ".pk2" : ".pk1"));
}

void HostApp::open_event_gifts(const Handheld& h, const char* how) {
    const std::string who = h.session ? h.session->instance_id() : "?";
    if (!gifts_offered(h)) {
        PV_LOG("event gifts (%s): not offered for %s", how, who.c_str());
        g_ui.play(Sfx::Error);
        return;
    }
    // Blue, signed in: a traded Pokémon costs it its catch-'em-all achievement. Told first; the
    // dialog opens from that question's yes.
    if (ask_catch_warning(h.serial, 0, -1)) {
        m_catch_ask.gift = true;
        return;
    }
    if (m_modal != Modal::None) return;
    GiftAsk q;
    q.game = h.serial;
    q.rows = ev::gifts_for(m_gifts, m_games[h.game].game.id);
    const std::string save = h.session->save_id();
    q.row = -1;
    for (int i = 0; i < (int)q.rows.size() && q.row < 0; i++)
        if (!m_library->has_gift(save, q.rows[(size_t)i].id)) q.row = i;
    m_gift_ask = std::move(q);
    m_gift_sc.s.jump(0);
    close_handheld_menu();
    m_cable_menu = 0;
    m_cart_menu = -1;
    m_modal = Modal::EventGift;
    m_modal_t = 0;
    m_modal_focus = std::max(0, m_gift_ask.row); // on the list: connecting is a deliberate step down
    g_ui.play(Sfx::Prompt);
    PV_LOG("event gifts (%s): %zu on offer for %s, row %d picked", how, m_gift_ask.rows.size(), who.c_str(), m_gift_ask.row);
}

void HostApp::draw_event_gift_modal(double scale) {
    const Theme& t = T();
    GiftAsk& q = m_gift_ask;
    const Handheld* h = handheld_by_serial(q.game);
    if (!h || !gifts_offered(*h)) {
        PV_LOG("event gifts: the dialog closes, its game can no longer take the cable");
        m_modal = Modal::None;
        return;
    }
    const std::string save = h->session->save_id();
    const std::string id = m_games[h->game].game.id;
    const int n = (int)q.rows.size();
    auto had = [&](int i) { return m_library->has_gift(save, q.rows[(size_t)i].id); };
    const bool busy = q.fetching;

    // What the trade costs, then how it is done.
    std::vector<DialogLine> lines{{tr(Str::GiftWarnLost), 22, t.ink, 0}, {tr(Str::GiftWarnOnce), 22, t.ink, 6}};
    if (h->sgb) lines.push_back({format_str(tr(Str::GiftRestart), {handheld_name(h->serial)}), 22, t.ink, 6});
    lines.push_back({tr(second_generation(q.rows.front()) ? Str::GiftHowUpstairs : Str::GiftHow), 20, t.ink_muted, 12});
    if (!q.error.isEmpty()) lines.push_back({q.error, 20, t.danger, 12});
    const double W = page_w(), H = page_h();
    const double row_h = px(92), gap = px(8), width = px(920);
    const double text_h = dialog_lines_height(lines, width - px(80));
    // As many rows as fit, at least one; a longer list scrolls, with half a row showing that it does.
    const double around = px(128 + 28) + px(12) + text_h + px(28 + 68 + 32), all_h = n * (row_h + gap);
    const double room = std::max(row_h + gap, std::min(H - px(32) - around, 4.5 * (row_h + gap)));
    const double list_h = std::min(all_h, room), max_scroll = std::max(0.0, all_h - list_h);
    const double card_h = std::min(H - px(32), around + list_h);
    const RectF card{W / 2 - width / 2, std::max(px(16), H / 2 - card_h / 2), width, card_h};
    log_dialog_lines("event gifts", lines, card);
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const RectF body = card_with_header(card, tr(Str::GiftKicker), format_str(tr(Str::GiftTitle), {handheld_name(h->serial)}), game_color(id));

    // Focus: 0..n-1 the rows, then Cancel and the action.
    const uint32 pad = dialog_input();
    auto pressed = [&](app::GbButton b) { return (pad & app::gb_button_bit(b)) != 0; };
    const bool open = m_modal_t > 0;
    const int cancel_at = n, go_at = n + 1;
    const int was_on = m_modal_focus;
    if (nav_up()) m_modal_focus = m_modal_focus >= cancel_at ? (q.row >= 0 ? q.row : n - 1) : std::max(0, m_modal_focus - 1);
    if (nav_down()) m_modal_focus = m_modal_focus >= cancel_at ? m_modal_focus : m_modal_focus == n - 1 ? go_at : m_modal_focus + 1;
    if (nav_left() && m_modal_focus == go_at) m_modal_focus = cancel_at;
    if (nav_right()) m_modal_focus = go_at; // from the list too, without going through all of it
    m_modal_focus = std::clamp(m_modal_focus, 0, go_at);
    if (const int pick = std::exchange(m_gift_test_row, -1); pick >= 0 && pick < n && !busy && !had(pick)) q.row = m_modal_focus = pick; // a check's pick
    const bool enter = open && (key_enter() || pressed(app::GbButton::A));

    const RectF view{body.x + px(34), body.y + px(28), body.w - px(68), list_h};
    const double pitch = (row_h + gap) / g_ui.u, view_len = list_h / g_ui.u, max_ref = max_scroll / g_ui.u;
    m_gift_sc.update(view, max_ref, Axis::Y, pitch, open);
    if (m_modal_focus < n && (m_modal_focus != was_on || m_modal_t <= 0)) { // the focused row, and half of the next
        const double low = (m_modal_focus + 1.5) * pitch - view_len, high = std::max(low, (m_modal_focus - 0.5) * pitch);
        m_gift_sc.s.scroll_to(std::clamp(std::clamp(m_gift_sc.s.settled(), low, high), 0.0, max_ref), g_ui.animations && m_modal_t > 0);
    }
    const Rect old_clip = Graphics2D::GetScissorRect();
    std::optional<ScopedRenderStates2D> clip;
    if (max_scroll > 0) {
        clip.emplace(RasterizerState::SolidCullNoneScissor);
        Graphics2D::SetScissorRect(page_clip(view));
    }
    double y = view.y - px(m_gift_sc.offset());
    for (int i = 0; i < n; i++, y += row_h + gap) {
        if (y > view.y + view.h || y + row_h < view.y) continue;
        const ev::EventGift& g = q.rows[(size_t)i];
        const RectF rr{body.x + px(40), y, body.w - px(80), row_h};
        const RoundRect box = rr.rounded(px(18));
        const bool got = had(i), can = !got && !busy;
        const Feel f = feel(rr, can && (max_scroll <= 0 || view.mouseOver()));
        {
            std::optional<ScopedColorMul2D> dim;
            if (got) dim.emplace(ColorF{1, kDisabledAlpha});
            box.draw(q.row == i ? t.surface : t.surface_alt);
            if (q.row == i) box.drawFrame(px(3), 0, t.accent);
            else if (can) draw_feel(box, f, false);
            const Circle dot{rr.x + px(32), rr.center().y, px(11)};
            dot.drawFrame(px(2.5), q.row == i ? t.accent : t.ink_muted);
            if (q.row == i) Circle{dot.center, px(6)}.draw(t.accent);
            draw_species_picture(g.species, RectF{rr.x + px(58), rr.y + px(10), px(72), px(72)});
            const double tx = rr.x + px(150);
            const RectF name = text_fit(u8(g.name), 24, 17, Vec2{tx, rr.y + px(32)}, rr.w * 0.45, t.ink);
            text_fit(format_str(tr(Str::GiftRowMeta), {u8(g.trainer), u8(g.event)}), 18, 14, Vec2{tx, rr.y + px(63)},
                     rr.x + rr.w - px(24) - tx, t.ink_muted);
            if (got)
                status_pill(Vec2{name.x + name.w + px(14), name.center().y}, false, Tone::Ok, PillIcon::None, tr(Str::GiftHave),
                            std::max(px(28), line_height(16) + px(8)), 16);
        }
        if (m_modal_focus == i) focus_ring(box);
        if (f.over && can) Cursor::RequestStyle(CursorStyle::Hand);
        if ((f.fired || (enter && m_modal_focus == i)) && can && q.row != i) {
            q.row = i;
            q.error.clear();
            g_ui.play(Sfx::Tick);
        } else if (enter && m_modal_focus == i && got) {
            g_ui.play(Sfx::Error);
        }
    }
    if (max_scroll > 0) {
        Graphics2D::SetScissorRect(old_clip);
        clip.reset();
        edge_fades(view, Axis::Y, m_gift_sc.offset(), max_ref, t.surface);
        scrollbar(RectF{view.x + view.w + px(8), view.y, px(8), view.h - gap}, m_gift_sc, view_len, open);
    }
    y = view.y + list_h;
    const double by = card.y + card.h - px(32 + 68);
    draw_dialog_lines(lines, body.x + px(40), y + px(12), body.w - px(80), by - px(20));

    const bool can_go = q.row >= 0 && !had(q.row) && !busy;
    const String cancel_l = tr(Str::Cancel);
    const String go_l = tr(busy ? Str::GiftDownloading : can_go && gift_ready(q.rows[(size_t)q.row]) ? Str::GiftConnect : Str::GiftDownload);
    const double cw = std::max(pill_width(cancel_l, 24, 40), px(160)), gw = std::max(pill_width(tr(Str::GiftDownload), 24, 40), px(200));
    const RectF gr{card.x + card.w - px(40) - gw, by, gw, px(68)};
    const RectF cr{gr.x - px(16) - cw, by, cw, px(68)};
    const bool cancel = pill_button(cr, cancel_l, ButtonKind::Secondary, m_modal_focus == cancel_at) || (open && pressed(app::GbButton::B)) ||
                        (enter && m_modal_focus == cancel_at);
    bool go = pill_button(gr, go_l, ButtonKind::Primary, m_modal_focus == go_at, can_go) || (enter && m_modal_focus == go_at);
    if (open && std::exchange(m_gift_test_go, false)) go = true; // a check's press, through the same gate
    if (cancel) {
        PV_LOG("event gifts: Cancel");
        m_modal = Modal::None; // (a download under way is dropped: update_gifts)
        return;
    }
    if (!go || busy) return;
    if (!can_go) {
        g_ui.play(Sfx::Error);
        return;
    }
    if (restart_pending()) {
        show_toast(tr(Str::RelinkBusy));
        g_ui.play(Sfx::Error);
        return;
    }
    q.error.clear();
    if (gift_ready(q.rows[(size_t)q.row])) return connect_gift();
    fetch_gift();
}

bool HostApp::gift_ready(const ev::EventGift& gift) {
    if (m_gift_ready.first == gift.id) return m_gift_ready.second;
    bool ok = false;
    const std::vector<uint8_t> bytes = platform::read_bytes(gift_file(gift), &ok);
    m_gift_ready = {gift.id, ok && ev::gift_file_ok(gift, bytes)};
    return m_gift_ready.second;
}

void HostApp::fetch_gift() {
    GiftAsk& q = m_gift_ask;
    const ev::EventGift gift = q.rows[(size_t)q.row];
    if (m_opts.mute || m_gift_fetch.valid()) { // a muted run never leaves this computer; one download at a time
        PV_LOG("event gifts: %s is not downloaded: %s", gift.id.c_str(), m_opts.mute ? "a muted run" : "another download is ending");
        q.error = tr(Str::GiftOffline);
        g_ui.play(Sfx::Error);
        return;
    }
    q.fetching = true;
    m_gift_cancel = std::make_shared<std::atomic<bool>>(false);
    PV_LOG("event gifts: downloading %s (%llu bytes)", gift.id.c_str(), (unsigned long long)gift.size);
    m_gift_fetch = std::async(std::launch::async, [gift, cancel = m_gift_cancel] {
        GiftFetch f;
        f.gift = gift;
        const platform::HttpOutcome o = platform::http_get(
            gift.url, 0, [](const platform::HttpHead& head) { return head.status == 200; },
            [&](const void* p, size_t n) {
                if (f.bytes.size() + n > gift.size) return false; // longer than the file on the list
                const uint8_t* b = (const uint8_t*)p;
                f.bytes.insert(f.bytes.end(), b, b + n);
                return true;
            },
            *cancel);
        f.offline = o.result == platform::HttpResult::Offline;
        f.ok = o.result == platform::HttpResult::Ok && ev::gift_file_ok(gift, f.bytes);
        f.detail = "status " + std::to_string(o.status) + ", " + std::to_string(f.bytes.size()) + " bytes" + (o.detail.empty() ? "" : ", " + o.detail);
        return f;
    });
}

// The gift picked has its file: the cable goes in now, or once the game runs on Gambatte.
void HostApp::connect_gift() {
    const ev::EventGift gift = m_gift_ask.rows[(size_t)m_gift_ask.row];
    m_modal = Modal::None;
    Handheld* h = handheld_by_serial(m_gift_ask.game);
    std::string err;
    GiftPending p;
    p.game = m_gift_ask.game;
    p.gift = gift;
    auto fail = [&](const char* why) {
        PV_LOG("event gifts: %s is not connected: %s", gift.id.c_str(), why);
        show_toast(tr(Str::CableFailed));
        g_ui.play(Sfx::Error);
    };
    if (!ev::parse_gift(platform::read_bytes(gift_file(gift)), gift.base, &p.mon, &err)) return fail(err.c_str());
    if (!h || !gifts_offered(*h)) return fail("its game can no longer take the cable");
    if (h->sgb) {
        if (!restart_handheld(*h, Handheld::Restart::ToGambatte)) return fail("the game could not start again");
        p.since = Scene::Time();
        m_gift_pending = std::move(p);
        return;
    }
    plug_gift(p);
}

void HostApp::plug_gift(const GiftPending& p) {
    GiftBox b;
    b.id = m_next_box_id++;
    b.game = p.game;
    b.gift = p.gift;
    b.box = std::make_shared<ev::EventBox>(p.mon);
    if (const Handheld* h = handheld_by_serial(p.game); h && h->session) b.save = h->session->save_id();
    uint64 cable = 0;
    if (!b.save.empty() && fast_off_for_cable(p.game, 0) && m_relay.add_device(b.id, b.box)) {
        cable = m_relay.connect(p.game, b.id);
        if (!cable) m_relay.remove_device(b.id);
    }
    if (!cable) {
        PV_LOG("event gifts: the box with %s could not be connected", p.gift.id.c_str());
        show_toast(tr(Str::CableFailed));
        g_ui.play(Sfx::Error);
        return;
    }
    DrawnCable c;
    c.id = b.cable = cable;
    c.a = p.game;
    c.b = b.id;
    c.names = format_str(tr(Str::CablePair), {handheld_name(p.game), format_str(tr(Str::GiftBoxName), {u8(p.gift.name)})});
    m_cables.push_back(std::move(c));
    PV_LOG("event box %llu: %s for save %s, on link cable %llu", (unsigned long long)b.id, p.gift.id.c_str(), b.save.c_str(),
           (unsigned long long)cable);
    m_gift_boxes.push_back(std::move(b));
}

// ---------------------------------------------------------------------------
// each frame
// ---------------------------------------------------------------------------

// The game has saved after the trade: its save has the gift once it is stored (settle_gifts).
void HostApp::take_given(GiftBox& b) {
    if (b.told || !b.box->given()) return;
    b.told = true;
    if (m_library) m_library->expect_gift(b.save, b.gift.id);
    PV_LOG("event box %llu: %s is in the game, and the game has saved", (unsigned long long)b.id, b.gift.id.c_str());
    show_toast(format_str(tr(second_generation(b.gift) ? Str::GiftDoneUpstairsToast : Str::GiftDoneToast), {u8(b.gift.name), handheld_name(b.game)}));
    g_ui.play(Sfx::Seat);
}

void HostApp::settle_gifts(const Handheld& h, const app::SessionOutcome& out) {
    for (GiftBox& b : m_gift_boxes)
        if (b.game == h.serial) take_given(b);
    // Half stored: the save finishes storing at the next start, with the gift in it.
    if (m_library && h.session) m_library->settle_gifts(h.session->save_id(), out.committed || out.store_waiting);
}

void HostApp::update_gifts() {
    // The download: kept, and connected while its dialog still waits for it.
    if (m_gift_ask.fetching && m_modal != Modal::EventGift) {
        m_gift_ask.fetching = false;
        if (m_gift_cancel) *m_gift_cancel = true;
    }
    if (m_gift_fetch.valid() && m_gift_fetch.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const GiftFetch f = m_gift_fetch.get();
        PV_LOG("event gifts: download of %s %s (%s)", f.gift.id.c_str(), f.ok ? "ended" : "failed", f.detail.c_str());
        m_gift_ready = {};
        std::string err;
        bool kept = false;
        if (f.ok) {
            std::error_code ec;
            std::filesystem::create_directories(gift_file(f.gift).parent_path(), ec);
            kept = platform::write_file_atomic(gift_file(f.gift), f.bytes.data(), f.bytes.size(), &err);
            if (!kept) PV_LOG("event gifts: %s could not be kept: %s", f.gift.id.c_str(), err.c_str());
        }
        if (std::exchange(m_gift_ask.fetching, false)) {
            if (kept) {
                connect_gift();
            } else {
                m_gift_ask.error = tr(f.offline ? Str::GiftOffline : f.ok ? Str::GiftNotKept : Str::GiftBadFile);
                g_ui.play(Sfx::Error);
            }
        }
    }
    // The game on its way to Gambatte.
    if (m_gift_pending) {
        const Handheld* h = handheld_by_serial(m_gift_pending->game);
        const bool back = h && h->restart == Handheld::Restart::None;
        const bool gone = !h || h->off_t >= 0 || (back && h->session && h->session->turn_off_requested());
        const bool no_port = back && h->session && h->session->phase() == app::SessionPhase::Running && !m_relay.has_port(h->serial);
        if (gone || no_port || Scene::Time() - m_gift_pending->since > kGiftRestartTimeout) {
            PV_LOG("event gifts: the box is not connected: the game did not start again with its link port");
            const uint64 game = m_gift_pending->game;
            m_gift_pending.reset();
            show_toast(tr(Str::CableFailed));
            g_ui.play(Sfx::Error);
            queue_sgb_offer({game});
        } else if (back && h->live() && m_relay.has_port(h->serial)) {
            const GiftPending p = *std::exchange(m_gift_pending, std::nullopt);
            plug_gift(p);
        }
    }
    // The boxes: gone with their cable, once it has sprung back.
    if (m_gift_boxes.empty()) return;
    const std::vector<app::Cable> live = all_cables();
    for (GiftBox& b : m_gift_boxes) {
        take_given(b);
        if (b.device && std::none_of(live.begin(), live.end(), [&](const app::Cable& c) { return c.id == b.cable; })) {
            m_relay.remove_device(b.id);
            b.device = false;
            PV_LOG("event box %llu: its cable is out (%s)", (unsigned long long)b.id, b.told ? "the gift was given" : "nothing was given");
        }
    }
    std::erase_if(m_gift_boxes, [&](const GiftBox& b) {
        return !b.device && std::none_of(m_cables.begin(), m_cables.end(), [&](const DrawnCable& c) { return c.id == b.cable; });
    });
}

HostApp::GiftBox* HostApp::gift_box(uint64 id) {
    for (GiftBox& b : m_gift_boxes)
        if (b.id == id) return &b;
    return nullptr;
}

// ---------------------------------------------------------------------------
// the box on the stage
// ---------------------------------------------------------------------------

// Beside its game, clear of every handheld; with no such room smaller, then over a shell, but never
// under a game's picture (those are windows of their own, above everything drawn here).
void HostApp::layout_gift_boxes(const std::vector<RectF>& shells) {
    if (m_gift_boxes.empty()) return;
    const app::StageRect page = app::card_page(page_w(), page_h(), px(124), px(8), hint_band_h());
    std::vector<app::StageRect> pictures{stage_keep_clear(), bc_keep_clear()};
    if (m_hint_drawn.w > 0) pictures.push_back(stage_of(m_hint_drawn));
    for (const auto& h : m_hh)
        if (h->screen.w > 0) pictures.push_back(stage_of(h->screen));
    std::vector<app::StageRect> all = pictures;
    for (const RectF& s : shells) all.push_back(stage_of(s));
    for (GiftBox& b : m_gift_boxes) {
        RectF shell{0, 0, 0, 0};
        for (size_t i = 0; i < m_hh.size() && i < shells.size(); i++)
            if (m_hh[i]->serial == b.game) shell = shells[i];
        if (shell.w <= 0) continue; // its game is gone: it stays where it was while the cable springs back
        app::StageRect at{};
        const double full_w = px(176), full_h = px(196), small_w = px(112), small_h = px(112);
        for (const double gap : {px(72), px(28)})
            if (at.w <= 0) at = app::card_beside(stage_of(shell), full_w, full_h, page, gap, all);
        b.caption = at.w > 0;
        if (at.w <= 0) at = app::card_beside(stage_of(shell), small_w, small_h, page, px(20), all);
        if (at.w <= 0) at = app::free_spot(small_w, small_h, page, stage_of(shell), pictures);
        b.rect = RectF{std::round(at.x), std::round(at.y), at.w, at.h};
        pictures.push_back(at);
        all.push_back(at);
    }
}

void HostApp::draw_gift_boxes() {
    const Theme& t = T();
    for (GiftBox& b : m_gift_boxes) {
        const auto cable = std::find_if(m_cables.begin(), m_cables.end(), [&](const DrawnCable& c) { return c.id == b.cable; });
        if (b.rect.w <= 0 || cable == m_cables.end() || !cable->plugged) continue;
        // It rises with the plug and goes with the cable.
        double k = g_ui.animations ? clamp01(cable->in_t / 0.25) : 1.0;
        if (cable->out_t >= 0) k = g_ui.animations ? 1.0 - clamp01(cable->out_t / 0.25) : 0.0;
        if (k <= 0) continue;
        const ScopedColorMul2D fade{ColorF{1, k}};
        const ev::BoxStage stage = b.box->stage();
        // The body: a small grey machine, the Pokémon in its window, its light and its trainer's name below.
        const RectF body = gift_box_body(b);
        const double r = body.w * 0.09;
        const RoundRect shell = body.rounded(r);
        shell.drawShadow(Vec2{0, px(6)}, px(18), 0, t.shadow);
        shell.draw(t.console);
        shell.drawFrame(std::max(1.0, px(2)), 0, t.shell_edge);
        const double strip = body.h * 0.2, inset = body.w * 0.08;
        const RectF window{body.x + inset, body.y + inset, body.w - inset * 2, body.h - strip - inset};
        window.rounded(r * 0.6).draw(t.lens);
        const double side = std::min(window.w, window.h) - px(8);
        draw_species_picture(b.gift.species, RectF{Arg::center = window.center(), side, side});
        const double sy = body.y + body.h - strip * 0.52;
        // The light: dark while nothing crosses, amber blinks with the bytes, green once the gift is given.
        const uint64 bytes = b.box->bytes();
        if (bytes != b.bytes && g_ui.clock >= b.lamp_off) {
            b.bytes = bytes;
            b.lamp_on = g_ui.clock + kLampOn;
            b.lamp_off = b.lamp_on + kLampOff;
        }
        const bool done = stage == ev::BoxStage::Done;
        const bool lit = done || (g_ui.animations ? g_ui.clock < b.lamp_on : g_ui.clock < b.lamp_off + 0.4);
        const Circle lamp{body.x + inset + px(7), sy, std::max(3.0, px(6))};
        const ColorF glow = done ? t.success : t.warning;
        if (lit) lamp.drawShadow(Vec2{0, 0}, lamp.r * 2.2, 0, glow);
        lamp.draw(lit ? glow : ColorF{0.13, 0.12, 0.14}); // dark glass in every theme
        lamp.drawFrame(std::max(1.0, px(1)), t.shell_edge);
        const double nx = lamp.x + lamp.r + px(9);
        text_fit(u8(b.gift.trainer), 16, 14, Vec2{nx, sy}, body.x + body.w - inset - nx, ColorF{0.96});
        const String said = format_str(tr(stage_text(stage)), {u8(b.gift.name)});
        if (b.caption)
            text_box(said, 16, RectF{b.rect.x, body.y + body.h + px(8), b.rect.w, b.rect.y + b.rect.h - body.y - body.h - px(8)}, t.ink, true);
        // Its cable's menu, as a click on the cable.
        const bool free_mouse = page_has_keys() && m_cable_menu == 0 && !g_ui.mouse_consumed && !m_menu_open && m_cart_menu < 0 && cable->out_t < 0;
        if (free_mouse && body.mouseOver()) {
            Cursor::RequestStyle(CursorStyle::Hand);
            if (feel(kGiftBoxKey | b.id, true).fired) {
                m_zone = Zone::Content;
                m_cable_menu = b.cable;
                m_cable_menu_at = Cursor::PosF();
                m_cable_menu_t = 0;
                g_ui.mouse_consumed = true;
                g_ui.play(Sfx::Tick);
            }
        }
        if (stage != b.stage_logged && k >= 1) {
            b.stage_logged = stage;
            PV_LOG("event box %llu: '%s'%s, at %.0f,%.0f,%.0fx%.0f, %llu bytes", (unsigned long long)b.id, said.toUTF8().c_str(),
                   b.caption ? "" : " (no room for the line)", b.rect.x, b.rect.y, b.rect.w, b.rect.h, (unsigned long long)bytes);
        }
    }
}

RectF HostApp::gift_box_body(const GiftBox& b) const {
    return b.caption ? RectF{b.rect.x + (b.rect.w - px(144)) / 2, b.rect.y, px(144), px(144)} : b.rect;
}

// ---------------------------------------------------------------------------
// taking the cable out in the middle of the trade
// ---------------------------------------------------------------------------

bool HostApp::ask_gift_stop(uint64 cable, uint64 game, bool turn_off) {
    if (std::exchange(m_gift_stop_pass, false) || m_modal != Modal::None) return false;
    const auto b = std::find_if(m_gift_boxes.begin(), m_gift_boxes.end(),
                                [&](const GiftBox& g) { return (g.cable == cable || g.game == game) && g.device && g.box->agreed(); });
    if (b == m_gift_boxes.end()) return false;
    m_gift_stop = {b->cable, b->game, turn_off};
    close_handheld_menu();
    m_cable_menu = 0;
    m_modal = Modal::GiftStop;
    m_modal_t = 0;
    m_modal_focus = app::nav::footer_first_focus(true); // Keep trading
    g_ui.play(Sfx::Prompt);
    PV_LOG("event box: asked before the %s in the middle of the trade", turn_off ? "game turns off" : "cable comes out");
    return true;
}

void HostApp::draw_gift_stop_modal(double scale) {
    const GiftBox* b = nullptr;
    for (const GiftBox& g : m_gift_boxes)
        if (g.cable == m_gift_stop.cable) b = &g;
    Handheld* h = handheld_by_serial(m_gift_stop.game);
    if (!b || !h || !b->device || !b->box->agreed()) { // the trade is over meanwhile: nothing to ask
        m_modal = Modal::None;
        return;
    }
    const Theme& t = T();
    const std::vector<DialogLine> lines{{format_str(tr(Str::GiftStopLead), {handheld_name(h->serial)}), 26, t.ink, 0}};
    const RectF card = dialog_card(920, lines, page_w(), page_h());
    log_dialog_lines("trade under way", lines, card);
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const RectF body = card_with_header(card, tr(Str::GiftKicker), tr(Str::GiftStopTitle), t.accent);
    draw_dialog_lines(lines, body.x + px(40), body.y + px(26), body.w - px(80), card.y + card.h - px(28 + 68 + 32));
    using A = app::nav::FooterAnswer;
    const A answer = dialog_footer(card, {tr(Str::GiftStopKeep), tr(m_gift_stop.turn_off ? Str::GiftStopTurnOff : Str::GiftStopUnplug), ButtonKind::DangerFilled});
    if (answer == A::Pending) return;
    m_modal = Modal::None;
    PV_LOG("event box: %s", answer == A::Confirm ? "stopped in the middle of the trade" : "the trade goes on");
    if (answer != A::Confirm) return;
    if (m_gift_stop.turn_off) {
        request_turn_off(*h);
    } else {
        m_gift_stop_pass = true;
        unplug_cable(m_gift_stop.cable);
        m_gift_stop_pass = false;
    }
}

} // namespace pv::ui
