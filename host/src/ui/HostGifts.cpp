// Event gifts: a Pokémon that was given out at one of Nintendo's events, traded to a running Game
// Boy game by a box at the other end of the link cable (app/EventBox). The game's menu offers
// it; the dialog's wheel (app/GiftWheel) picks the gift, one spin a day for all games together, says
// what the trade costs and downloads it; the box
// then stands beside its game with the Pokémon's picture and a light that blinks with the bytes
// that cross. A gift is marked on its save once the save with it is stored: one of each per save.
//
// FireRed and LeafGreen get theirs from an event cartridge in the player's ROMs folder
// (app/DistributionCart), by the game's own Mystery Gift: the game starts again on the link core,
// the cartridge stands beside it as the box does, and the gift counts once the stored save has its card.
#include <algorithm>
#include <optional>
#include <random>
#include <utility>

#include "../app/Gen3Save.hpp"
#include "../app/Gen45Save.hpp"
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
    if (gifts_here(m_games[h.game].game.id).empty()) return false;
    if (m_games[h.game].game.ds()) // over Wi-Fi: no cable, but no gift under way either
        return h.live() && h.restart == Handheld::Restart::None && !h.session->turn_off_requested() && !wifi_box(h.serial);
    return app::can_take_cable(cable_side(h));
}

std::optional<app::RomSource> HostApp::event_cart(const std::string& sha1) const {
    if (m_rv.folder.empty() || m_rv.missing) return std::nullopt;
    for (const app::NotGame& n : m_not_games)
        if (n.rom_sha1 == sha1)
            for (const app::RomEntry& e : m_rv.files)
                if (e.not_game == "event" && e.not_game_label == n.label)
                    return app::RomSource{platform::path_from_utf8(m_rv.folder) / platform::path_from_utf8(e.path), e.inner, sha1};
    return std::nullopt;
}

std::vector<ev::EventGift> HostApp::gifts_here(const std::string& game_id) const {
    std::vector<ev::EventGift> out = ev::gifts_for(m_gifts, game_id);
    std::erase_if(out, [&](const ev::EventGift& g) { return !g.cart.empty() && !event_cart(g.cart); });
    return out;
}

app::gen3::MysteryGift HostApp::stored_mystery_gift(const std::string& save_id) const {
    std::vector<uint8_t> flash, footer;
    bool ok = false;
    const std::vector<uint8_t> bytes = platform::read_bytes(m_library->canonical_path(save_id), &ok);
    if (!ok || !app::gen3::split(bytes, &flash, &footer)) return {};
    return app::gen3::mystery_gift(flash);
}

std::filesystem::path HostApp::gift_file(const ev::EventGift& gift) const {
    return m_paths.root / "event-gifts" / platform::path_from_utf8(gift.id + (gift.wifi() ? (gift.size == app::wfc::kGen4CardSize ? ".wc4" : ".wc5full") : second_generation(gift) ? ".pk2" : ".pk1"));
}

void HostApp::open_event_gifts(const Handheld& h, const char* how) {
    const std::string who = h.session ? h.session->instance_id() : "?";
    if (!gifts_offered(h)) {
        PV_LOG("event gifts (%s): not offered for %s", how, who.c_str());
        g_ui.play(Sfx::Error);
        return;
    }
    if (m_modal != Modal::None) return;
    mark_cart_gifts(h);
    GiftAsk q;
    q.game = h.serial;
    q.rows = gifts_here(m_games[h.game].game.id);
    const std::string save = h.session->save_id();
    if (!q.rows.front().cart.empty()) {
        const app::gen3::MysteryGift m = stored_mystery_gift(save);
        q.locked = m.there && !m.unlocked;
    } else if (q.rows.front().wifi()) {
        const std::vector<uint8_t> bytes = platform::read_bytes(m_library->canonical_path(save));
        q.locked = !app::gen45::mystery_gift_open(bytes, app::gen45::read(bytes, nullptr));
    }
    q.last = app::wheel::load(wheel_file());
    const app::gen1::OwnedSet owned = owned_species(save);
    for (const ev::EventGift& g : q.rows)
        q.risky.push_back(ev::lock_for(g, m_games[h.game].game.id) && !owned[(size_t)g.species - 1]);
    const app::wheel::State prize = wheel_prize();
    std::vector<int> lacks;
    for (int i = 0; i < (int)q.rows.size(); i++) {
        const std::string& id = q.rows[(size_t)i].id;
        if (!m_library->has_gift(save, id)) lacks.push_back(i);
        if (prize.save == save && prize.gift == id) q.row = i;
    }
    if (!prize.gift.empty() && prize.save != save) {
        for (const ev::EventGift& g : m_gifts)
            if (g.id == prize.gift) q.elsewhere = g.name;
        for (const app::InstalledGame& g : m_games)
            if (const auto r = m_library->record(prize.save); r && g.game.id == r->game_id) q.elsewhere_game = g.game.title;
    }
    // The save has them all: the wheel stands there with every one.
    const int shown = lacks.empty() ? (int)q.rows.size() : (int)lacks.size(), parts = app::wheel::segments(shown);
    for (int i = 0; i < parts; i++) {
        q.parts.push_back(lacks.empty() ? i % shown : lacks[(size_t)(i % shown)]);
        if (q.row == q.parts.back()) q.turn = app::wheel::rest_turn(i, parts);
    }
    m_gift_ask = std::move(q);
    close_handheld_menu();
    m_cable_menu = 0;
    m_cart_menu = -1;
    m_modal = Modal::EventGift;
    m_modal_t = 0;
    m_modal_focus = (int)m_gift_ask.rows.size(); // Cancel: a spin or a cable is a deliberate step
    g_ui.play(Sfx::Prompt);
    PV_LOG("event gifts (%s): the wheel for %s, %zu of %zu left, %s", how, who.c_str(), lacks.size(), m_gift_ask.rows.size(),
           m_gift_ask.row >= 0 ? ("the prize waits: " + m_gift_ask.rows[(size_t)m_gift_ask.row].id).c_str()
           : !m_gift_ask.elsewhere.empty() ? "a prize waits in another save"
           : lacks.empty() ? "none to win"
           : app::wheel::new_day(m_gift_ask.last, platform::timestamp_human().substr(0, 10)) ? "ready to spin" : "spun today");
}

