#include "ToastLayout.hpp"

#include "PageLayout.hpp"

#include <algorithm>

namespace pv::app::toastlayout {

namespace {

// The UTF-8 characters of `s`, each as its bytes.
std::vector<std::string> chars_of(const std::string& s) {
    std::vector<std::string> out;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char)s[i];
        const size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
        out.push_back(s.substr(i, n));
        i += n;
    }
    return out;
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    size_t from = 0;
    for (size_t at = s.find(sep); at != std::string::npos; at = s.find(sep, from)) {
        out.push_back(s.substr(from, at - from));
        from = at + 1;
    }
    out.push_back(s.substr(from));
    return out;
}

} // namespace

std::vector<std::string> wrap(const std::string& s, double px, double width, const Measure& m) {
    std::vector<std::string> lines;
    if (s.empty()) return lines;
    for (const std::string& para : split(s, '\n')) {
        std::string line;
        for (const std::string& word : split(para, ' ')) {
            if (word.empty() && !line.empty()) continue; // runs of spaces
            const std::string trial = line.empty() ? word : line + " " + word;
            if (m.width(trial, px) <= width) {
                line = trial;
                continue;
            }
            if (!line.empty()) lines.push_back(line);
            line.clear();
            if (m.width(word, px) <= width) {
                line = word;
                continue;
            }
            // A word wider than the column: broken between its characters.
            for (const std::string& ch : chars_of(word)) {
                if (!line.empty() && m.width(line + ch, px) > width) {
                    lines.push_back(line);
                    line.clear();
                }
                line += ch;
            }
        }
        lines.push_back(line);
    }
    return lines;
}

Tag tag_of(const std::string& kind, const std::string& name, double px, double most, const Measure& m) {
    Tag t;
    t.px = px;
    t.h = m.line(px) + 0.3 * px;
    t.pad = 0.45 * px;
    t.notch = 0.32 * t.h;
    t.kind = kind;
    t.name = name;
    auto measure = [&] {
        const double kw = t.kind.empty() ? 0 : t.pad + m.width(t.kind, px) + 0.25 * px;
        t.kind_w = kw;
        t.w = (kw > 0 ? kw + t.notch + 0.3 * px : t.pad) + m.width(t.name, px) + t.pad;
    };
    measure();
    if (most <= 0 || t.w <= most) return t;
    t.cut = true;
    const std::vector<std::string> cs = chars_of(name);
    auto cut_to = [&](size_t n) {
        t.name.clear();
        for (size_t i = 0; i < n; i++) t.name += cs[i];
        while (!t.name.empty() && t.name.back() == ' ') t.name.pop_back();
        t.name += "\xE2\x80\xA6";
        measure();
    };
    // The name cut: with the kind, keeping three letters at least; then alone, keeping six (fewer say
    // less than the kind word does).
    for (bool with_kind : {true, false}) {
        if (!with_kind) t.kind.clear();
        const size_t least = std::min<size_t>(with_kind ? 3 : 6, cs.size());
        for (size_t n = cs.size(); n-- > least;) {
            cut_to(n);
            if (t.w <= most) return t;
        }
    }
    // Then the kind word alone on the yellow ("Bonus"), and at the last a bare yellow marker of the
    // width there is (no letters at all, never a lone letter and a dot).
    t.kind.clear();
    t.name = kind;
    measure();
    if (!kind.empty() && t.w <= most) return t;
    t.name.clear();
    measure();
    t.w = std::max(0.0, std::min(most, 1.6 * t.h));
    return t;
}

namespace {

// One block of words (and a celebration's, crossfading in the same place).
Block block(const std::string& a, const std::string& b, double px, double width, const Measure& m) {
    Block k;
    k.px = px;
    k.line = m.line(px);
    k.lines = wrap(a, px, width, m);
    k.lines2 = wrap(b, px, width, m);
    k.h = k.line * (double)std::max(k.lines.size(), k.lines2.size());
    return k;
}

double widest(const std::vector<std::string>& texts, double px, const Measure& m) {
    double w = 0;
    for (const std::string& t : texts) w = std::max(w, t.empty() ? 0.0 : m.width(t, px));
    return w;
}

} // namespace

