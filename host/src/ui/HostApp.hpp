// The Poke Vault window: onboarding, the cartridge shelf, the running stage,
// settings and dialogs. Owns the app-layer services and drives up to four
// sessions, one per handheld on the stage.
#pragma once

#include <Siv3D.hpp>

#include <array>
#include <deque>
#include <filesystem>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "../app/AchievementProgress.hpp"
#include "../app/BadgeCache.hpp"
#include "../app/BadgeCase.hpp"
#include "../app/Achievements.hpp"
#include "../app/Config.hpp"
#include "../app/DistributionCart.hpp"
#include "../app/EventBox.hpp"
#include "../app/EventGifts.hpp"
#include "../app/SaveSummaries.hpp"
#include "../app/SavesPage.hpp"
#include "../app/SettingsPages.hpp"
#include "../app/ShelfLayout.hpp"
#include "../app/ControlLabels.hpp"
#include "../app/DexPictures.hpp"
#include "../app/DolphinSession.hpp"
#include "../app/GameCopies.hpp"
#include "../app/GiftWheel.hpp"
#include "../app/Gen3Link.hpp"
#include "../app/Gen3Save.hpp"
#include "../app/Collection.hpp"
#include "../app/LaunchPlan.hpp"
#include "../app/LinkRules.hpp"
#include "../platform/DsGiftHost.hpp"
#include "../platform/LinkRelay.hpp"
#include "../platform/PadFeeder.hpp"
#include "../app/Paths.hpp"
#include "../app/Pokedex.hpp"
#include "../app/RomScan.hpp"
#include "../app/FirewallSetup.hpp"
#include "../app/RuntimeInstall.hpp"
#include "../app/SaveLibrary.hpp"
#include "../app/Session.hpp"
#include "../app/Stage.hpp"
#include "../app/ToastQueue.hpp"
#include "../app/UnlockMoments.hpp"
#include "../app/ShelfMarks.hpp"
#include "../app/TrainerCard.hpp"
#include "../app/PanelKeys.hpp"
#include "../app/TransferPak.hpp"
#include "../app/WindowFrame.hpp"
#include "Strings.hpp"
#include "Widgets.hpp"

namespace pv::ui {

struct StartupOptions {
    std::optional<std::filesystem::path> data_dir; // --data-dir: use another data root
    std::vector<std::string> autoplay;              // --play <gameId>[,<gameId>...]: start those carts at start
    std::vector<std::string> autolink;              // --link <gameA>,<gameB>: with --play, join those two
    std::vector<std::string> pak;                   // --pak <saveId>: with --play pokestadium or pokestadium2, the save in the
                                                    // Transfer Pak of port 1 (the only one the game runtime has)
    std::optional<std::filesystem::path> runtime_dir; // --runtime-dir: the game runtime folder (default <exe dir>\..\retroarch)
    std::string open;                               // --open setup-runtime | setup-firewall[-continue] | game-runtime | settings
    std::string firewall_stub; // --firewall-stub <rule>,<answer>: no real prompt or rule (rule ok|missing|stale, answer accept|decline|refuse)
    double ui_step = 0;    // --ui-step S: each frame moves the UI clock by S seconds; no game pictures are shown
    double ui_freeze = -1; // --ui-freeze T: with --ui-step, the UI clock stops at T seconds
    std::string then_open; // --then-open <tab>@T: change to that tab (library|saves|settings) at T seconds of UI clock
    double then_open_at = 0;
    bool confirm_close = false; // available to muted runs with isolated data only
    std::deque<std::string> answer_close; // --answer-close: esc|close for each close confirmation, in turn
    std::deque<std::string> answer_restart; // --answer-restart: cancel|restart for each restart dialog (and keep|restart
                                            // for each offer back to the Super Game Boy), in turn
    bool settings_walk = false; // --settings-walk: Settings focus walks the rows, host.log says what was visible
    bool mute = false;          // --mute: every game is muted (checks and other runs without a listener)
    // --placeholder-games (checks only, with --mute and --data-dir): Play starts no game; each screen
    // shows a neutral pattern instead (the pictures of the project's home page).
    bool placeholder_games = false;
    bool no_sgb = false;        // --no-sgb: with --mute and --data-dir, Red and Blue start on Gambatte (checks of other things)
    double turn_off_at = -1;    // --turn-off-at S: turn every game off S seconds after the start (wall clock)
    std::optional<std::filesystem::path> roms_dir; // --roms-dir: the ROMs folder for this run (not stored)
    std::optional<std::filesystem::path> catalogue; // --catalogue (test option, with --data-dir): another games.json
    bool log_clickables = false; // --log-clickables: the empty library page logs its clickables
    bool test_pads = false;     // --test-pads: with --mute and --data-dir, games in the game runtime get the test channel
    bool relay_trace = false;   // --relay-trace: with --mute and --data-dir, the cable relay writes logs\relay-trace.log
    double unplug_at = -1;      // --unplug-at S: every cable is taken out S seconds after the start, as its menu does
    std::string achievements_server; // --achievements-server http://127.0.0.1:<port>/...: muted checks' pretend sign-in service
    std::string sign_in_user;   // --sign-in-user NAME: the sign-in card opens with this name filled in (checks)
    double sign_out_at = -1;    // --sign-out-at S: Sign out is pressed S seconds after the start (checks)
    bool inert_account = false; // --inert-account: muted games get the stored account with achievements off (checks)
    // --pick-folder: the answers of the folder dialogs (checks), each for one dialog: runtime=DIR (the game
    // runtime's "Use a folder") or roms=DIR (the ROMs folder). Once given, no real dialog opens: a dialog
    // without an answer left is cancelled, and nothing is downloaded.
    std::deque<std::pair<std::string, std::filesystem::path>> pick_folder;
    bool pick_folder_given = false;
};

struct DetectedController {
    app::ControllerKind kind;
    int index;
    String name;
};

// What a controller button is called: "A", "Menu", "Button 3".
String pad_label(app::ControllerKind kind, int code);
// What a key is called: "X", "Enter", "←".
String key_label(int vk);

// Where a Nintendo DS control is drawn on its shell, in the shell's units (a W x H units shell).
Vec2 ds_control_spot(app::ScreenShape shape, app::Control c, double W, double H);

class HostApp {
public:
    explicit HostApp(StartupOptions opts);
    ~HostApp();

    void init();
    void autostart();
    void frame();    // one UI frame: input, then drawing
    void request_close();
    void shutdown(); // the window is closing: turn every game off within a bounded time

private:
    enum class Tab { Library, Saves, Settings };
    enum class Modal { None, Error, MidSave, Notice, Backups, ConfirmDelete, ConfirmStadium, ConfirmClose, TransferPak, NotRecognised, ConfirmRoms, SignIn, Relink, SgbOffer, Gen3Link, Gen3Unplug, CatchWarn, BoxWarn, CenterNote, TrainerCard, SecondCopy, GbaRestart, EventGift, GiftStop, MovingSaves };
    enum class Zone { Content, Tabs, Row, Frame }; // Row: the top-row cartridges; Frame: the title strip's buttons

    // One running game on the stage: its session and everything drawn for it. Pokémon
    // Stadium is one too; it is always alone there, and drawn as a TV and its console.
    struct Handheld {
        uint64 serial = 0; // stable while indices shift
        int game = -1;     // index into m_games
        // Its copy of the game: 1, or 2 for a second copy of a game whose cable group links it with
        // itself (its own save, achievements off). Kept across restarts on another core.
        int copy = 1;
        std::unique_ptr<app::Session> session;
        DynamicTexture tex;
        Texture gba_placeholder; // a check's stand-in picture on the Game Boy Advance beside the TV
        Image img;
        app::Frame frame;
        uint64 frame_seq = 0;
        bool have_frame = false;
        double play_t = 0;  // seconds since start (boot animation clock)
        double off_t = -1;  // power-off animation clock; -1 = not powering off
        RectF fly_from;     // where the cart left the shelf or the top row
        bool seat_played = false, power_played = false;
        app::AchievementsNote ra_note = app::AchievementsNote::None; // the last one told to the player
        bool ra_end_seen = false; // its end made the achievements view ask again
        bool ra_times_asked = false; // its session start with the service has been sent (once a session)
        uint32_t ra_test_loaded = 0; // the checks: as if RetroArch said "Game N loaded" with the account
        std::string ra_test_user;    // the checks: the account signed in at that moment
        std::optional<app::SessionOutcome> ended;
        double x = 0, y = 0; // animated shell top left
        double p = 0;        // animated whole multiple of its picture (app::StageSlot::picture)
        bool placed = false;
        double audio = 0, glow = 0, gba_glow = 0; // fade levels 0..1 (gba_glow: a GameCube game's Game Boy Advance has the keys)
        uint64 log_seq = 0;         // frame-rate log baseline
        double log_time = -1;
        bool live() const;          // booting or running, not powering off
        RectF screen;               // the drawn screen in this frame, empty when not drawn
        RectF gba_screen;           // a GameCube game's Game Boy Advance screen this frame, empty when none
        RectF last_screen, last_gba_screen; // the same, as last drawn (the toasts are placed before this frame's drawing)
        bool keys_on_gba = false;   // its Game Boy Advance window had the keys last (they go back there)
        // Each drawn button's light (app::Control order): a key that works it held lights it.
        std::array<double, 32> lit{}, gba_lit{}; // gba_lit: a GameCube game's Game Boy Advance
        int gba_clicks_seen = 0;    // clicks on its Game Boy Advance screen already acted on
        bool screen_open = false;   // its power-on line has fully opened
        bool settled = false;       // it is at its place and size on the stage
        int controller_index = -1;
        mutable bool booting_logged = false; // host.log has said Booting… is shown
        // Red and Blue: on mGBA as a Super Game Boy (8:7 picture with its border), or on Gambatte.
        bool sgb = false;
        bool from_sgb = false; // on Gambatte for a cable after starting as a Super Game Boy: an unplug offers the way back
        bool sgb_border = true; // as a Super Game Boy: its border shown (as Settings said when it started): else a Game Boy's picture
        // A Nintendo DS game: its screens' arrangement, chosen when it started (DsStacked or DsSide).
        app::ScreenShape ds_shape = app::ScreenShape::DsStacked;
        // ToLink: a Game Boy Advance game to the link core (gpSP); FromLink: back to mGBA.
        // ToWifi: a Nintendo DS game with its Wi-Fi on, for an event gift.
        enum class Restart { None, ToGambatte, ToSgb, ToLink, FromLink, ToWifi };
        Restart restart = Restart::None; // turning off to start again on the other core
        double restart_t = -1;           // when that was asked (Scene::Time), for the restart's time in host.log
        bool restarting = false;         // started again: its last still shows until the new window does
        bool drawn_sgb = false;          // the screen shape drawn: the old one while restarting (no stretched still)
        bool off_wanted = false;         // turned off by the player while a restart was under way: it ends
        bool link_core = false;          // a Game Boy Advance game on the link core: linked, achievements off
        mutable bool badge_logged = false; // host.log has said where its achievements-off badge is
        std::string screen_logged;         // where host.log last said its settled screen is (checks only)
        mutable bool fast_tag_logged = false; // host.log has said where its fast-forward tag is (while shown)
        app::charms::Tracker charms;                    // its achievements in play
        app::charms::ListAsk list_ask;                  // the list they come from, when there is none yet
        uint64_t live_seq = 0;                          // the emulator's last word on them
        std::map<uint32_t, app::StageRect> charm_at;    // where each charm hung in the frame before
        std::map<uint32_t, std::string> charm_said;     // what host.log last said of each
        bool charm_hold = false;                        // the checks: its charms stand still
        std::vector<app::charms::Live> charm_test;      // the checks: instead of the emulator's
    };

    // One drawn link cable. The relay says which cables exist; this follows it
    // and outlives it by the unplug animation.
    struct DrawnCable {
        uint64 id = 0, a = 0, b = 0; // cable id, handheld serials
        double in_t = -1;            // plug-in clock; -1: the new handheld is still rising
        double out_t = -1;           // unplug clock; -1: still connected
        int clicks = 0;              // plug clicks played
        bool plugged = false;        // both games have been told
        bool talking = false;        // the two games have exchanged bytes: no more pulse
        uint64 waited_for = 0;       // the game the last "Waiting for" toast named
        bool logged = false;         // host.log has the plug ends and the screens
        String names;                // "Red ⇄ Blue"
        Vec2 from{0, 0}, to{0, 0};   // its ports, as last seen
        app::CableRoute route;       // the way it runs, as last laid out
        double scale = 1;            // line width relative to 3x at 1080p
        bool placed = false;
        std::vector<Vec2> points;    // the line as last drawn
        std::vector<bool> visible;   // per segment: not behind a handheld in between
    };

