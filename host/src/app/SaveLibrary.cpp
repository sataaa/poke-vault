#include "SaveLibrary.hpp"

#include <algorithm>
#include <set>

#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "Json.hpp"

namespace pv::app {

using platform::path_from_utf8;
using platform::path_utf8;

SaveLibrary::SaveLibrary(DataPaths paths) : m_paths(std::move(paths)) {}

fs::path rtc_companion(const fs::path& save_file) {
    fs::path p = save_file;
    p.replace_extension(".rtc");
    return p;
}

namespace {
// Copies an existing file atomically; true when `from` does not exist.
bool copy_if_present(const fs::path& from, const fs::path& to, std::string* err) {
    std::error_code ec;
    if (!fs::is_regular_file(from, ec)) return true;
    bool ok = false;
    std::vector<uint8_t> data = platform::read_bytes(from, &ok);
    if (!ok) {
        if (err) *err = "cannot read " + path_utf8(from);
        return false;
    }
    return platform::write_file_atomic(to, data.data(), data.size(), err);
}
} // namespace

std::vector<fs::path> SaveLibrary::load(std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<fs::path> quarantined;
    m_saves.clear();
    m_cartridges.clear();
    m_locks.clear();
    m_installed.clear();
    std::error_code ec;
    if (!fs::exists(m_paths.library(), ec)) return quarantined;
    std::string perr;
    Json j = Json::parse(platform::read_text(m_paths.library()), &perr);
    if (!perr.empty()) {
        // Keep the unreadable file for inspection and start a new index.
        fs::path aside = m_paths.library();
        aside += ".broken-" + platform::timestamp_compact();
        fs::rename(m_paths.library(), aside, ec);
        if (err) *err = "library.json unreadable (" + perr + "), moved to " + path_utf8(aside);
        return quarantined;
    }
    for (const Json& s : j["saves"].items()) {
        SaveRecord r;
        r.id = s["id"].as_string();
        r.game_id = s["gameId"].as_string();
        r.file = s["file"].as_string();
        r.last_played = s["lastPlayed"].as_string();
        r.created = s["created"].as_string("");
        r.imported_from = s["importedFrom"].as_string("");
        r.deleted = s["deleted"].as_bool(false);
        r.deleted_at = s["deletedAt"].as_string("");
        if (r.id.empty() || r.game_id.empty() || r.file.empty()) continue;
        m_saves[r.id] = r;
    }
    for (const auto& kv : j["cartridges"].members()) {
        if (!kv.second.is_string()) continue;
        auto it = m_saves.find(kv.second.as_string());
        // A cartridge only ever holds a live save of its own game.
        if (it != m_saves.end() && !it->second.deleted && it->second.game_id == kv.first)
            m_cartridges[kv.first] = it->second.id;
    }
    for (const Json& g : j["installed"].items()) {
        if (g["id"].is_string()) m_installed.push_back(g["id"].as_string());
    }
    // Stale locks: the previous host ended while a game held these saves.
    for (const auto& kv : j["locks"].members()) {
        std::string save_id = kv.first;
        std::string instance = kv.second["instanceId"].as_string();
        fs::path working = path_from_utf8(kv.second["working"].as_string());
        std::string qerr;
        fs::path q = quarantine_locked(save_id, instance, working, &qerr);
        if (!q.empty()) quarantined.push_back(q);
        PV_LOG("stale lock on save '%s' (instance %s): working copy %s", save_id.c_str(), instance.c_str(),
               q.empty() ? (qerr.empty() ? "absent" : qerr.c_str()) : ("quarantined at " + path_utf8(q)).c_str());
    }
    if (j["locks"].size() > 0) persist_locked();
    touch();
    return quarantined;
}

void SaveLibrary::set_installed(const std::vector<InstalledGame>& games) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_installed.clear();
    for (const InstalledGame& g : games) {
        m_installed.push_back(g.game.id);
        if (m_cartridges.count(g.game.id)) continue;
        // A cartridge always holds one save; the first one is named after the game.
        auto it = m_saves.find(g.game.id);
        if (it != m_saves.end() && !it->second.deleted && it->second.game_id == g.game.id) {
            m_cartridges[g.game.id] = it->second.id;
            continue;
        }
        SaveRecord r;
        r.id = it == m_saves.end() ? g.game.id : next_id_locked(g.game.id);
        r.game_id = g.game.id;
        r.file = r.id + ".sav";
        r.created = platform::timestamp_human();
        m_saves[r.id] = r;
        m_cartridges[g.game.id] = r.id;
    }
    persist_locked();
    touch();
}

std::string SaveLibrary::cartridge_save(const std::string& game_id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_cartridges.find(game_id);
    return it == m_cartridges.end() ? std::string() : it->second;
}

std::optional<SaveRecord> SaveLibrary::record(const std::string& save_id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end()) return std::nullopt;
    return it->second;
}

