#include "RomScan.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <set>

#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "../platform/Sha1.hpp"
#include "../platform/Sha256.hpp"
#include "../platform/Zip.hpp"

namespace pv::app {

using platform::path_from_utf8;
using platform::path_utf8;

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

bool candidate_name(const std::string& name) {
    const size_t dot = name.find_last_of('.');
    if (dot == std::string::npos) return false;
    const std::string ext = lower(name.substr(dot));
    return ext == ".gb" || ext == ".gbc" || ext == ".gba" || ext == ".z64" || ext == ".n64" || ext == ".v64" ||
           ext == ".zip";
}

std::string revision(int v) {
    if (v <= 0 || v > 26) return v == 0 ? "" : "version " + std::to_string(v);
    return std::string("Rev ") + (char)('A' + v - 1);
}

std::string join(const std::vector<std::string>& parts) {
    std::string s;
    for (const std::string& p : parts)
        if (!p.empty()) s += (s.empty() ? "" : ", ") + p;
    return s;
}

// The accepted dump with this SHA-1 and size, or null.
const CatalogGame* game_by_rom(const std::vector<CatalogGame>& catalog, const std::string& sha1, uint64_t size) {
    for (const CatalogGame& g : catalog)
        for (const AcceptedRom& a : g.accepted)
            if (a.rom_sha1 == sha1 && (a.rom_size == 0 || a.rom_size == size)) return &g;
    return nullptr;
}

} // namespace

bool rom_candidate(const fs::path& file) { return candidate_name(path_utf8(file.filename())); }

Resemblance resemble(const uint8_t* rom, size_t size) {
    Resemblance r;
    // Game Boy: the Nintendo logo at 0x104, the title at 0x134.
    static constexpr uint8_t logo[4] = {0xCE, 0xED, 0x66, 0x66};
    if (size >= 0x150 && std::equal(logo, logo + 4, rom + 0x104)) {
        std::string title;
        for (size_t i = 0x134; i < 0x144 && rom[i] >= 0x20 && rom[i] < 0x7F; i++) title += (char)std::toupper(rom[i]);
        static const std::pair<const char*, const char*> names[] = {
            {"POKEMON RED", "pokered"},     {"POKEMON BLUE", "pokeblue"},  {"POKEMON YELLOW", "pokeyellow"},
            {"POKEMON_GLD", "pokegold"},    {"POKEMON_SLV", "pokesilver"}, {"PM_CRYSTAL", "pokecrystal"}};
        for (const auto& [prefix, id] : names)
            if (title.rfind(prefix, 0) == 0) r.game_id = id;
        if (!r.game_id.empty()) r.detail = join({rom[0x14A] == 0 ? "Japan" : "", revision(rom[0x14C])});
        return r;
    }
    // Game Boy Advance: a branch at the start (an ARM instruction ending in 0xEA), the fixed byte
    // 0x96 at 0xB2, the game code at 0xAC (three letters for the
    // game, one for the language) and the version at 0xBC.
    if (size >= 0xC0 && rom[3] == 0xEA && rom[0xB2] == 0x96) {
        std::string code;
        for (size_t i = 0xAC; i < 0xB0; i++) code += (char)std::toupper(rom[i]);
        static const std::pair<const char*, const char*> codes[] = {
            {"AXV", "pokeruby"}, {"AXP", "pokesapphire"}, {"BPE", "pokeemerald"}, {"BPR", "pokefirered"}, {"BPG", "pokeleafgreen"}};
        for (const auto& [prefix, id] : codes)
            if (code.compare(0, 3, prefix) == 0) r.game_id = id;
        if (r.game_id.empty()) return r;
        std::string language;
        switch (code[3]) {
        case 'E': language = "USA"; break;
        case 'J': language = "Japan"; break;
        case 'P': language = "Europe"; break;
        case 'D': language = "Germany"; break;
        case 'F': language = "France"; break;
        case 'I': language = "Italy"; break;
        case 'S': language = "Spain"; break;
        default: language = std::isalnum((unsigned char)code[3]) ? std::string(1, code[3]) : ""; break; // shown as it is
        }
        r.detail = join({language, rom[0xBC] > 0 ? "Rev " + std::to_string(rom[0xBC]) : std::string()});
        return r;
    }
    // Nintendo 64: the image name at 0x20, the region at 0x3E and the revision at 0x3F, in
    // whichever byte order the dump has.
    if (size < 0x40) return r;
    uint8_t h[0x40];
    std::copy(rom, rom + 0x40, h);
    std::string order;
    if (h[0] == 0x80 && h[1] == 0x37 && h[2] == 0x12 && h[3] == 0x40) {
    } else if (h[0] == 0x37 && h[1] == 0x80 && h[2] == 0x40 && h[3] == 0x12) {
        for (int i = 0; i < 0x40; i += 2) std::swap(h[i], h[i + 1]);
        order = "byte-swapped";
    } else if (h[0] == 0x40 && h[1] == 0x12 && h[2] == 0x37 && h[3] == 0x80) {
        for (int i = 0; i < 0x40; i += 4) std::swap(h[i], h[i + 3]), std::swap(h[i + 1], h[i + 2]);
        order = "byte-swapped";
    } else {
        return r;
    }
    std::string name;
    for (int i = 0x20; i < 0x34; i++) name += (char)std::toupper(h[i]);
    while (!name.empty() && (name.back() == ' ' || name.back() == '\0')) name.pop_back();
    if (name.rfind("POKEMON STADIUM 2", 0) == 0) r.game_id = "pokestadium2";
    else if (name.rfind("POKEMON STADIUM", 0) == 0) r.game_id = "pokestadium";
    if (r.game_id.empty()) return r;
    std::string region;
    switch (h[0x3E]) {
    case 'E': region = "USA"; break;
    case 'J': region = "Japan"; break;
    case 'P': case 'X': case 'Y': region = "Europe"; break;
    case 'D': region = "Germany"; break;
    case 'F': region = "France"; break;
    case 'I': region = "Italy"; break;
    case 'S': region = "Spain"; break;
    case 'U': region = "Australia"; break;
    default: break;
    }
    r.detail = join({region, revision(h[0x3F]), order});
    return r;
}

