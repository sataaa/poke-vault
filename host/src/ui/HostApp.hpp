// The Poke Vault window: onboarding, the cartridge shelf, the running stage,
// settings and dialogs. Owns the app-layer services and drives up to four
// sessions, one per handheld on the stage.
#pragma once

#include <Siv3D.hpp>

#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "../app/Config.hpp"
#include "../app/DexPictures.hpp"
#include "../app/Paths.hpp"
#include "../app/Pokedex.hpp"
#include "../app/SaveLibrary.hpp"
#include "../app/Session.hpp"
#include "Widgets.hpp"

namespace pv::ui {

struct StartupOptions {
    std::optional<std::filesystem::path> data_dir; // --data-dir: use another data root
    uint64 log_frame_hash_at = 0;                   // --log-frame-hash N: log the host's copy of frame N
    std::vector<std::string> autoplay;              // --play <gameId>[,<gameId>...]: start those carts at start
};

struct DetectedController {
    app::ControllerKind kind;
    int index;
    String name;
};

class HostApp {
public:
    explicit HostApp(StartupOptions opts);
    ~HostApp();

    void init();
    void frame();    // one UI frame: input, then drawing
    void shutdown(); // the window is closing: turn every game off within a bounded time

private:
    enum class Tab { Library, Saves, Settings };
    enum class Modal { None, Error, MidSave, Notice, Backups, ConfirmDelete };
    enum class Zone { Content, Tabs, Row }; // Row: the top-row cartridges (keyboard)

    // One running game on the stage: its session and everything drawn for it.
    struct Handheld {
        uint64 serial = 0; // stable while indices shift
        int game = -1;     // index into m_games
        std::unique_ptr<app::Session> session;
        DynamicTexture tex;
        Image img;
        app::Frame frame;
        uint64 frame_seq = 0;
        bool have_frame = false;
        double play_t = 0;  // seconds since start (boot animation clock)
        double off_t = -1;  // power-off animation clock; -1 = not powering off
        RectF fly_from;     // where the cart left the shelf or the top row
        bool seat_played = false, power_played = false;
        std::optional<app::SessionOutcome> ended;
        std::optional<app::ControllerChoice> pad; // its own controller ("Use another controller")
        double x = 0, k = 0; // animated shell left edge and Game Boy scale
        bool placed = false;
        double audio = 0, glow = 0; // fade levels 0..1
        uint64 log_seq = 0;         // frame-rate log baseline
        double log_time = -1;
        bool live() const;          // booting or running, not powering off
    };

    // --- setup and services
    void load_games();
    void apply_theme_and_sound_prefs();
    void save_config();
    std::filesystem::path install_root() const;
    int game_index(const std::string& id) const;

    // --- frame parts
    void update_layout();
    void handle_global_keys();
    void update_handhelds();
    void update_handheld(Handheld& h, int index);
    void log_frame_rates();
    void forward_input();
    void draw_top_bar();
    void draw_top_row(double reveal);
    void draw_tabs(const Vec2& left_center, bool in_pill);
    void draw_profile(const Vec2& right_center);
    void draw_library();
    void draw_shelf(double alpha, double offset_y);
    void draw_empty_state();
    void draw_stage();
    void draw_handheld(const Handheld& h, const RectF& shell, double scale, bool powered, double open, bool audible);
    void draw_handheld_menu(Handheld& h, const RectF& shell, bool outer_left);
    void draw_cart_menu();
    double stage_reveal() const;
    void draw_saves();
    void draw_backups_modal(double scale);
    void draw_delete_modal(double scale);
    void draw_settings();
    void draw_onboarding();
    void draw_dock();
    void draw_dex();
    void draw_modal();
    void draw_toast();

    // --- actions
    void start_game(int index);
    void request_turn_off(Handheld& h);
    void set_focus(int index);
    void open_cart_menu(int game);
    void open_error(int game, const app::SessionOutcome& o);
    void open_notice(const String& kicker, const String& title, const String& body);
    void move_saves_to(const std::filesystem::path& target);
    String outcome_details(const app::SessionOutcome& o) const;
    void show_toast(const String& s);
    // What a save says about itself, read again only when the library changes.
    const app::SaveSummary& summary(const std::string& save_id);
    const app::SaveSummary& file_summary(const std::filesystem::path& file);
    String save_name(const app::SaveSummary& s) const;               // "RED", "New save"
    String save_line(const app::SaveSummary& s, bool badges) const;  // "RED · 0:17 · 3 badges"
    void open_saves_on(int game_index);
    void saves_edit_failed(app::SaveEdit r, const std::string& err);
    void switch_tab(Tab t);
    // Pokédex overlay
    void load_dex_pictures();
    void refresh_dex(); // owned species, read again only when the library changes
    void open_dex();
    void close_dex();
    void set_dex_filter(app::dex::Filter f);
    void handle_dex_keys();
    void draw_dex_tiles(const RectF& view, const Rect& clip, bool at_rest);
    double dex_max_scroll() const;
    // No dialog or Pokédex over the page, so the page (or the focused game) may use the keyboard.
    bool page_has_keys() const { return m_modal == Modal::None && !m_dex_open; }
    bool game_has_keyboard() const;
    bool running() const { return !m_hh.empty(); }
    int handheld_of_game(int game) const;     // -1 when that cart is not playing
    Handheld* handheld_by_serial(uint64 serial);
    bool at_cap() const;
    RectF content_area() const;
    std::vector<DetectedController> detect_controllers() const;
    uint32 read_controller(app::ControllerKind kind, int index) const;
    String gentle_bind_message(app::BindResult r, app::GbButton other) const;