fs::path SaveLibrary::canonical_path(const std::string& save_id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end()) return fs::path();
    return canonical_locked(it->second);
}

fs::path SaveLibrary::canonical_locked(const SaveRecord& r) const { return m_paths.saves() / path_from_utf8(r.file); }

bool SaveLibrary::has_save_data(const std::string& save_id) const {
    fs::path p = canonical_path(save_id);
    std::error_code ec;
    return !p.empty() && fs::is_regular_file(p, ec) && fs::file_size(p, ec) > 0;
}

bool SaveLibrary::acquire(const std::string& save_id, const std::string& instance_id, const fs::path& working) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end() || it->second.deleted || m_locks.count(save_id)) return false;
    m_locks[save_id] = SaveLock{instance_id, path_utf8(working)};
    persist_locked();
    return true;
}

void SaveLibrary::release(const std::string& save_id) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_locks.erase(save_id)) persist_locked();
}

bool SaveLibrary::is_locked(const std::string& save_id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_locks.count(save_id) > 0;
}

bool SaveLibrary::prepare_working_copy(const std::string& save_id, const fs::path& working, std::string* err) {
    fs::path canonical = canonical_path(save_id);
    if (canonical.empty()) {
        if (err) *err = "no save record '" + save_id + "'";
        return false;
    }
    std::error_code ec;
    fs::create_directories(working.parent_path(), ec);
    fs::remove(working, ec);
    fs::remove(rtc_companion(working), ec);
    if (!fs::exists(canonical, ec)) return true; // fresh start: the game creates its save on first write
    bool ok = false;
    std::vector<uint8_t> data = platform::read_bytes(canonical, &ok);
    if (!ok) {
        if (err) *err = "cannot read " + path_utf8(canonical);
        return false;
    }
    if (!platform::write_file_atomic(working, data.data(), data.size(), err)) return false;
    // Carts with a clock (Gold, Silver, Crystal) keep it beside the save.
    return copy_if_present(rtc_companion(canonical), rtc_companion(working), err);
}

bool SaveLibrary::differs_from_canonical(const std::string& save_id, const fs::path& working) const {
    std::error_code ec;
    if (!fs::is_regular_file(working, ec)) return false;
    bool ok_w = false, ok_c = false;
    std::vector<uint8_t> w = platform::read_bytes(working, &ok_w);
    std::vector<uint8_t> c = platform::read_bytes(canonical_path(save_id), &ok_c);
    return !ok_c || w != c;
}

bool SaveLibrary::commit(const std::string& save_id, const fs::path& working, std::string* err) {
    fs::path canonical = canonical_path(save_id);
    if (canonical.empty()) {
        if (err) *err = "no save record '" + save_id + "'";
        return false;
    }
    std::error_code ec;
    if (!fs::is_regular_file(working, ec)) {
        // The game never wrote a save in this session: nothing to commit.
        return true;
    }
    bool ok = false;
    std::vector<uint8_t> data = platform::read_bytes(working, &ok);
    if (!ok || data.empty()) {
        if (err) *err = "cannot read the working copy " + path_utf8(working);
        return false;
    }
    if (!platform::write_file_atomic(canonical, data.data(), data.size(), err)) return false;
    if (!copy_if_present(rtc_companion(working), rtc_companion(canonical), err)) return false;
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it != m_saves.end()) it->second.last_played = platform::timestamp_human();
    persist_locked();
    touch();
    return true;
}

fs::path SaveLibrary::saves_folder() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_paths.saves();
}

