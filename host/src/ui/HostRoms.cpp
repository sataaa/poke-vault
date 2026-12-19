// The ROMs folder in the window: the shelf built from its scan, the "Choose your ROMs folder"
// card, the setup step, a scan's rising count and Cancel, the quiet "Not recognised (n)" list,
// a folder that goes away, new cartridges dropping onto the shelf, and a folder dropped onto
// the window.
#include "../app/Onboarding.hpp"
#include "../platform/DolphinTool.hpp"
#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"

namespace pv::ui {

using platform::path_from_utf8;
using platform::path_utf8;

namespace {

String u8(const std::string& s) { return Unicode::FromUTF8(s); }
String fill(const String& pattern, const String& arg) { return pattern.replaced(U"{}", arg); }

// 1240 -> "1,240"
String grouped(int n) {
    String s = Format(n);
    for (int at = (int)s.size() - 3; at > 0; at -= 3) s.insert(s.begin() + at, U',');
    return s;
}

constexpr double kDropTime = 0.12;    // one cart drops onto the ledge
constexpr double kDropStagger = 0.04; // the next one starts this much later
constexpr double kArrivalMax = 0.40;  // all of them, at most

const app::CatalogGame* catalog_game(const std::vector<app::CatalogGame>& c, const std::string& id) {
    for (const app::CatalogGame& g : c)
        if (g.id == id) return &g;
    return nullptr;
}

} // namespace

std::string HostApp::roms_folder() const {
    if (m_opts.roms_dir) return path_utf8(m_opts.roms_dir->lexically_normal());
    return m_cfg.roms_folder;
}

void HostApp::init_roms() {
    std::string cached_folder;
    std::vector<app::RomEntry> cached = m_library->rom_scan(&cached_folder);
    const std::string folder = roms_folder();
    const bool scanned = !folder.empty() && cached_folder == folder;
    if (!scanned) cached.clear();
    PV_LOG("ROMs folder: %s (%zu file(s) known from the last scan)", folder.empty() ? "none chosen" : folder.c_str(), cached.size());
    app::SaveLibrary* library = m_library.get();
    m_roms = std::make_unique<app::RomScanner>(
        m_catalog, [library](const std::string& f, const std::vector<app::RomEntry>& files) { library->set_rom_scan(f, files); });
    m_roms->set_gba_bios(m_gba_bios);
    m_roms->set_ds_bios(m_ds_bios);
    m_roms->set_not_games(m_not_games);
    update_disc_probe(); // before the start: discs known from before show only when Dolphin can read them
    m_roms->start(folder, std::move(cached), scanned);
    m_rv = m_roms->view();
    m_rv_rev = m_rv.revision;
    m_arrived_seen = m_rv.arrived_seq;
    // A folder that is gone is greyed from the first picture on.
    std::error_code ec;
    if (!folder.empty() && !std::filesystem::is_directory(path_from_utf8(folder), ec)) m_rv.missing = true;
    rebuild_games();
    m_library->set_installed(m_games); // also when the shelf is empty: library.json exists from the first start
}

void HostApp::poll_roms() {
    if (!m_roms) return;
    update_disc_probe();
    m_scan_shown_t = m_rv.scanning ? m_scan_shown_t + g_ui.dt : 0;
    if (m_roms->revision() != m_rv_rev) {
        const std::string before = m_rv.folder;
        m_rv = m_roms->view();
        m_rv_rev = m_rv.revision;
        bool arrival = false;
        // A newly chosen folder finished its scan: it is the ROMs folder from now on.
        if (!m_rv.folder.empty() && m_rv.folder != roms_folder()) {
            m_cfg.roms_folder = m_rv.folder;
            m_opts.roms_dir.reset();
            save_config();
            PV_LOG("ROMs folder is now %s", m_rv.folder.c_str());
            arrival = !m_onboarding;
        }
        if (m_rv.arrived_seq != m_arrived_seen) {
            m_arrived_seen = m_rv.arrived_seq;
            String names;
            int discs = 0, cards = 0, carts = 0;
            for (const std::string& id : m_rv.arrived) {
                const app::CatalogGame* g = catalog_game(m_catalog, id);
                names += (names.isEmpty() ? U"" : U", ") + u8(g ? g->title : id);
                (g && (g->form == "disc" || g->gamecube()) ? discs : g && g->form == "ds" ? cards : carts)++;
                m_drop_at[id] = g_ui.clock;
                PV_LOG("new cartridge in the ROMs folder: %s", id.c_str());
            }
            const int kinds = (discs > 0) + (cards > 0) + (carts > 0);
            const Str news = kinds > 1 ? Str::RomsNewGames : discs ? Str::RomsNewDisc : cards ? Str::RomsNewCard : Str::RomsNewCart;
            if (!names.isEmpty() && !m_onboarding) show_toast(fill(tr(news), names));
        }
        m_games_stale = true;
        if (m_games_stale) rebuild_games();
        if (arrival && before != m_rv.folder) start_arrival();
    } else if (m_games_stale) {
        rebuild_games();
    }
    if (m_autostart_waiting && !m_rv.scanning && m_rv.looked && !m_onboarding) {
        m_autostart_scanned = true; // a cart still missing now is not in the folder: start the others
        autostart();
    }
    // --open not-recognised (test option): the list, once the folder has been looked through.
    if (m_opts.open == "not-recognised" && !m_onboarding && !m_rv.scanning && m_rv_rev > 1 && not_recognised_count() > 0) {
        m_opts.open.clear();
        open_not_recognised();
    }
}

void HostApp::rebuild_games() {
    std::vector<std::string> duplicates;
    std::vector<app::InstalledGame> carts =
        app::carts_from(path_from_utf8(m_rv.folder), m_rv.files, m_catalog, m_rv.missing, &duplicates);
    bool same = carts.size() == m_games.size();
    for (size_t i = 0; same && i < carts.size(); i++) same = carts[i].game.id == m_games[i].game.id;
    if (same) { // nothing moves: indices held by running games stay right
        m_games = std::move(carts);
        m_rp_asks_dirty = true;
        m_games_stale = false;
        return;
    }
    // Another set of carts changes every index. Dialogs and a waiting start hold their game by id
    // and look it up at the answer; the running games hold theirs by index, so the new set waits
    // until none runs.
    if (running()) {
        m_games_stale = true;
        return;
    }
    m_games_stale = false;
    for (const std::string& d : duplicates) PV_LOG("ROMs folder: %s is another dump of a game already on the shelf", d.c_str());
    std::vector<std::string> before;
    for (const app::InstalledGame& g : m_games) before.push_back(g.game.id);
    std::map<std::string, std::pair<motion::Spring, motion::Spring>> lifts;
    for (size_t i = 0; i < m_games.size() && i < m_lift.size() && i < m_row_lift.size(); i++)
        lifts[m_games[i].game.id] = {m_lift[i], m_row_lift[i]};
    m_games = std::move(carts);
    // What the page shows and follows (the selection, the open cartridge on the Saves page, the
    // achievements panel's game) stays on the same game where it is still there.
    auto moved = [&](int index) { return index >= 0 && index < (int)before.size() ? game_index(before[(size_t)index]) : -1; };
    const int selected = moved(m_selected);
    const bool selected_gone = selected < 0;
    m_selected = std::max(0, selected);
    m_sv_cart = std::max(0, moved(m_sv_cart));
    if (m_bc_shown_game >= 0 && (m_bc_shown_game = moved(m_bc_shown_game)) < 0) m_bc_shown_game = -3; // follow again
    if (m_bc_ask_game >= 0) m_bc_ask_game = moved(m_bc_ask_game);
    if (m_bc_ask_wait >= 0) m_bc_ask_wait = moved(m_bc_ask_wait);
    else if (m_bc_ask_wait <= -2) m_bc_ask_wait = moved(-2 - m_bc_ask_wait) >= 0 ? -2 - moved(-2 - m_bc_ask_wait) : -1;
    m_rp_asks_dirty = true;
    m_library->set_installed(m_games);
    m_lift.assign(m_games.size(), motion::Spring{});
    m_row_lift.assign(m_games.size(), motion::Spring{});
    for (size_t i = 0; i < m_games.size(); i++)
        if (const auto it = lifts.find(m_games[i].game.id); it != lifts.end()) m_lift[i] = it->second.first, m_row_lift[i] = it->second.second;
    m_sv_cart = std::clamp(m_sv_cart, 0, std::max(0, (int)m_games.size() - 1));
    if (m_row_focus >= 0 || app::shelf_tabs(m_games, m_consoles).empty()) { // -1: the shelf switcher, kept while there are shelves
        const int row = moved(m_row_focus); // the same cart keeps the keys; clamped only when it went
        m_row_focus = row >= 0 ? row : std::clamp(m_row_focus, 0, std::max(0, (int)m_games.size() - 1));
    }
    m_cart_menu = -1;
    m_detail_focus = -1;
    refresh_shelves(true); // the shelves hold indices into the new carts
    // The selected game left: the selection goes to the first game of the shown shelf, also while a
    // dialog is open (a dialog holds its own game by id, never the selection).
    if (selected_gone) {
        m_selected = m_on_shelf.empty() ? 0 : m_on_shelf.front();
        m_shelf_snap = true;
    }
    m_dex_data.invalidate(); // the Pokédex's size follows the games
    PV_LOG("shelf: %zu cartridge(s) from %s", m_games.size(), m_rv.folder.empty() ? "no ROMs folder" : m_rv.folder.c_str());
    log_held_games();
    // The Transfer Pak picker lists cartridges by their place: listed again from the new games (one
    // whose cartridge left is taken out, and the picker says so).
    if (m_modal == Modal::TransferPak) refresh_pak();
    if (app::dex::pictures_stale(m_games, m_dexv.last_read)) load_dex_pictures();
}

// host.log, after the games changed: what the open dialog or a waiting start holds, and whether that
// game is still on the shelf (it is looked up again at the answer).
void HostApp::log_held_games() {
    struct Held {
        const char* what;
        bool open; // its dialog is open (or the start waits)
        const app::HeldGame& game;
    };
    const Held held[] = {{"the waiting start", m_pending.waiting(), m_pending.game()},
                         {"Play", m_modal == Modal::ConfirmStadium, m_confirm_start},
                         {"Transfer Pak", m_modal == Modal::TransferPak, m_pak_game},
                         {"restart", m_modal == Modal::Relink, m_relink_ask.start_game},
                         {"link", m_modal == Modal::Gen3Link, m_link_ask.start_game},
                         {"catch warning", m_modal == Modal::CatchWarn, m_catch_ask.start},
                         {"Pokémon Box warning", m_modal == Modal::BoxWarn, m_box_start},
                         {"Pokémon Center reminder", m_modal == Modal::CenterNote, m_center_start}};
    for (const Held& h : held)
        if (h.open && h.game.held())
            PV_LOG("held by id: %s, %s %s", h.what, h.game.id.c_str(),
                   app::find_game(m_games, h.game) >= 0 ? "still on the shelf" : "no longer on the shelf");
}

void HostApp::choose_roms_folder(const std::string& folder) {
    PV_LOG("ROMs folder chosen: %s (looking through it)", folder.c_str());
    m_roms->choose(folder);
    g_ui.play(Sfx::Tick);
}

// DolphinTool from the installed runtime reads a disc's header (no user folder: it reads only the
// disc), then its RetroAchievements hash with a user folder of the app's own, never the player's.
void HostApp::update_disc_probe() {
    if (m_disc_probe_set || !m_roms || !m_runtime) return;
    // The tool is looked for only when the runtime's state changes (installed, repaired, updated).
    const std::string state = std::to_string(m_rt.installed_set) + "|" + std::to_string(m_rt.bad_files.size()) + "|" +
                              std::to_string((int)m_rt.state) + "|" + std::to_string((int)m_rt.job);
    if (state == m_disc_probe_state) return;
    m_disc_probe_state = state;
    if (!runtime_ready() || !m_runtime->pins().dolphin.present()) return;
    const std::filesystem::path tool = m_runtime->paths().install / path_from_utf8(m_runtime->pins().dolphin.tool);
    std::error_code ec;
    if (!std::filesystem::is_regular_file(tool, ec)) return;
    m_disc_probe_set = true;
    const std::filesystem::path work = m_paths.root / "dolphin-tool";
    PV_LOG("GameCube discs are looked at with %s", path_utf8(std::filesystem::path(tool).make_preferred()).c_str());
    m_roms->set_disc_probe([tool, work](const std::filesystem::path& disc, app::DiscHeader* out, std::string* err,
                                        const std::atomic<bool>* cancel) {
        std::error_code e;
        std::filesystem::create_directories(work / "User", e);
        const std::string d = path_utf8(disc);
        const auto cancelled = [cancel] { return cancel && cancel->load(); };
        // An .iso or .gcm comes with its game ID; the others (.rvz, .gcz, .ciso) are read by "header".
        if (out->disc_id.empty()) {
            const platform::ToolRun header = platform::run_dolphin_tool(tool, {"header", "-i", d}, work, 30000, cancelled);
            if (!header.ok || !app::parse_disc_header(header.output, out)) {
                *err = header.ok ? "no game ID in its header" : header.error;
                return false;
            }
        }
        const platform::ToolRun hash =
            platform::run_dolphin_tool(tool, {"verify", "-u", path_utf8(work / "User"), "-i", d, "-a", "rchash"}, work, 120000, cancelled);
        if (cancelled()) {
            *err = "cancelled";
            return false;
        }
        out->ra_hash = hash.ok ? app::parse_ra_hash(hash.output) : std::string();
        PV_LOG("disc %s: %s rev %d, RetroAchievements hash %s", path_utf8(disc.filename()).c_str(), out->disc_id.c_str(), out->revision,
               out->ra_hash.empty() ? ("not computed (" + hash.error + "), tried again at the next start").c_str() : out->ra_hash.c_str());
        return true;
    });
}

// The player's Game Boy Advance BIOS: the one chosen in Settings while it is still there and the
// same file, else the first one the ROMs folder scan found.
const HostApp::BiosLook& HostApp::gba_bios_look() const {
    std::error_code ec;
    const std::filesystem::path f = path_from_utf8(m_cfg.gba_bios);
    std::string key = m_cfg.gba_bios + "|" + std::to_string(m_rv.revision) + "|" + (m_rv.missing ? "1" : "0");
    if (!m_cfg.gba_bios.empty()) {
        const uint64_t size = std::filesystem::file_size(f, ec);
        const auto when = std::filesystem::last_write_time(f, ec);
        key += "|" + std::to_string(ec ? 0 : size) + "|" + std::to_string(ec ? 0 : (long long)when.time_since_epoch().count());
    }
    if (key == m_bios_look.key) return m_bios_look;
    BiosLook look;
    look.key = key;
    if (!m_rv.folder.empty() && !m_rv.missing)
        for (const app::RomEntry& e : m_rv.files)
            if (e.bios) {
                look.found_path = e.path;
                look.source = app::RomSource{path_from_utf8(m_rv.folder) / path_from_utf8(e.path), e.inner, m_gba_bios.sha1};
                break;
            }
    look.state = look.source ? BiosLook::State::Found : BiosLook::State::None;
    if (!m_cfg.gba_bios.empty() && !m_gba_bios.sha1.empty()) {
        if (!std::filesystem::is_regular_file(f, ec)) {
            look.state = BiosLook::State::ChosenMissing;
        } else {
            const app::RomEntry e = app::identify_rom(f, path_utf8(f.filename()), {}, nullptr, nullptr, &m_gba_bios);
            if (e.bios) {
                look.state = BiosLook::State::Chosen;
                look.source = app::RomSource{f, e.inner, m_gba_bios.sha1};
            } else {
                look.state = BiosLook::State::ChosenWrong;
            }
        }
        if (look.state != BiosLook::State::Chosen)
            PV_LOG("Game Boy Advance BIOS: the chosen %s is %s%s", m_cfg.gba_bios.c_str(),
                   look.state == BiosLook::State::ChosenMissing ? "not there" : "not a Game Boy Advance BIOS",
                   look.source ? ", the ROMs folder's is used" : "");
    }
    m_bios_look = std::move(look);
    return m_bios_look;
}

std::optional<app::RomSource> HostApp::gba_bios_source() const { return gba_bios_look().source; }

const app::DsSystemFiles& HostApp::ds_system_files() const {
    // Chosen again only when the ROMs folder's view changes (Settings asks every frame).
    const std::string key = m_rv.folder + "|" + std::to_string(m_rv.revision) + "|" + (m_rv.missing ? "1" : "0");
    if (key != m_ds_files_key) {
        m_ds_files_key = key;
        m_ds_files = m_rv.folder.empty() ? app::DsSystemFiles{}
                                         : app::ds_system_files(path_from_utf8(m_rv.folder), m_rv.files, m_ds_bios, m_rv.missing);
    }
    return m_ds_files;
}

void HostApp::choose_gba_bios() {
    std::filesystem::path f;
    if (!test_folder_answer("gba-bios", f)) {
        const Optional<FilePath> file = Dialog::OpenFile({FileFilter{tr(Str::GbaBiosFilter), {U"bin", U"gba", U"rom", U"zip"}}, FileFilter{tr(Str::SvAllFiles), {}}});
        if (!file) return;
        f = path_from_utf8(file->toUTF8());
    }
    if (f.empty()) return;
    f = f.make_preferred().lexically_normal();
    const app::RomEntry e = app::identify_rom(f, path_utf8(f.filename()), {}, nullptr, nullptr, &m_gba_bios);
    if (!e.bios) {
        PV_LOG("Settings: %s is not a Game Boy Advance BIOS", path_utf8(f).c_str());
        show_toast(tr(Str::SetGbaBiosWrong));
        g_ui.play(Sfx::Error);
        return;
    }
    m_cfg.gba_bios = path_utf8(f);
    save_config();
    PV_LOG("Settings: Game Boy Advance BIOS chosen: %s", m_cfg.gba_bios.c_str());
    g_ui.play(Sfx::Tick);
}

void HostApp::pick_roms_folder() {
    if (std::filesystem::path answer; test_folder_answer("roms", answer)) {
        if (!answer.empty()) choose_roms_folder(path_utf8(answer.make_preferred().lexically_normal()));
        return;
    }
    const std::string now = roms_folder();
    const Optional<FilePath> dir = Dialog::SelectFolder(now.empty() ? U"" : u8(now), tr(Str::RomsChoose));
    if (!dir) return;
    choose_roms_folder(path_utf8(path_from_utf8(dir->toUTF8()).make_preferred().lexically_normal()));
}

// A folder (or a ROM file, meaning its folder) dropped onto the window becomes the ROMs folder
// after a confirm; on the setup step it is the answer to the step's question.
void HostApp::handle_dropped_files() {
    if (!DragDrop::HasNewFilePaths()) return;
    const Array<DroppedFilePath> dropped = DragDrop::GetDroppedFilePaths();
    if (dropped.isEmpty()) return;
    std::filesystem::path p = path_from_utf8(dropped[0].path.toUTF8()).make_preferred();
    std::error_code ec;
    if (!std::filesystem::is_directory(p, ec)) p = p.parent_path();
    if (!std::filesystem::is_directory(p, ec)) return;
    const std::string folder = path_utf8(p.lexically_normal());
    PV_LOG("folder dropped onto the window: %s", folder.c_str());
    if (m_onboarding) {
        if (app::onboard::step_at(m_onboard_step) == app::onboard::Step::Roms) choose_roms_folder(folder);
        return;
    }
    if (m_modal != Modal::None) return;
    m_drop_folder = folder;
    m_modal = Modal::ConfirmRoms;
    m_modal_t = 0;
    m_modal_focus = app::nav::footer_first_focus(false); // Use: nothing is lost, the folder can be changed back
    g_ui.play(Sfx::Prompt);
}

int HostApp::not_recognised_count() const {
    int n = 0;
    for (const app::RomEntry& e : m_rv.files) n += e.not_recognised();
    return n;
}

String HostApp::rom_note(const app::RomEntry& e) const {
    if (e.not_game == "voice") return fill(tr(Str::RomsNeedsVoiceUnit), u8(e.not_game_label));
    if (!e.not_game.empty()) return fill(tr(Str::RomsEventCart), u8(e.not_game_label));
    if (e.problem == "damaged") return tr(Str::RomsDamaged);
    if (e.problem == "zipped disc") return tr(Str::RomsZippedDisc);
    if (e.problem == "pending") return tr(Str::RomsDiscPending);
    if (e.problem == "too big") return tr(Str::RomsTooBig);
    if (!e.disc_id.empty() && e.problem.empty() && e.like.empty()) return fill(tr(Str::RomsDiscOther), u8(e.disc_id));
    if (!e.problem.empty()) return tr(Str::RomsUnreadable);
    if (e.like.empty()) return tr(Str::RomsNotSupported);
    const app::CatalogGame* g = catalog_game(m_catalog, e.like);
    const String title = u8(g ? g->title : e.like);
    const String wanted = u8(g && !g->accepted.empty() ? g->accepted[0].label : std::string());
    // A game the player translates: the untranslated original (its Japanese header) is told so.
    const bool untranslated = g && g->player_patched && e.like_detail.find("Japan") != std::string::npos;
    return tr(untranslated ? Str::RomsNeedsPatch : e.like_detail.empty() ? Str::RomsLooksLikePlain : Str::RomsLooksLike)
        .replaced(U"{0}", title)
        .replaced(U"{1}", u8(e.like_detail))
        .replaced(U"{2}", wanted);
}

void HostApp::open_not_recognised() {
    m_modal = Modal::NotRecognised;
    m_modal_t = 0;
    m_modal_focus = 0;
    m_nr_sc.s.jump(0);
    for (const app::RomEntry& e : m_rv.files)
        if (e.not_recognised()) PV_LOG("not recognised: %s: %s", e.path.c_str(), rom_note(e).toUTF8().c_str());
}

bool HostApp::draw_text_link(const String& label, const Vec2& lc, double size) {
    const Theme& t = T();
    const RectF r = text_left_center(label, size, lc, t.accent_text);
    const Feel f = feel(r.stretched(px(6), px(4)));
    if (f.over) {
        RectF{r.x, r.y + r.h - px(2), r.w, px(2)}.draw(t.accent_text);
        Cursor::RequestStyle(CursorStyle::Hand);
    }
    return f.fired;
}

bool HostApp::draw_roms_progress(const RectF& r, bool cancel_focused) {
    const Theme& t = T();
    const bool can_cancel = m_rv.chosen;
    const String cancel = tr(Str::Cancel);
    const double cw = can_cancel ? pill_width(cancel, 20, 26) : 0;
    const RectF area{r.x, r.y, r.w - (can_cancel ? cw + px(16) : 0), r.h};
    String label = m_rv.total > 0 ? tr(Str::RomsLooking).replaced(U"{0}", grouped(m_rv.seen)).replaced(U"{1}", grouped(m_rv.total))
                                  : tr(Str::RomsListing);
    if (m_rv.chosen) {
        const int found = (int)m_rv.found.size();
        label += U" · " + (found == 0 ? tr(Str::RomsFoundNone)
                           : found == 1 ? tr(Str::RomsFoundOne) : fill(tr(Str::RomsFoundMany), Format(found)));
    }
    text_fit(label, 20, 14, Vec2{area.x, area.y + px(14)}, area.w, t.ink);
    const RectF track{area.x, area.y + area.h - px(14), area.w, px(8)};
    track.rounded(track.h / 2).draw(with_alpha(t.ink, 0.15));
    const double k = m_rv.total > 0 ? clamp01((double)m_rv.seen / m_rv.total) : 0.0;
    if (k > 0) RectF{track.x, track.y, track.w * k, track.h}.rounded(track.h / 2).draw(t.accent);
    if (!can_cancel) return false;
    const RectF cb{r.x + r.w - cw, r.center().y - px(26), cw, px(52)};
    return pill_button(cb, cancel, ButtonKind::Secondary, cancel_focused, true, 20);
}

// The library with no cartridges: one card, one explanation, one primary button.
void HostApp::draw_empty_state() {
    const Theme& t = T();
    // The clickables are logged after three frames in a row of this page: a frame of another page
    // starts the count again.
    const uint64 frame = Scene::FrameCount();
    if (m_empty_drawn_frame + 1 != frame) m_empty_clicks_wait = m_opts.log_clickables && m_empty_logged == "no ROMs folder" ? 3 : 0;
    m_empty_drawn_frame = frame;
    const double W = page_w();
    const RectF card{std::round((W - px(960)) / 2), px(72 + 116), px(960), px(470)};
    const RectF body = card_with_header(card, tr(Str::EmptyKicker), tr(Str::EmptyTitle), t.accent);
    const double x = body.x + px(40), w = body.w - px(80);
    const bool scanning = m_rv.scanning;
    const bool keys = m_zone == Zone::Content && page_has_keys() && !running() && m_tab == Tab::Library &&
                      Scene::FrameCount() != m_keys_used_frame;
    String lead = tr(Str::EmptyLead);
    ColorF lead_color = t.ink;
    if (!scanning && !m_rv.folder.empty()) {
        lead = m_rv.missing ? fill(tr(Str::RomsMissingLine), u8(m_rv.folder)) : fill(tr(Str::EmptyNoneFound), u8(m_rv.folder));
        if (m_rv.missing) lead_color = t.warning_text;
    }
    text_box(lead, 26, RectF{x, body.y + px(30), w, px(110)}, lead_color);
    const RectF box{x, body.y + px(150), w, px(110)};
    box.rounded(px(18)).draw(t.surface_alt);
    // A small folder.
    const RectF icon{box.x + px(26), box.center().y - px(24), px(60), px(46)};
    RectF{icon.x, icon.y - px(8), px(26), px(14)}.rounded(px(5)).draw(t.cart_gb);
    icon.rounded(px(8)).draw(t.cart_gb);
    icon.rounded(px(8)).drawFrame(px(2), 0, hex(0x3A2A3124));
    RectF{icon.x, icon.y + px(10), icon.w, px(3)}.draw(hex(0x3A2A3118));
    const double bx = icon.x + icon.w + px(22), bw = box.x + box.w - px(26) - bx;
    if (scanning) {
        if (draw_roms_progress(RectF{bx, box.center().y - px(26), bw, px(52)}, keys)) m_roms->cancel();
        if (keys && (nav_enter() || nav_back()) && m_rv.chosen) m_roms->cancel();
    } else {
        text_fit(tr(Str::EmptyFolderLine), 20, 14, Vec2{bx, box.y + px(26)}, bw, t.ink_muted);
        const String choose = tr(Str::RomsChoose);
        const RectF pb{bx, box.y + px(48), pill_width(choose, 22, 32), px(52)};
        if (pill_button(pb, choose, ButtonKind::Primary, keys, true, 22) || (keys && nav_enter())) pick_roms_folder();
        // For the window check: what can be clicked on the page besides the top bar and the dock,
        // once the card has been drawn for a few frames.
        if (m_empty_clicks_wait > 0 && --m_empty_clicks_wait == 0) {
            const RectF body = content_area(), dock = pokedex_dock_rect();
            int others = 0, button = 0;
            for (const RectF& r : clickables_last_frame()) {
                if (!r.intersects(body) || r.intersects(dock)) continue;
                if (std::abs(r.x - pb.x) < 1 && std::abs(r.y - pb.y) < 1 && std::abs(r.w - pb.w) < 1 && std::abs(r.h - pb.h) < 1) button++;
                else others++;
            }
            PV_LOG("library: on the empty library page, besides the top bar and the dock: %d Choose button(s), %d other clickable(s)",
                   button, others);
        }
    }
    const double fy = box.y + box.h + px(30);
    text_left_center(tr(Str::EmptyNothingCopied), 20, Vec2{x, fy}, t.ink_muted);
    if (const int nr = not_recognised_count(); nr > 0 && !scanning) {
        const String link = fill(tr(Str::RomsNotRecognised), Format(nr));
        if (draw_text_link(link, Vec2{x + w - text_width(link, 20), fy}, 20)) open_not_recognised();
    }
    const RectF ledge{std::round((W - px(1460)) / 2), px(72 + 788), px(1460), px(26)};
    const ScopedColorMul2D fade{ColorF{1, 0.7}};
    ledge.rounded(ledge.h / 2).drawShadow(Vec2{0, px(10)}, px(24), 0, t.shadow);
    ledge.rounded(ledge.h / 2).draw(t.surface);
    // For the window check: what the card says.
    const std::string state = scanning ? "scanning" : m_rv.folder.empty() ? "no ROMs folder" : m_rv.missing ? "folder not found" : "nothing recognised";
    if (state != m_empty_logged) {
        m_empty_logged = state;
        m_empty_clicks_wait = m_opts.log_clickables && state == "no ROMs folder" ? 3 : 0;
        PV_LOG("library: the Choose your ROMs folder card (%s)", state.c_str());
    }
}

String HostApp::nr_group_title(app::NotRecognisedGroup g) {
    switch (g) {
    case app::NotRecognisedGroup::OtherVersion: return tr(Str::RomsGroupOtherVersion) + U" ({})";
    case app::NotRecognisedGroup::NotSupported: return tr(Str::RomsGroupNotSupported) + U" ({})";
    case app::NotRecognisedGroup::EventCart: return tr(Str::RomsGroupEventCart) + U" ({})";
    case app::NotRecognisedGroup::NotPlayable: return tr(Str::RomsGroupNotPlayable) + U" ({})";
    case app::NotRecognisedGroup::NeedsRuntime: return tr(Str::RomsGroupNeedsRuntime) + U" ({})";
    case app::NotRecognisedGroup::CannotRead: return tr(Str::RomsGroupCannotRead) + U" ({})";
    }
    return U"{}";
}

void HostApp::draw_not_recognised_modal(double scale) {
    const Theme& t = T();
    const double W = page_w(), H = page_h();
    const RectF card{W / 2 - px(560), H / 2 - px(330), px(1120), px(660)};
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    // The list, grouped by reason: a heading over each group, then its files.
    struct Row {
        const app::RomEntry* entry = nullptr; // null: a group's heading
        String heading;
    };
    std::vector<Row> rows;
    int count = 0;
    for (const app::NotRecognisedSection& sec : app::group_not_recognised(m_rv.files)) {
        rows.push_back({nullptr, fill(nr_group_title(sec.group), Format(sec.rows.size()))});
        for (int i : sec.rows) rows.push_back({&m_rv.files[i], {}});
        count += (int)sec.rows.size();
    }
    const RectF body = card_with_header(card, tr(Str::RomsKicker), fill(tr(Str::RomsNotRecognised), Format(count)), t.accent);
    const double x = body.x + px(40), w = body.w - px(80);
    text_fit(fill(tr(Str::RomsNotRecLead), u8(m_rv.folder)), 20, 14, Vec2{x, body.y + px(30)}, w, t.ink_muted);
    // The list, on the shared scroller.
    const double row_h = 84, head_h = 44;
    std::vector<double> top(rows.size());
    double total = 0;
    for (size_t i = 0; i < rows.size(); i++) top[i] = total, total += rows[i].entry ? row_h : head_h;
    const RectF view{x, body.y + px(58), w, card.y + card.h - px(32 + 68 + 20) - (body.y + px(58))};
    const double view_h = view.h / px(1);
    const double max = std::max(0.0, total - view_h);
    m_nr_sc.update(view, max, Axis::Y, row_h, true);
    {
        const Rect old_clip = Graphics2D::GetScissorRect();
        const ScopedRenderStates2D clip_state{RasterizerState::SolidCullNoneScissor};
        Graphics2D::SetScissorRect(view.asRect());
        for (size_t i = 0; i < rows.size(); i++) {
            const double y = view.y + px(top[i]) - px(m_nr_sc.offset());
            const double hh = rows[i].entry ? row_h : head_h;
            if (y > view.y + view.h || y + px(hh) < view.y) continue;
            if (!rows[i].entry) {
                text_fit(rows[i].heading, 20, 14, Vec2{view.x + px(4), y + px(26)}, view.w - px(32), t.accent_text);
                continue;
            }
            const RectF r{view.x, y + px(6), view.w - px(24), px(row_h - 12)};
            r.rounded(px(14)).draw(t.surface_alt);
            text_fit(u8(rows[i].entry->path), 22, 15, Vec2{r.x + px(20), r.y + px(22)}, r.w - px(40), t.ink);
            text_fit(rom_note(*rows[i].entry), 18, 13, Vec2{r.x + px(20), r.y + px(52)}, r.w - px(40), t.ink_muted);
        }
        Graphics2D::SetScissorRect(old_clip);
    }
    edge_fades(view, Axis::Y, m_nr_sc.offset(), max, t.surface);
    if (max > 0) scrollbar(RectF{view.x + view.w - px(12), view.y, px(10), view.h}, m_nr_sc, view_h, true);
    const String close = tr(Str::Close);
    const double ow = std::max(pill_width(close, 24, 40), px(160));
    bool hit = pill_button(RectF{card.x + card.w - px(40) - ow, card.y + card.h - px(32 + 68), ow, px(68)}, close,
                           ButtonKind::Primary, true);
    if (m_modal_t > 0 && nav_enter()) hit = true;
    if (hit) m_modal = Modal::None;
}

void HostApp::draw_confirm_roms_modal(double scale) {
    const Theme& t = T();
    const double W = page_w(), H = page_h();
    const RectF card{W / 2 - px(460), H / 2 - px(210), px(920), px(420)};
    const Transformer2D tr2{Mat3x2::Scale(scale, card.center())};
    RoundRect{card, px(24)}.drawShadow(Vec2{0, px(20)}, px(60), 0, t.modal_shadow);
    const RectF body = card_with_header(card, tr(Str::RomsKicker), tr(Str::RomsDropTitle), t.accent);
    text_box(fill(tr(Str::RomsDropBody), u8(m_drop_folder)), 24, RectF{body.x + px(40), body.y + px(30), body.w - px(80), px(120)}, t.ink);
    using A = app::nav::FooterAnswer;
    const A answer = dialog_footer(card, {tr(Str::Cancel), tr(Str::RomsDropUse), ButtonKind::Primary, 160, 0});
    if (answer == A::Cancel) m_modal = Modal::None;
    if (answer == A::Confirm) {
        m_modal = Modal::None;
        choose_roms_folder(m_drop_folder);
    }
}

// Setup step 3: where the games are.
void HostApp::draw_roms_step(const RectF& body, const RectF& primary_slot, bool keys, bool* leave) {
    const Theme& t = T();
    const double x = body.x + px(40), w = body.w - px(80);
    text_box(tr(Str::RomsStepBody), 24, RectF{x, body.y + px(26), w, px(110)}, t.ink);
    const double y = body.y + px(160);
    enum { kPrimary = 1, kChoose, kNotNow, kCancel };
    std::vector<UiButton> buttons;
    const bool chosen = !m_rv.folder.empty();
    if (m_rv.scanning) {
        if (draw_roms_progress(RectF{x, y, w, px(52)}, keys && m_step_focus == kCancel)) m_roms->cancel();
    } else if (chosen) {
        text_fit(fill(tr(Str::RomsStepFolder), u8(m_rv.folder)), 18, 13, Vec2{x, y + px(10)}, w, t.ink_muted);
        int carts = (int)m_games.size();
        String line = carts == 0 ? tr(Str::RomsFoundNone) : carts == 1 ? tr(Str::RomsFoundOne) : fill(tr(Str::RomsFoundMany), Format(carts));
        if (const int nr = not_recognised_count(); nr > 0) line += U" · " + fill(tr(Str::RomsNotRecognised), Format(nr));
        if (m_rv.missing) line = fill(tr(Str::RomsMissingLine), u8(m_rv.folder));
        text_fit(line, 24, 16, Vec2{x, y + px(48)}, w, m_rv.missing ? t.warning_text : t.ink);
    } else {
        text_box(tr(Str::RomsStepLater), 18, RectF{x, y, w, px(30)}, t.ink_muted);
    }
    const String primary = chosen ? tr(Str::OnboardNext) : tr(Str::RomsChoose);
    const double pw = pill_width(primary, 24, 40);
    const RectF pr{primary_slot.x + primary_slot.w - pw, primary_slot.y, pw, primary_slot.h};
    m_step_primary_x = pr.x;
    const double sy = y + px(96);
    if (chosen && !m_rv.scanning) {
        const String again = tr(Str::RomsChooseAnother);
        buttons.push_back({RectF{x, sy, pill_width(again, 20, 26), px(52)}, again, ButtonKind::Secondary, true, kChoose, 20});
    } else if (!chosen && !m_rv.scanning) {
        const String later = tr(Str::RtNotNow);
        buttons.push_back({RectF{x, sy, pill_width(later, 20, 26), px(52)}, later, ButtonKind::Secondary, true, kNotNow, 20});
    }
    buttons.push_back({pr, primary, ButtonKind::Primary, true, kPrimary, 24});
    if (m_step_focus == 0) m_step_focus = kPrimary;
    switch (run_buttons(buttons, m_step_focus, keys)) {
    case kPrimary:
        if (chosen || m_rv.scanning) *leave = true; // a running scan goes on; its carts arrive on the shelf
        else pick_roms_folder();
        g_ui.play(Sfx::Tick);
        break;
    case kChoose: pick_roms_folder(); break;
    case kNotNow: *leave = true; break;
    default: break;
    }
}

void HostApp::start_arrival() {
    if (!g_ui.animations || m_games.empty()) return;
    const size_t n = m_games.size();
    const double stagger = n > 1 ? std::min(kDropStagger, (kArrivalMax - kDropTime) / (double)(n - 1)) : 0.0;
    for (size_t i = 0; i < n; i++) m_drop_at[m_games[i].game.id] = g_ui.clock + i * stagger;
    PV_LOG("shelf: %zu cartridge(s) drop in, %.0f ms in all", n, ((n - 1) * stagger + kDropTime) * 1000);
}

double HostApp::cart_drop(int game, bool* landed) {
    const auto it = m_drop_at.find(m_games[game].game.id);
    if (it == m_drop_at.end()) return 1.0;
    if (!g_ui.animations) {
        m_drop_at.erase(it);
        return 1.0;
    }
    const double k = (g_ui.clock - it->second) / kDropTime;
    if (k <= 0) return 0.0;
    if (k < 1) return k;
    m_drop_at.erase(it);
    *landed = true;
    return 1.0;
}

app::PlayRoute HostApp::route(int game) const {
    if (game < 0 || game >= (int)m_games.size()) return app::PlayRoute::None;
    const app::InstalledGame& g = m_games[game];
    return app::play_route(g.game.platform, g.game.core, app::has_session_layout(g.game.id), !g.source.file.empty());
}

String HostApp::cart_block_reason(int game) const {
    if (game < 0 || game >= (int)m_games.size()) return U"";
    if (m_games[game].folder_missing) return tr(Str::PlayFolderMissing);
    if (route(game) == app::PlayRoute::None) {
        const app::CatalogGame& g = m_games[game].game;
        return tr(g.form == "disc" || g.gamecube() ? Str::PlayNotYetDisc : g.form == "ds" ? Str::PlayNotYetCard : Str::PlayNotYet);
    }
    return play_block_reason();
}

} // namespace pv::ui

