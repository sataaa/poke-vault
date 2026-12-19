#include "SettingsPages.hpp"

#include <algorithm>
#include <cmath>

#include "PageLayout.hpp"

namespace pv::app::settings {

const char* category_id(Category c) {
    switch (c) {
    case Category::General: return "general";
    case Category::Display: return "display";
    case Category::Controls: return "controls";
    case Category::Folders: return "folders";
    case Category::Runtime: return "runtime";
    case Category::Achievements: return "achievements";
    default: return "?";
    }
}

std::optional<Category> category_from_id(const std::string& id) {
    for (int k = 0; k < kCategories; k++)
        if (id == category_id((Category)k)) return (Category)k;
    return std::nullopt;
}

Category step(Category c, int dir) { return (Category)std::clamp((int)c + (dir < 0 ? -1 : dir > 0 ? 1 : 0), 0, kCategories - 1); }

const char* setting_id(Setting s) {
    static const char* names[] = {"profile name", "theme", "UI sounds", "animations", "app volume", "fast-forward speed", "licences",
                                  "show controls on screen", "fullscreen picture", "Super Game Boy border", "DS screens",
                                  "controller", "button map", "reset buttons", "light buttons when pressed",
                                  "saves folder", "ROMs folder",
                                  "game runtime", "cores", "firewall", "Game Boy Advance BIOS", "runtime credits",
                                  "RetroAchievements account", "hardcore", "Trainer Card", "progress on the shelf"};
    static_assert(sizeof names / sizeof *names == (size_t)Setting::Count, "a name for every setting");
    return (int)s >= 0 && s < Setting::Count ? names[(int)s] : "?";
}

Category category_of(Setting s) {
    if (s <= Setting::Licences) return Category::General;
    if (s <= Setting::DsLayout) return Category::Display;
    if (s <= Setting::LightButtons) return Category::Controls;
    if (s <= Setting::RomsFolder) return Category::Folders;
    if (s <= Setting::RuntimeCredits) return Category::Runtime;
    return Category::Achievements;
}

std::vector<Setting> settings_in(Category c) {
    std::vector<Setting> out;
    for (int k = 0; k < (int)Setting::Count; k++)
        if (category_of((Setting)k) == c) out.push_back((Setting)k);
    return out;
}

std::vector<Row> rows(Category c) {
    switch (c) {
    case Category::General: return {Row::ProfileName, Row::Theme, Row::UiSounds, Row::Animations, Row::AppVolume, Row::FastSpeed, Row::Licences};
    case Category::Display: return {Row::ShowControls, Row::FullscreenPicture, Row::SgbBorder, Row::DsLayout};
    case Category::Controls: {
        std::vector<Row> r{Row::Controller, Row::LightButtons};
        for (int k = (int)Row::Map0; k <= (int)Row::Map7; k++) r.push_back((Row)k);
        r.push_back(Row::ResetButtons);
        return r;
    }
    case Category::Folders: return {Row::SavesFolder, Row::RomsFolder};
    default: return {};
    }
}

bool row_takes_sides(Row r) {
    switch (r) {
    case Row::Theme:
    case Row::UiSounds:
    case Row::Animations:
    case Row::AppVolume:
    case Row::FastSpeed:
    case Row::ShowControls:
    case Row::FullscreenPicture:
    case Row::SgbBorder:
    case Row::DsLayout:
    case Row::Controller:
    case Row::LightButtons: return true;
    default: return r >= Row::Map0 && r <= Row::Map7; // the keyboard and the controller column
    }
}

Step key(Focus f, Key k) {
    Step s;
    s.focus = f;
    if (k == Key::Prev || k == Key::Next) {
        const Category to = step(f.category, k == Key::Prev ? -1 : 1);
        if (to != f.category) {
            s.focus.category = to;
            s.focus.row = 0; // the keys stay where they were (column or settings), on the first row
            s.category_changed = true;
        }
        return s;
    }
    if (!f.in_pane) { // the column of categories
        switch (k) {
        case Key::Up:
            if (f.category == Category::General) s.to_tabs = true;
            else s.focus.category = step(f.category, -1), s.category_changed = true;
            break;
        case Key::Down:
            if (f.category != step(f.category, 1)) s.focus.category = step(f.category, 1), s.category_changed = true;
            break;
        case Key::Home:
            s.category_changed = f.category != Category::General;
            s.focus.category = Category::General;
            break;
        case Key::End:
            s.category_changed = f.category != Category::Achievements;
            s.focus.category = Category::Achievements;
            break;
        case Key::Right:
        case Key::Enter:
            s.focus.in_pane = true;
            s.focus.row = 0;
            break;
        case Key::Back: s.to_tabs = true; break;
        default: break;
        }
        return s;
    }
    const std::vector<Row> r = rows(f.category);
    if (k == Key::Back) { // back to the column, on this category
        s.focus.in_pane = false;
        return s;
    }
    if (r.empty()) return s; // its buttons take the keys
    const int last = (int)r.size() - 1;
    s.focus.row = std::clamp(f.row, 0, last);
    const Row on = r[(size_t)s.focus.row];
    switch (k) {
    case Key::Up:
        if (s.focus.row == 0) s.to_tabs = true;
        else s.focus.row--;
        break;
    case Key::Down: s.focus.row = std::min(last, s.focus.row + 1); break;
    case Key::Home: s.focus.row = 0; break;
    case Key::End: s.focus.row = last; break;
    case Key::Left:
        if (row_takes_sides(on)) s.adjust = -1;
        else s.focus.in_pane = false;
        break;
    case Key::Right:
        if (row_takes_sides(on)) s.adjust = 1;
        break;
    case Key::Enter: s.activate = true; break;
    default: break;
    }
    return s;
}

Columns columns(double page_w) {
    Columns c;
    const double w = std::min(kWidth, std::max(0.0, page_w - 48));
    c.x = std::round((page_w - w) / 2);
    c.list_w = std::min(kColumnW, w * 0.25);
    c.pane_x = c.x + c.list_w + kPaneGap;
    c.pane_w = std::max(0.0, w - c.list_w - kPaneGap);
    return c;
}

double pane_height(Category c, const State& s) {
    const double row = kRowH + kRowGap;
    double h = kRowsTop;
    switch (c) {
    case Category::General:
        h += 6 * row + kNoteH + 52; // six rows (fast-forward's with a note under it), then the edit hint and Licences
        break;
    case Category::Display:
        h += 4 * row + 3 * kNoteH + 2 * kRowGap; // three of them with a note under them
        break;
    case Category::Controls:
        h += row + kSlimRowH + kRowGap + (s.no_controllers ? kNoteH : 0) + kMapHeadH + 8 * (kMapRowH + kMapRowGap) + kResetH; // controller, lights
        break;
    case Category::Folders:
        h += 2 * row + 56; // and the message line under them
        break;
    case Category::Runtime: {
        h += 2 * row;                                     // RetroArch, the cores
        h += kRowH + 10 + (s.firewall_line ? 40 : 0) + 8; // the firewall row
        h += std::max(kRowH, 20 + 32 + 6 + s.bios_note_lines * 26.0 + 18) + kRowGap; // the BIOS
        if (s.runtime_busy) h += 76 + 76;                 // the progress and its buttons
        h += 36 + 60 + 40 + 10 + 40;                      // where it lives, the credits, the sources (two lines)
        break;
    }
    case Category::Achievements:
        h += 4 * row + 2 * 44; // the account and hardcore (each with its line), progress on the shelf, the Trainer Card
        break;
    default: break;
    }
    return h;
}

double room(double page_h, double u, double display, bool running) {
    const double top = (running ? 124 : 72) * u;
    return (page::content_bottom(page_h, u, display, true) - top) / u;
}

} // namespace pv::app::settings
