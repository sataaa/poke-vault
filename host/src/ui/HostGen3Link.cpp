// The link cable between two Game Boy Advance games. mGBA has no cable, so a cable plugged between
// two of them asks first (Cancel focused): both games turn off as from their menu (saved and
// stored) and start again in their handhelds on gpSP, one as the link's host and the other as its
// client on 127.0.0.1; the cable is drawn once both run there. Achievements are off on gpSP, and
// the saves are marked as played linked. Unplugging asks too (Keep linked focused) and starts both
// again on mGBA. When one linked game turns off or ends, the other starts again on mGBA by itself:
// a game alone on the link cannot go on.
//
// A Game Boy Advance cart started connected to a running one asks the same way: the cart boots on
// gpSP at once and hosts, the running game restarts there and joins it.
#include <algorithm>
#include <utility>

#include "../app/Catalogue.hpp"
#include "../app/DolphinSession.hpp"
#include "../app/Gen3Save.hpp"
#include "../app/PokemonRules.hpp"
#include "../app/SessionPolicy.hpp"
#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"

namespace pv::ui {

// Looked up when the runtime object changes (install, update, another folder) and at most every
// 10 s otherwise, never every frame.
bool HostApp::have_link_core() const {
    const void* key = m_runtime ? (const void*)m_runtime.get() : nullptr;
    const double now = Scene::Time();
    if (key == m_link_core_key && m_link_core_at >= 0 && now - m_link_core_at < 10.0) return m_link_core;
    m_link_core_key = key;
    m_link_core_at = now;
    m_link_core = false;
    if (!m_runtime) return false;
    for (const auto& [core, rel] : m_runtime->pins().cores)
        if (core == app::kLinkCore) {
            std::error_code ec;
            m_link_core = std::filesystem::is_regular_file(m_runtime->paths().install / platform::path_from_utf8(rel), ec);
        }
    return m_link_core;
}

bool HostApp::gen3_link_waits(const Handheld& h) const {
    if (h.restart != Handheld::Restart::ToLink) return false;
    // An event cartridge hosts: the game starts once it listens (or without it when it could not).
    if (const GiftBox* b = cart_box(h.serial)) return !b->cart->ended() && !b->cart->ready();
    for (const Gen3Link& l : m_links) {
        if (l.client != h.serial) continue;
        // The client starts once its host runs on gpSP and listens.
        for (const auto& o : m_hh)
            if (o->serial == l.host)
                return !(o->link_core && o->restart == Handheld::Restart::None && o->session &&
                         o->session->phase() == app::SessionPhase::Running && o->session->netplay_port() != 0 &&
                         app::host_listening(o->session->netplay_state()));
        return false; // the host is gone: it starts again on mGBA
    }
    return false;
}

void HostApp::ask_gen3_link(uint64 a, uint64 b) {
    if (restart_pending() || m_modal != Modal::None) {
        PV_LOG("link dialog not opened: %s", m_modal != Modal::None ? "another dialog is open" : "a restart is under way");
        show_toast(tr(Str::RelinkBusy));
        g_ui.play(Sfx::Error);
        return;
    }
    const app::Gen3Refusal why = app::gen3_link_refusal(gen3_side(a), gen3_side(b), have_link_core());
    if (why != app::Gen3Refusal::None) {
        PV_LOG("link dialog not opened: refused (%d)", (int)why);
        show_toast(tr(why == app::Gen3Refusal::NotGen3       ? Str::Gen3OnlyGen3
                      : why == app::Gen3Refusal::NoCore      ? Str::Gen3NeedsRuntime
                      : why == app::Gen3Refusal::NoBlockRule ? Str::Gen3NoBlockRule
                                                             : Str::CableFailed));
        g_ui.play(Sfx::Error);
        return;
    }
    m_link_ask = Gen3Link{};
    m_link_ask.host = a; // the game the cable starts from leads the link
    m_link_ask.client = b;
    m_link_warn = catch_warnings({running_save(a), running_save(b)});
    for (const String& w : m_link_warn) PV_LOG("link dialog warns: %s", w.toUTF8().c_str());
    close_handheld_menu();
    m_cable_menu = 0;
    m_cart_menu = -1;
    m_modal = Modal::Gen3Link;
    m_modal_t = 0;
    m_modal_focus = app::nav::footer_first_focus(true); // Cancel: the action restarts or ends something
    g_ui.play(Sfx::Prompt);
    PV_LOG("link dialog: %s and %s would start again on gpsp for the link (Cancel focused)",
           handheld_by_serial(a)->session->instance_id().c_str(), handheld_by_serial(b)->session->instance_id().c_str());
}

app::Gen3Side HostApp::gen3_side(uint64 serial) const {
    app::Gen3Side g;
    const Handheld* h = nullptr;
    for (const auto& o : m_hh)
        if (o->serial == serial) h = o.get();
    if (!h) return g;
    g.game = serial;
    const app::CableSide c = cable_side(*h);
    g.id = c.id;
    g.live = c.live;
    bool in_link = false;
    for (const Gen3Link& l : m_links) in_link = in_link || l.host == serial || l.client == serial;
    in_link = in_link || cart_box(serial);
    g.has_cable = c.has_cable || h->link_core || in_link;
    g.commands = c.cable_possible;
    return g;
}

String HostApp::cart_name(int index) const {
    return index >= 0 && index < (int)m_games.size() ? Unicode::FromUTF8(app::cart_label(m_games[index].game.title).name) : String();
}

void HostApp::ask_gen3_start(uint64 partner, int index) {
    if (index < 0 || index >= (int)m_games.size()) return;
    const std::string id = m_games[index].game.id;
    // As the cart menu: one start waits at a time, and never past the cap.
    if (m_pending.waiting() || at_cap()) {
        PV_LOG("link dialog not opened: %s", m_pending.waiting() ? "another game is about to start" : "the stage is full");
        show_toast(tr(m_pending.waiting() ? Str::StartWaiting : Str::CapReached));
        g_ui.play(Sfx::Error);
        return;
    }
    if (restart_pending() || m_modal != Modal::None) {
        PV_LOG("link dialog not opened: %s", m_modal != Modal::None ? "another dialog is open" : "a restart is under way");
        show_toast(tr(Str::RelinkBusy));
        g_ui.play(Sfx::Error);
        return;
    }
    const app::Gen3StartPlan plan = app::plan_gen3_start(id, gen3_side(partner), have_link_core());
    if (plan.refusal != app::Gen3Refusal::None) {
        PV_LOG("link dialog not opened: %s cannot start connected (%d)", id.c_str(), (int)plan.refusal);
        show_toast(tr(plan.refusal == app::Gen3Refusal::NotGen3       ? Str::Gen3OnlyGen3
                      : plan.refusal == app::Gen3Refusal::NoCore      ? Str::Gen3NeedsRuntime
                      : plan.refusal == app::Gen3Refusal::NoBlockRule ? Str::Gen3NoBlockRule
                                                                      : Str::CableFailed));
        g_ui.play(Sfx::Error);
        return;
    }
    m_link_ask = Gen3Link{};
    m_link_ask.client = partner; // the running game restarts and joins
    m_link_ask.start_game = app::hold_game(m_games, index); // the cart starts on gpSP and hosts
    m_link_warn = catch_warnings({running_save(partner), {id, m_library ? m_library->cartridge_save(id) : std::string()}});
    for (const String& w : m_link_warn) PV_LOG("link dialog warns: %s", w.toUTF8().c_str());
    close_handheld_menu();
    m_cable_menu = 0;
    m_cart_menu = -1;
    m_modal = Modal::Gen3Link;
    m_modal_t = 0;
    m_modal_focus = app::nav::footer_first_focus(true); // Cancel: the action restarts or ends something
    g_ui.play(Sfx::Prompt);
    PV_LOG("link dialog: %s would start again on gpsp and %s start linked to it (Cancel focused)",
           handheld_by_serial(partner)->session->instance_id().c_str(), id.c_str());
}

// The yes to a cart started connected. Checked again first; then the cart boots on gpSP as the
// host, and the partner turns off (saved and stored) to start again there as the client. When the
// partner cannot turn off now, the cart turns off again and nothing is linked.
void HostApp::confirm_gen3_start() {
    Gen3Link l = m_link_ask;
    const int index = held_game_now(std::exchange(l.start_game, {}), "link");
    if (index < 0) return;
    const std::string id = m_games[index].game.id;
    const app::Gen3StartPlan plan = app::plan_gen3_start(id, gen3_side(l.client), have_link_core());
    if (plan.refusal != app::Gen3Refusal::None || handheld_of_game(index) >= 0) {
        PV_LOG("link: nothing starts, %s can no longer start connected", id.c_str());
        show_toast(tr(Str::CableFailed));
        g_ui.play(Sfx::Error);
        return;
    }
    if (m_pending.waiting() || at_cap()) {
        PV_LOG("link: nothing starts, %s", m_pending.waiting() ? "another game is about to start" : "the stage is full");
        show_toast(tr(m_pending.waiting() ? Str::StartWaiting : Str::CapReached));
        g_ui.play(Sfx::Error);
        return;
    }
    if (restart_pending()) {
        PV_LOG("link: nothing starts, another restart is under way");
        show_toast(tr(Str::RelinkBusy));
        g_ui.play(Sfx::Error);
        return;
    }
    LinkStart ls;
    ls.role = plan.cart;
    if (!start_game(index, false, &ls)) {
        PV_LOG("link: %s did not start, so nothing restarts", id.c_str());
        return;
    }
    Handheld& cart = *m_hh.back();
    const app::Gen3Pair pair = app::gen3_start_pair(plan, cart.serial, l.client);
    l.host = pair.host;
    l.client = pair.client;
    l.cart_hosted = true;
    l.id = m_next_link_id++;
    l.t = Scene::Time();
    m_links.push_back(l);
    Handheld* partner = handheld_by_serial(l.client);
    if (!partner || !restart_handheld(*partner, Handheld::Restart::ToLink)) {
        PV_LOG("link: the partner could not turn off to start again; %s turns off again", id.c_str());
        m_links.pop_back();
        request_turn_off(cart);
        show_toast(tr(Str::Gen3LinkFailed));
        g_ui.play(Sfx::Error);
        return;
    }
    PV_LOG("link %llu: %s starts on gpsp and hosts; %s starts again to join it", (unsigned long long)l.id,
           cart.session->instance_id().c_str(), partner->session->instance_id().c_str());
}

void HostApp::ask_gen3_unplug(uint64 link) {
    if (m_modal != Modal::None) {
        PV_LOG("unplug dialog not opened: another dialog is open");
        show_toast(tr(Str::RelinkBusy));
        g_ui.play(Sfx::Error);
        return;
    }
    const auto it = std::find_if(m_links.begin(), m_links.end(), [&](const Gen3Link& l) { return l.id == link; });
    if (it == m_links.end() || !it->joined) return;
    m_unplug_ask = link;
    close_handheld_menu();
    m_cable_menu = 0;
    m_cart_menu = -1;
    m_modal = Modal::Gen3Unplug;
    m_modal_t = 0;
    m_modal_focus = app::nav::footer_first_focus(true); // Keep linked
    g_ui.play(Sfx::Prompt);
    PV_LOG("unplug dialog: link %llu, both games would start again on mgba (Keep linked focused)", (unsigned long long)link);
}

void HostApp::return_from_link(uint64 serial) {
    const bool closing = m_closing || m_modal == Modal::ConfirmClose;
    Handheld* h = handheld_by_serial(serial);
    if (!h) return;
    if (h->restart == Handheld::Restart::ToLink) {
        h->restart = Handheld::Restart::FromLink; // turning off already: it comes back on mGBA
        PV_LOG("restart: %s starts again on mGBA instead", h->session ? h->session->instance_id().c_str() : "?");
        return;
    }
    const bool turning_off = h->session && h->session->turn_off_requested();
    if (app::partner_returns(h->live(), h->link_core, turning_off, closing) && !restart_handheld(*h, Handheld::Restart::FromLink)) {
        // Not now (it is still starting, say): tried again every frame until it goes or returns.
        PV_LOG("restart: %s cannot start again on mGBA yet; tried again", h->session->instance_id().c_str());
        m_link_returns.push_back(h->serial);
    }
}

// The link is over: every game of it still on gpSP starts again on mGBA (none while the app
// closes), a game still on its way to gpSP comes back on mGBA instead, and the cable springs back.
void HostApp::end_gen3_link(uint64 link, const char* why, const String& toast) {
    const auto it = std::find_if(m_links.begin(), m_links.end(), [&](const Gen3Link& l) { return l.id == link; });
    if (it == m_links.end()) return;
    const Gen3Link l = *it;
    m_links.erase(it);
    PV_LOG("link %llu ends: %s", (unsigned long long)l.id, why);
    for (uint64 s : {l.host, l.client}) return_from_link(s);
    if (m_modal == Modal::Gen3Unplug && m_unplug_ask == l.id) m_modal = Modal::None;
    String names;
    for (DrawnCable& c : m_cables)
        if (c.id == l.id) {
            names = c.names;
            if (c.out_t < 0) {
                c.out_t = 0; // the cable springs back now, with this toast and not the usual one
                if (m_cable_menu == c.id) m_cable_menu = 0;
                g_ui.play(Sfx::Seat);
            }
        }
    if (!toast.isEmpty()) {
        if (names.isEmpty()) show_toast(toast);
        else show_link_toast(toast, names);
    }
}

void HostApp::update_gen3_links() {
    if (m_autolink_gen3.first) {
        const Handheld* a = handheld_by_serial(m_autolink_gen3.first);
        if (!a || !a->live()) {
            m_autolink_gen3 = {0, {}};
            PV_LOG("--link: the first game is no longer running");
        } else if (a->session->phase() == app::SessionPhase::Running && cable_side(*a).cable_possible && m_modal == Modal::None) {
            const auto pair = std::exchange(m_autolink_gen3, {0, {}});
            for (int i = 0; i < (int)m_hh.size(); i++)
                if (m_hh[i]->serial == pair.first) set_focus(i);
            if (const int game = held_game_now(pair.second, "--link"); game >= 0) start_connected(game);
        }
    }
    // Partners that could not start again on mGBA when their link ended: again, until they do.
    const bool closing = m_closing || m_modal == Modal::ConfirmClose;
    for (size_t i = 0; i < m_link_returns.size();) {
        Handheld* h = handheld_by_serial(m_link_returns[i]);
        const bool turning_off = h && h->session && h->session->turn_off_requested();
        if (!h || h->restart != Handheld::Restart::None || !app::partner_returns(h->live(), h->link_core, turning_off, closing) ||
            restart_handheld(*h, Handheld::Restart::FromLink)) {
            m_link_returns.erase(m_link_returns.begin() + (std::ptrdiff_t)i);
            continue;
        }
        i++;
    }
    for (size_t i = 0; i < m_links.size();) {
        Gen3Link& l = m_links[i];
        const uint64 id = l.id;
        Handheld* host = handheld_by_serial(l.host);
        Handheld* client = handheld_by_serial(l.client);
        // Gone: turned off by the player, ended, or failed to start again.
        auto gone = [](const Handheld* h) {
            if (!h || h->off_t >= 0 || !h->session) return true;
            if (h->restart != Handheld::Restart::None) return h->off_wanted;
            return h->session->finished() || h->session->turn_off_requested();
        };
        auto view = [&](const Handheld* h) {
            app::LinkSideView v;
            v.gone = gone(h);
            if (v.gone) return v;
            v.on_link = h->restart == Handheld::Restart::None && h->link_core && h->session->phase() == app::SessionPhase::Running;
            // Started again, but not on gpSP after all (the host was gone when it started).
            v.missed = h->restart == Handheld::Restart::None && !h->restarting && !h->link_core;
            v.state = h->link_core ? h->session->netplay_state() : app::NetplayState::Waiting;
            return v;
        };
        const app::LinkSideView hv = view(host), cv = view(client);
        // The mark goes on once a game runs on gpSP: it booted there, nothing of it is stored yet.
        for (int side = 0; side < 2; side++) {
            const app::LinkSideView& v = side ? cv : hv;
            Handheld* h = side ? client : host;
            bool& marked = side ? l.client_marked : l.host_marked;
            if (!v.on_link || marked) continue;
            std::string err;
            if (!m_library->mark_linked(h->session->save_id(), &err)) {
                PV_LOG("link %llu: %s's save could not be marked as linked (%s)", (unsigned long long)id,
                       h->session->instance_id().c_str(), err.c_str());
                end_gen3_link(id, "a save could not be marked as linked", tr(Str::Gen3LinkFailed));
                goto next_link;
            }
            marked = true;
        }
        {
            const bool client_started = client && client->session && client->restart == Handheld::Restart::None && client->link_core;
            if (l.host_run_t < 0 && app::link_wait_starts(hv.on_link, client_started, l.cart_hosted)) l.host_run_t = Scene::Time();
        }
        {
            app::LinkView lv;
            lv.joined = l.joined;
            lv.talking = l.talking;
            lv.since_yes = l.t >= 0 ? Scene::Time() - l.t : 0;
            lv.since_host_run = l.host_run_t >= 0 ? Scene::Time() - l.host_run_t : -1;
            switch (app::gen3_link_step(lv, hv, cv)) {
            case app::LinkStep::Keep: break;
            case app::LinkStep::Join: {
                l.joined = true;
                PV_LOG("link %llu: both games run on gpsp; the cable plugs in (%.1f s after the yes)", (unsigned long long)id,
                       Scene::Time() - l.t);
                DrawnCable c;
                c.id = id;
                c.a = l.host;
                c.b = l.client;
                c.names = tr(Str::CablePair).replaced(U"{0}", handheld_name(l.host)).replaced(U"{1}", handheld_name(l.client));
                m_cables.push_back(std::move(c));
                PV_LOG("link cable %llu plugged in (connecting)", (unsigned long long)id);
                break;
            }
            case app::LinkStep::Talk: l.talking = true; break;
            case app::LinkStep::PartnerLeft: {
                const Handheld* left = hv.gone ? host : client;
                const Handheld* other = left == host ? client : host;
                const bool other_on = other && !(left == host ? cv.gone : hv.gone);
                const String toast = other_on && left
                                         ? format_str(tr(Str::Gen3PartnerLeft), {handheld_name(left->serial), handheld_name(other->serial)})
                                         : String();
                end_gen3_link(id, "a linked game turned off or ended", toast);
                continue;
            }
            case app::LinkStep::Failed:
                end_gen3_link(id, hv.missed || cv.missed ? "a game started again without the link"
                                  : hv.gone || cv.gone   ? "a game did not start again for the link"
                                                         : "the games did not link",
                              tr(Str::Gen3LinkFailed));
                continue;
            case app::LinkStep::Lost: end_gen3_link(id, "RetroArch says the other game left", tr(Str::Gen3LinkLost)); continue;
            }
        }
        i++;
        continue;
    next_link:;
    }
}

// Plugging a cable between two Game Boy Advance games: both restart, achievements off, save first.
// A cart started connected: its partner restarts, the cart starts linked.
void HostApp::draw_gen3_link_modal(double scale) {
    const bool cart = m_link_ask.start_game.held();
    const int cart_game = app::find_game(m_games, m_link_ask.start_game); // -1: it left the shelf (told at the answer)
    for (uint64 s : {m_link_ask.host, m_link_ask.client}) {
        if (s == 0 && cart) continue; // the cart, not started yet
        if (const Handheld* h = handheld_by_serial(s); !h || !h->live() || h->session->turn_off_requested()) {
            PV_LOG("link dialog closed: a game it names is no longer running");
            m_modal = Modal::None;
            return;
        }
    }
    if (cart && cart_game >= 0 && handheld_of_game(cart_game) >= 0) {
        PV_LOG("link dialog closed: the cart it would start is running already");
        m_modal = Modal::None;
        return;
    }
    const Theme& t = T();
    const double W = page_w(), H = page_h();
    std::vector<DialogLine> lines;
    lines.push_back({cart ? format_str(tr(Str::Gen3StartLead), {handheld_name(m_link_ask.client), cart_name(cart_game)})
                          : format_str(tr(Str::Gen3LinkLead), {handheld_name(m_link_ask.host), handheld_name(m_link_ask.client)}),
                     26, t.ink, 0});
    lines.push_back({tr(Str::Gen3LinkNoCount), 22, t.ink, 14});
    lines.push_back({tr(Str::RestartLose), 22, t.ink_muted, 10});
    for (const String& w : m_link_warn) lines.push_back({w, 21, t.danger, 12});
    const RectF card = dialog_card(960, lines, W, H);
    log_dialog_lines("link", lines, card);
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const RectF body = card_with_header(card, tr(Str::RelinkKicker), tr(cart ? Str::Gen3StartTitle : Str::Gen3LinkTitle), t.accent);
    draw_dialog_lines(lines, body.x + px(40), body.y + px(26), body.w - px(80), card.y + card.h - px(28 + 68 + 32));

    using A = app::nav::FooterAnswer;
    const A answer = dialog_footer(card, {tr(Str::Cancel), tr(Str::Gen3LinkGo), ButtonKind::DangerFilled, 160, 0, 0, take_restart_answer()});
    if (answer == A::Cancel) {
        PV_LOG("link dialog answered: Cancel");
        m_modal = Modal::None;
        return;
    }
    if (answer != A::Confirm) return;
    m_modal = Modal::None;
    PV_LOG("link dialog answered: Restart and link");
    if (cart) return confirm_gen3_start();
    Gen3Link l = m_link_ask;
    // Checked again now: both can still link (nothing restarts otherwise).
    for (uint64 s : {l.host, l.client}) {
        const Handheld* h = handheld_by_serial(s);
        const app::CableSide c = h ? cable_side(*h) : app::CableSide{};
        if (!h || !app::can_take_cable(c)) {
            PV_LOG("link: nothing restarts, a game can no longer link");
            show_toast(tr(Str::CableFailed));
            g_ui.play(Sfx::Error);
            return;
        }
    }
    if (restart_pending()) {
        PV_LOG("link: nothing restarts, another restart is under way");
        show_toast(tr(Str::RelinkBusy));
        g_ui.play(Sfx::Error);
        return;
    }
    l.id = m_next_link_id++;
    l.t = Scene::Time();
    m_links.push_back(l);
    int restarted = 0;
    for (uint64 s : {l.host, l.client})
        if (Handheld* h = handheld_by_serial(s); h && restart_handheld(*h, Handheld::Restart::ToLink)) restarted++;
    if (restarted < 2) { // one could not turn off now: no link, the other comes back on mGBA at once
        PV_LOG("link: only %d of the two games could turn off to start again", restarted);
        end_gen3_link(l.id, "a game could not turn off to start again", tr(Str::Gen3LinkFailed));
    }
}

// Unplugging a link: both games restart on mGBA without it (Keep linked focused).
void HostApp::draw_gen3_unplug_modal(double scale) {
    const auto it = std::find_if(m_links.begin(), m_links.end(), [&](const Gen3Link& l) { return l.id == m_unplug_ask; });
    if (it == m_links.end() || !it->joined) {
        PV_LOG("unplug dialog closed: the link is gone");
        m_modal = Modal::None;
        return;
    }
    const uint64 host = it->host, client = it->client;
    const Theme& t = T();
    const double W = page_w(), H = page_h();
    const std::vector<DialogLine> lines{
        {format_str(tr(Str::Gen3UnplugLead), {handheld_name(host), handheld_name(client)}), 26, t.ink, 0},
        {tr(Str::RestartLose), 22, t.ink_muted, 14},
    };
    const RectF card = dialog_card(920, lines, W, H);
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const RectF body = card_with_header(card, tr(Str::RelinkKicker), tr(Str::Gen3UnplugTitle), t.accent);
    draw_dialog_lines(lines, body.x + px(40), body.y + px(26), body.w - px(80), card.y + card.h - px(28 + 68 + 32));

    using A = app::nav::FooterAnswer;
    const A answer = dialog_footer(card, {tr(Str::Gen3KeepLinked), tr(Str::Gen3UnplugGo), ButtonKind::DangerFilled, 160, 160, 0, take_restart_answer()});
    if (answer == A::Cancel) {
        PV_LOG("unplug dialog answered: Keep linked");
        m_modal = Modal::None;
        return;
    }
    if (answer != A::Confirm) return;
    m_modal = Modal::None;
    PV_LOG("unplug dialog answered: Unplug and restart");
    end_gen3_link(m_unplug_ask, "unplugged", tr(Str::CableUnplugged));
}

// On a linked game's shell, beside the power LED's row: achievements are off while it is linked.
void HostApp::draw_gen3_badge(const Handheld& h, Vec2 right_top, double hs) {
    // A status pill (off grey, a crossed star): achievements are off while it is linked.
    const String label = tr(Str::Gen3AchievementsOff);
    const double fs = 17 * hs / g_ui.u;
    const double ph = std::max(36 * hs, line_height(fs) + 8 * hs);
    const RectF badge = status_pill(Vec2{right_top.x, right_top.y + ph / 2}, true, Tone::Off, PillIcon::StarCrossed, label, ph, fs);
    if (!h.badge_logged && h.session && h.settled) {
        h.badge_logged = true;
        PV_LOG("%s: achievements-off badge at %.0f,%.0f,%.0fx%.0f", h.session->instance_id().c_str(), badge.x, badge.y, badge.w, badge.h);
    }
}

} // namespace pv::ui

