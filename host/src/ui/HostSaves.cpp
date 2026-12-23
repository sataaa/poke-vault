// The Saves tab: a cartridge opens to show its saves. Swap the save in the
// cartridge, make a new one, import and export .sav files, browse and restore
// backups, keep set-aside copies and bring deleted saves back.
#include <algorithm>

#include "../app/Catalogue.hpp"
#include "../app/DolphinSession.hpp"
#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"

namespace pv::ui {

namespace {

std::filesystem::path to_path(const String& s) { return platform::path_from_utf8(s.toUTF8()); }

// A file name made of what the player sees, without characters Windows refuses.
String safe_file_name(const String& s) {
    String out;
    for (char32 c : s) out += (c < 0x20 || String(U"<>:\"/\\|?*").includes(c)) ? U'_' : c;
    return out.trimmed();
}

// Row kinds in the open cartridge (keyboard focus moves over these rows).
enum class RowKind { Actions, Save, SetAside, Deleted };
struct SvRow {
    RowKind kind;
    int index; // into the cached list of its kind
    double y, h;
    int cols;
};

constexpr double kSaveRowH = 168, kSmallRowH = 112, kRowGap = 12, kHeadingH = 52;

} // namespace

// ---------------------------------------------------------------------------
// save summaries
// ---------------------------------------------------------------------------

// One cache for every page (Saves, the Pokédex, the Transfer Pak, the stage): each file is read
// once per version of it, and the words are made from it each time in the language shown.
const app::SaveSummary& HostApp::summary(const std::string& save_id) const { return m_saves_meta.save(*m_library, save_id); }

// A copy of a save of `game_id` (a backup, a set-aside or deleted copy), read by its game's layout.
const app::SaveSummary& HostApp::file_summary(const std::filesystem::path& file, const std::string& game_id) {
    return m_saves_meta.file(*m_library, file, app::layout_of_game(game_id));
}

const app::dolphin::GciInfo* HostApp::gci_of(const std::string& save_id) const {
    const auto& g = m_saves_meta.gci(*m_library, save_id);
    return g ? &*g : nullptr;
}

String HostApp::gci_file_line(const std::filesystem::path& file) const {
    const app::SaveSummaries::Gci& f = m_saves_meta.gci_file(*m_library, file);
    const app::dolphin::GciInfo& g = f.info;
    String line = !f.read ? tr(Str::SvUnreadable)
                  : !g.whole ? tr(Str::SvGciDamaged)
                             : (g.blocks == 1 ? tr(Str::SvGciBlocksOne) : fill_first(tr(Str::SvGciBlocksMany), Format(g.blocks)));
    if (f.read && g.whole && !g.modified.empty()) line += U" · " + fill_first(tr(Str::SvGciSaved), u8(g.modified));
    return line;
}

String HostApp::gci_line(const std::string& save_id) const {
    const app::dolphin::GciInfo* g = gci_of(save_id);
    if (!g) return tr(Str::SvGciNone);
    if (!g->whole) return tr(Str::SvGciName) + U" · " + tr(Str::SvGciDamaged);
    return tr(Str::SvGciName) + U" · " + (g->blocks == 1 ? tr(Str::SvGciBlocksOne) : fill_first(tr(Str::SvGciBlocksMany), Format(g->blocks)));
}

String HostApp::save_name(const app::SaveSummary& s) const {
    if (!s.has_data) return tr(Str::SvEmptySave);
    if (s.plain) return tr(Str::SvPlainName);
    if (!s.valid) return tr(Str::SvUnreadable);
    // A Trading Card Game save read from its backup copy, its name not whole: a saved game with no name.
    if (s.info.name.empty()) return tr(s.tcg ? Str::SvPlainName : Str::SvEmptySave);
    return u8(s.info.name);
}

// A valid save's play time and, when asked and read, its badges (a Game Boy Advance save's are not;
// the Trading Card Game shows its medals and the cards of its album instead).
String HostApp::save_meta(const app::SaveSummary& s, bool badges) const {
    String meta = play_time(s.info.hours, s.info.minutes);
    if (badges && s.tcg) {
        meta += U" · " + (s.medals == 1 ? tr(Str::SvMedalsOne) : fill_first(tr(Str::SvMedalsMany), Format(s.medals)));
        meta += U" · " + (s.cards == 1 ? tr(Str::SvCardsOne) : fill_first(tr(Str::SvCardsMany), Format(s.cards)));
    } else if (badges && !s.gen3)
        meta += U" · " + (s.info.badges == 1 ? tr(Str::SvBadgesOne) : fill_first(tr(Str::SvBadgesMany), Format(s.info.badges)));
    return meta;
}

// A save of a game with no reader: its size, as nothing more is read from it.
String HostApp::plain_meta(const app::SaveSummary& s) const {
    return s.bytes % 1024 == 0 ? fill_first(tr(Str::SvPlainKiB), Format(s.bytes / 1024)) : fill_first(tr(Str::SvPlainBytes), Format(s.bytes));
}

String HostApp::save_line(const app::SaveSummary& s, bool badges) const {
    if (s.plain) return badges ? save_name(s) + U" · " + plain_meta(s) : save_name(s); // the short form fits the list
    if (!s.valid) return save_name(s);
    return save_name(s) + U" · " + save_meta(s, badges);
}

void HostApp::open_saves_on(int game_index) {
    // Handheld cartridges, the Nintendo 64 games (their cartridge's save) and the GameCube games (their
    // memory card file) have saves here.
    if (game_index >= 0 && game_index < (int)m_games.size() &&
        (m_games[game_index].game.handheld() || m_games[game_index].game.n64() || m_games[game_index].game.gamecube())) {
        if (m_sv_cart != game_index) m_sv_open_t = 0;
        m_sv_cart = game_index;
        m_sv_chip = app::savespage::chip_for(m_sv_chip, m_games, game_index); // its chip, or All
        m_sv_chip_focus = -1;
        m_sv_list_follow = true;
        m_sv_focus_save = m_library->cartridge_save(m_games[game_index].game.id);
        m_sv_pane = 1;
        m_sv_col = 0;
    }
    switch_tab(Tab::Saves);
}

void HostApp::set_saves_chip(app::Shelf chip, const char* how) {
    // A copy: callers pass one of m_sv_chips, which is rebuilt below.
    const std::vector<int> listed = app::savespage::listed(m_games, m_consoles);
    m_sv_chips = app::savespage::chips(m_games, listed);
    const app::Shelf shown = app::savespage::shown_chip(chip, m_sv_chips);
    const app::savespage::List list = app::savespage::lay_out(m_games, listed, shown);
    if (shown != m_sv_chip) g_ui.play(Sfx::Tick);
    m_sv_chip = shown;
    for (size_t k = 0; k < m_sv_chips.size(); k++)
        if (m_sv_chips[k] == shown && m_sv_chip_focus >= 0) m_sv_chip_focus = (int)k;
    // The open game stays when it is under the chip, else the chip's first.
    const std::vector<int> games = app::savespage::games_of(list);
    if (!games.empty() && std::find(games.begin(), games.end(), m_sv_cart) == games.end()) {
        m_sv_cart = games.front();
        m_sv_open_t = 0;
        m_sv_sc.s.jump(0);
        m_sv_row = 0;
        m_sv_pane = 0;
    }
    m_sv_list_sc.s.jump(0);
    m_sv_list_follow = true;
    PV_LOG("saves chip: %s shown (%s), %zu game(s)", shown.c_str(), how, games.size());
}

void HostApp::saves_type(char32 ch, const char* how) {
    // ASCII letters and digits only (names are folded to ASCII); Space presses buttons, no name.
    if (ch > 0x7F || !IsAlnum(ch)) return;
    const double now = Scene::Time();
    if (now - m_sv_jump_at > 1.0) m_sv_jump.clear();
    const char c = (char)ToLower(ch);
    const bool again = m_sv_jump.size() == 1 && c == m_sv_jump[0];
    if (!again) m_sv_jump.push_back(c);
    m_sv_jump_at = now;
    const std::vector<int> listed = app::savespage::listed(m_games, m_consoles);
    const app::savespage::List list = app::savespage::lay_out(m_games, listed, m_sv_chip);
    std::vector<std::string> names(m_games.size());
    for (size_t i = 0; i < m_games.size(); i++) names[i] = app::savespage::fold_ascii(app::cart_label(m_games[i].game.title).name);
    const int to = app::savespage::jump_to(list, names, m_sv_jump, m_sv_cart, again);
    if (to >= 0 && to != m_sv_cart) {
        m_sv_cart = to;
        m_sv_open_t = 0;
        m_sv_sc.s.jump(0);
        m_sv_row = 0;
        g_ui.play(Sfx::Tick);
    }
    if (to >= 0) {
        m_sv_pane = 0;
        m_sv_chip_focus = -1;
        m_sv_list_follow = true;
    }
    PV_LOG("saves type to jump: \"%s\" (%s): %s", m_sv_jump.c_str(), how, to >= 0 ? m_games[(size_t)to].game.id.c_str() : "no game");
}

void HostApp::saves_edit_failed(app::SaveEdit r, const std::string& err) {
    if (r == app::SaveEdit::Locked) {
        show_toast(tr(Str::SvLockedToast));
        g_ui.play(Sfx::Error);
        return;
    }
    PV_LOG("save edit refused (%d): %s", (int)r, err.c_str());
    open_notice(tr(Str::TabSaves), tr(Str::SvEditFailedTitle),
                fill_first(tr(r == app::SaveEdit::NotUndone ? Str::SvEditNotUndoneBody : Str::SvEditFailedBody), u8(err.empty() ? std::string("-") : err)));
}

// ---------------------------------------------------------------------------
// the tab
// ---------------------------------------------------------------------------

void HostApp::draw_saves() {
    const Theme& t = T();
    const RectF area = content_area();
    const double W = page_w();
    m_sv_open_t += g_ui.dt;
    const bool keys = m_zone == Zone::Content && page_has_keys() && Scene::FrameCount() != m_keys_used_frame;

    // The cartridges that hold saves (Game Boy, Game Boy Advance, Pokémon mini, DS, and the Nintendo 64
    // games with their one save) and the GameCube discs with their memory card file, in shelf order. With games
    // of two consoles or more, the console chips choose which show, and All has a header per console.
    const std::vector<int> listed = app::savespage::listed(m_games, m_consoles);
    m_sv_chips = app::savespage::chips(m_games, listed);
    m_sv_chip = app::savespage::shown_chip(m_sv_chip, m_sv_chips);
    const app::savespage::List list = app::savespage::lay_out(m_games, listed, m_sv_chip);
    const std::vector<int> carts = app::savespage::games_of(list);
    if (carts.empty()) {
        const RectF card{std::round(area.center().x - px(480)), area.y + px(116), px(960), px(300)};
        const RectF body = card_with_header(card, tr(Str::TabSaves), tr(Str::EmptyTitle), t.accent);
        text_box(tr(Str::SvNoGames), 26, RectF{body.x + px(40), body.y + px(30), body.w - px(80), px(120)}, t.ink);
        if (keys && nav_up()) {
            m_zone = Zone::Tabs;
            m_tab_focus = (int)m_tab;
        }
        return;
    }
    if (std::find(carts.begin(), carts.end(), m_sv_cart) == carts.end()) m_sv_cart = carts.front();
    if (m_sv_chips.empty()) m_sv_chip_focus = -1;
    m_sv_chip_focus = std::min(m_sv_chip_focus, (int)m_sv_chips.size() - 1);
    const app::InstalledGame& game = m_games[m_sv_cart];
    const std::string gid = game.game.id;
    const String short_name = u8(app::cart_label(game.game.title).name);
    // A GameCube game: one save, its memory card file. Export, import (it replaces the file, the one
    // before kept in Backups) and its backups; no new save, no swap, no delete.
    const bool gc = game.game.gamecube();
    // A Nintendo 64 game likewise: one save, its cartridge's FlashRAM, imported from the game runtime's .srm and
    // exported as the .srm.
    const bool n64 = game.game.n64();
    const bool own = gc || n64;

    // Lists of the open cartridge, read again only when the library changes.
    SavesCache& c = m_sv_cache;
    if (c.rev != m_library->revision() || c.cart != m_sv_cart) {
        c.rev = m_library->revision();
        c.cart = m_sv_cart;
        c.saves = m_library->saves_for_game(gid);
        c.deleted = m_library->deleted_saves(gid);
        c.set_aside = m_library->list_quarantined(gid);
        if (own) {
            c.saves.clear();
            if (const auto one = m_library->record(m_library->cartridge_save(gid))) c.saves.push_back(*one);
            c.deleted.clear();
            c.set_aside.clear();
        }
        c.deleted_backups.clear();
        c.deleted_newest.clear();
        for (const auto& d : c.deleted) {
            auto b = m_library->list_backups(d.id);
            c.deleted_backups[d.id] = b.size();
            if (!b.empty()) c.deleted_newest[d.id] = b.front().path;
        }
    }
    const std::string in_cart = m_library->cartridge_save(gid);
    const bool cart_locked = !in_cart.empty() && m_library->is_locked(in_cart);

    // --- layout of the open cartridge (y relative to the top of the scrolled list)
    std::vector<SvRow> rows;
    std::vector<std::pair<double, String>> headings;
    double y = 0;
    rows.push_back({RowKind::Actions, 0, y, 52, own ? 1 : 2});
    y += 52 + 20;
    for (size_t i = 0; i < c.saves.size(); i++) {
        rows.push_back({RowKind::Save, (int)i, y, kSaveRowH, own ? 2 : 4});
        y += kSaveRowH + kRowGap;
    }
    if (!c.set_aside.empty()) {
        headings.push_back({y + 12, tr(Str::SvSetAsideHeading)});
        y += kHeadingH;
        for (size_t i = 0; i < c.set_aside.size(); i++) {
            rows.push_back({RowKind::SetAside, (int)i, y, kSmallRowH, 1});
            y += kSmallRowH + kRowGap;
        }
    }
    if (!c.deleted.empty()) {
        headings.push_back({y + 12, tr(Str::SvDeletedHeading)});
        y += kHeadingH;
        for (size_t i = 0; i < c.deleted.size(); i++) {
            rows.push_back({RowKind::Deleted, (int)i, y, kSmallRowH, 1});
            y += kSmallRowH + kRowGap;
        }
    }
    const double content_h = y;
    if (!m_sv_focus_save.empty()) {
        for (size_t r = 0; r < rows.size(); r++)
            if (rows[r].kind == RowKind::Save && c.saves[rows[r].index].id == m_sv_focus_save) {
                m_sv_row = (int)r;
                m_sv_follow = true;
                // Start on a button that works: the save in the cartridge cannot be put in again.
                if (own) m_sv_col = 0;
                else if (m_sv_focus_save == in_cart) m_sv_col = summary(m_sv_focus_save).has_data ? 1 : 2;
                else m_sv_col = 0;
            }
        m_sv_focus_save.clear();
    }
    m_sv_row = std::clamp(m_sv_row, 0, (int)rows.size() - 1);
    m_sv_col = std::clamp(m_sv_col, 0, rows[m_sv_row].cols - 1);

    // --- keyboard
    bool activate = false;
    if (keys) {
        auto open_cart = [&](int game) {
            m_sv_cart = game;
            m_sv_list_follow = true;
            m_sv_open_t = 0;
            m_sv_sc.s.jump(0);
            g_ui.play(Sfx::Tick);
        };
        // Type to jump: letters go to the next game whose name starts with them (a second's buffer).
        // Only while the keys are on the list or the chips, not on a game's saves.
        if (!KeyControl.pressed() && !KeyAlt.pressed() && (m_sv_pane == 0 || m_sv_chip_focus >= 0))
            for (const char32 ch : TextInput::GetRawInput()) saves_type(ch, "keys");
        if (m_sv_chip_focus >= 0) { // the keys on the chips: Left/Right along them, Enter shows one
            const int n = (int)m_sv_chips.size();
            if (nav_left() && m_sv_chip_focus > 0) m_sv_chip_focus--, g_ui.play(Sfx::Tick);
            if (nav_right() && m_sv_chip_focus + 1 < n) m_sv_chip_focus++, g_ui.play(Sfx::Tick);
            if (nav_enter()) set_saves_chip(m_sv_chips[(size_t)m_sv_chip_focus], "Enter");
            if (nav_up()) {
                m_zone = Zone::Tabs;
                m_tab_focus = (int)m_tab;
            }
            if (nav_down()) {
                m_sv_chip_focus = -1;
                m_sv_pane = 0;
                m_sv_list_follow = true;
                g_ui.play(Sfx::Tick);
            }
        } else if (m_sv_pane == 0) {
            if (nav_up()) {
                const int up = app::savespage::step(list, m_sv_cart, -1);
                if (up >= 0) open_cart(up);
                else if (!m_sv_chips.empty()) { // up to the chips, on the one shown
                    m_sv_chip_focus = (int)(std::find(m_sv_chips.begin(), m_sv_chips.end(), m_sv_chip) - m_sv_chips.begin());
                    g_ui.play(Sfx::Tick);
                } else {
                    m_zone = Zone::Tabs;
                    m_tab_focus = (int)m_tab;
                }
            }
            if (nav_down()) {
                if (const int down = app::savespage::step(list, m_sv_cart, 1); down >= 0) open_cart(down);
            }
            if (KeyHome.down() && carts.front() != m_sv_cart) open_cart(carts.front());
            if (KeyEnd.down() && carts.back() != m_sv_cart) open_cart(carts.back());
            if (nav_right() || nav_enter()) {
                m_sv_pane = 1;
                m_sv_col = 0;
                m_sv_focus_save = m_library->cartridge_save(m_games[m_sv_cart].game.id);
                g_ui.play(Sfx::Tick);
            }
        } else {
            if (nav_up()) {
                if (m_sv_row == 0) {
                    m_zone = Zone::Tabs;
                    m_tab_focus = (int)m_tab;
                } else {
                    m_sv_row--;
                    m_sv_follow = true;
                }
            }
            if (nav_down() && m_sv_row + 1 < (int)rows.size()) {
                m_sv_row++;
                m_sv_follow = true;
            }
            m_sv_col = std::clamp(m_sv_col, 0, rows[m_sv_row].cols - 1);
            if (nav_left()) {
                if (m_sv_col == 0) m_sv_pane = 0;
                else m_sv_col--;
            }
            if (nav_right()) m_sv_col = std::min(rows[m_sv_row].cols - 1, m_sv_col + 1);
            if (nav_enter()) activate = true;
        }
    }
    auto focused = [&](int row, int col) { return keys && m_sv_chip_focus < 0 && m_sv_pane == 1 && m_sv_row == row && m_sv_col == col; };
    auto fire = [&](int row, int col, bool hit) {
        if (hit) {
            m_sv_pane = 1;
            m_sv_row = row;
            m_sv_col = col;
        }
        return hit || (activate && m_sv_row == row && m_sv_col == col);
    };

    // --- frame of the page
    const double x0 = std::round((W - px(1344)) / 2);
    const double top = area.y + px(30);
    const double left_w = px(360);
    const double right_x = x0 + left_w + px(40), right_w = px(1344) - left_w - px(40);

    // Top: the console chips (with games of two consoles or more), else the list's name.
    double list_top = top + px(52);
    if (!m_sv_chips.empty()) {
        double cx = x0;
        const bool live_chips = m_modal == Modal::None && !m_dex_open;
        const ChipRow chip_row = shelf_chip_row(m_sv_chips, px(1344));
        for (size_t k = 0; k < m_sv_chips.size(); k++) {
            const app::Shelf& chip = m_sv_chips[k];
            const RectF r{cx, top, chip_row.widths[k], px(40)};
            int count = 0;
            for (int i : listed) count += chip == app::kShelfAll || app::shelf_of(m_games[(size_t)i].game) == chip ? 1 : 0;
            if (shelf_chip(r, chip, chip_row.labels[k], chip == m_sv_chip, keys && m_sv_chip_focus == (int)k, live_chips, count)) {
                m_sv_chip_focus = -1;
                set_saves_chip(chip, "click");
            }
            cx += r.w + px(10);
        }
        list_top = top + px(56);
    } else {
        text(tr(Str::SvCartsHeading), 26, Vec2{x0, top}, t.ink_muted);
    }

    // Left: the games, on the shared scroller; a header before each console's games under All. The
    // open one is joined to the panel on the right.
    const double bottom = content_bottom() - px(16);
    constexpr double kCartRowH = app::savespage::kCartH;
    const RectF list_view{x0, list_top, left_w, std::max(px(kCartRowH), bottom - list_top)};
    const double list_h = list_view.h / px(1);
    const double list_max = std::max(0.0, list.height - list_h);
    const bool list_live = m_modal == Modal::None && !m_dex_open;
    m_sv_list_sc.update(list_view, list_max, Axis::Y, kCartRowH + app::savespage::kGap, list_live);
    // A resized window or carts come and gone: the open one is brought into view again.
    if (std::abs(list_h - m_sv_list_h_seen) > 0.5 || carts.size() != m_sv_list_n_seen) m_sv_list_follow = true;
    m_sv_list_h_seen = list_h;
    m_sv_list_n_seen = carts.size();
    const auto [open_top, open_bottom] = app::savespage::view_span(list, m_sv_cart);
    if (m_sv_list_follow) {
        m_sv_list_sc.s.bring_into_view(open_top, open_bottom, list_h, 16, g_ui.animations && m_tab_t > 0.05);
        m_sv_list_follow = false;
    }
    const Rect list_old_scissor = Graphics2D::GetScissorRect();
    const bool list_consumed_before = g_ui.mouse_consumed;
    {
    const ScopedRenderStates2D list_clip{RasterizerState::SolidCullNoneScissor};
    // Room for the shadows and for the open row's join into the panel.
    Graphics2D::SetScissorRect(RectF{x0 - px(30), list_view.y - px(10), left_w + px(40) + px(30), list_view.h + px(20)}.asRect());
    // Rows scrolled out of the list take no clicks.
    if (!list_view.mouseOver()) g_ui.mouse_consumed = true;
    const double ly = list_view.y - px(m_sv_list_sc.offset());
    for (const app::savespage::Row& lr : list.rows) {
        const RectF row{x0, ly + px(lr.y), left_w, px(lr.h)};
        if (row.y > list_view.y + list_view.h + px(10) || row.y + row.h < list_view.y - px(10)) continue;
        if (lr.header) { // the console's name, and a hairline to the row's end
            const RectF name = text(shelf_name(lr.console, false), 22, Vec2{row.x + px(8), row.y + px(8)}, t.ink_muted);
            RectF{name.x + name.w + px(14), name.center().y, row.x + row.w - (name.x + name.w + px(14)), px(2)}.draw(with_alpha(t.ink_muted, 0.25));
            continue;
        }
        const int i = lr.game;
        const auto& g = m_games[i];
        const bool open = i == m_sv_cart;
        const Feel f = feel(row);
        if (open) {
            // The open cartridge's row reaches into the panel: one shape.
            RoundRect{row.x, row.y, row.w + px(40), row.h, px(18)}.drawShadow(Vec2{0, px(4)}, px(14), 0, t.shadow);
            RoundRect{row.x, row.y, row.w + px(40), row.h, px(18)}.draw(t.surface);
        } else {
            if (f.hover > 0) row.rounded(px(18)).draw(with_alpha(t.surface, 0.6 * f.hover));
            draw_pressed(row.rounded(px(18)), f);
        }
        const auto label = app::cart_label(g.game.title);
        const CartArt art = cart_art(g.game);
        // Centred in the 92 px the Game Boy cart takes, so the names line up.
        const double cw = px(cart_ref_w(art, true)), ch = px(cart_ref_h(art, true));
        const RectF cr{row.x + px(24) + (px(92) - cw) / 2, row.center().y - ch / 2, cw, ch};
        draw_cartridge(cr, art, true);
        const double tx = row.x + px(148);
        text_fit(u8(label.name), 26, 18, Vec2{tx, row.y + px(44)}, row.x + row.w - px(16) - tx, t.ink);
        const std::string sid = m_library->cartridge_save(g.game.id);
        text_fit(g.game.gamecube() ? gci_line(sid) : g.game.n64() ? n64_line(summary(sid)) : save_line(summary(sid), false), 20, 14, Vec2{tx, row.y + px(84)}, row.x + row.w - px(16) - tx,
                 t.ink_muted);
        if (open && keys && m_sv_pane == 0 && m_sv_chip_focus < 0) focus_ring(row.rounded(px(18)));
        if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
        if (f.fired && i != m_sv_cart) {
            m_sv_cart = i;
            m_sv_open_t = 0;
            m_sv_sc.s.jump(0);
            m_sv_row = 0;
            m_sv_pane = 0;
            m_sv_chip_focus = -1;
            m_sv_list_follow = true;
            g_ui.play(Sfx::Tick);
        }
    }
    Graphics2D::SetScissorRect(list_old_scissor);
    }
    g_ui.mouse_consumed = list_consumed_before;
    edge_fades(RectF{x0 - px(8), list_view.y, left_w + px(16), list_view.h}, Axis::Y, m_sv_list_sc.offset(), list_max, t.bg);
    if (list_max > 0) scrollbar(RectF{x0 - px(26), list_view.y, px(10), list_view.h}, m_sv_list_sc, list_h, list_live);
    {
        // For the window checks: how many carts, how far the list is scrolled, and whether the open one is in view.
        const double open_y = list_view.y - px(m_sv_list_sc.offset()) + px(open_top);
        const bool in_view = open_y >= list_view.y - 0.5 && list_view.y - px(m_sv_list_sc.offset()) + px(open_bottom) <= list_view.y + list_view.h + 0.5;
        const int cart_pos = (int)(std::find(carts.begin(), carts.end(), m_sv_cart) - carts.begin());
        int headers = 0;
        for (const auto& lr : list.rows) headers += lr.header ? 1 : 0;
        char line[260];
        snprintf(line, sizeof line, "saves list: %zu carts in a view of %.0f px from y %.0f, scrolled %.0f of %.0f, the open one (row %d) %s; chip %s of %zu, %d header(s)",
                 carts.size(), list_view.h, list_view.y, m_sv_list_sc.offset(), list_max, cart_pos + 1, in_view ? "in view" : "OUT OF VIEW",
                 m_sv_chip.c_str(), m_sv_chips.size(), headers);
        if (!m_sv_list_sc.s.moving() && !m_sv_list_sc.s.held() && m_sv_list_logged != line) {
            m_sv_list_logged = line;
            PV_LOG("%s", line);
        }
    }

    // Right: the open cartridge, sliding open when it changes.
    const double open_k = g_ui.animations ? ease_out(clamp01(m_sv_open_t / 0.16)) : 1.0;
    const ScopedColorMul2D fade{ColorF{1, open_k}};
    const double panel_top = m_sv_chips.empty() ? top : list_top;
    const RectF panel{right_x - px(18) * (1.0 - open_k), panel_top, right_w, std::max(px(400), bottom - panel_top)};
    const RectF body = card_with_header(panel, u8(game.game.title), tr(Str::SvTitle), game_color(gid));
    const RectF view{body.x + px(32), body.y + px(24), body.w - px(64), body.h - px(24 + 24)};

    // Scrolling: the shared scroller (drag, glide, eased wheel, thumb), and the keyboard focus
    // kept in view; PageUp/PageDown move the focus a view's height, Home/End to the first/last row.
    const double view_h = view.h / px(1);
    const double max_scroll = std::max(0.0, content_h - view_h);
    const bool live = m_modal == Modal::None && !m_dex_open;
    m_sv_sc.update(view, max_scroll, Axis::Y, 90, live);
    if (keys && m_sv_pane == 1) {
        const int last = (int)rows.size() - 1;
        int to = m_sv_row;
        if (KeyHome.down()) to = 0;
        if (KeyEnd.down()) to = last;
        if (KeyPageDown.down() && m_sv_row < last) {
            const double want = rows[m_sv_row].y + view_h * 0.9;
            to = m_sv_row + 1;
            while (to < last && rows[to + 1].y <= want) to++;
        }
        if (KeyPageUp.down() && m_sv_row > 0) {
            const double want = rows[m_sv_row].y - view_h * 0.9;
            to = m_sv_row - 1;
            while (to > 0 && rows[to - 1].y >= want) to--;
        }
        if (to != m_sv_row) {
            m_sv_row = to;
            m_sv_col = std::clamp(m_sv_col, 0, rows[m_sv_row].cols - 1);
            m_sv_follow = true;
            g_ui.play(Sfx::Tick);
        }
    }
    if (m_sv_follow) {
        const SvRow& r = rows[m_sv_row];
        m_sv_sc.s.bring_into_view(r.y - 60, r.y + r.h + 12, view_h, 0, g_ui.animations);
        m_sv_follow = false;
    }
    const double scroll_y = m_sv_sc.offset();

    const Rect old_scissor = Graphics2D::GetScissorRect();
    const ScopedRenderStates2D clip_state{RasterizerState::SolidCullNoneScissor};
    Graphics2D::SetScissorRect(view.stretched(px(8), px(8), px(8), px(8)).asRect());
    // Clicks outside the visible list never reach rows scrolled out of it.
    const bool consumed_before = g_ui.mouse_consumed;
    if (!view.mouseOver()) g_ui.mouse_consumed = true;
    auto Y = [&](double ry) { return view.y + px(ry - scroll_y); };

    for (const auto& [hy, label] : headings) text(label, 24, Vec2{view.x + px(4), Y(hy)}, t.ink_muted);

    SavesAction todo;

    for (int ri = 0; ri < (int)rows.size(); ri++) {
        const SvRow& r = rows[ri];
        const RectF rr{view.x, Y(r.y), view.w, px(r.h)};
        if (rr.y > view.y + view.h + px(8) || rr.y + rr.h < view.y - px(8)) {
            // Off screen: keyboard activation still works.
            if (!(activate && m_sv_row == ri)) continue;
        }
        switch (r.kind) {
        case RowKind::Actions: {
            if (own) {
                text_left_center(tr(gc ? Str::SvGciCount : Str::SvN64Count), 24, Vec2{rr.x + px(4), rr.center().y}, t.ink);
                const String imp = tr(gc ? Str::SvGciImport : Str::SvN64Import);
                const double iw = pill_width(imp, 20, 26);
                const RectF ib{rr.x + rr.w - iw, rr.y, iw, rr.h};
                if (fire(ri, 0, pill_button(ib, imp, ButtonKind::Secondary, focused(ri, 0), !cart_locked, 20)) && !cart_locked)
                    todo = {SavesDo::Import};
                break;
            }
            const int n = (int)c.saves.size();
            text_left_center(n == 1 ? tr(Str::SvCountOne) : fill_first(tr(Str::SvCountMany), Format(n)), 24,
                             Vec2{rr.x + px(4), rr.center().y}, t.ink);
            const String imp = tr(Str::SvImport), nw = tr(Str::SvNewSave);
            const double iw = pill_width(imp, 20, 26), nww = pill_width(nw, 20, 26);
            const RectF ib{rr.x + rr.w - iw, rr.y, iw, rr.h};
            const RectF nb{ib.x - px(12) - nww, rr.y, nww, rr.h};
            if (fire(ri, 0, pill_button(nb, nw, ButtonKind::Secondary, focused(ri, 0), !cart_locked, 20)) && !cart_locked)
                todo = {SavesDo::New};
            if (fire(ri, 1, pill_button(ib, imp, ButtonKind::Secondary, focused(ri, 1), !cart_locked, 20)) && !cart_locked)
                todo = {SavesDo::Import};
            break;
        }
        case RowKind::Save: {
            const app::SaveRecord& rec = c.saves[r.index];
            if (gc) {
                draw_gci_row(rr, rec, ri, focused(ri, 0), focused(ri, 1), fire, todo);
                break;
            }
            if (n64) {
                draw_n64_row(rr, rec, ri, focused(ri, 0), focused(ri, 1), fire, todo);
                break;
            }
            const app::SaveSummary& s = summary(rec.id);
            const bool here = rec.id == in_cart;
            const bool locked = m_library->is_locked(rec.id);
            RoundRect box = rr.rounded(px(18));
            box.draw(t.surface_alt);
            if (here) box.drawFrame(px(2), 0, with_alpha(t.success, 0.8));
            ball_icon(Vec2{rr.x + px(24 + 20), rr.y + px(18 + 17)}, px(17), game_color(gid));
            const double tx = rr.x + px(80);
            const RectF name = text(save_name(s), 26, Vec2{tx, rr.y + px(16)}, t.ink);
            double tagx = name.x + name.w + px(16);
            auto tag = [&](const String& label, Tone tone) {
                const double ph = std::max(px(30), line_height(17) + px(8));
                tagx += status_pill(Vec2{tagx, name.center().y}, false, tone, PillIcon::None, label, ph, 17).w + px(8);
            };
            if (here) tag(tr(Str::SvInCartridge), Tone::Ok);
            if (locked) tag(tr(Str::SvInUse), Tone::Warn);
            // Right of the name: why the actions are off, or where the save came from.
            const String note = locked ? tr(Str::SvInUseHint)
                                : rec.imported_from.empty() ? String()
                                                            : fill_first(tr(Str::SvFromFile), u8(rec.imported_from));
            if (!note.isEmpty()) {
                const double nx = std::max(tagx + px(8), rr.x + rr.w - px(24) - text_width(note, 17));
                text_fit(note, 17, 13, Vec2{nx, name.center().y}, rr.x + rr.w - px(24) - nx, t.ink_muted);
            }
            String meta;
            if (s.valid)
                meta = save_meta(s, true);
            else if (s.plain)
                meta = plain_meta(s);
            else
                meta = s.has_data ? tr(Str::SvUnreadable) : tr(Str::SvStartsNew);
            meta += U" · " + last_played_line(rec.last_played);
            text_fit(meta, 20, 15, Vec2{tx, rr.y + px(70)}, rr.w - px(80 + 24), t.ink);

            // Actions. A save held by a running game cannot be swapped, restored or deleted.
            const String put = tr(Str::SvPutIn), exp = tr(Str::SvExport), bk = tr(Str::SvBackups),
                         del = tr(Str::SvDelete);
            const double bh = px(48), by = rr.y + rr.h - px(16) - bh;
            double bx = rr.x + rr.w - px(20);
            const double dw = pill_width(del, 20, 24), bw = pill_width(bk, 20, 24), ew = pill_width(exp, 20, 24),
                         pw = pill_width(put, 20, 24);
            const RectF del_r{bx - dw, by, dw, bh};
            const RectF bk_r{del_r.x - px(10) - bw, by, bw, bh};
            const RectF exp_r{bk_r.x - px(10) - ew, by, ew, bh};
            const RectF put_r{exp_r.x - px(10) - pw, by, pw, bh};
            const bool can_put = !here && !locked && !cart_locked;
            const bool can_export = s.has_data;
            const bool can_delete = !here && !locked;
            if (fire(ri, 0, pill_button(put_r, put, ButtonKind::Secondary, focused(ri, 0), can_put, 20)) && can_put)
                todo = {SavesDo::PutIn, rec.id};
            if (fire(ri, 1, pill_button(exp_r, exp, ButtonKind::Secondary, focused(ri, 1), can_export, 20)) && can_export)
                todo = {SavesDo::Export, rec.id};
            if (fire(ri, 2, pill_button(bk_r, bk, ButtonKind::Secondary, focused(ri, 2), true, 20))) todo = {SavesDo::Backups, rec.id};
            if (fire(ri, 3, pill_button(del_r, del, ButtonKind::Danger, focused(ri, 3), can_delete, 20)) && can_delete)
                todo = {SavesDo::Delete, rec.id};
            break;
        }
        case RowKind::SetAside: {
            const app::QuarantinedCopy& q = c.set_aside[r.index];
            const app::SaveSummary& s = file_summary(q.file, gid);
            rr.rounded(px(18)).draw(t.surface_alt);
            rr.rounded(px(18)).drawFrame(px(2), 0, with_alpha(t.warning, 0.5));
            const double tx = rr.x + px(28);
            text(save_line(s, true), 24, Vec2{tx, rr.y + px(18)}, t.ink);
            const String keep = tr(Str::SvKeepAsNew);
            const double kw = pill_width(keep, 20, 24);
            const RectF kb{rr.x + rr.w - px(20) - kw, rr.center().y - px(24), kw, px(48)};
            text_fit(fill_first(tr(Str::SvSetAsideLine), u8(q.when.empty() ? std::string("-") : q.when)), 17, 13,
                     Vec2{tx, rr.y + px(76)}, kb.x - px(16) - tx, t.ink_muted);
            if (fire(ri, 0, pill_button(kb, keep, ButtonKind::Secondary, focused(ri, 0), true, 20))) todo = {SavesDo::Recover, {}, q.dir};
            break;
        }
        case RowKind::Deleted: {
            const app::SaveRecord& rec = c.deleted[r.index];
            rr.rounded(px(18)).draw(with_alpha(t.surface_alt, 0.6));
            rr.rounded(px(18)).drawFrame(px(2), 0, with_alpha(t.ink_muted, 0.28));
            const double tx = rr.x + px(28);
            auto newest = c.deleted_newest.find(rec.id);
            const String name =
                newest != c.deleted_newest.end() ? save_line(file_summary(newest->second, gid), true) : u8(rec.id);
            text(name, 24, Vec2{tx, rr.y + px(18)}, t.ink_muted);
            const String bk = tr(Str::SvBackups);
            const double bw = pill_width(bk, 20, 24);
            const RectF bb{rr.x + rr.w - px(20) - bw, rr.center().y - px(24), bw, px(48)};
            const size_t nb = c.deleted_backups[rec.id];
            text_fit(nb == 1 ? fill_first(tr(Str::SvDeletedLineOne), u8(rec.deleted_at))
                             : fill_first(fill_first(tr(Str::SvDeletedLineMany), u8(rec.deleted_at)), Format(nb)),
                     17, 13, Vec2{tx, rr.y + px(76)}, bb.x - px(16) - tx, t.ink_muted);
            if (fire(ri, 0, pill_button(bb, bk, ButtonKind::Secondary, focused(ri, 0), true, 20)))
                todo = {SavesDo::BackupsOfDeleted, rec.id};
            break;
        }
        }
    }
    g_ui.mouse_consumed = consumed_before;
    Graphics2D::SetScissorRect(old_scissor);
    // Fades where the list goes on, and its scrollbar.
    edge_fades(view.stretched(px(8)), Axis::Y, scroll_y, max_scroll, t.surface);
    scrollbar(RectF{view.x + view.w + px(11), view.y, px(10), view.h}, m_sv_sc, view_h, live);

    // After drawing, so the lists above stay consistent this frame.
    if (todo.what != SavesDo::Nothing) run_saves_action(todo);
}

// What a press on the Saves screen asked for: the change itself, and what is said about it.
void HostApp::run_saves_action(const SavesAction& todo) {
    const app::InstalledGame& game = m_games[m_sv_cart];
    const std::string gid = game.game.id;
    const String short_name = u8(app::cart_label(game.game.title).name);
    const bool gc = game.game.gamecube(), n64 = game.game.n64();
    std::string err, new_id;
    switch (todo.what) {
    case SavesDo::Nothing: break;
    case SavesDo::New: {
        const auto r = m_library->create_save(gid, &new_id, &err);
        if (r == app::SaveEdit::Ok) {
            g_ui.play(Sfx::Seat);
            show_toast(tr(Str::SvCreated));
            m_sv_focus_save = new_id;
        } else {
            saves_edit_failed(r, err);
        }
        break;
    }
    case SavesDo::Import:
        if (gc) {
            const auto file = Dialog::OpenFile({FileFilter{tr(Str::SvGciFilter), {U"gci"}}, FileFilter{tr(Str::SvAllFiles), {}}}, U"",
                                               fill_first(tr(Str::SvGciImportDialog), u8(game.game.title)));
            if (file) import_gci(m_sv_cart, to_path(*file));
        } else if (n64) {
            const auto file = Dialog::OpenFile({FileFilter{tr(Str::SvN64Filter), {U"srm"}}, FileFilter{tr(Str::SvAllFiles), {}}}, U"",
                                               fill_first(tr(Str::SvImportDialog), u8(game.game.title)));
            if (file) import_n64(m_sv_cart, to_path(*file));
        } else {
            // A DS save may also be DeSmuME's .dsv (taken in whole, its footer too).
            const Array<String> exts = game.game.ds() ? Array<String>{U"sav", U"dsv"} : Array<String>{U"sav"};
            const auto file = Dialog::OpenFile({FileFilter{tr(Str::SvSavFilter), exts}, FileFilter{tr(Str::SvAllFiles), {}}},
                                               U"", fill_first(tr(Str::SvImportDialog), u8(game.game.title)));
            if (file) {
                const std::filesystem::path p = to_path(*file);
                const auto r = m_library->import_save(gid, p, &new_id, &err);
                if (r == app::SaveEdit::Ok) {
                    g_ui.play(Sfx::Seat);
                    show_toast(fill_first(tr(Str::SvImported), save_name(summary(new_id))));
                    m_sv_focus_save = new_id;
                } else if (r == app::SaveEdit::WrongSize || r == app::SaveEdit::BadChecksum ||
                           r == app::SaveEdit::WrongGame || r == app::SaveEdit::Unreadable) {
                    PV_LOG("import of %s refused: %s", platform::path_utf8(p).c_str(), err.c_str());
                    std::error_code ec;
                    const auto size = std::filesystem::file_size(p, ec);
                    const String why = r == app::SaveEdit::WrongSize
                                           ? fill_first(tr(Str::SvImportWrongSize), Format(ec ? 0 : (uint64)size))
                                       : r == app::SaveEdit::BadChecksum ? tr(Str::SvImportBadChecksum)
                                       : r == app::SaveEdit::WrongGame ? fill_first(tr(Str::SvImportWrongGame), short_name)
                                                                         : tr(Str::SvImportUnreadable);
                    open_notice(tr(Str::TabSaves), tr(Str::SvImportFailedTitle), why);
                } else {
                    saves_edit_failed(r, err);
                }
            }
        }
        break;
    case SavesDo::Export:
        if (gc) {
            bool read = false;
            const std::vector<uint8_t> bytes = platform::read_bytes(m_library->canonical_path(todo.save), &read);
            const String suggested = u8(app::dolphin::gci_export_name(bytes, safe_file_name(u8(game.game.title)).toUTF8()));
            const auto file = Dialog::SaveFile({FileFilter{tr(Str::SvGciFilter), {U"gci"}}}, U"",
                                               fill_first(tr(Str::SvGciExportDialog), u8(game.game.title)), suggested);
            if (file) export_gci(todo.save, to_path(*file));
        } else if (n64) {
            const auto file = Dialog::SaveFile({FileFilter{tr(Str::SvN64ExportFilter), {U"srm"}}}, U"",
                                               fill_first(tr(Str::SvExportDialog), u8(game.game.title)),
                                               safe_file_name(u8(game.game.title)) + U".srm");
            if (file) {
                std::filesystem::path p = to_path(*file);
                if (!p.has_extension()) p += ".srm";
                const auto r = m_library->export_save(todo.save, p, &err);
                if (r == app::SaveEdit::Ok) {
                    g_ui.play(Sfx::Tick);
                    show_toast(fill_first(tr(Str::SvExported), u8(p.filename())));
                } else {
                    PV_LOG("export of '%s' to %s failed: %s", todo.save.c_str(), platform::path_utf8(p).c_str(), err.c_str());
                    open_notice(tr(Str::TabSaves), tr(Str::SvExportFailedTitle),
                                fill_first(tr(Str::SvExportFailedBody), u8(err.empty() ? std::string("-") : err)));
                }
            }
        } else {
            const app::SaveSummary& s = summary(todo.save);
            const String suggested = safe_file_name(short_name + U" - " + (s.valid ? save_name(s) : u8(todo.save))) + U".sav";
            const auto file = Dialog::SaveFile({FileFilter{tr(Str::SvSavFilter), {U"sav"}}}, U"",
                                               fill_first(tr(Str::SvExportDialog), save_name(s)), suggested);
            if (file) {
                std::filesystem::path p = to_path(*file);
                if (!p.has_extension()) p += ".sav";
                const auto r = m_library->export_save(todo.save, p, &err);
                if (r == app::SaveEdit::Ok) {
                    g_ui.play(Sfx::Tick);
                    show_toast(fill_first(tr(Str::SvExported), u8(p.filename())));
                } else {
                    PV_LOG("export of '%s' to %s failed: %s", todo.save.c_str(), platform::path_utf8(p).c_str(), err.c_str());
                    open_notice(tr(Str::TabSaves), tr(Str::SvExportFailedTitle),
                                fill_first(tr(Str::SvExportFailedBody), u8(err.empty() ? std::string("-") : err)));
                }
            }
        }
        break;
    case SavesDo::PutIn: {
        const std::string previous = m_library->cartridge_save(gid);
        const auto r = m_library->swap(gid, todo.save);
        if (r == app::SaveEdit::Ok) {
            g_ui.play(Sfx::Seat); // the cartridge clicks as the save seats
            // "RED is now in Pokémon Red · Undo": Undo puts the save that was there back.
            if (!previous.empty() && previous != todo.save)
                show_undo_toast(tr(Str::SvSwappedUndo).replaced(U"{0}", save_name(summary(todo.save))).replaced(U"{1}", u8(m_games[m_sv_cart].game.title)),
                                UndoKind::Swap, gid, todo.save, previous);
            else
                show_toast(fill_first(tr(Str::SvSwapped), save_name(summary(todo.save))));
            m_sv_focus_save = todo.save;
        } else {
            saves_edit_failed(r, err);
        }
        break;
    }
    case SavesDo::Recover: {
        const auto r = m_library->recover_quarantined(todo.dir, &new_id, &err);
        if (r == app::SaveEdit::Ok) {
            g_ui.play(Sfx::Tick);
            show_toast(tr(Str::SvRecovered));
            m_sv_focus_save = new_id;
        } else if (r == app::SaveEdit::Unreadable) {
            PV_LOG("set-aside copy %s not recovered: %s", platform::path_utf8(todo.dir).c_str(), err.c_str());
            open_notice(tr(Str::TabSaves), tr(Str::SvEditFailedTitle), tr(Str::SvRecoverUnreadable));
        } else {
            saves_edit_failed(r, err);
        }
        break;
    }
    case SavesDo::Backups:
    case SavesDo::BackupsOfDeleted:
        m_sv_target_deleted = todo.what == SavesDo::BackupsOfDeleted;
        m_sv_target = todo.save;
        m_sv_backups = m_library->list_backups(m_sv_target);
        m_modal = Modal::Backups;
        m_modal_t = 0;
        m_modal_focus = 0;
        g_ui.play(Sfx::Prompt);
        break;
    case SavesDo::Delete:
        m_sv_target = todo.save;
        m_modal = Modal::ConfirmDelete;
        m_modal_t = 0;
        m_modal_focus = app::nav::footer_first_focus(true); // Cancel: destructive defaults are safe
        g_ui.play(Sfx::Prompt);
        break;
    }
}

// ---------------------------------------------------------------------------
// dialogs
// ---------------------------------------------------------------------------

void HostApp::draw_backups_modal(double scale) {
    const Theme& t = T();
    const double W = page_w(), H = page_h();
    const int n = std::min((int)m_sv_backups.size(), app::SaveLibrary::kBackupsShown);
    const bool locked = !m_sv_target_deleted && m_library->is_locked(m_sv_target);
    const double row_h = px(56), gap = px(8);
    const double list_h = n == 0 ? px(60) : n * (row_h + gap);
    const double card_h = px(128 + 28 + 40 + 16) + list_h + (locked ? px(36) : 0) + px(32 + 68 + 32);
    const RectF card{W / 2 - px(460), std::max(px(16), H / 2 - card_h / 2), px(920), card_h};
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const auto rec = m_library->record(m_sv_target);
    const bool gci_game = rec && app::format_for_game(rec->game_id) == app::SaveFormat::GameCube;
    const bool n64_game = rec && app::format_for_game(rec->game_id) == app::SaveFormat::Stadium;
    String title = u8(m_sv_target);
    if (rec) {
        const int gi = game_index(rec->game_id);
        const app::SaveSummary& s = m_sv_target_deleted ? app::SaveSummary{} : summary(m_sv_target);
        const String game = gi >= 0 ? u8(app::cart_label(m_games[gi].game.title).name) : u8(rec->game_id);
        title = game + U" · " + (m_sv_target_deleted ? u8(m_sv_target) : gci_game ? tr(Str::SvGciName) : n64_game ? tr(Str::SvN64Name) : save_name(s));
    }
    const ColorF ball = rec ? game_color(rec->game_id) : t.accent;
    const RectF body = card_with_header(card, tr(Str::SvBackupsKicker), title, ball);
    double y = body.y + px(28);
    text_fit(tr(Str::SvBackupsIntro), 20, 15, Vec2{body.x + px(40), y + px(14)}, body.w - px(80), t.ink_muted);
    y += px(40 + 16);
    if (locked) {
        text_fit(tr(Str::SvBackupsInUse), 20, 15, Vec2{body.x + px(40), y + px(12)}, body.w - px(80), t.warning_text);
        y += px(36);
    }

    // Focus: 0..n-1 the rows, n the Close button.
    const int close_index = n;
    if (nav_up()) m_modal_focus = std::max(0, m_modal_focus - 1);
    if (nav_down()) m_modal_focus = std::min(close_index, m_modal_focus + 1);
    m_modal_focus = std::clamp(m_modal_focus, 0, close_index);
    const bool enter = m_modal_t > 0 && nav_enter();
    int restore = -1;
    const String label = m_sv_target_deleted ? tr(Str::SvRestoreAsNew) : tr(Str::SvRestore);
    const double lw = pill_width(label, 20, 24);
    if (n == 0) text(tr(Str::SvBackupsNone), 22, Vec2{body.x + px(40), y + px(14)}, t.ink);
    for (int i = 0; i < n; i++) {
        const app::BackupInfo& b = m_sv_backups[i];
        const RectF rr{body.x + px(40), y, body.w - px(80), row_h};
        rr.rounded(px(18)).draw(t.surface_alt);
        text_left_center(u8(b.when), 20, Vec2{rr.x + px(20), rr.center().y}, t.ink);
        const RectF rb{rr.x + rr.w - px(6) - lw, rr.y + px(5), lw, row_h - px(10)};
        const app::SaveSummary& bs = file_summary(b.path, rec ? rec->game_id : std::string());
        text_fit(gci_game ? gci_file_line(b.path) : n64_game ? n64_line(bs) : save_line(bs, true), 20, 14, Vec2{rr.x + px(250), rr.center().y},
                 rb.x - px(16) - (rr.x + px(250)), t.ink_muted);
        if (pill_button(rb, label, ButtonKind::Secondary, m_modal_focus == i, !locked, 20) && !locked) restore = i;
        if (enter && m_modal_focus == i && !locked) restore = i;
        y += row_h + gap;
    }
    const String close = tr(Str::Close);
    const double cw = std::max(pill_width(close, 24, 40), px(160));
    bool close_hit = pill_button(RectF{card.x + card.w - px(40) - cw, card.y + card.h - px(32 + 68), cw, px(68)}, close,
                                 ButtonKind::Primary, m_modal_focus == close_index);
    if (enter && m_modal_focus == close_index) close_hit = true;
    if (close_hit) {
        m_modal = Modal::None;
        return;
    }
    if (restore < 0) return;

    const app::BackupInfo b = m_sv_backups[restore];
    std::string err, new_id;
    if (m_sv_target_deleted) {
        const auto r = m_library->restore_deleted(m_sv_target, b.path, &new_id, &err);
        m_modal = Modal::None;
        if (r == app::SaveEdit::Ok) {
            g_ui.play(Sfx::Tick);
            show_toast(tr(Str::SvRestoredAsNew));
            m_sv_focus_save = new_id;
        } else {
            saves_edit_failed(r, err);
        }
        return;
    }
    const auto r = m_library->restore_backup(m_sv_target, b.path, &err);
    m_modal = Modal::None;
    if (r == app::SaveEdit::Ok) {
        g_ui.play(Sfx::Tick);
        show_toast(fill_first(tr(Str::SvRestored), u8(b.when)));
    } else {
        saves_edit_failed(r, err);
    }
}

void HostApp::draw_delete_modal(double scale) {
    const Theme& t = T();
    const double W = page_w(), H = page_h();
    const RectF card{W / 2 - px(430), H / 2 - px(200), px(860), px(400)};
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const app::SaveSummary& s = summary(m_sv_target);
    const auto rec = m_library->record(m_sv_target);
    const RectF body = card_with_header(card, tr(Str::SvDeleteKicker), fill_first(tr(Str::SvDeleteTitle), save_line(s, false)),
                                        rec ? game_color(rec->game_id) : t.accent);
    text_box(tr(Str::SvDeleteBody), 26, RectF{body.x + px(40), body.y + px(30), body.w - px(80), px(120)}, t.ink);
    using A = app::nav::FooterAnswer;
    const A answer = dialog_footer(card, {tr(Str::Cancel), tr(Str::SvDelete), ButtonKind::DangerFilled});
    if (answer == A::Cancel) {
        m_modal = Modal::None;
        return;
    }
    const bool del_hit = answer == A::Confirm;
    if (!del_hit) return;
    std::string err;
    const String name = save_name(summary(m_sv_target));
    const std::string game = rec ? rec->game_id : std::string();
    std::filesystem::path backup;
    const auto r = m_library->delete_save(m_sv_target, &err, &backup);
    m_modal = Modal::None;
    if (r == app::SaveEdit::Ok) {
        g_ui.play(Sfx::Tick);
        // The confirm stays; the toast also offers Undo, which brings the save back as it was.
        show_undo_toast(fill_first(tr(Str::SvDeletedUndo), name), UndoKind::Delete, game, m_sv_target, {}, backup);
        if (!err.empty()) open_notice(tr(Str::TabSaves), tr(Str::SvDeletedFileStaysTitle), fill_first(tr(Str::SvDeletedFileStaysBody), u8(err)));
    } else if (r == app::SaveEdit::InCartridge) {
        g_ui.play(Sfx::Error);
    } else {
        saves_edit_failed(r, err);
    }
}

// ---------------------------------------------------------------------------
// a GameCube game's memory card file
// ---------------------------------------------------------------------------

void HostApp::draw_gci_row(const RectF& rr, const app::SaveRecord& rec, int ri, bool focus_export, bool focus_backups,
                           const std::function<bool(int, int, bool)>& fire, SavesAction& todo) {
    const Theme& t = T();
    const bool locked = m_library->is_locked(rec.id);
    const app::dolphin::GciInfo* g = gci_of(rec.id);
    RoundRect box = rr.rounded(px(18));
    box.draw(t.surface_alt);
    box.drawFrame(px(2), 0, with_alpha(t.success, 0.8));
    // A memory card: a small card with its notch, in the game's colour.
    const RectF mc{rr.x + px(24), rr.y + px(16), px(40), px(40)};
    mc.rounded(px(6)).draw(game_color(rec.game_id));
    RectF{mc.x + px(8), mc.y, px(24), px(8)}.draw(with_alpha(t.surface_alt, 0.9));
    const double tx = rr.x + px(80);
    const RectF name = text(tr(Str::SvGciName), 26, Vec2{tx, rr.y + px(16)}, t.ink);
    double tagx = name.x + name.w + px(16);
    if (locked) {
        const String label = tr(Str::SvInUse);
        const double w = pill_width(label, 17, 14);
        const RectF tr2{tagx, name.center().y - px(15), w, px(30)};
        tr2.rounded(tr2.h / 2).draw(with_alpha(t.accent, 0.12));
        text_center(label, 17, tr2.center(), t.accent_text);
        tagx += w + px(8);
    }
    const String note = locked ? tr(Str::SvInUseHint) : rec.imported_from.empty() ? String() : fill_first(tr(Str::SvFromFile), u8(rec.imported_from));
    if (!note.isEmpty()) {
        const double nx = std::max(tagx + px(8), rr.x + rr.w - px(24) - text_width(note, 17));
        text_fit(note, 17, 13, Vec2{nx, name.center().y}, rr.x + rr.w - px(24) - nx, t.ink_muted);
    }
    String meta;
    if (!g) {
        meta = tr(Str::SvGciNone);
    } else if (!g->whole) {
        meta = tr(Str::SvGciDamaged);
    } else {
        meta = g->blocks == 1 ? tr(Str::SvGciBlocksOne) : fill_first(tr(Str::SvGciBlocksMany), Format(g->blocks));
        if (!g->comment.empty()) meta = u8(g->comment) + U" · " + meta;
        if (!g->modified.empty()) meta += U" · " + fill_first(tr(Str::SvGciSaved), u8(g->modified));
    }
    meta += U" · " + last_played_line(rec.last_played);
    text_fit(meta, 20, 15, Vec2{tx, rr.y + px(70)}, rr.w - px(80 + 24), t.ink);

    const String exp = tr(Str::SvGciExport), bk = tr(Str::SvBackups);
    const double bh = px(48), by = rr.y + rr.h - px(16) - bh;
    const double bw = pill_width(bk, 20, 24), ew = pill_width(exp, 20, 24);
    const RectF bk_r{rr.x + rr.w - px(20) - bw, by, bw, bh};
    const RectF exp_r{bk_r.x - px(10) - ew, by, ew, bh};
    const bool can_export = g != nullptr;
    if (fire(ri, 0, pill_button(exp_r, exp, ButtonKind::Secondary, focus_export, can_export, 20)) && can_export) todo = {SavesDo::Export, rec.id};
    if (fire(ri, 1, pill_button(bk_r, bk, ButtonKind::Secondary, focus_backups, true, 20))) todo = {SavesDo::Backups, rec.id};
}

void HostApp::import_gci(int game_index, const std::filesystem::path& file) {
    if (game_index < 0 || game_index >= (int)m_games.size()) return;
    const app::InstalledGame& game = m_games[game_index];
    std::string err;
    std::filesystem::path backup;
    const auto r = m_library->import_own_save(game.game.id, file, app::dolphin::save_disc_ids(game), &err, &backup);
    if (r == app::SaveEdit::Ok) {
        g_ui.play(Sfx::Seat);
        show_toast(tr(Str::SvGciImported));
        m_sv_focus_save = m_library->cartridge_save(game.game.id);
        PV_LOG("memory card file of %s imported from %s%s", game.game.id.c_str(), platform::path_utf8(file).c_str(),
               backup.empty() ? " (there was none before)" : (", the one before kept as " + platform::path_utf8(backup.filename())).c_str());
        return;
    }
    if (r == app::SaveEdit::WrongSize || r == app::SaveEdit::WrongGame || r == app::SaveEdit::Unreadable) {
        PV_LOG("import of %s refused: %s", platform::path_utf8(file).c_str(), err.c_str());
        std::error_code ec;
        const auto size = std::filesystem::file_size(file, ec);
        const bool damaged = r == app::SaveEdit::WrongSize && !ec && app::gci_size_ok((size_t)size);
        const String why = damaged                          ? tr(Str::SvGciImportDamaged)
                           : r == app::SaveEdit::WrongSize  ? fill_first(tr(Str::SvGciImportWrongSize), Format(ec ? 0 : (uint64)size))
                           : r == app::SaveEdit::WrongGame  ? fill_first(tr(Str::SvGciImportWrongGame), u8(app::cart_label(game.game.title).name))
                                                            : tr(Str::SvImportUnreadable);
        open_notice(tr(Str::TabSaves), tr(Str::SvImportFailedTitle), why);
        return;
    }
    saves_edit_failed(r, err);
}

// ---------------------------------------------------------------------------
// a Nintendo 64 game's own save
// ---------------------------------------------------------------------------

// The short line of a Nintendo 64 game's save, in the list of cartridges and in Backups.
String HostApp::n64_line(const app::SaveSummary& s) const {
    return tr(s.has_data ? Str::SvN64ListSaved : Str::SvN64ListNone);
}

void HostApp::draw_n64_row(const RectF& rr, const app::SaveRecord& rec, int ri, bool focus_export, bool focus_backups,
                           const std::function<bool(int, int, bool)>& fire, SavesAction& todo) {
    const Theme& t = T();
    const bool locked = m_library->is_locked(rec.id);
    const app::SaveSummary& s = summary(rec.id);
    RoundRect box = rr.rounded(px(18));
    box.draw(t.surface_alt);
    box.drawFrame(px(2), 0, with_alpha(t.success, 0.8));
    ball_icon(Vec2{rr.x + px(24 + 20), rr.y + px(18 + 17)}, px(17), game_color(rec.game_id));
    const double tx = rr.x + px(80);
    const RectF name = text(tr(Str::SvN64Name), 26, Vec2{tx, rr.y + px(16)}, t.ink);
    double tagx = name.x + name.w + px(16);
    if (locked) {
        const double ph = std::max(px(30), line_height(17) + px(8));
        tagx += status_pill(Vec2{tagx, name.center().y}, false, Tone::Warn, PillIcon::None, tr(Str::SvInUse), ph, 17).w + px(8);
    }
    const String note = locked ? tr(Str::SvInUseHint) : rec.imported_from.empty() ? String() : fill_first(tr(Str::SvFromFile), u8(rec.imported_from));
    if (!note.isEmpty()) {
        const double nx = std::max(tagx + px(8), rr.x + rr.w - px(24) - text_width(note, 17));
        text_fit(note, 17, 13, Vec2{nx, name.center().y}, rr.x + rr.w - px(24) - nx, t.ink_muted);
    }
    const String meta = (s.has_data ? tr(Str::SvN64Saved) : tr(Str::SvN64None)) + U" · " + last_played_line(rec.last_played);
    text_fit(meta, 20, 15, Vec2{tx, rr.y + px(70)}, rr.w - px(80 + 24), t.ink);

    const String exp = tr(Str::SvN64Export), bk = tr(Str::SvBackups);
    const double bh = px(48), by = rr.y + rr.h - px(16) - bh;
    const double bw = pill_width(bk, 20, 24), ew = pill_width(exp, 20, 24);
    const RectF bk_r{rr.x + rr.w - px(20) - bw, by, bw, bh};
    const RectF exp_r{bk_r.x - px(10) - ew, by, ew, bh};
    const bool can_export = s.has_data;
    if (fire(ri, 0, pill_button(exp_r, exp, ButtonKind::Secondary, focus_export, can_export, 20)) && can_export) todo = {SavesDo::Export, rec.id};
    if (fire(ri, 1, pill_button(bk_r, bk, ButtonKind::Secondary, focus_backups, true, 20))) todo = {SavesDo::Backups, rec.id};
}

void HostApp::import_n64(int game_index, const std::filesystem::path& file) {
    if (game_index < 0 || game_index >= (int)m_games.size()) return;
    const app::InstalledGame& game = m_games[game_index];
    std::string err;
    std::filesystem::path backup;
    const auto r = m_library->import_own_save(game.game.id, file, {}, &err, &backup);
    if (r == app::SaveEdit::Ok) {
        g_ui.play(Sfx::Seat);
        show_toast(tr(Str::SvN64Imported));
        m_sv_focus_save = m_library->cartridge_save(game.game.id);
        PV_LOG("save of %s imported from %s%s", game.game.id.c_str(), platform::path_utf8(file).c_str(),
               backup.empty() ? " (there was none before)" : (", the one before kept as " + platform::path_utf8(backup.filename())).c_str());
        return;
    }
    if (r == app::SaveEdit::WrongSize || r == app::SaveEdit::WrongGame || r == app::SaveEdit::BadChecksum || r == app::SaveEdit::Unreadable) {
        PV_LOG("import of %s refused: %s", platform::path_utf8(file).c_str(), err.c_str());
        std::error_code ec;
        const auto size = std::filesystem::file_size(file, ec);
        const String why = r == app::SaveEdit::WrongSize     ? fill_first(tr(Str::SvN64ImportWrongSize), Format(ec ? 0 : (uint64)size))
                           : r == app::SaveEdit::WrongGame   ? tr(Str::SvN64ImportNoFlash)
                           : r == app::SaveEdit::BadChecksum ? tr(Str::SvN64ImportOrder)
                                                             : tr(Str::SvImportUnreadable);
        open_notice(tr(Str::TabSaves), tr(Str::SvImportFailedTitle), why);
        return;
    }
    saves_edit_failed(r, err);
}

void HostApp::export_gci(const std::string& save_id, std::filesystem::path p) {
    if (!p.has_extension()) p += ".gci";
    std::string err;
    const auto r = m_library->export_save(save_id, p, &err);
    if (r == app::SaveEdit::Ok) {
        g_ui.play(Sfx::Tick);
        show_toast(fill_first(tr(Str::SvExported), u8(p.filename())));
        return;
    }
    PV_LOG("export of '%s' to %s failed: %s", save_id.c_str(), platform::path_utf8(p).c_str(), err.c_str());
    open_notice(tr(Str::TabSaves), tr(Str::SvExportFailedTitle), fill_first(tr(Str::SvExportFailedBody), u8(err.empty() ? std::string("-") : err)));
}

} // namespace pv::ui