app::wheel::State HostApp::wheel_prize() const {
    const app::wheel::State s = app::wheel::load(wheel_file());
    if (s.gift.empty() || !m_library) return {};
    const std::optional<app::SaveRecord> r = m_library->record(s.save);
    if (!r || r->deleted || m_library->has_gift(s.save, s.gift)) return {};
    // A game or an event cartridge that is gone holds no spin back.
    if (std::none_of(m_games.begin(), m_games.end(), [&](const app::InstalledGame& g) { return g.game.id == r->game_id; })) return {};
    for (const ev::EventGift& g : gifts_here(r->game_id))
        if (g.id == s.gift) return s;
    return {};
}

// The day's spin: its prize is drawn and written down first, then the wheel turns to it.
void HostApp::spin_wheel() {
    GiftAsk& q = m_gift_ask;
    const Handheld* h = handheld_by_serial(q.game);
    if (!h || !h->session || q.parts.empty()) return;
    std::random_device seed;
    q.stop = std::uniform_int_distribution<int>(0, (int)q.parts.size() - 1)(seed);
    if (const int want = std::exchange(m_gift_test_row, -1); want >= 0) // a check's prize
        for (int i = 0; i < (int)q.parts.size(); i++)
            if (q.parts[(size_t)i] == want) q.stop = i;
    const ev::EventGift& g = q.rows[(size_t)q.parts[(size_t)q.stop]];
    std::string err;
    if (!app::wheel::store(wheel_file(), {platform::timestamp_human().substr(0, 10), g.id, h->session->save_id()}, &err)) {
        PV_LOG("event wheel: not spun, it could not be written down: %s", err.c_str());
        q.error = tr(Str::GiftWheelNotKept);
        g_ui.play(Sfx::Error);
        return;
    }
    PV_LOG("event wheel: spun for save %s, it stops on %s", h->session->save_id().c_str(), g.id.c_str());
    q.error.clear();
    q.from = q.turn;
    q.spin_t = 0;
}

void HostApp::let_prize_go() {
    GiftAsk& q = m_gift_ask;
    app::wheel::State s = app::wheel::load(wheel_file());
    const std::string gift = std::exchange(s.gift, {});
    s.save.clear();
    std::string err;
    if (!app::wheel::store(wheel_file(), s, &err)) {
        PV_LOG("event wheel: %s could not be let go: %s", gift.c_str(), err.c_str());
        q.error = tr(Str::GiftNotKept);
        g_ui.play(Sfx::Error);
        return;
    }
    PV_LOG("event wheel: %s is let go", gift.c_str());
    q.last = s;
    q.row = -1;
    q.error.clear();
    m_modal_focus = (int)q.rows.size();
    g_ui.play(Sfx::PowerOff);
}