RomEntry identify_rom(const fs::path& file, const std::string& rel, const std::vector<CatalogGame>& catalog,
                      const std::atomic<bool>* cancel) {
    RomEntry e;
    e.path = rel;
    std::error_code ec;
    e.size = fs::file_size(file, ec);
    if (ec) {
        e.problem = "unreadable";
        return e;
    }
    if (e.size > kMaxRomFile) {
        e.problem = "too big";
        return e;
    }
    bool ok = false;
    const std::vector<uint8_t> bytes = platform::read_bytes(file, &ok);
    if (!ok || bytes.size() != e.size) {
        e.problem = "unreadable";
        return e;
    }
    if (cancel && cancel->load()) {
        e.problem = "cancelled";
        return e;
    }
    const bool zip = lower(path_utf8(file.extension())) == ".zip";
    if (!zip) {
        e.sha1 = platform::sha1_hex(bytes.data(), bytes.size());
        if (const CatalogGame* g = game_by_rom(catalog, e.sha1, bytes.size())) {
            e.game_id = g->id;
            return e;
        }
        e.sha1.clear();
        const Resemblance r = resemble(bytes.data(), bytes.size());
        e.like = r.game_id;
        e.like_detail = r.detail;
        return e;
    }
    std::vector<platform::ZipEntry> entries;
    if (!platform::zip_entries(bytes, &entries, nullptr)) {
        e.problem = "damaged";
        return e;
    }
    // The dump set's own .zip: known by its hash without unpacking it.
    const std::string zip_sha = platform::sha256_hex(bytes.data(), bytes.size());
    for (const CatalogGame& g : catalog)
        for (const AcceptedRom& a : g.accepted) {
            if (a.zip_sha256.empty() || a.zip_sha256 != zip_sha) continue;
            for (const platform::ZipEntry& z : entries)
                if (z.size == a.rom_size && candidate_name(z.name)) {
                    e.game_id = g.id;
                    e.inner = z.name;
                    e.sha1 = a.rom_sha1;
                    return e;
                }
        }
    bool damaged = false;
    for (const platform::ZipEntry& z : entries) {
        const std::string ln = lower(z.name);
        if (ln.empty() || ln.back() == '/' || !candidate_name(ln) || (ln.size() >= 4 && ln.compare(ln.size() - 4, 4, ".zip") == 0)) continue;
        if (z.size > kMaxRomFile) continue;
        std::vector<uint8_t> rom;
        if (!platform::zip_read(bytes, z, kMaxRomFile, &rom, nullptr, cancel)) {
            if (cancel && cancel->load()) {
                e.problem = "cancelled";
                return e;
            }
            damaged = true;
            continue;
        }
        const std::string sha1 = platform::sha1_hex(rom.data(), rom.size());
        if (const CatalogGame* g = game_by_rom(catalog, sha1, rom.size())) {
            e.game_id = g->id;
            e.inner = z.name;
            e.sha1 = sha1;
            e.like.clear();
            e.like_detail.clear();
            return e;
        }
        if (e.like.empty()) {
            const Resemblance r = resemble(rom.data(), rom.size());
            e.like = r.game_id;
            e.like_detail = r.detail;
        }
    }
    if (damaged && e.like.empty()) e.problem = "damaged";
    return e;
}

