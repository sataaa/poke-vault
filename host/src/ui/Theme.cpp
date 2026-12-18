#include "Theme.hpp"

#include "../app/ThemeRoles.hpp"

#include <algorithm>
#include <cmath>

namespace pv::ui {

namespace {

// Each colour role of a Theme, in the order of app::themes::roles() (theme.json "colours").
ColorF Theme::* const kRoleMembers[] = {
#define PV_ROLE(key, member, pokeball) &Theme::member,
    PV_THEME_ROLES(PV_ROLE)
#undef PV_ROLE
};

ColorF from_rgba(uint32 c) { return hex(c); }

Theme make_theme(const app::themes::ThemeFile& f) {
    Theme t;
    t.id = Unicode::FromUTF8(f.id);
    t.name = Unicode::FromUTF8(f.name);
    t.dark = f.dark;
    t.mark = f.mark == app::themes::Mark::PokeBall ? BrandMark::PokeBall : f.mark == app::themes::Mark::UltraBall ? BrandMark::UltraBall : BrandMark::Disc;
    for (size_t i = 0; i < std::size(kRoleMembers) && i < f.colours.size(); i++) t.*kRoleMembers[i] = from_rgba(f.colours[i]);
    return t;
}

std::vector<std::unique_ptr<Theme>>& loaded() {
    static std::vector<std::unique_ptr<Theme>> themes;
    return themes;
}

std::vector<Texture>& pictures() {
    static std::vector<Texture> p;
    return p;
}

} // namespace

const Theme& theme_pokeball() {
    static const Theme t = make_theme(app::themes::fallback());
    return t;
}

std::vector<std::string> load_themes(const std::filesystem::path& app_dir, const std::filesystem::path& player_dir) {
    if (app::themes::roles().size() != std::size(kRoleMembers)) return {"the theme roles and the Theme colours differ"};
    app::themes::Found found = app::themes::load(app_dir, player_dir);
    auto& all = loaded();
    all.clear();
    pictures().clear();
    for (const app::themes::ThemeFile& f : found.themes) {
        auto t = std::make_unique<Theme>(make_theme(f));
        if (!f.picture.empty()) {
            // Decoded from the bytes already checked (size, PNG header, at most 512 x 512), never from the file again.
            const Image img{MemoryViewReader{f.picture_png.data(), f.picture_png.size()}, ImageFormat::PNG};
            if (img.isEmpty() || img.width() > 512 || img.height() > 512)
                found.problems.push_back(Unicode::FromWstring(f.picture.wstring()).toUTF8() + ": mark.png cannot be decoded, the theme's mark is drawn instead");
            else {
                t->picture = (int)pictures().size();
                pictures().push_back(Texture{img, TextureDesc::Mipped});
            }
        }
        all.push_back(std::move(t));
    }
    found.problems.insert(found.problems.begin(), std::to_string(all.size()) + " theme(s):" + [&] {
        std::string ids;
        for (const auto& f : found.themes) ids += " " + f.id + (f.builtin ? "" : " (player's)") + (f.defaulted ? " (" + std::to_string(f.defaulted) + " colour(s) from the default)" : "");
        return ids;
    }());
    return found.problems;
}

const std::vector<std::unique_ptr<Theme>>& themes() { return loaded(); }

void release_themes() {
    loaded().clear();
    pictures().clear();
}

const Texture* theme_picture(const Theme& t) {
    return t.picture >= 0 && t.picture < (int)pictures().size() ? &pictures()[(size_t)t.picture] : nullptr;
}

const Theme& theme_by_id(StringView id) {
    for (const auto& t : loaded())
        if (t->id == id) return *t;
    return theme_pokeball();
}

ColorF colour_from_hex(const std::string& s, const ColorF& fallback) {
    if (s.size() != 7 || s[0] != '#') return fallback;
    uint32 v = 0;
    for (size_t i = 1; i < 7; i++) {
        const char c = s[i];
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) return fallback;
        v = v * 16 + (uint32)d;
    }
    return hex6(v);
}

double luminance(const ColorF& c) {
    auto lin = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * lin(c.r) + 0.7152 * lin(c.g) + 0.0722 * lin(c.b);
}

double contrast(const ColorF& a, const ColorF& b) {
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

namespace {
std::vector<std::pair<std::string, ColorF>>& game_colours() {
    static std::vector<std::pair<std::string, ColorF>> c;
    return c;
}
} // namespace

void set_game_colours(const std::vector<std::pair<std::string, std::string>>& id_and_hex) {
    auto& c = game_colours();
    c.clear();
    for (const auto& [id, h] : id_and_hex)
        if (h.size() == 7) c.emplace_back(id, colour_from_hex(h, label_stadium));
}

ColorF game_color(const std::string& id) {
    for (const auto& [gid, c] : game_colours())
        if (gid == id) return c;
    return label_stadium;
}

// Dark ink on a light band (yellow, gold, silver, leaf green), white on the others.
ColorF label_ink_on(const ColorF& band) { return luminance(band) > 0.35 ? label_ink_dark : label_ink; }

ColorF game_label_ink(const std::string& id) { return label_ink_on(game_color(id)); }

} // namespace pv::ui