// The wheel, each part with its gift's picture upright, under a pointer at its top.
void HostApp::draw_wheel(const Vec2& c, double r) {
    const Theme& t = T();
    const GiftAsk& q = m_gift_ask;
    const int n = (int)q.parts.size();
    const double part = Math::TwoPi / n, first = q.turn * Math::TwoPi;
    Circle{c, r + px(10)}.drawShadow(Vec2{0, px(6)}, px(18), 0, t.shadow).draw(t.band);
    for (int i = 0; i < n; i++) {
        // Two colours in turn; an odd count's last part gets a third.
        const ColorF color = i == n - 1 && n % 2 ? t.surface.lerp(t.warning, 0.4) : i % 2 ? t.surface : t.surface.lerp(t.accent, 0.3);
        Circle{c, r}.drawPie(first + (i - 0.5) * part, part, color);
    }
    // Many parts: the pictures stand in two rows.
    const bool rows = n > 16;
    const double size = std::min(px(84), Math::TwoPi * r * 0.8 / n * (rows ? 1.7 : 1.0));
    for (int i = 0; i < n; i++) {
        const Vec2 at = c + Circular{r - size * (rows && i % 2 ? 1.45 : 0.62), first + i * part};
        draw_species_picture(q.rows[(size_t)q.parts[(size_t)i]].species, RectF{Arg::center = at, size * 0.92});
    }
    if (q.row >= 0 && q.spin_t < 0) { // the prize, large in the middle
        const Circle face{c, r * 0.46};
        face.drawShadow(Vec2{0, px(4)}, px(16), 0, t.shadow).draw(t.surface).drawFrame(px(6), 0, t.accent);
        draw_species_picture(q.rows[(size_t)q.row].species, RectF{Arg::center = c, r * 0.62});
    } else {
        Circle{c, px(44)}.draw(t.band);
        Circle{c, px(36)}.drawPie(-Math::HalfPi, Math::Pi, t.accent).drawPie(Math::HalfPi, Math::Pi, t.surface);
        RectF{Arg::center = c, px(72), px(8)}.draw(t.band);
        Circle{c, px(13)}.draw(t.band);
        Circle{c, px(8)}.draw(t.surface);
    }
    const Vec2 tip{c.x, c.y - r + px(16)};
    Triangle{tip, tip + Vec2{-px(20), -px(42)}, tip + Vec2{px(20), -px(42)}}.draw(t.focus).drawFrame(px(3), t.band);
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

    // The spin: a tick for each part that passes, then the prize.
    if (q.spin_t >= 0) {
        const int count = (int)q.parts.size(), was = app::wheel::under_pointer(q.turn, count);
        q.spin_t = g_ui.animations ? q.spin_t + g_ui.dt : app::wheel::kSpinSeconds;
        q.turn = app::wheel::turn_at(q.spin_t, q.from, q.stop, count);
        if (q.spin_t >= app::wheel::kSpinSeconds) {
            q.spin_t = -1;
            q.row = q.parts[(size_t)q.stop];
            m_modal_focus = n;
            g_ui.play(Sfx::Chime);
            PV_LOG("event wheel: stopped on %s", q.rows[(size_t)q.row].id.c_str());
        } else if (app::wheel::under_pointer(q.turn, count) != was) {
            g_ui.play(Sfx::Tick);
        }
    }
    const bool spinning = q.spin_t >= 0, busy = q.fetching || spinning, won = q.row >= 0;
    int have = 0;
    for (int i = 0; i < n; i++) have += had(i);
    const bool wifi = q.rows.front().wifi(), need_keys = wifi && !have_ds_keys();
    const bool can_spin = !won && !spinning && !need_keys && q.elsewhere.empty() && have < n &&
                          app::wheel::new_day(q.last, platform::timestamp_human().substr(0, 10));

    // Where the wheel stands, then what collecting the prize costs and how it is done.
    const bool cart = !q.rows.front().cart.empty();
    const bool locks = won && q.risky[(size_t)q.row], signed_in = catch_signed_in();
    const std::string comma = tr(Str::NamesComma).toUTF8(), and_word = tr(Str::NamesAnd).toUTF8();
    std::vector<DialogLine> lines;
    if (need_keys) {
        lines.push_back({tr(Str::GiftWifiNeeds), 28, t.ink, 0});
        lines.push_back({tr(Str::GiftWifiWhy), 20, t.ink, 10});
        lines.push_back({tr(Str::GiftWifiFiles), 20, t.ink, 10});
    } else if (won) {
        const ev::EventGift& g = q.rows[(size_t)q.row];
        lines.push_back({format_str(tr(Str::GiftWheelWon), {u8(g.name)}), 28, t.ink, 0});
        if (locks) {
            const std::vector<std::string>& titles = ev::lock_for(g, id)->achievements;
            const Str say = titles.empty() ? (signed_in ? Str::GiftLocksSignedIn : Str::GiftLocks) : signed_in ? Str::GiftLocksSomeSignedIn : Str::GiftLocksSome;
            std::vector<std::string> quoted;
            for (const std::string& title : titles) quoted.push_back("\"" + title + "\"");
            lines.push_back({format_str(tr(say), {u8(g.name), titles.empty() ? handheld_name(h->serial) : u8(app::join_names(quoted, comma, and_word))}), 20, t.danger, 8});
        }
        if (wifi) {
            if (q.locked) lines.push_back({tr(Str::GiftWifiLocked), 20, t.danger, 8});
            lines.push_back({format_str(tr(Str::GiftWifiRestart), {handheld_name(h->serial)}), 20, t.ink, 8});
            lines.push_back({tr(g.size == app::wfc::kGen4CardSize ? Str::GiftWifiHow4 : Str::GiftWifiHow), 18, t.ink_muted, 8});
        } else if (cart) {
            if (q.locked) lines.push_back({tr(Str::GiftCartLocked), 20, t.danger, 8});
            lines.push_back({format_str(tr(Str::GiftCartRestart), {handheld_name(h->serial)}), 20, t.ink, 8});
            lines.push_back({tr(Str::GiftCartHow), 18, t.ink_muted, 8});
        } else {
            lines.push_back({tr(Str::GiftWarnLost), 20, t.ink, 8});
            if (h->sgb) lines.push_back({format_str(tr(Str::GiftRestart), {handheld_name(h->serial)}), 20, t.ink, 6});
            if (q.error.isEmpty()) lines.push_back({tr(second_generation(g) ? Str::GiftHowUpstairs : Str::GiftHow), 18, t.ink_muted, 8}); // an error takes its place
        }
    } else {
        const String said = !q.elsewhere.empty() ? format_str(tr(Str::GiftWheelElsewhere), {u8(q.elsewhere), u8(q.elsewhere_game)})
                            : have >= n          ? tr(Str::GiftWheelAll)
                            : can_spin || spinning ? tr(Str::GiftWheelReady)
                                                 : tr(Str::GiftWheelSpent);
        lines.push_back({said, 24, t.ink, 0});
        if (can_spin || spinning) {
            if (q.locked) lines.push_back({tr(cart ? Str::GiftCartLocked : Str::GiftWifiLocked), 20, t.danger, 8});
            else if (!cart && !wifi) lines.push_back({tr(Str::GiftWheelTrade), 20, t.ink_muted, 8});
            std::vector<std::string> some; // the prizes that lock single achievements
            for (int i = 0; i < n; i++) {
                if (had(i) || !q.risky[(size_t)i]) continue;
                const ev::EventGift& g = q.rows[(size_t)i];
                if (!ev::lock_for(g, id)->achievements.empty()) some.push_back(g.name);
                else lines.push_back({format_str(tr(signed_in ? Str::GiftLocksSpinSignedIn : Str::GiftLocksSpin), {u8(g.name), handheld_name(h->serial)}), 20, t.danger, 8});
            }
            if (!some.empty()) lines.push_back({format_str(tr(Str::GiftLocksSpinSome), {u8(app::join_names(some, comma, and_word))}), 18, t.danger, 8});
        }
    }
    if (!q.error.isEmpty()) lines.push_back({q.error, 20, t.danger, 10});

    const double W = page_w(), H = page_h(), width = std::min(px(1240), W - px(48));
    const double foot = px(32 + 68), body_h = px(560), card_h = std::min(H - px(32), px(128) + body_h + foot + px(20));
    const RectF card{W / 2 - width / 2, std::max(px(16), H / 2 - card_h / 2), width, card_h};
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const RectF body = card_with_header(card, tr(Str::GiftKicker), format_str(tr(cart || wifi ? Str::GiftTitleCart : Str::GiftTitle), {handheld_name(h->serial)}), game_color(id));
    const double by = card.y + card.h - foot, radius = std::min(px(236), (by - body.y - px(70)) / 2);
    {
        std::optional<ScopedColorMul2D> dim;
        if (!won && !can_spin && !spinning) dim.emplace(ColorF{1, kDisabledAlpha});
        draw_wheel(Vec2{body.x + px(48) + radius, body.y + px(48) + radius}, radius);
    }

    // Focus: 0..n-1 the collection, then Cancel and the action, and left of them letting the prize go.
    const uint32 pad = dialog_input();
    auto pressed = [&](app::GbButton b) { return (pad & app::gb_button_bit(b)) != 0; };
    const bool open = m_modal_t > 0;
    const int cols = 10, cancel_at = n, go_at = n + 1, leave_at = n + 2;
    const bool can_leave = locks && !busy;
    if (nav_up()) m_modal_focus = m_modal_focus >= cancel_at ? n - 1 : std::max(0, m_modal_focus - cols);
    if (nav_down()) m_modal_focus = m_modal_focus >= cancel_at ? m_modal_focus : m_modal_focus + cols < n ? m_modal_focus + cols : go_at;
    if (nav_left()) m_modal_focus = m_modal_focus == go_at ? cancel_at : m_modal_focus == cancel_at && can_leave ? leave_at : m_modal_focus < cancel_at ? std::max(0, m_modal_focus - 1) : m_modal_focus;
    if (nav_right()) m_modal_focus = m_modal_focus == leave_at ? cancel_at : m_modal_focus == cancel_at ? go_at : m_modal_focus < cancel_at ? std::min(n - 1, m_modal_focus + 1) : m_modal_focus;
    m_modal_focus = std::clamp(m_modal_focus, 0, can_leave ? leave_at : go_at);
    const bool enter = open && (key_enter() || pressed(app::GbButton::A));

    // Beside it: what is said, then the save's collection, the ones it has in full colour.
    const double x = body.x + px(48) + radius * 2 + px(56), w = body.x + body.w - px(40) - x;
    const double cell = std::min(px(62), w / cols), grid_h = ((n + cols - 1) / cols) * cell;
    const double grid_y = by - px(66) - grid_h;
    log_dialog_lines("event gifts", lines, card);
    draw_dialog_lines(lines, x, body.y + px(32), w, grid_y - px(46));
    text_fit(format_str(tr(Str::GiftWheelCount), {Format(have), Format(n)}), 20, 15, Vec2{x, grid_y - px(22)}, w, t.ink_muted);
    int told = m_modal_focus < n ? m_modal_focus : won ? q.row : -1;
    for (int i = 0; i < n; i++) {
        const RectF cr{x + (i % cols) * cell, grid_y + (i / cols) * cell, cell};
        const RoundRect box = cr.stretched(-px(3)).rounded(px(10));
        const bool got = had(i);
        box.draw(got ? t.surface : t.surface_alt);
        box.drawFrame(px(2), 0, q.row == i ? t.accent : got ? t.success : ColorF{t.ink_muted, 0.35});
        {
            std::optional<ScopedColorMul2D> dim;
            if (!got && q.row != i) dim.emplace(ColorF{1, 0.4});
            draw_species_picture(q.rows[(size_t)i].species, cr.stretched(-px(6)));
        }
        if (m_modal_focus == i) focus_ring(box);
        if (cr.mouseOver()) told = i;
    }
    if (told >= 0) {
        const ev::EventGift& g = q.rows[(size_t)told];
        String line = u8(g.name) + U" · " + (g.wifi() ? format_str(tr(Str::GiftRowWifi), {u8(g.event)}) : g.cart.empty() ? format_str(tr(Str::GiftRowMeta), {u8(g.trainer), u8(g.event)}) : format_str(tr(Str::GiftRowCart), {u8(g.event)}));
        if (had(told)) line += U" · " + tr(Str::GiftHave);
        text_fit(line, 18, 13, Vec2{x, by - px(42)}, w, t.ink);
    }

    const bool can_go = need_keys || (!busy && (won ? !had(q.row) : can_spin));
    const bool action = need_keys || won || can_spin || spinning; // nothing to do here today: Close alone
    const String cancel_l = tr(action ? Str::Cancel : Str::Close);
    const String go_l = tr(need_keys ? Str::GiftWifiChoose : q.fetching ? Str::GiftDownloading : spinning ? Str::GiftSpinning : !won ? Str::GiftSpin
                           : gift_ready(q.rows[(size_t)q.row]) ? Str::GiftConnect : Str::GiftDownload);
    const double cw = std::max(pill_width(cancel_l, 24, 40), px(160)), gw = std::max(pill_width(tr(need_keys ? Str::GiftWifiChoose : Str::GiftDownload), 24, 40), px(200));
    const RectF gr{card.x + card.w - px(40) - gw, by, gw, px(68)};
    const RectF cr{action ? gr.x - px(16) - cw : card.x + card.w - px(40) - cw, by, cw, px(68)};
    if (!action && m_modal_focus == go_at) m_modal_focus = cancel_at;
    const bool cancel = pill_button(cr, cancel_l, ButtonKind::Secondary, m_modal_focus == cancel_at) || (open && pressed(app::GbButton::B)) ||
                        (enter && m_modal_focus == cancel_at);
    bool go = action && (pill_button(gr, go_l, ButtonKind::Primary, m_modal_focus == go_at, can_go) || (enter && m_modal_focus == go_at));
    if (can_leave) {
        const String leave_l = tr(Str::GiftLetGo);
        const double lw = std::max(pill_width(leave_l, 24, 40), px(160));
        const bool leave = pill_button(RectF{cr.x - px(16) - lw, by, lw, px(68)}, leave_l, ButtonKind::Secondary, m_modal_focus == leave_at) ||
                           (enter && m_modal_focus == leave_at);
        if (leave || (open && std::exchange(m_gift_test_leave, false))) return let_prize_go();
    }
    if (open && std::exchange(m_gift_test_go, false)) go = true; // a check's press, through the same gate
    if (cancel) {
        PV_LOG("event gifts: Cancel");
        m_modal = Modal::None; // (a download under way is dropped: update_gifts; a prize waits)
        return;
    }
    if (!go || busy) return;
    if (!can_go) {
        g_ui.play(Sfx::Error);
        return;
    }
    if (need_keys) return choose_ds_keys();
    if (!won) return spin_wheel();
    if (restart_pending()) {
        show_toast(tr(Str::RelinkBusy));
        g_ui.play(Sfx::Error);
        return;
    }
    q.error.clear();
    if (q.rows[(size_t)q.row].wifi() && gift_ready(q.rows[(size_t)q.row])) return connect_wifi(q.rows[(size_t)q.row]);
    if (!q.rows[(size_t)q.row].cart.empty()) return connect_cart(q.rows[(size_t)q.row]);
    if (gift_ready(q.rows[(size_t)q.row])) return connect_gift();
    fetch_gift();
}

