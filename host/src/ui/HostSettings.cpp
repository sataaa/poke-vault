// The Settings page.
#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"

namespace pv::ui {

namespace {

String u8(const std::string& s) { return Unicode::FromUTF8(s); }
String u8(const std::filesystem::path& p) { return Unicode::FromUTF8(platform::path_utf8(p)); }

// Fills the first "{}" only, for patterns with more than one.
String fill_first(const String& pattern, const String& arg) {
    const size_t at = pattern.indexOf(U"{}");
    if (at == String::npos) return pattern;
    return pattern.substr(0, at) + arg + pattern.substr(at + 2);
}

constexpr int kRowProfile = 0, kRowTheme = 1, kRowSounds = 2, kRowAnims = 3, kRowAppVolume = 4,
              kRowSaves = 5, kRowRoms = 6, kRowBios = 7, kRowRuntime = 8, kRowAchievements = 9, kRowController = 10, kRowShowControls = 11, kRowFullscreen = 12, kRowSgbBorder = 13, kRowMapFirst = 14,
              kRowReset = kRowMapFirst + app::kGbButtonCount, kRowCount = kRowReset + 1;
static_assert(kRowRuntime == HostApp::kSettingsRuntimeRow);
static_assert(kRowAchievements == HostApp::kSettingsAchievementsRow);

const String& button_name(int i) {
    static constexpr Str names[app::kGbButtonCount] = {Str::BtnA,     Str::BtnB,    Str::BtnSelect, Str::BtnStart,
                                                       Str::BtnRight, Str::BtnLeft, Str::BtnUp,     Str::BtnDown};
    return tr(names[i]);
}

} // namespace

// Key caps that are words come from the string table; letters, digits, F-keys,
// arrows and punctuation are shown as the app layer spells them.
String key_label(int c) {
    switch (c) {
    case 0x08: return tr(Str::KeyBackspace);
    case 0x09: return tr(Str::KeyTab);
    case 0x0D: return tr(Str::KeyEnter);
    case 0x10: return tr(Str::KeyShift);
    case 0x11: return tr(Str::KeyCtrl);
    case 0x12: return tr(Str::KeyAlt);
    case 0x14: return tr(Str::KeyCapsLock);
    case 0x1B: return tr(Str::KeyEsc);
    case 0x20: return tr(Str::KeySpace);
    case 0x21: return tr(Str::KeyPageUp);
    case 0x22: return tr(Str::KeyPageDown);
    case 0x23: return tr(Str::KeyEnd);
    case 0x24: return tr(Str::KeyHome);
    case 0x2D: return tr(Str::KeyInsert);
    case 0x2E: return tr(Str::KeyDelete);
    case 0xA0: return tr(Str::KeyLeftShift);
    case 0xA1: return tr(Str::KeyRightShift);
    case 0xA2: return tr(Str::KeyLeftCtrl);
    case 0xA3: return tr(Str::KeyRightCtrl);
    case 0xA4: return tr(Str::KeyLeftAlt);
    case 0xA5: return tr(Str::KeyRightAlt);
    default: break;
    }
    if (c >= 0x60 && c <= 0x69) return tr(Str::KeyNum).replaced(U"{}", Format(c - 0x60));
    const std::string n = app::key_name(c);
    if (n.rfind("Key ", 0) == 0) return tr(Str::KeyCode).replaced(U"{}", u8(n.substr(4))); // unnamed key: its hex code
    return u8(n);
}

String pad_label(app::ControllerKind kind, int c) {
    if (c == app::kNoBinding) return u8(app::pad_button_name(kind, c));
    if (kind == app::ControllerKind::Generic) return tr(Str::PadButton).replaced(U"{}", Format(c + 1));
    switch (c) {
    case app::xi::DpadUp: return tr(Str::PadDpad).replaced(U"{}", U"↑");
    case app::xi::DpadDown: return tr(Str::PadDpad).replaced(U"{}", U"↓");
    case app::xi::DpadLeft: return tr(Str::PadDpad).replaced(U"{}", U"←");
    case app::xi::DpadRight: return tr(Str::PadDpad).replaced(U"{}", U"→");
    case app::xi::Start: return tr(Str::PadMenu);
    case app::xi::Back: return tr(Str::PadView);
    case app::xi::LThumb: return tr(Str::PadLStick);
    case app::xi::RThumb: return tr(Str::PadRStick);
    case app::xi::LShoulder: case app::xi::RShoulder: case app::xi::A: case app::xi::B: case app::xi::X:
    case app::xi::Y: return u8(app::pad_button_name(kind, c)); // LB, RB, A, B, X, Y
    default: return tr(Str::PadButton).replaced(U"{}", Format(c));
    }
}

namespace {

// A text field pill; shows the live text plus any IME composition while editing.
void text_field(const RectF& r, const String& value, bool editing, const String& edit_text, bool focused) {
    const Theme& t = T();
    RoundRect rr = r.rounded(r.h / 2);
    rr.draw(t.surface_alt);
    const double max_w = r.w - px(40);
    if (editing) {
        const String shown = edit_text + TextInput::GetEditingText();
        const RectF tr2 = text_fit(shown, 22, 14, Vec2{r.x + px(20), r.center().y}, max_w, t.ink);
        if (Periodic::Square0_1(1s)) RectF{tr2.x + tr2.w + px(2), r.center().y - px(14), px(2), px(28)}.draw(t.ink);
        focus_ring(rr);
    } else {
        text_fit(value, 22, 14, Vec2{r.x + px(20), r.center().y}, max_w, t.ink);
        if (focused) focus_ring(rr);
    }
    if (hovered(r)) Cursor::RequestStyle(CursorStyle::IBeam);
}

} // namespace

void HostApp::move_saves_to(const std::filesystem::path& target) {
    const std::filesystem::path from = m_library->saves_folder();
    app::SavesMove mv;
    std::string err;
    // The new folder is recorded in config.json once the files are in place;
    // the move is undone if that cannot be written.
    auto store = [&]() {
        app::Config c = m_cfg;
        c.saves_dir = platform::path_utf8(target.lexically_normal());
        std::string e;
        if (!app::save_config(m_paths.config(), c, &e)) {
            PV_LOG("cannot save config.json: %s", e.c_str());
            return false;
        }
        m_cfg = c;
        return true;
    };
    if (!m_library->move_saves(target, store, &mv, &err)) {
        PV_LOG("saves not moved to %s: %s", platform::path_utf8(target).c_str(), err.c_str());
        if (mv.busy) {
            m_set_message = tr(Str::SavesFolderBusy);
            m_set_message_t = 0;
            m_set_message_ok = false;
            g_ui.play(Sfx::Error);
            return;
        }
        open_notice(tr(Str::SavesMovedKicker), tr(Str::SavesMoveFailedTitle),
                    fill_first(fill_first(tr(Str::SavesMoveFailedBody), u8(from)), u8(err)));
        return;
    }
    if (mv.same_folder) {
        m_set_message = tr(Str::SavesSameFolder);
        m_set_message_t = 0;
        m_set_message_ok = true;
        return;
    }
    for (const auto& p : mv.left_behind) PV_LOG("old save left behind (could not delete): %s", platform::path_utf8(p).c_str());
    const String where = u8(m_library->saves_folder());
    String body = mv.moved > 0 ? fill_first(fill_first(tr(Str::SavesMovedBody), Format(mv.moved)), where)
                               : fill_first(tr(Str::SavesMovedNone), where);
    if (!mv.backups.empty()) {
        String names;
        for (const auto& b : mv.backups) names += (names.isEmpty() ? U"" : U"\n") + u8(b.filename());
        body += U"\n\n" + fill_first(tr(Str::SavesMovedBackups), names);
    }
    open_notice(tr(Str::SavesMovedKicker), tr(Str::SavesMovedTitle), body);
}

String HostApp::gentle_bind_message(app::BindResult r, app::GbButton other) const {
    switch (r) {
    case app::BindResult::Reserved: return tr(Str::BindReserved);
    case app::BindResult::Duplicate: return tr(Str::BindDuplicate).replaced(U"{}", button_name((int)other));
    case app::BindResult::Invalid: return tr(Str::BindInvalid);
    default: return tr(Str::SetSaved);
    }
}

void HostApp::draw_settings() {
    const Theme& t = T();
    const RectF area = content_area();
    const double W = page_w();
    const double x0 = std::round((W - px(1344)) / 2);
    const double col_w = px(640);
    // The page scrolls (shared scroller) when it is taller than the window leaves room for;
    // a page that fits does not move, so its controls stay plain clicks.
    const double view_h = area.h / px(1);
    const double page_max = std::max(0.0, m_set_content_h - view_h);
    m_set_sc.update(area, page_max, Axis::Y, 76 + 12, m_modal == Modal::None && !m_dex_open && page_max > 0);
    const double top = area.y - px(m_set_sc.offset());
    const bool keys = m_zone == Zone::Content && page_has_keys() && Scene::FrameCount() != m_keys_used_frame;
    const bool editing = m_edit != Edit::None;
    const bool capturing = m_capture_row >= 0;

    // The controller whose buttons the table shows and captures.
    app::ControllerKind pad_kind = app::ControllerKind::XInput;
    int pad_index = -1;
    if (m_cfg.controller.index >= 0) {
        pad_kind = m_cfg.controller.kind;
        pad_index = m_cfg.controller.index;
    } else if (!m_controllers.empty()) {
        pad_kind = m_controllers[0].kind;
        pad_index = m_controllers[0].index;
    }

    auto message = [&](const String& s, bool ok) {
        m_set_message = s;
        m_set_message_t = 0;
        m_set_message_ok = ok;
        if (!ok) g_ui.play(Sfx::Error); // a soft "not that one" for rejected input
    };
    auto changed = [&]() {
        save_config();
        apply_theme_and_sound_prefs();
    };
    auto begin_edit = [&](Edit e) {
        m_edit = e;
        m_edit_text = e == Edit::ProfileName ? u8(m_cfg.profile_name) : u8(m_library->saves_folder());
        m_set_focus = e == Edit::ProfileName ? kRowProfile : kRowSaves;
    };
    auto commit_edit = [&]() {
        if (m_edit == Edit::ProfileName) {
            std::string name;
            auto check = app::check_profile_name(m_edit_text.toUTF8(), &name);
            if (check == app::NameCheck::Empty) return message(tr(Str::NameEmpty), false);
            if (check == app::NameCheck::TooLong) return message(tr(Str::NameTooLong), false);
            m_cfg.profile_name = name;
        } else if (m_edit == Edit::SavesFolder) {
            const String dir = m_edit_text.trimmed();
            if (dir.isEmpty()) return message(tr(Str::SavesFolderEmpty), false);
            const std::filesystem::path target = platform::path_from_utf8(dir.toUTF8());
            if (!target.is_absolute()) return message(tr(Str::SavesFolderNotFull), false);
            if (running()) return message(tr(Str::SavesFolderBusy), false);
            m_edit = Edit::None;
            move_saves_to(target);
            return;
        }
        m_edit = Edit::None;
        changed();
        message(tr(Str::SetSaved), true);
    };
    auto start_capture = [&](int row, int col) {
        if (col == 1 && pad_index < 0) return message(tr(Str::BindChooseController), false);
        m_capture_row = row;
        m_capture_col = col;
        m_set_focus = kRowMapFirst + row;
        m_set_col = col;
        m_set_message_t = -1;
        m_capture_armed_frame = Scene::FrameCount();
        g_ui.play(Sfx::Tick);
    };

    // --- text editing and capture own the keyboard
    if (editing) {
        TextInput::UpdateText(m_edit_text, TextInputMode::AllowBackSpaceDelete);
        if (m_edit == Edit::ProfileName && m_edit_text.size() > app::kProfileNameMax)
            m_edit_text.resize(app::kProfileNameMax);
        if (nav_enter() && TextInput::GetEditingText().isEmpty()) commit_edit();
        else if (nav_back()) m_edit = Edit::None;
    } else if (capturing && Scene::FrameCount() > m_capture_armed_frame) {
        const auto button = (app::GbButton)m_capture_row;
        if (nav_back()) {
            m_capture_row = -1;
        } else if (m_capture_col == 0) {
            for (int code = 0x08; code <= 0xFE; code++) {
                if (code == 0x1B || !Input{InputDeviceType::Keyboard, (uint8)code}.down()) continue;
                auto before = m_cfg.bindings;
                auto r = app::try_bind_key(m_cfg.bindings, button, code);
                app::GbButton other = button;
                for (int i = 0; i < app::kGbButtonCount; i++)
                    if (before.key[i] == code && i != m_capture_row) other = (app::GbButton)i;
                message(gentle_bind_message(r, other), r == app::BindResult::Ok);
                if (r == app::BindResult::Ok) changed();
                m_capture_row = -1;
                break;
            }
        } else {
            std::vector<int> held;
            if (pad_kind == app::ControllerKind::XInput) {
                const auto& x = XInput((size_t)pad_index);
                const std::pair<int, Input> map[] = {
                    {app::xi::DpadUp, x.buttonUp},       {app::xi::DpadDown, x.buttonDown},
                    {app::xi::DpadLeft, x.buttonLeft},   {app::xi::DpadRight, x.buttonRight},
                    {app::xi::Start, x.buttonStart},     {app::xi::Back, x.buttonBack},
                    {app::xi::LThumb, x.buttonLThumb},   {app::xi::RThumb, x.buttonRThumb},
                    {app::xi::LShoulder, x.buttonLB},    {app::xi::RShoulder, x.buttonRB},
                    {app::xi::A, x.buttonA},             {app::xi::B, x.buttonB},
                    {app::xi::X, x.buttonX},             {app::xi::Y, x.buttonY},
                };
                for (const auto& [code, in] : map)
                    if (in.down()) held.push_back(code);
            } else {
                const auto& gp = Gamepad((size_t)pad_index);
                for (size_t b = 0; b < gp.buttons.size(); b++)
                    if (gp.buttons[b].down()) held.push_back((int)b);
            }
            if (!held.empty()) {
                const int code = held[0];
                auto before = m_cfg.bindings;
                auto r = app::try_bind_pad(m_cfg.bindings, pad_kind, button, code);
                app::GbButton other = button;
                for (int i = 0; i < app::kGbButtonCount; i++)
                    if (before.pad(pad_kind)[i] == code && i != m_capture_row) other = (app::GbButton)i;
                message(gentle_bind_message(r, other), r == app::BindResult::Ok);
                if (r == app::BindResult::Ok) changed();
                m_capture_row = -1;
            }
        }
    }

    // --- keyboard navigation between rows
    int activate = -1, adjust = 0;
    if (keys && !editing && !capturing) {
        if (nav_up()) {
            if (m_set_focus == 0 || m_set_focus == kRowController) {
                m_zone = Zone::Tabs;
                m_tab_focus = (int)m_tab;
            } else {
                m_set_focus--;
            }
        }
        if (nav_down()) m_set_focus = std::min(kRowCount - 1, m_set_focus + 1);
        if (nav_left()) adjust = -1;
        if (nav_right()) adjust = 1;
        if (nav_enter() || key_space()) activate = m_set_focus;
    }
    auto focus = [&](int row) { return keys && m_set_focus == row && !editing; };
    // Home/End: the first and the last row.
    if (keys && !editing && !capturing) {
        if (KeyHome.down()) m_set_focus = 0;
        if (KeyEnd.down()) m_set_focus = kRowCount - 1;
    }
    // A row the keys reach comes fully into view (its place as drawn last frame).
    if (m_set_focus != m_set_seen && m_set_focus >= 0 && m_set_focus < kRowCount && m_set_spans[m_set_focus].second > 0) {
        m_set_sc.s.bring_into_view(m_set_spans[m_set_focus].first, m_set_spans[m_set_focus].second, view_h, 16, g_ui.animations);
        m_set_seen = m_set_focus;
    }
    // Where each row is, in the page (reference pixels from its top).
    double bottom = 0;
    auto mark = [&](int id, const RectF& r) {
        const double y0 = (r.y - top) / px(1), y1 = (r.y + r.h - top) / px(1);
        if (id >= 0 && id < kRowCount) m_set_spans[id] = {y0, y1};
        bottom = std::max(bottom, y1);
    };
    const Rect old_clip = Graphics2D::GetScissorRect();
    const ScopedRenderStates2D clip_state{RasterizerState::SolidCullNoneScissor};
    Graphics2D::SetScissorRect(area.asRect());

    // --- heading
    text(tr(Str::SettingsHeading), 32, Vec2{x0, top + px(30)}, t.ink);

    // --- General column
    const double row_h = px(76), gap = px(12);
    double y = top + px(96);
    text(tr(Str::SettingsGeneral), 26, Vec2{x0, y}, t.ink_muted);
    y += px(46);
    auto row = [&](double yy, const String& label, int id) {
        const RectF r{x0, yy, col_w, row_h};
        mark(id, r);
        if (m_opts.settings_walk && id >= 0 && id < kRowCount && !m_set_named[(size_t)id]) { // for the window check
            m_set_named[(size_t)id] = true;
            PV_LOG("settings row %d: %s", id, label.toUTF8().c_str());
        }
        RoundRect rr = r.rounded(px(18));
        rr.drawShadow(Vec2{0, px(4)}, px(14), 0, t.shadow);
        rr.draw(t.surface);
        text_left_center(label, 24, Vec2{r.x + px(24), r.center().y}, t.ink);
        return r;
    };

    // Profile name
    {
        const RectF r = row(y, tr(Str::SetProfileName), kRowProfile);
        const RectF f{r.x + r.w - px(24 + 300), r.center().y - px(26), px(300), px(52)};
        text_field(f, u8(m_cfg.profile_name), m_edit == Edit::ProfileName, m_edit_text, focus(kRowProfile));
        if (clicked(f) || activate == kRowProfile) {
            if (m_edit == Edit::ProfileName) commit_edit();
            else begin_edit(Edit::ProfileName);
        }
        y += row_h + gap;
    }
    // Theme
    {
        const RectF r = row(y, tr(Str::SetTheme), kRowTheme);
        const double cw = px(178), ch = px(48);
        const RectF ultra{r.x + r.w - px(24) - cw, r.center().y - ch / 2, cw, ch};
        const RectF poke{ultra.x - px(12) - cw, ultra.y, cw, ch};
        const bool is_ultra = m_cfg.theme == "ultraball";
        bool pick_poke = chip(poke, U"", !is_ultra, focus(kRowTheme) && !is_ultra);
        ball_icon(Vec2{poke.x + px(26), poke.center().y}, px(11), ball::red);
        text_left_center(tr(Str::ThemePokeBall), 20, Vec2{poke.x + px(44), poke.center().y}, !is_ultra ? t.band_ink : t.ink);
        bool pick_ultra = chip(ultra, U"", is_ultra, focus(kRowTheme) && is_ultra);
        ultra_ball_icon(Vec2{ultra.x + px(26), ultra.center().y}, px(11));
        text_left_center(tr(Str::ThemeUltraBall), 20, Vec2{ultra.x + px(44), ultra.center().y}, is_ultra ? t.band_ink : t.ink);
        if (focus(kRowTheme) && (adjust != 0 || activate == kRowTheme)) (is_ultra ? pick_poke : pick_ultra) = true;
        if ((pick_poke && is_ultra) || (pick_ultra && !is_ultra)) {
            m_cfg.theme = pick_ultra ? "ultraball" : "pokeball";
            changed();
            g_ui.play(Sfx::Tick);
        }
        y += row_h + gap;
    }
    // UI sounds / Animations
    for (int which = 0; which < 2; which++) {
        const int id = which == 0 ? kRowSounds : kRowAnims;
        bool& value = which == 0 ? m_cfg.ui_sounds : m_cfg.animations;
        const RectF r = row(y, tr(which == 0 ? Str::SetUiSounds : Str::SetAnimations), id);
        const RectF sw{r.x + r.w - px(24 + 64), r.center().y - px(18), px(64), px(36)};
        text_right_center(value ? tr(Str::On) : tr(Str::Off), 20, Vec2{sw.x - px(14), r.center().y}, t.ink_muted);
        bool hit = toggle_switch(sw, value, focus(id));
        if (focus(id) && (activate == id || adjust != 0)) hit = true;
        if (hit) {
            value = !value;
            changed();
            g_ui.play(Sfx::Tick);
        }
        y += row_h + gap;
    }
    // Volumes
    {
        const RectF r = row(y, tr(Str::SetAppVolume), kRowAppVolume);
        const RectF sr{r.x + r.w - px(24 + 56 + 260), r.y, px(260), r.h};
        text_right_center(Format(m_cfg.app_volume), 22, Vec2{r.x + r.w - px(24), r.center().y}, t.ink);
        const bool was_drag = m_drag_app_volume;
        int value = m_cfg.app_volume;
        if (slider(sr, value, focus(kRowAppVolume), m_drag_app_volume)) set_app_volume(value);
        if (focus(kRowAppVolume) && adjust != 0) {
            set_app_volume(value + adjust * 5);
            save_config();
            g_ui.play(Sfx::Tick);
        }
        if (was_drag && !m_drag_app_volume) save_config();
        if (m_drag_app_volume) m_set_sc.disarm();
        y += row_h + gap;
    }
    // Saves folder: changing it moves the saves there
    {
        const RectF r = row(y, tr(Str::SetSavesFolder), kRowSaves);
        const RectF f{r.x + px(200), r.center().y - px(26), r.w - px(200 + 24), px(52)};
        text_field(f, u8(m_library->saves_folder()), m_edit == Edit::SavesFolder, m_edit_text, focus(kRowSaves));
        if (clicked(f) || activate == kRowSaves) {
            if (m_edit == Edit::SavesFolder) commit_edit();
            else begin_edit(Edit::SavesFolder);
        }
        y += row_h + gap;
    }
    // ROMs folder: where the games are read from; Choose… opens the Windows folder picker
    {
        const RectF r = row(y, tr(Str::SetRomsFolder), kRowRoms);
        const String choose = tr(Str::SetChoose);
        const double bw = pill_width(choose, 20, 26);
        const RectF cb{r.x + r.w - px(24) - bw, r.center().y - px(26), bw, px(52)};
        const double tx = r.x + px(200), tw = cb.x - px(16) - tx;
        if (m_rv.scanning && m_rv.chosen)
            text_fit(tr(Str::RomsLooking).replaced(U"{0}", Format(m_rv.seen)).replaced(U"{1}", Format(m_rv.total)), 20, 13,
                     Vec2{tx, r.center().y}, tw, t.ink_muted);
        else if (m_rv.folder.empty()) text_fit(tr(Str::RomsNotChosen), 20, 13, Vec2{tx, r.center().y}, tw, t.ink_muted);
        else if (m_rv.missing)
            text_fit(tr(Str::RomsFolderNotFound) + U": " + u8(m_rv.folder), 20, 13, Vec2{tx, r.center().y}, tw, t.warning_text);
        else text_fit(u8(m_rv.folder), 20, 13, Vec2{tx, r.center().y}, tw, t.ink);
        if (pill_button(cb, choose, ButtonKind::Secondary, focus(kRowRoms), true, 20) || activate == kRowRoms) pick_roms_folder();
        y += row_h + gap;
    }
    // Game Boy Advance BIOS: the player's own, for a GameCube game's Game Boy Advance; found in the
    // ROMs folder, or chosen here once
    // The state on its own line under the name, wrapped so that all of it shows (a long path too).
    {
        using S = BiosLook::State;
        const BiosLook& look = gba_bios_look();
        String note;
        ColorF ink = t.ink;
        switch (look.state) {
        case S::Chosen: note = fill_first(tr(Str::SetGbaBiosChosen), u8(m_cfg.gba_bios)); break;
        case S::ChosenMissing: note = fill_first(tr(Str::SetGbaBiosMissing), u8(m_cfg.gba_bios)), ink = t.danger; break;
        case S::ChosenWrong: note = fill_first(tr(Str::SetGbaBiosNotBios), u8(m_cfg.gba_bios)), ink = t.danger; break;
        case S::Found: note = fill_first(tr(Str::SetGbaBiosFound), u8(look.found_path)); break;
        case S::None: note = tr(Str::SetGbaBiosNone), ink = t.ink_muted; break;
        }
        const String choose = tr(Str::SetGbaBiosChoose);
        const double bw = pill_width(choose, 20, 26);
        const double nx = x0 + px(24), nw = col_w - px(24) - bw - px(24 + 16);
        const double note_h = text_box_height(note, 18, nw);
        const double h = std::max(row_h, px(20) + px(32) + px(6) + note_h + px(18));
        const RectF r{x0, y, col_w, h};
        mark(kRowBios, r);
        if (m_opts.settings_walk && !m_set_named[(size_t)kRowBios]) {
            m_set_named[(size_t)kRowBios] = true;
            PV_LOG("settings row %d: %s", kRowBios, tr(Str::SetGbaBios).toUTF8().c_str());
        }
        RoundRect rr = r.rounded(px(18));
        rr.drawShadow(Vec2{0, px(4)}, px(14), 0, t.shadow);
        rr.draw(t.surface);
        text_left_center(tr(Str::SetGbaBios), 24, Vec2{nx, r.y + px(20 + 16)}, t.ink);
        const RectF nb{nx, r.y + px(20 + 32 + 6), nw, note_h + px(2)};
        text_box(note, 18, nb, ink);
        if (m_opts.data_dir) { // for the checks: the whole note, and in how many lines
            const int lines = (int)std::lround(note_h / g_ui.font().height(px(18)));
            const std::string said = "settings: Game Boy Advance BIOS note '" + note.toUTF8() + "' in " + std::to_string(lines) +
                                     (lines == 1 ? " line" : " lines") + " under its name, " + std::to_string((int)nb.w) + " px wide";
            if (said != m_bios_note_logged) PV_LOG("%s", (m_bios_note_logged = said).c_str());
        }
        const RectF cb{r.x + r.w - px(24) - bw, r.center().y - px(26), bw, px(52)};
        if (pill_button(cb, choose, ButtonKind::Secondary, focus(kRowBios), true, 20) || activate == kRowBios) choose_gba_bios();
        y += h + gap;
    }
    // Game runtime: its status, and the page that manages it
    {
        const RectF r = row(y, tr(Str::SetGameRuntime), kRowRuntime);
        const String open = tr(Str::SetOpen);
        const RectF ob{r.x + r.w - px(24) - pill_width(open, 20, 26), r.center().y - px(26), pill_width(open, 20, 26), px(52)};
        String state;
        bool ok = false;
        if (m_rt.state == app::RuntimeState::Busy || m_rt.state == app::RuntimeState::Paused)
            state = U"{} %"_fmt(app::runtime_percent(m_rt));
        else if (runtime_ready()) state = U"✓ " + u8(m_runtime->pins().version), ok = true;
        else if (m_rt.installed_set > 0) state = tr(Str::RtPillDamaged);
        else state = tr(Str::RtPillMissing);
        const double sw = pill_width(state, 18, 18);
        const RectF sp{ob.x - px(16) - sw, r.center().y - px(20), sw, px(40)};
        sp.rounded(sp.h / 2).draw(with_alpha(ok ? t.success : t.warning, ok ? 0.14 : 0.16));
        text_center(state, 18, sp.center(), ok ? t.success_text : t.warning_text);
        if (pill_button(ob, open, ButtonKind::Secondary, focus(kRowRuntime), true, 20) || activate == kRowRuntime) {
            g_ui.play(Sfx::Tick);
            open_runtime_page();
        }
        y += row_h + gap;
    }
    // RetroAchievements: signed in or not; Open goes to its block on the Game runtime page
    {
        const RectF r = row(y, tr(Str::RaRow), kRowAchievements);
        const String open = tr(Str::SetOpen);
        const RectF ob{r.x + r.w - px(24) - pill_width(open, 20, 26), r.center().y - px(26), pill_width(open, 20, 26), px(52)};
        const bool on = m_ra.has_value();
        const bool refused = on && m_ra_refused; // the saved sign-in was not accepted: signed in again from the page
        const String state = refused ? tr(Str::RaSignInAgain) : on ? U"✓ " + u8(m_ra->user) : tr(Str::RaPillOff);
        const double sw = pill_width(state, 18, 18);
        const RectF sp{ob.x - px(16) - sw, r.center().y - px(20), sw, px(40)};
        sp.rounded(sp.h / 2).draw(refused ? with_alpha(t.warning, 0.16) : on ? with_alpha(t.success, 0.14) : with_alpha(t.ink_muted, 0.12));
        text_center(state, 18, sp.center(), refused ? t.warning_text : on ? t.success_text : t.ink_muted);
        if (pill_button(ob, open, ButtonKind::Secondary, focus(kRowAchievements), true, 20) || activate == kRowAchievements) {
            g_ui.play(Sfx::Tick);
            m_rt_at_ra = true;
            m_rt_return_row = kRowAchievements;
            open_runtime_page();
        }
        y += row_h + gap;
        // The edit hint, and the licences of OpenSiv3D and the libraries it bundles (they open in the browser).
        const String lic = tr(Str::Licences);
        const RectF lb{x0 + col_w - pill_width(lic, 20, 28), y, pill_width(lic, 20, 28), px(52)};
        text_fit(tr(Str::EditHint), 17, 13, Vec2{x0 + px(8), lb.center().y}, lb.x - x0 - px(24), t.ink_muted);
        if (pill_button(lb, lic, ButtonKind::Secondary, false, true, 20)) LicenseManager::ShowInBrowser();
        mark(-1, lb);
    }

    // --- Controls column
    const double cx = x0 + col_w + px(64);
    y = top + px(96);
    text(tr(Str::SettingsControls), 26, Vec2{cx, y}, t.ink_muted);
    y += px(46);
    {
        const RectF r{cx, y, col_w, row_h};
        mark(kRowController, r);
        RoundRect rr = r.rounded(px(18));
        rr.drawShadow(Vec2{0, px(4)}, px(14), 0, t.shadow);
        rr.draw(t.surface);
        text_left_center(tr(Str::SetController), 24, Vec2{r.x + px(24), r.center().y}, t.ink);
        // Choices: Keyboard only, then every detected controller.
        struct Choice {
            String label;
            int index;
            app::ControllerKind kind;
        };
        std::vector<Choice> choices{{tr(Str::KeyboardOnly), -1, app::ControllerKind::XInput}};
        for (auto& c : m_controllers) choices.push_back({c.name, c.index, c.kind});
        int current = 0;
        for (size_t i = 1; i < choices.size(); i++)
            if (choices[i].index == m_cfg.controller.index && choices[i].kind == m_cfg.controller.kind) current = (int)i;
        double chx = r.x + px(170);
        const double avail = r.x + r.w - px(16) - chx;
        const double each = std::min(px(230), (avail - px(8) * (choices.size() - 1)) / choices.size());
        int pick = -1;
        for (size_t i = 0; i < choices.size(); i++) {
            const RectF c{chx, r.center().y - px(22), each, px(44)};
            RoundRect cr = c.rounded(c.h / 2);
            const bool on = (int)i == current;
            const Feel f = feel(c);
            const Transformer2D squeeze{press_squeeze(f, c.center())};
            cr.draw(on ? t.band : t.surface_alt);
            draw_feel(cr, f, on);
            text_fit(choices[i].label, 18, 12, Vec2{c.x + px(16), c.center().y}, c.w - px(32), on ? t.band_ink : t.ink);
            if (focus(kRowController) && on) focus_ring(cr);
            if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
            if (f.fired) pick = (int)i;
            chx += each + px(8);
        }
        if (focus(kRowController) && (adjust != 0 || activate == kRowController))
            pick = (current + (adjust < 0 ? -1 : 1) + (int)choices.size()) % (int)choices.size();
        if (pick >= 0 && pick != current) {
            m_cfg.controller.index = choices[pick].index;
            m_cfg.controller.kind = choices[pick].kind;
            m_cfg.controller.name = pick == 0 ? std::string() : choices[pick].label.toUTF8();
            save_config();
            g_ui.play(Sfx::Tick);
        }
        y += row_h + gap;
        if (m_controllers.empty()) {
            text(tr(Str::SetNoControllers), 17, Vec2{cx + px(8), y - px(6)}, t.ink_muted);
            y += px(24);
        }
    }
    // Show controls on screen: the key caps on the running games' buttons
    {
        const RectF r{cx, y, col_w, row_h};
        mark(kRowShowControls, r);
        if (m_opts.settings_walk && !m_set_named[(size_t)kRowShowControls]) { // for the window check
            m_set_named[(size_t)kRowShowControls] = true;
            PV_LOG("settings row %d: %s", kRowShowControls, tr(Str::SetShowControls).toUTF8().c_str());
        }
        RoundRect rr = r.rounded(px(18));
        rr.drawShadow(Vec2{0, px(4)}, px(14), 0, t.shadow);
        rr.draw(t.surface);
        text_left_center(tr(Str::SetShowControls), 24, Vec2{r.x + px(24), r.center().y}, t.ink);
        const RectF sw{r.x + r.w - px(24 + 64), r.center().y - px(18), px(64), px(36)};
        text_right_center(m_cfg.show_controls ? tr(Str::On) : tr(Str::Off), 20, Vec2{sw.x - px(14), r.center().y}, t.ink_muted);
        bool hit = toggle_switch(sw, m_cfg.show_controls, focus(kRowShowControls));
        if (focus(kRowShowControls) && (activate == kRowShowControls || adjust != 0)) hit = true;
        if (hit) {
            m_cfg.show_controls = !m_cfg.show_controls;
            PV_LOG("show controls on screen: %s", m_cfg.show_controls ? "on" : "off");
            changed();
            g_ui.play(Sfx::Tick);
        }
        y += row_h + gap;
    }
    // Fullscreen picture: a game shown alone at a whole multiple of its picture, or as large as fits
    {
        const RectF r{cx, y, col_w, row_h};
        mark(kRowFullscreen, r);
        if (m_opts.settings_walk && !m_set_named[(size_t)kRowFullscreen]) { // for the window check
            m_set_named[(size_t)kRowFullscreen] = true;
            PV_LOG("settings row %d: %s", kRowFullscreen, tr(Str::SetFullscreenPicture).toUTF8().c_str());
        }
        RoundRect rr = r.rounded(px(18));
        rr.drawShadow(Vec2{0, px(4)}, px(14), 0, t.shadow);
        rr.draw(t.surface);
        text_left_center(tr(Str::SetFullscreenPicture), 24, Vec2{r.x + px(24), r.center().y}, t.ink);
        const double ch = px(48);
        const double ww = std::max(px(120), text_width(tr(Str::FullscreenWhole), 20) + px(36));
        const double fw = std::max(px(96), text_width(tr(Str::FullscreenFit), 20) + px(36));
        const RectF whole{r.x + r.w - px(24) - ww, r.center().y - ch / 2, ww, ch};
        const RectF fit{whole.x - px(12) - fw, whole.y, fw, ch};
        const bool is_whole = m_cfg.fullscreen_whole;
        bool pick_fit = chip(fit, tr(Str::FullscreenFit), !is_whole, focus(kRowFullscreen) && !is_whole);
        bool pick_whole = chip(whole, tr(Str::FullscreenWhole), is_whole, focus(kRowFullscreen) && is_whole);
        // Left: Fit, Right: Whole-number (as the chips stand); Enter or Space switches.
        if (focus(kRowFullscreen)) {
            if (adjust < 0) pick_fit = true;
            if (adjust > 0) pick_whole = true;
            if (activate == kRowFullscreen) (is_whole ? pick_fit : pick_whole) = true;
        }
        if ((pick_fit && is_whole) || (pick_whole && !is_whole)) {
            set_fullscreen_whole(pick_whole, "Settings");
            g_ui.play(Sfx::Tick);
        }
        y += row_h + gap;
        text(tr(Str::SetFullscreenPictureNote), 17, Vec2{cx + px(8), y - px(6)}, t.ink_muted);
        y += px(24);
    }
    // Super Game Boy border: Red and Blue on mGBA with the border, or the colours alone (the Game
    // Boy's 160x144 picture); games started from now on
    {
        y += gap;
        const RectF r{cx, y, col_w, row_h};
        mark(kRowSgbBorder, r);
        if (m_opts.settings_walk && !m_set_named[(size_t)kRowSgbBorder]) { // for the window check
            m_set_named[(size_t)kRowSgbBorder] = true;
            PV_LOG("settings row %d: %s", kRowSgbBorder, tr(Str::SetSgbBorder).toUTF8().c_str());
        }
        RoundRect rr = r.rounded(px(18));
        rr.drawShadow(Vec2{0, px(4)}, px(14), 0, t.shadow);
        rr.draw(t.surface);
        text_left_center(tr(Str::SetSgbBorder), 24, Vec2{r.x + px(24), r.center().y}, t.ink);
        const double ch = px(48);
        const double hw = std::max(px(96), text_width(tr(Str::SgbBorderHide), 20) + px(36));
        const double sw = std::max(px(96), text_width(tr(Str::SgbBorderShow), 20) + px(36));
        const RectF hide{r.x + r.w - px(24) - hw, r.center().y - ch / 2, hw, ch};
        const RectF show{hide.x - px(12) - sw, hide.y, sw, ch};
        const bool shown = m_cfg.sgb_border;
        bool pick_show = chip(show, tr(Str::SgbBorderShow), shown, focus(kRowSgbBorder) && shown);
        bool pick_hide = chip(hide, tr(Str::SgbBorderHide), !shown, focus(kRowSgbBorder) && !shown);
        // Left: Show, Right: Hide (as the chips stand); Enter or Space switches.
        if (focus(kRowSgbBorder)) {
            if (adjust < 0) pick_show = true;
            if (adjust > 0) pick_hide = true;
            if (activate == kRowSgbBorder) (shown ? pick_hide : pick_show) = true;
        }
        if ((pick_show && !shown) || (pick_hide && shown)) {
            set_sgb_border(pick_show, "Settings");
            g_ui.play(Sfx::Tick);
        }
        y += row_h + gap;
        text(tr(Str::SetSgbBorderNote), 17, Vec2{cx + px(8), y - px(6)}, t.ink_muted);
        y += px(24);
    }
    // Mapping table
    {
        y += px(18);
        const double c1 = cx + px(24), c2 = cx + px(200), c3 = cx + px(420), cell_w = px(200);
        text(tr(Str::SetMapButton), 20, Vec2{c1, y}, t.ink_muted);
        text(tr(Str::SetMapKeyboard), 20, Vec2{c2, y}, t.ink_muted);
        text(tr(Str::SetMapController), 20, Vec2{c3, y}, t.ink_muted);
        y += px(34);
        const double mrow_h = px(52), mgap = px(8);
        for (int i = 0; i < app::kGbButtonCount; i++) {
            const int id = kRowMapFirst + i;
            const RectF r{cx, y, col_w, mrow_h};
            mark(id, r);
            r.rounded(px(18)).draw(t.surface);
            text_left_center(button_name(i), 22, Vec2{c1, r.center().y}, t.ink);
            for (int col = 0; col < 2; col++) {
                const RectF cell{col == 0 ? c2 : c3, r.y + px(5), cell_w, mrow_h - px(10)};
                RoundRect cr = cell.rounded(cell.h / 2);
                const bool cap = m_capture_row == i && m_capture_col == col;
                const Feel f = feel(cell);
                cr.draw(cap ? with_alpha(t.accent, 0.12) : t.surface_alt);
                draw_feel(cr, f, false);
                String label;
                if (cap) label = col == 0 ? tr(Str::SetPressKey) : tr(Str::SetPressButton);
                else if (col == 0) label = key_label(m_cfg.bindings.key[i]);
                else if (i >= 4 && m_cfg.bindings.pad(pad_kind)[i] == app::kNoBinding)
                    label = tr(Str::DpadOrStick); // directions always come from the hat and stick too
                else label = pad_label(pad_kind, m_cfg.bindings.pad(pad_kind)[i]);
                text_fit(label, 20, 13, Vec2{cell.x + px(18), cell.center().y}, cell.w - px(36),
                         cap ? t.accent_text : t.ink);
                if (cap || (focus(id) && m_set_col == col)) focus_ring(cr);
                if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
                if (f.fired) start_capture(i, col);
            }
            if (focus(id)) {
                if (adjust != 0) m_set_col = adjust < 0 ? 0 : 1;
                if (activate == id) start_capture(i, m_set_col);
            }
            y += mrow_h + mgap;
        }
    }
    // Reset + message
    {
        y += px(10);
        const String reset = tr(Str::SetResetDefaults);
        const RectF rb{cx, y, pill_width(reset, 22, 32), px(56)};
        mark(kRowReset, rb);
        if (pill_button(rb, reset, ButtonKind::Secondary, focus(kRowReset), true, 22) || activate == kRowReset) {
            m_cfg.bindings = app::default_bindings();
            save_config();
            message(tr(Str::SetSaved), true);
            g_ui.play(Sfx::Tick);
        }
        if (m_set_message_t >= 0 && m_set_message_t < 4.0) {
            text_box(m_set_message, 20, RectF{rb.x + rb.w + px(20), rb.y + px(4), col_w - rb.w - px(20), px(56)},
                     m_set_message_ok ? t.success_text : t.warning_text);
        }
    }
    Graphics2D::SetScissorRect(old_clip);
    m_set_content_h = bottom + 40;
    edge_fades(area, Axis::Y, m_set_sc.offset(), m_set_sc.s.max(), t.bg);

    // Test option --settings-walk: the focus goes through every row; host.log says whether each
    // one was fully visible once the page had brought it into view.
    if (m_opts.settings_walk) {
        m_set_walk_t += g_ui.dt;
        if (m_set_walk_t >= 0.4) {
            m_set_walk_t = 0;
            const auto [a, b] = m_set_spans[m_set_focus];
            const double shown_top = m_set_sc.offset(), shown_bottom = shown_top + view_h;
            const bool whole = a >= shown_top - 0.5 && b <= shown_bottom + 0.5;
            PV_LOG("settings walk %dx%d row %d %s (%.0f-%.0f in %.0f-%.0f)", page_w(), page_h(), m_set_focus,
                   whole ? "fully visible" : "cut off", a, b, shown_top, shown_bottom);
            m_set_focus = (m_set_focus + 1) % kRowCount;
            m_zone = Zone::Content;
        }
    }
}

} // namespace pv::ui
