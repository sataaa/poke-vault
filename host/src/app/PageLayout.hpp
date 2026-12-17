// Sizes that every page shares: the smallest text the app prints, and the band at the bottom of
// the page that holds the button hints. Pure rules, in physical pixels of the page.
#pragma once

namespace pv::app::page {

// The smallest text, in physical pixels at 100 % display scale (96 dpi). Every size the app uses
// is a reference size (a 1920x1080 page) scaled with the window; small print (reference sizes
// below kLabelFrom: notes, captions, tags) never goes below kFloorSmall, labels and buttons never
// below kFloorLabel. A reference size of zero or less stays as it is.
constexpr double kFloorSmall = 12, kFloorLabel = 14;
constexpr double kLabelFrom = 18;
// The display scale of a window at this dpi (96: 1.0; 0, not known yet: 1.0).
double display_scale(unsigned dpi);
// The floor for a reference size, in physical pixels. `label`: the text is a label that was
// shrunk to fit (it keeps the label floor whatever size it shrank to).
double text_floor(double ref_size, double display, bool label = false);
// The physical size of text of a reference size at layout scale `u`.
double text_px(double ref_size, double u, double display, bool label = false);

// The hint band: a strip along the bottom of the page, its own, that page layouts leave free
// (kHintBandRef reference pixels, but never less than the label floor plus its padding).
constexpr double kHintBandRef = 46;
constexpr double kHintPadPx = 10; // physical px at 96 dpi, above and below the hint text
double hint_band(double u, double display);
// Where the pages' content ends: the page's height less the band (when the band is reserved).
double content_bottom(double page_h, double u, double display, bool band);

} // namespace pv::app::page