bool HostApp::gift_ready(const ev::EventGift& gift) {
    if (!gift.cart.empty()) return true; // nothing to download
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
    if (b.told || !b.box || !b.box->given()) return;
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
    if (h.link_core && out.committed && mark_cart_gifts(h)) g_ui.play(Sfx::Seat);
    if (wifi_box(h.serial) && out.committed) mark_cart_gifts(h);
    for (GiftBox& b : m_gift_boxes)
        if (b.wifi && b.device && b.joined && b.game == h.serial) end_wifi(b, "its game ended");
}

// An event cartridge's gift is in the save once its Wonder Card is, or once the delivery man gave it; a DS
// game's once the save says it received the card.
bool HostApp::mark_cart_gifts(const Handheld& h) {
    if (!m_library || !h.session) return false;
    const std::string save = h.session->save_id();
    bool marked = false;
    for (const ev::EventGift& g : ev::gifts_for(m_gifts, h.session->game_id())) {
        if ((g.cart.empty() && !g.wifi()) || m_library->has_gift(save, g.id)) continue;
        app::gen3::MysteryGift m;
        if (g.wifi()) {
            const std::vector<uint8_t> bytes = platform::read_bytes(m_library->canonical_path(save));
            const std::vector<int> cards = app::gen45::received_cards(bytes, app::gen45::read(bytes, nullptr));
            if (std::find(cards.begin(), cards.end(), g.card) == cards.end()) continue;
        } else {
            m = stored_mystery_gift(save);
            if (m.card != app::gen3::kAuroraTicketCard && !m.aurora_ticket) continue;
        }
        std::string err;
        if (!m_library->mark_gift(save, g.id, &err)) {
            PV_LOG("event gifts: %s is in save %s, but could not be marked: %s", g.id.c_str(), save.c_str(), err.c_str());
            continue;
        }
        PV_LOG("event gifts: %s is in save %s", g.id.c_str(), save.c_str());
        if (!g.wifi() && !m.aurora_ticket) show_toast(format_str(tr(Str::GiftCartDone), {u8(g.name), handheld_name(h.serial)}));
        marked = true;
    }
    return marked;
}