std::vector<InstalledGame> carts_from(const fs::path& folder, const std::vector<RomEntry>& files,
                                      const std::vector<CatalogGame>& catalog, bool folder_missing,
                                      std::vector<std::string>* duplicates) {
    std::vector<const RomEntry*> sorted;
    for (const RomEntry& f : files)
        if (f.recognised()) sorted.push_back(&f);
    std::sort(sorted.begin(), sorted.end(), [](const RomEntry* a, const RomEntry* b) { return a->path < b->path; });
    std::map<std::string, const RomEntry*> first;
    for (const RomEntry* f : sorted) {
        if (!first.emplace(f->game_id, f).second && duplicates) duplicates->push_back(f->path);
    }
    std::vector<InstalledGame> out;
    for (const CatalogGame& c : catalog) {
        const auto it = first.find(c.id);
        if (it == first.end()) continue;
        InstalledGame g;
        g.game = c;
        g.source.file = folder / path_from_utf8(it->second->path);
        g.source.inner = it->second->inner;
        g.source.sha1 = it->second->sha1;
        g.folder_missing = folder_missing;
        out.push_back(std::move(g));
    }
    return out;
}

bool read_rom(const RomSource& source, std::vector<uint8_t>* out, std::string* err) {
    out->clear();
    if (source.file.empty()) {
        if (err) *err = "no ROM";
        return false;
    }
    if (source.inner.empty()) {
        std::error_code ec;
        const uint64_t size = fs::file_size(source.file, ec);
        if (ec || size > kMaxRomFile) {
            if (err) *err = ec ? "cannot read " + path_utf8(source.file) : "the file is too big";
            return false;
        }
        bool ok = false;
        *out = platform::read_bytes(source.file, &ok);
        if (!ok) {
            out->clear();
            if (err) *err = "cannot read " + path_utf8(source.file);
            return false;
        }
    } else {
        std::string why;
        if (!platform::zip_read_file(source.file, source.inner, kMaxRomFile, out, &why)) {
            if (err) *err = path_utf8(source.file) + ": " + why;
            return false;
        }
    }
    if (!source.sha1.empty() && platform::sha1_hex(out->data(), out->size()) != source.sha1) {
        out->clear();
        if (err) *err = path_utf8(source.file) + " changed since it was scanned";
        return false;
    }
    return true;
}