    enum class MenuItem { TurnOff, Fullscreen, KeepPlaying, GbaRestart, Unplug, Connect, CablePartner, CableUnavailable, Achievements, SecondCopy, ControlsCard, FastForward, EventGift };
    struct MenuEntry {
        MenuItem kind;
        int index = -1;    // FastForward: 1 it is on, 0 off, -1 it cannot (`target` says why)
        uint64 target = 0; // CablePartner: handheld serial; Unplug: cable id; FastForward: why it is off (app::FastOff)
        String label;
    };

    // --- setup and services
    void load_catalogue(); // games.json, checked; before the save library is loaded
    void load_games();
    // The ROMs folder (HostRoms.cpp)
    void init_roms();
    void poll_roms();
    Point client_on_screen(Point client) const; // a point of the window's inside on the screen
    // GameCube discs are looked at with DolphinTool once Dolphin is installed; the Game Boy
    // Advance BIOS is the scan's or the one chosen in Settings.
    void update_disc_probe();
    std::optional<app::RomSource> gba_bios_source() const;
    // Where the BIOS comes from, worked out again only when the chosen file or the ROMs folder's
    // files change (the Settings row and Play use the same answer).
    struct BiosLook {
        enum class State { None, Chosen, ChosenMissing, ChosenWrong, Found } state = State::None;
        std::optional<app::RomSource> source;
        std::string found_path; // the ROMs folder's BIOS, relative
        std::string key;
    };
    const BiosLook& gba_bios_look() const;
    // The player's Nintendo DS BIOS and firmware the ROMs folder scan found (Settings, a DS game's start).
    const app::DsSystemFiles& ds_system_files() const;
    mutable app::DsSystemFiles m_ds_files; // ds_system_files(), for the ROMs folder view of this key
    mutable std::string m_ds_files_key;
    mutable BiosLook m_bios_look;
    void choose_gba_bios();
    void rebuild_games();
    std::string roms_folder() const; // the folder in use, UTF-8; empty: none
    void pick_roms_folder();        // the Windows folder picker, then a scan of the chosen folder
    void choose_roms_folder(const std::string& folder);
    void handle_dropped_files();
    int not_recognised_count() const;
    String rom_note(const app::RomEntry& e) const; // "Looks like Pokémon Crystal Version (Rev A) …"
    static String nr_group_title(app::NotRecognisedGroup g); // a Not recognised group's heading, "{}" for its count
    void open_not_recognised();
    void draw_not_recognised_modal(double scale);
    void draw_confirm_roms_modal(double scale);
    // The rising count and Cancel of a running scan; true when Cancel was pressed.
    bool draw_roms_progress(const RectF& r, bool cancel_focused);
    bool draw_text_link(const String& label, const Vec2& left_center, double size); // a quiet link; true when pressed
    void draw_roms_step(const RectF& body, const RectF& primary_slot, bool keys, bool* leave);
    void start_arrival(); // the found carts drop onto the shelf one by one
    double cart_drop(int game, bool* landed); // 0..1 how far the cart has dropped in; 1 when it is not dropping
    String cart_block_reason(int game) const; // why this cart cannot start now, empty when it can
    app::PlayRoute route(int game) const;     // the game runtime, or not yet
    void apply_theme_and_sound_prefs();
    void save_config();
    int game_index(const std::string& id) const;
    // The game a dialog or a waiting start held, looked up at the answer: its place now; -1 when none
    // is held, or when it left the shelf (then host.log and a toast say so, and nothing happens).
    int held_game_now(const app::HeldGame& held, const char* what);
    void log_held_games();