bool SaveLibrary::move_saves(const fs::path& new_dir_in, const std::function<bool()>& store_choice, SavesMove* out,
                             std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    *out = SavesMove();
    auto fail = [&](const std::string& why) {
        if (err) *err = why;
        return false;
    };
    if (!m_locks.empty()) {
        out->busy = true;
        return fail("a game is using a save");
    }
    const fs::path old_dir = m_paths.saves();
    const fs::path new_dir = new_dir_in.lexically_normal();
    if (!new_dir.is_absolute()) return fail("not a full path: " + path_utf8(new_dir));
    std::error_code ec;
    fs::create_directories(new_dir, ec);
    if (!fs::is_directory(new_dir, ec)) return fail("cannot create " + path_utf8(new_dir));
    if (fs::is_directory(old_dir, ec) && fs::equivalent(old_dir, new_dir, ec)) {
        out->same_folder = true;
        return true;
    }

    std::set<std::string> names; // every save file name the library knows
    for (const auto& [id, rec] : m_saves)
        if (!rec.file.empty()) names.insert(rec.file);

    struct Item {
        fs::path src, dst, staged, backup;
        bool has_src = false, placed = false, is_backup = false, is_clock = false;
    };
    std::vector<Item> items;
    auto add_item = [&](const fs::path& rel, bool is_backup) {
        Item it;
        it.src = old_dir / rel;
        it.dst = new_dir / rel;
        it.staged = it.dst;
        it.staged += ".moving";
        it.has_src = fs::is_regular_file(it.src, ec);
        it.is_backup = is_backup;
        items.push_back(std::move(it));
    };
    for (const std::string& n : names) {
        add_item(path_from_utf8(n), false);
        // A cart's clock (<save stem>.rtc) moves with its save, when it has one.
        const fs::path rtc = rtc_companion(path_from_utf8(n));
        if (fs::is_regular_file(old_dir / rtc, ec)) {
            add_item(rtc, false);
            items.back().is_clock = true;
        }
    }
    // The backups travel with the saves, so a moved folder keeps its history.
    const fs::path old_backups = old_dir / "backups";
    std::vector<fs::path> old_backup_dirs;
    if (fs::is_directory(old_backups, ec)) {
        for (auto e = fs::recursive_directory_iterator(old_backups, ec); !ec && e != fs::recursive_directory_iterator();
             e.increment(ec)) {
            std::error_code e2;
            if (e->is_directory(e2)) old_backup_dirs.push_back(e->path());
            else if (e->is_regular_file(e2)) add_item(fs::path("backups") / e->path().lexically_relative(old_backups), true);
        }
        ec.clear();
        old_backup_dirs.push_back(old_backups);
    }
    // Puts the new folder back as it was found: placed copies removed, backups renamed back.
    auto undo = [&]() {
        std::error_code e;
        for (Item& it : items) {
            if (it.placed) fs::remove(it.dst, e);
            fs::remove(it.staged, e);
            if (!it.backup.empty()) fs::rename(it.backup, it.dst, e);
        }
    };

    // 1. Copy each save next to its destination and check the copy.
    for (Item& it : items) {
        if (!it.has_src) continue;
        bool ok = false;
        std::vector<uint8_t> data = platform::read_bytes(it.src, &ok);
        std::string e;
        if (!ok) {
            undo();
            return fail("cannot read " + path_utf8(it.src));
        }
        if (!platform::write_file_atomic(it.staged, data.data(), data.size(), &e) ||
            platform::read_bytes(it.staged, &ok) != data || !ok) {
            undo();
            return fail("cannot write " + path_utf8(it.staged) + (e.empty() ? "" : " (" + e + ")"));
        }
    }
    // 2. Files already there with the same names become backups. Every one is
    //    renamed, even where we have no save to bring, so that afterwards the new
    //    folder holds exactly the saves the player had.
    const std::string stamp = platform::timestamp_compact();
    for (Item& it : items) {
        if (!fs::exists(it.dst, ec)) continue;
        const std::string stem = path_utf8(it.dst.stem()), ext = path_utf8(it.dst.extension());
        const fs::path dir = it.dst.parent_path();
        fs::path b = dir / path_from_utf8(stem + ".backup-" + stamp + ext);
        for (int k = 2; fs::exists(b, ec); k++)
            b = dir / path_from_utf8(stem + ".backup-" + stamp + "-" + std::to_string(k) + ext);
        fs::rename(it.dst, b, ec);
        if (ec) {
            undo();
            return fail("cannot rename " + path_utf8(it.dst) + " (" + ec.message() + ")");
        }
        it.backup = b;
    }
    // 3. The copies take their final names.
    for (Item& it : items) {
        if (!it.has_src) continue;
        fs::rename(it.staged, it.dst, ec);
        if (ec) {
            undo();
            return fail("cannot rename " + path_utf8(it.staged) + " (" + ec.message() + ")");
        }
        it.placed = true;
    }
    // 4. Switch over and record the choice; until that is stored the old folder stays in charge.
    const fs::path previous_choice = m_paths.saves_dir;
    m_paths.saves_dir = new_dir;
    if (store_choice && !store_choice()) {
        m_paths.saves_dir = previous_choice;
        undo();
        return fail("cannot store the new saves folder in config.json");
    }
    // 5. The originals go last.
    for (Item& it : items) {
        if (!it.has_src) continue;
        if (!it.is_clock) (it.is_backup ? out->moved_backups : out->moved)++;
        fs::remove(it.src, ec);
        if (ec) out->left_behind.push_back(it.src);
    }
    // Empty backup folders left in the old place go too, deepest first.
    std::sort(old_backup_dirs.begin(), old_backup_dirs.end(),
              [](const fs::path& a, const fs::path& b) { return a.native().size() > b.native().size(); });
    for (const fs::path& d : old_backup_dirs) fs::remove(d, ec); // only removes empty folders
    for (const Item& it : items)
        if (!it.backup.empty()) out->backups.push_back(it.backup);
    touch();
    PV_LOG("saves folder moved from %s to %s: %d save(s), %d backup file(s), %zu renamed",
           path_utf8(old_dir).c_str(), path_utf8(new_dir).c_str(), out->moved, out->moved_backups,
           out->backups.size());
    return true;
}