Layout lay_out(const Words& w, const Shape& s, const Measure& m) {
    Layout l;
    const double u = s.u;
    const double title_px = page::text_px(kTitleRef, u, s.display);
    const double desc_px = page::text_px(s.small_desc ? kDescSmallRef : kDescRef, u, s.display);
    const double small_px = page::text_px(kSmallRef, u, s.display);
    const std::string desc = s.terse ? std::string() : w.description;
    l.desc_dropped = s.terse && !w.description.empty();
    const double bar_h = w.bar ? 6 * u : 0;
    const bool tagged = !w.tag_name.empty();
    // The blocks stacked in the column: a subset's tag, the title, the description, the note line, the bar.
    auto stack_words = [&](double column, double top) {
        l.title = block(w.title, w.title2, title_px, column, m);
        l.desc = block(desc, "", desc_px, column, m);
        l.note = block(w.note, w.note2, small_px, column, m);
        double y = top;
        if (tagged) {
            l.tag = tag_of(w.tag_kind, w.tag_name, small_px, column, m);
            l.tag.y = y;
            y += l.tag.h + 6 * u;
        }
        l.title.y = y;
        y += l.title.h;
        if (l.desc.h > 0) {
            y += 2 * u;
            l.desc.y = y;
            y += l.desc.h;
        }
        if (l.note.h > 0) {
            y += 4 * u;
            l.note.y = y;
            y += l.note.h;
        }
        if (w.bar) {
            y += 8 * u;
            l.bar_y = y;
            l.bar_h = bar_h;
            y += bar_h;
        }
        return y - top;
    };
    if (!s.narrow && !s.thin) {
        const double frame = (16 + 64 + 18 + 28 + (w.pin ? 40 : 0)) * u;
        double col = std::max({widest({w.title, w.title2}, title_px, m), widest({w.note, w.note2}, small_px, m),
                               widest({desc}, desc_px, m), (w.burst ? kColumnBurst : kColumnLeast) * u,
                               tagged ? tag_of(w.tag_kind, w.tag_name, small_px, 0, m).w : 0.0});
        col = std::min(col, s.column_most * u);
        if (s.room > 0) col = std::min(col, s.room - frame);
        l.fits = col >= kColumnFloor * u - 1e-6;
        col = std::max(col, 1.0);
        const double pad = 14 * u;
        double content = stack_words(col, 0);
        l.h = std::max(96 * u, content + 2 * pad);
        // The words centred down the toast (a short one), else from its top.
        const double top = (l.h - content) / 2;
        content = stack_words(col, top);
        l.w = frame + col;
        l.pic = 64 * u;
        l.pic_x = 16 * u;
        l.pic_y = 16 * u;
        l.text_x = l.pic_x + l.pic + 18 * u;
        l.text_w = col;
        l.tag.x = l.text_x;
        l.corner = std::min(24 * u, l.h / 2);
        return l;
    }
    if (s.thin) {
        // Thin: the badge, then the title on at most two lines, the second ending in "…" when cut.
        l.thin = l.narrow = l.centred = true;
        l.desc_dropped = !w.description.empty();
        const double width = std::max(1.0, s.room > 0 ? s.room : 64 * u + 8);
        const double pad = 4;
        const double col = std::max(1.0, width - 2 * pad);
        l.w = width;
        const double least = kThinBadgeLeast * std::max(1.0, s.display);
        l.pic = std::min(col, std::max(64 * u, least));
        l.fits = l.pic >= least - 1e-6;
        l.pic_x = (width - l.pic) / 2;
        l.pic_y = pad;
        l.text_x = pad;
        l.text_w = col;
        auto two = [&](const std::string& t) {
            std::vector<std::string> v = wrap(t, title_px, col, m);
            if (v.size() <= 2) return v;
            std::string last = v[1];
            for (size_t i = 2; i < v.size(); i++) last += " " + v[i];
            std::vector<std::string> cs = chars_of(last);
            auto joined = [&] {
                std::string x;
                for (const auto& c : cs) x += c;
                return x;
            };
            while (!cs.empty() && m.width(joined() + "\xE2\x80\xA6", title_px) > col) cs.pop_back();
            while (!cs.empty() && cs.back() == " ") cs.pop_back();
            v.resize(2);
            v[1] = joined() + "\xE2\x80\xA6";
            return v;
        };
        l.title.px = title_px;
        l.title.line = m.line(title_px);
        l.title.lines = two(w.title);
        l.title.lines2 = two(w.title2);
        l.title.y = l.pic_y + l.pic + 6 * u;
        if (tagged) {
            // The tag between the badge and the title, cut to the column.
            l.tag = tag_of(w.tag_kind, w.tag_name, small_px, col, m);
            l.tag.x = l.text_x + (col - l.tag.w) / 2;
            l.tag.y = l.pic_y + l.pic + 4 * u;
            l.title.y = l.tag.y + l.tag.h + 4 * u;
        }
        l.title.h = l.title.line * (double)std::max(l.title.lines.size(), l.title.lines2.size());
        l.h = l.title.y + l.title.h + pad;
        l.corner = std::min(12 * u, width / 4);
        return l;
    }
    // Narrow: the picture on top, the words under it, centred.
    l.narrow = true;
    const double least = kNarrowLeast * std::max(1.0, s.display);
    const double width = std::max(1.0, s.room > 0 ? s.room : kNarrowMost * u); // the caller keeps the room within its widest
    const double pad = std::clamp(width * 0.08, 4.0, std::max(4.0, 12 * u));
    const double col = std::max(1.0, width - 2 * pad);
    l.fits = col >= least - 1e-6;
    l.w = width;
    l.pic = std::min(col, std::max(64 * u, 40 * std::max(1.0, s.display)));
    l.pic_x = (width - l.pic) / 2;
    l.pic_y = pad;
    l.text_x = pad;
    l.text_w = col;
    l.centred = true;
    const double content = stack_words(col, l.pic_y + l.pic + 8 * u);
    l.tag.x = l.text_x + (col - l.tag.w) / 2;
    l.h = l.pic_y + l.pic + 8 * u + content + pad;
    l.corner = std::min(16 * u, width / 4);
    return l;
}