    // --- frame parts
    void run_frame();
    void update_layout();
    void handle_global_keys();
    void update_handhelds();
    void update_handheld(Handheld& h, int index);
    void log_frame_rates();
    void draw_top_bar();
    void draw_top_row(double reveal);
    void draw_tabs(const Vec2& left_center, bool in_pill);
    RectF draw_profile(const Vec2& right_center);
    bool profile_name_shown() const; // wide pages only; else the avatar alone
    double profile_width() const;
    void draw_library();
    // The page under the top bar, through the page layer: a page change cross-fades the old
    // page's last picture with the live new page (motion::page_blend).
    void draw_page_layer(bool stage);
    void draw_current_page(bool stage);
    void begin_page_change(int dir); // dir +1: to a later tab or a sub-page, -1: back
    void draw_shelf(double alpha, double offset_y);
    void draw_empty_state();
    // --- shelves: the cartridge row by console (config.json "shelf")
    void refresh_shelves(bool rebuilt = false);   // the tabs and the carts on the shown shelf, every frame
    void set_shelf(app::Shelf s, const char* how); // the player's choice: kept in config.json
    void step_shelf(int dir, const char* how);     // the next (+1) or previous (-1) tab, round
    bool on_shelf(int game) const;
    int shelf_pos(int game) const;                 // its place among the shown carts, -1: not shown
    void draw_shelf_tabs(double y, double alpha, bool live); // the library page's tabs
    // One console chip, as the library's shelves and the Saves page draw them (the shown one in the
    // accent); `games` for its tooltip. True when it was clicked.
    bool shelf_chip(const RectF& r, const app::Shelf& s, const String& label, bool on, bool focused, bool live, int games);
    // A row of console chips in `room`: the consoles' names, their short names when the names do not
    // fit, narrowed (ending in "…") only when even those do not.
    struct ChipRow {
        std::vector<String> labels;
        std::vector<double> widths;
    };
    ChipRow shelf_chip_row(const std::vector<app::Shelf>& shelves, double room) const;
    void draw_row_shelves(const RectF& area, bool live);      // the top row's shelf switcher
    String shelf_name(const app::Shelf& s, bool short_name) const; // "All", or the console's name from games.json
    void lay_out_shelf();                                     // the boards of the shown shelf (m_shelf_layout)
    double shelf_plaque_size() const;                         // the consoles' names on the boards (reference px)
    double shelf_width() const;                               // the library's content width (reference px)
    // --- the shelf's achievement marks (from the kept lists only)
    const app::marks::Mark& shelf_mark(int game);              // this frame's mark of a game (none: an empty one)
    void update_shelf_marks();                                 // m_marks for this frame
    void draw_shelf_mark(int game, const RectF& base, const RectF& front, const ColorF& board, bool live); // strip, pin, plaque
    void land_shelf_marks();                                   // the waiting moments land (the Library shows)
    bool mark_settling(const std::string& game) const;          // its mark still waits or lands
    bool marks_signed_in() const { return m_ra.has_value() && !m_ra_signing_out; }
    app::marks::Line detail_line();                            // the selected game's card line (one rule for focus and drawing)
    bool draw_detail_line(const Vec2& left_center, double max_w, bool focused); // the card's line; true: pressed
    void open_detail_line(const char* how);                    // the line pressed: the achievements panel opens (or takes the keys)
    void draw_stage();
    void draw_handheld(const Handheld& h, const RectF& shell, bool powered, double open, bool audible);
    void draw_gba_handheld(const Handheld& h, const RectF& shell, bool powered, double open, bool audible);
    void draw_mini_handheld(const Handheld& h, const RectF& shell, bool powered, double open, bool audible);
    void draw_ds_handheld(const Handheld& h, const RectF& shell, bool powered, double open, bool audible);
    void draw_handheld_screen(const Handheld& h, const RectF& scr, double hs, bool powered, double open);
    void draw_speaker_badge(const Circle& spk, double hs, bool audible);
    // Its shape on the stage (`drawn`: the one drawn while it restarts on another core) and its shell.
    app::ScreenShape shape_of(const Handheld& h, bool drawn = false) const;
    app::ShellGeometry geometry_of(const Handheld& h) const;
    app::StageRect stage_keep_clear() const; // the Pokédex dock, which no handheld may cover
    // app::stage_layout for this page, the dock kept clear; kept until its inputs change. `what_if`:
    // a stage about to be (a start, a restart, the port a dropped cart would plug into), kept apart
    // so the drawn stage is not laid out again.
    std::vector<app::StageSlot> stage_slots(const std::vector<app::ScreenShape>& shapes, int focus, bool what_if = false);
    // Its shape once a restart asked for is done (Gambatte: the Game Boy's; back to mGBA: the Super Game Boy's).
    app::ScreenShape target_shape(const Handheld& h) const;
    void place_game_windows(); // where the game runtime's windows go this frame, and whether they show
    bool game_windows_covered() const; // something is drawn where the game windows are
    void draw_handheld_menu(Handheld& h, const RectF& shell, bool outer_left);
    void click_running_game(int index, double boot_animation);
    // One game fullscreen, from its handheld's menu (HostStage.cpp): the window goes fullscreen as
    // F11 makes it, and the page shows only that game's picture, as large as it fits, black around.
    Handheld* solo() const;                   // the handheld shown so, nullptr: the stage as usual
    bool showable(const Handheld& h) const;   // it can be shown so (app::solo_can_show)
    int solo_index() const;                   // the shown handheld's index, -1: none
    void enter_solo(Handheld& h);
    void leave_solo(const char* why);         // back to the stage as it was
    void update_solo();                       // the view follows the focus, or ends (app::solo_after)
    void draw_solo(Handheld& h);
    app::SoloSystem solo_system(const Handheld& h) const; // which picture the view shows (app::solo_picture)
    RectF solo_rect(const Handheld& h) const;     // where the view puts the game's picture on this page
    void begin_solo_motion(motion::SoloKind kind, const Handheld& h, uint64 old_serial = 0);
    void end_solo_motion(const char* how);
    void draw_solo_fly();                         // the picture shrinking back onto its handheld (after leaving)
    bool solo_flying() const { return m_solo_mo.active(); }
    bool solo_hides_screen(const Handheld& h) const; // its handheld's screen is left empty while its picture flies onto it
    void set_fullscreen_whole(bool whole, const char* why); // Settings' Fullscreen picture: Whole-number or Fit
    void set_sgb_border(bool shown, const char* why);       // Settings' Super Game Boy border: Show or Hide
    std::string m_bios_note_logged;                         // what host.log last said of the BIOS row's note (checks)
    // Pokémon Stadium (HostStadium.cpp)
    bool is_n64(int game) const;
    // A game that runs alone on the stage: a TV game (is_n64) or a Nintendo DS game.
    bool runs_alone(int game) const;
    // The running game that runs alone (a TV game or a DS game), or null.
    Handheld* alone_game() const;
    // The words of an alone game's start, from the running games (those not turning off).
    app::AloneWords alone_words_for(int game) const;
    String alone_note(int game) const; // "… runs on its own: …"
    bool game_is_gba(int game) const;
    // The screen a cartridge's game shows on the stage: a Game Boy Advance's, a Pokémon mini's, else
    // a Game Boy's (a Super Game Boy's with its border when `super_game_boy`).
    app::ScreenShape cart_shape(const app::CatalogGame& g, bool super_game_boy) const; // a Game Boy Advance cartridge on the shelf (false out of range)
    Handheld* stadium() const; // its session and screen while it is on the stage
    void turn_off_and_start(int game);
    void draw_stadium_stage(Handheld& h);
    void draw_tv(const Handheld& h, const app::TvLayout& l, const Vec2& offset, double open);
    void draw_console(const Handheld& h, const app::TvLayout& l, const Vec2& offset, bool powered);
    void draw_gamecube(const Handheld& h, const app::TvLayout& l, const Vec2& offset, bool powered);
    void draw_stadium_modal(double scale);
    // The key caps on the running games' controls (HostControls.cpp): on a handheld's buttons, on a
    // controller drawn beside the TV, and the keys of a GameCube's Game Boy Advance beside its
    // screen. They follow the device used last (the keys, or a controller, for the host or a game),
    // never take input and never cover a game picture.
    // Settings' "Show controls on screen": Legend (one line for the focused game in a band at the
    // page's bottom, the TV's controller drawn without caps), Off, or Full (a cap on every button).
    app::ControlsShown controls_shown() const;
    void set_controls_shown(app::ControlsShown v, const char* why);
    void update_controls_device();
    // A key held lights the button it works on the game that has the keys (and only there).
    void update_control_lights(double dt);
    // The light of control `c` of `h` (0..1), drawn by the handheld and controller drawings.
    double control_lit(const Handheld& h, app::Control c, bool gba = false) const;
    void draw_control_light(const Vec2& center, double r, double level) const;
    void draw_control_light(const RectF& r, double round, double level) const;
    std::vector<app::ControlCap> controls_of(const Handheld& h, app::ControlSet set) const;
    std::vector<app::LegendPair> legend_of(const Handheld& h, app::ControlSet set) const;
    void draw_handheld_caps(const Handheld& h, const RectF& shell, bool hovered, const std::vector<RectF>& screens,
                            const std::vector<RectF>& shells);
    // Legend: the focused handheld's line in the band at the page's bottom (or, without room there,
    // a card beside a handheld while the pointer is over it).
    void draw_stage_legend(const std::vector<RectF>& shells, const std::vector<RectF>& screens, int over);
    double legend_band_h() const; // the band's height, 0 when the legend has none (Off, Full)
    void draw_tv_controls(const Handheld& h, const app::TvLayout& l, double offset_x, const RectF& gba_body);
    // The Transfer Pak picker (HostTransferPak.cpp)
    enum class PakPhase { Choose, Leaving, Loading };
    void open_transfer_pak(int game);
    void draw_transfer_pak();
    void draw_pak_cart(const app::pak::Cart& c, const RectF& r);
    void draw_pak_loading(const std::vector<RectF>& from, double t);
    void draw_pak_guide(const Vec2& left_center, bool* choose, bool* start, bool* back);
    void draw_pak_pills(const Handheld& h, const app::TvLayout& l, double offset_y);
    void leave_transfer_pak(bool with_carts, bool start);
    void finish_transfer_pak();
    void toggle_pak_cart(int cart);
    bool refresh_pak(); // false: a picked save was taken out
    bool pak_holds(int game) const; // the picker shows this game's cartridge
    int pak_port(int game) const;   // the port this game's cartridge is in while Stadium runs, 0 = none
    uint32 dialog_input(); // Game Boy buttons a controller pressed in this frame, for a dialog
    std::vector<MenuEntry> handheld_menu_entries(const Handheld& h) const;
    void open_handheld_menu(Handheld& h, int pad);
    void close_handheld_menu();
    void handle_pad_menu();
    // --- the controller in the games (HostPadNav.cpp). It plays one game: the focused one, while it has
    // the keyboard. On a shared stage the app passes its buttons on as keys (PadFeeder); a game that
    // runs alone reads it itself.
    bool fed(const Handheld& h) const { return !runs_alone(h.game); }
    app::feed::Place pad_place() const; // where the app sends the controller now
    bool game_has_pad() const { return pad_place() != app::feed::Place::None; }
    bool gba_has_pad(const Handheld& h) const; // a GameCube game whose Game Boy Advance has the keys, so the controller
    int places_to_play() const;  // the open games, and a GameCube game's Game Boy Advance
    void switch_tv_gba(Handheld& h); // the keys and the controller go to its other window
    void update_pad_feed();
    bool plays(int pad) const;   // this controller (pad_key) may play: Settings' choice, or any when none is chosen
    void pick_handheld(int key); // what F1-F4, Ctrl+Tab and R3 do with a handheld
    int next_open_game(int dir) const; // -1: no other one
    // --- fast-forward (HostStage.cpp): the app's own toggle per handheld, by the left stick pressed
    // in (L3), Ctrl+F or the handheld's menu; never on a cable. The state lives in the session, so
    // a stop or a restart forgets it.
    app::FastSide fast_side(const Handheld& h) const;
    String fast_off_reason(app::FastOff off, bool short_line) const;
    void toggle_fast(Handheld& h, const char* how);
    void handle_pad_fast();
    // Turns fast-forward off in both games before a cable joins them; false when one could not be.
    bool fast_off_for_cable(uint64 a, uint64 b);
    void draw_fast_tag(const Handheld& h, const RectF& body, double hs, bool in_frame = false);
    void draw_cart_menu();
    // A top-row cart dragged down onto the stage (HostStage.cpp).
    void begin_cart_drag(int game, const RectF& cart);
    void update_cart_drag();
    void cancel_cart_drag(); // Esc: the dragged cart flies back
    void ask_turn_off_for(int index); // the confirm before Stadium turns the running games off
    String link_refusal_note(int game, const Handheld* target) const; // why it cannot start joined to `target`
    bool cart_menu_connect(int game, bool* link, String* note) const;  // the cart menu's Start connected
    String drop_refusal(int game, int over) const;                      // why a drop on handheld `over` cannot start connected
    bool m_cart_test_connect = false;                                   // --then-open cart-connect: pressed on the next frame
    double stage_reveal() const;
    void draw_saves();
    void set_saves_chip(app::Shelf chip, const char* how); // the Saves page's console chip
    void saves_type(char32 ch, const char* how);                  // type to jump on the Saves page
    void draw_backups_modal(double scale);
    void draw_delete_modal(double scale);
    void draw_settings();
    // Settings shows `c`, the keys on its settings (`at_account`: on the RetroAchievements account's button).
    void open_settings(app::settings::Category c, const char* how, bool at_account = false);
    void set_settings_category(app::settings::Category c, const char* how);
    void settings_message(const String& s, bool ok); // the line under the category's settings
    void commit_settings_edit();                      // Enter (or a click) on the field being typed in
    double draw_settings_rows(app::settings::Category c, double x, double y, double w, double top, bool keys, int activate, int adjust);
    void draw_onboarding();
    // The game runtime (HostRuntime.cpp)
    struct UiButton {
        RectF r;
        String label;
        ButtonKind kind;
        bool enabled;
        int id;
        double font;
        bool toggle = false; // drawn as a switch showing `on`
        bool on = false;
        bool link = false;   // drawn as a link (accent text, underlined when focused or hovered)
    };
    void init_runtime();
    void poll_runtime();
    bool runtime_ready() const;
    String play_block_reason() const; // empty when games may start
    void runtime_pick_folder();
    void open_runtime_page(); // Settings, at Game runtime & BIOS
    String runtime_error_text() const;
    int run_buttons(const std::vector<UiButton>& buttons, int& focus, bool keys); // the id pressed, or -1
    void draw_runtime_progress(const RectF& r, bool compact);
    void draw_runtime_error(const RectF& area);
    void draw_runtime_step(const RectF& body, const RectF& primary_slot, bool keys, bool* leave);
    // The Game runtime & BIOS category's settings from y; returns the y below them.
    double draw_runtime_pane(double x0, double y, double cw, std::vector<UiButton>& buttons);
    void runtime_pane_press(int id);
    static constexpr int kBiosChoose = 950; // the Game Boy Advance BIOS row's Choose… button
    double draw_bios_row(double x, double y, double w, std::vector<UiButton>& buttons);
    std::string m_ds_bios_note_logged; // what the checks were last told of the DS BIOS row
    double draw_runtime_top_pill(double right);
    // The firewall rule (HostFirewall.cpp)
    void init_firewall();
    void poll_firewall();
    String firewall_outcome_text() const;
    void draw_firewall_step(const RectF& body, const RectF& primary_slot, bool keys, bool* leave);
    // The Firewall rule row of the Game runtime page and the lines under it; returns the next y.
    double draw_firewall_row(double x0, double y, double cw, std::vector<UiButton>& buttons);
    // RetroAchievements (HostAchievements.cpp)
    static constexpr int kRaSignIn = 800, kRaSignOut = 801, kRaHardcore = 802, kRaList = 803, kRaShelf = 804, kRaSubsets = 805, kRaCharms = 806;
    void init_achievements();
    void poll_achievements();
    // The RetroAchievements category's settings from y; returns the y below them.
    double draw_achievements_pane(double x0, double y, double cw, std::vector<UiButton>& buttons);
    void achievements_page_press(int id);
    void open_sign_in();
    void draw_sign_in_modal(double scale);
    void draw_achievements_step(const RectF& body, const RectF& primary_slot, bool keys, bool* leave); // the first run's
    String m_onb_ra_line; // the achievements step: the last failed sign-in's line, kept after the card closes
    void sign_out();
    void clear_sign_in_card(); // the job dropped and the password cleared: the card is gone
    std::optional<app::SessionAccount> session_account() const; // what a game started now plays with
    // The unlocks of running games, and the looks at the service.
    void poll_progress();                 // the look at the service, the unlocks the games report, their toasts
    void poll_session_times();             // a started game's session start with the service: its unlock times, this run only
    void close_session_times();            // the account changed or went: running games no longer ask
    bool take_session_unlocks(Handheld& h);
    bool note_unlock(const std::string& game, int game_index, const app::cheevos::Unlock& u); // its session's new unlocks: toasts and the view's list (true: it changed)
    void load_rp();                       // the view's file for the signed-in account
    bool save_rp();                       // written (not when held); false when not written
    void forget_progress();               // signed out: the view's file and the waiting toasts go
    const std::vector<app::cheevos::GameAsk>& progress_asks(); // the shelf's games and their ROMs' hashes (kept until the shelf changes)
    // The Trainer Card (HostTrainerCard.cpp): every owned game's achievements over the page, opened
    // from the profile badge, the RetroAchievements mark, the panel's "All games" and Settings.
    void open_trainer_card(const char* how, const RectF& from);
    void close_trainer_card(const char* how);
    void draw_trainer_card(double scale);
    std::vector<app::card::Owned> tc_owned();
    // Asks the service about the shelf's games, one game at a time: those that may have changed
    // (at most once a minute each, within the session's cap on opening), or every game (`all`:
    // Refresh all). Signed in only; a muted run asks only its pretend service.
    void tc_refresh(bool all);
    void tc_next_look();                   // the queue's next game, once no look is on its way
    void tc_open_game(int game, uint32_t ach); // closes the card and opens the game's panel at that achievement
    void tc_want_pictures(const std::vector<const app::cheevos::Achievement*>& want);
    void tc_cancel_queue(); // Refresh all stops; only its own look on its way is closed
    bool tc_has_keys() const { return m_modal == Modal::TrainerCard; }
    void queue_unlock_toast(app::toast::Toast tt);
    void firewall_page_press(int id);
    void finish_onboarding();
    void draw_dock();
    void draw_dex();
    // The achievements panel (HostBadgeCase.cpp): a tab on the left edge, docked beside the shelf on
    // the Library, over the page on Saves and the stage.
    enum class BcZone { List, Controls };
    struct BadgePic {
        Texture colour, grey; // the picture, and the same made grey for a locked badge
        bool tried = false;   // read from the cache (or found missing) since it last changed
        bool failed = false;  // it did not decode twice: a placeholder for the run
    };
    bool bc_docked() const;     // the panel docks beside the shelf (the Library, no game running)
    bool bc_overlay() const;    // open over the page
    app::panelkeys::Place bc_place() const; // where the panel may go this frame (beside the games or over the stage)
    app::panelkeys::State bc_keys_state() const { return {m_bc_beside, m_bc_beside_w, m_bc_keys}; }
    void bc_keys_apply(const app::panelkeys::State& s) { m_bc_beside = s.beside, m_bc_beside_w = s.w, m_bc_keys = s.keys; }
    void bc_keys_to_game(); // the focused game gets the keyboard back
    void update_bc_beside();     // each frame: beside the games, or over the stage
    bool bc_panel_keys() const; // the panel takes the keys
    int bc_target() const;      // the game it shows: the selection, the open cart, the focused game (-1 none)
    bool bc_tab_shown() const;
    RectF bc_tab_rect() const;
    app::StageRect bc_keep_clear() const; // the room the whole tab keeps on the stage ({} none)
    double bc_width() const;
    const app::cheevos::GameProgress* bc_progress(int game);
    bool bc_hash_known(int game);
    void open_badge_case(const char* how);
    void close_badge_case(const char* how);
    void toggle_badge_case(const char* how);
    void save_badge_case_state();
    void bc_seen(int game);
    void bc_ask(int game, bool force);
    bool bc_may_fetch() const;
    const Texture* bc_picture(const app::cheevos::Achievement& a, bool grey);
    void bc_want_pictures(const app::cheevos::GameProgress& g, const std::vector<int>& order);
    void bc_send_wants(); // the toasts' badge pictures first, then the panel's
    void poll_badge_case();
    void forget_badge_case(); // signed out: the pictures and the panel's state go
    void draw_badge(const RectF& r, const app::cheevos::Achievement& a, double frame_k = 1, double gold = -1, double sweep = -1);
    // A badge as its unlock's moment shows it at `look` (turning, its frame drawing on, or the ball in its place).
    void draw_badge_moment(const RectF& r, const app::cheevos::Achievement& a, const app::moments::Look& look, const std::string& game);
    void draw_badge_case_tab();
    bool badge_case_takes_pointer(); // before the page: the tab or the panel under the pointer takes its press
    void draw_badge_case();
    void bc_keys_simple(bool& close);
    void bc_list_keys(const app::cheevos::GameProgress& g, const std::vector<app::badges::Entry>& rows, const std::vector<double>& ys,
                      const RectF& view, int& pressed, bool& jump_next, int next, app::badges::Sort& sort,
                      const std::vector<app::badges::Sort>& sorts, bool& close);
    void draw_bc_sort_menu(const std::vector<app::badges::Sort>& sorts, app::badges::Sort sort, const app::dates::GameDates* d);
    // A subset's header in the panel's list (its tag, count, points, bar and its own Show); `row` its place in the list.
    void draw_bc_subset_header(const app::cheevos::Subset& sub, const RectF& r, double pad, int row, bool pointer);
    app::badges::Show bc_sub_show(uint32_t set_id) const; // a subset's own Show (All until changed; this run only)
    void bc_step_sub_show(uint32_t set_id, int d);
    void bc_log(const std::string& said);
    app::cheevos::Achievement* bc_achievement(int game, int index);
    void draw_modal();
    void draw_toast();
    void play_unlock_cues(); // the sounds of the unlock moments that show, each at its time
    app::toast::Toast fullscreen_summary(int count) const; // the unlocks held in fullscreen, summed up
    void lay_out_toasts(); // where the shown toasts go this frame (m_toast_at), before input
    RectF undo_button_rect() const; // the Undo pill of the toast that offers it, where it shows (empty: none)
    RectF summary_toast_rect() const; // the fullscreen summary toast, where it shows (empty: none)