// ---------------------------------------------------------------------------
// an event cartridge
// ---------------------------------------------------------------------------

const HostApp::GiftBox* HostApp::cart_box(uint64 game) const {
    for (const GiftBox& b : m_gift_boxes)
        if (b.cart && b.device && b.game == game) return &b;
    return nullptr;
}

// The yes: the cartridge starts unseen, and the game turns off (saved and stored) to start again
// on the link core once the cartridge listens (gen3_link_waits).
void HostApp::connect_cart(const ev::EventGift& gift) {
    m_modal = Modal::None;
    Handheld* h = handheld_by_serial(m_gift_ask.game);
    const std::optional<app::RomSource> rom = event_cart(gift.cart);
    app::DistributionCartSettings s;
    if (h && rom && m_runtime && gifts_offered(*h)) {
        const auto& pins = m_runtime->pins();
        s.source = *rom;
        s.install = m_runtime->paths().install;
        s.exe = s.install / platform::path_from_utf8(pins.executable);
        for (const auto& [core, rel] : pins.cores)
            if (core == app::kLinkCore) s.core = s.install / platform::path_from_utf8(rel);
        s.owner = s3d::Platform::Windows::Window::GetHWND();
    }
    if (s.core.empty() || !restart_handheld(*h, Handheld::Restart::ToLink)) {
        PV_LOG("event gifts: %s's cartridge is not connected: its game or its file cannot be used now", gift.id.c_str());
        show_toast(tr(Str::CableFailed));
        g_ui.play(Sfx::Error);
        return;
    }
    GiftBox b;
    b.id = m_next_box_id++;
    b.game = h->serial;
    b.cable = m_next_link_id++;
    b.gift = gift;
    b.save = h->session->save_id();
    b.since = Scene::Time();
    // Its folder is new each time; what a crash left goes when no cartridge runs.
    const std::filesystem::path all = m_paths.root / "event-cart";
    std::error_code ec;
    if (m_carts_ending.empty() && std::none_of(m_gift_boxes.begin(), m_gift_boxes.end(), [](const GiftBox& o) { return !!o.cart; }))
        std::filesystem::remove_all(all, ec);
    s.dir = all / std::to_string(b.id);
    b.cart = std::make_shared<app::DistributionCart>(std::move(s));
    PV_LOG("event box %llu: %s's cartridge starts for save %s", (unsigned long long)b.id, gift.id.c_str(), b.save.c_str());
    m_gift_boxes.push_back(std::move(b));
}

