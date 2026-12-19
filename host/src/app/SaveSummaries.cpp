#include "SaveSummaries.hpp"

#include "../platform/Fs.hpp"

#include <algorithm>

namespace pv::app {

namespace fs = std::filesystem;

SaveSummaries::Stamp SaveSummaries::stamp_of(const fs::path& p, uint64_t revision) {
    if (p.empty()) return Stamp{};
    Listing& l = m_listings[p.parent_path()];
    if (l.revision != revision || l.files.empty()) {
        l.revision = revision;
        l.files.clear();
        std::error_code ec;
        for (fs::directory_iterator it(p.parent_path(), ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code e2;
            if (!it->is_regular_file(e2)) continue;
            Stamp s;
            s.size = it->file_size(e2);
            if (e2) continue;
            s.written = it->last_write_time(e2);
            if (e2) continue;
            s.there = true;
            l.files[it->path().filename()] = s;
        }
        // An empty or missing folder: nothing there (it is listed again at the next ask).
        // Files of this folder that are gone are dropped (the asked one stays: its caller holds it).
        for (auto it = m_files.begin(); it != m_files.end();) {
            if (it->first != p && it->first.parent_path() == p.parent_path() && !l.files.count(it->first.filename()))
                it = m_files.erase(it);
            else ++it;
        }
    }
    if (const auto f = l.files.find(p.filename()); f != l.files.end()) return f->second;
    // Not in the listing: a file made since without the revision moving (a backup taken as a game
    // starts) is looked at by itself.
    const Stamp s = stat_file(p);
    if (s.there) l.files[p.filename()] = s;
    return s;
}

SaveSummaries::Stamp SaveSummaries::stat_file(const fs::path& p) {
    Stamp s;
    std::error_code ec;
    if (!fs::is_regular_file(p, ec)) return s;
    s.size = fs::file_size(p, ec);
    if (ec) return Stamp{};
    s.written = fs::last_write_time(p, ec);
    if (ec) return Stamp{};
    s.there = true;
    return s;
}

void SaveSummaries::read_done(Entry& e, bool ok) {
    const fs::file_time_type now = m_now();
    fs::file_time_type due{};
    bool unsure = false;
    if (!ok) unsure = true, due = now + kRetry;
    else if (e.stamp.written + kRacy > now) unsure = true, due = e.stamp.written + kRacy;
    if (!unsure) return;
    e.due = e.unsure ? std::min(e.due, due) : due;
    e.unsure = true;
}

SaveSummaries::Entry& SaveSummaries::entry(const SaveLibrary& library, const fs::path& path) {
    Entry& e = m_files[path];
    const uint64_t rev = library.revision();
    const bool same_rev = e.fresh && e.checked == rev;
    const bool due = e.unsure && m_now() >= e.due;
    if (same_rev && !due) return e;
    // Its time came without the revision moving: a look at the file itself (the folder's listing
    // is as old as the revision).
    const Stamp now = same_rev ? stat_file(path) : stamp_of(path, rev);
    if (!e.fresh || !(now == e.stamp) || e.unsure) {
        e.summary.reset();
        e.gci.reset();
        e.gci_of_save.reset();
        e.unsure = false;
        e.stamp = now;
    }
    e.checked = rev;
    e.fresh = true;
    return e;
}

const fs::path& SaveSummaries::path_of(const SaveLibrary& library, const std::string& save_id) {
    Id& id = m_ids[save_id];
    const uint64_t rev = library.revision();
    if (!id.known || id.revision != rev) {
        id.path = library.canonical_path(save_id); // a save moved to another folder moves with it
        id.layout = library.layout_of_save(save_id);
        id.revision = rev;
        id.known = true;
    }
    return id.path;
}

const SaveSummary& SaveSummaries::save(const SaveLibrary& library, const std::string& save_id) {
    const fs::path& path = path_of(library, save_id);
    return file(library, path, m_ids[save_id].layout);
}

const SaveSummary& SaveSummaries::file(const SaveLibrary& library, const fs::path& path, const std::string& layout) {
    static const SaveSummary none;
    if (path.empty()) return none;
    Entry& e = entry(library, path);
    if (e.summary && e.summary_layout != layout) e.summary.reset();
    if (!e.summary) {
        e.summary_layout = layout;
        // As summarize_file: nothing there or an empty file is no save, and is not read.
        if (!e.stamp.there || e.stamp.size == 0) {
            e.summary = SaveSummary{};
        } else {
            bool ok = false;
            std::vector<uint8_t> bytes = platform::read_bytes(path, &ok);
            ok = ok && !bytes.empty();
            e.summary = !ok ? SaveSummary{} : layout.empty() ? summarize_bytes(std::move(bytes)) : summarize_bytes(std::move(bytes), layout);
            read_done(e, ok);
        }
    }
    return *e.summary;
}

const SaveSummaries::Gci& SaveSummaries::gci_file(const SaveLibrary& library, const fs::path& path) {
    static const Gci none;
    if (path.empty()) return none;
    Entry& e = entry(library, path);
    if (!e.gci) {
        Gci g;
        if (e.stamp.there) {
            std::vector<uint8_t> bytes = platform::read_bytes(path, &g.read);
            if (g.read) g.info = dolphin::gci_info(bytes);
            read_done(e, g.read);
        }
        e.gci = g;
    }
    return *e.gci;
}

const std::optional<dolphin::GciInfo>& SaveSummaries::gci(const SaveLibrary& library, const std::string& save_id) {
    static const std::optional<dolphin::GciInfo> none;
    if (save_id.empty()) return none;
    const fs::path& path = path_of(library, save_id);
    if (path.empty()) return none;
    Entry& e = entry(library, path);
    if (!e.gci_of_save) {
        // An empty file is no memory card file yet.
        const Gci& g = gci_file(library, path);
        e.gci_of_save = g.read && e.stamp.size > 0 ? std::optional<dolphin::GciInfo>(g.info) : std::nullopt;
    }
    return *e.gci_of_save;
}

void SaveSummaries::forget() {
    m_files.clear();
    m_listings.clear();
    m_ids.clear();
}

} // namespace pv::app