    // --- actions
    // `link`: a Game Boy Advance game on the link core, as that part of the link (the client gets
    // the host's port).
    struct LinkStart {
        app::NetplayRole role = app::NetplayRole::None;
        uint16 port = 0;
        bool wireless = false; // the host is an event cartridge, on the Wireless Adapter
    };
    // `cable`: it starts for a link cable (Red and Blue then on Gambatte, not as a Super Game Boy).
    // `link`: a Game Boy Advance cart started connected: it boots on the link core at once.
    bool start_game(int index, bool cable = false, const LinkStart* link = nullptr);
    // A copy of a game that is not its first: which copy, and the save it plays (never the cartridge's
    // unless the player picked it). Without one a start is the game's first copy on its cartridge's save.
    using CopyStart = app::copies::Start;
    bool start_session(int index, std::vector<app::PakCart> paks, bool cable = false, const LinkStart* link = nullptr,
                       const CopyStart* copy = nullptr);
    // A session for cart `index` in the game runtime, its window sized for that stage slot, with that controller
    // slot, numbered `link_id` on the cable relay; nullptr (and a toast) when it cannot start.
    // `chosen`: the core it starts on.
    std::unique_ptr<app::Session> make_session(int index, std::vector<app::PakCart> paks, bool cable, app::StageSlot slot,
                                               int controller_index, uint64 link_id, app::LaunchPlan* chosen,
                                               const LinkStart* link = nullptr, const CopyStart* copy = nullptr);
    // Two copies of one game (HostCopies.cpp): the running copies of cart `game`, the second copy's
    // save picker and its start (on its own, or connected to the first copy).
    int copies_running(int game) const;
    bool second_copy_offered(const Handheld& h) const; // its menu offers Play a second copy
    bool copy_source_live(const Handheld& h) const;    // running, not turning off or restarting (as cable_side's live)
    int next_copy_of(int game) const;                  // the copy number a new start of it takes (0: none free)
    void open_second_copy(const Handheld& h, const char* how);
    void draw_second_copy_modal(double scale);
    void start_second_copy(const char* how);
    String copy_name(const String& name, int copy) const; // "Trading Card Game (2)": the second copy's name
    void draw_copy_mark(const Vec2& center, double r, int copy) const; // its number in a dark disc ("2")
    uint64 m_copy_of = 0;                         // the picker's first copy (handheld serial)
    app::HeldGame m_copy_game;                    // ... its game, by id
    std::vector<app::copies::SaveChoice> m_copy_rows; // ... its rows: a new empty save, then every save of the game
    int m_copy_row = 0;                           // ... the row picked
    uint64_t m_copy_rev = 0;                      // ... the save library's revision its rows were read at
    bool m_copy_connect = false;                  // ... its switch: start connected to the first copy by the cable
    int m_copy_test = 0;                          // --then-open copy-start / copy-start-connected: 1 / 2 on its next frame
    // Event gifts (HostGifts.cpp): the wheel for a running game, the download of its prize, and the
    // box at the other end of its cable that trades it.
    struct GiftAsk {
        uint64 game = 0; // the handheld's serial
        std::vector<app::events::EventGift> rows;
        int row = -1;          // the prize this save has to collect, -1: none
        std::vector<bool> risky; // each row: it locks achievements of this save (which does not own that species yet)
        std::vector<int> parts; // the wheel's, each a row the save lacked when it opened
        double turn = 0;       // how far it has turned, in turns
        double from = 0, spin_t = -1; // where a spin began, and its seconds so far (-1: it stands still)
        int stop = 0;          // the part it stops on
        app::wheel::State last; // the last spin, as it was when the dialog opened
        std::string elsewhere, elsewhere_game; // the prize another save has to collect first, and its game
        bool fetching = false; // its download runs
        String error;          // why the last one failed
        bool locked = false;   // the stored save has no MYSTERY GIFT on its title menu yet (an event cartridge's gift)
    };
    struct GiftFetch {
        app::events::EventGift gift;
        std::vector<uint8_t> bytes;
        bool ok = false, offline = false;
        std::string detail;
    };
    struct GiftPending { // its game starts again on Gambatte first
        uint64 game = 0;
        app::events::EventGift gift;
        app::events::Gift mon;
        double since = 0;
    };
    struct GiftBox {
        uint64 id = 0, game = 0, cable = 0; // the relay's device, the handheld's serial, the cable between them
        app::events::EventGift gift;
        std::shared_ptr<app::events::EventBox> box; // none for an event cartridge
        // An event cartridge of the player's, linked to the game on the link core (never at the relay).
        std::shared_ptr<app::DistributionCart> cart;
        // A DS game's gift: the local service that gives it. joined: the game runs with its Wi-Fi on.
        std::shared_ptr<platform::DsGiftHost> wifi;
        bool joined = false, talking = false, marked = false; // as a Gen3Link's
        double since = 0, run_t = -1;                         // the yes, and both running on the link core
        bool agreed() const { return box && box->agreed(); }
        std::string save;    // the save the game runs on
        bool device = true;  // still at the relay
        bool told = false;   // the gift was given, and the player told
        bool caption = true; // room for the line under it
        RectF rect{0, 0, 0, 0};
        uint64 bytes = 0;    // the light has blinked for
        double lamp_on = 0, lamp_off = 0; // UI clock: lit until, dark until
        std::optional<app::events::BoxStage> stage_logged;
    };
    struct GiftStop {
        uint64 cable = 0, game = 0;
        bool turn_off = false;
        bool cart = false; // taking an event cartridge away: the game starts again
    };
    std::vector<app::events::EventGift> m_gifts; // games.json's list
    // A DS game's gifts (HostGifts.cpp): the service's certificate, made from the player's dump.
    std::filesystem::path ds_keys_file() const { return m_paths.root / "ds-gift-service.json"; }
    void choose_ds_keys();
    void connect_wifi(const app::events::EventGift& gift);
    void update_wifi(GiftBox& b);
    void end_wifi(GiftBox& b, const char* why);
    const GiftBox* wifi_box(uint64 game) const; // its service, null: none
    std::optional<platform::DsGiftKeys> m_ds_keys; // read when first asked
    bool have_ds_keys();
    GiftAsk m_gift_ask;
    std::future<GiftFetch> m_gift_fetch;
    std::shared_ptr<std::atomic<bool>> m_gift_cancel; // of the download under way
    std::pair<std::string, bool> m_gift_ready;        // whether a gift's file is here (looked at once)
    std::optional<GiftPending> m_gift_pending;
    std::vector<GiftBox> m_gift_boxes;
    std::vector<std::shared_ptr<app::DistributionCart>> m_carts_ending; // stopped, kept until their thread is done
    uint64 m_next_box_id = 1ull << 41; // never a handheld's serial
    GiftStop m_gift_stop;
    bool m_gift_stop_pass = false;
    int m_gift_test_row = -1;     // --then-open gift-pick-R: the next spin stops on it
    bool m_gift_test_go = false;  // --then-open gift-go: the open event dialog's yes
    bool m_gift_test_leave = false; // --then-open gift-let-go
    bool gifts_offered(const Handheld& h) const;
    // The gifts for one game: the list's, without those of an event cartridge the ROMs folder does not have.
    std::vector<app::events::EventGift> gifts_here(const std::string& game_id) const;
    std::optional<app::RomSource> event_cart(const std::string& sha1) const;
    // The species the save owns, as the running game last saved it; none when it cannot be read.
    app::gen1::OwnedSet owned_species(const std::string& save) const;
    app::gen3::MysteryGift stored_mystery_gift(const std::string& save_id) const; // of the library's stored save
    bool mark_cart_gifts(const Handheld& h); // the stored save has a cartridge's gift: marked (true: only now)
    void connect_cart(const app::events::EventGift& gift);
    const GiftBox* cart_box(uint64 game) const; // the event cartridge linked to that game, or about to be
    void update_cart(GiftBox& b);
    void end_cart(GiftBox& b, const char* why, const String& toast);
    void return_from_link(uint64 serial); // a game of a link that is over starts again on mGBA
    std::filesystem::path gift_file(const app::events::EventGift& gift) const;
    bool gift_ready(const app::events::EventGift& gift);
    void open_event_gifts(const Handheld& h, const char* how);
    void draw_event_gift_modal(double scale);
    std::filesystem::path wheel_file() const { return m_paths.root / "event-wheel.json"; }
    // The last spin's prize while its save still lacks it and can be played; empty ids: nothing waits.
    app::wheel::State wheel_prize() const;
    void spin_wheel();
    void let_prize_go(); // the wheel has it again; the day's spin stays spent
    void draw_wheel(const Vec2& center, double radius);
    void fetch_gift();
    void connect_gift();
    void plug_gift(const GiftPending& p);
    void take_given(GiftBox& b);
    void settle_gifts(const Handheld& h, const app::SessionOutcome& out); // its session has ended
    // Achievements in play (HostCharms.cpp).
    void update_charms();
    void draw_charms(const std::vector<RectF>& anchors, bool fullscreen);
    std::vector<std::pair<std::string, std::string>> charm_badges();
    bool charm_hook(const std::string& w);
    void update_gifts();
    GiftBox* gift_box(uint64 id);
    void layout_gift_boxes(const std::vector<RectF>& shells);
    void draw_gift_boxes();
    RectF gift_box_body(const GiftBox& b) const;
    // Before the cable comes out, or the game turns off, in the middle of the trade (true: asked).
    bool ask_gift_stop(uint64 cable, uint64 game, bool turn_off);
    void draw_gift_stop_modal(double scale);
    // Species `n`'s picture from the player's own games in `area` (a ball when there is none).
    void draw_species_picture(int n, const RectF& area) const;
    // How cart `index` starts: alone, for the cable, or with its part in a Game Boy Advance link
    // (the same arguments as start_session), or with `request` given as it is. The dialog that asks
    // first and the start resolve it alike; `save` gives what the saves say for its warning.
    app::LaunchRequest launch_request(bool cable, const LinkStart* link) const;
    app::LaunchSettings launch_settings() const;
    app::LaunchPlan launch_plan(int index, const app::LaunchRequest& request, const app::LaunchSave& save = {}) const;
    // Super Game Boy and the cable (HostRelink.cpp): a cable into a game on mGBA starts it again on
    // Gambatte, after the player's yes; an unplug offers the way back.
    void plug_cable(uint64 a, uint64 b); // into two games that can take it now
    void ask_relink(uint64 a, uint64 b, int start_game);
    bool restart_handheld(Handheld& h, Handheld::Restart to); // false: it cannot restart now
    app::CableSide cable_side(const Handheld& h) const;
    bool sgb_allowed() const; // the installed runtime has mGBA and no check asked for Gambatte
    bool restart_pending() const; // a relink waits, or a game is turning off to start again
    void queue_sgb_offer(const std::vector<uint64>& serials); // after a cable is gone
    void decline_sgb_offer(const char* how); // Keep playing: the games offered are not asked again
    int take_restart_answer(); // --answer-restart: 1 restart, -1 cancel/keep, 0 none yet
    // The buttons along a dialog's bottom: Cancel (or Keep) left of the action, on the card's right.
    // Focus is m_modal_focus (0..extra-1: the dialog's own stops). Left/Right (and Tab), Enter or A,
    // the controller's B, clicks; `scripted`: a check's answer (restart dialogs only).
    struct FooterSpec {
        String cancel, confirm;
        ButtonKind confirm_kind = ButtonKind::Primary;
        double cancel_min = 160, confirm_min = 160; // smallest widths, design pixels
        int extra = 0;
        int scripted = 0;
        bool enter = false; // an Enter pressed for it (the close confirmation's check answer)
    };
    app::nav::FooterAnswer dialog_footer(const RectF& card, const FooterSpec& f);
    bool relaunch(Handheld& h); // its old session ended: the new one starts (false: it ends as any turn off)
    void update_relink();
    // The Game Boy Advance link (HostGen3Link.cpp): both games restart on the link core after the
    // player's yes, and back on mGBA when it ends.
    void ask_gen3_link(uint64 a, uint64 b);
    // A Game Boy Advance cart started connected to the running `partner`: the cart boots on the link
    // core and hosts, the partner restarts and joins (after the player's yes; nothing on Cancel).
    void ask_gen3_start(uint64 partner, int index);
    void confirm_gen3_start(); // the yes to m_link_ask
    app::Gen3Side gen3_side(uint64 serial) const;
    void ask_gen3_unplug(uint64 link);
    void end_gen3_link(uint64 link, const char* why, const String& toast);
    void update_gen3_links();
    bool gen3_link_waits(const Handheld& h) const; // a client waiting for its host's port
    bool have_link_core() const;                   // the installed runtime has gpSP
    void draw_gen3_link_modal(double scale);
    void draw_gen3_unplug_modal(double scale);
    void draw_gen3_badge(const Handheld& h, Vec2 right_top, double hs); // its right edge and top
    // host.log says once what a dialog's lines are and how many rows each takes (the card fits them all).
    void log_dialog_lines(const char* which, const std::vector<DialogLine>& lines, const RectF& card);
    std::string m_dialog_logged;
    // Catch-'em-all warnings before a link (signed-in players only): one line per game it concerns.
    std::vector<String> catch_warnings(const std::vector<std::pair<std::string, std::string>>& games) const; // (game id, save id)
    std::pair<std::string, std::string> running_save(uint64 serial) const;
    int gen3_owned(const std::string& save) const; // owned Pokédex count, -1 unreadable
    bool catch_signed_in() const;                  // an account with achievements on
    // A Game Boy cable with Blue or Silver: asks first (true: the question is open, nothing happens yet).
    bool ask_catch_warning(uint64 a, uint64 b, int start_index);
    void draw_catch_warn_modal(double scale);
    // Before a Ruby or Sapphire save without the National Pokédex goes into Pokémon Box (signed in):
    // true when the dialog opened (the game starts from it), false: start now.
    bool ask_box_warning(int game, const std::vector<app::PakCart>& carts);
    // A GameCube game picked with Game Boy Advance carts for port 2: the Pokémon Center reminder,
    // then the Box warning, then the start.
    void start_gamecube_from_picker(int game, std::vector<app::PakCart> carts);
    bool ask_center_reminder(int game, const std::vector<app::PakCart>& carts);
    bool pak_carts_now(std::vector<app::PakCart>* carts, const char* what);
    void clear_center_reminder();
    void draw_center_reminder(double scale);
    void restart_gba(Handheld& h);
    void ask_gba_restart(Handheld& h); // "Restart the Game Boy Advance?" first (Cancel focused)
    // The TV's menu offers that restart, and the stage shows its button: its Game Boy Advance window shows.
    static bool gba_restart_offered(const Handheld& h);
    // The round restart button at the right end of the Game Boy Advance's label (`r`); `live`: it
    // takes the pointer (the stage stands still and nothing is open over it).
    void draw_gba_restart_button(Handheld& h, const RectF& r, bool live);
    bool gba_restart_button_shown() const; // drawn on the last frame: the top bar's keys reach it
    void press_gba_restart_button(const char* how); // its click, its keys and its check step: the menu item's dialog
    void draw_gba_restart_modal(double scale);
    void poll_gba_restart(); // each frame: the restart answered in the dialog, once its window is back
    bool app_or_game_in_front(const Handheld& h) const; // the app's window, or this game's TV or Game Boy Advance
    void draw_relink_modal(double scale);
    void draw_sgb_offer_modal(double scale);
    String handheld_names(const std::vector<uint64>& serials, Str one, Str two) const;
    void start_connected(int index);
    void connect_cable(uint64 a, uint64 b);
    void unplug_cable(uint64 cable);
    void update_cables();
    std::vector<app::Cable> all_cables() const; // the relay's cables
    void layout_cables(const std::vector<RectF>& shells);
    void draw_cables();
    void draw_cable_menu();
    DrawnCable* cable_under(const Vec2& pos);
    std::vector<app::LinkGame> link_games() const;
    String cable_off_reason(uint64 off) const; // a turned-off cable item's reason (its target: app::CableOff)
    String handheld_name(uint64 serial) const; // "Red"
    String cart_name(int index) const;          // the cart's short name, "Ruby"
    void show_link_toast(const String& message, const String& games);
    void request_turn_off(Handheld& h);
    void set_focus(int index);
    void start_key_hook();
    void publish_gamecube_keys();
    uint64 m_gc_keys_serial = 0;
    int m_gc_menu_keys_logged = 0, m_gc_pad_keys_logged = 0;
    void stop_key_hook();
    void follow_game_foreground();
    void focus_game_or_host();
    void close_volume();
    void draw_stage_volume(const std::vector<RectF>& shells, const std::vector<int>& order);
    void set_app_volume(int value);
    void open_cart_menu(int game);
    void open_error(const std::string& game_id, const app::SessionOutcome& o);
    void open_notice(const String& kicker, const String& title, const String& body);
    // A RetroAchievements page in the browser (a muted run only says it would): `why` for host.log.
    void open_ra_page(const std::string& url, const char* why);
    // The saves folder moves: its files are copied on a worker while a card says how far it is, then
    // the copies take their places at once.
    void start_saves_move(const std::filesystem::path& target);
    void follow_saves_move();
    void stop_saves_move(); // waits for the file being copied; the copies go
    void draw_moving_saves(double scale);
    void move_saves_to(const std::filesystem::path& target);
    struct SavesCopy {
        std::filesystem::path target;
        std::atomic<int> done{0}, total{0};
        std::atomic<bool> cancel{false};
        std::future<void> work; // the last member: it uses the others
    };
    std::unique_ptr<SavesCopy> m_saves_copy;
    String save_names(const std::vector<std::string>& save_ids) const; // "RED, BLUE and Stadium"
    String outcome_details(const app::SessionOutcome& o) const;
    void show_toast(const String& s, bool quiet = false); // quiet: host.log leaves the words out
    // A toast that offers Undo for 6 s (a save put in a cartridge, a save deleted).
    enum class UndoKind { None, Swap, Delete };
    void show_undo_toast(const String& s, UndoKind kind, const std::string& game_id, const std::string& save_id,
                         const std::string& previous, const std::filesystem::path& backup = {});
    bool undo_offered() const; // its toast shows and the change can still be taken back
    bool undo_acts() const;    // ... and no dialog is open (keys, Y, the pill and its hint)
    double toast_alpha() const;
    void undo_last();
    // Controllers that may move the host UI, and what they pressed this frame (g_ui.pad_nav).
    void update_pad_nav();
    app::nav::Gate pad_gate() const;
    void test_play(const std::string& what); // --then-open hold-<button>[-<ms>] (checks): a held button of controller 1, for the games
    bool inject_pad(const std::string& what); // --then-open pad-<slot>-<button> (checks): false if not taken by the host UI
    void run_then_open(bool setup = false);   // the next --then-open step, when its time has come (setup: only the setup's steps)
    static constexpr int kOnboardRuntimeStep = 1; // setup steps: Name, Game runtime, ROMs folder, Achievements, Firewall
    // --pick-folder (checks): true when the dialog is answered by the list; `dir` is then the answer, or empty
    // when the list has none for that dialog (as Cancel).
    bool test_folder_answer(const char* purpose, std::filesystem::path& dir);
    bool test_offline() const { return m_opts.pick_folder_given && m_opts.mute && m_opts.data_dir.has_value(); }
    double m_wait_runtime_until = -1; // --then-open wait-runtime: when waiting ends without a ready runtime
    void log_pad_state();                     // what the host UI shows after a simulated press (checks)
    void toggle_fullscreen();
    // The app's own title strip (HostFrame.cpp): above the page, drawn the same whether the app
    // or one of its game windows is in front.
    void update_window_frame();  // its geometry, the page below it, who is in front
    void draw_window_frame();
    void frame_button(app::frame::Button b, const char* how); // minimise, maximise/restore, close
    void handle_frame_keys();
    void offer_frame_tip();                // after the frame's input starts: tooltips of the buttons
    app::frame::Front front_now() const;   // who has the foreground (HostApp.cpp: it knows the game windows)
    bool frame_shown() const { return m_frame.strip > 0; }
    bool frame_blocked() const; // something open has the keys: not the strip's buttons
    void toggle_ui_sounds();
    RectF draw_quick_mute(double right, double cy); // returns its rectangle
    app::cheevos::SignInMark sign_in_mark() const;
    void open_sign_in_mark();
    // Returns its left edge (`right` when not shown); `wide`: a status pill with its word, else the icon alone.
    double draw_sign_in_mark(double right, double cy, bool wide = false);
    std::string m_mark_logged;                         // what host.log last said of the mark (checks)
    void draw_hint_bar();
    void draw_tooltips();
    // What a save says about itself, read again only when the library changes.
    const app::SaveSummary& summary(const std::string& save_id) const;
    const app::SaveSummary& file_summary(const std::filesystem::path& file, const std::string& game_id);
    String save_name(const app::SaveSummary& s) const;               // "RED", "New save"
    String save_meta(const app::SaveSummary& s, bool badges) const;
    String save_line(const app::SaveSummary& s, bool badges) const;  // "RED · 0:17 · 3 badges"
    // One press on the Saves screen: what to do, with which save (or set-aside folder).
    enum class SavesDo { Nothing, New, Import, PutIn, Export, Backups, BackupsOfDeleted, Delete, Recover };
    struct SavesAction {
        SavesDo what = SavesDo::Nothing;
        std::string save;
        std::filesystem::path dir;
    };
    void run_saves_action(const SavesAction& todo);
    // A GameCube game's memory card file: what it says (read again when the library changes).
    const app::dolphin::GciInfo* gci_of(const std::string& save_id) const; // null: no file yet
    void draw_gci_row(const RectF& rr, const app::SaveRecord& rec, int ri, bool focus_export, bool focus_backups,
                      const std::function<bool(int, int, bool)>& fire, SavesAction& todo);
    void import_gci(int game_index, const std::filesystem::path& file);
    void draw_n64_row(const RectF& rr, const app::SaveRecord& rec, int ri, bool focus_export, bool focus_backups,
                      const std::function<bool(int, int, bool)>& fire, SavesAction& todo);
    void import_n64(int game_index, const std::filesystem::path& file);
    String plain_meta(const app::SaveSummary& s) const; // "32 KiB saved"
    String n64_line(const app::SaveSummary& s) const; // "Saved" or "No save yet", in the list and Backups
    void export_gci(const std::string& save_id, std::filesystem::path file);
    String gci_line(const std::string& save_id) const;
    String gci_file_line(const std::filesystem::path& file) const;      // a backup's                   // "Memory card file · 3 blocks"
    void open_saves_on(int game_index);
    void saves_edit_failed(app::SaveEdit r, const std::string& err);
    void switch_tab(Tab t);
    // Pokédex overlay
    void load_dex_pictures(); // starts a read on a worker (again once the running one ends)
    void take_dex_pictures(); // a finished read's pictures become the atlas
    void refresh_dex(); // owned species: saves read again when the library changes, running games while open
    void read_live_dex();
    void pop_dex_tile(int number);
    void open_dex();
    void close_dex();
    void set_dex_filter(app::dex::Filter f);
    void jump_dex_section(int section, const char* how); // the list to that generation's first species
    void move_dex_cursor(int place, bool ease = true);  // the focused tile, kept in view
    void open_dex_card(int number, const char* how);
    void close_dex_card(const char* how);
    void draw_dex_card(const RectF& device, bool live);
    String dex_game_name(const std::string& game_id) const; // its short name, installed or not
    void dex_layout();                                  // the device's size and the grid's columns, from the page
    void handle_dex_keys();
    void draw_dex_tiles(const RectF& view, const Rect& clip, bool at_rest);
    double dex_max_scroll() const;
    // No dialog or Pokédex over the page, so the page (or the focused game) may use the keyboard.
    app::KeyScene key_scene() const; // the app's state as the keys see it (app::page_has_keys...)
    bool page_has_keys() const { return app::page_has_keys(key_scene()); }
    bool game_has_keyboard() const { return app::game_has_keyboard(key_scene()); }
    bool running() const { return !m_hh.empty(); }
    // -1 when that cart is not playing; with two copies of it, the focused live one, else any live
    // one, else one turning off.
    int handheld_of_game(int game) const;
    Handheld* handheld_by_serial(uint64 serial);
    bool at_cap() const;
    RectF content_area() const;
    double content_bottom() const;     // where the pages' content ends: above the hint band
    bool hint_band_reserved() const;   // the page leaves the hint band free
    app::nav::TabAxis tab_axis() const; // what Tab and Shift+Tab move along on this page
    std::vector<DetectedController> detect_controllers() const;
    uint32 menu_buttons(app::ControllerKind kind, int index) const; // held, for a handheld's menu: A chooses, B goes back
    app::ControllerState controller_state(app::ControllerKind kind, int index) const;
    bool controller_button(app::ControllerKind kind, int index, int code) const;
    app::InputRouting routing() const; // who plays what, without the buttons
    String gentle_bind_message(app::BindResult r, app::GbButton other) const;
    void start_relay_trace(); // --relay-trace