// Each frame: the same steps as a link between two games, with the cartridge as the host.
void HostApp::update_cart(GiftBox& b) {
    if (!b.device) return;
    Handheld* h = handheld_by_serial(b.game);
    app::LinkSideView host, game;
    host.gone = b.cart->ended();
    host.on_link = b.cart->running();
    host.state = b.cart->state();
    game.gone = !h || h->off_t >= 0 || !h->session ||
                (h->restart != Handheld::Restart::None ? h->off_wanted : h->session->finished() || h->session->turn_off_requested());
    if (!game.gone) {
        game.on_link = h->restart == Handheld::Restart::None && h->link_core && h->session->phase() == app::SessionPhase::Running;
        game.missed = h->restart == Handheld::Restart::None && !h->restarting && !h->link_core;
        game.state = h->link_core ? h->session->netplay_state() : app::NetplayState::Waiting;
    }
    if (game.on_link && !b.marked) {
        std::string err;
        if (!m_library->mark_linked(b.save, &err)) return end_cart(b, ("the save could not be marked as linked: " + err).c_str(), format_str(tr(Str::GiftCartFailed), {handheld_name(b.game)}));
        b.marked = true;
    }
    if (b.run_t < 0 && app::link_wait_starts(host.on_link, game.on_link, true)) b.run_t = Scene::Time();
    app::LinkView link;
    link.joined = b.joined;
    link.talking = b.talking;
    link.since_yes = Scene::Time() - b.since;
    link.since_host_run = b.run_t >= 0 ? Scene::Time() - b.run_t : -1;
    switch (app::gen3_link_step(link, host, game)) {
    case app::LinkStep::Keep: break;
    case app::LinkStep::Join: {
        b.joined = true;
        DrawnCable c;
        c.id = b.cable;
        c.a = b.game;
        c.b = b.id;
        c.names = format_str(tr(Str::CablePair), {handheld_name(b.game), u8(b.gift.name)});
        m_cables.push_back(std::move(c));
        PV_LOG("event box %llu: the game and the cartridge run on gpsp (%.1f s after the yes)", (unsigned long long)b.id, link.since_yes);
        break;
    }
    case app::LinkStep::Talk:
        b.talking = true;
        PV_LOG("event box %llu: the game and the cartridge are linked", (unsigned long long)b.id);
        break;
    case app::LinkStep::PartnerLeft:
        end_cart(b, game.gone ? "its game is gone" : "the cartridge ended", game.gone ? String() : format_str(tr(Str::GiftCartLost), {handheld_name(b.game)}));
        break;
    case app::LinkStep::Failed: end_cart(b, "the link was not made", format_str(tr(Str::GiftCartFailed), {handheld_name(b.game)})); break;
    case app::LinkStep::Lost: end_cart(b, "RetroArch says the link is gone", format_str(tr(Str::GiftCartLost), {handheld_name(b.game)})); break;
    }
}

// The cartridge ends, and its game starts again on mGBA.
void HostApp::end_cart(GiftBox& b, const char* why, const String& toast) {
    if (!b.device) return;
    b.device = false;
    PV_LOG("event box %llu ends: %s", (unsigned long long)b.id, why);
    b.cart->stop();
    m_carts_ending.push_back(b.cart);
    return_from_link(b.game);
    for (DrawnCable& c : m_cables)
        if (c.id == b.cable && c.out_t < 0) {
            c.out_t = 0; // the cable springs back now, with this toast and not the usual one
            if (m_cable_menu == c.id) m_cable_menu = 0;
            g_ui.play(Sfx::Seat);
        }
    if (toast.isEmpty()) return;
    show_toast(toast);
    if (!b.joined) g_ui.play(Sfx::Error);
}

// ---------------------------------------------------------------------------
// a DS game's gift, over Wi-Fi from this PC
// ---------------------------------------------------------------------------

bool HostApp::have_ds_keys() {
    if (!m_ds_keys) m_ds_keys = platform::load_ds_keys(ds_keys_file());
    return m_ds_keys->ok();
}

const HostApp::GiftBox* HostApp::wifi_box(uint64 game) const {
    for (const GiftBox& b : m_gift_boxes)
        if (b.wifi && b.device && b.game == game) return &b;
    return nullptr;
}