fs::path SaveLibrary::quarantine(const std::string& save_id, const std::string& instance_id, const fs::path& working,
                                 std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    return quarantine_locked(save_id, instance_id, working, err);
}

fs::path SaveLibrary::quarantine_locked(const std::string& save_id, const std::string& instance_id,
                                        const fs::path& working, std::string* err) {
    std::error_code ec;
    if (working.empty() || !fs::is_regular_file(working, ec)) return fs::path();
    fs::path dir = m_paths.quarantine() / path_from_utf8(instance_id + "-" + platform::timestamp_compact());
    for (int n = 2; fs::exists(dir, ec); n++)
        dir = m_paths.quarantine() /
              path_from_utf8(instance_id + "-" + platform::timestamp_compact() + "-" + std::to_string(n));
    fs::create_directories(dir, ec);
    fs::path dst = dir / working.filename();
    fs::rename(working, dst, ec);
    if (ec) {
        // Different volume or locked file: copy, then leave the original in place.
        ec.clear();
        fs::copy_file(working, dst, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            if (err) *err = "cannot quarantine " + path_utf8(working) + ": " + ec.message();
            return fs::path();
        }
    }
    // The clock goes with its save; a failure here leaves the save quarantined anyway.
    const fs::path rtc = rtc_companion(working);
    if (fs::is_regular_file(rtc, ec)) {
        const fs::path rtc_dst = dir / rtc.filename();
        fs::rename(rtc, rtc_dst, ec);
        if (ec) {
            ec.clear();
            fs::copy_file(rtc, rtc_dst, fs::copy_options::overwrite_existing, ec);
        }
    }
    std::string note = "save=" + save_id + "\ninstance=" + instance_id + "\nquarantined=" +
                       platform::timestamp_human() + "\n";
    platform::write_text_atomic(dir / "INFO.txt", note);
    touch();
    return dst;
}

// ---------------------------------------------------------------------------
// many saves per game
// ---------------------------------------------------------------------------

namespace {

// "<gameId>" sorts first, then "<gameId>-2", "<gameId>-3"... by number.
long id_number(const std::string& id, const std::string& game_id) {
    if (id == game_id) return 1;
    if (id.size() > game_id.size() + 1 && id.compare(0, game_id.size(), game_id) == 0 && id[game_id.size()] == '-') {
        const std::string n = id.substr(game_id.size() + 1);
        if (!n.empty() && n.size() < 9 && std::all_of(n.begin(), n.end(), [](char c) { return c >= '0' && c <= '9'; }))
            return std::stol(n);
    }
    return 1L << 30;
}

void sort_saves(std::vector<SaveRecord>& v) {
    std::sort(v.begin(), v.end(), [](const SaveRecord& a, const SaveRecord& b) {
        const long na = id_number(a.id, a.game_id), nb = id_number(b.id, b.game_id);
        return na != nb ? na < nb : a.id < b.id;
    });
}

// A backup file name: "YYYYMMDD-HHMMSS.sav" or "YYYYMMDD-HHMMSS-<k>.sav".
struct BackupName {
    std::string stamp;
    int k = 1;
    bool operator<(const BackupName& o) const { return stamp != o.stamp ? stamp < o.stamp : k < o.k; }
};

bool parse_backup_name(const std::string& name, BackupName* out) {
    auto digits = [](const std::string& s, size_t from, size_t n) {
        if (s.size() < from + n) return false;
        for (size_t i = from; i < from + n; i++)
            if (s[i] < '0' || s[i] > '9') return false;
        return true;
    };
    if (name.size() < 19 || name.compare(name.size() - 4, 4, ".sav") != 0) return false;
    if (!digits(name, 0, 8) || name[8] != '-' || !digits(name, 9, 6)) return false;
    const std::string rest = name.substr(15, name.size() - 4 - 15);
    out->stamp = name.substr(0, 15);
    out->k = 1;
    if (rest.empty()) return true;
    if (rest[0] != '-' || rest.size() < 2 || rest.size() > 6 || !digits(rest, 1, rest.size() - 1)) return false;
    out->k = std::stoi(rest.substr(1));
    return out->k >= 2;
}

std::string backup_file_name(const BackupName& b) {
    return b.stamp + (b.k > 1 ? "-" + std::to_string(b.k) : std::string()) + ".sav";
}

struct BackupFile {
    BackupName name;
    fs::path path;
};

// Backups in `dir`, oldest first. Files that do not look like backups are left alone.
std::vector<BackupFile> scan_backups(const fs::path& dir) {
    std::vector<BackupFile> out;
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return out;
    for (auto e = fs::directory_iterator(dir, ec); !ec && e != fs::directory_iterator(); e.increment(ec)) {
        std::error_code e2;
        if (!e->is_regular_file(e2)) continue;
        BackupFile b;
        if (!parse_backup_name(path_utf8(e->path().filename()), &b.name)) continue;
        b.path = e->path();
        out.push_back(std::move(b));
    }
    std::sort(out.begin(), out.end(), [](const BackupFile& a, const BackupFile& b) { return a.name < b.name; });
    return out;
}

std::string human_stamp(const std::string& s) { // "YYYYMMDD-HHMMSS" -> "YYYY-MM-DD HH:MM:SS"
    if (s.size() != 15) return s;
    return s.substr(0, 4) + "-" + s.substr(4, 2) + "-" + s.substr(6, 2) + " " + s.substr(9, 2) + ":" +
           s.substr(11, 2) + ":" + s.substr(13, 2);
}

// The set-aside copy in a quarantine folder: the .sav file, else any file but INFO.txt.
fs::path set_aside_file(const fs::path& dir) {
    fs::path any;
    std::error_code ec;
    for (auto f = fs::directory_iterator(dir, ec); !ec && f != fs::directory_iterator(); f.increment(ec)) {
        std::error_code e3;
        if (!f->is_regular_file(e3) || f->path().filename() == "INFO.txt") continue;
        if (f->path().extension() == ".sav") return f->path();
        if (any.empty() || f->path() < any) any = f->path();
    }
    return any;
}

std::string info_value(const std::string& text, const std::string& key) {
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(pos, end - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.compare(0, key.size() + 1, key + "=") == 0) return line.substr(key.size() + 1);
        pos = end + 1;
    }
    return std::string();
}

} // namespace