    StartupOptions m_opts;
    app::DataPaths m_paths;
    app::Config m_cfg;
    std::unique_ptr<app::SaveLibrary> m_library;
    platform::LinkRelay m_relay; // the game runtime's cables; the sessions use it: it outlives them
    std::vector<app::InstalledGame> m_games;
    std::vector<app::CatalogGame> m_catalog;  // games.json
    std::vector<app::ConsoleInfo> m_consoles; // games.json "consoles": the shelves, in order

    // stage: handhelds left to right in start order
    std::vector<std::unique_ptr<Handheld>> m_hh;
    int m_focus = -1;          // handheld with keyboard and sound
    uint64 m_next_serial = 1;
    double m_stage_t = 0;      // seconds since the first game started (shelf collapse)
    RectF m_flight_from;       // the selected cart on the shelf
    std::vector<RectF> m_row_carts; // top-row cart rects, per game, as last drawn
    app::PendingStart m_pending; // starts once every running game is off
    std::deque<std::pair<std::string, app::SessionOutcome>> m_endings; // dialogs waiting for the current one to close (session id: app::copies::session_id)
    double m_fps_t = 0;
    double m_slow_frame = 0, m_slow_work = 0; // slowest UI frame since the last frame-rate line (s)
    bool m_frames_kept = false; // a check measures: every frame since frames-start
    std::vector<double> m_frame_gaps, m_frame_works;
    double m_frame_stamp = -1;