// The player's two files, picked together in any order (one file may hold both).
void HostApp::choose_ds_keys() {
    std::vector<std::filesystem::path> files;
    std::filesystem::path test;
    if (test_folder_answer("ds-keys", test)) { // a check's folder with both
        std::error_code ec;
        for (const auto& e : std::filesystem::directory_iterator(test, ec)) files.push_back(e.path());
    } else {
        for (const FilePath& f : Dialog::OpenFiles({FileFilter{tr(Str::GiftWifiFilter), {U"crt", U"cer", U"der", U"pem", U"key"}}, FileFilter{tr(Str::SvAllFiles), {}}}))
            files.push_back(platform::path_from_utf8(f.toUTF8()));
    }
    if (files.empty()) return;
    using P = platform::DsKeysProblem;
    P problem = P::NoCertificate;
    platform::DsGiftKeys made;
    std::string err;
    std::vector<std::vector<uint8_t>> all;
    for (const auto& f : files) {
        std::error_code ec;
        if (std::filesystem::file_size(f, ec) > 64 * 1024 || ec) continue;
        all.push_back(platform::read_bytes(f));
    }
    // The furthest any pair gets is what the player hears about.
    for (const auto& certificate : all)
        for (const auto& key : all) {
            if (problem == P::None) break;
            const P p = platform::make_ds_keys(certificate, key, &made, &err);
            if (p == P::None || (int)p > (int)problem) problem = p;
        }
    for (auto& b : all) std::fill(b.begin(), b.end(), (uint8_t)0);
    GiftAsk& q = m_gift_ask;
    if (problem == P::None && !platform::store_ds_keys(ds_keys_file(), made, &err)) problem = P::Failed;
    PV_LOG("event gifts: the certificate for DS gifts: %s%s%s", problem == P::None ? "ready" : "not usable", err.empty() ? "" : ", ", err.c_str());
    if (problem == P::None) {
        m_ds_keys = std::move(made);
        q.error.clear();
        g_ui.play(Sfx::Chime);
        show_toast(tr(Str::GiftWifiReady));
        return;
    }
    q.error = tr(problem == P::WrongCertificate ? Str::GiftWifiOther : problem == P::NoKey ? Str::GiftWifiNoKey : problem == P::KeyLocked ? Str::GiftWifiKeyLocked
                 : problem == P::KeyDoesNotFit ? Str::GiftWifiKeyOther : problem == P::Failed ? Str::GiftWifiKeysFailed : Str::GiftWifiNoCertificate);
    g_ui.play(Sfx::Error);
}

// The yes: the service listens first, then the game turns off (saved and stored) and starts again with its
// Wi-Fi on. Without the service it never does.
void HostApp::connect_wifi(const ev::EventGift& gift) {
    GiftAsk& q = m_gift_ask;
    Handheld* h = handheld_by_serial(q.game);
    auto fail = [&](const char* why, const String& say) {
        PV_LOG("event gifts: %s is not offered over Wi-Fi: %s", gift.id.c_str(), why);
        q.error = say;
        g_ui.play(Sfx::Error);
    };
    if (!have_ds_keys()) return fail("no certificate", tr(Str::GiftWifiKeysFailed));
    if (std::any_of(m_gift_boxes.begin(), m_gift_boxes.end(), [](const GiftBox& b) { return b.wifi && b.device; }))
        return fail("another game waits for its gift", tr(Str::GiftWifiBusy));
    const app::wfc::Offer offer{"gift.myg", app::wfc::served_gift(platform::read_bytes(gift_file(gift)))};
    if (offer.file.empty() || app::wfc::served_card(offer.file) != gift.card) return fail("its file is not one", tr(Str::GiftBadFile));
    if (!h || !gifts_offered(*h)) return fail("its game cannot start again now", tr(Str::RelinkBusy));
    auto host = std::make_shared<platform::DsGiftHost>(*m_ds_keys, offer);
    std::string err;
    if (!host->start(&err)) return fail(err.c_str(), format_str(tr(Str::GiftWifiPort), {u8(err.substr(0, err.find(" is taken")))}));
    if (!restart_handheld(*h, Handheld::Restart::ToWifi)) return fail("its game cannot start again now", tr(Str::RelinkBusy));
    m_modal = Modal::None;
    GiftBox b;
    b.id = m_next_box_id++;
    b.game = h->serial;
    b.cable = m_next_link_id++;
    b.gift = gift;
    b.save = h->session->save_id();
    b.since = Scene::Time();
    b.wifi = std::move(host);
    PV_LOG("event box %llu: %s over Wi-Fi for save %s", (unsigned long long)b.id, gift.id.c_str(), b.save.c_str());
    m_gift_boxes.push_back(std::move(b));
}

void HostApp::update_wifi(GiftBox& b) {
    if (!b.device) return;
    const Handheld* h = handheld_by_serial(b.game);
    const bool restarting = h && h->restart != Handheld::Restart::None;
    if (!h || h->off_t >= 0 || !h->session || (restarting && h->off_wanted)) return end_wifi(b, "its game is gone");
    if (!b.wifi->running()) return end_wifi(b, "the service ended");
    if (!b.joined && !restarting && h->session->phase() == app::SessionPhase::Running) {
        b.joined = true;
        DrawnCable c;
        c.id = b.cable;
        c.a = b.game;
        c.b = b.id;
        c.names = format_str(tr(Str::CablePair), {handheld_name(b.game), u8(b.gift.name)});
        m_cables.push_back(std::move(c));
        PV_LOG("event box %llu: the game runs with its Wi-Fi on (%.1f s after the yes)", (unsigned long long)b.id, Scene::Time() - b.since);
    }
    using Stage = platform::DsGiftHost::Stage;
    b.talking = b.wifi->stage() >= Stage::Connected;
    if (b.wifi->stage() == Stage::Given && !b.told) {
        b.told = true;
        show_toast(format_str(tr(Str::GiftWifiDone), {u8(b.gift.name), handheld_name(b.game)}));
        g_ui.play(Sfx::Seat);
    }
}

