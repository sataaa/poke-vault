#include "Config.hpp"

#include <algorithm>
#include <cstdint>

#include "../platform/Fs.hpp"
#include "Catalogue.hpp"
#include "Collection.hpp"
#include "ThemeFiles.hpp"
#include "Json.hpp"

namespace pv::app {

namespace {

Json bindings_json(const std::array<int, kGbButtonCount>& arr) {
    Json o = Json::object();
    for (int i = 0; i < kGbButtonCount; i++) o.set(gb_button_id((GbButton)i), arr[i]);
    return o;
}

void read_bindings(const Json& o, std::array<int, kGbButtonCount>& arr) {
    if (!o.is_object()) return;
    for (int i = 0; i < kGbButtonCount; i++) {
        const Json& v = o[gb_button_id((GbButton)i)];
        if (v.is_number()) arr[i] = v.as_int(kNoBinding);
    }
}

std::string trim_ws(const std::string& s) {
    size_t a = 0, b = s.size();
    // ASCII white space and the ideographic space (U+3000) typed by Japanese IMEs,
    // in any mix: repeat until neither end changes.
    for (size_t pa = SIZE_MAX, pb = SIZE_MAX; pa != a || pb != b;) {
        pa = a;
        pb = b;
        while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
        while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
        while (b - a >= 3 && s.compare(a, 3, "\xE3\x80\x80") == 0) a += 3;
        while (b - a >= 3 && s.compare(b - 3, 3, "\xE3\x80\x80") == 0) b -= 3;
    }
    return s.substr(a, b - a);
}

} // namespace

size_t utf8_length(const std::string& s) {
    size_t n = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) n++;
    return n;
}

NameCheck check_profile_name(const std::string& utf8, std::string* trimmed) {
    std::string t = trim_ws(utf8);
    if (trimmed) *trimmed = t;
    if (t.empty()) return NameCheck::Empty;
    if (utf8_length(t) > kProfileNameMax) return NameCheck::TooLong;
    return NameCheck::Ok;
}

const char* controls_shown_id(ControlsShown c) {
    switch (c) {
    case ControlsShown::Off: return "off";
    case ControlsShown::Full: return "full";
    default: return "legend";
    }
}

ControlsShown controls_shown_from(const std::string& id, bool has_old_switch, bool old_switch) {
    if (id == "legend") return ControlsShown::Legend;
    if (id == "off") return ControlsShown::Off;
    if (id == "full") return ControlsShown::Full;
    if (!id.empty()) return ControlsShown::Legend; // a value this build does not know: the default, never the old switch
    if (has_old_switch && !old_switch) return ControlsShown::Off;
    return ControlsShown::Legend;
}