    // Pokémon Stadium
    void stop_leftover_rumble(); // every XInput slot no game holds
    app::PortPads stadium_ports() const; // which controller plays which port of Stadium's console
    app::HeldGame m_confirm_start;         // the game the confirm dialog is about

    // Transfer Pak picker
    // The Transfer Pak dialog, new each time it opens.
    struct PakDialog {
        app::pak::Picker picker{};
        app::HeldGame game;              // the game it starts (held while the picker is open)
        bool gba = false;                // a GameCube game's Game Boy Advance in port 2, not a Transfer Pak
        bool no_bios = false;            // that Game Boy Advance has no BIOS: nothing can be put in
        std::vector<std::string> takes;  // the games that game's Transfer Pak takes (catalogue)
        PakPhase phase = PakPhase::Choose;
        double t = 0;                    // time in this phase
        bool start = false;              // after Leaving: start without cartridges
        uint64 rev = 0;
        ScrollArea sc;                   // the cart row, slid left by its offset (design pixels)
        int seen = -1;                   // the focused cart the row last followed
        int clicks = 0;                  // seat clicks played while loading
        std::array<double, app::pak::kPorts> fill{}; // how far each slot's cart has popped in
        std::map<std::string, double> lift;
        std::optional<app::ControllerKind> device;   // the kind used last, none: keyboard or mouse
    };
    PakDialog m_pak;
    std::vector<RectF> m_shelf_carts;      // per game, as last drawn

    // link cables
    std::vector<DrawnCable> m_cables;
    // A cable that waits for games to start again on Gambatte: the dialog's question, then the plug.
    struct Relink {
        uint64 a = 0, b = 0;          // the games it joins (b: 0 while a cart to start connected waits)
        std::vector<uint64> restart;  // the games on mGBA that start again on Gambatte
        app::HeldGame start_game;     // a cart started connected to `a`, once the player said yes
    };
    Relink m_relink_ask;
    std::optional<Relink> m_relink;
    // A link between two Game Boy Advance games: drawn as a cable once both run on the link core.
    struct Gen3Link {
        uint64 id = 0;
        uint64 host = 0, client = 0; // handheld serials; the host's game leads the link
        bool joined = false;         // both run on the link core: the cable is drawn
        bool talking = false;        // RetroArch says the two are linked
        double t = -1;               // when it was confirmed (Scene::Time)
        double host_run_t = -1;      // when the host ran on the link core (the wait for the link counts from it)
        bool host_marked = false, client_marked = false; // the saves' linked mark is written
        app::HeldGame start_game;    // the dialog's question only: a cart to start connected to `client` (it hosts)
        bool cart_hosted = false;    // the host is a cart started connected (its partner restarts first)
    };
    std::vector<Gen3Link> m_links;
    uint64 m_next_link_id = 1ull << 40; // never a relay cable's id
    Gen3Link m_link_ask;                // the link dialog's question
    std::vector<String> m_link_warn;    // its catch-'em-all lines
    struct CatchAsk {
        uint64 a = 0, b = 0;  // connect_cable(a, b), or
        app::HeldGame start;  // start_connected(that game)
        uint64 partner = 0;   // the focused game it starts beside
        std::vector<String> lines;
        std::vector<std::string> saves;
    };
    CatchAsk m_catch_ask;
    // The Pokémon Box warning: the game and the save it starts with once the player goes ahead.
    app::HeldGame m_center_start;
    std::vector<app::PakCart> m_center_carts;
    bool m_center_dont = false; // its "Don't show again", stored only when the game starts
    app::HeldGame m_box_start;
    std::vector<app::PakCart> m_box_carts;
    std::vector<String> m_box_lines;
    void clear_box_warning();
    app::GbaBios m_gba_bios;       // games.json: the Game Boy Advance BIOS by its size and hash
    app::DsBios m_ds_bios;         // games.json: the Nintendo DS BIOS halves by their sizes and hashes
    std::vector<app::NotGame> m_not_games; // games.json: known dumps that are not games
    bool m_disc_probe_set = false; // DolphinTool looks at the discs
    std::string m_disc_probe_state; // the runtime's state when the tool was last looked for
    bool m_catch_pass = false;           // the next link goes ahead without asking again
    std::set<std::string> m_catch_told;  // saves whose player said Link anyway this run
    uint64 m_unplug_ask = 0;            // the link the unplug dialog asks about
    uint64 m_gba_button_serial = 0;      // the game whose Game Boy Advance restart button was drawn last
    int32 m_gba_button_frame = -2;       // the frame it was drawn on
    uint64 m_gba_restart_ask = 0;       // the GameCube game whose Game Boy Advance the restart dialog asks about
    uint64 m_gba_restart_due = 0;       // Restart answered: its Game Boy Advance restarts once its window is back
    double m_gba_restart_since = 0;     // when it was answered (g_ui.clock)
    double m_gba_restart_shown = -1;    // since when its window is shown again (-1: not shown)
    bool m_gba_restart_was_shown = false; // it had come back since Restart
    uint64 m_gba_reset_told = 0;        // a restart asked of this game: its toast waits for the outcome
    int m_gba_reset_sent = 0, m_gba_reset_failed = 0; // its counts when asked
    double m_gba_reset_at = 0;
    std::vector<uint64> m_link_returns; // partners of an ended link still to start again on mGBA
    mutable const void* m_link_core_key = nullptr; // have_link_core()'s cache: the runtime it looked at,
    mutable double m_link_core_at = -1;            // when,
    mutable bool m_link_core = false;              // and what it found
    // --link of two Game Boy Advance games: the second cart starts connected to the first once it runs.
    std::pair<uint64, app::HeldGame> m_autolink_gen3{0, {}};
    std::vector<uint64> m_sgb_offer; // after an unplug: games offered the way back to the Super Game Boy
    double m_sgb_offer_at = -1;      // when the offer opens (after the unplug's animation)
    double m_relink_t = -1;          // when the relink was confirmed (Scene::Time): it gives up after 90 s
    uint64 m_cable_menu = 0; // cable whose one-item menu is open, 0 = none
    Vec2 m_cable_menu_at{0, 0};
    double m_cable_menu_t = 0;

    // navigation
    bool m_onboarding = false;
    Tab m_tab = Tab::Library;
    Zone m_zone = Zone::Content;
    int m_tab_focus = 0; // 0..2 the tabs, 3 the Pokédex dock
    int32 m_keys_used_frame = -1; // frame whose key press the tabs already handled
    int m_selected = 0;
    int m_shelf_wait_tries = 0;      // --then-open wait-shelf-<n>: looks so far
    std::string m_shelf_wait_token; // the wait-shelf-<n> those looks are for
    int m_select_tries = 0; // --then-open select-<id> while the shelf is still being read
    std::string m_select_token; // the select-<id> those tries are for
    int m_detail_focus = -1; // -2 the shelf tabs, -1 shelf, 0 Manage save, 1 Play, 2 the achievements line
    std::vector<app::marks::Mark> m_marks;     // per game, this frame (update_shelf_marks)
    int32 m_marks_frame = -1;
    std::map<std::string, app::cheevos::Ribbon> m_marks_waiting; // moments to land on the shelf (game id)
    std::map<std::string, double> m_mark_land; // game id: seconds since its mark began to land
    std::string m_mark_sweep_game;             // the game whose plaque the light crosses (just selected)
    double m_mark_sweep_t = 1;
    std::string m_mark_sel_seen;               // the selection (game id) the light last followed
    int32 m_marks_live_frame = -10;            // the last frame the Library's shelf was drawn live
    std::string m_marks_logged, m_detail_line_logged;
    std::vector<app::Shelf> m_shelf_tabs;      // All and each console with cartridges; empty: no tabs
    app::Shelf m_shelf_shown = app::kShelfAll; // the chosen shelf, or All when it has no cartridges now
    std::vector<int> m_on_shelf;               // the games on the shown shelf, in order
    int m_shelf_focus = 0;                     // the tab the keys are on (m_detail_focus -2), index into m_shelf_tabs
    std::string m_shelves_logged;              // what host.log last said of the shelves
    Array<motion::Spring> m_lift;     // each shelf cart's lift (selected, hovered, pressed)
    Array<motion::Spring> m_row_lift; // each top-row cart's rise
    bool m_shelf_snap = false; // the shelf appears at the selected cart instead of sliding to it
    ScrollArea m_shelf_sc;     // the boards, slid up by its offset (design pixels)
    int m_shelf_seen = -1;     // the selection the boards last followed
    app::shelf::Layout m_shelf_layout; // the boards of the shown shelf, as last laid out
    double m_shelf_pitch = app::shelf::kPitch; // the height of a board in view (reference px)
    double m_shelf_scale = 1;                  // how large the games stand on the boards (1: full size)
    double m_shelf_seen_pitch = 0;             // the board height and count the view last followed the selection at
    int m_shelf_seen_rows = 0;
    std::vector<motion::Spring> m_shelf_x, m_shelf_face; // per game: where it stands on its board, how far it is turned face-out
    std::vector<char> m_shelf_placed;                    // per game: stood on a board before (else it appears in place)
    bool m_shelf_snap_places = true;                     // the next frame stands every game in place (a new shelf)
    ScrollArea m_row_sc;       // the top-row carts when they overflow
    int m_row_seen = -1;       // the keyboard focus the top row last followed
    double m_tab_t = 0; // time since the visible page changed
    MSRenderTexture m_page_rt[2]; // the page layer: the live page, and the old page while it fades
    // The title strip and the page below it: the whole UI is drawn into the page picture, which
    // goes below the strip (scissors and layers then keep page coordinates).
    MSRenderTexture m_ui_rt;
    app::frame::Geometry m_frame;
    app::frame::Front m_front = app::frame::Front::Host;
    int m_frame_focus = 0;                // 0..2: minimise, maximise, close (Zone::Frame)
    std::array<motion::Fade, 3> m_frame_hover, m_frame_press;
    motion::Fade m_frame_dim;
    app::frame::Button m_frame_pointed = app::frame::Button::Count; // under the pointer this frame
    std::string m_frame_logged, m_frame_line; // the frame's host.log line: last logged, as it is now
    unsigned m_frame_dpi = 0;
    unsigned long m_frame_style = 0;
    double m_frame_seen_at = 0;  // when the frame last changed
    bool m_frame_settled = false; // unchanged for a moment (not in the middle of a drag)
    int m_front_logged = -1;
    uint64 m_hint_logged = 0; // the hint bar's items as last logged (checks only)
    int m_sysmenu_logged = 0;
    double m_remax_until = 0, m_remax_asked = 0; // after fullscreen: maximised again until then (0: nothing to do)
    int m_front_test = -1;       // --then-open front-<app|game|other>: who is in front, as if so (-1: as it is)
    int m_page_last = -1;         // the layer the page was drawn into last
    int m_page_snap = -1;         // the old page's layer during a change
    double m_page_t = -1;         // time into the page change, -1: none
    int m_page_dir = 1;

