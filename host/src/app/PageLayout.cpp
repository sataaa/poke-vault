#include "PageLayout.hpp"

#include <algorithm>

namespace pv::app::page {

double display_scale(unsigned dpi) { return dpi == 0 ? 1.0 : dpi / 96.0; }

double text_floor(double ref_size, double display, bool label) {
    if (ref_size <= 0) return 0;
    return (ref_size < kLabelFrom && !label ? kFloorSmall : kFloorLabel) * std::max(1.0, display);
}

double text_px(double ref_size, double u, double display, bool label) {
    if (ref_size <= 0) return ref_size * u;
    return std::max(ref_size * u, text_floor(ref_size, display, label));
}

double hint_band(double u, double display) {
    return std::max(kHintBandRef * u, (kFloorLabel + 2 * kHintPadPx) * std::max(1.0, display));
}

double content_bottom(double page_h, double u, double display, bool band) {
    return band ? page_h - hint_band(u, display) : page_h;
}

} // namespace pv::app::page