    StartupOptions m_opts;
    app::DataPaths m_paths;
    app::Config m_cfg;
    std::unique_ptr<app::SaveLibrary> m_library;
    std::vector<app::InstalledGame> m_games;

    // stage: handhelds left to right in start order
    std::vector<std::unique_ptr<Handheld>> m_hh;
    int m_focus = -1;          // handheld with keyboard and sound
    uint64 m_next_serial = 1;
    double m_stage_t = 0;      // seconds since the first game started (shelf collapse)
    RectF m_flight_from;       // the selected cart on the shelf
    std::vector<RectF> m_row_carts; // top-row cart rects, per game, as last drawn
    std::deque<std::pair<int, app::SessionOutcome>> m_endings; // dialogs waiting for the current one to close
    double m_fps_t = 0;

    // navigation
    bool m_onboarding = false;
    Tab m_tab = Tab::Library;
    Zone m_zone = Zone::Content;
    int m_tab_focus = 0; // 0..2 the tabs, 3 the Pokédex dock
    int32 m_keys_used_frame = -1; // frame whose key press the tabs already handled
    int m_selected = 0;
    int m_detail_focus = -1; // -1 shelf, 0 Manage save, 1 Play
    Array<double> m_lift;
    double m_shelf_scroll = 0, m_shelf_target = 0; // how far the cart row is slid left, in design pixels
    double m_tab_t = 0; // time since the visible page changed

    // handheld menu
    bool m_menu_open = false;
    uint64 m_menu_serial = 0;
    bool m_menu_controllers = false;
    int m_menu_item = 1;
    double m_menu_t = 0;

    // top-row cart menu (and keyboard focus in the top row)
    int m_cart_menu = -1; // game index, -1 = closed
    double m_cart_menu_t = 0;
    int m_row_focus = 0;

    // modal
    Modal m_modal = Modal::None;
    double m_modal_t = 0;
    uint64 m_midsave_serial = 0; // the handheld the mid-save warning is about
    String m_err_title, m_err_body, m_err_details;
    String m_note_kicker, m_note_title, m_note_body;
    bool m_err_expanded = false;
    int m_modal_focus = 0;
    double m_copied_t = -1;

    // toast
    String m_toast;
    double m_toast_t = -1;

    // onboarding
    String m_name_input;
    String m_name_error;
    double m_onboard_t = 0;
    bool m_onboard_leaving = false;
    double m_onboard_leave_t = 0;

    // settings
    int m_set_focus = 0;
    int m_set_col = 0; // mapping row: 0 keyboard, 1 controller
    enum class Edit { None, ProfileName, SavesFolder };
    Edit m_edit = Edit::None;
    String m_edit_text;
    int m_capture_row = -1; // mapping row waiting for a key/button
    int m_capture_col = 0;
    int32 m_capture_armed_frame = 0; // the key that started a capture is not captured
    String m_set_message;
    double m_set_message_t = -1;
    bool m_set_message_ok = false;
    bool m_drag_game_vol = false, m_drag_ui_vol = false;
    std::vector<DetectedController> m_controllers;
    double m_controllers_t = -1;

    // saves tab
    int m_sv_cart = 0;        // index into m_games of the open cartridge
    int m_sv_pane = 0;        // keyboard: 0 cartridge list, 1 the open cartridge's saves
    int m_sv_row = 0, m_sv_col = 0;
    bool m_sv_follow = false; // scroll the focused row into view
    double m_sv_open_t = 1;   // time since the open cartridge changed
    double m_sv_scroll = 0;
    std::string m_sv_focus_save; // focus this save's row once it is listed
    uint64 m_sum_rev = 0;
    std::map<std::string, app::SaveSummary> m_summaries;
    std::map<std::filesystem::path, app::SaveSummary> m_file_summaries;
    struct SavesCache {
        uint64 rev = 0;
        int cart = -1;
        std::vector<app::SaveRecord> saves, deleted;
        std::vector<app::QuarantinedCopy> set_aside;
        std::map<std::string, size_t> deleted_backups;
        std::map<std::string, std::filesystem::path> deleted_newest;
    } m_sv_cache;

    // Pokédex overlay
    enum class DexFocus { All, Owned, Missing, Minimise, List };
    bool m_dex_open = false;
    int32 m_dex_open_frame = -1; // the click that opened it is not a click outside it
    double m_dex_k = 0;          // 0 docked .. 1 open
    DexFocus m_dex_focus = DexFocus::All;
    app::dex::Filter m_dex_filter = app::dex::Filter::All;
    double m_dex_scroll = 0; // in design pixels
    uint64 m_dex_rev = 0;
    int m_dex_size = app::dex::kGen1Size, m_dex_owned = 0;
    app::dex::Owners m_dex_owners{};
    std::vector<int> m_dex_list; // the species the filter shows
    Texture m_dex_atlas;         // every picture, in number order
    std::vector<ColorF> m_dex_backgrounds;
    std::vector<int> m_dex_swallow; // keys still held from the overlay: no game sees them until released

    // Backups / delete dialogs
    std::string m_sv_target;
    bool m_sv_target_deleted = false;
    std::vector<app::BackupInfo> m_sv_backups;

    bool m_closing = false;
};

} // namespace pv::ui