namespace pv::ui {

// The game and save running in a handheld (empty when none).
std::pair<std::string, std::string> HostApp::running_save(uint64 serial) const {
    const Handheld* h = nullptr;
    for (const auto& o : m_hh)
        if (o->serial == serial) h = o.get();
    if (!h || !h->session || h->game < 0 || h->game >= (int)m_games.size()) return {};
    return {m_games[h->game].game.id, h->session->save_id()};
}

// The owned count of a Gen 3 save: the running game's working copy first (it holds what the game
// saved since it started), else the library's copy; 0 for a save with no file yet (a new game, as a
// cart never played that starts connected); -1 when a file is there but does not read.
int HostApp::gen3_owned(const std::string& save) const {
    if (save.empty() || !m_library) return -1;
    std::vector<std::filesystem::path> files;
    for (const auto& h : m_hh)
        if (h->session && h->session->save_id() == save)
            if (std::filesystem::path w = h->session->working_copy(); !w.empty()) files.push_back(w);
    files.push_back(m_library->canonical_path(save));
    bool any = false;
    for (const std::filesystem::path& f : files) {
        std::error_code ec;
        any = any || (!f.empty() && std::filesystem::exists(f, ec));
        bool ok = false;
        std::vector<uint8_t> bytes = platform::read_bytes(f, &ok), flash, footer;
        if (!ok || !app::gen3::split(bytes, &flash, &footer)) continue;
        if (const int n = app::gen3::owned_count(flash); n >= 0) return n;
    }
    return any ? -1 : 0;
}

bool HostApp::catch_signed_in() const {
    const auto a = session_account();
    return a && a->achievements(); // the checks' inert account is not a player
}

std::vector<String> HostApp::catch_warnings(const std::vector<std::pair<std::string, std::string>>& games) const {
    std::vector<String> lines;
    const bool signed_in = catch_signed_in();
    if (!signed_in) return lines;
    for (const auto& [game, save] : games) {
        if (game.empty() || save.empty()) continue;
        // Its plan on the cable it takes (the Game Boy cable, or the Game Boy Advance link) says what
        // to tell; a game not on the shelf is told by its id.
        const int index = game_index(game);
        app::CatalogGame def;
        def.id = game;
        if (index >= 0) def = m_games[index].game;
        app::LaunchSave facts;
        facts.owned = app::collection::catch_target(game) > 0 ? gen3_owned(save) : -1;
        app::LaunchRequest request;
        request.mode = app::link_mode(def.cable);
        const app::LaunchWarning w = app::plan_launch(def, request, launch_settings(), facts).warning;
        const String name = index >= 0 ? Unicode::FromUTF8(app::cart_label(def.title).name) : Unicode::FromUTF8(game);
        if (const std::vector<int> first = app::first_catch_species(game); !first.empty()) {
            const app::gen1::OwnedSet owned = owned_species(save);
            std::vector<std::string> lacks;
            for (int n : first)
                if (!owned[(size_t)n - 1]) lacks.push_back(app::dex::species_name(n));
            if (!lacks.empty())
                lines.push_back(format_str(tr(Str::CatchFirst), {name, Unicode::FromUTF8(app::join_names(lacks, tr(Str::NamesComma).toUTF8(), tr(Str::NamesAnd).toUTF8()))}));
        }
        if (w != app::LaunchWarning::CatchTradeBlocks && w != app::LaunchWarning::CatchNotCounted) continue;
        lines.push_back(format_str(tr(w != app::LaunchWarning::CatchTradeBlocks ? Str::CatchNotCounted : app::trade_locks_achievements(game) ? Str::CatchTradeLocks : Str::CatchTradeBlocks), {name}));
    }
    return lines;
}

app::gen1::OwnedSet HostApp::owned_species(const std::string& save) const {
    if (save.empty() || !m_library) return {};
    std::vector<std::filesystem::path> files;
    for (const auto& h : m_hh)
        if (h->session && h->session->save_id() == save)
            if (std::filesystem::path w = h->session->working_copy(); !w.empty()) files.push_back(w);
    files.push_back(m_library->canonical_path(save));
    for (const std::filesystem::path& f : files)
        if (const app::SaveSummary s = app::summarize_file(f); s.valid) return s.info.owned;
    return {};
}

bool HostApp::ask_catch_warning(uint64 a, uint64 b, int start_index) {
    if (std::exchange(m_catch_pass, false)) return false;
    if (!catch_signed_in()) return false;
    std::vector<app::CatchGame> games;
    for (uint64 s : {a, b})
        if (s) {
            const auto [game, save] = running_save(s);
            games.push_back({game, save});
        }
    if (start_index >= 0 && start_index < (int)m_games.size() && m_library) {
        const std::string id = m_games[start_index].game.id;
        games.push_back({id, m_library->cartridge_save(id)});
    }
    const std::vector<std::string> told(m_catch_told.begin(), m_catch_told.end());
    std::vector<std::pair<std::string, std::string>> ask;
    for (const app::CatchGame& g : app::catch_questions(games, told)) ask.push_back({g.game, g.save});
    CatchAsk q;
    q.a = a;
    q.b = b;
    q.start = app::hold_game(m_games, start_index);
    q.partner = q.start.held() ? a : 0;
    q.lines = catch_warnings(ask);
    if (q.lines.empty()) return false;
    if (m_modal != Modal::None) { // never over another dialog: the link waits for the player to ask again
        PV_LOG("catch warning not opened: another dialog is open");
        show_toast(tr(Str::RelinkBusy));
        g_ui.play(Sfx::Error);
        return true;
    }
    for (const auto& g : ask) q.saves.push_back(g.second);
    m_catch_ask = std::move(q);
    close_handheld_menu();
    m_cable_menu = 0;
    m_cart_menu = -1;
    m_modal = Modal::CatchWarn;
    m_modal_t = 0;
    m_modal_focus = app::nav::footer_first_focus(true); // Cancel: the action restarts or ends something
    g_ui.play(Sfx::Prompt);
    PV_LOG("catch warning: %zu line(s) before the cable (Cancel focused)", m_catch_ask.lines.size());
    return true;
}

void HostApp::clear_box_warning() {
    m_box_start.clear();
    m_box_carts.clear();
    m_box_lines.clear();
}

bool HostApp::ask_box_warning(int game, const std::vector<app::PakCart>& carts) {
    if (game < 0 || game >= (int)m_games.size() || carts.empty() || !m_library) return false;
    if (!app::collection::current().has(app::collection::Feature::BoxNotes)) return false; // no save is read for it
    // Signed in only (launch_settings): never in muted runs, the checks' account is inert.
    const app::PakCart& c = carts[0];
    int national = -1;
    {
        bool ok = false;
        std::vector<uint8_t> bytes = platform::read_bytes(m_library->canonical_path(c.save_id), &ok), flash, footer;
        if (ok && app::gen3::split(bytes, &flash, &footer)) national = app::gen3::national_dex(flash);
    }
    app::LaunchRequest request;
    request.mode = app::LaunchMode::GbaPort;
    request.port_game = c.game_id;
    app::LaunchSave facts;
    facts.national = national;
    if (launch_plan(game, request, facts).warning != app::LaunchWarning::BoxNationalDex) return false;
    String name = Unicode::FromUTF8(c.game_id);
    for (const auto& g : m_games)
        if (g.game.id == c.game_id) name = Unicode::FromUTF8(app::cart_label(g.game.title).name);
    m_box_lines = {format_str(tr(Str::BoxWarnDex), {name}), tr(Str::BoxWarnRewards)};
    m_box_start = app::hold_game(m_games, game);
    m_box_carts = carts;
    m_modal = Modal::BoxWarn;
    m_modal_t = 0;
    m_modal_focus = app::nav::footer_first_focus(true); // Cancel: the action restarts or ends something
    g_ui.play(Sfx::Prompt);
    PV_LOG("Pokémon Box warning: save %s (%s) has no National Pokédex (Cancel focused)", c.save_id.c_str(), c.game_id.c_str());
    return true;
}

void HostApp::draw_catch_warn_modal(double scale) {
    const Theme& t = T();
    const double W = page_w(), H = page_h();
    std::vector<DialogLine> lines;
    const bool box = m_modal == Modal::BoxWarn;
    for (const String& l : box ? m_box_lines : m_catch_ask.lines) lines.push_back({l, 24, t.ink, lines.empty() ? 0.0 : 12.0});
    const RectF card = dialog_card(920, lines, W, H);
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const RectF body = card_with_header(card, tr(box ? Str::BoxWarnKicker : Str::RelinkKicker), tr(box ? Str::BoxWarnTitle : Str::CatchWarnTitle), t.accent);
    draw_dialog_lines(lines, body.x + px(40), body.y + px(26), body.w - px(80), card.y + card.h - px(28 + 68 + 32));

    using A = app::nav::FooterAnswer;
    const A answer = dialog_footer(card, {tr(Str::Cancel), tr(box ? Str::BoxWarnGo : Str::CatchWarnGo)});
    if (answer == A::Cancel) {
        PV_LOG("%s answered: Cancel", box ? "Pokémon Box warning" : "catch warning");
        m_modal = Modal::None;
        clear_box_warning();
        return;
    }
    if (answer != A::Confirm) return;
    m_modal = Modal::None;
    if (box) {
        const app::HeldGame held = std::exchange(m_box_start, {});
        std::vector<app::PakCart> carts = std::exchange(m_box_carts, {});
        clear_box_warning();
        PV_LOG("Pokémon Box warning answered: Put it in anyway");
        const int game = held_game_now(held, "Pokémon Box warning");
        if (game >= 0 && pak_carts_now(&carts, "Pokémon Box warning")) start_session(game, std::move(carts));
        return;
    }
    PV_LOG("catch warning answered: Link anyway");
    for (const std::string& s : m_catch_ask.saves) m_catch_told.insert(s);
    const CatchAsk q = m_catch_ask;
    // Checked again: the games it named still run, and the cart starts beside the same partner.
    auto running = [&](uint64 serial) {
        const Handheld* h = handheld_by_serial(serial);
        return h && h->live() && !h->session->turn_off_requested();
    };
    const uint64 focused = m_focus >= 0 && m_focus < (int)m_hh.size() ? m_hh[m_focus]->serial : 0;
    const bool still = q.start.held() ? (q.partner == focused && (!q.partner || running(q.partner)))
                                      : (running(q.a) && running(q.b));
    if (!still) {
        PV_LOG("catch warning: the games changed meanwhile, nothing is linked");
        show_toast(tr(Str::CableFailed));
        g_ui.play(Sfx::Error);
        return;
    }
    int start = -1;
    if (q.start.held() && (start = held_game_now(q.start, "catch warning")) < 0) return;
    m_catch_pass = true;
    if (start >= 0) start_connected(start);
    else connect_cable(q.a, q.b);
    m_catch_pass = false;
}

// ---------------------------------------------------------------------------
// a GameCube game with a Game Boy Advance in port 2
// ---------------------------------------------------------------------------

void HostApp::start_gamecube_from_picker(int game, std::vector<app::PakCart> carts) {
    for (app::PakCart& c : carts) c.port = app::dolphin::kGbaPort; // Colosseum, XD and Box trade through port 2 only
    if (ask_center_reminder(game, carts)) return;
    if (ask_box_warning(game, carts)) return;
    start_session(game, std::move(carts));
}

void HostApp::clear_center_reminder() {
    m_center_start.clear();
    m_center_carts.clear();
    m_center_dont = false;
}

bool HostApp::ask_center_reminder(int game, const std::vector<app::PakCart>& carts) {
    if (game < 0 || game >= (int)m_games.size()) return false;
    if (!app::dolphin::center_reminder(m_games[game].game, !carts.empty(), m_cfg.center_reminder_off)) return false;
    if (m_modal != Modal::None) return false;
    m_center_start = app::hold_game(m_games, game);
    m_center_carts = carts;
    m_center_dont = false;
    m_modal = Modal::CenterNote;
    m_modal_t = 0;
    m_modal_focus = app::nav::footer_first_focus(false, 1); // Start: it only reminds, nothing is lost
    g_ui.play(Sfx::Prompt);
    PV_LOG("Pokémon Center reminder shown before %s with %s in port 2 (Start focused)", m_games[game].game.id.c_str(),
           carts[0].game_id.c_str());
    return true;
}

void HostApp::draw_center_reminder(double scale) {
    const Theme& t = T();
    const double W = page_w(), H = page_h();
    if (!m_center_start.held() || m_center_carts.empty()) {
        m_modal = Modal::None;
        return;
    }
    // By id: the ROMs folder may be read again while it is open (a game that left: told at the answer).
    String gc = Unicode::FromUTF8(m_center_start.id);
    for (const app::CatalogGame& g : m_catalog)
        if (g.id == m_center_start.id) gc = Unicode::FromUTF8(app::cart_label(g.title).name);
    String gba = Unicode::FromUTF8(m_center_carts[0].game_id);
    for (const auto& g : m_games)
        if (g.game.id == m_center_carts[0].game_id) gba = Unicode::FromUTF8(app::cart_label(g.game.title).name);
    std::vector<DialogLine> lines{{format_str(tr(Str::CenterLead), {gc, gba}), 26, t.ink, 0.0},
                                  {format_str(tr(Str::CenterRestart), {gc}), 22, t.ink_muted, 14.0}};
    RectF card = dialog_card(920, lines, W, H);
    card.h += px(64); // the "Don't show again" row
    card.y = std::max(px(16), H / 2 - card.h / 2);
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const RectF body = card_with_header(card, tr(Str::CenterKicker), tr(Str::CenterTitle), game_color(m_center_start.id));
    const double by = card.y + card.h - px(32 + 68);
    draw_dialog_lines(lines, body.x + px(40), body.y + px(26), body.w - px(80), by - px(64 + 12));

    // Focus: 0 "Don't show again", 1 Cancel, 2 Start. Nothing is lost: it opens on Start.
    using A = app::nav::FooterAnswer;
    const A answer = dialog_footer(card, {tr(Str::Cancel), tr(Str::CenterGo), ButtonKind::Primary, 160, 160, 1});
    const RectF sw{card.x + px(40), by + px(68) / 2 - px(18), px(64), px(36)};
    bool toggle = toggle_switch(sw, m_center_dont, m_modal_focus == 0) || answer == A::Extra;
    text_left_center(tr(Str::CenterDontShow), 22, Vec2{sw.x + sw.w + px(14), sw.center().y}, t.ink);
    if (toggle) {
        m_center_dont = !m_center_dont;
        m_modal_focus = 0;
        g_ui.play(Sfx::Tick);
    }
    if (answer == A::Cancel) {
        PV_LOG("Pokémon Center reminder answered: Cancel");
        m_modal = Modal::None;
        clear_center_reminder();
        return;
    }
    if (answer != A::Confirm) return;
    m_modal = Modal::None;
    if (m_center_dont) {
        m_cfg.center_reminder_off = true;
        save_config();
    }
    PV_LOG("Pokémon Center reminder answered: Start%s", m_center_dont ? " (don't show again: stored)" : "");
    const app::HeldGame held = std::exchange(m_center_start, {});
    std::vector<app::PakCart> carts = std::exchange(m_center_carts, {});
    clear_center_reminder();
    const int game = held_game_now(held, "Pokémon Center reminder");
    if (game < 0) return;
    if (!pak_carts_now(&carts, "Pokémon Center reminder")) return;
    if (ask_box_warning(game, carts)) return;
    start_session(game, std::move(carts));
}

// The cartridges a dialog before a start held, each found again among the games now (the ROMs
// folder may have been read again): false, told, when one of their games left the shelf.
bool HostApp::pak_carts_now(std::vector<app::PakCart>* carts, const char* what) {
    if (app::pak::carts_still_there(m_games, carts)) return true;
    for (const app::PakCart& c : *carts)
        if (game_index(c.game_id) < 0) {
            held_game_now(app::HeldGame{c.game_id}, what);
            break;
        }
    return false;
}

void HostApp::ask_gba_restart(Handheld& h) {
    close_handheld_menu();
    if (!gba_restart_offered(h)) return;
    if (m_modal != Modal::None) {
        PV_LOG("Game Boy Advance restart dialog not opened: another dialog is open");
        show_toast(tr(Str::RelinkBusy));
        g_ui.play(Sfx::Error);
        return;
    }
    m_gba_restart_ask = h.serial;
    m_modal = Modal::GbaRestart;
    m_modal_t = 0;
    m_modal_focus = app::nav::footer_first_focus(true); // Cancel: the restart loses anything not saved
    g_ui.play(Sfx::Prompt);
    PV_LOG("%s: Game Boy Advance restart dialog (Cancel focused)", h.session->instance_id().c_str());
}

// Restarting a GameCube game's Game Boy Advance: back at its last save (Cancel focused).
void HostApp::draw_gba_restart_modal(double scale) {
    Handheld* h = handheld_by_serial(m_gba_restart_ask);
    if (!app::gba_restart_ask_stands(h && h->live() && h->game >= 0, h && h->session && h->session->turn_off_requested(),
                                     h && h->session && !h->session->paks().empty())) {
        PV_LOG("Game Boy Advance restart dialog closed: its game or its Game Boy Advance is gone");
        m_modal = Modal::None;
        return;
    }
    const Theme& t = T();
    const double W = page_w(), H = page_h();
    const String game = Unicode::FromUTF8(app::cart_label(m_games[h->game].game.title).name);
    const std::vector<DialogLine> lines{{format_str(tr(Str::GbaRestartLead), {game}), 26, t.ink, 0},
                                        {tr(Str::RestartLose), 22, t.ink_muted, 12}};
    const RectF card = dialog_card(920, lines, W, H);
    log_dialog_lines("Game Boy Advance restart", lines, card);
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const RectF body = card_with_header(card, tr(Str::GbaPortKicker).replaced(U"{}", Unicode::FromUTF8(m_games[h->game].game.title)), tr(Str::GbaRestartTitle),
                                        game_color(m_games[h->game].game.id));
    draw_dialog_lines(lines, body.x + px(40), body.y + px(26), body.w - px(80), card.y + card.h - px(28 + 68 + 32));

    using A = app::nav::FooterAnswer;
    const A answer = dialog_footer(card, {tr(Str::Cancel), tr(Str::SgbOfferGo), ButtonKind::DangerFilled, 160, 0, 0, take_restart_answer()});
    if (answer == A::Cancel) {
        PV_LOG("Game Boy Advance restart dialog answered: Cancel");
        m_modal = Modal::None;
        return;
    }
    if (answer != A::Confirm) return;
    m_modal = Modal::None;
    PV_LOG("Game Boy Advance restart dialog answered: Restart");
    m_gba_restart_due = h->serial; // once its window is back from under the dialog (poll_gba_restart)
    m_gba_restart_since = g_ui.clock;
    m_gba_restart_shown = -1;
    m_gba_restart_was_shown = false;
}

void HostApp::poll_gba_restart() {
    if (m_gba_reset_told) {
        const Handheld* t = handheld_by_serial(m_gba_reset_told);
        if (!t || !t->session) {
            m_gba_reset_told = 0;
        } else {
            const app::GbaResetNote note = app::gba_reset_note(m_gba_reset_sent, t->session->gba_resets_sent(), m_gba_reset_failed,
                                                               t->session->gba_resets_failed(), g_ui.clock - m_gba_reset_at);
            if (note != app::GbaResetNote::Wait) {
                m_gba_reset_told = 0;
                const bool done = note == app::GbaResetNote::Restarted;
                show_toast(tr(done ? Str::GbaRestarted : Str::GbaRestartFailed));
                g_ui.play(done ? Sfx::Tick : Sfx::Error);
                if (!done) PV_LOG("%s: Game Boy Advance restart failed: told", t->session->instance_id().c_str());
            }
        }
    }
    if (!m_gba_restart_due) return;
    Handheld* h = handheld_by_serial(m_gba_restart_due);
    const bool on_stage = h && h->live() && h->session;
    if (!(on_stage && h->session->gba_window_shown() && m_modal == Modal::None)) {
        m_gba_restart_shown = -1;
    } else if (m_gba_restart_shown < 0) {
        // Back from under the dialog: the keys go to it now (focus_game_or_host gives it the
        // foreground while the app is in front), as the reset leaves it in front anyway.
        m_gba_restart_shown = g_ui.clock;
        m_gba_restart_was_shown = true;
        h->keys_on_gba = true;
        m_pending_game_focus = h->serial;
    }
    app::GbaRestartWait w;
    w.game_on_stage = on_stage;
    w.turning_off = on_stage && h->session->turn_off_requested();
    w.dialog_open = m_modal != Modal::None;
    w.shown_s = m_gba_restart_shown < 0 ? -1.0 : g_ui.clock - m_gba_restart_shown;
    w.was_shown = m_gba_restart_was_shown;
    w.ours_in_front = on_stage && app_or_game_in_front(*h);
    w.waited_s = g_ui.clock - m_gba_restart_since;
    switch (app::gba_restart_step(w)) {
    case app::GbaRestartStep::Wait: return;
    case app::GbaRestartStep::Restart: restart_gba(*h); break;
    case app::GbaRestartStep::Drop:
        PV_LOG("Game Boy Advance not restarted: %s", !on_stage || w.turning_off ? "its game left or turns off"
                                                     : w.dialog_open                ? "another dialog opened"
                                                     : w.was_shown && w.shown_s < 0 ? "its window went again"
                                                     : !w.ours_in_front && w.shown_s >= 0 ? "another program stayed in front"
                                                                                          : "its window did not come back");
        if (on_stage && !w.turning_off) {
            show_toast(tr(Str::GbaRestartFailed));
            g_ui.play(Sfx::Error);
        }
        break;
    }
    m_gba_restart_due = 0;
}

void HostApp::restart_gba(Handheld& h) {
    close_handheld_menu();
    if (!h.session || !h.session->gba_window_shown()) return;
    h.keys_on_gba = true; // the reset leaves its window in front
    // Told once its reset key went or could not go (poll_gba_restart).
    m_gba_reset_told = h.serial;
    m_gba_reset_sent = h.session->gba_resets_sent();
    m_gba_reset_failed = h.session->gba_resets_failed();
    m_gba_reset_at = g_ui.clock;
    h.session->reset_gba();
    PV_LOG("%s: Restart the Game Boy Advance", h.session->instance_id().c_str());
}

} // namespace pv::ui
