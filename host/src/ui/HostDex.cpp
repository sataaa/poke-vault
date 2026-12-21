// The Pokédex: a dock on the window edge that grows into a device listing every
// species of the National Pokédex, as far as the player's games go, with the ones some
// save in the library owns marked. Jump chips go to each generation's start; a species
// opens its card with the saves that own it. Not a dialog: games keep running and
// sounding beneath.
#include <algorithm>
#include <cmath>
#include <limits>

#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"
#include "TipKeys.hpp"

namespace pv::ui {

namespace dex = app::dex;

namespace {

constexpr double kGrow = 0.20;
constexpr double kLiveReadEvery = 2.0; // seconds between live reads while the overlay is open
constexpr double kPop = 0.32;          // a new catch's tile pop
constexpr double kCardOpen = 0.16;     // the species card's fade and swell
// The device and its parts, in design pixels from the device's top-left corner. The device grows
// with the page beyond its smallest size; the grid's columns follow its width.
constexpr double kDeviceW = 1600, kDeviceH = 910, kDeviceMaxW = 2400, kDeviceMaxH = 1300;
constexpr double kPageMarginW = 320, kPageMarginH = 170;
constexpr double kScreenX = 32, kScreenY = 124, kScreenRight = 32, kScreenBottom = 32;
constexpr double kChipY = 146, kChipH = 44;
constexpr double kViewX = 56, kViewY = 208, kViewRight = 84, kViewBottom = 54;
// Tiles
constexpr double kMinTile = 96, kTileH = 120, kGap = 10, kRow = kTileH + kGap;
// Room above the first row and below the last, so the focus ring is never cut; and how far a focused or
// jumped-to row keeps from an edge while the list scrolls on (the edge fades' width).
constexpr double kPad = 6, kFadeRoom = 48;
constexpr int kFewestColumns = 10, kMostColumns = 16;
constexpr double kWell = 68; // the picture's background
// Atlas: each picture has a margin of its background colour, so filtering never reaches a neighbour.
constexpr int kAtlasColumns = 16, kAtlasMargin = 2;
// The species card, centred on the screen.
constexpr double kCardW = 860, kCardH = 560, kCardRows = 5;

constexpr Str kFilterNames[3] = {Str::DexFilterAll, Str::DexFilterOwned, Str::DexFilterMissing};
constexpr double kChipPad = 26;

String fill_first(const String& pattern, const String& arg) {
    const size_t at = pattern.indexOf(U"{}");
    if (at == String::npos) return pattern;
    return pattern.substr(0, at) + arg + pattern.substr(at + 2);
}

String u8(const std::string& s) { return Unicode::FromUTF8(s); }

String number_label(int n) { return fill_first(tr(Str::DexNumber), U"{:03d}"_fmt(n)); }

Str region_name(const dex::Generation& g) { return (Str)((int)Str::DexKanto + g.number - 1); }

// Where a species' picture would come from (shown when the games read give none).
Str picture_from(int number) {
    return number > dex::kGen4Size ? Str::DexPictureFromUnova : number > dex::kGen3Size ? Str::DexPictureFromSinnoh : Str::DexPictureFrom;
}

// A ring instead of a mark: caught in a running game since its last save. A little larger than a
// mark, with a hole that stays open at the smallest window; the tile or screen shows through it.
void unsaved_ring(const Vec2& c, double r, const ColorF& color) {
    const double outer = r + px(1.5), width = std::max(1.6, outer * 0.45);
    Circle{c, outer + px(1)}.drawFrame(px(1), 0, with_alpha(ball::outline, 0.4));
    Circle{c, outer}.drawFrame(width, 0, color);
}

// The one owned mark of a tile: a small Poké Ball, or the ring while a catch is not saved yet.
void owned_mark(const Vec2& c, double r, bool unsaved) {
    const Theme& t = T();
    if (unsaved) return unsaved_ring(c, r, t.accent);
    brand_mark(c, r, t.accent);
}

void game_dot(const Vec2& c, double r, const std::string& game_id) {
    Circle{c, r + px(1)}.draw(with_alpha(ball::outline, 0.4));
    Circle{c, r}.draw(game_color(game_id));
}

} // namespace

// ---------------------------------------------------------------------------
// data
// ---------------------------------------------------------------------------

void HostApp::load_dex_pictures() {
    if (!m_dex_parts.pictures) return; // no Pokédex: no ROM is read for its pictures
    if (m_dexv.reading.valid()) {
        m_dexv.read_again = true;
        return;
    }
    m_dexv.read_again = false;
    m_dexv.read_started = Time::GetMillisec();
    // A DS ROM streams through for a second or two: the read runs on a worker with its own copy of the games.
    m_dexv.reading = std::async(std::launch::async, [games = m_games, cancel = m_dexv.cancel_read] {
        return dex::load_pictures(games, cancel.get());
    });
}

void HostApp::take_dex_pictures() {
    if (!m_dexv.reading.valid() || m_dexv.reading.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    dex::PictureSet set = m_dexv.reading.get();
    const int took = (int)(Time::GetMillisec() - m_dexv.read_started);
    for (const std::string& p : set.problems) PV_LOG("Pokedex: no pictures from %s", p.c_str());
    m_dexv.last_read = {set.game_id, {}, {}, set.tried, set.rom_read};
    if (m_dexv.read_again && dex::pictures_stale(m_games, m_dexv.last_read)) load_dex_pictures();
    if (set.pictures.empty()) return;
    PV_LOG("Pokedex: %zu pictures from %s, read in %d ms on a worker (%llu MiB of the ROM unpacked)", set.pictures.size(),
           set.game_id.c_str(), took, (unsigned long long)(set.rom_read >> 20));
    m_dexv.source = set.game_id;
    m_dexv.backgrounds.clear();
    const int size = set.pictures.front().size, cell = size + 2 * kAtlasMargin;
    m_dexv.picture_size = size;
    const int rows = ((int)set.pictures.size() + kAtlasColumns - 1) / kAtlasColumns;
    Image atlas{Size{kAtlasColumns * cell, rows * cell}, Color{0, 0}};
    for (size_t i = 0; i < set.pictures.size(); i++) {
        const dex::Picture& p = set.pictures[i];
        const Color back{p.background[0], p.background[1], p.background[2]};
        const Point at{(int32)i % kAtlasColumns * cell, (int32)i / kAtlasColumns * cell};
        for (int y = 0; y < cell; y++)
            for (int x = 0; x < cell; x++) atlas[at.y + y][at.x + x] = Color{back, 0};
        for (int y = 0; y < std::min(p.size, size); y++)
            for (int x = 0; x < std::min(p.size, size); x++) {
                const uint8* c = &p.rgba[((size_t)y * p.size + x) * 4];
                atlas[at.y + kAtlasMargin + y][at.x + kAtlasMargin + x] = Color{c[0], c[1], c[2], c[3]};
            }
        m_dexv.backgrounds.push_back(ColorF{back});
    }
    m_dexv.atlas = Texture{atlas};
}

void HostApp::draw_species_picture(int n, const RectF& area) const {
    const double box = std::min(area.w, area.h);
    if (n < 1 || n > (int)m_dexv.backgrounds.size() || !m_dexv.atlas) return brand_mark(area.center(), box * 0.3, T().accent);
    const int size = m_dexv.picture_size, cell = size + 2 * kAtlasMargin;
    // Whole pixels when it fits at one or more to one, else smaller.
    const double drawn = box >= size ? size * std::floor(box / size) : box;
    const ScopedRenderStates2D sampling{box >= size ? SamplerState::ClampNearest : SamplerState::ClampLinear};
    m_dexv.atlas((n - 1) % kAtlasColumns * cell + kAtlasMargin, (n - 1) / kAtlasColumns * cell + kAtlasMargin, size, size)
        .resized(drawn, drawn)
        .draw(Vec2{std::floor(area.center().x - drawn / 2), std::floor(area.center().y - drawn / 2)});
}

// The running games' owned flags: asked for when the overlay opens and every few seconds while it
// is open, never while it is minimised. Each game's worker reads them beside its heartbeat.
void HostApp::read_live_dex() {
    if (!m_dex_parts.live_reads) return; // no Pokédex: no running game's memory is read
    if (m_dex_open && g_ui.clock >= m_dexv.read_next) {
        m_dexv.read_next = g_ui.clock + kLiveReadEvery;
        int asked = 0;
        for (auto& hp : m_hh) {
            Handheld& h = *hp;
            if (!h.session || h.session->phase() != app::SessionPhase::Running) continue;
            const dex::MemorySpan span = dex::live_span(h.session->game_id());
            if (!span.length) continue;
            h.session->request_read(span.address, span.length);
            asked++;
        }
        m_dexv.reads++;
        if (m_opts.mute && m_opts.data_dir && asked)
            PV_LOG("Pokedex live read %d: %d running game(s) asked", m_dexv.reads, asked);
    }
    for (auto& hp : m_hh) {
        Handheld& h = *hp;
        if (!h.session) continue;
        const std::string instance = h.session->instance_id();
        if (h.session->read_sequence() == m_dex_data.read_taken(instance)) continue;
        const app::Session::MemoryRead r = h.session->last_read();
        const std::string said = m_dex_data.take_read(instance, h.session->game_id(), r.sequence, r.bytes);
        if (!said.empty()) PV_LOG("Pokedex live: %s %s", instance.c_str(), said.c_str());
    }
}

void HostApp::refresh_dex() {
    if (!m_dex_parts.save_reads) return; // no Pokédex: no save is read for it
    take_dex_pictures();
    read_live_dex();
    std::vector<dex::Tracker::Running> running;
    for (const auto& hp : m_hh)
        if (hp->session)
            running.push_back({hp->session->instance_id(), hp->session->game_id(), hp->session->save_id(), hp->session->finished()});
    std::string said;
    const bool checks = m_opts.mute && m_opts.data_dir;
    if (m_dex_data.refresh(*m_library, [this](const std::string& id) { return summary(id); }, dex::dex_size(m_games), running,
                           checks ? &said : nullptr)) {
        if (!said.empty()) PV_LOG("%s", said.c_str());
        m_dexv.sections = dex::sections(m_dex_data.list(), m_dex_data.size());
        m_dexv.cursor = std::clamp(m_dexv.cursor, 0, std::max(0, (int)m_dex_data.list().size() - 1));
        m_dexv.section_focus = std::clamp(m_dexv.section_focus, 0, std::max(0, (int)m_dexv.sections.size() - 1));
    }
    // Each unsaved catch pops once, the first time the open overlay has it.
    for (int n : m_dex_data.pops(m_dex_open)) pop_dex_tile(n);
}

void HostApp::pop_dex_tile(int number) {
    if (!g_ui.animations || number < 1 || number > m_dex_data.size()) return;
    m_dexv.pop[number] = std::numeric_limits<double>::infinity(); // starts when the device is at rest
}

String HostApp::dex_game_name(const std::string& game_id) const {
    for (const auto& g : m_catalog)
        if (g.id == game_id) return u8(g.short_name.empty() ? app::cart_label(g.title).name : g.short_name);
    return u8(game_id);
}

void HostApp::dex_layout() {
    const double u = std::max(g_ui.u, 1e-6);
    const double w = std::clamp(page_w() / u - kPageMarginW, kDeviceW, kDeviceMaxW);
    const double h = std::clamp(page_h() / u - kPageMarginH, kDeviceH, kDeviceMaxH);
    const int before = m_dexv.columns;
    m_dexv.device_w = std::round(w);
    m_dexv.device_h = std::round(h);
    m_dexv.view_w = m_dexv.device_w - kViewX - kViewRight;
    m_dexv.view_h = m_dexv.device_h - kViewY - kViewBottom;
    m_dexv.columns = dex::grid_columns(m_dexv.view_w, kMinTile, kGap, kFewestColumns, kMostColumns);
    if (m_dexv.columns != before && m_opts.mute && m_opts.data_dir)
        PV_LOG("Pokedex: %d columns for a grid %.0f wide", m_dexv.columns, m_dexv.view_w);
}

// ---------------------------------------------------------------------------
// opening, closing, keyboard
// ---------------------------------------------------------------------------

void HostApp::open_dex() {
    if (m_dex_open || !m_dex_parts.dock) return;
    close_badge_case("the Pokédex opened");
    m_dex_open = true;
    m_dex_open_frame = Scene::FrameCount();
    m_dex_focus = (DexFocus)m_dex_data.filter();
    m_dexv.card = 0;
    m_dexv.card_k = 0;
    m_dexv.read_next = 0; // read the running games now
    // Nothing beneath stays half open.
    close_handheld_menu();
    m_cable_menu = 0;
    m_cart_menu = -1;
    m_edit = Edit::None;
    m_capture_row = -1;
    close_volume();
    if (m_drag_app_volume) {
        m_drag_app_volume = false;
        save_config();
    }
    g_ui.play(Sfx::Seat);
}

void HostApp::close_dex() {
    if (!m_dex_open) return;
    m_dex_open = false;
    m_dexv.card = 0;
    // The key that closed it must not also act on the page. A game only reads keys while its own
    // window is in front, and the overlay closes in the app's window; Esc and F1-F4 never reach a
    // game anyway (the keyboard hook keeps them).
    m_keys_used_frame = Scene::FrameCount();
    g_ui.play(Sfx::Seat);
}

void HostApp::set_dex_filter(dex::Filter f) {
    if (m_dex_data.filter() == f) return;
    m_dex_data.set_filter(f);
    m_dexv.sections = dex::sections(m_dex_data.list(), m_dex_data.size());
    m_dexv.cursor = 0;
    m_dex_sc.s.jump(0);
    g_ui.play(Sfx::Tick);
}

double HostApp::dex_max_scroll() const {
    const int cols = std::max(1, m_dexv.columns);
    const int rows = ((int)m_dex_data.list().size() + cols - 1) / cols;
    return std::max(0.0, rows * kRow - kGap + 2 * kPad - m_dexv.view_h);
}

void HostApp::move_dex_cursor(int place, bool ease) {
    const int count = (int)m_dex_data.list().size();
    if (count == 0) return;
    m_dexv.cursor = std::clamp(place, 0, count - 1);
    // The focused tile's row in view: scrolled only as far as it needs.
    const double top = kPad + m_dexv.cursor / std::max(1, m_dexv.columns) * kRow;
    const double max = dex_max_scroll();
    m_dex_sc.s.set_max(max);
    const double now = m_dex_sc.s.settled();
    double to = now;
    if (top - kFadeRoom < now) to = top - kFadeRoom;
    else if (top + kTileH + kFadeRoom > now + m_dexv.view_h) to = top + kTileH + kFadeRoom - m_dexv.view_h;
    to = std::clamp(to, 0.0, max);
    if (to != now) m_dex_sc.s.scroll_to(to, ease && g_ui.animations);
}

void HostApp::jump_dex_section(int section, const char* how) {
    if (section < 0 || section >= (int)m_dexv.sections.size() || m_dexv.sections[section].place < 0) return;
    const dex::Section& s = m_dexv.sections[section];
    m_dexv.cursor = s.place;
    m_dexv.lit = section;
    // The generation's first row just below the top edge's fade.
    const double max = dex_max_scroll();
    m_dex_sc.s.set_max(max);
    m_dex_sc.s.scroll_to(std::clamp(kPad + s.place / std::max(1, m_dexv.columns) * kRow - kFadeRoom, 0.0, max), g_ui.animations);
    m_dex_focus = DexFocus::List;
    const int first = m_dex_data.list()[s.place];
    PV_LOG("Pokedex: jumped to %s (No.%03d %s) by %s", s.generation->region, first, dex::species_name(first), how);
    g_ui.play(Sfx::Tick);
}

void HostApp::open_dex_card(int number, const char* how) {
    if (number < 1 || number > m_dex_data.size()) return;
    m_dexv.card = number;
    m_dexv.card_k = g_ui.animations ? 0.0 : 1.0;
    const auto saves = dex::saves_owning(number, m_dex_data.saved(), m_dex_data.live());
    PV_LOG("Pokedex: card No.%03d %s by %s, in %zu save(s)%s", number, dex::species_name(number), how, saves.size(),
           number <= (int)m_dexv.backgrounds.size() ? ", with its picture" : "");
    g_ui.play(Sfx::Tick);
}

void HostApp::close_dex_card(const char* how) {
    if (!m_dexv.card) return;
    PV_LOG("Pokedex: card No.%03d closed by %s", m_dexv.card, how);
    m_dexv.card = 0;
    m_keys_used_frame = Scene::FrameCount();
    g_ui.play(Sfx::Tick);
}

// The filters and the generation chips share a row; Minimise sits above it, the list below.
void HostApp::handle_dex_keys() {
    const DexFocus before = m_dex_focus;
    const int before_section = m_dexv.section_focus, before_cursor = m_dexv.cursor;
    const bool enter = nav_enter() || key_space();
    const int sections = (int)m_dexv.sections.size();
    const bool chips = sections > 1;
    const int count = (int)m_dex_data.list().size();
    if (m_dexv.card) {
        // The card: Left/Right the previous and next species listed, Enter closes it (as Esc and B do).
        int step = nav_right() ? 1 : nav_left() ? -1 : 0;
        if (step && count) {
            move_dex_cursor(m_dexv.cursor + step);
            const int n = m_dex_data.list()[m_dexv.cursor];
            if (n != m_dexv.card) open_dex_card(n, step > 0 ? "Right" : "Left");
        }
        if (enter) close_dex_card("Enter");
        return;
    }
    // Tab and Shift+Tab: the generations, as LB and RB (nothing at an end).
    if (key_tab() && chips) {
        const int to = dex::step_section(m_dexv.sections, m_dexv.lit, KeyShift.pressed() ? -1 : 1);
        if (to != m_dexv.lit) jump_dex_section(to, KeyShift.pressed() ? "Shift+Tab" : "Tab");
    }
    switch (m_dex_focus) {
    case DexFocus::All:
    case DexFocus::Owned:
    case DexFocus::Missing:
        if (enter) set_dex_filter((dex::Filter)m_dex_focus);
        if (nav_left() && m_dex_focus != DexFocus::All) m_dex_focus = (DexFocus)((int)m_dex_focus - 1);
        else if (nav_right() && m_dex_focus != DexFocus::Missing) m_dex_focus = (DexFocus)((int)m_dex_focus + 1);
        else if (nav_right()) {
            // The first chip with something listed (the others are greyed).
            const int first = chips ? dex::chip_step(m_dexv.sections, -1, 1) : -1;
            m_dex_focus = first >= 0 ? DexFocus::Section : DexFocus::Minimise;
            if (first >= 0) m_dexv.section_focus = first;
        } else if (nav_up()) m_dex_focus = DexFocus::Minimise;
        else if (nav_down() && count) m_dex_focus = DexFocus::List;
        break;
    case DexFocus::Section:
        if (!chips || m_dexv.sections[m_dexv.section_focus].place < 0) {
            // A filter change left nothing under this chip: the nearest chip with something, or the filters.
            const int before_it = chips ? dex::chip_step(m_dexv.sections, m_dexv.section_focus, -1) : -1;
            const int to = before_it >= 0 || !chips ? before_it : dex::chip_step(m_dexv.sections, m_dexv.section_focus, 1);
            if (to >= 0) m_dexv.section_focus = to;
            else m_dex_focus = DexFocus::Missing;
            break;
        }
        if (enter) jump_dex_section(m_dexv.section_focus, "Enter on its chip");
        else if (nav_left()) {
            const int to = dex::chip_step(m_dexv.sections, m_dexv.section_focus, -1);
            if (to >= 0) m_dexv.section_focus = to;
            else m_dex_focus = DexFocus::Missing;
        } else if (nav_right()) {
            const int to = dex::chip_step(m_dexv.sections, m_dexv.section_focus, 1);
            if (to >= 0) m_dexv.section_focus = to;
            else m_dex_focus = DexFocus::Minimise;
        } else if (nav_up()) m_dex_focus = DexFocus::Minimise;
        else if (nav_down() && count) m_dex_focus = DexFocus::List;
        break;
    case DexFocus::Minimise:
        if (enter) return close_dex();
        if (nav_left()) {
            const int last = chips ? dex::chip_step(m_dexv.sections, sections, -1) : -1;
            m_dex_focus = last >= 0 ? DexFocus::Section : DexFocus::Missing;
            if (last >= 0) m_dexv.section_focus = last;
        } else if (nav_down()) m_dex_focus = (DexFocus)m_dex_data.filter();
        break;
    case DexFocus::List: {
        if (!count) {
            m_dex_focus = (DexFocus)m_dex_data.filter();
            break;
        }
        const int cols = std::max(1, m_dexv.columns);
        if (enter) {
            open_dex_card(m_dex_data.list()[m_dexv.cursor], "Enter");
            break;
        }
        if (nav_up() && m_dexv.cursor < cols) {
            m_dex_focus = (DexFocus)m_dex_data.filter();
            break;
        }
        // One tile per press; holding an arrow keeps going.
        int step = nav_left() ? -1 : nav_right() ? 1 : nav_up() ? -cols : nav_down() ? cols : 0;
        if (step) m_dexv.key_repeat = g_ui.clock + 0.35;
        else if (g_ui.clock >= m_dexv.key_repeat) {
            const int held = KeyLeft.pressed() ? -1 : KeyRight.pressed() ? 1 : KeyUp.pressed() ? -cols : KeyDown.pressed() ? cols : 0;
            if (held && m_dexv.key_repeat > 0) {
                step = held;
                m_dexv.key_repeat = g_ui.clock + 0.06;
            }
        }
        if (!KeyLeft.pressed() && !KeyRight.pressed() && !KeyUp.pressed() && !KeyDown.pressed() && !step) m_dexv.key_repeat = 0;
        if (step == -cols && m_dexv.cursor < cols) step = 0;
        if (step == cols && m_dexv.cursor + cols >= count) step = m_dexv.cursor / cols < (count - 1) / cols ? count - 1 - m_dexv.cursor : 0;
        if (step) move_dex_cursor(m_dexv.cursor + step);
        break;
    }
    }
    // PageUp/PageDown move four rows, Home/End to the ends, eased like the wheel.
    if (count) {
        const int cols = std::max(1, m_dexv.columns);
        int to = -1;
        if (KeyPageDown.down()) to = std::min(count - 1, m_dexv.cursor + cols * 4);
        if (KeyPageUp.down()) to = std::max(0, m_dexv.cursor - cols * 4);
        if (KeyHome.down()) to = 0;
        if (KeyEnd.down()) to = count - 1;
        if (to >= 0) {
            m_dex_focus = DexFocus::List;
            move_dex_cursor(to);
        }
    }
    if (m_dex_focus != before || m_dexv.section_focus != before_section || m_dexv.cursor != before_cursor) g_ui.play(Sfx::Tick);
}

// ---------------------------------------------------------------------------
// drawing
// ---------------------------------------------------------------------------

void HostApp::draw_dock() {
    if (!m_dex_parts.dock) return; // a collection without the Pokédex: no dock
    m_dex_k = g_ui.animations ? std::clamp(m_dex_k + (m_dex_open ? 1 : -1) * g_ui.dt / kGrow, 0.0, 1.0)
                              : (m_dex_open ? 1.0 : 0.0);
    if (m_dex_k > 0) return; // the dock has become the device
    const bool focused = m_zone == Zone::Tabs && m_tab_focus == 3 && page_has_keys();
    pokedex_dock(m_dex_data.owned(), m_dex_data.size(), focused);
    if (focused && g_ui.focus_visible) tooltip_offer(tipkey::kDock, pokedex_dock_rect(), tr(Str::TipDock), true);
}

void HostApp::draw_dex() {
    if (m_dex_k <= 0) return;
    dex_layout();
    const Theme& t = T();
    const double W = page_w(), H = page_h();
    const double grown = ease_out(m_dex_k);
    const bool at_rest = m_dex_k >= 1;
    RectF{0, 0, W, H}.draw(with_alpha(t.scrim, grown));
    const double DW = m_dexv.device_w, DH = m_dexv.device_h;

    // At its smallest the device has the dock's height and left edge; it grows and slides from there.
    const RectF device{std::round((W - px(DW)) / 2), std::round((H - px(DH)) / 2), px(DW), px(DH)};
    const RectF dock = pokedex_dock_rect();
    const double small = dock.h / device.h;
    const double scale = Math::Lerp(small, 1.0, grown);
    const Vec2 from{dock.x + device.w * small / 2, dock.center().y};
    const Vec2 center = from.lerp(device.center(), grown);
    const Vec2 shift = center - device.center();
    const Transformer2D growing{at_rest ? Mat3x2::Identity() : Mat3x2::Scale(scale, device.center()).translated(shift)};
    auto on_screen = [&](const RectF& r) { // scissor rectangles ignore the transform
        return RectF{device.center() + shift + (r.pos - device.center()) * scale, r.size * scale};
    };
    auto part = [&](const RectF& r) { return RectF{device.x + px(r.x), device.y + px(r.y), px(r.w), px(r.h)}; };
    auto at = [&](double x, double y) { return Vec2{device.x + px(x), device.y + px(y)}; };

    // New catches pop once the device is at rest.
    if (at_rest)
        for (int n = 1; n <= dex::kNationalSize; n++)
            if (std::isinf(m_dexv.pop[n])) {
                m_dexv.pop[n] = g_ui.clock;
                if (m_opts.mute && m_opts.data_dir) PV_LOG("Pokedex: unsaved catch No.%03d %s pops", n, dex::species_name(n));
            }
    m_dexv.card_k = !m_dexv.card ? 0.0 : g_ui.animations ? std::min(1.0, m_dexv.card_k + g_ui.dt / kCardOpen) : 1.0;

    // Only the device at rest takes the mouse; while it moves, its parts are elsewhere.
    const bool modal = g_ui.mouse_consumed;
    const bool live = m_dex_open && at_rest && !modal;
    const bool grid_live = live && !m_dexv.card;
    g_ui.mouse_consumed = !grid_live;
    const bool keys = m_dex_open && m_modal == Modal::None && !m_dexv.card;
    auto focused = [&](DexFocus f) { return keys && m_dex_focus == f; };

    // Body, lens and lights
    const RoundRect body = device.rounded(px(40));
    body.drawShadow(Vec2{0, px(30)}, px(80), 0, t.modal_shadow);
    body.draw(t.dex_body);
    const Circle lens{at(74, 60), px(38)};
    Circle{lens.center, px(46)}.draw(ball::white);
    lens.draw(t.dex_lens);
    lens.drawArc(90_deg, 90_deg, px(9), 0, ColorF{0, 0.15});
    Circle{at(60, 45), px(9)}.draw(ColorF{1, 0.45});
    const ColorF lights[3] = {hex6(0xFF8A9C), hex6(0xFFD43B), hex6(0x2FB06E)};
    for (int i = 0; i < 3; i++) {
        const Circle light{at(150 + i * 30, 36), px(10)};
        Circle{light.center, px(13)}.draw(ColorF{0, 0.2});
        light.draw(t.dark ? t.dex_lens : lights[i]); // red stays danger-only in the dark theme
    }
    text_left_center(tr(Str::Dex), 40, at(140, 80), ball::white);

    // "Owned 87 / 386", with the number itself larger
    const String& pattern = tr(Str::DexOwned);
    const size_t split = std::min(pattern.indexOf(U"{}"), pattern.size());
    const RectF lead = text_left_center(pattern.substr(0, split), 26, at(480, 80), ball::white);
    const RectF count = text_left_center(Format(m_dex_data.owned()), 36, Vec2{lead.x + lead.w, lead.center().y}, ball::white);
    RectF total = count;
    if (split < pattern.size())
        total = text_left_center(fill_first(pattern.substr(split + 2), Format(m_dex_data.size())), 26,
                                 Vec2{count.x + count.w, lead.center().y}, ball::white);
    // While a running game has a catch it has not saved: what its ring means.
    if (dex::owned_count(m_dex_data.unsaved(), m_dex_data.size()) > 0) {
        unsaved_ring(Vec2{total.x + total.w + px(40), lead.center().y}, px(6.5), ball::white);
        text_left_center(tr(Str::DexUnsaved), 20, Vec2{total.x + total.w + px(56), lead.center().y}, with_alpha(ball::white, 0.85));
    }

    const String& minimise = tr(Str::DexMinimise);
    const double mw = pill_width(minimise, 24, 30);
    bool close = pill_button(RectF{device.x + device.w - px(40) - mw, device.y + px(32), mw, px(60)}, minimise,
                             ButtonKind::Secondary, focused(DexFocus::Minimise));

    // Screen: the filters on the left, the generations' jump chips on the right. They stay above the
    // grid however far it scrolls; the generation in view is lit.
    part(RectF{kScreenX, kScreenY, DW - kScreenX - kScreenRight, DH - kScreenY - kScreenBottom}).rounded(px(28)).draw(t.surface);
    double x = device.x + px(kViewX);
    for (int i = 0; i < 3; i++) {
        const String& label = tr(kFilterNames[i]);
        const RectF r{x, device.y + px(kChipY), pill_width(label, 20, kChipPad), px(kChipH)};
        if (chip(r, label, (int)m_dex_data.filter() == i, focused((DexFocus)i)) && grid_live) {
            m_dex_focus = (DexFocus)i;
            set_dex_filter((dex::Filter)i);
        }
        x += r.w + px(12);
    }
    const int cols = std::max(1, m_dexv.columns);
    {
        // The generation in view: the one the top row ends in (a generation that starts in that row is
        // lit), or at the end of the list the one its last row ends in.
        const int listed = (int)m_dex_data.list().size();
        const double max = dex_max_scroll();
        const int row = max > 0 && m_dex_sc.offset() >= max - 1 ? (listed - 1) / cols
                                                                 : std::max(0, (int)std::floor((m_dex_sc.offset() - kPad + kTileH / 2) / kRow));
        const int lit = dex::section_at(m_dexv.sections, std::min(listed - 1, row * cols + cols - 1));
        if (lit != m_dexv.lit && m_opts.mute && m_opts.data_dir && lit < (int)m_dexv.sections.size())
            PV_LOG("Pokedex: %s in view", m_dexv.sections[lit].generation->region);
        m_dexv.lit = lit;
    }
    if (m_dexv.sections.size() > 1) {
        double right = device.x + px(kViewX + m_dexv.view_w);
        for (int i = (int)m_dexv.sections.size() - 1; i >= 0; i--) {
            const dex::Section& s = m_dexv.sections[i];
            const int first = s.place >= 0 ? m_dex_data.list()[s.place] : s.generation->first;
            const String label = format_str(tr(Str::DexSectionChip), {tr(region_name(*s.generation)), number_label(first)});
            const RectF r{right - pill_width(label, 20, kChipPad), device.y + px(kChipY), pill_width(label, 20, kChipPad), px(kChipH)};
            const bool on = focused(DexFocus::Section) && m_dexv.section_focus == i;
            if (s.place < 0) {
                // Nothing of it listed (the filter): shown, not reachable.
                r.rounded(r.h / 2).drawFrame(px(2), 0, with_alpha(t.ink_muted, 0.25));
                text_center(label, 20, r.center(), with_alpha(t.ink_muted, 0.5));
            } else if (chip(r, label, i == m_dexv.lit, on) && grid_live) {
                m_dexv.section_focus = i;
                jump_dex_section(i, "a click on its chip");
            }
            if (s.place >= 0 && (on || (grid_live && r.mouseOver())))
                tooltip_offer(tipkey::kDexSection | (uint64)i, on_screen(r),
                              format_str(tr(Str::DexJumpTip), {number_label(first), m_dex_data.owners().owned(first)
                                                                                  ? u8(dex::species_name(first))
                                                                                  : tr(Str::DexUnknownName)}),
                              on);
            right = r.x - px(10);
        }
    }

    // List
    const RectF view = part(RectF{kViewX, kViewY, m_dexv.view_w, m_dexv.view_h});
    // The shared scroller: dragged with inertia, one row per wheel notch eased, a draggable thumb.
    const double max_scroll = dex_max_scroll(); // the list also shrinks when saves change
    m_dex_sc.update(view, max_scroll, Axis::Y, kRow, grid_live);
    draw_dex_tiles(view, on_screen(view).stretched(1).asRect(), at_rest);
    if (m_dex_data.list().empty())
        text_center(tr(m_dex_data.filter() == dex::Filter::Owned ? Str::DexNoneOwned : Str::DexNoneMissing), 24, view.center(),
                    t.ink_muted);
    if (max_scroll > 0) {
        edge_fades(RectF{view.x, view.y, view.w, view.h}, Axis::Y, m_dex_sc.offset(), max_scroll, t.surface);
        scrollbar(RectF{view.x + view.w + px(24), view.y, px(10), view.h}, m_dex_sc, m_dexv.view_h, grid_live);
    }

    if (m_dexv.card) {
        // The grid behind the card stays deaf, but the card's own Close button takes the mouse.
        g_ui.mouse_consumed = !live;
        draw_dex_card(device, live);
    } else if (live && mouse_down() && !device.mouseOver() && Scene::FrameCount() != m_dex_open_frame) close = true;
    g_ui.mouse_consumed = modal;
    if (close) close_dex();

    // What the view shows, for the checks: once each time it changes.
    if (m_opts.mute && m_opts.data_dir && at_rest && m_dex_sc.s.phase() == scroll::Phase::Rest) {
        const auto& list = m_dex_data.list();
        // The rows whose middle is in view.
        const double top = m_dex_sc.offset() - kPad + kTileH / 2;
        const int first = std::max(0, (int)std::floor(top / kRow)) * cols;
        const int last = std::min((int)list.size(), ((int)std::floor((top + m_dexv.view_h - kTileH) / kRow) + 1) * cols) - 1;
        std::string said = "Pokedex view: " + std::to_string(cols) + " columns, " + std::to_string(m_dex_data.size()) +
                           " species, pictures from " + (m_dexv.source.empty() ? "no game" : m_dexv.source);
        if (first <= last && first < (int)list.size())
            said += ", No." + std::to_string(list[first]) + " to No." + std::to_string(list[last]) + " in view";
        if (m_dexv.card) said += ", card No." + std::to_string(m_dexv.card);
        if (said != m_dexv.logged) PV_LOG("%s", said.c_str());
        m_dexv.logged = said;
    }
}

// Drawn in passes (shapes, pictures, text) so that the tiles need few draw calls.
void HostApp::draw_dex_tiles(const RectF& view, const Rect& clip, bool at_rest) {
    const Theme& t = T();
    struct Tile {
        int number, place;
        RectF r;
        bool owned, unsaved;
        double pop; // 0..1 while its pop plays, otherwise -1
    };
    const int cols = std::max(1, m_dexv.columns);
    const double w = (view.w - px(kGap) * (cols - 1)) / cols;
    const auto& list = m_dex_data.list();
    const dex::Owners& owners = m_dex_data.owners();
    const dex::Owners& unsaved = m_dex_data.unsaved();
    const bool live = m_dex_open && at_rest && !m_dexv.card && !g_ui.mouse_consumed && m_modal == Modal::None;
    const bool keys = m_dex_open && m_modal == Modal::None && !m_dexv.card && m_dex_focus == DexFocus::List;
    Array<Tile> tiles;
    for (int i = 0; i < (int)list.size(); i++) {
        const double y = kPad + i / cols * kRow - m_dex_sc.offset();
        if (y + kTileH <= 0 || y >= m_dexv.view_h) continue;
        const int n = list[i];
        const double since = g_ui.clock - m_dexv.pop[n];
        tiles << Tile{n, i, RectF{view.x + i % cols * (w + px(kGap)), view.y + std::round(px(y)), w, px(kTileH)}, owners.owned(n),
                      unsaved.owned(n), m_dexv.pop[n] >= 0 && since >= 0 && since < kPop ? since / kPop : -1.0};
    }
    auto has_picture = [&](int n) { return n <= (int)m_dexv.backgrounds.size(); };
    auto well = [&](const Tile& tile) {
        const double size = std::round(px(kWell));
        return RectF{std::round(tile.r.center().x - size / 2), std::round(tile.r.y + px(4)), size, size};
    };

    const Rect old_clip = Graphics2D::GetScissorRect();
    const ScopedRenderStates2D clipped{RasterizerState::SolidCullNoneScissor};
    Graphics2D::SetScissorRect(clip);

    int open_card = 0;
    for (const Tile& tile : tiles) {
        const RoundRect box = tile.r.rounded(px(18));
        // Every tile opens its card: a press that drags the list does not.
        Feel f;
        if (live && view.mouseOver()) f = feel(tile.r);
        if (f.fired) {
            m_dex_focus = DexFocus::List;
            m_dexv.cursor = tile.place;
            open_card = tile.number;
        }
        const bool focus = keys && tile.place == m_dexv.cursor;
        if (!tile.owned) {
            box.drawFrame(px(2), 0, with_alpha(t.ink_muted, 0.28));
        } else if (tile.pop >= 0) {
            // A small pop: the tile swells and settles, and a ring spreads from it and fades.
            const double k = tile.pop;
            tile.r.stretched(px(4 + 14 * k)).rounded(px(18 + 8 * k)).drawFrame(px(3) * (1 - k), 0, with_alpha(t.accent, 0.8 * (1 - k)));
            tile.r.stretched(px(6) * std::sin(Math::Pi * k)).rounded(px(18)).draw(t.surface_alt);
        } else {
            box.draw(t.surface_alt);
        }
        draw_hover(box, f, tile.owned);
        if (focus && g_ui.focus_visible) focus_ring(tile.r.stretched(px(3)).rounded(px(21)));
        // Hovered or focused: in how many saves (and where its picture would come from).
        if (tile.owned && (focus || f.over)) {
            const size_t n = dex::saves_owning(tile.number, m_dex_data.saved(), m_dex_data.live()).size();
            String tip = n == 1 ? tr(Str::DexInOneSave) : fill_first(tr(Str::DexInSaves), Format(n));
            if (!has_picture(tile.number) && tile.number > dex::kGen2Size && !m_opts.placeholder_games) tip += U". " + tr(picture_from(tile.number));
            tooltip_offer(tipkey::kDexTile | (uint64)tile.number, tile.r, tip, focus);
        }
        if (!tile.owned) continue;
        const RectF wr = well(tile);
        if (has_picture(tile.number)) wr.rounded(px(10)).draw(m_dexv.backgrounds[tile.number - 1]);
        else brand_mark(wr.center(), px(22), t.accent);
        owned_mark(Vec2{tile.r.x + px(13), tile.r.y + px(13)}, px(6.5), tile.unsaved);
    }

    if (m_dexv.atlas) {
        // Whole-number sizes keep the pixels sharp; only a window too small for 1x shrinks them.
        const int size = m_dexv.picture_size, cell = size + 2 * kAtlasMargin;
        const double room = std::round(px(kWell)) - 2;
        const double scale = room >= size ? std::floor(room / size) : room / size;
        const bool sharp = scale >= 1 && at_rest;
        const ScopedRenderStates2D sampling{sharp ? SamplerState::ClampNearest : SamplerState::ClampLinear};
        for (const Tile& tile : tiles) {
            if (!tile.owned || !has_picture(tile.number)) continue;
            const int i = tile.number - 1;
            const RectF wr = well(tile);
            const double drawn = size * scale;
            const Vec2 pos{wr.x + std::floor((wr.w - drawn) / 2), wr.y + std::floor((wr.h - drawn) / 2)};
            m_dexv.atlas(i % kAtlasColumns * cell + kAtlasMargin, i / kAtlasColumns * cell + kAtlasMargin, size, size)
                .resized(drawn, drawn)
                .draw(pos);
        }
    }

    for (const Tile& tile : tiles) {
        const String number = number_label(tile.number);
        if (!tile.owned) {
            text_center(number, 17, tile.r.center(), t.ink_muted);
            continue;
        }
        text_center(number, 17, Vec2{tile.r.center().x, tile.r.y + px(84)}, t.ink);
        const String name = Unicode::FromUTF8(dex::species_name(tile.number));
        const double room = w - px(8), nw = std::min(room, text_width(name, 13));
        text_fit(name, 13, 12, Vec2{tile.r.center().x - nw / 2, tile.r.y + px(103)}, room, t.ink_muted);
    }
    Graphics2D::SetScissorRect(old_clip);
    if (open_card) open_dex_card(open_card, "a click on its tile");
}

// The species card over the grid: its picture, its number and name, its region, and the saves that
// own it (a running game's catch not saved yet with its ring). Esc, B, Enter, Close or a click
// beside it closes it; Left and Right go through the list.
void HostApp::draw_dex_card(const RectF& device, bool live) {
    const Theme& t = T();
    const int n = m_dexv.card;
    const double k = ease_out(m_dexv.card_k);
    const RectF screen{device.x + px(kScreenX), device.y + px(kScreenY), device.w - px(kScreenX + kScreenRight),
                       device.h - px(kScreenY + kScreenBottom)};
    screen.rounded(px(28)).draw(with_alpha(t.scrim, 0.55 * k));
    const double sw = px(kCardW) * (0.96 + 0.04 * k), sh = px(kCardH) * (0.96 + 0.04 * k);
    const RectF card{std::round(screen.center().x - sw / 2), std::round(screen.center().y - sh / 2), sw, sh};
    const bool owned = m_dex_data.owners().owned(n);
    // A species not owned keeps its name hidden, as on its tile.
    const RectF inner = card_with_header(card, number_label(n), owned ? u8(dex::species_name(n)) : tr(Str::DexUnknownName), t.accent);

    // The picture, as large as whole pixels allow, on its background; a ball when there is none.
    const double box = px(220);
    const RectF wr{inner.x + px(40), inner.y + px(36), box, box};
    const bool picture = owned && n <= (int)m_dexv.backgrounds.size() && m_dexv.atlas;
    if (picture) {
        wr.rounded(px(18)).draw(m_dexv.backgrounds[n - 1]);
        const int size = m_dexv.picture_size, cell = size + 2 * kAtlasMargin;
        const double scale = std::max(1.0, std::floor((box - px(8)) / size));
        const double drawn = std::min(size * scale, box);
        const ScopedRenderStates2D sampling{SamplerState::ClampNearest};
        m_dexv.atlas((n - 1) % kAtlasColumns * cell + kAtlasMargin, (n - 1) / kAtlasColumns * cell + kAtlasMargin, size, size)
            .resized(drawn, drawn)
            .draw(Vec2{wr.x + std::floor((box - drawn) / 2), wr.y + std::floor((box - drawn) / 2)});
    } else {
        wr.rounded(px(18)).drawFrame(px(2), 0, with_alpha(t.ink_muted, 0.3));
        brand_mark(wr.center(), px(44), owned ? t.accent : with_alpha(t.ink_muted, 0.5));
    }
    if (const dex::Generation* g = dex::generation_at(n))
        text_center(tr(region_name(*g)), 20, Vec2{wr.center().x, wr.y + box + px(30)}, t.ink_muted);
    if (owned && !picture && n > dex::kGen2Size && !m_opts.placeholder_games) // a check's pictures read no ROM on purpose
        text_box(tr(picture_from(n)), 15, RectF{wr.x - px(10), wr.y + box + px(52), box + px(20), px(80)}, t.ink_muted);

    // The saves that own it.
    const double lx = wr.x + box + px(48), lw = inner.x + inner.w - px(40) - lx;
    text_left_center(tr(Str::DexCardSaves), 22, Vec2{lx, inner.y + px(52)}, t.ink);
    const auto saves = dex::saves_owning(n, m_dex_data.saved(), m_dex_data.live());
    if (saves.empty()) text_box(tr(Str::DexCardNone), 20, RectF{lx, inner.y + px(80), lw, px(60)}, t.ink_muted);
    double y = inner.y + px(104);
    for (size_t i = 0; i < saves.size() && i < (size_t)kCardRows; i++) {
        const dex::SaveOwning& s = saves[i];
        const RectF row{lx, y - px(26), lw, px(52)};
        row.rounded(px(14)).draw(t.surface_alt);
        if (s.unsaved) unsaved_ring(Vec2{lx + px(22), y}, px(6.5), game_color(s.game_id));
        else game_dot(Vec2{lx + px(22), y}, px(7), s.game_id);
        const app::SaveSummary sum = summary(s.save_id);
        // A DS save whose trainer could not be read is named by its game alone.
        String line = sum.ds_dex && !sum.valid ? dex_game_name(s.game_id) : dex_game_name(s.game_id) + U" · " + save_name(sum);
        if (sum.valid) line += U" · " + save_meta(sum, false);
        if (s.unsaved) line += U" · " + tr(Str::DexUnsaved);
        text_fit(line, 19, 14, Vec2{lx + px(42), y}, lw - px(54), t.ink);
        y += px(62);
    }
    if (saves.size() > (size_t)kCardRows)
        text_left_center(fill_first(tr(Str::DexCardMore), Format(saves.size() - (size_t)kCardRows)), 18, Vec2{lx + px(8), y - px(10)},
                         t.ink_muted);

    const String& label = tr(Str::Close);
    const double cw = pill_width(label, 22, 30);
    const char* how = nullptr;
    if (pill_button(RectF{card.x + card.w - px(32) - cw, card.y + card.h - px(32) - px(56), cw, px(56)}, label,
                    ButtonKind::Secondary, false))
        how = "its Close button";
    else if (live && mouse_down() && !card.mouseOver() && device.mouseOver()) how = "a click beside it";
    if (how) close_dex_card(how);
}

} // namespace pv::ui
