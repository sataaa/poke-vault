// The Settings page.
#include "../app/PageLayout.hpp"
#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"

namespace pv::ui {

namespace {

namespace st = app::settings;
using Row = st::Row;

String category_name(st::Category c) {
    switch (c) {
    case st::Category::General: return tr(Str::SettingsGeneral);
    case st::Category::Display: return tr(Str::SetCatDisplay);
    case st::Category::Controls: return tr(Str::SettingsControls);
    case st::Category::Folders: return tr(Str::SetCatFolders);
    case st::Category::Runtime: return tr(Str::SetCatRuntime);
    case st::Category::Achievements: return tr(Str::RaRow);
    default: return U"";
    }
}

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

void HostApp::start_saves_move(const std::filesystem::path& target) {
    if (m_saves_copy) return;
    m_saves_copy = std::make_unique<SavesCopy>();
    m_saves_copy->target = target;
    m_saves_copy->work = std::async(std::launch::async, [this, c = m_saves_copy.get()] {
        m_library->copy_ahead(c->target, [c](int done, int total) {
            c->done = done;
            c->total = total;
            return !c->cancel.load();
        });
    });
    m_modal = Modal::MovingSaves;
    m_modal_t = 0;
    m_modal_focus = 0;
}

void HostApp::follow_saves_move() {
    if (!m_saves_copy) return;
    if (m_modal != Modal::MovingSaves) m_saves_copy->cancel = true; // Cancel, or Esc
    if (m_saves_copy->work.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    const std::unique_ptr<SavesCopy> c = std::move(m_saves_copy);
    if (c->cancel) {
        m_library->copy_ahead(c->target, [](int, int) { return false; }); // the last file may have been done already
        PV_LOG("move of the saves folder cancelled");
        return;
    }
    m_modal = Modal::None;
    const uint64 t0 = Time::GetMillisec();
    move_saves_to(c->target);
    PV_LOG("saves folder: %d file(s) copied ahead, then the move took %llu ms", c->total.load(), (unsigned long long)(Time::GetMillisec() - t0));
}

void HostApp::stop_saves_move() {
    if (!m_saves_copy) return;
    m_saves_copy->cancel = true;
    m_saves_copy->work.wait();
    m_library->copy_ahead(m_saves_copy->target, [](int, int) { return false; });
    m_saves_copy.reset();
}

void HostApp::draw_moving_saves(double scale) {
    const Theme& t = T();
    const RectF card{page_w() / 2 - px(410), page_h() / 2 - px(170), px(820), px(340)};
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    s3d::RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const RectF body = card_with_header(card, tr(Str::SavesMovedKicker), tr(Str::SavesMovingTitle), t.accent);
    const int total = m_saves_copy ? m_saves_copy->total.load() : 0, done = m_saves_copy ? m_saves_copy->done.load() : 0;
    if (total > 0)
        text(format_str(tr(Str::SavesMovingCount), {Format(done), Format(total)}), 24, Vec2{body.x + px(40), body.y + px(28)}, t.ink);
    const RectF bar{body.x + px(40), body.y + px(84), body.w - px(80), px(12)};
    bar.rounded(px(6)).draw(t.surface_alt);
    if (total > 0 && done > 0) RectF{bar.pos, bar.w * done / total, bar.h}.rounded(px(6)).draw(t.accent);
    const String cancel = tr(Str::Cancel);
    const double cw = std::max(pill_width(cancel, 24, 40), px(160));
    const RectF cr{card.x + card.w - px(40) - cw, card.y + card.h - px(32 + 68), cw, px(68)};
    // Not in the first frame: the Enter that confirmed the folder must not cancel at once.
    if (pill_button(cr, cancel, ButtonKind::Secondary, true) || (m_modal_t > 0 && nav_enter())) m_modal = Modal::None;
}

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
    const bool ok = m_library->move_saves(target, store, &mv, &err);
    if (!ok) PV_LOG("saves not moved to %s: %s", platform::path_utf8(target).c_str(), err.c_str());
    for (const auto& p : mv.left_behind) PV_LOG("old save left behind (could not delete): %s", platform::path_utf8(p).c_str());
    const app::savespage::MoveReport told = app::savespage::move_report(ok, mv);
    using Said = app::savespage::MoveSaid;
    if (told.said == Said::Busy) return settings_message(tr(Str::SavesFolderBusy), false);
    if (told.said == Said::SameFolder) return settings_message(tr(Str::SavesSameFolder), true);
    if (told.said == Said::NotMoved)
        return open_notice(tr(Str::SavesMovedKicker), tr(Str::SavesMoveFailedTitle),
                           fill_first(fill_first(tr(Str::SavesMoveFailedBody), u8(from)), u8(err)));
    Array<String> rows;
    for (const auto& r : told.rows)
        rows << (told.said == Said::Moved ? u8(r.file)
                 : r.was.empty()          ? fill_first(tr(Str::SavesMoveCopyLeft), u8(r.file))
                                          : tr(Str::SavesMoveStillRenamed).replaced(U"{0}", u8(r.file)).replaced(U"{1}", u8(r.was)));
    if (told.more > 0) rows << fill_first(tr(Str::SavesMoveAndMore), Format(told.more));
    const String list = rows.join(U"\n", U"", U"");
    if (told.said == Said::NotUndone)
        return open_notice(tr(Str::SavesMovedKicker), tr(Str::SavesMoveFailedTitle),
                           fill_first(fill_first(fill_first(tr(Str::SavesMoveNotUndone), u8(from)), u8(target)), list));
    const String where = u8(m_library->saves_folder());
    String body = mv.moved > 0 ? fill_first(fill_first(tr(Str::SavesMovedBody), Format(mv.moved)), where)
                               : fill_first(tr(Str::SavesMovedNone), where);
    if (told.old_left > 0)
        body += U"\n\n" + fill_first(fill_first(tr(Str::SavesMoveOldLeft), Format(told.old_left)), u8(from));
    if (!rows.isEmpty()) body += U"\n\n" + fill_first(tr(Str::SavesMovedBackups), list); // last: it may be long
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

void HostApp::open_settings(st::Category c, const char* how, bool at_account) {
    if (m_tab != Tab::Settings) switch_tab(Tab::Settings);
    set_settings_category(c, how);
    m_set_nav.in_pane = true; // the keys on its settings
    m_set_nav.row = 0;
    m_rt_focus = 0;
    m_set_at_account = at_account && c == st::Category::Achievements;
    m_zone = Zone::Content;
}

void HostApp::open_runtime_page() { open_settings(st::Category::Runtime, "Game runtime"); }

void HostApp::set_settings_category(st::Category c, const char* how) {
    if (c == m_set_nav.category) return;
    m_set_nav.category = c;
    m_set_nav.row = 0;
    m_rt_focus = 0;
    m_set_seen = -1;
    m_set_content_h = 0;
    m_set_cat_t = 0;
    m_set_sc.s.jump(0);
    m_edit = Edit::None;
    m_capture_row = -1;
    if (c == st::Category::Runtime) {
        m_rt_check_done = false;
        if (m_fw) m_fw->refresh(); // rules may have changed outside the app
    }
    PV_LOG("settings: %s shown (%s)", st::category_id(c), how);
}

// The BIOS row: the player's own Game Boy Advance BIOS, for a GameCube game's Game Boy Advance; found
// in the ROMs folder, or chosen here once. The state on its own line under the name, wrapped so that
// all of it shows (a long path too). Under it, the Nintendo DS's (found in the ROMs folder only).
double HostApp::draw_bios_row(double x, double y, double w, std::vector<UiButton>& buttons) {
    const Theme& t = T();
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
    // The Nintendo DS's line under it: the player's own BIOS and firmware (all three from the ROMs
    // folder) or the built-in ones, and what is missing for their own.
    const app::DsSystemFiles& ds = ds_system_files();
    String ds_note;
    if (ds.native()) {
        ds_note = tr(Str::SetDsBiosOwn);
    } else {
        std::vector<String> missing;
        if (!ds.bios7 && !ds.bios9 && !ds.firmware) missing.push_back(tr(Str::SetDsBiosPartAll));
        if (ds.bios9 && !ds.bios7) missing.push_back(tr(Str::SetDsBiosPartArm7));
        if (ds.bios7 && !ds.bios9) missing.push_back(tr(Str::SetDsBiosPartArm9));
        if (!ds.bios7 && !ds.bios9 && ds.firmware) missing.push_back(tr(Str::SetDsBiosPartBios));
        if ((ds.bios7 || ds.bios9) && !ds.firmware) missing.push_back(tr(Str::SetDsBiosPartFirmware));
        String list;
        for (size_t i = 0; i < missing.size(); i++) list += (i == 0 ? U"" : tr(Str::NamesAnd)) + missing[i];
        ds_note = fill_first(tr(Str::SetDsBiosBuiltin), list);
    }
    const String choose = tr(Str::SetGbaBiosChoose);
    const double bw = pill_width(choose, 20, 26);
    const double nx = x + px(24), nw = w - px(24) - bw - px(24 + 16);
    const double note_h = text_box_height(note, 18, nw), ds_h = text_box_height(ds_note, 18, nw);
    const double h = std::max(px(st::kRowH), px(20) + px(32) + px(6) + note_h + px(4) + ds_h + px(18));
    const RectF r{x, y, w, h};
    RoundRect rr = r.rounded(px(18));
    rr.drawShadow(Vec2{0, px(4)}, px(14), 0, t.shadow);
    rr.draw(t.surface);
    text_left_center(tr(Str::SetGbaBios), 24, Vec2{nx, r.y + px(20 + 16)}, t.ink);
    const RectF nb{nx, r.y + px(20 + 32 + 6), nw, note_h + px(2)};
    text_box(note, 18, nb, ink);
    text_box(ds_note, 18, RectF{nx, nb.y + note_h + px(4), nw, ds_h + px(2)}, ds.native() ? t.ink : t.ink_muted);
    if (m_opts.data_dir) { // for the checks: the whole note, and in how many lines
        const int lines = (int)std::lround(note_h / line_height(18));
        const std::string said = "settings: Game Boy Advance BIOS note '" + note.toUTF8() + "' in " + std::to_string(lines) +
                                 (lines == 1 ? " line" : " lines") + " under its name, " + std::to_string((int)nb.w) + " px wide";
        if (said != m_bios_note_logged) PV_LOG("%s", (m_bios_note_logged = said).c_str());
        const std::string ds_said = "settings: Nintendo DS BIOS note '" + ds_note.toUTF8() + "'";
        if (ds_said != m_ds_bios_note_logged) PV_LOG("%s", (m_ds_bios_note_logged = ds_said).c_str());
    }
    buttons.push_back({RectF{r.x + r.w - px(24) - bw, r.center().y - px(26), bw, px(52)}, choose, ButtonKind::Secondary, true, kBiosChoose, 20});
    return y + h + px(st::kRowGap);
}

void HostApp::settings_message(const String& s, bool ok) {
    m_set_message = s;
    m_set_message_t = 0;
    m_set_message_ok = ok;
    m_set_message_cat = m_set_nav.category;
    if (!ok) g_ui.play(Sfx::Error); // a soft "not that one" for rejected input
}

void HostApp::commit_settings_edit() {
    if (m_edit == Edit::ProfileName) {
        std::string name;
        auto check = app::check_profile_name(m_edit_text.toUTF8(), &name);
        if (check == app::NameCheck::Empty) return settings_message(tr(Str::NameEmpty), false);
        if (check == app::NameCheck::TooLong) return settings_message(tr(Str::NameTooLong), false);
        m_cfg.profile_name = name;
    } else if (m_edit == Edit::SavesFolder) {
        const String dir = m_edit_text.trimmed();
        if (dir.isEmpty()) return settings_message(tr(Str::SavesFolderEmpty), false);
        const std::filesystem::path target = platform::path_from_utf8(dir.toUTF8());
        if (!target.is_absolute()) return settings_message(tr(Str::SavesFolderNotFull), false);
        if (running()) return settings_message(tr(Str::SavesFolderBusy), false);
        m_edit = Edit::None;
        start_saves_move(target);
        return;
    }
    m_edit = Edit::None;
    save_config();
    apply_theme_and_sound_prefs();
    settings_message(tr(Str::SetSaved), true);
}

void HostApp::draw_settings() {
    const Theme& t = T();
    const RectF area = content_area();
    const st::Columns cols = st::columns(page_w() / px(1));
    const double x0 = px(cols.x), list_w = px(cols.list_w), pane_x = px(cols.pane_x), pane_w = px(cols.pane_w);
    const bool keys = m_zone == Zone::Content && page_has_keys() && Scene::FrameCount() != m_keys_used_frame;
    const bool editing = m_edit != Edit::None;
    const bool capturing = m_capture_row >= 0;
    m_set_cat_t += g_ui.dt;
    const st::Category cat = m_set_nav.category;
    const std::vector<Row> rows = st::rows(cat);

    // The Game Boy Advance BIOS note is told to the checks wherever Settings opens (it is drawn in
    // the Game runtime category; its words do not depend on where).
    if (m_opts.data_dir && cat != st::Category::Runtime) {
        std::vector<UiButton> unused;
        const ScopedColorMul2D hidden{ColorF{1, 0}};
        const bool consumed = g_ui.mouse_consumed;
        g_ui.mouse_consumed = true;
        draw_bios_row(pane_x, -px(1000), pane_w, unused);
        g_ui.mouse_consumed = consumed;
    }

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

    auto message = [&](const String& s, bool ok) { settings_message(s, ok); };
    auto changed = [&]() {
        save_config();
        apply_theme_and_sound_prefs();
    };

    // --- text editing and capture own the keyboard
    if (editing) {
        TextInput::UpdateText(m_edit_text, TextInputMode::AllowBackSpaceDelete);
        if (m_edit == Edit::ProfileName && m_edit_text.size() > app::kProfileNameMax)
            m_edit_text.resize(app::kProfileNameMax);
        if (nav_enter() && TextInput::GetEditingText().isEmpty()) commit_settings_edit();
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

    // --- the keys: the column of categories, then a category's rows (a category of buttons walks
    // its buttons itself, below)
    int activate = -1, adjust = 0;
    bool left_pane = false; // the keys went up to the tabs this frame
    const bool button_pane = rows.empty();
    if (keys && !editing && !capturing && !(m_set_nav.in_pane && button_pane)) {
        auto apply = [&](st::Key k) {
            if (left_pane) return;
            const st::Step step = st::key(m_set_nav, k);
            if (step.to_tabs) {
                m_zone = Zone::Tabs;
                m_tab_focus = (int)m_tab;
                left_pane = true;
                return;
            }
            if (step.category_changed) {
                set_settings_category(step.focus.category, "keys");
                g_ui.play(Sfx::Tick);
            }
            if (step.focus.in_pane != m_set_nav.in_pane) g_ui.play(Sfx::Tick);
            m_set_nav = step.focus;
            if (step.activate && m_set_nav.row < (int)rows.size()) activate = (int)rows[(size_t)m_set_nav.row];
            if (step.adjust) adjust = step.adjust;
        };
        if (nav_up()) apply(st::Key::Up);
        if (nav_down()) apply(st::Key::Down);
        if (nav_left()) apply(st::Key::Left);
        if (nav_right()) apply(st::Key::Right);
        if (nav_enter() || key_space()) apply(st::Key::Enter);
        if (KeyHome.down()) apply(st::Key::Home);
        if (KeyEnd.down()) apply(st::Key::End);
    }
    const bool pane_keys = keys && !left_pane && m_set_nav.in_pane && m_set_nav.category == cat;

    const Rect old_clip = Graphics2D::GetScissorRect();

    // --- the heading and the column of categories
    text(tr(Str::SettingsHeading), 32, Vec2{x0, area.y + px(st::kTop)}, t.ink);
    {
        const bool column_keys = keys && !left_pane && !m_set_nav.in_pane;
        for (int k = 0; k < st::kCategories; k++) {
            const st::Category c = (st::Category)k;
            const RectF r{x0, area.y + px(st::kRowsTop + k * (st::kCategoryH + st::kCategoryGap)), list_w, px(st::kCategoryH)};
            const bool on = c == m_set_nav.category;
            const RoundRect rr = r.rounded(r.h / 2);
            const Feel f = feel(r);
            {
                const Transformer2D squeeze{press_squeeze(f, r.center())};
                rr.draw(on ? t.accent : t.surface);
                draw_feel(rr, f, on);
                text_fit(category_name(c), 22, 14, Vec2{r.x + px(24), r.center().y}, r.w - px(24 + 40), on ? t.accent_ink : t.ink);
                // A dot for the state of the game runtime and of the account (green: ready, signed in).
                if (c == st::Category::Runtime || c == st::Category::Achievements) {
                    const bool good = c == st::Category::Runtime ? runtime_ready() : m_ra.has_value() && !m_ra_refused;
                    const bool warn = c == st::Category::Runtime ? !runtime_ready() : m_ra.has_value() && m_ra_refused;
                    const ColorF dot = good ? t.success : warn ? t.warning : with_alpha(t.ink_muted, 0.5);
                    Circle{Vec2{r.x + r.w - px(26), r.center().y}, px(7)}.draw(on ? t.accent_ink : dot);
                    if (on) Circle{Vec2{r.x + r.w - px(26), r.center().y}, px(5)}.draw(dot);
                }
            }
            if (column_keys && on) focus_ring(rr, t.accent);
            if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
            // A click on another category while a field is being typed in keeps it, as Enter does
            // (and stays when it is refused, with the reason under the field).
            if (f.fired && editing && c != m_set_nav.category) commit_settings_edit();
            if (f.fired && m_edit == Edit::None) {
                set_settings_category(c, "click");
                m_set_nav.in_pane = false;
                m_zone = Zone::Content;
                g_ui.play(Sfx::Tick);
            }
        }
    }
    if (m_set_nav.category != cat) return; // a click showed another category: it draws from the next frame

    // --- the category's settings, on the shared scroller when they are taller than the room
    const RectF pane_view{pane_x - px(30), area.y, pane_w + px(60), area.h};
    const double view_h = area.h / px(1);
    const double page_max = std::max(0.0, m_set_content_h - view_h);
    m_set_sc.update(pane_view, page_max, Axis::Y, 76 + 12, m_modal == Modal::None && !m_dex_open && page_max > 0);
    const double top = area.y - px(m_set_sc.offset());
    // A row the keys reach comes fully into view (its place as drawn last frame).
    if (!button_pane && m_set_nav.in_pane && m_set_nav.row != m_set_seen && m_set_nav.row < (int)rows.size()) {
        const auto span = m_set_spans[(size_t)rows[(size_t)m_set_nav.row]];
        if (span.second > 0) {
            m_set_sc.s.bring_into_view(span.first, span.second, view_h, 16, g_ui.animations);
            m_set_seen = m_set_nav.row;
        }
    }
    const ScopedRenderStates2D clip_state{RasterizerState::SolidCullNoneScissor};
    Graphics2D::SetScissorRect(pane_view.asRect());
    const double appear = g_ui.animations ? ease_out(clamp01(m_set_cat_t / 0.16)) : 1.0;
    const ScopedColorMul2D fade{ColorF{1, appear}};
    const Transformer2D slide{Mat3x2::Translate(px(14) * (1.0 - appear), 0)};
    text(category_name(cat), 26, Vec2{pane_x, top + px(st::kTop + 6)}, t.ink_muted);

    double end = 0;
    if (!button_pane) {
        end = draw_settings_rows(cat, pane_x, top + px(st::kRowsTop), pane_w, top, pane_keys && !editing, activate, adjust);
    } else {
        std::vector<UiButton> buttons;
        double y = top + px(st::kRowsTop);
        if (cat == st::Category::Runtime) y = draw_runtime_pane(pane_x, y, pane_w, buttons);
        else y = draw_achievements_pane(pane_x, y, pane_w, buttons);
        end = y;
        if (std::exchange(m_set_at_account, false)) m_rt_focus = m_ra ? kRaSignOut : kRaSignIn;
        // The first button: Up goes to the tabs and Left back to the column (the others step along).
        bool walk = pane_keys;
        if (pane_keys) {
            int first = -1;
            for (const UiButton& b : buttons)
                if (b.enabled && first < 0) first = b.id;
            const bool on_first = m_rt_focus == first || m_rt_focus == 0;
            if (on_first && nav_up()) {
                m_zone = Zone::Tabs;
                m_tab_focus = (int)m_tab;
                walk = false;
            } else if (on_first && nav_left()) {
                m_set_nav.in_pane = false;
                g_ui.play(Sfx::Tick);
                walk = false;
            }
        }
        const int pressed = run_buttons(buttons, m_rt_focus, walk);
        if (pressed == kBiosChoose) choose_gba_bios();
        else if (pressed >= 0 && cat == st::Category::Runtime) runtime_pane_press(pressed);
        else if (pressed >= 0) achievements_page_press(pressed);
        if (pressed >= 0) m_set_nav.in_pane = true;
    }
    Graphics2D::SetScissorRect(old_clip);
    m_set_content_h = (end - top) / px(1) + 40;
    edge_fades(pane_view, Axis::Y, m_set_sc.offset(), m_set_sc.s.max(), t.bg);
    if (m_set_sc.s.max() > 0) scrollbar(RectF{pane_x + pane_w + px(14), area.y + px(8), px(10), area.h - px(16)}, m_set_sc, view_h,
                                        m_modal == Modal::None && !m_dex_open);
    // For the checks: where the category's settings end against the bottom of the page (scrolled to the top).
    if (m_opts.data_dir) {
        const int end_px = (int)std::ceil(end + px(m_set_sc.offset())), bottom = (int)std::floor(area.y + area.h);
        char line[160];
        snprintf(line, sizeof line, "settings %s: content ends at %d of %d (%s)", st::category_id(cat), end_px, bottom,
                 end_px <= bottom ? "all shown" : "cut off");
        if (m_set_cat_t > 0.3 && line != m_set_end_logged) PV_LOG("%s", (m_set_end_logged = line).c_str());
        if (cat == st::Category::Runtime && m_set_cat_t > 0.3 && end_px != m_rt_logged_end) {
            m_rt_logged_end = end_px;
            PV_LOG("game runtime page: content ends at %d of %d (%s)", end_px, bottom, end_px <= bottom ? "all shown" : "cut off");
        }
    }

    // Test option --settings-walk: the keys go through every category and its every row; host.log
    // says whether each row was fully visible once the page had brought it into view.
    if (m_opts.settings_walk) {
        m_set_walk_t += g_ui.dt;
        if (m_set_walk_t >= 0.4) {
            m_set_walk_t = 0;
            m_zone = Zone::Content;
            if (button_pane) {
                // A category of buttons: its settings fit (or not), said once per round.
                PV_LOG("settings walk %dx%d %s: content ends at %.0f of %.0f (%s)", page_w(), page_h(), st::category_id(cat),
                       m_set_content_h - 40, view_h, m_set_content_h - 40 <= view_h + 0.5 ? "fully visible" : "cut off");
                set_settings_category(st::Category((((int)cat) + 1) % st::kCategories), "--settings-walk");
                m_set_nav.in_pane = true;
            } else {
                m_set_nav.in_pane = true;
                const Row r = rows[(size_t)std::clamp(m_set_nav.row, 0, (int)rows.size() - 1)];
                const auto [a, b] = m_set_spans[(size_t)r];
                const double shown_top = m_set_sc.offset(), shown_bottom = shown_top + view_h;
                const bool whole = a >= shown_top - 0.5 && b <= shown_bottom + 0.5;
                PV_LOG("settings walk %dx%d %s row %d %s (%.0f-%.0f in %.0f-%.0f)", page_w(), page_h(), st::category_id(cat), (int)r,
                       whole ? "fully visible" : "cut off", a, b, shown_top, shown_bottom);
                if (m_set_nav.row + 1 < (int)rows.size()) m_set_nav.row++;
                else {
                    set_settings_category(st::Category((((int)cat) + 1) % st::kCategories), "--settings-walk");
                    m_set_nav.in_pane = true;
                }
            }
        }
    }
}

// The rows of General, Display, Controls and Folders from y; returns the y below the last.
double HostApp::draw_settings_rows(st::Category cat, double x, double y, double w, double top, bool keys, int activate, int adjust) {
    const Theme& t = T();
    const std::vector<Row> rows = st::rows(cat);
    const bool editing = m_edit != Edit::None;
    auto focus = [&](Row r) { return keys && m_set_nav.row < (int)rows.size() && rows[(size_t)m_set_nav.row] == r; };
    auto act = [&](Row r) { return activate == (int)r; };
    auto side = [&](Row r) { return focus(r) ? adjust : 0; };
    const double row_h = px(st::kRowH), gap = px(st::kRowGap);
    // Where each row is, in the pane (reference pixels from its top).
    auto mark = [&](Row id, const RectF& r) { m_set_spans[(size_t)id] = {(r.y - top) / px(1), (r.y + r.h - top) / px(1)}; };
    auto named = [&](Row id, const String& label) {
        if (m_opts.settings_walk && !m_set_named[(size_t)id]) { // for the window check
            m_set_named[(size_t)id] = true;
            PV_LOG("settings row %s/%d: %s", st::category_id(cat), (int)id, label.toUTF8().c_str());
        }
    };
    auto row = [&](double yy, const String& label, Row id) {
        const RectF r{x, yy, w, row_h};
        mark(id, r);
        named(id, label);
        RoundRect rr = r.rounded(px(18));
        rr.drawShadow(Vec2{0, px(4)}, px(14), 0, t.shadow);
        rr.draw(t.surface);
        text_left_center(label, 24, Vec2{r.x + px(24), r.center().y}, t.ink);
        return r;
    };
    auto changed = [&]() {
        save_config();
        apply_theme_and_sound_prefs();
    };
    auto set_message = [&](const String& s, bool ok) { settings_message(s, ok); };
    auto onoff = [&](const RectF& r, bool value, Row id) { // a switch at the row's right; true when it flips
        const RectF sw{r.x + r.w - px(24 + 64), r.center().y - px(18), px(64), px(36)};
        text_right_center(value ? tr(Str::On) : tr(Str::Off), 20, Vec2{sw.x - px(14), r.center().y}, t.ink_muted);
        bool hit = toggle_switch(sw, value, focus(id));
        if (focus(id) && (act(id) || side(id) != 0)) hit = true;
        return hit;
    };
    auto note = [&](const String& s) {
        text(s, 17, Vec2{x + px(8), y - px(6)}, t.ink_muted);
        y += px(st::kNoteH);
    };

    switch (cat) {
    case st::Category::General: {
        { // Profile name
            const RectF r = row(y, tr(Str::SetProfileName), Row::ProfileName);
            const RectF f{r.x + r.w - px(24 + 300), r.center().y - px(26), px(300), px(52)};
            text_field(f, u8(m_cfg.profile_name), m_edit == Edit::ProfileName, m_edit_text, focus(Row::ProfileName));
            if (clicked(f) || act(Row::ProfileName)) {
                if (m_edit == Edit::ProfileName) {
                    commit_settings_edit();
                } else {
                    m_edit = Edit::ProfileName;
                    m_edit_text = u8(m_cfg.profile_name);
                    m_set_nav.in_pane = true;
                    m_set_nav.row = 0;
                }
            }
            y += row_h + gap;
        }
        { // Theme: a chip for each theme found (its emblem and its name), or one chip stepping through them
            const RectF r = row(y, tr(Str::SetTheme), Row::Theme);
            const auto& all = themes();
            std::vector<std::string> ids;
            for (const auto& th : all) ids.push_back(th->id.toUTF8());
            const std::string shown = app::themes::theme_for(ids, m_cfg.theme);
            const int n = std::max(1, (int)all.size());
            const double cw = px(n > 2 ? 164 : 178), ch = px(48), gap_x = px(12), room = r.w - px(24 + 280);
            std::string pick;
            auto label = [&](const RectF& c, const Theme& th, bool on, double right) {
                theme_mark(th, Vec2{c.x + px(26), c.center().y}, px(11), th.mark == BrandMark::PokeBall ? ball::red : th.accent);
                text_fit(th.name, 20, 14, Vec2{c.x + px(44), c.center().y}, c.x + c.w - right - (c.x + px(44)), on ? t.accent_ink : t.ink);
            };
            if (n * cw + (n - 1) * gap_x <= room) {
                for (int i = 0; i < (int)all.size(); i++) {
                    const double from_right = (double)(n - i);
                    const RectF c{r.x + r.w - px(24) - from_right * cw - (from_right - 1) * gap_x, r.center().y - ch / 2, cw, ch};
                    const bool on = shown == ids[(size_t)i];
                    if (chip(c, U"", on, focus(Row::Theme) && on)) pick = ids[(size_t)i];
                    label(c, *all[(size_t)i], on, px(12));
                }
            } else {
                // More themes than fit: the one shown, with arrows; a click goes to the next one.
                const double w2 = std::min(room, px(340));
                const RectF c{r.x + r.w - px(24) - w2, r.center().y - ch / 2, w2, ch};
                if (chip(c, U"", true, focus(Row::Theme))) pick = app::themes::theme_step(ids, shown, 0);
                label(c, theme_by_id(Unicode::FromUTF8(shown)), true, px(40));
                text_right_center(U"‹ ›", 20, Vec2{c.x + c.w - px(14), c.center().y}, t.accent_ink);
            }
            if (focus(Row::Theme) && (side(Row::Theme) != 0 || act(Row::Theme)))
                pick = app::themes::theme_step(ids, shown, side(Row::Theme));
            if (!pick.empty() && pick != m_cfg.theme) {
                m_cfg.theme = pick;
                changed();
                g_ui.play(Sfx::Tick);
            }
            y += row_h + gap;
        }
        // UI sounds / Animations
        for (int which = 0; which < 2; which++) {
            const Row id = which == 0 ? Row::UiSounds : Row::Animations;
            bool& value = which == 0 ? m_cfg.ui_sounds : m_cfg.animations;
            const RectF r = row(y, tr(which == 0 ? Str::SetUiSounds : Str::SetAnimations), id);
            if (onoff(r, value, id)) {
                value = !value;
                changed();
                g_ui.play(Sfx::Tick);
            }
            y += row_h + gap;
        }
        { // Volume
            const RectF r = row(y, tr(Str::SetAppVolume), Row::AppVolume);
            const RectF sr{r.x + r.w - px(24 + 56 + 260), r.y, px(260), r.h};
            text_right_center(Format(m_cfg.app_volume), 22, Vec2{r.x + r.w - px(24), r.center().y}, t.ink);
            const bool was_drag = m_drag_app_volume;
            int value = m_cfg.app_volume;
            if (slider(sr, value, focus(Row::AppVolume), m_drag_app_volume)) set_app_volume(value);
            if (side(Row::AppVolume) != 0) {
                set_app_volume(value + side(Row::AppVolume) * 5);
                save_config();
                g_ui.play(Sfx::Tick);
            }
            if (was_drag && !m_drag_app_volume) save_config();
            if (m_drag_app_volume) m_set_sc.disarm();
            y += row_h + gap;
        }
        { // Fast-forward speed: 2x, 3x, 4x, 6x or 8x, for games started from now on (L3 or Ctrl+F switches it)
            const RectF r = row(y, tr(Str::SetFastSpeed), Row::FastSpeed);
            const double ch = px(48);
            constexpr int n = (int)std::size(app::kFastSpeeds);
            int current = 0;
            for (int i = 0; i < n; i++)
                if (app::kFastSpeeds[i] == app::fast_speed_from(m_cfg.fast_speed)) current = i;
            double cx = r.x + r.w - px(24);
            std::array<RectF, n> at{};
            std::array<String, n> labels{};
            for (int i = n - 1; i >= 0; i--) {
                labels[(size_t)i] = Format(app::kFastSpeeds[i]) + U"×";
                const double cw = std::max(px(72), text_width(labels[(size_t)i], 20) + px(36));
                cx -= cw;
                at[(size_t)i] = RectF{cx, r.center().y - ch / 2, cw, ch};
                cx -= px(12);
            }
            int pick = -1;
            for (int i = 0; i < n; i++)
                if (chip(at[(size_t)i], labels[(size_t)i], i == current, focus(Row::FastSpeed) && i == current)) pick = i;
            if (side(Row::FastSpeed) != 0) pick = std::clamp(current + side(Row::FastSpeed), 0, n - 1);
            if (focus(Row::FastSpeed) && act(Row::FastSpeed)) pick = (current + 1) % n;
            if (pick >= 0 && pick != current) {
                m_cfg.fast_speed = app::kFastSpeeds[pick];
                PV_LOG("fast-forward speed: %dx, for games started from now on (Settings)", m_cfg.fast_speed);
                save_config();
                g_ui.play(Sfx::Tick);
            }
            y += row_h + gap;
            note(tr(Str::SetFastSpeedNote));
        }
        { // The edit hint, and the licences of OpenSiv3D and the libraries it bundles (they open in the browser).
            const String lic = tr(Str::Licences);
            const RectF lb{x + w - pill_width(lic, 20, 28), y, pill_width(lic, 20, 28), px(52)};
            text_fit(tr(Str::EditHint), 17, 13, Vec2{x + px(8), lb.center().y}, lb.x - x - px(24), t.ink_muted);
            mark(Row::Licences, lb);
            named(Row::Licences, lic);
            if (pill_button(lb, lic, ButtonKind::Secondary, focus(Row::Licences), true, 20) || act(Row::Licences))
                LicenseManager::ShowInBrowser();
            y += px(52 + 12);
        }
        break;
    }
    case st::Category::Display: {
        { // Show controls on screen: Legend (one line pairing each button with its key), Off, or Full (a cap on every button)
            using app::ControlsShown;
            const RectF r = row(y, tr(Str::SetShowControls), Row::ShowControls);
            const double ch = px(48);
            const ControlsShown order[] = {ControlsShown::Legend, ControlsShown::Off, ControlsShown::Full};
            const Str names[] = {Str::ControlsLegend, Str::ControlsOff, Str::ControlsFull};
            double right = r.x + r.w - px(24);
            RectF chips[3];
            for (int i = 2; i >= 0; i--) {
                const double cw = std::max(px(96), text_width(tr(names[i]), 20) + px(36));
                chips[i] = RectF{right - cw, r.center().y - ch / 2, cw, ch};
                right -= cw + px(12);
            }
            const ControlsShown now = m_cfg.show_controls;
            int at = 0;
            for (int i = 0; i < 3; i++)
                if (order[i] == now) at = i;
            int pick = -1;
            for (int i = 0; i < 3; i++)
                if (chip(chips[i], tr(names[i]), i == at, focus(Row::ShowControls) && i == at)) pick = i;
            // Left and Right step along the chips as they stand; Enter or Space goes to the next one.
            if (const int d = side(Row::ShowControls); d != 0) pick = std::clamp(at + d, 0, 2);
            if (focus(Row::ShowControls) && act(Row::ShowControls)) pick = (at + 1) % 3;
            if (pick >= 0 && order[pick] != now) {
                set_controls_shown(order[pick], "Settings");
                changed();
                g_ui.play(Sfx::Tick);
            }
            y += row_h + gap;
        }
        { // Fullscreen picture: a game shown alone at a whole multiple of its picture, or as large as fits
            const RectF r = row(y, tr(Str::SetFullscreenPicture), Row::FullscreenPicture);
            const double ch = px(48);
            const double ww = std::max(px(120), text_width(tr(Str::FullscreenWhole), 20) + px(36));
            const double fw = std::max(px(96), text_width(tr(Str::FullscreenFit), 20) + px(36));
            const RectF whole{r.x + r.w - px(24) - ww, r.center().y - ch / 2, ww, ch};
            const RectF fit{whole.x - px(12) - fw, whole.y, fw, ch};
            const bool is_whole = m_cfg.fullscreen_whole;
            bool pick_fit = chip(fit, tr(Str::FullscreenFit), !is_whole, focus(Row::FullscreenPicture) && !is_whole);
            bool pick_whole = chip(whole, tr(Str::FullscreenWhole), is_whole, focus(Row::FullscreenPicture) && is_whole);
            // Left: Fit, Right: Whole-number (as the chips stand); Enter or Space switches.
            if (side(Row::FullscreenPicture) < 0) pick_fit = true;
            if (side(Row::FullscreenPicture) > 0) pick_whole = true;
            if (focus(Row::FullscreenPicture) && act(Row::FullscreenPicture)) (is_whole ? pick_fit : pick_whole) = true;
            if ((pick_fit && is_whole) || (pick_whole && !is_whole)) {
                set_fullscreen_whole(pick_whole, "Settings");
                g_ui.play(Sfx::Tick);
            }
            y += row_h + gap;
            note(tr(Str::SetFullscreenPictureNote));
        }
        { // Super Game Boy border: Red and Blue on mGBA with the border, or the colours alone; games started from now on
            y += gap;
            const RectF r = row(y, tr(Str::SetSgbBorder), Row::SgbBorder);
            const bool shown = m_cfg.sgb_border;
            if (onoff(r, shown, Row::SgbBorder)) {
                set_sgb_border(!shown, "Settings");
                g_ui.play(Sfx::Tick);
            }
            y += row_h + gap;
            note(tr(Str::SetSgbBorderNoteSwitch));
        }
        { // DS screens: Auto (side by side on a short page), stacked, or side by side; DS games started from now on
            y += gap;
            const RectF r = row(y, tr(Str::SetDsLayout), Row::DsLayout);
            const double ch = px(48);
            const std::array<std::pair<const char*, Str>, 3> choices{
                {{"auto", Str::DsLayoutAuto}, {"stacked", Str::DsLayoutStacked}, {"side", Str::DsLayoutSide}}};
            int current = 0;
            for (int i = 0; i < 3; i++)
                if (m_cfg.ds_layout == choices[i].first) current = i;
            double cx = r.x + r.w - px(24);
            std::array<RectF, 3> at{};
            for (int i = 2; i >= 0; i--) {
                const double cw = std::max(px(96), text_width(tr(choices[i].second), 20) + px(36));
                cx -= cw;
                at[i] = RectF{cx, r.center().y - ch / 2, cw, ch};
                cx -= px(12);
            }
            int pick = -1;
            for (int i = 0; i < 3; i++)
                if (chip(at[i], tr(choices[i].second), i == current, focus(Row::DsLayout) && i == current)) pick = i;
            if (side(Row::DsLayout) != 0) pick = std::clamp(current + side(Row::DsLayout), 0, 2);
            if (focus(Row::DsLayout) && act(Row::DsLayout)) pick = (current + 1) % 3;
            if (pick >= 0 && pick != current) {
                m_cfg.ds_layout = choices[pick].first;
                PV_LOG("DS screens: %s", m_cfg.ds_layout.c_str());
                changed();
                g_ui.play(Sfx::Tick);
            }
            y += row_h + gap;
            note(tr(Str::SetDsLayoutNote));
        }
        break;
    }
    case st::Category::Controls: {
        app::ControllerKind pad_kind = app::ControllerKind::XInput;
        int pad_index = -1;
        if (m_cfg.controller.index >= 0) {
            pad_kind = m_cfg.controller.kind;
            pad_index = m_cfg.controller.index;
        } else if (!m_controllers.empty()) {
            pad_kind = m_controllers[0].kind;
            pad_index = m_controllers[0].index;
        }
        { // Controller: Keyboard only, then every detected controller
            const RectF r = row(y, tr(Str::SetController), Row::Controller);
            struct Choice {
                String label;
                int index;
                app::ControllerKind kind;
            };
            std::vector<Choice> choices{{tr(Str::AnyController), -1, app::ControllerKind::XInput}};
            for (auto& c : m_controllers) choices.push_back({c.name, c.index, c.kind});
            int current = 0;
            for (size_t i = 1; i < choices.size(); i++)
                if (choices[i].index == m_cfg.controller.index && choices[i].kind == m_cfg.controller.kind) current = (int)i;
            double chx = r.x + px(220);
            const double avail = r.x + r.w - px(16) - chx;
            // Each chip as wide as its name (never under 160); only when the row runs short do the widest narrow.
            std::vector<double> wanted;
            for (const Choice& c : choices) wanted.push_back(std::max(px(160), text_width(c.label, 18) + px(32)));
            const std::vector<double> widths = app::page::fit_widths(wanted, avail, px(8));
            int pick = -1;
            for (size_t i = 0; i < choices.size(); i++) {
                const double each = widths[i];
                const RectF c{chx, r.center().y - px(22), each, px(44)};
                RoundRect cr = c.rounded(c.h / 2);
                const bool on = (int)i == current;
                const Feel f = feel(c);
                const Transformer2D squeeze{press_squeeze(f, c.center())};
                cr.draw(on ? t.accent : t.surface_alt);
                draw_feel(cr, f, on);
                text_fit(choices[i].label, 18, 12, Vec2{c.x + px(16), c.center().y}, c.w - px(32), on ? t.accent_ink : t.ink);
                if (focus(Row::Controller) && on) focus_ring(cr);
                if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
                if (f.fired) pick = (int)i;
                chx += each + px(8);
            }
            if (focus(Row::Controller) && (side(Row::Controller) != 0 || act(Row::Controller)))
                pick = (current + (side(Row::Controller) < 0 ? -1 : 1) + (int)choices.size()) % (int)choices.size();
            if (pick >= 0 && pick != current) {
                m_cfg.controller.index = choices[pick].index;
                m_cfg.controller.kind = choices[pick].kind;
                m_cfg.controller.name = pick == 0 ? std::string() : choices[pick].label.toUTF8();
                save_config();
                g_ui.play(Sfx::Tick);
            }
            y += row_h + gap;
            if (m_controllers.empty()) note(tr(Str::SetNoControllers));
        }
        { // Light buttons when pressed: a drawn button lights while its key or controller button is held
            // A slim row: the Controls category is the tightest at 1280x720.
            const RectF r{x, y, w, px(st::kSlimRowH)};
            mark(Row::LightButtons, r);
            named(Row::LightButtons, tr(Str::SetLightButtons));
            r.rounded(px(18)).drawShadow(Vec2{0, px(4)}, px(14), 0, t.shadow);
            r.rounded(px(18)).draw(t.surface);
            text_left_center(tr(Str::SetLightButtons), 22, Vec2{r.x + px(24), r.center().y}, t.ink);
            if (onoff(r, m_cfg.light_buttons, Row::LightButtons)) {
                m_cfg.light_buttons = !m_cfg.light_buttons;
                PV_LOG("light buttons when pressed: %s (Settings)", m_cfg.light_buttons ? "on" : "off");
                save_config();
                g_ui.play(Sfx::Tick);
            }
            y += px(st::kSlimRowH) + gap;
        }
        { // The button table
            const double c1 = x + px(24), c2 = x + px(220), c3 = x + px(220 + 240), cell_w = px(220);
            y += px(st::kMapHeadH - 34);
            text(tr(Str::SetMapButton), 20, Vec2{c1, y}, t.ink_muted);
            text(tr(Str::SetMapKeyboard), 20, Vec2{c2, y}, t.ink_muted);
            text(tr(Str::SetMapController), 20, Vec2{c3, y}, t.ink_muted);
            y += px(34);
            const double mrow_h = px(st::kMapRowH), mgap = px(st::kMapRowGap);
            for (int i = 0; i < app::kGbButtonCount; i++) {
                const Row id = (Row)((int)Row::Map0 + i);
                const RectF r{x, y, w, mrow_h};
                mark(id, r);
                named(id, button_name(i));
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
                    text_fit(label, 20, 13, Vec2{cell.x + px(18), cell.center().y}, cell.w - px(36), cap ? t.accent_text : t.ink);
                    if (cap || (focus(id) && m_set_col == col)) focus_ring(cr);
                    if (f.over) Cursor::RequestStyle(CursorStyle::Hand);
                    if (f.fired && !editing) {
                        if (col == 1 && pad_index < 0) set_message(tr(Str::BindChooseController), false);
                        else {
                            m_capture_row = i, m_capture_col = col, m_set_col = col, m_set_message_t = -1;
                            m_set_nav.in_pane = true, m_set_nav.row = 1 + i;
                            m_capture_armed_frame = Scene::FrameCount();
                            g_ui.play(Sfx::Tick);
                        }
                    }
                }
                if (focus(id)) {
                    if (side(id) != 0) m_set_col = side(id) < 0 ? 0 : 1;
                    if (act(id)) {
                        if (m_set_col == 1 && pad_index < 0) set_message(tr(Str::BindChooseController), false);
                        else {
                            m_capture_row = i, m_capture_col = m_set_col, m_set_message_t = -1;
                            m_capture_armed_frame = Scene::FrameCount();
                            g_ui.play(Sfx::Tick);
                        }
                    }
                }
                y += mrow_h + mgap;
            }
        }
        { // Reset to the defaults
            y += px(10);
            const String reset = tr(Str::SetResetDefaults);
            const RectF rb{x, y, pill_width(reset, 22, 32), px(56)};
            mark(Row::ResetButtons, rb);
            named(Row::ResetButtons, reset);
            if (pill_button(rb, reset, ButtonKind::Secondary, focus(Row::ResetButtons), true, 22) || act(Row::ResetButtons)) {
                m_cfg.bindings = app::default_bindings();
                save_config();
                set_message(tr(Str::SetSaved), true);
                g_ui.play(Sfx::Tick);
            }
            // The message beside it (the button table's).
            if (m_set_message_cat == cat && m_set_message_t >= 0 && m_set_message_t < 4.0)
                text_box(m_set_message, 20, RectF{rb.x + rb.w + px(20), rb.y + px(4), w - rb.w - px(20), px(56)},
                         m_set_message_ok ? t.success_text : t.warning_text);
            y += px(56);
        }
        return y;
    }
    case st::Category::Folders: {
        { // Saves folder: changing it moves the saves there
            const RectF r = row(y, tr(Str::SetSavesFolder), Row::SavesFolder);
            const RectF f{r.x + px(200), r.center().y - px(26), r.w - px(200 + 24), px(52)};
            text_field(f, u8(m_library->saves_folder()), m_edit == Edit::SavesFolder, m_edit_text, focus(Row::SavesFolder));
            if ((clicked(f) || act(Row::SavesFolder)) && m_edit == Edit::SavesFolder) {
                commit_settings_edit();
            } else if (clicked(f) || act(Row::SavesFolder)) {
                m_edit = Edit::SavesFolder;
                m_edit_text = u8(m_library->saves_folder());
                m_set_nav.in_pane = true;
                m_set_nav.row = 0;
            }
            y += row_h + gap;
        }
        { // ROMs folder: where the games are read from; Choose… opens the Windows folder picker
            const RectF r = row(y, tr(Str::SetRomsFolder), Row::RomsFolder);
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
            if (pill_button(cb, choose, ButtonKind::Secondary, focus(Row::RomsFolder), true, 20) || act(Row::RomsFolder)) pick_roms_folder();
            y += row_h + gap;
        }
        break;
    }
    default: break;
    }
    // The message (a name or a folder refused, or saved) under the rows of the category it is about.
    if (m_set_message_cat == cat && m_set_message_t >= 0 && m_set_message_t < 4.0) {
        text_box(m_set_message, 20, RectF{x + px(8), y, w - px(16), px(56)}, m_set_message_ok ? t.success_text : t.warning_text);
        y += px(56);
    }
    return y;
}

} // namespace pv::ui