SaveSummary SaveLibrary::summarize(const std::string& save_id) const {
    const fs::path p = canonical_path(save_id);
    return p.empty() ? SaveSummary() : summarize_file(p);
}

SaveSummary summarize_file(const fs::path& p) {
    SaveSummary s;
    std::error_code ec;
    if (p.empty() || !fs::is_regular_file(p, ec) || fs::file_size(p, ec) == 0) return s;
    bool ok = false;
    std::vector<uint8_t> data = platform::read_bytes(p, &ok);
    if (!ok || data.empty() || gen1::is_blank(data)) return s; // blank RAM: nothing saved yet
    s.has_data = true;
    s.valid = gen1::parse(data, &s.info);
    return s;
}

std::vector<SaveRecord> SaveLibrary::saves_for_game(const std::string& game_id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<SaveRecord> out;
    for (const auto& [id, r] : m_saves)
        if (r.game_id == game_id && !r.deleted) out.push_back(r);
    sort_saves(out);
    return out;
}

std::vector<SaveRecord> SaveLibrary::deleted_saves(const std::string& game_id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<SaveRecord> out;
    for (const auto& [id, r] : m_saves)
        if (r.game_id == game_id && r.deleted && !scan_backups(backups_dir_locked(id)).empty()) out.push_back(r);
    sort_saves(out);
    return out;
}

fs::path SaveLibrary::backups_dir(const std::string& save_id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return backups_dir_locked(save_id);
}

fs::path SaveLibrary::backups_dir_locked(const std::string& save_id) const {
    return m_paths.saves() / "backups" / path_from_utf8(save_id);
}

std::string SaveLibrary::next_id_locked(const std::string& game_id) const {
    std::error_code ec;
    for (int n = 2;; n++) {
        const std::string id = game_id + "-" + std::to_string(n);
        if (m_saves.count(id)) continue;
        // Never reuse a name that still has a file or backups on disk.
        if (fs::exists(m_paths.saves() / path_from_utf8(id + ".sav"), ec)) continue;
        if (fs::exists(backups_dir_locked(id), ec)) continue;
        return id;
    }
}

bool SaveLibrary::in_cartridge_locked(const std::string& save_id) const {
    for (const auto& kv : m_cartridges)
        if (kv.second == save_id) return true;
    return false;
}

SaveEdit SaveLibrary::add_save_locked(const std::string& game_id, const std::vector<uint8_t>* data,
                                      const std::string& imported_from, bool into_cartridge, std::string* new_id,
                                      std::string* err) {
    if (into_cartridge) {
        auto cur = m_cartridges.find(game_id);
        if (cur != m_cartridges.end() && m_locks.count(cur->second)) return SaveEdit::Locked;
    }
    SaveRecord r;
    r.id = next_id_locked(game_id);
    r.game_id = game_id;
    r.file = r.id + ".sav";
    r.created = platform::timestamp_human();
    r.imported_from = imported_from;
    if (data && !platform::write_file_atomic(canonical_locked(r), data->data(), data->size(), err))
        return SaveEdit::WriteFailed;
    const auto prev_cart = m_cartridges.find(game_id);
    const std::string prev = prev_cart != m_cartridges.end() ? prev_cart->second : std::string();
    m_saves[r.id] = r;
    if (into_cartridge) m_cartridges[game_id] = r.id;
    if (!persist_locked(err)) {
        // Put everything back: the new file goes, the cartridge keeps its save.
        m_saves.erase(r.id);
        if (into_cartridge) {
            if (prev.empty()) m_cartridges.erase(game_id);
            else m_cartridges[game_id] = prev;
        }
        std::error_code ec;
        if (data) fs::remove(canonical_locked(r), ec);
        return SaveEdit::WriteFailed;
    }
    touch();
    if (new_id) *new_id = r.id;
    PV_LOG("new save '%s' for %s%s%s", r.id.c_str(), game_id.c_str(),
           imported_from.empty() ? "" : (" imported from " + imported_from).c_str(),
           into_cartridge ? ", now in the cartridge" : "");
    return SaveEdit::Ok;
}