bool load_config(const fs::path& file, Config* out, std::string* err) {
    *out = Config();
    std::error_code ec;
    if (!fs::exists(file, ec)) return false;
    std::string perr;
    Json j = Json::parse(platform::read_text(file), &perr);
    if (!perr.empty() || !j.is_object()) {
        // Keep the unreadable file for inspection; onboarding then writes a new one.
        fs::path aside = file;
        aside += ".broken-" + platform::timestamp_compact();
        fs::rename(file, aside, ec);
        if (err)
            *err = "config.json unreadable (" + (perr.empty() ? std::string("not an object") : perr) + "), moved to " +
                   platform::path_utf8(aside);
        return false;
    }
    out->profile_name = j["profileName"].as_string("");
    // A theme folder's id (the app shows its default when that folder is not there); anything else: the default.
    out->theme = j["theme"].as_string("");
    if (!themes::valid_id(out->theme)) out->theme = collection::current().default_theme;
    out->ui_sounds = j["uiSounds"].as_bool(true);
    out->animations = j["animations"].as_bool(true);
    out->achievements_hardcore = j["achievementsHardcore"].as_bool(true);
    out->achievements_sort = j["achievementsSort"].as_string("unlocked");
    out->achievements_on_shelf = j["achievementsOnShelf"].as_bool(true);
    out->achievement_charms = j["achievementsInPlay"].as_bool(true);
    out->subsets_note_shown = j["subsetsNoteShown"].as_bool(false);
    // Existing profiles keep their Game Boy level as the shared default.
    out->app_volume = std::clamp(j["appVolume"].as_int(j["gameVolume"].as_int(80)), 0, 100);
    out->last_app_volume = std::clamp(j["lastAppVolume"].as_int(out->app_volume ? out->app_volume : 80), 1, 100);
    const Json& c = j["controller"];
    if (c.is_object()) {
        out->controller.kind = c["kind"].as_string("xinput") == "generic" ? ControllerKind::Generic : ControllerKind::XInput;
        out->controller.index = c["index"].as_int(-1);
        // XInput has pads 0-3, generic gamepads 0-7; anything else means "none chosen".
        const int max_index = out->controller.kind == ControllerKind::XInput ? 3 : 7;
        if (out->controller.index < -1 || out->controller.index > max_index) out->controller.index = -1;
        out->controller.name = c["name"].as_string("");
    }
    const Json& b = j["bindings"];
    read_bindings(b["keyboard"], out->bindings.key);
    read_bindings(b["xinput"], out->bindings.xinput);
    read_bindings(b["gamepad"], out->bindings.generic);
    sanitize(out->bindings);
    out->saves_dir = j["savesDir"].as_string("");
    out->roms_folder = j["romsFolder"].as_string("");
    out->gba_bios = j["gbaBios"].as_string("");
    out->old_games_folder = j["installRoot"].as_string("");
    out->setup_done = j["setupDone"].as_bool(false);
    out->shell_tips = std::clamp(j["shellTips"].as_int(0), 0, 3);
    out->show_controls = controls_shown_from(j["controlsOnScreen"].as_string(""), j["showControls"].is_bool(),
                                             j["showControls"].as_bool(true));
    out->light_buttons = j["lightButtons"].as_bool(true); // missing (before the setting): on
    out->fullscreen_whole = j["fullscreenPicture"].as_string("whole") != "fit"; // missing or unknown: whole-number
    out->sgb_border = j["sgbBorder"].as_string("show") != "hide"; // missing or unknown: shown
    {
        const std::string ds = j["dsLayout"].as_string("auto");
        out->ds_layout = ds == "stacked" || ds == "side" ? ds : "auto"; // missing or unknown: Auto
    }
    out->fast_speed = fast_speed_from(j["fastForwardSpeed"].as_int(kDefaultFastSpeed));
    out->center_reminder_off = j["centerReminderOff"].as_bool(false);
    out->shelf = clean_shelf_id(j["shelf"].as_string("all")); // any console id of the catalogue; not an id: All
    // A config without a valid profile name sends the player through onboarding again.
    std::string name;
    if (check_profile_name(out->profile_name, &name) != NameCheck::Ok) return false;
    out->profile_name = name;
    return true;
}

int fast_speed_from(int stored) {
    for (int s : kFastSpeeds)
        if (s == stored) return s;
    return kDefaultFastSpeed;
}

bool save_config(const fs::path& file, const Config& c, std::string* err) {
    Json j = Json::object();
    j.set("version", 1);
    j.set("profileName", c.profile_name);
    j.set("theme", c.theme);
    j.set("uiSounds", c.ui_sounds);
    j.set("animations", c.animations);
    j.set("achievementsHardcore", c.achievements_hardcore);
    j.set("achievementsSort", c.achievements_sort);
    j.set("achievementsOnShelf", c.achievements_on_shelf);
    j.set("achievementsInPlay", c.achievement_charms);
    if (c.subsets_note_shown) j.set("subsetsNoteShown", true);
    j.set("appVolume", c.app_volume);
    j.set("lastAppVolume", c.last_app_volume);
    Json ctl = Json::object();
    ctl.set("kind", c.controller.kind == ControllerKind::Generic ? "generic" : "xinput");
    ctl.set("index", c.controller.index);
    ctl.set("name", c.controller.name);
    j.set("controller", ctl);
    Json b = Json::object();
    b.set("keyboard", bindings_json(c.bindings.key));
    b.set("xinput", bindings_json(c.bindings.xinput));
    b.set("gamepad", bindings_json(c.bindings.generic));
    j.set("bindings", b);
    j.set("savesDir", c.saves_dir);
    j.set("romsFolder", c.roms_folder);
    if (!c.gba_bios.empty()) j.set("gbaBios", c.gba_bios);
    j.set("setupDone", c.setup_done);
    j.set("shellTips", c.shell_tips);
    j.set("controlsOnScreen", controls_shown_id(c.show_controls));
    j.set("lightButtons", c.light_buttons);
    j.set("fullscreenPicture", c.fullscreen_whole ? "whole" : "fit");
    j.set("sgbBorder", c.sgb_border ? "show" : "hide");
    j.set("dsLayout", c.ds_layout);
    j.set("fastForwardSpeed", fast_speed_from(c.fast_speed));
    j.set("centerReminderOff", c.center_reminder_off);
    j.set("shelf", c.shelf);
    return platform::write_text_atomic(file, j.dump(), err);
}

} // namespace pv::app