bool whole(const Words& w, const Layout& l) {
    if (l.desc_dropped || l.thin) return false;
    if (!w.tag_name.empty() && (l.tag.w <= 0 || l.tag.cut)) return false;
    // Every character of the words, in order, is in the lines (the spaces where lines broke aside).
    auto letters = [](const std::string& s) {
        std::string out;
        for (char c : s)
            if (c != ' ' && c != '\n') out += c;
        return out;
    };
    auto joined = [&](const std::vector<std::string>& lines) {
        std::string out;
        for (const std::string& x : lines) out += x;
        return letters(out);
    };
    if (joined(l.title.lines) != letters(w.title) || joined(l.title.lines2) != letters(w.title2)) return false;
    if (joined(l.note.lines) != letters(w.note) || joined(l.note.lines2) != letters(w.note2)) return false;
    if (!l.desc.lines.empty() && joined(l.desc.lines) != letters(w.description)) return false;
    for (const auto* b : {&l.title, &l.desc, &l.note})
        for (const auto* v : {&b->lines, &b->lines2})
            for (const std::string& x : *v)
                if (x.find("\xE2\x80\xA6") != std::string::npos && (w.title + w.title2 + w.description + w.note + w.note2).find("\xE2\x80\xA6") == std::string::npos)
                    return false;
    return true;
}

} // namespace pv::app::toastlayout