bool list_rom_files(const fs::path& folder, std::vector<RomFileStamp>* out, const std::atomic<bool>* cancel) {
    out->clear();
    std::error_code ec;
    if (folder.empty() || !fs::is_directory(folder, ec)) return false;
    fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec);
    if (ec) return false;
    for (; it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) break;
        if (cancel && cancel->load()) break;
        const fs::directory_entry& d = *it;
        std::error_code e2;
        if (d.is_directory(e2)) {
            if (it.depth() >= kRomFolderDepth) it.disable_recursion_pending();
            continue;
        }
        if (!d.is_regular_file(e2) || !rom_candidate(d.path())) continue;
        RomFileStamp s;
        s.path = path_utf8(d.path().lexically_relative(folder));
        s.size = d.file_size(e2);
        if (e2) continue;
        const auto t = d.last_write_time(e2);
        if (e2) continue;
        s.mtime = std::to_string((long long)t.time_since_epoch().count());
        out->push_back(std::move(s));
        if (out->size() >= 100000) break;
    }
    std::sort(out->begin(), out->end(), [](const RomFileStamp& a, const RomFileStamp& b) { return a.path < b.path; });
    // The folder may have gone while it was listed.
    return fs::is_directory(folder, ec);
}

// --- the worker ---------------------------------------------------------------

RomScanner::RomScanner(std::vector<CatalogGame> catalog, Commit on_commit, double watch_seconds)
    : m_catalog(std::move(catalog)), m_commit(std::move(on_commit)), m_watch(watch_seconds) {
    m_thread = std::thread([this] { run(); });
}

RomScanner::~RomScanner() {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stop = true;
        m_cancel = true;
    }
    m_cv.notify_all();
    if (m_thread.joinable()) m_thread.join();
}

void RomScanner::start(const std::string& folder, std::vector<RomEntry> cached, bool scanned) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_view.folder = folder;
        m_view.files = std::move(cached);
        m_listing.clear();
        for (const RomEntry& e : m_view.files) {
            m_listing.push_back(RomFileStamp{e.path, e.size, e.mtime});
            if (e.problem.empty()) m_cache[folder + "|" + e.path + "|" + std::to_string(e.size) + "|" + e.mtime] = e;
        }
        std::sort(m_listing.begin(), m_listing.end(), [](const RomFileStamp& a, const RomFileStamp& b) { return a.path < b.path; });
        m_retry = false;
        m_known = scanned;
        m_kick = true;
        changed();
    }
    m_cv.notify_all();
}

void RomScanner::choose(const std::string& folder) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_pending = folder;
        m_have_pending = true;
        m_cancel = true; // whatever runs now gives way
    }
    m_cv.notify_all();
}

void RomScanner::cancel() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_have_pending) {
        m_have_pending = false;
        changed();
    }
    if (m_view.scanning && m_view.chosen) m_cancel = true;
}

RomFolderView RomScanner::view() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_view;
}