SaveEdit SaveLibrary::create_save(const std::string& game_id, std::string* new_id, std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    return add_save_locked(game_id, nullptr, "", true, new_id, err);
}

SaveEdit SaveLibrary::import_save(const std::string& game_id, const fs::path& file, std::string* new_id,
                                  std::string* err) {
    std::error_code ec;
    if (!fs::is_regular_file(file, ec)) {
        if (err) *err = "cannot read " + path_utf8(file);
        return SaveEdit::Unreadable;
    }
    const auto size = fs::file_size(file, ec);
    if (ec) {
        if (err) *err = "cannot read " + path_utf8(file);
        return SaveEdit::Unreadable;
    }
    if (size != gen1::kSramSize) { // checked before reading: a wrong file may be huge
        if (err) *err = std::to_string(size) + " bytes, expected " + std::to_string(gen1::kSramSize);
        return SaveEdit::WrongSize;
    }
    bool ok = false;
    std::vector<uint8_t> data = platform::read_bytes(file, &ok);
    if (!ok) {
        if (err) *err = "cannot read " + path_utf8(file);
        return SaveEdit::Unreadable;
    }
    switch (gen1::check(data)) {
    case gen1::Check::WrongSize:
        if (err) *err = std::to_string(data.size()) + " bytes, expected " + std::to_string(gen1::kSramSize);
        return SaveEdit::WrongSize;
    case gen1::Check::BadChecksum:
        if (err) *err = "checksum mismatch";
        return SaveEdit::BadChecksum;
    case gen1::Check::Ok: break;
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    return add_save_locked(game_id, &data, path_utf8(file.filename()), true, new_id, err);
}

SaveEdit SaveLibrary::export_save(const std::string& save_id, const fs::path& dest, std::string* err) {
    const fs::path p = canonical_path(save_id);
    if (p.empty()) return SaveEdit::NoSuchSave;
    std::error_code ec;
    if (!fs::is_regular_file(p, ec) || fs::file_size(p, ec) == 0) return SaveEdit::NoData;
    bool ok = false;
    std::vector<uint8_t> data = platform::read_bytes(p, &ok);
    if (!ok) {
        if (err) *err = "cannot read " + path_utf8(p);
        return SaveEdit::Unreadable;
    }
    if (!platform::write_file_atomic(dest, data.data(), data.size(), err)) return SaveEdit::WriteFailed;
    PV_LOG("save '%s' exported to %s", save_id.c_str(), path_utf8(dest).c_str());
    return SaveEdit::Ok;
}

SaveEdit SaveLibrary::swap(const std::string& game_id, const std::string& save_id) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end() || it->second.deleted) return SaveEdit::NoSuchSave;
    if (it->second.game_id != game_id) return SaveEdit::WrongGame;
    auto cur = m_cartridges.find(game_id);
    if (m_locks.count(save_id) || (cur != m_cartridges.end() && m_locks.count(cur->second))) return SaveEdit::Locked;
    if (cur != m_cartridges.end() && cur->second == save_id) return SaveEdit::Ok;
    const std::string prev = cur != m_cartridges.end() ? cur->second : std::string();
    m_cartridges[game_id] = save_id;
    if (!persist_locked()) {
        if (prev.empty()) m_cartridges.erase(game_id);
        else m_cartridges[game_id] = prev;
        return SaveEdit::WriteFailed;
    }
    touch();
    PV_LOG("cartridge %s now holds save '%s'", game_id.c_str(), save_id.c_str());
    return SaveEdit::Ok;
}

