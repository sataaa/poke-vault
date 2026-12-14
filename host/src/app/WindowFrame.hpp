// The app's own window frame: the title strip it draws at the top of its window, the three
// buttons in it, and what each point of the window is for the system (move, resize, a button).
// Pure rules, in physical pixels of the window's inside; the Win32 side lives in platform/.
#pragma once

#include <cstdint>

namespace pv::app::frame {

// At 100 % display scale (96 dpi); everything scales with the window's dpi.
constexpr int kStripHeight = 32;  // the title strip
constexpr int kButtonWidth = 46;  // each of minimise, maximise and close
constexpr int kTopResize = 5;     // the band along the top edge that resizes (restored window only)
constexpr int kTopCorner = 16;    // how far from a side the top band resizes diagonally
constexpr int kMinWidth = 1280;   // the smallest window: the page below the strip stays 1280 x 720
constexpr int kMinPageHeight = 720;

enum class Button { Minimize, Maximize, Close, Count };

enum class Hit { Client, Caption, Top, TopLeft, TopRight, Minimize, Maximize, Close };

struct Box {
    int x = 0, y = 0, w = 0, h = 0;
    bool contains(int px, int py) const { return w > 0 && h > 0 && px >= x && py >= y && px < x + w && py < y + h; }
    bool operator==(const Box& o) const { return x == o.x && y == o.y && w == o.w && h == o.h; }
};

int scaled(int px96, unsigned dpi);

struct Geometry {
    int width = 0, height = 0;   // the window's inside
    int strip = 0;               // 0: no strip (fullscreen)
    int button_w = 0, resize = 0, corner = 0;
    bool maximized = false, fullscreen = false;
    Box strip_box() const { return Box{0, 0, width, strip}; }
    Box button(Button b) const;
    // The page: everything below the strip.
    Box page() const { return Box{0, strip, width, height - strip}; }
};

Geometry geometry(int width, int height, unsigned dpi, bool maximized, bool fullscreen);

// What a point of the window's inside is: the page, the title strip (moves the window), the top
// edge or a top corner (resizes a restored window), or a button.
Hit hit_test(const Geometry& g, int x, int y);

// The smallest inside of the window at this dpi: the page stays at least 1280 x 720.
struct Size {
    int w = 0, h = 0;
};
Size min_inside(unsigned dpi);

// The edges of a monitor that hold a taskbar set to hide itself.
enum Edge : unsigned { kLeft = 1, kTop = 2, kRight = 4, kBottom = 8 };

struct Rect {
    long left = 0, top = 0, right = 0, bottom = 0;
    bool operator==(const Rect& o) const { return left == o.left && top == o.top && right == o.right && bottom == o.bottom; }
};

// The inside of a maximised window: the monitor's work area, less a thin line on each edge with
// a hidden taskbar, so the pointer can still reach it and show it.
constexpr int kAutoHideGap = 2;
Rect maximized_inside(const Rect& work, unsigned autohide_edges);

// Who has the foreground: the title strip looks the same for the app and its own game windows,
// and is dimmed only while another program is in front.
enum class Front { Nobody, Host, Game, OwnProcess, Other };
// Who that is, from the foreground window (null: none), the app's window, whether the foreground
// window is one of the app's game windows, and the process of each.
Front classify_front(const void* foreground, const void* host, bool is_game, unsigned long foreground_pid,
                     unsigned long own_pid);
bool strip_active(Front f);
const char* front_name(Front f);

// The size of a picture that holds a page of need_w x need_h, now have_w x have_h: it grows in
// steps (not on every frame of a drag), and shrinks to the page only once the size has settled
// and far less of it is used.
constexpr int kTextureStep = 256, kTextureSlack = 512;
Size texture_size(int need_w, int need_h, int have_w, int have_h, bool settled);

// Clicks on the strip's buttons, kept in order until the frame loop takes them: two in one frame,
// or one during a long frame, are never lost. When full, the oldest goes.
class ClickQueue {
public:
    static constexpr int kSize = 8;
    void push(Button b);
    Button pop(); // Count: none
    int size() const { return m_count; }

private:
    Button m_items[kSize] = {};
    int m_first = 0, m_count = 0;
};

} // namespace pv::app::frame
