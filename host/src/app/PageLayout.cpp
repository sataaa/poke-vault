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

bool row_fits(const std::vector<double>& widths, double room, double gap) {
    double sum = widths.empty() ? 0.0 : gap * (double)(widths.size() - 1);
    for (double w : widths) sum += w;
    return sum <= room + 1e-6;
}

LabelFit fit_label(double width, double size, double room, double tight) {
    LabelFit f{size, 1.0, false};
    if (width <= room || width <= 0 || size <= 0) return f;
    if (width * kLabelSqueeze > room) {
        f.size = std::max(std::min(size, tight), size * room / (width * kLabelSqueeze));
        width *= f.size / size;
    }
    f.squeeze = std::max(kLabelSqueeze, room / width);
    f.cut = width * f.squeeze > room + 1e-6;
    return f;
}

std::vector<double> fit_widths(const std::vector<double>& wanted, double room, double gap) {
    if (wanted.empty() || row_fits(wanted, room, gap)) return wanted;
    const double n = (double)wanted.size();
    const double space = std::max(0.0, room - gap * (n - 1));
    // The cap that makes them fill the space: past it every chip is cut to it.
    std::vector<double> sorted = wanted;
    std::sort(sorted.begin(), sorted.end());
    double below = 0, cap = space / n;
    for (size_t k = 0; k < sorted.size(); k++) {
        const double c = (space - below) / (double)(sorted.size() - k);
        if (c <= sorted[k]) {
            cap = c;
            break;
        }
        below += sorted[k];
    }
    std::vector<double> out;
    for (double w : wanted) out.push_back(std::min(w, cap));
    return out;
}

} // namespace pv::app::page