SaveEdit SaveLibrary::delete_save(const std::string& save_id, std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end() || it->second.deleted) return SaveEdit::NoSuchSave;
    if (m_locks.count(save_id)) return SaveEdit::Locked;
    if (in_cartridge_locked(save_id)) return SaveEdit::InCartridge;
    const fs::path p = canonical_locked(it->second);
    std::error_code ec;
    if (fs::is_regular_file(p, ec)) {
        bool ok = false;
        std::vector<uint8_t> data = platform::read_bytes(p, &ok);
        if (!ok) {
            if (err) *err = "cannot read " + path_utf8(p);
            return SaveEdit::Unreadable;
        }
        // Its current bytes become its newest backup before the file goes.
        if (!data.empty() && !backup_bytes_locked(save_id, data, err)) return SaveEdit::WriteFailed;
    }
    // Recorded as deleted first; the file goes only once that is stored.
    it->second.deleted = true;
    it->second.deleted_at = platform::timestamp_human();
    if (!persist_locked(err)) {
        it->second.deleted = false;
        it->second.deleted_at.clear();
        return SaveEdit::WriteFailed;
    }
    touch();
    fs::remove(p, ec);
    if (ec) PV_LOG("save '%s' deleted, but %s could not be removed: %s", save_id.c_str(), path_utf8(p).c_str(),
                   ec.message().c_str());
    PV_LOG("save '%s' deleted; its backups stay in %s", save_id.c_str(), path_utf8(backups_dir_locked(save_id)).c_str());
    return SaveEdit::Ok;
}

// ---------------------------------------------------------------------------
// backups
// ---------------------------------------------------------------------------

bool SaveLibrary::backup_bytes_locked(const std::string& save_id, const std::vector<uint8_t>& data, std::string* err) {
    const fs::path dir = backups_dir_locked(save_id);
    std::vector<BackupFile> have = scan_backups(dir);
    if (!have.empty()) {
        bool ok = false;
        if (platform::read_bytes(have.back().path, &ok) == data && ok) return true; // already the newest backup
    }
    // Name it after the time, and always after the newest one, even within the
    // same second or if the clock went back.
    BackupName name{platform::timestamp_compact(), 1};
    if (!have.empty() && !(have.back().name < name)) name = BackupName{have.back().name.stamp, have.back().name.k + 1};
    const fs::path target = dir / path_from_utf8(backup_file_name(name));
    if (!platform::write_file_atomic(target, data.data(), data.size(), err)) return false;
    have.push_back(BackupFile{name, target});
    std::error_code ec;
    while ((int)have.size() > kBackupsKept) {
        fs::remove(have.front().path, ec);
        if (ec) PV_LOG("cannot drop old backup %s: %s", path_utf8(have.front().path).c_str(), ec.message().c_str());
        have.erase(have.begin());
    }
    touch();
    return true;
}

bool SaveLibrary::backup_before_session(const std::string& save_id, std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end()) {
        if (err) *err = "no save record '" + save_id + "'";
        return false;
    }
    const fs::path p = canonical_locked(it->second);
    std::error_code ec;
    if (!fs::is_regular_file(p, ec)) return true; // nothing yet: the game starts fresh
    bool ok = false;
    std::vector<uint8_t> data = platform::read_bytes(p, &ok);
    if (!ok) {
        if (err) *err = "cannot read " + path_utf8(p);
        return false;
    }
    if (data.empty()) return true;
    return backup_bytes_locked(save_id, data, err);
}

std::vector<BackupInfo> SaveLibrary::list_backups(const std::string& save_id) const {
    std::vector<BackupFile> files;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        files = scan_backups(backups_dir_locked(save_id));
    }
    std::vector<BackupInfo> out;
    for (auto it = files.rbegin(); it != files.rend(); ++it) out.push_back(BackupInfo{it->path, human_stamp(it->name.stamp)});
    return out;
}

SaveEdit SaveLibrary::restore_backup(const std::string& save_id, const fs::path& backup, std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end() || it->second.deleted) return SaveEdit::NoSuchSave;
    if (m_locks.count(save_id)) return SaveEdit::Locked;
    // Read the backup first: backing up the current save may drop the oldest one.
    bool ok = false;
    std::vector<uint8_t> restored = platform::read_bytes(backup, &ok);
    if (!ok || restored.empty()) {
        if (err) *err = "cannot read " + path_utf8(backup);
        return SaveEdit::Unreadable;
    }
    const fs::path p = canonical_locked(it->second);
    std::error_code ec;
    if (fs::is_regular_file(p, ec)) {
        std::vector<uint8_t> current = platform::read_bytes(p, &ok);
        if (!ok) {
            if (err) *err = "cannot read " + path_utf8(p);
            return SaveEdit::Unreadable;
        }
        // So the restore can itself be undone.
        if (!current.empty() && !backup_bytes_locked(save_id, current, err)) return SaveEdit::WriteFailed;
    }
    if (!platform::write_file_atomic(p, restored.data(), restored.size(), err)) return SaveEdit::WriteFailed;
    touch();
    PV_LOG("save '%s' restored from %s", save_id.c_str(), path_utf8(backup).c_str());
    return SaveEdit::Ok;
}