    // one game fullscreen
    uint64 m_solo_serial = 0;    // the handheld shown alone, 0: none
    bool m_solo_made_full = false; // the view turned the window fullscreen (and turns it back)
    double m_solo_t = 0;         // seconds since the view opened (its hint fades)
    // The view's motion (motion::SoloMotion, solo_fly, solo_switch): its picture grows in from its
    // handheld's screen, shrinks back onto it, or cross-fades to another game's; that game's window
    // waits meanwhile.
    motion::SoloMotion m_solo_mo;
    Vec2 m_last_page{0, 0}; // the page size the last frame was laid out for (with Handheld::last_screen)
    bool m_solo_press = false;   // a press on the black around the picture, menu closed
    bool m_solo_logged = false;  // host.log has the view's way-back hint
    bool m_solo_picture_logged = false; // host.log has where the picture is (again after the setting changes)
    bool m_menu_pick = false;    // --then-open pick-fullscreen: the menu's Fullscreen item, picked

    // handheld menu
    bool m_menu_open = false;
    uint64 m_menu_serial = 0;
    bool m_menu_partners = false; // the list of games to connect to is open
    int m_menu_item = 1;
    int m_menu_pad = -1;          // the controller that opened it, -1: mouse or keyboard
    uint32 m_menu_pad_held = 0;   // what that controller held in the last frame
    int m_menu_nav = 0;           // this frame's controller step: -1 up, 1 down
    bool m_menu_confirm = false;  // this frame: the controller's A
    std::map<int, bool> m_pad_stick;     // per controller: its menu button is down
    std::map<int, bool> m_pad_fast;      // per controller: its fast-forward button is down
    std::map<int, app::feed::StickPress> m_pad_press; // per controller: its menu button's press (R3)
    bool m_trigger_was = false;
    uint64 m_fast_held = 0;              // the game that runs fast while the right trigger is held (its serial)
    std::unique_ptr<platform::PadFeeder> m_feeder;
    uint32 m_feed_logged = 0;
    bool m_feed_was = false;
    bool m_test_trigger = false;         // --then-open hold-rt: controller 1's right trigger is held
    double m_test_pad_until = 0;         // --then-open hold-...: when the simulated press ends
    double m_menu_t = 0;

    // top-row cart menu (and keyboard focus in the top row)
    int m_cart_menu = -1; // game index, -1 = closed
    double m_cart_menu_t = 0;
    int m_cart_item = 0; // 0 on its own, 1 connected
    int m_row_focus = 0; // game index; -1: the shelf switcher left of the carts
    int m_drag_cart = -1;          // the top-row cart being dragged onto the stage, -1: none
    Vec2 m_drag_grab{0, 0};        // where the pointer holds it, from its corner
    RectF m_drag_home;             // its place in the row
    int m_drag_back = -1;          // a dropped cart flying back to the row
    RectF m_drag_back_from;
    double m_drag_back_t = 0;
    std::vector<RectF> m_shells;   // each handheld's shell as last drawn
    struct StageLayoutCache {
        std::vector<app::ScreenShape> shapes;
        int focus = -2;
        double w = 0, h = 0, top = 0, cx = 0, cy = 0, cw = 0, ch = 0, band = 0;
        std::vector<app::StageSlot> slots;
        bool legend_band = false; // the legend's band at the bottom is kept free of handhelds
        bool medal_only = false; // the achievements tab shrinks to its medal (the whole tab would cost a game a size step)
    } m_stage_cache[2]; // the drawn stage, a stage about to be
    RectF m_row_band;              // the top row as last drawn (a drag leaves it downward onto the stage)

    // modal
    Modal m_modal = Modal::None;
    double m_modal_t = 0;
    uint64 m_midsave_serial = 0; // the handheld the mid-save warning is about
    std::string m_midsave_instance; // ... and its session then (a restart replaces the session)
    String m_err_title, m_err_body, m_err_details;
    String m_note_kicker, m_note_title, m_note_body;
    std::string m_note_link; // the notice's page to open ("": only OK), with its button's words
    String m_note_link_label, m_note_ok_label;
    bool m_err_long = false; // the text needs more lines
    bool m_err_expanded = false;
    int m_modal_focus = 0;
    double m_copied_t = -1;

    // undo
    UndoKind m_undo = UndoKind::None;
    std::string m_undo_game, m_undo_save, m_undo_previous;
    std::filesystem::path m_undo_backup; // the deleted save's bytes (empty: it had none)
    int m_click_undo = 0;                // checks: frames left of a simulated click on the Undo pill
    bool m_click_undo_now = false;
    Feel m_undo_feel; // the toast's Undo pill this frame

    // controllers in the host UI
    std::map<int, app::nav::PadState> m_pads;     // per pad key
    int m_pad_modal = 0;                          // the dialog open when the controllers were last read
    uint32 m_pad_injected = 0;                    // --then-open pad-...: this frame's simulated presses
    bool m_pad_state_log = false;
    bool m_shell_tip_showing = false;             // the tip beside a handheld shows now (counted when it goes)
    // On-screen controls: whose names the caps show (the keys, or a controller), and what was
    // held last frame (a press, in the host or in a game, switches it).
    bool m_controls_pad = false;
    bool m_controls_key_held = false;
    std::vector<std::pair<int, bool>> m_controls_pads; // each controller's input last frame (app::pad_pressed_now)
    std::map<uint64, std::string> m_controls_logged; // per handheld serial: what host.log last said (checks only)
    RectF m_hint_drawn{0, 0, 0, 0};               // the hint bar as last drawn (empty when not drawn)
    std::vector<RectF> m_tv_controls_at;          // a TV game's controller and key legends as last drawn
    std::string m_legend_logged;                  // what host.log last said of the stage's legend (checks only)
    bool m_legend_band = false;                   // the drawn stage keeps the legend's band free
    // The legend in its card when the band has no room for it: shown for a while when a game takes
    // the focus (kLegendCardSeconds), and kept by the game's menu item "Controls" until it is closed.
    static constexpr double kLegendCardSeconds = 4.0;
    uint64 m_legend_seen = 0;                     // the focused handheld the legend last showed for
    double m_legend_card_t = 0;                   // seconds the card still shows by itself
    uint64 m_legend_card_kept = 0;                // the handheld whose card the menu item keeps (0: none)
    bool m_legend_hover_only = false;             // the focused handheld's legend had no room in the band last frame
    double m_light_test = 0;                      // --then-open controls-light: the focused game's A lit for these seconds
    std::string m_lit_logged;                     // the buttons host.log last named lit (checks only)
    bool m_save_config_later = false;             // the config changed while drawing: stored at the frame's end

    // toast
    bool m_menu_logged = false;       // checks: the open menu's label boxes are in host.log
    bool m_cable_menu_logged = false;
    app::toast::Queue m_toasts;      // at most two shown, unlocks waiting
    uint64 m_undo_toast = 0;         // the id of the toast that offers Undo
    std::vector<RectF> m_toast_at;   // this frame: where each toast that shows goes (the first of m_toasts.shown...)
    app::toast::Level m_toast_level; // the form the toasts take this frame (fullscreen margin: smaller, narrow)
    double m_toast_room = 0;         // fullscreen: the margin's width they were sized for (0: the page)
    std::vector<bool> m_toast_placed; // which shown toasts take a place now (the others wait, unaged)
    struct FitMemo {
        std::string sig; // the toasts, the page and the picture it was worked out for
        app::toast::MarginFit fit;
    };
    FitMemo m_fit_all, m_fit_unlocks; // fullscreen: the margin's form, kept while nothing changes
    double m_toast_margin_px = -1;  // checks: the fullscreen margin taken as this many px a side (-1: as it is)
    double m_toast_hold = -1;        // checks: the shown unlocks' motion pinned at this moment (-1: they run)
    Feel m_summary_feel;             // the fullscreen summary toast this frame (a press opens the panel)
    double m_toast_hold_logged = -2; // checks: the pinned moment host.log has described
    bool m_toasts_held_logged = false;
    bool m_toast_wait_logged = false;

    // game runtime
    std::unique_ptr<app::RuntimeInstall> m_runtime;
    app::RuntimeStatus m_rt;  // read every frame
    int m_rt_focus = 0;
    bool m_rt_details = false;
    double m_rt_copied_t = -1;
    bool m_rt_check_done = false; // Check files just finished without finding anything
    std::optional<app::cheevos::Account> m_ra;           // signed in (kept encrypted in the data folder)
    std::unique_ptr<app::cheevos::LoginJob> m_ra_job;    // a sign-in on its way
    String m_ra_user, m_ra_pass;                          // the sign-in card's fields (the password is cleared once sent)
    std::shared_ptr<std::atomic<bool>> m_ra_live;         // false once signed out; starting games look at it
    bool m_ra_refused = false;                            // RetroArch's log says the service refused the token
    bool m_ra_signing_out = false;                        // Sign out pressed, the account file not gone yet
    double m_ra_retry_t = -1;                             // seconds to the next try at removing it
    bool m_ra_card_was_open = false;
    int m_ra_field = 0;                                   // 0 username, 1 password, 2 Show, 3 Cancel, 4 Sign in
    bool m_ra_show = false;
    String m_ra_line;                                     // the card's gentle line
    bool m_set_at_account = false;                        // RetroAchievements opens with the account's button focused
    std::vector<app::cheevos::GameProgress> m_rp;         // what the achievements view shows (achievements.json)
    std::string m_rp_updated;                             // when the service was last asked ("" never)
    bool m_rp_held = false;      // its file could not be read nor set aside: never written in this run
    bool m_rp_rewrite = false;   // an older file's unlock dates are still on disk (its rewrite failed)
    double m_rp_rewrite_at = 0;  // when that rewrite is tried again
    std::unique_ptr<app::cheevos::ProgressJob> m_rp_job;  // a look at the service on its way
    String m_rp_line;                                     // the view's line after a failed look
    std::vector<app::cheevos::GameAsk> m_rp_asks;         // progress_asks(), kept
    bool m_rp_asks_dirty = true;                          // the shelf changed: computed again
    std::map<std::string, double> m_rp_asked_at;          // per game: when it was last asked (UI clock)
    std::map<std::string, uint64> m_rp_ran;               // games that ran or unlocked since last asked (the event's number)
    bool m_rp_line_warn = true;                           // the view's line is a warning (else plain)
    std::vector<std::pair<uint64, app::cheevos::SeenUnlock>> m_rp_seen; // unlocks seen, numbered
    app::dates::RunDates m_rp_dates; // unlock times known in this run (never written)
    std::unique_ptr<app::cheevos::SessionTimesJob> m_rt_job; // a session start's unlock times on their way
    std::string m_rt_job_game;       // the game it is for
    std::string m_run_since;         // when this run began ("2026-12-17 21:04"): "This session" on the Trainer Card
    uint64 m_played_rev = 0;         // counts games that ended (their saves' last play moved)
    std::map<std::string, std::string> m_tc_fake_played; // the checks' made-up last plays (card-fake), else empty
    uint64 m_rp_seq = 0, m_rp_job_seq = 0;                // the last unlock's number; the last one before the look began
    std::vector<std::string> m_rp_job_games;              // what the look on its way asks about
    // The Trainer Card
    app::card::Section m_tc_section = app::card::Section::Recent;
    int m_tc_row = 0;               // the focused row or card (among those that open a game)
    int m_tc_ctl = -1;              // the header's buttons with the keys: 0 Refresh all (or Cancel), 1 close (-1: the list)
    ScrollArea m_tc_sc;
    String m_tc_query;              // Search's words
    RectF m_tc_from;                // where it turns over from (the profile badge or the mark)
    bool m_tc_auto = false;         // just opened: ask about what may have changed
    int m_tc_auto_asked = 0;        // games asked on opening, this run (capped)
    app::card::RefreshQueue m_tc_queue;
    int m_tc_failed = 0;            // games the queue could not read
    bool m_rp_job_queue = false;    // the look on its way is the queue's
    bool m_tc_hold = false;         // checks: the queue holds still (nothing asked)
    bool m_tc_test_enter = false;   // checks: the focused row opens, as Enter does
    RectF m_mark_rect;              // the RetroAchievements mark as last drawn
    std::string m_tc_logged, m_tc_want_sig;
    int m_tc_scroll_to = -1;        // keys moved: bring this row into view
    std::vector<RectF> m_tc_star_rects;
    std::vector<app::card::Owned> m_tc_owned; // the shelf's games and their lists, kept while the lists stay the same
    std::vector<int> m_tc_gi;                  // their places in m_games
    uint64_t m_tc_owned_stamp = 0;
    bool m_tc_owned_ok = false;
    app::card::CardCache m_tc_cache;           // every section's lists, worked out once per change
    String m_tc_typed_early;                   // letters typed while the card was still turning over
    ScrollArea m_tc_side_sc;                   // the side column, when the window is too low for all of it
    unsigned m_test_dpi = 0;                   // checks: the display's dpi taken as this (0: the window's own)
    uint32_t m_bc_expand_pending = 0; // the panel opens on this achievement of m_bc_expand_game (from the card)
    std::string m_bc_expand_game;
    bool m_bc_expand_scroll = false;
    RectF m_profile_rect;           // the profile badge as last drawn
    int m_rt_logged_end = -1;                             // where host.log last said the Game runtime settings end
    bool m_autostart_waiting = false; // --play waits for the ROMs folder scan
    bool m_autostart_scanned = false; // ... once

