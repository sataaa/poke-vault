// The words of a toast laid out: the title, the achievement's description wrapped under it, a note
// line (the game) and the game's bar, beside the picture (wide) or under it (narrow, for the thin
// black margin beside a fullscreen game). Every word shows: the toast grows taller, its text never
// goes below the floor (app::page) and nothing ends in "…"; a word wider than the column breaks
// between its characters. Pure: the caller measures the text with its font.
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace pv::app::toastlayout {

struct Measure {
    std::function<double(const std::string& utf8, double px)> width; // one line's width at that text size
    std::function<double(double px)> line;                           // one line's height at that text size
};

// Lines of at most `width` px: wrapped at spaces, a word wider than that broken between characters.
// An empty text is no lines.
std::vector<std::string> wrap(const std::string& s, double px, double width, const Measure& m);

// Reference sizes (a 1920x1080 page). The title is a label (floor 14 px); the description and the
// note line can go to the note print floor (12 px) when the description is shrunk.
constexpr double kTitleRef = 24, kDescRef = 20, kDescSmallRef = 16, kSmallRef = 17;
// The wide form's text column: as wide as its words, at least kColumnLeast (kColumnBurst with
// stars), at most kColumnMost before the words wrap; never narrower than kColumnFloor (else the
// wide form does not fit and the narrow one is used).
constexpr double kColumnLeast = 240, kColumnBurst = 300, kColumnMost = 440, kColumnFloor = 200;
// The narrow form: at most kNarrowMost reference px wide; its words' column at least kNarrowLeast
// physical px (at 96 dpi; it grows with the display scale), about eight characters a line, so a
// word breaks between characters only when it alone is longer than that.
constexpr double kNarrowMost = 220, kNarrowLeast = 80;
// The thin form, for a margin too thin for that column: the badge (at least kThinBadgeLeast physical
// px at 96 dpi, twice the label floor) and as much of the title as fits on two lines, ending in "…";
// no description (the whole toast shows again back on the stage).
constexpr double kThinBadgeLeast = 28;

// A subset's tag, as RetroAchievements marks one: a yellow chip, its kind on a lighter part ending in
// a notch ("Bonus ▸"), then the subset's name. Sizes from the text size `px`; with `most` > 0 the
// name is cut with "…" to keep the tag that wide, and when even that does not fit the kind is left
// out (the name alone, cut, keeping six letters at least); then the kind word alone, and at the
// last a bare marker of the width there is, without letters.
struct Tag {
    std::string kind, name; // as drawn (the name possibly cut)
    bool cut = false;       // the name or the kind was cut or left out
    double w = 0, h = 0;    // the whole tag
    double kind_w = 0;      // its lighter part, up to where the notch starts (0: no kind shown)
    double notch = 0;       // the notch's depth
    double pad = 0;         // the inner padding at each end
    double px = 0;          // its text size
    double x = 0, y = 0;    // in a toast: from its top left
};
Tag tag_of(const std::string& kind, const std::string& name, double px, double most, const Measure& m);

struct Words {
    std::string tag_kind, tag_name; // a subset's tag above the title ("": none)
    std::string title, title2;   // the first line; title2: a celebration's, crossfading in ("": none)
    std::string description;     // wrapped under the title ("": none)
    std::string note, note2;   // the note line (the game); note2: a celebration's ("": none)
    bool bar = false;            // the game's bar under the words
    bool pin = false;            // room at the right for the pin (wide form)
    bool burst = false;          // room for the stars
};

struct Shape {
    double u = 1;                  // layout scale (physical px per reference px)
    double display = 1;            // display scale (the text floor grows with it)
    double room = 0;               // the widest the toast may be, physical px (0: no limit)
    bool narrow = false;           // the narrow form: picture on top, words under it
    bool thin = false;             // the thin form: the badge and the title's start (cut with "…")
    double column_most = kColumnMost; // the wide form's column before the words wrap (reference px)
    bool small_desc = false;       // the description one size smaller (still floored)
    bool terse = false;            // the description left out (only when nothing else fits)
};

struct Block {
    std::vector<std::string> lines, lines2; // lines2: a celebration's words (crossfading)
    double px = 0;                          // text size
    double line = 0;                        // one line's height
    double y = 0, h = 0;                    // from the toast's top; h: the taller of the two
};

struct Layout {
    bool fits = true;  // false: this form does not fit the room (narrower than its floor)
    bool desc_dropped = false; // the description was left out (the stage's last form): not whole
    bool thin = false;         // the thin form: the title may end in "…", no description (not whole)
    bool narrow = false;
    double w = 0, h = 0;
    double pic_x = 0, pic_y = 0, pic = 0; // the picture's square, from the toast's top left
    double text_x = 0, text_w = 0;        // the words' column
    bool centred = false;                 // lines centred in the column (narrow form)
    Block title, desc, note;
    Tag tag;                              // a subset's tag (w 0: none)
    double bar_y = -1, bar_h = 0;         // the bar (bar_y < 0: none)
    double corner = 0;                    // the corners' radius
};

Layout lay_out(const Words& w, const Shape& s, const Measure& m);

// Whether every word shows: no line cut, the description not left out. For the checks.
bool whole(const Words& w, const Layout& l);

} // namespace pv::app::toastlayout