SaveEdit SaveLibrary::restore_deleted(const std::string& save_id, const fs::path& backup, std::string* new_id,
                                      std::string* err) {
    bool ok = false;
    std::vector<uint8_t> data = platform::read_bytes(backup, &ok);
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end()) return SaveEdit::NoSuchSave;
    if (!ok || data.empty()) {
        if (err) *err = "cannot read " + path_utf8(backup);
        return SaveEdit::Unreadable;
    }
    return add_save_locked(it->second.game_id, &data, "", false, new_id, err);
}

// ---------------------------------------------------------------------------
// set-aside copies
// ---------------------------------------------------------------------------

std::vector<QuarantinedCopy> SaveLibrary::list_quarantined(const std::string& game_id) const {
    std::vector<QuarantinedCopy> out;
    std::error_code ec;
    const fs::path root = m_paths.quarantine();
    if (!fs::is_directory(root, ec)) return out;
    for (auto e = fs::directory_iterator(root, ec); !ec && e != fs::directory_iterator(); e.increment(ec)) {
        std::error_code e2;
        if (!e->is_directory(e2)) continue;
        QuarantinedCopy q;
        q.dir = e->path();
        const std::string info = platform::read_text(q.dir / "INFO.txt");
        q.save_id = info_value(info, "save");
        q.when = info_value(info, "quarantined");
        q.file = set_aside_file(q.dir);
        if (q.file.empty()) continue;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            auto r = m_saves.find(q.save_id);
            // The working copy is named <gameId>.sav: the fallback when the record is gone.
            q.game_id = r != m_saves.end() ? r->second.game_id : path_utf8(q.file.stem());
        }
        if (q.game_id == game_id) out.push_back(std::move(q));
    }
    std::sort(out.begin(), out.end(), [](const QuarantinedCopy& a, const QuarantinedCopy& b) {
        return a.when != b.when ? a.when > b.when : a.dir > b.dir;
    });
    return out;
}

SaveEdit SaveLibrary::recover_quarantined(const fs::path& dir, std::string* new_id, std::string* err) {
    std::error_code ec;
    QuarantinedCopy q;
    q.file = set_aside_file(dir);
    bool ok = false;
    std::vector<uint8_t> data;
    if (!q.file.empty()) data = platform::read_bytes(q.file, &ok);
    if (!ok || data.empty()) {
        if (err) *err = "cannot read the set-aside copy in " + path_utf8(dir);
        return SaveEdit::Unreadable;
    }
    const std::string save_id = info_value(platform::read_text(dir / "INFO.txt"), "save");
    SaveEdit r;
    std::string id;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto rec = m_saves.find(save_id);
        const std::string game_id = rec != m_saves.end() ? rec->second.game_id : path_utf8(q.file.stem());
        r = add_save_locked(game_id, &data, "", false, &id, err);
    }
    if (r != SaveEdit::Ok) return r;
    if (new_id) *new_id = id;
    // The clock set aside with the copy comes back with it.
    std::string rtc_err;
    if (!copy_if_present(rtc_companion(q.file), rtc_companion(canonical_path(id)), &rtc_err))
        PV_LOG("recovered %s without its clock: %s", id.c_str(), rtc_err.c_str());
    fs::remove_all(dir, ec);
    if (ec) PV_LOG("recovered copy kept, but %s could not be removed: %s", path_utf8(dir).c_str(), ec.message().c_str());
    touch();
    return SaveEdit::Ok;
}

bool SaveLibrary::persist_locked(std::string* err) {
    Json j = Json::object();
    j.set("version", 1);
    Json installed = Json::array();
    for (const std::string& id : m_installed) {
        Json g = Json::object();
        g.set("id", id);
        installed.push_back(g);
    }
    j.set("installed", installed);
    Json saves = Json::array();
    for (const auto& kv : m_saves) {
        Json s = Json::object();
        s.set("id", kv.second.id);
        s.set("gameId", kv.second.game_id);
        s.set("file", kv.second.file);
        s.set("lastPlayed", kv.second.last_played);
        if (!kv.second.created.empty()) s.set("created", kv.second.created);
        if (!kv.second.imported_from.empty()) s.set("importedFrom", kv.second.imported_from);
        if (kv.second.deleted) {
            s.set("deleted", true);
            s.set("deletedAt", kv.second.deleted_at);
        }
        saves.push_back(s);
    }
    j.set("saves", saves);
    Json carts = Json::object();
    for (const auto& kv : m_cartridges) carts.set(kv.first, kv.second);
    j.set("cartridges", carts);
    Json locks = Json::object();
    for (const auto& kv : m_locks) {
        Json l = Json::object();
        l.set("instanceId", kv.second.instance_id);
        l.set("working", kv.second.working);
        locks.set(kv.first, l);
    }
    j.set("locks", locks);
    std::string e;
    bool ok = platform::write_text_atomic(m_paths.library(), j.dump(), &e);
    if (!ok) PV_LOG("cannot write library.json: %s", e.c_str());
    if (err) *err = e;
    return ok;
}

} // namespace pv::app
