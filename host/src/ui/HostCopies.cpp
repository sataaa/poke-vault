// Two copies of one game: the Trading Card Games duel and trade with a copy of themselves over the
// link cable. A running copy's menu offers Play a second copy; the second copy asks which save it
// plays (another save of the game, or a new empty one; never the one in use), runs as its own
// session with achievements off, and can start connected to the first by the cable.
#include <algorithm>
#include <optional>
#include <utility>

#include "../app/Catalogue.hpp"
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"

namespace pv::ui {

namespace {

String u8(const std::string& s) { return Unicode::FromUTF8(s); }

} // namespace

int HostApp::copies_running(int game) const {
    int n = 0;
    for (const auto& h : m_hh)
        if (h->game == game && h->off_t < 0) n++;
    return n;
}

int HostApp::next_copy_of(int game) const {
    std::vector<int> running;
    for (const auto& h : m_hh)
        if (h->game == game && h->off_t < 0) running.push_back(h->copy);
    return app::copies::next_copy(running);
}

bool HostApp::copy_source_live(const Handheld& h) const {
    return h.live() && !h.session->turn_off_requested() && h.restart == Handheld::Restart::None;
}

bool HostApp::second_copy_offered(const Handheld& h) const {
    if (h.game < 0 || h.game >= (int)m_games.size() || !copy_source_live(h)) return false;
    const app::CatalogGame& g = m_games[h.game].game;
    // A collection without second copies has no menu item for them (nor the check token that presses it).
    const bool self_link = app::collection::current().has(app::collection::Feature::SecondCopy) && app::link_self(g.id);
    return app::copies::second_copy_offered(self_link, g.handheld() && !is_n64(h.game), copies_running(h.game), at_cap(),
                                            m_pending.waiting());
}

String HostApp::copy_name(const String& name, int copy) const {
    return copy >= 2 ? format_str(tr(Str::CopyName), {name, Format(copy)}) : name;
}

void HostApp::draw_copy_mark(const Vec2& center, double r, int copy) const {
    const Theme& t = T();
    const Circle c{center, r};
    c.drawShadow(Vec2{0, r * 0.15}, r * 0.6, 0, t.shadow);
    c.draw(t.ink);
    c.drawFrame(std::max(1.0, r * 0.14), t.surface);
    text_center(Format(copy), r * 1.3 / g_ui.u, center, t.surface);
}

void HostApp::open_second_copy(const Handheld& h, const char* how) {
    if (!second_copy_offered(h)) {
        PV_LOG("second copy (%s): not offered for %s", how, h.session ? h.session->instance_id().c_str() : "?");
        g_ui.play(Sfx::Error);
        return;
    }
    const std::string id = m_games[h.game].game.id;
    m_copy_of = h.serial;
    m_copy_game = app::HeldGame{id};
    m_copy_rev = m_library->revision();
    m_copy_rows = app::copies::save_choices(m_library->saves_for_game(id), m_library->cartridge_save(id),
                                            [&](const std::string& s) { return m_library->is_locked(s); });
    m_copy_row = app::copies::first_choice(m_copy_rows); // the new empty save
    m_copy_connect = false;
    close_handheld_menu();
    m_cable_menu = 0;
    m_cart_menu = -1;
    m_modal = Modal::SecondCopy;
    m_modal_t = 0;
    m_modal_focus = m_copy_row; // on the list: Start is a deliberate step down
    g_ui.play(Sfx::Prompt);
    std::string rows;
    for (const auto& r : m_copy_rows)
        rows += " " + (r.save_id.empty() ? std::string("new") : r.save_id) + (r.in_use ? "(in use)" : "") + (r.in_cartridge ? "(cartridge)" : "");
    PV_LOG("second copy (%s): picker for %s open, rows:%s; row %d picked", how, id.c_str(), rows.c_str(), m_copy_row);
}

void HostApp::draw_second_copy_modal(double scale) {
    const Theme& t = T();
    const int game = app::find_game(m_games, m_copy_game);
    const Handheld* first = handheld_by_serial(m_copy_of);
    if (game < 0 || !first || first->game != game || !copy_source_live(*first)) {
        PV_LOG("second copy: the picker closes, its first copy is no longer running");
        m_modal = Modal::None;
        return;
    }
    const app::CatalogGame& g = m_games[game].game;
    // A save made, deleted or put in the cartridge meanwhile: the rows read again, the pick kept
    // while its save is still there and free.
    if (const uint64_t rev = m_library->revision(); rev != m_copy_rev) {
        m_copy_rev = rev;
        auto fresh = app::copies::save_choices(m_library->saves_for_game(g.id), m_library->cartridge_save(g.id),
                                               [&](const std::string& s) { return m_library->is_locked(s); });
        const int keep = app::copies::keep_choice(m_copy_rows, m_copy_row, fresh);
        PV_LOG("second copy: the saves changed, %zu rows now; row %d picked", fresh.size(), keep);
        m_copy_rows = std::move(fresh);
        m_copy_row = keep;
        m_modal_focus = std::min(m_modal_focus, (int)m_copy_rows.size() - 1);
    }
    const int copy_no = next_copy_of(game);
    const std::optional<app::SessionAccount> account = session_account();
    const bool signed_in = account && account->achievements();
    const double W = page_w(), H = page_h();
    const int n = (int)m_copy_rows.size();
    // Start connected: only when the first copy can take the cable now (it runs on Gambatte with its port).
    const bool cable = app::can_take_cable(cable_side(*first));
    if (!cable) m_copy_connect = false;
    const double row_h = px(76), gap = px(8);
    const double list_h = n * (row_h + gap);
    const double switch_h = cable ? px(64) : 0;
    const double card_h = std::min(H - px(32), px(128 + 28 + 40 + 16) + list_h + switch_h + px(32 + 68 + 32));
    const RectF card{W / 2 - px(460), std::max(px(16), H / 2 - card_h / 2), px(920), card_h};
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const String name = u8(app::cart_label(g.title).name);
    // The first copy ended and the one left opens this: the new one would be the first again.
    const bool another = copy_no != 2;
    const RectF body = card_with_header(card, tr(another ? Str::CopyKickerAnother : Str::CopyKicker),
                                        another ? tr(Str::CopyItemAnother) : format_str(tr(Str::CopyTitle), {name}), game_color(g.id));
    double y = body.y + px(28);
    String intro = format_str(tr(Str::CopyIntro), {handheld_name(first->serial)});
    if (signed_in) intro += U" " + tr(app::copies::copy_gets_account(copy_no) ? Str::CopyWithAchievements : Str::CopyWithoutAchievements);
    text_fit(intro, 20, 15, Vec2{body.x + px(40), y + px(14)}, body.w - px(80), t.ink_muted);
    y += px(40 + 16);

    // Focus: 0..n-1 the rows, n the cable switch (when shown), then Cancel and Start.
    const int sw = cable ? n : -1;
    const int cancel_at = n + 1, start_at = n + 2;
    const uint32 pad = dialog_input();
    auto pressed = [&](app::GbButton b) { return (pad & app::gb_button_bit(b)) != 0; };
    const bool open = m_modal_t > 0;
    auto skip_switch = [&](int f, int dir) { return f == n && !cable ? f + dir : f; };
    if (nav_up()) m_modal_focus = m_modal_focus >= cancel_at ? (cable ? n : n - 1) : std::max(0, skip_switch(m_modal_focus - 1, -1));
    if (nav_down()) m_modal_focus = m_modal_focus >= cancel_at ? m_modal_focus : std::min(start_at, skip_switch(m_modal_focus + 1, 1));
    if (nav_left() && m_modal_focus == start_at) m_modal_focus = cancel_at;
    if (nav_right() && m_modal_focus == cancel_at) m_modal_focus = start_at;
    m_modal_focus = std::clamp(m_modal_focus, 0, start_at);
    const bool enter = open && (key_enter() || pressed(app::GbButton::A));
    bool cancel = open && pressed(app::GbButton::B);

    for (int i = 0; i < n; i++) {
        const app::copies::SaveChoice& c = m_copy_rows[(size_t)i];
        const RectF rr{body.x + px(40), y, body.w - px(80), row_h};
        const bool can = app::copies::can_pick(m_copy_rows, i);
        const RoundRect box = rr.rounded(px(18));
        const Feel f = feel(rr, can);
        {
            std::optional<ScopedColorMul2D> dim;
            if (!can) dim.emplace(ColorF{1, kDisabledAlpha});
            box.draw(m_copy_row == i ? t.surface : t.surface_alt);
            if (m_copy_row == i) box.drawFrame(px(3), 0, t.accent);
            else if (can) draw_feel(box, f, false);
            // The pick: a round mark on the left, filled on the row picked.
            const Circle dot{rr.x + px(32), rr.center().y, px(11)};
            dot.drawFrame(px(2.5), m_copy_row == i ? t.accent : t.ink_muted);
            if (m_copy_row == i) Circle{dot.center, px(6)}.draw(t.accent);
            const double tx = rr.x + px(64);
            String title, meta;
            if (c.save_id.empty()) {
                title = tr(Str::CopyNewSave);
                meta = tr(Str::CopyNewSaveMeta);
            } else {
                const app::SaveSummary& s = summary(c.save_id);
                title = s.valid ? save_name(s) : format_str(tr(Str::CopySaveNumber), {Format(i)});
                meta = s.valid ? save_meta(s, true) : s.has_data ? String() : tr(Str::SvStartsNew);
                const auto rec = m_library->record(c.save_id);
                const String played = rec && !rec->last_played.empty() ? format_str(tr(Str::DetailLastPlayed), {u8(rec->last_played)})
                                                                       : tr(Str::DetailNeverPlayed);
                meta = meta.isEmpty() ? played : meta + U" · " + played;
            }
            const RectF tr_ = text_fit(title, 24, 17, Vec2{tx, rr.y + px(24)}, rr.w * 0.5, t.ink);
            text_fit(meta, 18, 14, Vec2{tx, rr.y + px(54)}, rr.x + rr.w - px(24) - tx, t.ink_muted);
            double tagx = tr_.x + tr_.w + px(14);
            auto tag = [&](const String& label, Tone tone) {
                const double ph = std::max(px(28), line_height(16) + px(8));
                tagx += status_pill(Vec2{tagx, tr_.center().y}, false, tone, PillIcon::None, label, ph, 16).w + px(8);
            };
            if (c.in_cartridge) tag(tr(Str::SvInCartridge), Tone::Ok);
            if (c.in_use) tag(tr(Str::SvInUse), Tone::Warn);
        }
        if (m_modal_focus == i) focus_ring(box);
        if (f.over && can) Cursor::RequestStyle(CursorStyle::Hand);
        if ((f.fired || (enter && m_modal_focus == i)) && can && m_copy_row != i) {
            m_copy_row = i;
            g_ui.play(Sfx::Tick);
        } else if (enter && m_modal_focus == i && !can) {
            g_ui.play(Sfx::Error);
        }
        y += row_h + gap;
    }
    if (cable) {
        const RectF sr{body.x + px(40), y + px(6), px(72), px(40)};
        const bool flip = toggle_switch(sr, m_copy_connect, m_modal_focus == sw) || (enter && m_modal_focus == sw);
        text_fit(format_str(tr(Str::CopyConnect), {handheld_name(first->serial)}), 20, 15, Vec2{sr.x + sr.w + px(16), sr.center().y},
                 body.w - px(80) - sr.w - px(16), t.ink);
        if (flip) {
            m_copy_connect = !m_copy_connect;
            g_ui.play(Sfx::Tick);
        }
    }
    // Cancel and Start, along the bottom.
    const String cancel_l = tr(Str::Cancel), start_l = tr(Str::StartOnItsOwn);
    const String go_l = m_copy_connect ? format_str(tr(Str::StartConnectedTo), {handheld_name(first->serial)}) : start_l;
    const double cw = std::max(pill_width(cancel_l, 24, 40), px(160)), gw = std::max(pill_width(go_l, 24, 40), px(200));
    const double by = card.y + card.h - px(32 + 68);
    const RectF gr{card.x + card.w - px(40) - gw, by, gw, px(68)};
    const RectF cr{gr.x - px(16) - cw, by, cw, px(68)};
    const bool can_go = app::copies::can_pick(m_copy_rows, m_copy_row);
    cancel = pill_button(cr, cancel_l, ButtonKind::Secondary, m_modal_focus == cancel_at) || cancel || (enter && m_modal_focus == cancel_at);
    bool go = pill_button(gr, go_l, ButtonKind::Primary, m_modal_focus == start_at, can_go) || (enter && m_modal_focus == start_at);
    // A check's press (--then-open copy-start / copy-start-connected), through the same gate.
    if (const int test = std::exchange(m_copy_test, 0); test > 0 && open) {
        if (test == 2) m_copy_connect = cable;
        PV_LOG("--then-open copy-start%s: %s", test == 2 ? "-connected" : "", !can_go ? "the save picked is in use"
                                                                          : test == 2 && !cable ? "the first copy cannot take the cable; starts on its own"
                                                                                                : "pressed");
        go = true;
    }
    if (cancel) {
        PV_LOG("second copy: Cancel");
        m_modal = Modal::None;
        return;
    }
    if (!go) return;
    if (!can_go) {
        show_toast(tr(Str::CopyNoneFree));
        g_ui.play(Sfx::Error);
        return;
    }
    start_second_copy("its picker");
}

void HostApp::start_second_copy(const char* how) {
    m_modal = Modal::None;
    const int game = held_game_now(m_copy_game, "second copy");
    if (game < 0) return;
    const std::string id = m_games[game].game.id;
    Handheld* first = handheld_by_serial(m_copy_of);
    const int copy = next_copy_of(game);
    auto refuse = [&](Str why, const char* log) {
        PV_LOG("second copy of %s: nothing starts, %s", id.c_str(), log);
        show_toast(tr(why));
        g_ui.play(Sfx::Error);
    };
    if (!first || first->game != game || !copy_source_live(*first) || copy == 0) {
        PV_LOG("second copy of %s: nothing starts, its first copy is no longer running", id.c_str());
        g_ui.play(Sfx::Error);
        return;
    }
    if (m_pending.waiting()) return refuse(Str::StartWaiting, "another game is about to start");
    if (at_cap()) return refuse(Str::CapReached, "the stage is full");
    if (!runtime_ready()) {
        PV_LOG("second copy of %s: nothing starts, the game runtime is not ready", id.c_str());
        show_toast(play_block_reason());
        g_ui.play(Sfx::Error);
        return;
    }
    if (m_copy_row < 0 || m_copy_row >= (int)m_copy_rows.size()) return;
    std::string save = m_copy_rows[(size_t)m_copy_row].save_id;
    // Looked at again: the save may have been taken since the picker opened.
    if (!save.empty() && m_library->is_locked(save)) return refuse(Str::CopyNoneFree, ("save " + save + " is in use").c_str());
    // The new empty save is made only now, every other check passed, and taken back should the
    // start still fail (no empty save left behind).
    bool made = false;
    if (save.empty()) {
        std::string err;
        if (m_library->create_loose_save(id, &save, &err) != app::SaveEdit::Ok) {
            PV_LOG("second copy of %s: no new save (%s)", id.c_str(), err.c_str());
            return refuse(Str::CopyNewSaveFailed, "a new save could not be made");
        }
        made = true;
    }
    const bool connected = m_copy_connect && app::can_take_cable(cable_side(*first));
    const uint64 partner = first->serial;
    PV_LOG("second copy of %s (%s): copy %d on save %s%s", id.c_str(), how, copy, save.c_str(),
           connected ? ", connected to the first copy" : "");
    const CopyStart cs{copy, save};
    if (!start_session(game, {}, connected, nullptr, &cs)) {
        if (made) {
            std::string err;
            const app::SaveEdit e = m_library->discard_new_save(save, &err);
            PV_LOG("second copy of %s: it did not start; its new save %s %s", id.c_str(), save.c_str(),
                   e == app::SaveEdit::Ok ? "is taken back" : ("stays (" + err + ")").c_str());
        }
        return;
    }
    if (connected) connect_cable(partner, m_hh.back()->serial); // plugs in once the new copy runs
}

} // namespace pv::ui