void RomScanner::run() {
    std::unique_lock<std::mutex> lock(m_mutex);
    while (!m_stop) {
        if (!m_have_pending && !m_kick)
            m_cv.wait_for(lock, std::chrono::duration<double>(m_watch), [&] { return m_stop.load() || m_have_pending || m_kick; });
        m_kick = false;
        if (m_stop) break;
        if (m_have_pending) {
            const std::string folder = m_pending;
            m_have_pending = false;
            m_cancel = false;
            m_view.scanning = true;
            m_view.chosen = true;
            m_view.scan_folder = folder;
            m_view.seen = m_view.total = 0;
            m_view.found.clear();
            changed();
            lock.unlock();
            std::vector<RomFileStamp> files;
            const bool there = list_rom_files(path_from_utf8(folder), &files, &m_cancel);
            bool done = false;
            if (!there) PV_LOG("ROMs folder %s: not there", folder.c_str());
            else if (!m_cancel) done = scan(folder, true, files);
            if (!done) PV_LOG("ROMs folder %s: scan %s", folder.c_str(), m_cancel ? "cancelled, the previous folder stays" : "not finished");
            lock.lock();
            m_cancel = false;
            m_view.scanning = false;
            m_view.chosen = false;
            m_view.found.clear();
            changed();
            continue;
        }
        const std::string folder = m_view.folder;
        if (folder.empty()) continue;
        lock.unlock();
        std::vector<RomFileStamp> files;
        const bool there = list_rom_files(path_from_utf8(folder), &files, &m_stop);
        lock.lock();
        if (m_stop || m_have_pending || folder != m_view.folder) continue;
        if (!there) {
            if (!m_view.missing) {
                m_view.missing = true;
                changed();
                PV_LOG("ROMs folder %s: not found (its cartridges are greyed)", folder.c_str());
            }
            continue;
        }
        if (m_view.missing) {
            m_view.missing = false;
            changed();
            PV_LOG("ROMs folder %s: back", folder.c_str());
        }
        if (files == m_listing && !m_retry) continue;
        m_cancel = false;
        m_view.scanning = true;
        m_view.chosen = false;
        m_view.scan_folder = folder;
        m_view.seen = 0;
        m_view.total = (int)files.size();
        changed();
        lock.unlock();
        scan(folder, false, files);
        lock.lock();
        m_view.scanning = false;
        changed();
    }
}

bool RomScanner::scan(const std::string& folder, bool chosen, const std::vector<RomFileStamp>& files) {
    std::vector<RomEntry> out;
    bool retry = false;
    const fs::path root = path_from_utf8(folder);
    const auto started = std::chrono::steady_clock::now();
    int read = 0;
    for (size_t i = 0; i < files.size(); i++) {
        if (m_stop || m_cancel) return false;
        const RomFileStamp& f = files[i];
        const std::string key = folder + "|" + f.path + "|" + std::to_string(f.size) + "|" + f.mtime;
        RomEntry e;
        bool cached = false;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            const auto it = m_cache.find(key);
            if (it != m_cache.end()) e = it->second, cached = true;
        }
        if (!cached) {
            e = identify_rom(root / path_from_utf8(f.path), f.path, m_catalog, &m_cancel);
            if (e.problem == "cancelled") return false;
            e.size = f.size;
            e.mtime = f.mtime;
            read++;
            if (e.problem == "unreadable") retry = true; // perhaps still being copied: look again
            else {
                std::lock_guard<std::mutex> lock(m_mutex);
                m_cache[key] = e;
            }
        }
        out.push_back(e);
        std::lock_guard<std::mutex> lock(m_mutex);
        m_view.seen = (int)i + 1;
        m_view.total = (int)files.size();
        if (chosen && e.recognised()) m_view.found.push_back(e);
        changed();
    }
    std::set<std::string> before, after;
    std::vector<std::string> arrived;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_stop || m_cancel) return false;
        const bool same = m_view.folder == folder && m_known; // the first look at a folder brings nothing "new"
        for (const RomEntry& e : m_view.files)
            if (e.recognised()) before.insert(e.game_id);
        for (const RomEntry& e : out)
            if (e.recognised() && after.insert(e.game_id).second && same && !before.count(e.game_id)) arrived.push_back(e.game_id);
        m_view.folder = folder;
        m_view.files = out;
        m_view.missing = false;
        m_listing = files;
        m_retry = retry;
        m_known = true;
        if (!chosen && !arrived.empty()) {
            m_view.arrived = arrived;
            m_view.arrived_seq++;
        }
        changed();
    }
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    PV_LOG("ROMs folder %s: %zu file(s), %zu game(s), %d read in %.1f s", folder.c_str(), files.size(), after.size(), read, took);
    if (m_commit) m_commit(folder, out);
    return true;
}

} // namespace pv::app
