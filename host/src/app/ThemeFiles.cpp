#include "ThemeFiles.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <system_error>

#include "../platform/Fs.hpp"
#include "Config.hpp"
#include "Json.hpp"
#include "ThemeRoles.hpp"

namespace pv::app::themes {

namespace {

struct Role {
    const char* name;
    uint32_t pokeball;
};

// The roles, with the Poké Ball theme's colours (the same as themes/pokeball/theme.json).
const Role kRoles[] = {
#define PV_ROLE(key, member, pokeball) {#key, pokeball},
    PV_THEME_ROLES(PV_ROLE)
#undef PV_ROLE
};

// Text on its background, and the least contrast it needs: 4.5:1 for text, 3:1 for the muted
// roles (hints and secondary lines). Every text role must be opaque.
struct TextPair {
    const char* fg;
    const char* bg;
    double min;
};
const TextPair kTextPairs[] = {
    {"ink", "surface", kMinTextContrast},          {"ink", "surfaceAlt", kMinTextContrast},
    {"ink", "bg", kMinTextContrast},               {"accentInk", "accent", kMinTextContrast},
    {"bandInk", "band", kMinTextContrast},         {"toastInk", "toastBg", kMinTextContrast},
    {"tabOnInk", "tabOnBg", kMinTextContrast},     {"dangerInk", "dangerFill", kMinTextContrast},
    {"accentText", "surface", kMinTextContrast},   {"accentText", "surfaceAlt", kMinTextContrast},
    {"accentText", "bg", kMinTextContrast},        {"successText", "surface", kMinTextContrast},
    {"warningText", "surface", kMinTextContrast},  {"inkMuted", "surface", kMinMutedContrast},
    {"inkMuted", "surfaceAlt", kMinMutedContrast}, {"inkMuted", "bg", kMinMutedContrast},
    {"bandMuted", "band", kMinMutedContrast},      {"toastMuted", "toastBg", kMinMutedContrast},
    {"subsetTagInk", "subsetTag", kMinTextContrast},
};

// Up to `cap` bytes of a file; false when it cannot be read. `whole`: the file ended within them.
bool read_capped(const fs::path& p, size_t cap, std::vector<uint8_t>* out, bool* whole) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    out->assign(cap, 0);
    f.read((char*)out->data(), (std::streamsize)cap);
    out->resize((size_t)f.gcount());
    char extra;
    *whole = !f.read(&extra, 1);
    return true;
}

// Where a folder or file really is: not a link, and inside `base` once every link is followed.
bool inside(const fs::path& p, const fs::path& base, std::string* why) {
    std::error_code ec;
    const fs::file_status st = fs::symlink_status(p, ec);
    if (st.type() == fs::file_type::not_found) return true; // said where it is needed (no theme.json)
    if (ec) return *why = "cannot be read", false;
    if (fs::is_symlink(st) || (st.type() != fs::file_type::directory && st.type() != fs::file_type::regular))
        return *why = "is a link (only plain folders and files are read)", false;
    const fs::path real = fs::weakly_canonical(p, ec), root = fs::weakly_canonical(base, ec);
    if (ec) return *why = "cannot be read", false;
    const std::string r = real.generic_string(), b = root.generic_string() + "/";
    if (r.compare(0, b.size(), b) != 0) return *why = "leads outside its themes folder", false;
    return true;
}

double lum(uint32_t c) {
    auto lin = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * lin(((c >> 24) & 0xFF) / 255.0) + 0.7152 * lin(((c >> 16) & 0xFF) / 255.0) + 0.0722 * lin(((c >> 8) & 0xFF) / 255.0);
}

ThemeFile make_fallback() {
    ThemeFile t;
    t.id = kDefault;
    t.name = "Poké Ball";
    t.mark = Mark::PokeBall;
    t.builtin = true;
    for (const Role& r : kRoles) t.colours.push_back(r.pokeball);
    return t;
}

} // namespace

const std::vector<std::string>& roles() {
    static const std::vector<std::string> names = [] {
        std::vector<std::string> v;
        for (const Role& r : kRoles) v.push_back(r.name);
        return v;
    }();
    return names;
}

int role_index(const std::string& role) {
    const auto& r = roles();
    const auto it = std::find(r.begin(), r.end(), role);
    return it == r.end() ? -1 : (int)(it - r.begin());
}

uint32_t ThemeFile::colour(const std::string& role) const {
    const int i = role_index(role);
    return i >= 0 && i < (int)colours.size() ? colours[(size_t)i] : 0;
}

const ThemeFile& fallback() {
    static const ThemeFile t = make_fallback();
    return t;
}

bool valid_id(const std::string& id) {
    if (id.empty() || id.size() > kMaxId) return false;
    return std::all_of(id.begin(), id.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_'; });
}

bool parse_colour(const std::string& s, uint32_t* out) {
    if ((s.size() != 7 && s.size() != 9) || s[0] != '#') return false;
    uint32_t v = 0;
    for (size_t i = 1; i < s.size(); i++) {
        const char c = s[i];
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) return false;
        v = v * 16 + (uint32_t)d;
    }
    if (s.size() == 7) v = (v << 8) | 0xFF;
    if (out) *out = v;
    return true;
}

