// The Pokédex: a dock on the window edge that grows into a device listing every
// species, with the ones some save in the library owns shown in the colours of
// the player's own game. Not a dialog: games keep running and sounding beneath.
#include <algorithm>

#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"

namespace pv::ui {

namespace dex = app::dex;

namespace {

constexpr double kGrow = 0.20;
// The device and its parts, in design pixels from the device's top-left corner.
constexpr double kDeviceW = 1600, kDeviceH = 910;
constexpr RectF kScreen{32, 124, 1536, 754};
constexpr double kChipY = 146, kChipH = 44;
constexpr RectF kView{56, 208, 1460, 648};
// Tiles
constexpr int kColumns = 14;
constexpr double kTileH = 120, kGap = 10, kRow = kTileH + kGap;
constexpr double kWell = 64; // the picture's background
// Atlas: each picture has a margin of its background colour, so filtering never reaches a neighbour.
constexpr int kAtlasColumns = 16, kAtlasMargin = 2, kAtlasCell = dex::kPictureSize + 2 * kAtlasMargin;

constexpr Str kFilterNames[3] = {Str::DexFilterAll, Str::DexFilterOwned, Str::DexFilterMissing};
constexpr double kChipPad = 26;

String fill_first(const String& pattern, const String& arg) {
    const size_t at = pattern.indexOf(U"{}");
    if (at == String::npos) return pattern;
    return pattern.substr(0, at) + arg + pattern.substr(at + 2);
}

void game_dot(const Vec2& c, double r, int slot) {
    Circle{c, r + px(1)}.draw(with_alpha(ball::outline, 0.4));
    Circle{c, r}.draw(game_color(dex::kGameIds[slot]));
}

} // namespace

// ---------------------------------------------------------------------------
// data
// ---------------------------------------------------------------------------

void HostApp::load_dex_pictures() {
    const dex::PictureSet set = dex::load_pictures(m_games);
    for (const std::string& p : set.problems) PV_LOG("Pokedex: no pictures from %s", p.c_str());
    if (set.pictures.empty()) return;
    PV_LOG("Pokedex: %zu pictures from %s", set.pictures.size(), set.game_id.c_str());
    const int rows = ((int)set.pictures.size() + kAtlasColumns - 1) / kAtlasColumns;
    Image atlas{Size{kAtlasColumns * kAtlasCell, rows * kAtlasCell}, Color{0, 0}};
    for (size_t i = 0; i < set.pictures.size(); i++) {
        const dex::Picture& p = set.pictures[i];
        const Color back{p.background[0], p.background[1], p.background[2]};
        const Point cell{(int32)i % kAtlasColumns * kAtlasCell, (int32)i / kAtlasColumns * kAtlasCell};
        for (int y = 0; y < kAtlasCell; y++)
            for (int x = 0; x < kAtlasCell; x++) atlas[cell.y + y][cell.x + x] = Color{back, 0};
        for (int y = 0; y < dex::kPictureSize; y++)
            for (int x = 0; x < dex::kPictureSize; x++) {
                const uint8* c = &p.rgba[((size_t)y * dex::kPictureSize + x) * 4];
                atlas[cell.y + kAtlasMargin + y][cell.x + kAtlasMargin + x] = Color{c[0], c[1], c[2], c[3]};
            }
        m_dex_backgrounds.push_back(ColorF{back});
    }
    m_dex_atlas = Texture{atlas};
}

void HostApp::refresh_dex() {
    const uint64 rev = m_library->revision();
    if (rev == m_dex_rev) return;
    m_dex_rev = rev; // taken before reading: a save committed meanwhile is read next frame
    m_dex_size = dex::dex_size(m_games);
    m_dex_owners = dex::collect_owners(*m_library, [this](const std::string& id) { return summary(id); });
    m_dex_owned = dex::owned_count(m_dex_owners, m_dex_size);
    m_dex_list = dex::list_species(m_dex_owners, m_dex_size, m_dex_filter);
}

// ---------------------------------------------------------------------------
// opening, closing, keyboard
// ---------------------------------------------------------------------------

void HostApp::open_dex() {
    if (m_dex_open) return;
    m_dex_open = true;
    m_dex_open_frame = Scene::FrameCount();
    m_dex_focus = (DexFocus)m_dex_filter;
    // Nothing beneath stays half open.
    close_handheld_menu();
    m_cable_menu = 0;
    m_cart_menu = -1;
    m_edit = Edit::None;
    m_capture_row = -1;
    if (m_drag_game_vol || m_drag_ui_vol) {
        m_drag_game_vol = m_drag_ui_vol = false;
        save_config();
    }
    g_ui.play(Sfx::Seat);
}

void HostApp::close_dex() {
    if (!m_dex_open) return;
    m_dex_open = false;
    // The key that closed it must not also act on the page or reach the game.
    m_keys_used_frame = Scene::FrameCount();
    m_dex_swallow.clear();
    for (int code = 0x08; code <= 0xFE; code++)
        if (Input{InputDeviceType::Keyboard, (uint8)code}.pressed()) m_dex_swallow.push_back(code);
    g_ui.play(Sfx::Seat);
}

void HostApp::set_dex_filter(dex::Filter f) {
    if (m_dex_filter == f) return;
    m_dex_filter = f;
    m_dex_scroll = 0;
    m_dex_list = dex::list_species(m_dex_owners, m_dex_size, f);
    g_ui.play(Sfx::Tick);
}

double HostApp::dex_max_scroll() const {
    const int rows = ((int)m_dex_list.size() + kColumns - 1) / kColumns;
    return std::max(0.0, rows * kRow - kGap - kView.h);
}

// Minimise sits above the filters, the list below them.
void HostApp::handle_dex_keys() {
    const DexFocus before = m_dex_focus;
    const bool enter = KeyEnter.down() || KeySpace.down();
    switch (m_dex_focus) {
    case DexFocus::All:
    case DexFocus::Owned:
    case DexFocus::Missing:
        if (enter) set_dex_filter((dex::Filter)m_dex_focus);
        if (KeyLeft.down() && m_dex_focus != DexFocus::All) m_dex_focus = (DexFocus)((int)m_dex_focus - 1);
        else if (KeyRight.down()) m_dex_focus = (DexFocus)((int)m_dex_focus + 1); // after Missing: Minimise
        else if (KeyUp.down()) m_dex_focus = DexFocus::Minimise;
        else if (KeyDown.down()) m_dex_focus = DexFocus::List;
        break;
    case DexFocus::Minimise:
        if (enter) return close_dex();
        if (KeyLeft.down()) m_dex_focus = DexFocus::Missing;
        else if (KeyDown.down()) m_dex_focus = (DexFocus)m_dex_filter;
        break;
    case DexFocus::List: {
        if (KeyUp.down() && m_dex_scroll <= 0) {
            m_dex_focus = (DexFocus)m_dex_filter;
            break;
        }
        // One row per press; holding the key keeps going.
        auto move = [](const Input& key) {
            if (key.down()) return kRow;
            return key.pressedDuration() > 0.35s ? kRow * 8 * Scene::DeltaTime() : 0.0;
        };
        m_dex_scroll += move(KeyDown) - move(KeyUp);
        break;
    }
    }
    if (KeyPageDown.down()) m_dex_scroll += kRow * 4;
    if (KeyPageUp.down()) m_dex_scroll -= kRow * 4;
    if (KeyHome.down()) m_dex_scroll = 0;
    if (KeyEnd.down()) m_dex_scroll = dex_max_scroll();
    m_dex_scroll = std::clamp(m_dex_scroll, 0.0, dex_max_scroll());
    if (m_dex_focus != before) g_ui.play(Sfx::Tick);
}

// ---------------------------------------------------------------------------
// drawing
// ---------------------------------------------------------------------------

void HostApp::draw_dock() {
    m_dex_k = g_ui.animations ? std::clamp(m_dex_k + (m_dex_open ? 1 : -1) * Scene::DeltaTime() / kGrow, 0.0, 1.0)
                              : (m_dex_open ? 1.0 : 0.0);
    if (m_dex_k > 0) return; // the dock has become the device
    pokedex_dock(m_dex_owned, m_dex_size, m_zone == Zone::Tabs && m_tab_focus == 3 && page_has_keys());
}

void HostApp::draw_dex() {
    if (m_dex_k <= 0) return;
    const Theme& t = T();
    const double W = Scene::Width(), H = Scene::Height();
    const double grown = ease_out(m_dex_k);
    const bool at_rest = m_dex_k >= 1;
    RectF{0, 0, W, H}.draw(with_alpha(t.scrim, grown));

    // At its smallest the device has the dock's height and left edge; it grows and slides from there.
    const RectF device{std::round((W - px(kDeviceW)) / 2), std::round((H - px(kDeviceH)) / 2), px(kDeviceW), px(kDeviceH)};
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

    // Only the device at rest takes the mouse; while it moves, its parts are elsewhere.
    const bool modal = g_ui.mouse_consumed;
    const bool live = m_dex_open && at_rest && !modal;
    g_ui.mouse_consumed = !live;
    const bool keys = m_dex_open && m_modal == Modal::None;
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

    // "Owned 87 / 151", with the number itself larger
    const String& pattern = tr(Str::DexOwned);
    const size_t split = std::min(pattern.indexOf(U"{}"), pattern.size());
    const RectF lead = text_left_center(pattern.substr(0, split), 26, at(480, 80), ball::white);
    const RectF count = text_left_center(Format(m_dex_owned), 36, Vec2{lead.x + lead.w, lead.center().y}, ball::white);
    if (split < pattern.size())
        text_left_center(fill_first(pattern.substr(split + 2), Format(m_dex_size)), 26,
                         Vec2{count.x + count.w, lead.center().y}, ball::white);

    const String& minimise = tr(Str::DexMinimise);
    const double mw = pill_width(minimise, 24, 30);
    bool close = pill_button(RectF{device.x + device.w - px(40) - mw, device.y + px(32), mw, px(60)}, minimise,
                             ButtonKind::Secondary, focused(DexFocus::Minimise));

    // Screen: filters and legend
    part(kScreen).rounded(px(28)).draw(t.surface);
    double x = device.x + px(kView.x);
    for (int i = 0; i < 3; i++) {
        const String& label = tr(kFilterNames[i]);
        const RectF r{x, device.y + px(kChipY), pill_width(label, 20, kChipPad), px(kChipH)};
        if (chip(r, label, (int)m_dex_filter == i, focused((DexFocus)i))) {
            m_dex_focus = (DexFocus)i;
            set_dex_filter((dex::Filter)i);
        }
        x += r.w + px(12);
    }
    const double legend_y = device.y + px(kChipY + kChipH / 2);
    x = device.x + px(kView.x + kView.w);
    for (int i = (int)dex::kGameIds.size() - 1; i >= 0; i--) {
        const RectF name = text_right_center(tr((Str)((int)Str::DexGameRed + i)), 17, Vec2{x, legend_y}, t.ink_muted);
        game_dot(Vec2{name.x - px(8 + 7), legend_y}, px(7), i);
        x = name.x - px(8 + 14 + 16);
    }
    text_right_center(tr(Str::DexLegend), 17, Vec2{x - px(6), legend_y}, t.ink_muted);

    // List
    const RectF view = part(kView);
    if (live && view.mouseOver() && Mouse::Wheel() != 0) m_dex_scroll += Mouse::Wheel() * kRow;
    const double max_scroll = dex_max_scroll();
    m_dex_scroll = std::clamp(m_dex_scroll, 0.0, max_scroll); // the list also shrinks when saves change
    draw_dex_tiles(view, on_screen(view).stretched(1).asRect(), at_rest);
    if (m_dex_list.empty())
        text_center(tr(m_dex_filter == dex::Filter::Owned ? Str::DexNoneOwned : Str::DexNoneMissing), 24, view.center(),
                    t.ink_muted);
    if (max_scroll > 0) {
        if (m_dex_scroll < max_scroll - 1)
            RectF{view.x, view.y + view.h - px(14), view.w, px(14)}.draw(Arg::top = with_alpha(t.surface, 0.0),
                                                                        Arg::bottom = t.surface);
        const RectF bar{view.x + view.w + px(24), view.y, px(10), view.h};
        bar.rounded(bar.w / 2).draw(t.surface_alt);
        const double h = bar.h * kView.h / (kView.h + max_scroll);
        RectF{bar.x, bar.y + (bar.h - h) * (m_dex_scroll / max_scroll), bar.w, h}.rounded(bar.w / 2).draw(with_alpha(t.ink_muted, 0.45));
    }
    if (focused(DexFocus::List)) focus_ring(view.stretched(px(5)).rounded(px(20)));

    if (live && MouseL.down() && !device.mouseOver() && Scene::FrameCount() != m_dex_open_frame) close = true;
    g_ui.mouse_consumed = modal;
    if (close) close_dex();
}

// Drawn in passes (shapes, pictures, text) so that the tiles need few draw calls.
void HostApp::draw_dex_tiles(const RectF& view, const Rect& clip, bool at_rest) {
    const Theme& t = T();
    struct Tile {
        int number;
        RectF r;
        uint8 owners;
    };
    const double w = (view.w - px(kGap) * (kColumns - 1)) / kColumns;
    Array<Tile> tiles;
    for (int i = 0; i < (int)m_dex_list.size(); i++) {
        const double y = i / kColumns * kRow - m_dex_scroll;
        if (y + kTileH <= 0 || y >= kView.h) continue;
        const int n = m_dex_list[i];
        tiles << Tile{n, RectF{view.x + i % kColumns * (w + px(kGap)), view.y + std::round(px(y)), w, px(kTileH)},
                      m_dex_owners[n - 1]};
    }
    auto has_picture = [&](int n) { return n <= (int)m_dex_backgrounds.size(); };
    auto well = [&](const Tile& tile) {
        const double size = std::round(px(kWell));
        return RectF{std::round(tile.r.center().x - size / 2), std::round(tile.r.y + px(4)), size, size};
    };

    const Rect old_clip = Graphics2D::GetScissorRect();
    const ScopedRenderStates2D clipped{RasterizerState::SolidCullNoneScissor};
    Graphics2D::SetScissorRect(clip);

    for (const Tile& tile : tiles) {
        const RoundRect box = tile.r.rounded(px(18));
        if (!tile.owners) {
            box.drawFrame(px(2), 0, with_alpha(t.ink_muted, 0.28));
            continue;
        }
        box.draw(t.surface_alt);
        const RectF wr = well(tile);
        if (has_picture(tile.number)) wr.rounded(px(10)).draw(m_dex_backgrounds[tile.number - 1]);
        else if (t.dark) ultra_ball_icon(wr.center(), px(22));
        else ball_icon(wr.center(), px(22), t.accent);

        int dots = 0;
        for (int s = 0; s < (int)dex::kGameIds.size(); s++) dots += (tile.owners >> s) & 1;
        const double step = px(dots > 5 ? 14 : 16);
        double dx = tile.r.center().x - step * (dots - 1) / 2;
        for (int s = 0; s < (int)dex::kGameIds.size(); s++) {
            if (!((tile.owners >> s) & 1)) continue;
            game_dot(Vec2{dx, tile.r.y + px(109)}, px(5.5), s);
            dx += step;
        }
    }

    if (m_dex_atlas) {
        // Whole-number sizes keep the pixels sharp; only a window too small for 1x shrinks them.
        const double room = std::round(px(kWell)) - 2;
        const double scale = room >= dex::kPictureSize ? std::floor(room / dex::kPictureSize) : room / dex::kPictureSize;
        const bool sharp = scale >= 1 && at_rest;
        const ScopedRenderStates2D sampling{sharp ? SamplerState::ClampNearest : SamplerState::ClampLinear};
        for (const Tile& tile : tiles) {
            if (!tile.owners || !has_picture(tile.number)) continue;
            const int i = tile.number - 1;
            const RectF wr = well(tile);
            const double size = dex::kPictureSize * scale;
            const Vec2 pos{wr.x + std::floor((wr.w - size) / 2), wr.y + std::floor((wr.h - size) / 2)};
            m_dex_atlas(i % kAtlasColumns * kAtlasCell + kAtlasMargin, i / kAtlasColumns * kAtlasCell + kAtlasMargin,
                        dex::kPictureSize, dex::kPictureSize)
                .resized(size, size)
                .draw(pos);
        }
    }

    for (const Tile& tile : tiles) {
        const String number = fill_first(tr(Str::DexNumber), U"{:03d}"_fmt(tile.number));
        if (!tile.owners) {
            text_center(number, 17, tile.r.center(), t.ink_muted);
            continue;
        }
        text_center(number, 17, Vec2{tile.r.center().x, tile.r.y + px(79)}, t.ink);
        const String name = Unicode::FromUTF8(dex::species_name(tile.number));
        const double room = w - px(8), nw = std::min(room, text_width(name, 13));
        text_fit(name, 13, 12, Vec2{tile.r.center().x - nw / 2, tile.r.y + px(95.5)}, room, t.ink_muted);
    }
    Graphics2D::SetScissorRect(old_clip);
}

} // namespace pv::ui
