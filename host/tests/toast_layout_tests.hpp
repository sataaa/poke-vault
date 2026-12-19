// Toast words laid out whole: the title and the achievement's description wrap and the toast grows
// taller (never "…", never below the text floor); the narrow form for a thin fullscreen margin; and
// the form each console's fullscreen picture leaves room for, on common screens, with either
// picture setting.
#pragma once

#include "app/PageLayout.hpp"
#include "app/Stage.hpp"
#include "app/ToastLayout.hpp"
#include "app/ToastQueue.hpp"

namespace toast_layout_tests {

namespace tl = pv::app::toastlayout;
namespace tq = pv::app::toast;

// A stand-in for the font: a Latin character 0.55 of the text size wide, any other 1.0; lines 1.25.
inline tl::Measure measure() {
    tl::Measure m;
    m.width = [](const std::string& s, double px) {
        double w = 0;
        for (unsigned char c : s)
            if (c < 0x80) w += 0.55 * px;
            else if ((c & 0xC0) != 0x80) w += px;
        return w;
    };
    m.line = [](double px) { return 1.25 * px; };
    return m;
}

inline tl::Words long_words() {
    tl::Words w;
    w.title = "The Rumour of Mew Under the Truck by the S.S. Anne"; // 50 characters
    // 214 characters
    w.description = "Check the truck by the dock after the S.S. Anne has sailed, then tell the old man in Vermilion City what you found "
                    "there, before the Elite Four and without trading for any Pokémon from another cartridge on the way.";
    w.bar = true;
    return w;
}

// Each line but a block's last holds at least four characters (no lone syllables down a thin column).
inline bool sane_lines(const tl::Layout& l) {
    auto chars = [](const std::string& s) {
        int n = 0;
        for (unsigned char c : s) n += (c & 0xC0) != 0x80;
        return n;
    };
    for (const auto* b : {&l.title, &l.desc, &l.note})
        for (const auto* v : {&b->lines, &b->lines2})
            for (size_t i = 0; i + 1 < v->size(); i++)
                if (chars((*v)[i]) < 4) return false;
    return true;
}

inline void test_wrap() {
    const tl::Measure m = measure();
    CHECK(tl::wrap("", 20, 100, m).empty());
    // Wrapped at spaces, every line within the width, every word kept in order.
    const std::string s = "one two three four five six seven eight nine ten";
    const auto lines = tl::wrap(s, 20, 100, m);
    CHECK(lines.size() > 1);
    std::string back;
    for (const auto& l : lines) {
        CHECK(m.width(l, 20) <= 100 + 1e-9);
        back += (back.empty() ? "" : " ") + l;
    }
    CHECK(back == s);
    // A word wider than the column breaks between its characters (a multi-byte one kept whole).
    const auto broken = tl::wrap("Pokémonpokémonpokémon", 20, 60, m);
    CHECK(broken.size() >= 3);
    std::string joined;
    for (const auto& l : broken) {
        CHECK(m.width(l, 20) <= 60 + 1e-9);
        joined += l;
    }
    CHECK(joined == "Pokémonpokémonpokémon");
    // A new line in the text starts a new line.
    CHECK(tl::wrap("a\nb", 20, 1000, m).size() == 2);
}

inline void test_heights() {
    const tl::Measure m = measure();
    tl::Shape sh;
    sh.room = 1872; // a 1920 page less its edges
    // A short title alone: the usual toast, one line.
    tl::Words shortw;
    shortw.title = "First Steps";
    tl::Layout l = tl::lay_out(shortw, sh, m);
    CHECK(l.fits && !l.narrow && l.h == 96 && l.title.lines.size() == 1 && l.desc.lines.empty());
    CHECK(l.w == 16 + 64 + 18 + 28 + tl::kColumnLeast);
    // A long title and description: wrapped in a column of at most 440, taller, every word whole.
    const tl::Words lw = long_words();
    l = tl::lay_out(lw, sh, m);
    CHECK(l.fits && l.text_w == tl::kColumnMost && l.title.lines.size() >= 2 && l.desc.lines.size() >= 3);
    CHECK(l.h > 96 && tl::whole(lw, l));
    CHECK(l.h >= l.desc.y + l.desc.h + 8 + 6 + 14 - 1e-9); // the bar under the words, then the padding
    CHECK(l.title.y + l.title.h <= l.desc.y);
    for (const auto& line : l.desc.lines) CHECK(m.width(line, l.desc.px) <= l.text_w + 1e-9);
    // More words: taller, never wider.
    tl::Words more = lw;
    more.description += " " + lw.description;
    const tl::Layout l2 = tl::lay_out(more, sh, m);
    CHECK(l2.w == l.w && l2.h > l.h && tl::whole(more, l2));
    // The description one size smaller: fewer or as many lines, shorter.
    sh.small_desc = true;
    const tl::Layout ls = tl::lay_out(lw, sh, m);
    CHECK(ls.desc.px < l.desc.px && ls.h < l.h && tl::whole(lw, ls));
    sh.small_desc = false;
    // A celebration: the toast is sized for both sets of words from the start.
    tl::Words cel = lw;
    cel.title2 = "Mastered! Pokémon Red, every one of its achievements in hardcore";
    cel.note2 = "14/14";
    const tl::Layout lc = tl::lay_out(cel, sh, m);
    CHECK(lc.h >= l.h && lc.note.lines2.size() == 1 && tl::whole(cel, lc));
    // The words' column as wide as the room: fewer lines.
    sh.column_most = 1e6;
    const tl::Layout lwide = tl::lay_out(lw, sh, m);
    CHECK(lwide.w > l.w && lwide.h < l.h && tl::whole(lw, lwide));
    sh.column_most = tl::kColumnMost;
    // In a narrow room the wide form does not fit; the narrow one does, taller, centred, whole.
    sh.room = 140;
    CHECK(!tl::lay_out(lw, sh, m).fits);
    sh.narrow = true;
    const tl::Layout ln = tl::lay_out(lw, sh, m);
    CHECK(ln.fits && ln.narrow && ln.centred && ln.w == 140 && ln.h > l.h && tl::whole(lw, ln));
    CHECK(ln.pic_y + ln.pic <= ln.title.y && ln.pic <= ln.w);
    for (const auto* b : {&ln.title, &ln.desc})
        for (const auto& line : b->lines) CHECK(m.width(line, b->px) <= ln.text_w + 1e-9);
    // Its least column, as the margin lays it out (55 %, the text on its floor): 80 px at 100 %
    // (a toast of 94 px), about eight characters a line; narrower is no form at all.
    sh.u = tq::kMinMarginScale;
    sh.small_desc = true;
    sh.room = 93;
    CHECK(!tl::lay_out(lw, sh, m).fits);
    sh.room = 94;
    const tl::Layout l10 = tl::lay_out(lw, sh, m);
    CHECK(l10.fits && l10.text_w >= tl::kNarrowLeast && tl::whole(lw, l10) && sane_lines(l10));
    // At 150 % the least column is 120 px (a toast of 134 px).
    sh.display = 1.5;
    sh.room = 133;
    CHECK(!tl::lay_out(lw, sh, m).fits);
    sh.room = 134;
    const tl::Layout l15 = tl::lay_out(lw, sh, m);
    CHECK(l15.fits && l15.text_w >= 120 && tl::whole(lw, l15) && sane_lines(l15));
    sh = {};
    sh.room = 140;
    sh.narrow = true;
    // The text floor holds however small the layout: the title 14 px, the description 14, or 12 one size smaller.
    sh.u = 0.3;
    sh.room = 80;
    tl::Layout lf = tl::lay_out(lw, sh, m);
    CHECK(lf.title.px == pv::app::page::kFloorLabel && lf.desc.px == pv::app::page::kFloorLabel && tl::whole(lw, lf));
    sh.small_desc = true;
    lf = tl::lay_out(lw, sh, m);
    CHECK(lf.desc.px == pv::app::page::kFloorSmall && lf.title.px == pv::app::page::kFloorLabel && tl::whole(lw, lf));
    // At 150 % the floor grows with the display.
    sh.display = 1.5;
    lf = tl::lay_out(lw, sh, m);
    CHECK(lf.desc.px == 18 && lf.title.px == 21);
    // No description known yet: the title alone.
    tl::Words t = lw;
    t.description.clear();
    sh = {};
    const tl::Layout lt = tl::lay_out(t, sh, m);
    CHECK(lt.desc.lines.empty() && lt.h < l.h);
    // Never a "…" in any line.
    for (const tl::Layout* x : std::initializer_list<const tl::Layout*>{&l, &l2, &ls, &lc, &ln, &lf})
        for (const auto* b : {&x->title, &x->desc, &x->note})
            for (const auto& line : b->lines) CHECK(line.find("\xE2\x80\xA6") == std::string::npos);
}

// The stage at 1280x720 (Red's screen from y 157): a long toast too tall for the room above it
// goes to the next stage form (the words' column as wide as the page), which fits; the last form
// leaves the description out and always fits where a short toast did.
inline void test_stage_levels() {
    const tl::Measure m = measure();
    const double u = 2.0 / 3.0, W = 1280, H = 720;
    const tq::Box screen{400, 157, 480, 432};
    tl::Words w = long_words();
    w.title = "Every Box in Bill's PC Full to the Last Slot and Then Some More Boxes After That";
    w.description += " " + long_words().description;
    w.title2 = "Mastered! Pokémon Red Version";
    w.note2 = "14/14";
    auto place = [&](const tq::Level& lv) {
        tl::Shape sh;
        sh.u = u * lv.k;
        sh.room = W - 48 * u;
        sh.small_desc = lv.small_desc;
        sh.terse = lv.terse;
        if (lv.wide_column) sh.column_most = 1e6;
        const tl::Layout l = tl::lay_out(w, sh, m);
        return std::make_pair(l, tq::stack({{l.w, l.h}}, W / 2, 16 * u, 1, 10 * u, {screen}, {0, 0, W, H}));
    };
    const auto levels = tq::stage_levels();
    int first = -1;
    for (int i = 0; i < (int)levels.size() && first < 0; i++)
        if (!place(levels[(size_t)i]).second.empty()) first = i;
    CHECK(place(levels[0]).second.empty()); // as it is: too tall above the screen
    CHECK(first == 1);                                 // the wide column fits
    const auto [lw, at] = place(levels[1]);
    CHECK(tl::whole(w, lw) && !lw.desc.lines.empty() && at.size() == 1 && !at[0].intersects(screen));
    // The last form: no description, as tall as a short toast, placed.
    const auto [lt, at2] = place(levels.back());
    CHECK(lt.desc.lines.empty() && lt.desc_dropped && !tl::whole(w, lt) && at2.size() == 1);
}

// One console's fullscreen picture on one screen: the form its margins leave room for.
struct Choice {
    bool ok = false;
    tq::Level level;
    tq::Box inner;
};

inline Choice choose(pv::app::SoloSystem sys, bool whole_number, double W, double H, const std::vector<tl::Words>& toasts, double display = 1) {
    const tl::Measure m = measure();
    const double u = std::clamp(std::min(W / 1920.0, H / 1080.0), 2.0 / 3.0, 3.0);
    const pv::app::SoloPicture pic = pv::app::solo_picture(sys, whole_number, W, H);
    const tq::Box p{pic.rect.x, pic.rect.y, pic.rect.w, pic.rect.h};
    auto sizer = [&](const tq::Level& lv, double room) {
        std::vector<std::pair<double, double>> v;
        for (const tl::Words& w : toasts) {
            tl::Shape sh;
            sh.u = u * lv.k;
            sh.display = display;
            sh.room = room;
            sh.narrow = lv.narrow;
            sh.small_desc = lv.small_desc;
            sh.thin = lv.thin;
            const tl::Layout l = tl::lay_out(w, sh, m);
            if (!lv.thin) CHECK(tl::whole(w, l));
            if (l.fits && !lv.thin) CHECK(sane_lines(l));
            v.push_back({l.fits ? l.w : 0.0, l.h});
        }
        return v;
    };
    const tq::MarginFit f = tq::margin_fit(sizer, {0, 0, W, H}, p, 12 * u, std::max(4.0, 4 * u), tl::kNarrowLeast * display, tl::kNarrowMost * u);
    Choice c{f.ok, f.level, f.inner};
    if (f.ok) {
        // In the black margin, clear of the picture, inside the screen; the first one always placed.
        CHECK(!f.inner.intersects(p));
        CHECK(f.inner.x >= 0 && f.inner.y >= 0 && f.inner.x + f.inner.w <= W && f.inner.y + f.inner.h <= H);
        const auto sizes = sizer(f.level, f.room);
        const auto at = tq::stack(sizes, f.inner.x + f.inner.w / 2, f.inner.y, 1, 10 * u * f.level.k, {p}, f.inner);
        CHECK(!at.empty());
    }
    return c;
}

inline void test_margin_choice() {
    using pv::app::SoloSystem;
    const SoloSystem systems[] = {SoloSystem::GameBoy, SoloSystem::SuperGameBoy, SoloSystem::GameBoyAdvance, SoloSystem::Nintendo64, SoloSystem::GameCube};
    const std::pair<double, double> screens[] = {{1920, 1080}, {2560, 1440}, {1920, 1200}, {3440, 1440}, {1024, 768}};
    tl::Words two = long_words();
    two.note = "Pokémon Red"; // two games running: the game's line
    const std::vector<tl::Words> toasts{long_words(), two};
    for (const auto& [W, H] : screens)
        for (const SoloSystem sys : systems)
            for (const bool whole_number : {true, false}) {
                const Choice c = choose(sys, whole_number, W, H, toasts);
                const pv::app::SoloPicture pic = pv::app::solo_picture(sys, whole_number, W, H);
                const std::string what = std::string(pv::app::solo_system_name(sys)) + (whole_number ? " whole-number " : " Fit ") +
                                         std::to_string((int)W) + "x" + std::to_string((int)H);
                if (W != 1024) {
                    // 16:9, 16:10 and 21:9 screens: an unlock always shows (Game Boy Advance with Fit
                    // on 1920x1200, 60 px a side, as the thin toast).
                    CHECK_MSG(c.ok, what);
                    if (W == 1920 && H == 1200 && sys == SoloSystem::GameBoyAdvance && !whole_number) CHECK_MSG(c.level.thin, what);
                } else {
                    // 1024x768: a 4:3 picture filling it (Nintendo 64 with Fit, GameCube) or a Game Boy
                    // Advance picture (32 px a side whole-number, none with Fit, too little above and
                    // below even for the thin toast) holds the unlocks; Game Boy and Super Game Boy with
                    // Fit (85 and 73 px a side) get the thin toast.
                    const bool none = sys == SoloSystem::GameBoyAdvance || sys == SoloSystem::GameCube || (sys == SoloSystem::Nintendo64 && !whole_number);
                    CHECK_MSG(c.ok == !none, what + " (picture " + std::to_string((int)pic.rect.w) + "x" + std::to_string((int)pic.rect.h) + ")");
                }
            }
    // Whole-number Game Boy on 1920x1080 (400 px a side): full size.
    Choice c = choose(SoloSystem::GameBoy, true, 1920, 1080, toasts);
    CHECK(c.ok && c.level.k == 1 && !c.level.narrow);
    // Game Boy Advance with Fit on 1920x1080 (150 px a side): the narrow form.
    c = choose(SoloSystem::GameBoyAdvance, false, 1920, 1080, toasts);
    CHECK(c.ok && c.level.narrow && c.inner.w == 150 - 8);
    // ... on 1920x1200 (60 px a side): too thin for the narrow form's 80 px column, the thin toast.
    c = choose(SoloSystem::GameBoyAdvance, false, 1920, 1200, toasts);
    CHECK(c.ok && c.level.thin && c.inner.w == 52);
    // At 150 % the narrow column needs 120 px: on 1920x1200 the thin toast (its badge 42 px, the
    // least at 150 %); on 1920x1080 its 142 px less a little padding still hold the narrow form;
    // whole-number (240 px a side) shows.
    c = choose(SoloSystem::GameBoyAdvance, false, 1920, 1200, toasts, 1.5);
    CHECK(c.ok && c.level.thin);
    c = choose(SoloSystem::GameBoyAdvance, false, 1920, 1080, toasts, 1.5);
    CHECK(c.ok && c.level.narrow);
    c = choose(SoloSystem::GameBoyAdvance, true, 1920, 1080, toasts, 1.5);
    CHECK(c.ok);
    c = choose(SoloSystem::GameBoyAdvance, false, 2560, 1440, toasts, 1.5); // 200 px a side
    CHECK(c.ok && c.level.narrow);
    for (const SoloSystem sys : systems) CHECK_MSG(choose(sys, true, 1920, 1080, toasts, 1.5).ok, pv::app::solo_system_name(sys));
    // Whole-number Game Boy Advance on 1920x1080 (240 px a side): smaller, not narrow.
    c = choose(SoloSystem::GameBoyAdvance, true, 1920, 1080, toasts);
    CHECK(c.ok && !c.level.narrow && c.level.k < 1);
    // A 4:3 picture filling a 4:3 screen: no margin at all.
    CHECK(!choose(SoloSystem::Nintendo64, false, 1024, 768, toasts).ok);
    CHECK(!choose(SoloSystem::GameCube, false, 1024, 768, toasts).ok);
    // A toast with no narrow form (0 wide there) keeps the margin from taking it.
    auto none = [](const tq::Level& lv, double) { return std::vector<std::pair<double, double>>{{lv.narrow ? 0.0 : 900.0, 60}}; };
    CHECK(!tq::margin_fit(none, {0, 0, 1920, 1080}, {150, 0, 1620, 1080}, 12, 4, 48, 220).ok);
    // The widest margin that fits wins: a picture to one side leaves more room on the other.
    auto note = [](const tq::Level&, double) { return std::vector<std::pair<double, double>>{{100, 60}}; };
    const tq::MarginFit f = tq::margin_fit(note, {0, 0, 1920, 1080}, {200, 0, 1440, 1080}, 12, 4, 48, 220);
    CHECK(f.ok && f.level.k == 1 && f.inner.x == 1640 + 12);
    // Nothing shown: no margin needed.
    auto empty = [](const tq::Level&, double) { return std::vector<std::pair<double, double>>{}; };
    CHECK(!tq::margin_fit(empty, {0, 0, 1920, 1080}, {200, 0, 1440, 1080}, 12, 4, 48, 220).ok);
    // The forms, largest first, end with the thin one; the stage's end with the description left out.
    CHECK(tq::margin_levels().front() == tq::Level{} && tq::margin_levels().back().thin);
    CHECK(tq::stage_levels().front() == tq::Level{} && tq::stage_levels().back().terse);
}

// The thin form: the badge, the title's start on at most two lines ending in "…", no description;
// it needs twice the label floor for the badge (more at 150 %).
inline void test_thin_form() {
    const tl::Measure m = measure();
    const tl::Words w = long_words();
    tl::Shape sh;
    sh.u = tq::kMinMarginScale;
    sh.thin = true;
    sh.room = 52;
    const tl::Layout l = tl::lay_out(w, sh, m);
    CHECK(l.fits && l.thin && l.title.lines.size() == 2 && l.desc.lines.empty() && l.note.lines.empty() && l.bar_y < 0);
    CHECK(l.title.lines[1].size() >= 3 && l.title.lines[1].substr(l.title.lines[1].size() - 3) == "\xE2\x80\xA6");
    for (const auto& line : l.title.lines) CHECK(m.width(line, l.title.px) <= l.text_w + 1e-9);
    CHECK(!tl::whole(w, l) && l.pic >= tl::kThinBadgeLeast && l.pic <= l.w);
    // A short title fits whole, with no "…".
    tl::Words s;
    s.title = "Old Amber";
    const tl::Layout ls = tl::lay_out(s, sh, m);
    for (const auto& line : ls.title.lines) CHECK(line.find("\xE2\x80\xA6") == std::string::npos);
    // Under the badge's least: no form. 150 % needs 42 px of badge (a toast of 50).
    sh.room = 35;
    CHECK(!tl::lay_out(w, sh, m).fits);
    sh.display = 1.5;
    sh.room = 49;
    CHECK(!tl::lay_out(w, sh, m).fits);
    sh.room = 50;
    CHECK(tl::lay_out(w, sh, m).fits && tl::lay_out(w, sh, m).pic >= 42);
    // The last of the margin's forms.
    CHECK(tq::margin_levels().back().thin);
}

// A subset's unlock: its tag (its kind, then its name) above the title in the wide and narrow forms,
// between the badge and the title in the thin one (its name cut there with "…"); the toast keeps room
// for it, and an unlock of no subset is laid out as before.
inline void test_subset_tag() {
    const tl::Measure m = measure();
    // The tag's parts: the kind on its lighter part, the notch, the name; cut to a width when asked.
    const tl::Tag t = tl::tag_of("Bonus", "Professor Oak Challenge", 17, 0, m);
    CHECK(!t.cut && t.kind == "Bonus" && t.name == "Professor Oak Challenge" && t.kind_w > m.width("Bonus", 17) && t.notch > 0);
    CHECK(std::abs(t.w - (t.kind_w + t.notch + 0.3 * 17 + m.width("Professor Oak Challenge", 17) + t.pad)) < 1e-9);
    CHECK(t.h > m.line(17));
    const tl::Tag cut = tl::tag_of("Bonus", "Professor Oak Challenge", 17, 160, m);
    CHECK(cut.cut && cut.w <= 160 && cut.kind == "Bonus" && cut.name.size() > 3 && cut.name.substr(cut.name.size() - 3) == "\xE2\x80\xA6");
    const tl::Tag bare = tl::tag_of("Bonus", "Professor Oak Challenge", 17, 60, m); // no room for the kind: the name alone, cut
    CHECK(bare.cut && bare.kind.empty() && bare.kind_w == 0 && bare.w <= 60 + 1e-9);
    // Narrower still: the kind word alone, then a bare marker (never a lone letter and a dot).
    const double kind_only = m.width("Bonus", 17) + 2 * 0.45 * 17 + 1;
    const tl::Tag word = tl::tag_of("Bonus", "Professor Oak Challenge", 17, kind_only, m);
    CHECK(word.cut && word.kind.empty() && word.name == "Bonus" && word.w <= kind_only + 1e-9);
    const tl::Tag mark = tl::tag_of("Bonus", "Professor Oak Challenge", 17, 20, m);
    CHECK(mark.cut && mark.kind.empty() && mark.name.empty() && mark.w > 0 && mark.w <= 20 + 1e-9);
    for (double most : {20.0, 30.0, 45.0, 60.0, 90.0, 120.0}) {
        const tl::Tag x = tl::tag_of("Bonus", "Professor Oak Challenge", 17, most, m);
        CHECK(x.w <= most + 1e-9);
        CHECK(x.name.empty() || x.name == "Bonus" || (x.kind.empty() ? x.name.size() >= 6 + 3 : x.name.size() >= 3 + 3)); // letters and the ellipsis
    }

    tl::Words w;
    w.title = "Charmeleon, Ivysaur or Wartortle";
    w.description = "Evolve your starter";
    w.bar = true;
    tl::Shape sh;
    const tl::Layout plain = tl::lay_out(w, sh, m);
    CHECK(plain.tag.w == 0);
    w.tag_kind = "Bonus";
    w.tag_name = "Professor Oak Challenge";
    const tl::Layout wide = tl::lay_out(w, sh, m);
    CHECK(wide.tag.w > 0 && !wide.tag.cut && wide.tag.x == wide.text_x && wide.title.y >= wide.tag.y + wide.tag.h);
    CHECK(wide.h >= plain.h && wide.tag.y >= 0 && tl::whole(w, wide));
    CHECK(wide.w >= wide.text_x + wide.tag.w);
    // A name longer than the column: the column grows to it, up to its most.
    tl::Words lw = w;
    lw.tag_name = "A Very Long Subset Name That Goes On Past The Column For Sure Indeed";
    const tl::Layout lwl = tl::lay_out(lw, sh, m);
    CHECK(lwl.tag.w <= lwl.text_w + 1e-9 && lwl.tag.cut && !tl::whole(lw, lwl));
    // Narrow: centred in the column, under the picture, above the title.
    sh.narrow = true;
    sh.room = 220;
    const tl::Layout nl = tl::lay_out(w, sh, m);
    CHECK(nl.tag.w > 0 && nl.tag.w <= nl.text_w + 1e-9 && nl.tag.y >= nl.pic_y + nl.pic && nl.title.y >= nl.tag.y + nl.tag.h);
    CHECK(std::abs((nl.tag.x + nl.tag.w / 2) - (nl.text_x + nl.text_w / 2)) < 1e-6);
    // Thin: between the badge and the title, cut to the margin.
    sh.narrow = false;
    sh.thin = true;
    sh.u = tq::kMinMarginScale;
    sh.room = 52;
    const tl::Layout th = tl::lay_out(w, sh, m);
    CHECK(th.fits && th.tag.w > 0 && th.tag.w <= th.text_w + 1e-9 && th.tag.cut);
    CHECK(th.tag.y >= th.pic_y + th.pic && th.title.y >= th.tag.y + th.tag.h && th.h >= th.title.y + th.title.h);
    // Several unlocks folded into one keep the tag only when they are all of one subset.
    tq::Queue q;
    auto many = [](int n) { return std::to_string(n) + " unlocked"; };
    for (int i = 0; i < 5; i++) {
        tq::Toast x;
        x.kind = tq::Kind::Unlock;
        x.message = "u" + std::to_string(i);
        x.len = 5;
        x.subset_kind = "Bonus";
        x.subset_name = "Professor Oak Challenge";
        q.queue_unlock(x, many);
    }
    bool kept_tag = false;
    for (const auto& x : q.waiting) kept_tag = kept_tag || (x.count > 1 && x.subset_name == "Professor Oak Challenge");
    for (const auto& x : q.shown) kept_tag = kept_tag || (x.count > 1 && x.subset_name == "Professor Oak Challenge");
    CHECK(kept_tag);
    tq::Queue q2;
    for (int i = 0; i < 5; i++) {
        tq::Toast x;
        x.kind = tq::Kind::Unlock;
        x.message = "u" + std::to_string(i);
        x.len = 5;
        if (i % 2) x.subset_kind = "Bonus", x.subset_name = "Odd";
        q2.queue_unlock(x, many);
    }
    for (const auto& x : q2.waiting) CHECK(x.count == 1 || x.subset_name.empty());
}

// An unlock shown thin in fullscreen is kept for the stage: back there it shows whole as it was
// (several: the summary); shown thin again it is not kept twice; held as well, never doubled.
inline void test_thin_kept_for_stage() {
    using tq::Kind;
    tq::Queue q;
    auto many = [](int n) { return std::to_string(n); };
    tq::Toast a{0, Kind::Unlock, "The Rumour of Mew", "", 4};
    a.description = "Check the truck";
    q.queue_unlock(a, many);
    q.step(0, 2);
    CHECK(q.keep_for_stage(q.shown[0]) && !q.keep_for_stage(q.shown[0]) && q.held.size() == 1 && q.holding());
    CHECK(q.held[0].description == "Check the truck" && !q.held[0].kept);
    // Left fullscreen while it still shows thin: the whole one takes its place, never both.
    {
        tq::Queue p = q;
        p.release_held([](int n) { tq::Toast s{0, Kind::Unlock, std::to_string(n), "", 6}; return s; });
        p.step(0, 2);
        CHECK(p.shown.size() == 1 && !p.shown[0].kept && p.shown[0].description == "Check the truck");
    }
    // The thin one plays out in the margin; back on the stage the whole one comes.
    for (int i = 0; i < 50; i++) q.step(0.1, 2);
    CHECK(q.shown.empty());
    q.release_held([](int n) { tq::Toast s{0, Kind::Unlock, std::to_string(n) + " while in fullscreen", "", 6}; return s; });
    q.step(0, 2);
    CHECK(q.shown.size() == 1 && q.shown[0].message == "The Rumour of Mew" && q.shown[0].description == "Check the truck" && !q.shown[0].summary);
    // Two shown thin: the summary on the stage.
    tq::Queue r;
    r.queue_unlock({0, Kind::Unlock, "One", "", 4}, many);
    r.queue_unlock({0, Kind::Unlock, "Two", "", 4}, many);
    r.step(0, 2);
    for (auto& t : r.shown) r.keep_for_stage(t);
    // The margin then closes (no form at all): held, but the kept ones are not held twice.
    CHECK(r.hold_unlocks() == 0 && r.held_count() == 2 && r.shown.empty());
    r.release_held([](int n) { tq::Toast s{0, Kind::Unlock, std::to_string(n) + " while in fullscreen", "", 6}; return s; });
    CHECK(r.waiting.size() == 1 && r.waiting[0].summary && r.waiting[0].count == 2);
}

// In a thin margin a plain or Undo toast has no narrow form: the unlocks show without it, it
// waits unaged (an Undo's offer still runs out), and the unlock ends on time.
inline void test_unlocks_beside_waiting() {
    using tq::Kind;
    tq::Queue q;
    q.show({0, Kind::Plain, "Saved", "", 3});
    q.queue_unlock({0, Kind::Unlock, "First", "", 4}, [](int n) { return std::to_string(n); });
    q.step(0, 2);
    CHECK(q.shown.size() == 2);
    auto placed = tq::placed_toasts(q.shown, false, true);
    CHECK(placed.size() == 2 && !placed[0] && placed[1]);
    CHECK(tq::placed_toasts(q.shown, true, false) == std::vector<bool>({true, true}));
    CHECK(tq::placed_toasts(q.shown, false, false) == std::vector<bool>({false, false}));
    for (int i = 0; i < 30; i++) q.step(0.1, placed);
    CHECK(q.shown.size() == 2 && q.shown[0].t == 0 && q.shown[1].t > 2.9);
    for (int i = 0; i < 15; i++) q.step(0.1, tq::placed_toasts(q.shown, false, true));
    CHECK(q.shown.size() == 1 && q.shown[0].kind == Kind::Plain && q.shown[0].t == 0); // the unlock ended; the plain one waits
    // An Undo waiting beside them still ages and ends on time.
    tq::Queue u;
    u.show({0, Kind::Undo, "Undo me", "", 2});
    u.queue_unlock({0, Kind::Unlock, "Second", "", 4}, [](int n) { return std::to_string(n); });
    u.step(0, 2);
    for (int i = 0; i < 25; i++) u.step(0.1, tq::placed_toasts(u.shown, false, true));
    CHECK(!u.undo() && u.shown.size() == 1 && u.shown[0].kind == Kind::Unlock);
    // A summary is never placed by itself in a margin (it shows on the stage).
    tq::Toast s{0, Kind::Unlock, "3 while in fullscreen", "", 6};
    s.summary = true;
    CHECK(tq::placed_toasts({s}, false, true) == std::vector<bool>({false}));
}

} // namespace toast_layout_tests
