#include "SaveLibrary.hpp"

#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "Json.hpp"

namespace pv::app {

using platform::path_from_utf8;
using platform::path_utf8;

SaveLibrary::SaveLibrary(DataPaths paths) : m_paths(std::move(paths)) {}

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
        if (r.id.empty() || r.game_id.empty() || r.file.empty()) continue;
        m_saves[r.id] = r;
    }
    for (const auto& kv : j["cartridges"].members()) {
        if (kv.second.is_string() && m_saves.count(kv.second.as_string())) m_cartridges[kv.first] = kv.second.as_string();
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
    return quarantined;
}

void SaveLibrary::set_installed(const std::vector<InstalledGame>& games) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_installed.clear();
    for (const InstalledGame& g : games) {
        m_installed.push_back(g.game.id);
        if (m_cartridges.count(g.game.id)) continue;
        // A cartridge always holds one save; the first one is named after the game.
        SaveRecord r;
        r.id = g.game.id;
        r.game_id = g.game.id;
        r.file = g.game.id + ".sav";
        if (!m_saves.count(r.id)) m_saves[r.id] = r;
        m_cartridges[g.game.id] = r.id;
    }
    persist_locked();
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
    return m_paths.saves() / path_from_utf8(it->second.file);
}

bool SaveLibrary::has_save_data(const std::string& save_id) const {
    fs::path p = canonical_path(save_id);
    std::error_code ec;
    return !p.empty() && fs::is_regular_file(p, ec) && fs::file_size(p, ec) > 0;
}

bool SaveLibrary::acquire(const std::string& save_id, const std::string& instance_id, const fs::path& working) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_saves.count(save_id) || m_locks.count(save_id)) return false;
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
    if (!fs::exists(canonical, ec)) return true; // fresh start: the game creates its save on first write
    bool ok = false;
    std::vector<uint8_t> data = platform::read_bytes(canonical, &ok);
    if (!ok) {
        if (err) *err = "cannot read " + path_utf8(canonical);
        return false;
    }
    return platform::write_file_atomic(working, data.data(), data.size(), err);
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
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it != m_saves.end()) it->second.last_played = platform::timestamp_human();
    persist_locked();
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
    std::string note = "save=" + save_id + "\ninstance=" + instance_id + "\nquarantined=" +
                       platform::timestamp_human() + "\n";
    platform::write_text_atomic(dir / "INFO.txt", note);
    return dst;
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
