// Red and Blue as a Super Game Boy, and the link cable. Without a cable they run on mGBA with
// the colours the game sets for each scene and its border; mGBA has no cable, so a cable plugged
// into one of them starts it again on Gambatte, after the player's yes (Cancel focused). The game
// turns off as from its menu (saved, stored) and starts again in the same handheld; the cable
// plugs in once both games run. An unplug, a partner gone or a cable that could not connect offers
// the way back (Keep playing focused; kept, it is not asked again).
#include <algorithm>
#include <utility>
#include <optional>

#include "../app/Catalogue.hpp"
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"

namespace pv::ui {

namespace {

String u8(const std::string& s) { return Unicode::FromUTF8(s); }

constexpr double kRelinkTimeout = 90.0; // seconds for both games to run on Gambatte after the yes

} // namespace

String HostApp::handheld_names(const std::vector<uint64>& serials, Str one, Str two) const {
    Array<String> names;
    for (uint64 s : serials) {
        String n = handheld_name(s);
        // A handheld without a short name: its game's title (never a blank).
        for (const auto& h : m_hh)
            if (n.isEmpty() && h->serial == s && h->game >= 0 && h->game < (int)m_games.size()) n = u8(m_games[h->game].game.title);
        if (!n.isEmpty()) names << n;
    }
    if (names.size() == 1) return format_str(tr(one), {names[0]});
    if (names.size() >= 2) return format_str(tr(two), {names[0], names[1]});
    return String();
}

void HostApp::ask_relink(uint64 a, uint64 b, int start_game) {
    // One at a time, and never over another dialog: a cable waits for the restart under way.
    if (restart_pending() || m_modal != Modal::None) {
        PV_LOG("restart dialog not opened: %s", m_modal != Modal::None ? "another dialog is open" : "a restart is under way");
        show_toast(tr(Str::RelinkBusy));
        g_ui.play(Sfx::Error);
        return;
    }
    Relink q;
    q.a = a;
    q.b = b;
    q.start_game = app::hold_game(m_games, start_game);
    // Who restarts: the games on mGBA (Red and Blue only). A cart to start connected is a game on
    // Gambatte with its port to come.
    const Handheld* ha = handheld_by_serial(a);
    if (!ha) return;
    app::CableSide sa = cable_side(*ha), sb;
    if (const Handheld* hb = handheld_by_serial(b)) {
        sb = cable_side(*hb);
    } else if (q.start_game.held()) {
        sb.game = 0;
        sb.id = q.start_game.id;
        sb.live = sb.has_port = true;
    }
    const app::RelinkPlan plan = app::plan_relink(sa, sb);
    if (plan.refused || plan.restart.empty()) {
        PV_LOG("restart dialog not opened: a game cannot take the cable now");
        show_toast(tr(Str::CableFailed));
        g_ui.play(Sfx::Error);
        return;
    }
    std::string who;
    for (uint64 s : plan.restart) {
        q.restart.push_back(s);
        const Handheld* h = handheld_by_serial(s);
        who += (who.empty() ? "" : ", ") + (h && h->session ? h->session->instance_id() : std::string("?"));
    }
    m_relink_ask = q;
    close_handheld_menu();
    m_cable_menu = 0;
    m_cart_menu = -1;
    m_modal = Modal::Relink;
    m_modal_t = 0;
    m_modal_focus = app::nav::footer_first_focus(true); // Cancel: the action restarts or ends something
    g_ui.play(Sfx::Prompt);
    PV_LOG("restart dialog: %s would start again on Gambatte for the cable%s (Cancel focused)", who.c_str(),
           q.start_game.held() ? (", with " + q.start_game.id + " started connected").c_str() : "");
}

bool HostApp::restart_handheld(Handheld& h, Handheld::Restart to) {
    if (to == Handheld::Restart::None || !h.session || h.off_t >= 0 || h.restart != Handheld::Restart::None ||
        h.session->turn_off_requested() || h.session->finished())
        return false;
    // Not while the mid-save warning about it is open: that warning would then be about another session.
    if (m_modal == Modal::MidSave && m_midsave_serial == h.serial) return false;
    h.restart = to;
    h.restart_t = Scene::Time();
    if (m_menu_serial == h.serial) close_handheld_menu();
    if (m_volume_serial == h.serial) close_volume();
    PV_LOG("restart: %s turns off to start again on %s", h.session->instance_id().c_str(),
           to == Handheld::Restart::ToSgb       ? "mGBA as a Super Game Boy"
           : to == Handheld::Restart::ToGambatte ? "Gambatte for the cable"
           : to == Handheld::Restart::ToLink     ? "gpSP for the link"
           : to == Handheld::Restart::ToWifi     ? "melonDS DS with its Wi-Fi on"
                                                 : "mGBA without the link");
    h.session->request_turn_off(); // saved and stored, as Turn off does
    return true;
}

bool HostApp::relaunch(Handheld& h) {
    const std::optional<app::SessionOutcome> out = h.session->outcome();
    const std::string old = h.session->instance_id();
    if (!out || !app::restart_allowed(out->end, out->commit_error)) {
        PV_LOG("restart: %s is not started again: it did not turn off cleanly", old.c_str());
        // On its way to the link: no link (nothing starts on gpSP after a failed store); the other
        // game comes back on mGBA, and the player is told which save was not stored.
        for (GiftBox& b : m_gift_boxes)
            if (b.wifi && b.device && b.game == h.serial) end_wifi(b, "a save could not be stored");
            else if (b.cart && b.device && b.game == h.serial)
                end_cart(b, "a save could not be stored", format_str(tr(Str::Gen3SaveNotStored), {handheld_name(h.serial)}));
        if (h.restart == Handheld::Restart::ToLink)
            for (const Gen3Link& l : m_links)
                if (l.host == h.serial || l.client == h.serial) {
                    end_gen3_link(l.id, "a save could not be stored", format_str(tr(Str::Gen3SaveNotStored), {handheld_name(h.serial)}));
                    break;
                }
        return false;
    }
    // What the turn off left to say is said before it starts again (one toast: a copy set aside first).
    if (!out->backup_error.empty()) PV_LOG("restart: %s backup not made: %s", old.c_str(), out->backup_error.c_str());
    if (!out->set_aside.empty()) {
        PV_LOG("restart: %s working copy set aside", old.c_str());
        show_toast(handheld_names({h.serial}, Str::RestartSetAside, Str::RestartSetAside));
    } else if (!out->backup_error.empty()) {
        show_toast(tr(Str::BackupFailedToast));
    }
    const Handheld::Restart to = h.restart;
    // Its window is sized for where it stands once the stage settles with its new shape (Gambatte:
    // the Game Boy's; back to mGBA: the Super Game Boy's).
    app::StageSlot place;
    place.picture = h.p > 0 ? (int)std::lround(h.p) : 2;
    {
        std::vector<app::ScreenShape> shapes;
        for (const auto& o : m_hh) {
            app::ScreenShape shape = target_shape(*o);
            if (o.get() == &h && to == Handheld::Restart::ToGambatte) shape = app::ScreenShape::GameBoy;
            if (o.get() == &h && to == Handheld::Restart::ToSgb) shape = app::game_boy_shape(true, m_cfg.sgb_border);
            shapes.push_back(shape);
        }
        const auto slots = stage_slots(shapes, m_focus, true);
        for (size_t i = 0; i < m_hh.size() && i < slots.size(); i++)
            if (m_hh[i].get() == &h) place = slots[i];
    }
    // To the link core: its part in the link (a client gets the host's port, gen3_link_waits held it
    // back until there is one).
    std::optional<LinkStart> link;
    if (to == Handheld::Restart::ToLink) {
        for (const Gen3Link& l : m_links) {
            if (l.host != h.serial && l.client != h.serial) continue;
            LinkStart ls;
            ls.role = l.host == h.serial ? app::NetplayRole::Host : app::NetplayRole::Client;
            if (ls.role == app::NetplayRole::Client)
                if (const Handheld* host = handheld_by_serial(l.host); host && host->session && host->link_core)
                    ls.port = host->session->netplay_port();
            link = ls;
        }
        if (const GiftBox* b = cart_box(h.serial); b && b->cart->ready())
            link = LinkStart{app::NetplayRole::Client, b->cart->port(), true};
        // The save's linked mark goes on once it runs on gpSP (update_gen3_links).
        if (!link || (link->role == app::NetplayRole::Client && link->port == 0)) {
            PV_LOG("restart: %s starts again on mGBA: its link is gone", old.c_str());
            link.reset();
        }
    }
    app::LaunchPlan chosen;
    // The same copy on the same save (a second copy never lands on the cartridge's save).
    const CopyStart copy = app::copies::restart_of(h.copy, h.session ? h.session->save_id() : std::string());
    auto next = make_session(h.game, {}, to == Handheld::Restart::ToGambatte, place, h.controller_index, h.serial, &chosen,
                             link ? &*link : nullptr, &copy);
    if (!next) {
        PV_LOG("restart: %s could not start again", old.c_str());
        return false;
    }
    PV_LOG("restart: %s turned off in %.1f s (save stored: %s); starting again on %s%s", old.c_str(),
           Scene::Time() - h.restart_t, out->committed ? "yes" : "nothing to store", chosen.core.c_str(),
           chosen.super_game_boy ? " as a Super Game Boy" : "");
    settle_gifts(h, *out);
    take_session_unlocks(h);     // the last ones the old session wrote, before it goes
    h.session = std::move(next); // the old one's worker has ended
    h.session->start();
    if (m_modal == Modal::MidSave && m_midsave_serial == h.serial) m_modal = Modal::None, m_midsave_serial = 0;
    h.from_sgb = to == Handheld::Restart::ToGambatte;
    h.sgb = chosen.super_game_boy;
    h.sgb_border = m_cfg.sgb_border;
    h.link_core = link.has_value();
    h.badge_logged = false;
    h.restart = Handheld::Restart::None;
    h.restarting = true; // its last still, in its old shape, with Restarting…, until the new window shows
    h.frame_seq = 0;
    h.ended.reset();
    h.ra_note = app::AchievementsNote::None;
    h.ra_end_seen = false;
    h.ra_times_asked = false;
    h.ra_test_loaded = 0;
    h.ra_test_user.clear();
    if (h.session) m_dex_data.forget(h.session->instance_id()); // the new session says what it owns afresh
    h.log_seq = 0;
    h.log_time = -1;
    h.booting_logged = false;
    h.off_wanted = false;
    // The keyboard stays with the focused game, this one or another: its window is brought back to
    // the front once this one shows.
    if (m_focus >= 0 && m_focus < (int)m_hh.size()) m_pending_game_focus = m_hh[m_focus]->serial;
    return true;
}

void HostApp::update_relink() {
    if (m_relink) {
        Relink& r = *m_relink;
        Handheld* a = handheld_by_serial(r.a);
        Handheld* b = handheld_by_serial(r.b);
        auto gone = [](const Handheld* h) {
            return !h || h->off_t >= 0 || (h->session && h->session->turn_off_requested() && h->restart == Handheld::Restart::None);
        };
        auto ready = [&](const Handheld* h) {
            return h->restart == Handheld::Restart::None && h->live() && m_relay.has_port(h->serial);
        };
        auto running_without_port = [&](const Handheld* h) {
            return h->restart == Handheld::Restart::None && h->session && h->session->phase() == app::SessionPhase::Running &&
                   !m_relay.has_port(h->serial);
        };
        const bool timed_out = m_relink_t >= 0 && Scene::Time() - m_relink_t > kRelinkTimeout;
        if (gone(a) || gone(b) || running_without_port(a) || running_without_port(b) || timed_out) {
            // Not started again (a failed store, a crash, turned off meanwhile), no port after all, the
            // partner gone, or not ready in time: no cable. Only the games that failed are named.
            std::vector<uint64> failed;
            for (uint64 s : {r.a, r.b}) {
                const Handheld* h = handheld_by_serial(s);
                const bool restarted = std::find(r.restart.begin(), r.restart.end(), s) != r.restart.end();
                if (restarted && (gone(h) || running_without_port(h) || (timed_out && !ready(h)))) failed.push_back(s);
            }
            PV_LOG("restart: the link cable is not connected (%s)",
                   timed_out ? "the games were not ready in time" : "a game did not start again with its link port, or left");
            const String names = handheld_names(failed, Str::RelinkFailed, Str::RelinkFailedTwo);
            show_toast(names.isEmpty() ? tr(Str::CableFailed) : names);
            g_ui.play(Sfx::Error);
            // A game that left the Super Game Boy for this cable is offered the way back (a cart started
            // connected for it too).
            bool queued = false;
            std::vector<uint64> left = r.restart;
            for (uint64 s : {r.a, r.b})
                if (const Handheld* h = handheld_by_serial(s); h && h->from_sgb && std::find(left.begin(), left.end(), s) == left.end())
                    left.push_back(s);
            for (uint64 s : left) {
                const Handheld* h = handheld_by_serial(s);
                // (one still on its way to Gambatte is asked once it runs there)
                if (h && (h->from_sgb || h->restart == Handheld::Restart::ToGambatte || h->restarting) &&
                    std::find(m_sgb_offer.begin(), m_sgb_offer.end(), s) == m_sgb_offer.end()) {
                    m_sgb_offer.push_back(s);
                    queued = true;
                }
            }
            if (queued) m_sgb_offer_at = Scene::Time() + 1.0; // after the toast has been read a moment
            m_relink.reset();
            m_relink_t = -1;
        } else if (ready(a) && ready(b)) {
            PV_LOG("restart: both games run on Gambatte; the cable plugs in");
            const uint64 from = r.a, to = r.b;
            m_relink.reset();
            m_relink_t = -1;
            plug_cable(from, to);
        }
    }

    // The offer back to the Super Game Boy, once the unplug has played and nothing else is open.
    if (!m_sgb_offer.empty() && Scene::Time() >= m_sgb_offer_at && m_modal == Modal::None && !m_closing) {
        // A game still restarting is asked once its new window shows.
        for (uint64 s : m_sgb_offer)
            if (const Handheld* h = handheld_by_serial(s); h && (h->restart != Handheld::Restart::None || h->restarting))
                return;
        std::erase_if(m_sgb_offer, [&](uint64 s) {
            const Handheld* h = handheld_by_serial(s);
            return !h || !app::sgb_offer_eligible(h->from_sgb, h->live(), h->session->turn_off_requested(),
                                                  h->restart != Handheld::Restart::None,
                                                  app::cable_of(all_cables(), s) != nullptr);
        });
        if (m_sgb_offer.empty()) return;
        std::string who;
        for (uint64 s : m_sgb_offer) who += (who.empty() ? "" : ", ") + handheld_by_serial(s)->session->instance_id();
        close_handheld_menu();
        m_cable_menu = 0;
        m_cart_menu = -1;
        m_modal = Modal::SgbOffer;
        m_modal_t = 0;
        m_modal_focus = app::nav::footer_first_focus(true); // Keep playing
        g_ui.play(Sfx::Prompt);
        PV_LOG("Super Game Boy offer: %s may start again on mGBA (Keep playing focused)", who.c_str());
    }
}

// Plugging a cable into a game on mGBA: who starts again, the warning, Cancel focused.
void HostApp::draw_relink_modal(double scale) {
    // A game it names has ended meanwhile: the question is gone.
    for (uint64 s : m_relink_ask.restart)
        if (const Handheld* h = handheld_by_serial(s); !h || !h->live() || h->session->turn_off_requested()) {
            PV_LOG("restart dialog closed: a game it names is no longer running");
            m_modal = Modal::None;
            return;
        }
    const Theme& t = T();
    const double W = page_w(), H = page_h();
    // The card grows so that every line shows whole.
    const std::vector<DialogLine> lines{{handheld_names(m_relink_ask.restart, Str::RelinkLeadOne, Str::RelinkLeadTwo), 26, t.ink, 0},
                                        {tr(Str::RestartLose), 22, t.ink_muted, 12}};
    const RectF card = dialog_card(920, lines, W, H);
    log_dialog_lines("restart", lines, card);
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const RectF body = card_with_header(card, tr(Str::RelinkKicker), tr(Str::RelinkTitle), t.accent);
    draw_dialog_lines(lines, body.x + px(40), body.y + px(26), body.w - px(80), card.y + card.h - px(28 + 68 + 32));

    using A = app::nav::FooterAnswer;
    const A answer = dialog_footer(card, {tr(Str::Cancel), tr(Str::RelinkGo), ButtonKind::DangerFilled, 160, 0, 0, take_restart_answer()});
    if (answer == A::Cancel) {
        PV_LOG("restart dialog answered: Cancel");
        m_modal = Modal::None;
        return;
    }
    if (answer != A::Confirm) return;
    m_modal = Modal::None;
    PV_LOG("restart dialog answered: Restart and connect");
    Relink q = m_relink_ask;
    // Checked again now: both games can still take this cable (the partner runs, neither has one).
    for (uint64 s : {q.a, q.b}) {
        if (s == 0) continue;
        const Handheld* h = handheld_by_serial(s);
        if (!h || !app::can_take_cable(cable_side(*h))) {
            PV_LOG("restart: nothing restarts, a game can no longer take the cable");
            show_toast(tr(Str::CableFailed));
            g_ui.play(Sfx::Error);
            return;
        }
    }
    if (restart_pending()) {
        PV_LOG("restart: nothing restarts, another restart is under way");
        show_toast(tr(Str::RelinkBusy));
        g_ui.play(Sfx::Error);
        return;
    }
    if (q.start_game.held()) { // the cart to start connected boots on Gambatte now (looked up now)
        const int cart = held_game_now(q.start_game, "restart");
        if (cart < 0) return;
        if (!start_game(cart, true)) {
            PV_LOG("restart: %s did not start, so nothing restarts", q.start_game.id.c_str());
            return;
        }
        q.b = m_hh.back()->serial;
        q.start_game.clear();
    }
    std::vector<uint64> restarted;
    for (uint64 s : q.restart)
        if (Handheld* h = handheld_by_serial(s); h && restart_handheld(*h, Handheld::Restart::ToGambatte)) restarted.push_back(s);
    if (restarted.empty()) {
        // Nothing could turn off to start again: no cable, and a cart started for it turns off again.
        PV_LOG("restart: nothing restarted, so the link cable is not connected");
        show_toast(handheld_names(q.restart, Str::RelinkFailed, Str::RelinkFailedTwo));
        g_ui.play(Sfx::Error);
        if (q.b != 0 && std::find(q.restart.begin(), q.restart.end(), q.b) == q.restart.end())
            if (Handheld* started = handheld_by_serial(q.b); started && m_relink_ask.start_game.held()) request_turn_off(*started);
        return;
    }
    q.restart = restarted;
    m_relink = q;
    m_relink_t = Scene::Time();
}

void HostApp::draw_sgb_offer_modal(double scale) {
    std::erase_if(m_sgb_offer, [&](uint64 s) {
        const Handheld* h = handheld_by_serial(s);
        return !h || !h->live() || h->session->turn_off_requested();
    });
    if (m_sgb_offer.empty()) {
        PV_LOG("Super Game Boy offer closed: the game is no longer running");
        m_modal = Modal::None;
        return;
    }
    const Theme& t = T();
    const double W = page_w(), H = page_h();
    const std::vector<DialogLine> lines{{handheld_names(m_sgb_offer, Str::SgbOfferLeadOne, Str::SgbOfferLeadTwo), 26, t.ink, 0},
                                        {tr(Str::RestartLose), 22, t.ink_muted, 12}};
    const RectF card = dialog_card(920, lines, W, H);
    log_dialog_lines("offer", lines, card);
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const Handheld* first = handheld_by_serial(m_sgb_offer[0]);
    const bool known = first && first->game >= 0 && first->game < (int)m_games.size();
    const RectF body = card_with_header(card, known ? u8(m_games[first->game].game.title) : tr(Str::RelinkKicker),
                                        tr(Str::SgbOfferTitle), known ? game_color(m_games[first->game].game.id) : t.accent);
    draw_dialog_lines(lines, body.x + px(40), body.y + px(26), body.w - px(80), card.y + card.h - px(28 + 68 + 32));

    using A = app::nav::FooterAnswer;
    const A answer = dialog_footer(card, {tr(Str::KeepPlaying), tr(Str::SgbOfferGo), ButtonKind::Primary, 160, 160, 0, take_restart_answer()});
    if (answer == A::Cancel) {
        decline_sgb_offer("");
        return;
    }
    if (answer != A::Confirm) return;
    PV_LOG("Super Game Boy offer answered: Restart");
    m_modal = Modal::None;
    for (uint64 s : std::exchange(m_sgb_offer, {}))
        if (Handheld* h = handheld_by_serial(s); h && !restart_handheld(*h, Handheld::Restart::ToSgb)) {
            h->from_sgb = false; // it could not turn off now: not asked again
            PV_LOG("restart: %s could not turn off to start again", h->session ? h->session->instance_id().c_str() : "?");
        }
}

void HostApp::decline_sgb_offer(const char* how) {
    PV_LOG("Super Game Boy offer answered: Keep playing%s", how);
    // Not asked again: the game stays on Gambatte until it is turned off.
    for (uint64 s : std::exchange(m_sgb_offer, {}))
        if (Handheld* h = handheld_by_serial(s)) h->from_sgb = false;
    m_modal = Modal::None;
}

void HostApp::log_dialog_lines(const char* which, const std::vector<DialogLine>& lines, const RectF& card) {
    std::string said = std::string("dialog lines: ") + which + " on a " + std::to_string((int)card.w) + "x" + std::to_string((int)card.h) + " card:";
    const double w = card.w - px(80);
    for (const DialogLine& l : lines) {
        const int rows = (int)std::lround(text_box_height(l.text, l.size, w) / line_height(l.size));
        said += " '" + l.text.toUTF8() + "' in " + std::to_string(rows) + (rows == 1 ? " row;" : " rows;");
    }
    if (said == m_dialog_logged) return;
    m_dialog_logged = said;
    PV_LOG("%s", said.c_str());
}

app::nav::FooterAnswer HostApp::dialog_footer(const RectF& card, const FooterSpec& f) {
    const uint32 pad = dialog_input();
    auto pressed = [&](app::GbButton b) { return (pad & app::gb_button_bit(b)) != 0; };
    app::nav::FooterInput move;
    move.left = nav_left(), move.right = nav_right(), move.up = nav_up(), move.down = nav_down();
    app::nav::footer_step(m_modal_focus, move, f.extra);
    const double cw = std::max(pill_width(f.cancel, 24, 40), px(f.cancel_min));
    const double gw = std::max(pill_width(f.confirm, 24, 40), px(f.confirm_min));
    const double by = card.y + card.h - px(32 + 68);
    const RectF gr{card.x + card.w - px(40) - gw, by, gw, px(68)};
    const RectF cr{gr.x - px(16) - cw, by, cw, px(68)};
    app::nav::FooterInput act;
    act.click_cancel = pill_button(cr, f.cancel, ButtonKind::Secondary, m_modal_focus == f.extra);
    act.click_confirm = pill_button(gr, f.confirm, f.confirm_kind, m_modal_focus == f.extra + 1);
    act.enter = key_enter() || pressed(app::GbButton::A) || f.enter;
    act.back = pressed(app::GbButton::B);
    act.scripted = f.scripted;
    act.open_for = m_modal_t;
    return app::nav::footer_step(m_modal_focus, act, f.extra);
}

int HostApp::take_restart_answer() {
    // The checks' answer, once the dialog has shown a second: 1 for restart, -1 for cancel or keep.
    // Anything else is logged and skipped; it never counts as an answer.
    while (!m_opts.answer_restart.empty() && m_modal_t >= 1.0) {
        const std::string answer = m_opts.answer_restart.front();
        m_opts.answer_restart.pop_front();
        if (answer == "restart" || answer == "cancel" || answer == "keep") {
            PV_LOG("--answer-restart: %s", answer.c_str());
            return answer == "restart" ? 1 : -1;
        }
        PV_LOG("--answer-restart: unknown answer \"%s\" skipped (restart, cancel or keep)", answer.c_str());
    }
    return 0;
}

} // namespace pv::ui