double contrast(uint32_t a, uint32_t b) {
    const double la = lum(a), lb = lum(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

bool parse_theme(const std::string& id, const std::string& text, ThemeFile* out, std::string* err) {
    auto fail = [&](const std::string& why) {
        if (err) *err = why;
        return false;
    };
    if (!valid_id(id)) return fail("its folder name is not a theme id (a-z, 0-9, - and _, at most 32)");
    if (text.size() > kMaxFile) return fail("theme.json is larger than 64 KiB");
    std::string perr;
    const Json j = Json::parse(text, &perr);
    if (!perr.empty() || !j.is_object()) return fail("theme.json is not a JSON object" + (perr.empty() ? "" : " (" + perr + ")"));
    if (j.has("version") && j["version"].as_int(0) != 1) return fail("theme.json version is not 1");
    ThemeFile t;
    t.id = id;
    t.name = j["name"].as_string("");
    while (!t.name.empty() && (t.name.back() == ' ' || t.name.front() == ' '))
        t.name = t.name.back() == ' ' ? t.name.substr(0, t.name.size() - 1) : t.name.substr(1);
    if (t.name.empty()) return fail("no \"name\"");
    if (std::any_of(t.name.begin(), t.name.end(), [](char c) { return (unsigned char)c < 0x20; }))
        return fail("its name has a control character");
    if (utf8_length(t.name) > kMaxName) return fail("its name is longer than 24 characters");
    if (j.has("dark") && !j["dark"].is_bool()) return fail("\"dark\" is not true or false");
    t.dark = j["dark"].as_bool(false);
    const std::string mark = j["mark"].as_string("disc");
    if (mark == "pokeball") t.mark = Mark::PokeBall;
    else if (mark == "ultraball") t.mark = Mark::UltraBall;
    else if (mark == "disc") t.mark = Mark::Disc;
    else return fail("\"mark\" is not pokeball, ultraball or disc");
    const Json& colours = j["colours"];
    if (!colours.is_object()) return fail("no \"colours\" object");
    t.colours = fallback().colours;
    std::vector<bool> given(t.colours.size(), false);
    for (const auto& [key, value] : colours.members()) {
        const int i = role_index(key);
        if (i < 0) return fail("\"" + key + "\" is not a colour role");
        uint32_t c = 0;
        if (!value.is_string() || !parse_colour(value.as_string(), &c)) return fail("\"" + key + "\" is not a colour (#RRGGBB or #RRGGBBAA)");
        t.colours[(size_t)i] = c;
        given[(size_t)i] = true;
    }
    t.defaulted = (int)std::count(given.begin(), given.end(), false);
    for (const char* opaque : {"bg", "surface", "surfaceAlt", "band"})
        if ((t.colour(opaque) & 0xFF) != 0xFF) return fail(std::string("\"") + opaque + "\" must be opaque");
    for (const TextPair& p : kTextPairs) {
        if ((t.colour(p.fg) & 0xFF) != 0xFF) return fail(std::string("\"") + p.fg + "\" must be opaque (it is text)");
        const double c = contrast(t.colour(p.fg), t.colour(p.bg));
        if (c < p.min) {
            char buf[160];
            std::snprintf(buf, sizeof buf, "\"%s\" on \"%s\" has a contrast of %.1f:1 (at least %.0f%s:1)", p.fg, p.bg, c,
                          std::floor(p.min), p.min > std::floor(p.min) ? ".5" : "");
            return fail(buf);
        }
    }
    if (out) *out = std::move(t);
    return true;
}

bool png_size(const std::vector<uint8_t>& b, int* w, int* h) {
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (b.size() < 24 || !std::equal(sig, sig + 8, b.begin()) || std::string(b.begin() + 12, b.begin() + 16) != "IHDR") return false;
    auto be = [&](size_t at) { return (uint32_t)b[at] << 24 | (uint32_t)b[at + 1] << 16 | (uint32_t)b[at + 2] << 8 | b[at + 3]; };
    const uint32_t ww = be(16), hh = be(20);
    if (ww > 0x7FFFFFFF || hh > 0x7FFFFFFF) return false;
    *w = (int)ww;
    *h = (int)hh;
    return true;
}

bool check_picture(const fs::path& file, std::vector<uint8_t>* out, std::string* why) {
    std::vector<uint8_t> b;
    bool whole = false;
    if (!read_capped(file, kMaxPicture + 1, &b, &whole)) return *why = "mark.png cannot be read", false;
    if (!whole || b.size() > kMaxPicture) return *why = "mark.png is larger than 256 KiB", false;
    int w = 0, h = 0;
    if (!png_size(b, &w, &h)) return *why = "mark.png is not a PNG picture", false;
    if (w < 1 || h < 1 || w > kMaxPictureSide || h > kMaxPictureSide) return *why = "mark.png is larger than 512 x 512 pixels", false;
    *out = std::move(b);
    return true;
}

bool natural_less(const std::string& a, const std::string& b) {
    auto digit = [](char c) { return c >= '0' && c <= '9'; };
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (digit(a[i]) && digit(b[j])) {
            size_t ie = i, je = j;
            while (ie < a.size() && digit(a[ie])) ie++;
            while (je < b.size() && digit(b[je])) je++;
            size_t iz = i, jz = j; // the number without its leading zeros
            while (iz + 1 < ie && a[iz] == '0') iz++;
            while (jz + 1 < je && b[jz] == '0') jz++;
            if (ie - iz != je - jz) return ie - iz < je - jz;
            const int c = a.compare(iz, ie - iz, b, jz, je - jz);
            if (c != 0) return c < 0;
            if (ie - i != je - j) return ie - i < je - j; // "1" before "01"
            i = ie;
            j = je;
            continue;
        }
        if (a[i] != b[j]) return (unsigned char)a[i] < (unsigned char)b[j];
        i++;
        j++;
    }
    return a.size() - i < b.size() - j;
}

Found load(const fs::path& app_dir, const fs::path& player_dir) {
    Found f;
    for (const fs::path& base : {app_dir, player_dir}) {
        const bool builtin = base == app_dir;
        std::error_code ec;
        if (base.empty() || !fs::is_directory(base, ec)) continue;
        std::vector<fs::path> dirs;
        for (fs::directory_iterator it(base, ec), end; !ec && it != end; it.increment(ec)) {
            if (!it->is_directory(ec)) continue;
            if (dirs.size() >= kMaxFolders) {
                f.problems.push_back(platform::path_utf8(base) + ": more than 64 folders, the rest are not read");
                break;
            }
            dirs.push_back(it->path());
        }
        std::sort(dirs.begin(), dirs.end(), [](const fs::path& a, const fs::path& b) {
            return natural_less(platform::path_utf8(a.filename()), platform::path_utf8(b.filename()));
        });
        for (const fs::path& d : dirs) {
            const std::string id = platform::path_utf8(d.filename());
            const std::string where = platform::path_utf8(d);
            if (f.themes.size() >= kMaxThemes) {
                f.problems.push_back(where + ": left out, more than 32 themes");
                continue;
            }
            if (std::any_of(f.themes.begin(), f.themes.end(), [&](const ThemeFile& t) { return t.id == id; })) {
                f.problems.push_back(where + ": left out, a theme \"" + id + "\" is already there");
                continue;
            }
            std::string why;
            if (!inside(d, base, &why)) {
                f.problems.push_back(where + ": left out, the folder " + why);
                continue;
            }
            const fs::path file = d / "theme.json";
            if (!inside(file, base, &why)) {
                f.problems.push_back(where + ": left out, theme.json " + why);
                continue;
            }
            std::vector<uint8_t> bytes;
            bool whole = false;
            if (!fs::is_regular_file(fs::symlink_status(file, ec)) || !read_capped(file, kMaxFile + 1, &bytes, &whole)) {
                f.problems.push_back(where + ": left out, no theme.json");
                continue;
            }
            if (!whole || bytes.size() > kMaxFile) {
                f.problems.push_back(where + ": left out, theme.json is larger than 64 KiB");
                continue;
            }
            ThemeFile t;
            std::string err;
            if (!parse_theme(id, std::string(bytes.begin(), bytes.end()), &t, &err)) {
                f.problems.push_back(where + ": left out, " + err);
                continue;
            }
            t.builtin = builtin;
            t.folder = d;
            const fs::path pic = d / "mark.png";
            if (fs::exists(fs::symlink_status(pic, ec))) {
                if (!inside(pic, base, &why)) f.problems.push_back(where + ": mark.png " + why + ", the theme's mark is drawn instead");
                else if (!check_picture(pic, &t.picture_png, &why)) f.problems.push_back(where + ": " + why + ", the theme's mark is drawn instead");
                else t.picture = pic;
            }
            f.themes.push_back(std::move(t));
        }
    }
    if (std::none_of(f.themes.begin(), f.themes.end(), [](const ThemeFile& t) { return t.id == kDefault; })) {
        f.problems.push_back(std::string("no ") + kDefault + " theme folder: the built-in one is used");
        f.themes.insert(f.themes.begin(), fallback());
    }
    return f;
}

std::vector<std::string> ids(const std::vector<ThemeFile>& found) {
    std::vector<std::string> v;
    for (const ThemeFile& t : found) v.push_back(t.id);
    return v;
}

std::string theme_for(const std::vector<std::string>& found, const std::string& stored) {
    return std::find(found.begin(), found.end(), stored) != found.end() ? stored : std::string(kDefault);
}

std::string theme_step(const std::vector<std::string>& found, const std::string& id, int dir) {
    if (found.empty()) return id;
    const auto it = std::find(found.begin(), found.end(), theme_for(found, id));
    const int at = it == found.end() ? 0 : (int)(it - found.begin()), n = (int)found.size();
    if (dir == 0) return found[(size_t)((at + 1) % n)];
    return found[(size_t)std::clamp(at + (dir < 0 ? -1 : 1), 0, n - 1)];
}

} // namespace pv::app::themes