    // firewall rule
    std::unique_ptr<app::FirewallSetup> m_fw;
    app::FirewallStatus m_fws; // read every frame
    bool m_fw_details = false;
    double m_fw_copied_t = -1;
    bool m_fw_press_continue = false; // --open setup-firewall-continue: press Continue once shown

    // onboarding
    int m_onboard_step = 0;   // app::onboard::Step: name, game runtime, ROMs folder, achievements, firewall
    int m_onboard_dir = 1;    // the card came in from the right (1) or the left (-1)
    double m_step_t = 1;      // time since the step changed
    int m_step_focus = 0;
    double m_step_primary_x = 0;
    String m_name_input;
    String m_name_error;
    double m_onboard_t = 0;
    bool m_onboard_leaving = false;
    double m_onboard_leave_t = 0;

    // settings
    app::settings::Focus m_set_nav;           // the category shown, and where the keys are on it
    ScrollArea m_set_sc;                      // the category's settings, when they are taller than the window
    int m_set_seen = -1;                      // the row the pane last brought into view
    std::array<std::pair<double, double>, app::settings::kRows> m_set_spans{}; // each row's top and bottom in the pane
    double m_set_content_h = 0;               // the category's height as drawn last
    double m_set_cat_t = 1;                   // time since the category changed
    std::string m_set_end_logged;             // checks: where host.log last said the category ends
    double m_set_walk_t = 0;
    std::array<bool, app::settings::kRows> m_set_named{}; // --settings-walk: rows whose name host.log has
    app::settings::Category m_set_message_cat = app::settings::Category::General; // where the message shows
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
    bool m_drag_app_volume = false;
    uint64 m_volume_serial = 0, m_last_volume_serial = 0;
    bool m_last_windows_covered = false;
    bool m_volume_dragging = false;
    std::thread m_key_thread; // holds the low-level keyboard hook and its message loop
    unsigned long m_key_thread_id = 0;
    uint64 m_pending_game_focus = 0;
    bool m_keyboard_last = false;       // game_has_keyboard() last frame
    bool m_keys_were_with_game = false; // the focused game's window had the foreground, last time it could
    bool m_host_has_game_keys = false;  // a click on the host kept the keys from the focused runtime game
    bool m_host_pick = false;           // this frame's click landed on an empty part of the stage
    bool m_stage_empty_press = false;   // the stage saw a press on none of its parts (the top row may still take it)
    bool m_close_enter = false; // --answer-close: Enter on the close confirmation this frame
    std::vector<DetectedController> m_controllers;
    double m_controllers_t = -1;

    // saves tab
    int m_sv_cart = 0;        // index into m_games of the open cartridge
    int m_sv_pane = 0;        // keyboard: 0 cartridge list, 1 the open cartridge's saves
    int m_sv_row = 0, m_sv_col = 0;
    bool m_sv_follow = false; // scroll the focused row into view
    double m_sv_open_t = 1;   // time since the open cartridge changed
    ScrollArea m_sv_sc;        // the open cartridge's list (design pixels)
    ScrollArea m_sv_list_sc;   // the list of cartridges on the left (design pixels)
    std::string m_sv_list_logged; // checks: the list's last state in host.log
    double m_sv_list_h_seen = -1;  // the list's view height and cart count last frame
    size_t m_sv_list_n_seen = 0;
    bool m_sv_list_follow = true; // bring the open cartridge into that list's view
    std::string m_sv_focus_save; // focus this save's row once it is listed
    mutable app::SaveSummaries m_saves_meta; // what the pages show of each save, read once per version
    app::Shelf m_sv_chip = app::kShelfAll; // the console chip shown on the Saves page (its own, not the library's)
    std::vector<app::Shelf> m_sv_chips;     // the chips, as last drawn
    int m_sv_chip_focus = -1;               // the keys on the chips (-1: on the list)
    std::string m_sv_jump;                  // type to jump: the letters typed
    double m_sv_jump_at = -9;               // ... when the last one was (Scene::Time)
    struct SavesCache {
        uint64 rev = 0;
        int cart = -1;
        std::vector<app::SaveRecord> saves, deleted;
        std::vector<app::QuarantinedCopy> set_aside;
        std::map<std::string, size_t> deleted_backups;
        std::map<std::string, std::filesystem::path> deleted_newest;
    } m_sv_cache;

    // The achievements panel
    bool m_bc_open = false, m_bc_keys = false;  // open; it has the keys (docked, the shelf may have them)
    double m_bc_k = 0;                          // 0 closed .. 1 out
    int32 m_bc_open_frame = -1;
    int32 m_bc_press_frame = -1000;             // the last press in the panel (beside the games: its keys stay)                 // the press that opened it is not a press beside it
    int m_bc_shown_game = -2;                   // the game it shows (-2: follow from scratch)
    double m_bc_swap_t = 1;                     // since the game changed (the crossfade)
    BcZone m_bc_zone = BcZone::List;
    int m_bc_row = 0, m_bc_ctl = 0;             // the focused row (in the shown rows), the focused control
    uint32_t m_bc_expanded = 0;                 // the open row's achievement (0 none)
    app::badges::Show m_bc_show = app::badges::Show::All;
    std::map<uint32_t, app::badges::Show> m_bc_sub_show; // each subset's own Show, by its set id
    std::vector<uint32_t> m_bc_list_sets;                // the list's subsets' set ids, in order (for the keys)
    uint32_t m_bc_list_ra_id = 0;                        // the listed game's id on the service (Choose subsets)
    bool m_bc_scroll_subsets = false;                    // --then-open badges-scroll-subsets: the list from its first subset
    unsigned m_bc_types = 0;                    // the type toggles that are on
    bool m_bc_sort_open = false;
    int m_bc_sort_focus = 0;
    RectF m_bc_sort_anchor, m_bc_rect;
    ScrollArea m_bc_sc;
    int m_bc_follow_row = -1; // the focused row the list last kept in view, and where it was
    double m_bc_follow_top = -1, m_bc_follow_bottom = -1;
    std::string m_bc_jump;                      // type to jump: the letters typed
    double m_bc_jump_t = 0;
    int m_bc_unseen = 0;                        // unlocks since the panel was last open (the tab's +n)
    struct BcTurn {
        double at = 0;        // g_ui.clock
        bool upgrade = false; // earned again in hardcore: silver to gold
    };
    std::map<uint32_t, BcTurn> m_bc_turn;       // a new unlock (or an upgrade): its row's badge turns over in place
    std::map<uint32_t, double> m_bc_row_y;      // each achievement row's place in the list, as last drawn
    std::map<uint32_t, double> m_bc_slide_from; // the places before an unlock moved the rows (Newest first)
    double m_bc_slide_t = 1;                    // since then (the rows slide 160 ms)
    double m_bc_beside_w = 0;                   // the panel's width beside the games
    bool m_bc_beside = false;                   // open beside the games on the stage: no scrim, the game keeps the keys
    int m_bc_ask_game = -1;                     // the game to ask about once m_bc_ask_at has passed (shelf walking)
    double m_bc_ask_at = 0;
    int m_bc_ask_wait = -1;                     // a look waiting for the one on its way (game; <= -2 forced)
    bool m_bc_seen_dirty = false;               // NEW tags shown: kept as seen when it closes
    bool m_bc_offline = false;                  // the last look could not reach the service
    bool m_bc_had_ra = false;                   // signed in when the panel last looked (a sign-in asks again)
    mutable bool m_bc_medal_only = false;       // on the stage, only the medal shows (no gutter for the whole tab)
    std::string m_bc_tab_logged, m_bc_logged, m_bc_want_sig;
    std::vector<std::pair<std::string, std::string>> m_bc_panel_wants; // the panel's badge pictures in order of need
    std::unique_ptr<app::badges::Cache> m_bc_cache;
    std::unique_ptr<app::badges::Fetcher> m_bc_fetch;
    std::map<std::string, BadgePic> m_bc_pics;
    double m_lib_x = 0;                         // the library starts here (the docked panel's width as it slides)

    // Pokédex overlay. Its data (what the saves and the running games own, what pops) is the
    // tracker's; the view keeps what it draws from and where the keys are.
    enum class DexFocus { All, Owned, Missing, Minimise, List, Section };
    // What of the Pokédex the collection has (all of it, or none).
    app::collection::DexParts m_dex_parts = app::collection::dex_parts(app::collection::current());
    bool m_dex_open = false;
    int32 m_dex_open_frame = -1; // the click that opened it is not a click outside it
    double m_dex_k = 0;          // 0 docked .. 1 open
    DexFocus m_dex_focus = DexFocus::All;
    ScrollArea m_dex_sc; // the grid (design pixels)
    app::dex::Tracker m_dex_data;
    struct DexView {
        double read_next = 0; // UI clock of the next live read while open
        int reads = 0;
        std::vector<double> pop = std::vector<double>(app::dex::kNationalSize + 1, -1.0); // by number: UI clock its pop starts; <0 none, inf: when at rest
        Texture atlas;        // every picture, in number order
        std::vector<ColorF> backgrounds;
        int picture_size = app::dex::kPictureSize;
        std::string source;   // the game the pictures come from
        app::dex::PictureSet last_read; // what the last read tried (its pictures are not kept here)
        std::future<app::dex::PictureSet> reading; // the read on its worker
        // Set once, at shutdown; never reset (a new read gets a new flag).
        std::shared_ptr<std::atomic<bool>> cancel_read = std::make_shared<std::atomic<bool>>(false);
        bool read_again = false; // the games changed while it ran
        uint64 read_started = 0; // Time::GetMillisec()
        int columns = 13;     // of the grid, from its width
        double device_w = 1600, device_h = 910; // the device, from the page (design pixels)
        double view_w = 1460, view_h = 648;     // the grid
        std::vector<app::dex::Section> sections; // the generations the list shows
        int section_focus = 0;  // the generation chip the keys are on (DexFocus::Section)
        int lit = 0;            // the generation in view
        int cursor = 0;         // the focused tile: its place in the list
        int card = 0;           // the species card shown (its number), 0: none
        double card_k = 0;      // 0 closed .. 1 open
        double key_repeat = 0;  // UI clock of the next repeat of a held arrow
        std::string logged;     // what host.log last said about the view (checks)
    } m_dexv;

    // ROMs folder
    std::unique_ptr<app::RomScanner> m_roms;
    app::RomFolderView m_rv;          // as last read from the scanner
    uint64 m_rv_rev = 0;
    bool m_games_stale = false;       // the scan changed while the shelf could not follow
    uint64 m_arrived_seen = 0;
    std::map<std::string, double> m_drop_at; // game id -> UI clock when its cart starts to drop in
    std::string m_drop_folder;         // a folder dropped onto the window, waiting for the confirm
    ScrollArea m_nr_sc;                // the Not recognised list
    double m_scan_shown_t = 0;         // how long a watch scan has run (shown after 0.5 s)
    std::string m_empty_logged, m_shelf_logged; // what host.log last said about the library page
    uint64 m_empty_drawn_frame = 0;              // the last frame that drew the empty library page
    int m_empty_clicks_wait = 0;                 // frames until the empty library's clickables are logged

    // Backups / delete dialogs
    std::string m_sv_target;
    bool m_sv_target_deleted = false;
    std::vector<app::BackupInfo> m_sv_backups;

    bool m_closing = false;
    bool m_shutting_down = false, m_end_session = false; // shutdown() ran; Windows is ending the session
};

} // namespace pv::ui