// The service ends. The game runs on: its Wi-Fi only ever led to this PC, where nothing answers now.
void HostApp::end_wifi(GiftBox& b, const char* why) {
    if (!b.device) return;
    b.device = false;
    PV_LOG("event box %llu ends: %s", (unsigned long long)b.id, why);
    b.wifi->stop();
    for (DrawnCable& c : m_cables)
        if (c.id == b.cable && c.out_t < 0) {
            c.out_t = 0;
            if (m_cable_menu == c.id) m_cable_menu = 0;
            g_ui.play(Sfx::Seat);
        }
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
            if (kept && f.gift.wifi()) {
                connect_wifi(f.gift);
            } else if (kept) {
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
    std::erase_if(m_carts_ending, [](const auto& c) { return c->ended(); });
    for (GiftBox& b : m_gift_boxes)
        if (b.cart) update_cart(b);
        else if (b.wifi) update_wifi(b);
    // The boxes: gone with their cable, once it has sprung back.
    if (m_gift_boxes.empty()) return;
    const std::vector<app::Cable> live = all_cables();
    for (GiftBox& b : m_gift_boxes) {
        take_given(b);
        if (b.device && !b.cart && !b.wifi && std::none_of(live.begin(), live.end(), [&](const app::Cable& c) { return c.id == b.cable; })) {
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
        const ev::BoxStage stage = b.box ? b.box->stage() : b.wifi && b.told ? ev::BoxStage::Done : b.talking ? ev::BoxStage::Connected : ev::BoxStage::Waiting;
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
        // An event cartridge does not say what it sends: its light blinks slowly while the two are linked.
        const uint64 bytes = b.box ? b.box->bytes() : b.wifi ? b.wifi->bytes() : b.talking ? (uint64)(g_ui.clock / 0.6) : 0;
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
        text_fit(u8(b.box ? b.gift.trainer : b.gift.name), 16, 14, Vec2{nx, sy}, body.x + body.w - inset - nx, ColorF{0.96});
        const String said = b.wifi ? (b.told ? tr(Str::GiftWifiFound) : tr(b.talking ? Str::GiftWifiTalking : Str::GiftWifiWaiting))
                            : b.box ? format_str(tr(stage_text(stage)), {u8(b.gift.name)}) : tr(b.talking ? Str::GiftCartWaiting : Str::GiftCartStarting);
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
                                [&](const GiftBox& g) { return (g.cable == cable || g.game == game) && g.device && (g.agreed() || (g.cart && !turn_off)); });
    if (b == m_gift_boxes.end()) return false;
    m_gift_stop = {b->cable, b->game, turn_off, !!b->cart};
    close_handheld_menu();
    m_cable_menu = 0;
    m_modal = Modal::GiftStop;
    m_modal_t = 0;
    m_modal_focus = app::nav::footer_first_focus(true); // Keep trading
    g_ui.play(Sfx::Prompt);
    PV_LOG("event box: asked before the %s", b->cart ? "cartridge is taken away" : turn_off ? "game turns off in the middle of the trade" : "cable comes out in the middle of the trade");
    return true;
}

void HostApp::draw_gift_stop_modal(double scale) {
    const GiftBox* b = nullptr;
    for (const GiftBox& g : m_gift_boxes)
        if (g.cable == m_gift_stop.cable) b = &g;
    Handheld* h = handheld_by_serial(m_gift_stop.game);
    const bool cart = m_gift_stop.cart;
    if (!b || !h || !b->device || (!cart && !b->agreed())) { // the trade is over meanwhile: nothing to ask
        m_modal = Modal::None;
        return;
    }
    const Theme& t = T();
    const std::vector<DialogLine> lines{{format_str(tr(cart ? Str::GiftCartStopLead : Str::GiftStopLead), {handheld_name(h->serial)}), 26, t.ink, 0}};
    const RectF card = dialog_card(920, lines, page_w(), page_h());
    log_dialog_lines("trade under way", lines, card);
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const RectF body = card_with_header(card, tr(Str::GiftKicker), tr(cart ? Str::GiftCartStopTitle : Str::GiftStopTitle), t.accent);
    draw_dialog_lines(lines, body.x + px(40), body.y + px(26), body.w - px(80), card.y + card.h - px(28 + 68 + 32));
    using A = app::nav::FooterAnswer;
    A answer = dialog_footer(card, {tr(cart ? Str::GiftCartStopKeep : Str::GiftStopKeep),
                                           tr(cart ? Str::GiftCartStopGo : m_gift_stop.turn_off ? Str::GiftStopTurnOff : Str::GiftStopUnplug),
                                           cart ? ButtonKind::Primary : ButtonKind::DangerFilled});
    if (std::exchange(m_gift_test_go, false)) answer = A::Confirm; // a check's press
    if (answer == A::Pending) return;
    m_modal = Modal::None;
    PV_LOG("event box: %s", answer != A::Confirm ? "it goes on" : cart ? "the cartridge is taken away" : "stopped in the middle of the trade");
    if (answer != A::Confirm) return;
    if (cart) {
        for (GiftBox& g : m_gift_boxes)
            if (g.cable == m_gift_stop.cable) end_cart(g, "taken away by the player", String());
        return;
    }
    if (m_gift_stop.turn_off) {
        request_turn_off(*h);
    } else {
        m_gift_stop_pass = true;
        unplug_cable(m_gift_stop.cable);
        m_gift_stop_pass = false;
    }
}

} // namespace pv::ui
