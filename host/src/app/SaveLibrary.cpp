#include "SaveLibrary.hpp"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <set>

#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "Gen2Save.hpp"
#include "Json.hpp"
#include "N64Stage.hpp"

namespace pv::app {

using platform::path_from_utf8;
using platform::path_utf8;

SaveLibrary::SaveLibrary(DataPaths paths, MetadataWriter write_metadata)
    : m_paths(std::move(paths)), m_write_metadata(std::move(write_metadata)) {}

int64_t SaveLibrary::unix_now() const { return m_now ? m_now() : (int64_t)std::time(nullptr); }

namespace {
// The ROM scan's layout in library.json: 2 tells GameCube discs and the Game Boy Advance BIOS apart,
// 5 the Nintendo DS BIOS and firmware.
constexpr int kRomScanVersion = 5;
} // namespace

std::vector<fs::path> SaveLibrary::load(std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<fs::path> quarantined;
    m_saves.clear();
    m_cartridges.clear();
    m_locks.clear();
    m_installed.clear();
    m_rom_folder.clear();
    m_rom_files.clear();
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
        r.linked = s["linked"].as_bool(false);
        for (const Json& g : s["gifts"].items())
            if (g.is_string() && !g.as_string().empty()) r.gifts.push_back(g.as_string());
        r.layout = s["layout"].as_string("");
        if (const std::string now = layout_of_game(r.game_id); !now.empty()) r.layout = now;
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
    m_rom_folder = j["romScan"]["folder"].as_string("");
    // A scan from before GameCube discs and the Game Boy Advance BIOS were told apart: the files it
    // did not recognise are looked at again.
    const bool old_scan = j["romScan"]["version"].as_int(1) < kRomScanVersion;
    for (const Json& f : j["romScan"]["files"].items()) {
        RomEntry e;
        e.path = f["path"].as_string("");
        e.size = (uint64_t)f["size"].as_number(0);
        e.mtime = f["mtime"].as_string("");
        e.game_id = f["gameId"].as_string("");
        e.inner = f["inner"].as_string("");
        e.sha1 = f["sha1"].as_string("");
        e.like = f["like"].as_string("");
        e.like_detail = f["likeDetail"].as_string("");
        e.problem = f["problem"].as_string("");
        e.disc_id = f["discId"].as_string("");
        e.disc_revision = f["discRevision"].is_number() ? f["discRevision"].as_int(-1) : -1;
        e.ra_hash = f["raHash"].as_string("");
        e.bios = f["bios"].is_bool() && f["bios"].as_bool();
        e.ds_file = f["dsFile"].as_string("");
        e.not_rom = f["notRom"].is_bool() && f["notRom"].as_bool();
        e.not_game = f["notGame"].as_string("");
        e.not_game_label = f["notGameLabel"].as_string("");
        if (old_scan && !e.recognised()) continue;
        if (!e.path.empty() && !e.mtime.empty()) m_rom_files.push_back(std::move(e));
    }
    // Stale locks: the previous host ended while a game held these saves.
    const std::set<std::string> stored = finish_storing_locked(j["locks"]);
    for (const auto& kv : j["locks"].members()) {
        std::string save_id = kv.first;
        if (stored.count(save_id)) continue;
        std::string instance = kv.second["instanceId"].as_string();
        fs::path working = path_from_utf8(kv.second["working"].as_string());
        std::string qerr;
        fs::path q = quarantine_locked(save_id, instance, working, &qerr);
        if (!q.empty()) quarantined.push_back(q);
        PV_LOG("stale lock on save '%s' (instance %s): working copy %s", save_id.c_str(), instance.c_str(),
               q.empty() ? (qerr.empty() ? "absent" : qerr.c_str()) : ("quarantined at " + path_utf8(q)).c_str());
    }
    // The copies of a finished set go only once library.json no longer names them: until then the
    // next start stores the same copies again.
    if (j["locks"].size() > 0 && persist_locked()) {
        for (const std::string& id : stored) fs::remove(path_from_utf8(j["locks"][id]["working"].as_string()), ec);
    }
    fold_old_clocks_locked();
    touch();
    return quarantined;
}

// The host ended while it replaced the saves of one session, so some may be new and some old. Every
// copy had passed its checks by then: stores them all again, through the same steps as the session
// (see CopyPurpose::Recovery for where they differ). Only saves that changed were being stored, so
// a copy that is no longer new is stored all the same.
std::set<std::string> SaveLibrary::finish_storing_locked(const Json& locks) {
    std::vector<platform::FileChange> changes;
    std::set<std::string> ids;
    for (const auto& [save_id, l] : locks.members()) {
        auto it = m_saves.find(save_id);
        if (!l["storing"].as_bool(false) || it == m_saves.end()) continue;
        const fs::path working = path_from_utf8(l["working"].as_string());
        bool ok = false;
        changes.push_back({canonical_locked(it->second), platform::read_bytes(working, &ok)});
        ids.insert(save_id);
        if (!ok || changes.back().data.empty()) {
            PV_LOG("storing the saves of the last session was interrupted, and the copy of '%s' is gone", save_id.c_str());
            return {};
        }
        // A cartridge is known by the stage's path here: the ports of the session are not kept.
        const WorkingCopy copy = working_copy(it->second, working, CopyPurpose::Recovery, false);
        std::string why;
        if (library_form(copy, &changes.back().data, &why) != CopyStep::Store) {
            PV_LOG("storing the saves of the last session was interrupted, and '%s' cannot be finished: %s", save_id.c_str(),
                   why.empty() ? "nothing to store" : why.c_str());
            return {};
        }
    }
    if (changes.empty()) return ids;
    const platform::FilesWritten w = platform::write_files_together(changes);
    PV_LOG("storing the saves of the last session was interrupted: %s", w.ok ? "finished now" : w.error.c_str());
    if (!w.ok) return {};
    for (const std::string& id : ids) m_saves[id].last_played = platform::timestamp_human();
    return ids;
}

WorkingCopy SaveLibrary::working_copy(const SaveRecord& r, const fs::path& working, CopyPurpose purpose,
                                      bool pak_port) const {
    WorkingCopy c;
    c.save_id = r.id;
    c.format = format_for_game(r.game_id); // from the game's definition, installed or not
    c.purpose = purpose;
    c.path = working;
    c.pak_port = pak_port;
    c.stage_copy = n64::staged_cart(working);
    c.now = unix_now();
    c.library = LazyFile(canonical_locked(r));
    c.clock = LazyFile(rtc_companion(working));
    return c;
}

// The library used to keep a Gen 2 save's clock as <save stem>.rtc beside it.
// Moves each one into the block at the end of its save. One that cannot be folded in is moved
// once into old-clock-files\ in the data folder (never deleted), so it is not looked at again.
// (Not into quarantine\: every file there would be offered as a set-aside copy of a save.)
void SaveLibrary::fold_old_clocks_locked() {
    std::error_code ec;
    for (const auto& [id, r] : m_saves) {
        if (r.deleted || !gen2_clock_format(format_for_game(r.game_id))) continue;
        const fs::path sav = canonical_locked(r), rtc = rtc_companion(sav);
        if (!fs::is_regular_file(rtc, ec) || !fs::is_regular_file(sav, ec)) continue;
        auto leave = [&](const std::string& why, bool for_good = true) {
            if (!for_good) { // may work at the next start
                PV_LOG("old clock file %s left in place: %s", path_utf8(rtc).c_str(), why.c_str());
                return;
            }
            const fs::path to = m_paths.root / "old-clock-files" / (path_utf8(rtc.stem()) + "-" + platform::timestamp_compact() + ".rtc");
            std::error_code e2;
            fs::create_directories(to.parent_path(), e2);
            fs::rename(rtc, to, e2);
            PV_LOG("old clock file %s not folded into its save (%s): %s", path_utf8(rtc).c_str(), why.c_str(),
                   e2 ? ("left in place, " + e2.message()).c_str() : ("moved to " + path_utf8(to)).c_str());
        };
        bool ok_rtc = false, ok_sav = false;
        const std::vector<uint8_t> clock = platform::read_bytes(rtc, &ok_rtc);
        std::vector<uint8_t> data = platform::read_bytes(sav, &ok_sav), sram, have, block;
        if (!ok_rtc || !ok_sav) {
            leave("cannot read it or its save", false);
            continue;
        }
        if (!gen2::block_from_engine(clock, &block)) {
            leave("not a clock file (" + std::to_string(clock.size()) + " bytes)");
            continue;
        }
        if (!gen2::split(data, &sram, &have)) {
            leave("its save has " + std::to_string(data.size()) + " bytes");
            continue;
        }
        if (have.empty()) {
            data.insert(data.end(), block.begin(), block.end());
            std::string err;
            if (!platform::write_file_atomic(sav, data.data(), data.size(), &err)) {
                leave(err, false);
                continue;
            }
            PV_LOG("clock of save '%s' moved from its .rtc file into the save", id.c_str());
        } else if (have != block) {
            leave("its save already has a clock");
            continue;
        } // else: an earlier fold stopped before removing the .rtc
        fs::remove(rtc, ec);
        if (ec) leave(ec.message(), false);
    }
}

void SaveLibrary::set_rom_scan(const std::string& folder, const std::vector<RomEntry>& files) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_rom_folder = folder;
    m_rom_files = files;
    persist_locked();
}

std::vector<RomEntry> SaveLibrary::rom_scan(std::string* folder) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (folder) *folder = m_rom_folder;
    return m_rom_files;
}

void SaveLibrary::set_installed(const std::vector<InstalledGame>& games) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_installed.clear();
    for (const InstalledGame& g : games) {
        m_installed.push_back(g.game.id);
        if (m_cartridges.count(g.game.id)) continue;
        // A game with no save layout (never played) gets no save.
        if (format_for_game(g.game.id) == SaveFormat::Unknown) continue;
        // A cartridge always holds one save; the first one is named after the game.
        auto it = m_saves.find(g.game.id);
        if (it != m_saves.end() && !it->second.deleted && it->second.game_id == g.game.id) {
            m_cartridges[g.game.id] = it->second.id;
            continue;
        }
        SaveRecord r;
        r.id = it == m_saves.end() ? g.game.id : next_id_locked(g.game.id);
        r.game_id = g.game.id;
        r.layout = layout_of_game(g.game.id);
        r.file = r.id + (format_for_game(g.game.id) == SaveFormat::GameCube ? ".gci" : ".sav");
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

fs::path SaveLibrary::canonical_locked(const SaveRecord& r) const {
    return (own_folder_locked(r) ? m_paths.gamedata(r.game_id) : m_paths.saves()) / path_from_utf8(r.file);
}

bool SaveLibrary::own_folder_locked(const SaveRecord& r) const {
    if (!layout_of_game(r.game_id).empty()) return has_own_save(r.game_id);
    if (!r.layout.empty()) return own_save_format(layout_format(r.layout));
    // An older record of a game the catalogue does not have: where its file is.
    std::error_code ec;
    const fs::path file = path_from_utf8(r.file);
    return fs::exists(m_paths.gamedata(r.game_id) / file, ec) && !fs::exists(m_paths.saves() / file, ec);
}

bool SaveLibrary::refuse_missing_game(const std::string& game_id, std::string* err) const {
    if (!layout_of_game(game_id).empty()) return false;
    if (err) *err = game_id + " is not in the catalogue: its saves are kept as they are until it is back";
    return true;
}

bool SaveLibrary::has_save_data(const std::string& save_id) const {
    fs::path p = canonical_path(save_id);
    std::error_code ec;
    return !p.empty() && fs::is_regular_file(p, ec) && fs::file_size(p, ec) > 0;
}

bool SaveLibrary::acquire(const std::string& save_id, const std::string& instance_id, const fs::path& working) {
    return acquire_all({SaveUse{save_id, working, 0}}, instance_id, nullptr, nullptr) == LockResult::Ok;
}

LockResult SaveLibrary::acquire_all(const std::vector<SaveUse>& uses, const std::string& instance_id,
                                    std::string* refused, std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::set<std::string> ids;
    for (const SaveUse& u : uses) {
        auto it = m_saves.find(u.save_id);
        const bool missing = it == m_saves.end() || it->second.deleted;
        if (!missing && !m_locks.count(u.save_id) && ids.insert(u.save_id).second) continue;
        if (refused) *refused = u.save_id;
        const auto held = m_locks.find(u.save_id);
        if (!missing && held != m_locks.end() && held->second.waiting) {
            if (err) *err = "save '" + u.save_id + "' waits to finish storing at the next start";
            return LockResult::Waiting;
        }
        if (err) *err = "save '" + u.save_id + (missing ? "' does not exist" : "' is not free");
        return missing ? LockResult::NoSuchSave : LockResult::InUse;
    }
    for (const SaveUse& u : uses) m_locks[u.save_id] = SaveLock{instance_id, path_utf8(u.working)};
    // Without the locks on disk, a host that ends early would not find the copies again.
    std::string why;
    if (persist_locked(&why)) return LockResult::Ok;
    for (const SaveUse& u : uses) m_locks.erase(u.save_id);
    if (refused) refused->clear();
    if (err) *err = why.empty() ? "library.json could not be written" : why;
    return LockResult::NotRecorded;
}

// A save whose set of files was left half stored keeps its lock (and its mark on disk) until the
// next start finishes the set from the working copies.
bool SaveLibrary::release_locked(const std::string& save_id) {
    auto it = m_locks.find(save_id);
    if (it == m_locks.end() || it->second.waiting) return false;
    m_locks.erase(it);
    return true;
}

bool SaveLibrary::store_waiting(const std::string& save_id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_locks.find(save_id);
    return it != m_locks.end() && it->second.waiting;
}

bool SaveLibrary::store_waiting_in(const std::string& instance_id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (const auto& [id, l] : m_locks)
        if (l.waiting && l.instance_id == instance_id) return true;
    return false;
}

void SaveLibrary::release_all(const std::vector<SaveUse>& uses) {
    std::lock_guard<std::mutex> lock(m_mutex);
    size_t released = 0;
    for (const SaveUse& u : uses) released += release_locked(u.save_id);
    if (released) persist_locked();
}

void SaveLibrary::release(const std::string& save_id) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (release_locked(save_id)) persist_locked();
}

bool SaveLibrary::is_locked(const std::string& save_id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_locks.count(save_id) > 0;
}

bool SaveLibrary::prepare_working_copy(const std::string& save_id, const fs::path& working, std::string* err) {
    const std::optional<SaveRecord> rec = record(save_id);
    if (!rec) {
        if (err) *err = "no save record '" + save_id + "'";
        return false;
    }
    const fs::path canonical = canonical_path(save_id);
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
    std::vector<uint8_t> rtc;
    if (!working_form(format_for_game(rec->game_id), canonical, working, n64::staged_cart(working), unix_now(), &data, &rtc,
                      err))
        return false;
    if (!rtc.empty() && !platform::write_file_atomic(rtc_companion(working), rtc.data(), rtc.size(), err)) return false;
    return platform::write_file_atomic(working, data.data(), data.size(), err);
}

bool SaveLibrary::differs_from_canonical(const std::string& save_id, const fs::path& working) const {
    std::error_code ec;
    if (!fs::is_regular_file(working, ec)) return false;
    const std::optional<SaveRecord> rec = record(save_id);
    FileBytes library;
    library.bytes = platform::read_bytes(canonical_path(save_id), &library.read);
    return differs_from_library(rec ? format_for_game(rec->game_id) : SaveFormat::Unknown, platform::read_bytes(working),
                                std::move(library));
}

bool SaveLibrary::commit(const std::string& save_id, const fs::path& working, std::string* err) {
    const CommitResult r = commit_all({SaveUse{save_id, working, 0}});
    if (!r.ok && err) *err = r.error;
    return r.ok;
}

CommitResult SaveLibrary::commit_all(const std::vector<SaveUse>& uses, const platform::ReplaceStep& replace) {
    CommitResult out;
    auto fail = [&](const std::string& save_id, const std::string& why) {
        out.ok = false;
        out.failed_save = save_id;
        out.error = why;
        return out;
    };
    std::vector<platform::FileChange> changes;
    std::vector<std::string> ids;
    for (const SaveUse& u : uses) {
        const std::optional<SaveRecord> rec = record(u.save_id);
        if (!rec) return fail(u.save_id, "no save record '" + u.save_id + "'");
        WorkingCopy copy;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            copy = working_copy(*rec, u.working, CopyPurpose::SessionEnd, u.port > 0);
        }
        const fs::path& canonical = copy.library.path();
        std::error_code ec;
        // A copy has to be there for a Transfer Pak cartridge, and for a save that has bytes when
        // the session stores more than one: a game that never wrote one leaves the library's save.
        const bool must_exist = u.port > 0 || (uses.size() > 1 && fs::exists(canonical, ec));
        if (!fs::is_regular_file(u.working, ec)) {
            if (must_exist) return fail(u.save_id, "the working copy " + path_utf8(u.working) + " is missing");
            PV_LOG("save '%s': nothing to store from the session, the library's save is left as it was", u.save_id.c_str());
            continue;
        }
        platform::FileChange c{canonical, {}};
        bool ok = false;
        c.data = platform::read_bytes(u.working, &ok);
        if (!ok) return fail(u.save_id, "cannot read the working copy " + path_utf8(u.working));
        std::string why;
        const CopyStep step = library_form(copy, &c.data, &why);
        if (step == CopyStep::Refused) return fail(u.save_id, why);
        if (step == CopyStep::Nothing && why.empty()) { // the game never saved in this session
            PV_LOG("save '%s': nothing to store from the session, the library's save is left as it was", u.save_id.c_str());
            continue;
        }
        // Only a save that changed is stored: a look at the game makes no new version.
        if (step == CopyStep::Nothing || nothing_new(copy, c.data, &why)) {
            PV_LOG("save '%s' %s: not stored", u.save_id.c_str(), why.c_str());
            continue;
        }
        changes.push_back(std::move(c));
        ids.push_back(u.save_id);
    }
    if (changes.empty()) return out;
    // Several files cannot be replaced in one step. Until all are, library.json says so, see
    // finish_storing_locked(): a host that ends between two replacements finishes them at its next
    // start. Without that mark on disk nothing is replaced.
    auto mark = [&](bool storing, std::string* err) {
        if (ids.size() < 2) return true;
        std::lock_guard<std::mutex> lock(m_mutex);
        for (const std::string& id : ids)
            if (auto it = m_locks.find(id); it != m_locks.end()) it->second.storing = storing;
        if (persist_locked(err)) return true;
        if (storing) // as it was before: nothing is being stored
            for (const std::string& id : ids)
                if (auto it = m_locks.find(id); it != m_locks.end()) it->second.storing = false;
        return false;
    };
    if (std::string why; !mark(true, &why)) {
        PV_LOG("saves of the session not stored: library.json could not be marked: %s", why.c_str());
        return fail(ids[0], "library.json could not be written, so no save was stored: " + why);
    }
    platform::FilesWritten w = platform::write_files_together(changes, replace);
    if (!w.ok && !w.not_restored.empty()) {
        // Some files are new, some old. Every copy passed its checks: storing them all again
        // finishes the set.
        PV_LOG("saves of the session left half stored (%zu could not be put back): storing them again", w.not_restored.size());
        const platform::FilesWritten again = platform::write_files_together(changes, replace);
        if (again.ok) w = again;
    }
    if (!w.ok) {
        if (w.not_restored.empty()) {
            // Every file is as it was. Should the mark stay on disk, the next start stores the
            // whole set from the working copies, which is whole too.
            if (std::string why; !mark(false, &why))
                PV_LOG("saves of the session put back, but library.json still marks them as being stored: %s", why.c_str());
        } else {
            // Still half stored: every save of the set keeps its lock and its mark, and its working
            // copy stays, so the next start finishes the set.
            std::lock_guard<std::mutex> lock(m_mutex);
            for (const std::string& id : ids)
                if (auto it = m_locks.find(id); it != m_locks.end()) it->second.waiting = true;
            out.waiting = true;
            PV_LOG("saves of the session left half stored: they finish storing at the next start");
        }
        for (int i : w.not_restored) out.not_restored.push_back(ids[(size_t)i]);
        if (!w.not_restored.empty()) touch();
        return fail(ids[(size_t)w.failed], w.error);
    }
    for (size_t i = 0; i < ids.size(); i++)
        PV_LOG("save '%s' changed by the session: stored (%zu bytes)", ids[i].c_str(), changes[i].data.size());
    std::lock_guard<std::mutex> lock(m_mutex);
    for (const std::string& id : ids)
        if (auto it = m_saves.find(id); it != m_saves.end()) it->second.last_played = platform::timestamp_human();
    for (const std::string& id : ids)
        if (auto it = m_locks.find(id); it != m_locks.end()) it->second.storing = false;
    // The files are stored either way. A mark left on disk only makes the next start store the
    // same copies again.
    if (std::string why; !persist_locked(&why)) {
        out.metadata_pending = true;
        out.metadata_error = why;
        PV_LOG("saves of the session stored, but library.json not updated: %s", why.c_str());
    }
    touch();
    return out;
}

fs::path SaveLibrary::saves_folder() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_paths.saves();
}

// What goes to `new_dir`: every save file the library knows, and the backups (a moved folder keeps its
// history). `backup_dirs`: the folders those come from.
std::vector<SaveLibrary::MoveItem> SaveLibrary::move_items_locked(const fs::path& new_dir, std::vector<fs::path>* backup_dirs) const {
    const fs::path old_dir = m_paths.saves(), old_backups = old_dir / "backups";
    std::error_code ec;
    std::set<std::string> names;
    for (const auto& [id, rec] : m_saves)
        if (!rec.file.empty() && !own_folder_locked(rec)) names.insert(rec.file);
    std::vector<MoveItem> items;
    auto add_item = [&](const fs::path& rel, bool is_backup) {
        MoveItem it;
        it.src = old_dir / rel;
        it.dst = new_dir / rel;
        it.staged = it.dst;
        it.staged += ".moving";
        it.has_src = fs::is_regular_file(it.src, ec);
        it.is_backup = is_backup;
        items.push_back(std::move(it));
    };
    for (const std::string& n : names) add_item(path_from_utf8(n), false);
    if (fs::is_directory(old_backups, ec)) {
        for (auto e = fs::recursive_directory_iterator(old_backups, ec); !ec && e != fs::recursive_directory_iterator();
             e.increment(ec)) {
            std::error_code e2;
            if (e->is_directory(e2)) backup_dirs->push_back(e->path());
            else if (e->is_regular_file(e2)) add_item(fs::path("backups") / e->path().lexically_relative(old_backups), true);
        }
        backup_dirs->push_back(old_backups);
    }
    return items;
}

void SaveLibrary::copy_ahead(const fs::path& new_dir_in, const std::function<bool(int, int)>& go_on) const {
    const fs::path new_dir = new_dir_in.lexically_normal();
    std::vector<MoveItem> items;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::error_code ec;
        if (!m_locks.empty() || !new_dir.is_absolute() || fs::equivalent(m_paths.saves(), new_dir, ec)) return;
        std::vector<fs::path> dirs;
        items = move_items_locked(new_dir, &dirs);
    }
    items.erase(std::remove_if(items.begin(), items.end(), [](const MoveItem& it) { return !it.has_src; }), items.end());
    for (size_t i = 0; i < items.size(); i++) {
        std::string e;
        bool ok = false;
        const bool stop = !go_on((int)i, (int)items.size());
        if (!stop) {
            const std::vector<uint8_t> data = platform::read_bytes(items[i].src, &ok);
            ok = ok && platform::write_file_atomic(items[i].staged, data.data(), data.size(), &e);
        }
        if (ok) continue;
        if (!stop) PV_LOG("copying the saves ahead stopped at %s (%s)", path_utf8(items[i].src).c_str(), e.c_str());
        // Stopped, or a copy that cannot be made: move_saves() meets it again and tells why.
        std::error_code ec;
        for (const MoveItem& it : items) {
            fs::remove(it.staged, ec);
            for (fs::path d = it.staged.parent_path(); d != new_dir && d.has_relative_path(); d = d.parent_path())
                fs::remove(d, ec); // only an empty folder goes
        }
        return;
    }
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

    std::vector<fs::path> old_backup_dirs;
    std::vector<MoveItem> items = move_items_locked(new_dir, &old_backup_dirs);
    // Puts the new folder back as it was found: placed copies removed, backups renamed back. What
    // cannot be is told, never forced.
    auto undo = [&]() {
        auto remove_copy = [&](const fs::path& p) {
            std::error_code e;
            fs::remove(p, e);
            if (!e) return true;
            PV_LOG("move not undone: %s stays (%s)", path_utf8(p).c_str(), e.message().c_str());
            out->copies_left.push_back(p);
            return false;
        };
        for (MoveItem& it : items) {
            const bool free = !it.placed || remove_copy(it.dst);
            remove_copy(it.staged);
            if (it.backup.empty()) continue;
            std::error_code e;
            if (free) fs::rename(it.backup, it.dst, e);
            if (free && !e) continue;
            PV_LOG("move not undone: %s stays renamed as %s (%s)", path_utf8(it.dst).c_str(), path_utf8(it.backup).c_str(),
                   free ? e.message().c_str() : "its name is still taken");
            out->still_renamed.push_back({it.backup, it.dst});
        }
    };

    // 1. Copy each save next to its destination and check the copy.
    for (MoveItem& it : items) {
        if (!it.has_src) continue;
        bool ok = false;
        std::vector<uint8_t> data = platform::read_bytes(it.src, &ok);
        std::string e;
        if (!ok) {
            undo();
            return fail("cannot read " + path_utf8(it.src));
        }
        // copy_ahead() made it, and the save has not changed since.
        if (fs::is_regular_file(it.staged, ec) && platform::read_bytes(it.staged, &ok) == data && ok) continue;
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
    for (MoveItem& it : items) {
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
    for (MoveItem& it : items) {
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
    for (MoveItem& it : items) {
        if (!it.has_src) continue;
        (it.is_backup ? out->moved_backups : out->moved)++;
        fs::remove(it.src, ec);
        if (ec) out->left_behind.push_back(it.src);
    }
    // Empty backup folders left in the old place go too, deepest first.
    std::sort(old_backup_dirs.begin(), old_backup_dirs.end(),
              [](const fs::path& a, const fs::path& b) { return a.native().size() > b.native().size(); });
    for (const fs::path& d : old_backup_dirs) fs::remove(d, ec); // only removes empty folders
    for (const MoveItem& it : items)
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
    // Record the game before moving the only copy. Runtime filenames need not be game ids.
    std::string note = "save=" + save_id + "\ninstance=" + instance_id + "\nquarantined=" +
                       platform::timestamp_human() + "\n";
    // A save played linked or given an event gift stays marked, even if its record is gone by the time the copy comes back.
    if (auto it = m_saves.find(save_id); it != m_saves.end()) {
        if (it->second.linked) note += "linked=1\n";
        std::vector<std::string> all = it->second.gifts;
        if (auto e = m_expected_gifts.find(save_id); e != m_expected_gifts.end()) all.insert(all.end(), e->second.begin(), e->second.end());
        std::string gifts;
        for (const std::string& g : all) gifts += (gifts.empty() ? "" : ",") + g;
        if (!gifts.empty()) note += "gifts=" + gifts + "\n";
    }
    if (!platform::write_text_atomic(dir / "INFO.txt", note, err)) return {};
    fs::path dst = dir / working.filename();
    // A Nintendo 64 game's .srm is set aside in the library's form, so it can be kept as a save. A
    // staged Gen 2 cartridge is set aside under its game's name: a whole one with the library's
    // clock block, as a save that can be kept; anything else as it is, named for what it is.
    std::string game = save_id;
    const auto rec = m_saves.find(save_id);
    if (rec != m_saves.end()) game = rec->second.game_id;
    const AsideForm form = aside_form(format_for_game(game), game, working, rec != m_saves.end() && n64::staged_cart(working),
                                      LazyFile(rec != m_saves.end() ? canonical_locked(rec->second) : fs::path()));
    if (!form.name.empty()) {
        dst = dir / path_from_utf8(form.name);
        if (!platform::write_file_atomic(dst, form.bytes.data(), form.bytes.size(), err)) return fs::path();
        fs::remove(working, ec);
        if (ec) PV_LOG("set aside %s as %s, but the copy stays: %s", path_utf8(working).c_str(), path_utf8(dst).c_str(),
                       ec.message().c_str());
        touch();
        return dst;
    }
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
        if (f->path().extension() == ".sav" || f->path().extension() == ".srm") return f->path();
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
    if (p.empty()) return SaveSummary();
    const std::string layout = layout_of_save(save_id);
    return layout.empty() ? summarize_file(p) : summarize_file(p, layout);
}

std::string SaveLibrary::layout_of_save(const std::string& save_id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end()) return std::string();
    const std::string now = layout_of_game(it->second.game_id);
    return now.empty() ? it->second.layout : now;
}

std::vector<SaveRecord> SaveLibrary::saves_for_game(const std::string& game_id) const {
    if (has_own_save(game_id)) return {};
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<SaveRecord> out;
    for (const auto& [id, r] : m_saves)
        if (r.game_id == game_id && !r.deleted && !own_folder_locked(r)) out.push_back(r);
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
    auto it = m_saves.find(save_id);
    if (it != m_saves.end() && own_folder_locked(it->second)) return m_paths.gamedata(it->second.game_id) / "backups";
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
                                      std::string* err, const SaveRecord* marks) {
    if (has_own_save(game_id)) {
        if (err) *err = game_id + " has one save of its own";
        return SaveEdit::WrongGame;
    }
    if (into_cartridge) {
        auto cur = m_cartridges.find(game_id);
        if (cur != m_cartridges.end() && m_locks.count(cur->second)) return SaveEdit::Locked;
    }
    SaveRecord r;
    r.id = next_id_locked(game_id);
    r.game_id = game_id;
    r.file = r.id + ".sav";
    r.layout = layout_of_game(game_id);
    r.created = platform::timestamp_human();
    r.imported_from = imported_from;
    if (marks) {
        r.linked = marks->linked;
        r.gifts = marks->gifts;
    }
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
    if (refuse_missing_game(game_id, err)) return SaveEdit::WrongGame;
    std::lock_guard<std::mutex> lock(m_mutex);
    return add_save_locked(game_id, nullptr, "", true, new_id, err);
}

SaveEdit SaveLibrary::create_loose_save(const std::string& game_id, std::string* new_id, std::string* err) {
    if (refuse_missing_game(game_id, err)) return SaveEdit::WrongGame;
    std::lock_guard<std::mutex> lock(m_mutex);
    return add_save_locked(game_id, nullptr, "", false, new_id, err);
}

SaveEdit SaveLibrary::discard_new_save(const std::string& save_id, std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end() || it->second.deleted) return SaveEdit::NoSuchSave;
    if (m_locks.count(save_id)) return SaveEdit::Locked;
    if (in_cartridge_locked(save_id)) return SaveEdit::InCartridge;
    const fs::path p = canonical_locked(it->second);
    std::error_code ec;
    const bool has_bytes = fs::is_regular_file(p, ec) && fs::file_size(p, ec) > 0;
    if (has_bytes || !scan_backups(backups_dir_locked(save_id)).empty()) {
        if (err) *err = save_id + " has data now";
        return SaveEdit::WrongGame;
    }
    const SaveRecord keep = it->second;
    m_saves.erase(it);
    if (!persist_locked(err)) {
        m_saves[save_id] = keep;
        return SaveEdit::WriteFailed;
    }
    touch();
    fs::remove(p, ec);
    PV_LOG("save '%s' taken back: it never ran", save_id.c_str());
    return SaveEdit::Ok;
}

SaveEdit SaveLibrary::import_save(const std::string& game_id, const fs::path& file, std::string* new_id,
                                  std::string* err) {
    if (refuse_missing_game(game_id, err)) return SaveEdit::WrongGame;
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
    // Checked before reading: a wrong file may be huge.
    const SaveFormat format = format_for_game(game_id);
    if (format == SaveFormat::Stadium) {
        const SaveEdit r = import_own_save(game_id, file, {}, err);
        if (r == SaveEdit::Ok && new_id) *new_id = cartridge_save(game_id);
        return r;
    }
    if (import_size(format, size, err) != ImportCheck::Ok) return SaveEdit::WrongSize;
    bool ok = false;
    std::vector<uint8_t> data = platform::read_bytes(file, &ok);
    if (!ok) {
        if (err) *err = "cannot read " + path_utf8(file);
        return SaveEdit::Unreadable;
    }
    switch (import_form(format, game_id, path_utf8(file.filename()), &data, err)) {
    case ImportCheck::Ok: break;
    case ImportCheck::WrongSize: return SaveEdit::WrongSize;
    case ImportCheck::BadChecksum: return SaveEdit::BadChecksum;
    case ImportCheck::WrongGame: return SaveEdit::WrongGame;
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    return add_save_locked(game_id, &data, path_utf8(file.filename()), true, new_id, err);
}

SaveEdit SaveLibrary::import_own_save(const std::string& game_id, const fs::path& file, const std::vector<std::string>& disc_ids,
                                      std::string* err, fs::path* backup) {
    if (backup) backup->clear();
    if (refuse_missing_game(game_id, err)) return SaveEdit::WrongGame;
    const SaveFormat format = format_for_game(game_id);
    if (format != SaveFormat::GameCube && format != SaveFormat::Stadium) {
        if (err) *err = game_id + " has no save of its own";
        return SaveEdit::WrongGame;
    }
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
    const std::string name = path_utf8(file.filename());
    auto edit = [](ImportCheck c) {
        return c == ImportCheck::WrongGame ? SaveEdit::WrongGame : c == ImportCheck::BadChecksum ? SaveEdit::BadChecksum : SaveEdit::WrongSize;
    };
    // Checked before reading: a wrong file may be huge.
    if (format == SaveFormat::GameCube && !gci_size_ok((size_t)size)) {
        if (err) *err = std::to_string(size) + " bytes: no GameCube memory card file";
        return SaveEdit::WrongSize;
    }
    if (format == SaveFormat::Stadium) {
        if (const ImportCheck c = n64_import_size(name, size, err); c != ImportCheck::Ok) return edit(c);
    }
    bool ok = false;
    std::vector<uint8_t> data = platform::read_bytes(file, &ok);
    if (!ok) {
        if (err) *err = "cannot read " + path_utf8(file);
        return SaveEdit::Unreadable;
    }
    const ImportCheck c = format == SaveFormat::GameCube ? gci_import_check(data, disc_ids, err) : n64_import_form(name, &data, err);
    if (c != ImportCheck::Ok) return edit(c);
    return replace_own_save(game_id, data, file, err, backup);
}

SaveEdit SaveLibrary::replace_own_save(const std::string& game_id, const std::vector<uint8_t>& data, const fs::path& file,
                                       std::string* err, fs::path* backup) {
    std::error_code ec;
    bool ok = false;
    std::lock_guard<std::mutex> lock(m_mutex);
    auto cart = m_cartridges.find(game_id);
    if (cart == m_cartridges.end()) {
        if (err) *err = game_id + " is not on the shelf";
        return SaveEdit::NoSuchSave;
    }
    const std::string save_id = cart->second;
    auto it = m_saves.find(save_id);
    if (it == m_saves.end()) return SaveEdit::NoSuchSave;
    if (m_locks.count(save_id)) return SaveEdit::Locked;
    const fs::path p = canonical_locked(it->second);
    // The bytes it had become its newest backup first, so the import can be undone from Backups.
    std::vector<uint8_t> old;
    bool had = false;
    BackupAdded added;
    if (fs::is_regular_file(p, ec)) {
        old = platform::read_bytes(p, &ok);
        if (!ok) {
            if (err) *err = "cannot read " + path_utf8(p);
            return SaveEdit::Unreadable;
        }
        had = true;
        if (!old.empty() && !add_backup_locked(save_id, old, &added, err)) return SaveEdit::WriteFailed;
    }
    if (!platform::write_file_atomic(p, data.data(), data.size(), err)) return SaveEdit::WriteFailed;
    const std::string before = it->second.imported_from;
    it->second.imported_from = path_utf8(file.filename());
    if (std::string why; !persist_locked(&why)) {
        it->second.imported_from = before;
        std::string undo;
        bool undone = true;
        if (had) undone = platform::write_file_atomic(p, old.data(), old.size(), &undo);
        else if (fs::remove(p, ec); ec) undone = false, undo = "cannot remove " + path_utf8(p) + " (" + ec.message() + ")";
        if (undone) {
            // Nothing changes: the file it had is back, the backup made here goes (one that held these
            // bytes already stays).
            if (!added.file.empty()) fs::remove(added.file, ec);
        } else {
            why += "; the save from before could not be put back: " + undo;
            if (!old.empty()) why += "; it is kept as " + path_utf8(newest_backup_locked(save_id)) + ", under Backups";
            touch();
        }
        PV_LOG("import of a save into %s %s: %s", game_id.c_str(), undone ? "undone" : "failed and not undone", why.c_str());
        if (err) *err = why;
        return undone ? SaveEdit::WriteFailed : SaveEdit::NotUndone;
    }
    settle_backups_locked(save_id, added);
    if (backup) *backup = old.empty() ? fs::path() : newest_backup_locked(save_id);
    touch();
    PV_LOG("own save of %s imported from %s (%zu bytes kept)", game_id.c_str(), path_utf8(file).c_str(), data.size());
    return SaveEdit::Ok;
}

SaveEdit SaveLibrary::export_save(const std::string& save_id, const fs::path& dest, std::string* err) {
    const fs::path p = canonical_path(save_id);
    if (p.empty()) return SaveEdit::NoSuchSave;
    if (const auto rec = record(save_id); rec && refuse_missing_game(rec->game_id, err)) return SaveEdit::WrongGame;
    std::error_code ec;
    if (!fs::is_regular_file(p, ec) || fs::file_size(p, ec) == 0) return SaveEdit::NoData;
    bool ok = false;
    std::vector<uint8_t> data = platform::read_bytes(p, &ok);
    if (!ok) {
        if (err) *err = "cannot read " + path_utf8(p);
        return SaveEdit::Unreadable;
    }
    // A Game Boy Advance save goes out as the plain flash, which every emulator and save tool reads.
    if (const auto rec = record(save_id); rec && !export_form(format_for_game(rec->game_id), p, &data, err))
        return SaveEdit::Unreadable;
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

SaveEdit SaveLibrary::delete_save(const std::string& save_id, std::string* err, fs::path* backup) {
    if (backup) backup->clear();
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end() || it->second.deleted) return SaveEdit::NoSuchSave;
    if (refuse_missing_game(it->second.game_id, err)) return SaveEdit::WrongGame;
    if (m_locks.count(save_id)) return SaveEdit::Locked;
    if (in_cartridge_locked(save_id)) return SaveEdit::InCartridge;
    const fs::path p = canonical_locked(it->second);
    std::error_code ec;
    BackupAdded added;
    bool has_data = false;
    if (fs::is_regular_file(p, ec)) {
        bool ok = false;
        std::vector<uint8_t> data = platform::read_bytes(p, &ok);
        if (!ok) {
            if (err) *err = "cannot read " + path_utf8(p);
            return SaveEdit::Unreadable;
        }
        // Its current bytes become its newest backup before the file goes.
        has_data = !data.empty();
        if (has_data && !add_backup_locked(save_id, data, &added, err)) return SaveEdit::WriteFailed;
    }
    // Recorded as deleted first; the file goes only once that is stored.
    it->second.deleted = true;
    it->second.deleted_at = platform::timestamp_human();
    if (!persist_locked(err)) {
        it->second.deleted = false;
        it->second.deleted_at.clear();
        return SaveEdit::WriteFailed;
    }
    settle_backups_locked(save_id, added);
    if (backup && has_data) *backup = newest_backup_locked(save_id); // it holds these bytes now
    fs::remove(p, ec);
    if (ec) {
        // Still deleted: its name is never given to another save.
        if (err) *err = path_utf8(p) + " (" + ec.message() + ")";
        PV_LOG("save '%s' deleted, but %s could not be removed: %s", save_id.c_str(), path_utf8(p).c_str(), ec.message().c_str());
    }
    PV_LOG("save '%s' deleted; its backups stay in %s", save_id.c_str(), path_utf8(backups_dir_locked(save_id)).c_str());
    return SaveEdit::Ok;
}

SaveEdit SaveLibrary::undelete(const std::string& save_id, const fs::path& backup, std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end() || !it->second.deleted) return SaveEdit::NoSuchSave;
    if (refuse_missing_game(it->second.game_id, err)) return SaveEdit::WrongGame;
    const fs::path p = canonical_locked(it->second);
    std::error_code ec;
    bool wrote = false;
    // A save that had no data left no backup: it comes back empty.
    if (!backup.empty()) {
        bool ok = false;
        const std::vector<uint8_t> data = platform::read_bytes(backup, &ok);
        if (!ok || data.empty()) {
            if (err) *err = "cannot read " + path_utf8(backup);
            return SaveEdit::Unreadable;
        }
        if (fs::exists(p, ec)) {
            // Its own file, which could not be removed when it was deleted, will do; another is left alone.
            if (platform::read_bytes(p, &ok) != data || !ok) {
                if (err) *err = path_utf8(p) + " is there already";
                return SaveEdit::WriteFailed;
            }
        } else {
            if (!platform::write_file_atomic(p, data.data(), data.size(), err)) return SaveEdit::WriteFailed;
            wrote = true;
        }
    }
    const std::string when = it->second.deleted_at;
    it->second.deleted = false;
    it->second.deleted_at.clear();
    if (!persist_locked(err)) {
        it->second.deleted = true;
        it->second.deleted_at = when;
        if (wrote) fs::remove(p, ec); // as it was: deleted, with no file
        return SaveEdit::WriteFailed;
    }
    touch();
    PV_LOG("save '%s' brought back%s", save_id.c_str(), backup.empty() ? " (no data)" : "");
    return SaveEdit::Ok;
}

bool SaveLibrary::swap_undoable(const std::string& game_id, const std::string& named, const std::string& previous) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    const auto cur = m_cartridges.find(game_id);
    if (cur == m_cartridges.end() || cur->second != named) return false;
    const auto prev = m_saves.find(previous);
    return prev != m_saves.end() && !prev->second.deleted && prev->second.game_id == game_id;
}

// ---------------------------------------------------------------------------
// backups
// ---------------------------------------------------------------------------

bool SaveLibrary::add_backup_locked(const std::string& save_id, const std::vector<uint8_t>& data, BackupAdded* added,
                                    std::string* err) {
    *added = {};
    const fs::path dir = backups_dir_locked(save_id);
    const std::vector<BackupFile> have = scan_backups(dir);
    fs::path replaces;
    if (!have.empty()) {
        bool ok = false;
        const std::vector<uint8_t> newest = platform::read_bytes(have.back().path, &ok);
        if (ok && newest == data) return true; // already the newest backup
        // Only the clock ticked: bring the newest backup up to date instead of
        // adding one, so sessions without a save don't push out older progress.
        if (bool has_clock = false; ok && clock_only_differs(newest, data, &has_clock)) {
            if (!has_clock) return true;
            replaces = have.back().path;
        }
    }
    // Name it after the time, and always after the newest one, even within the
    // same second or if the clock went back.
    BackupName name{platform::timestamp_compact(), 1};
    if (!have.empty() && !(have.back().name < name)) name = BackupName{have.back().name.stamp, have.back().name.k + 1};
    const fs::path target = dir / path_from_utf8(backup_file_name(name));
    if (!platform::write_file_atomic(target, data.data(), data.size(), err)) return false;
    *added = BackupAdded{target, replaces};
    touch();
    return true;
}

void SaveLibrary::settle_backups_locked(const std::string& save_id, const BackupAdded& added) {
    std::error_code ec;
    if (!added.replaces.empty()) {
        bool ok = false;
        std::string err;
        const std::vector<uint8_t> data = platform::read_bytes(added.file, &ok);
        if (!ok || !platform::write_file_atomic(added.replaces, data.data(), data.size(), &err)) {
            // Both stay, and no older progress goes for a clock.
            PV_LOG("backup %s stays beside the one it brings up to date: %s", path_utf8(added.file).c_str(), err.c_str());
            touch();
            return;
        }
        fs::remove(added.file, ec);
        if (ec) PV_LOG("cannot drop %s: %s", path_utf8(added.file).c_str(), ec.message().c_str());
    }
    const std::vector<BackupFile> have = scan_backups(backups_dir_locked(save_id));
    for (size_t i = 0; i + kBackupsKept < have.size(); i++) {
        fs::remove(have[i].path, ec);
        if (ec) PV_LOG("cannot drop old backup %s: %s", path_utf8(have[i].path).c_str(), ec.message().c_str());
    }
    touch();
}

fs::path SaveLibrary::newest_backup_locked(const std::string& save_id) const {
    const std::vector<BackupFile> have = scan_backups(backups_dir_locked(save_id));
    return have.empty() ? fs::path() : have.back().path;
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
    if (!size_fits(format_for_game(it->second.game_id), p, data.size(), err)) return false; // it would push out a good one
    if (data.empty()) return true;
    BackupAdded added;
    if (!add_backup_locked(save_id, data, &added, err)) return false;
    if (!added.file.empty()) settle_backups_locked(save_id, added);
    return true;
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
    if (refuse_missing_game(it->second.game_id, err)) return SaveEdit::WrongGame;
    if (m_locks.count(save_id)) return SaveEdit::Locked;
    // Read the backup first: it may be the oldest one, dropped once the restore is done.
    bool ok = false;
    std::vector<uint8_t> restored = platform::read_bytes(backup, &ok);
    if (!ok || restored.empty()) {
        if (err) *err = "cannot read " + path_utf8(backup);
        return SaveEdit::Unreadable;
    }
    // Only a save of this game's size goes back, and for a Game Boy Advance game only a whole one
    // (its own clock kept, none for a game without one).
    const SaveFormat format = format_for_game(it->second.game_id);
    if (const ImportCheck c = restore_check(format, backup, &restored, err); c != ImportCheck::Ok)
        return c == ImportCheck::WrongSize ? SaveEdit::WrongSize : SaveEdit::BadChecksum;
    const fs::path p = canonical_locked(it->second);
    std::error_code ec;
    BackupAdded added;
    if (fs::is_regular_file(p, ec)) {
        std::vector<uint8_t> current = platform::read_bytes(p, &ok);
        if (!ok) {
            if (err) *err = "cannot read " + path_utf8(p);
            return SaveEdit::Unreadable;
        }
        // So the restore can itself be undone.
        if (!current.empty() && !add_backup_locked(save_id, current, &added, err)) return SaveEdit::WriteFailed;
        // A backup from before the clock was part of the save: the cartridge keeps its clock.
        keep_current_clock(format, current, &restored);
    }
    // Until this write is done no backup goes, so a restore that fails can be tried again.
    if (!platform::write_file_atomic(p, restored.data(), restored.size(), err)) return SaveEdit::WriteFailed;
    settle_backups_locked(save_id, added);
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
    const SaveRecord marks = it->second;
    return add_save_locked(marks.game_id, &data, "", false, new_id, err, &marks);
}

bool SaveLibrary::mark_linked(const std::string& save_id, std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end()) {
        if (err) *err = "no save '" + save_id + "'";
        return false;
    }
    if (it->second.linked) return true;
    it->second.linked = true;
    if (!persist_locked(err)) {
        it->second.linked = false;
        return false;
    }
    touch();
    PV_LOG("save '%s' marked as played linked", save_id.c_str());
    return true;
}

bool SaveLibrary::mark_gift(const std::string& save_id, const std::string& gift_id, std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end() || gift_id.empty() || gift_id.find_first_of(",\n") != std::string::npos) {
        if (err) *err = "no save '" + save_id + "' or no gift";
        return false;
    }
    std::vector<std::string>& gifts = it->second.gifts;
    if (std::find(gifts.begin(), gifts.end(), gift_id) != gifts.end()) return true;
    gifts.push_back(gift_id);
    if (!persist_locked(err)) {
        gifts.pop_back();
        return false;
    }
    touch();
    PV_LOG("save '%s' has the event gift %s", save_id.c_str(), gift_id.c_str());
    return true;
}

void SaveLibrary::expect_gift(const std::string& save_id, const std::string& gift_id) {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<std::string>& gifts = m_expected_gifts[save_id];
    if (std::find(gifts.begin(), gifts.end(), gift_id) == gifts.end()) gifts.push_back(gift_id);
}

void SaveLibrary::settle_gifts(const std::string& save_id, bool stored) {
    std::vector<std::string> gifts;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const auto it = m_expected_gifts.find(save_id);
        if (it == m_expected_gifts.end()) return;
        gifts = std::move(it->second);
        m_expected_gifts.erase(it);
    }
    for (const std::string& g : gifts) {
        std::string err;
        if (!stored) PV_LOG("save '%s' was not stored: the event gift %s can be traded to it again", save_id.c_str(), g.c_str());
        else if (!mark_gift(save_id, g, &err)) PV_LOG("save '%s' could not be marked with the event gift %s: %s", save_id.c_str(), g.c_str(), err.c_str());
    }
}

bool SaveLibrary::has_gift(const std::string& save_id, const std::string& gift_id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto in = [&](const std::vector<std::string>& gifts) { return std::find(gifts.begin(), gifts.end(), gift_id) != gifts.end(); };
    if (const auto it = m_saves.find(save_id); it != m_saves.end() && in(it->second.gifts)) return true;
    const auto e = m_expected_gifts.find(save_id);
    return e != m_expected_gifts.end() && in(e->second);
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
    const std::string info = platform::read_text(dir / "INFO.txt");
    const std::string save_id = info_value(info, "save");
    SaveRecord marks;
    marks.linked = info_value(info, "linked") == "1";
    for (std::string rest = info_value(info, "gifts"); !rest.empty();) {
        const size_t comma = rest.find(',');
        if (comma != 0) marks.gifts.push_back(rest.substr(0, comma));
        rest = comma == std::string::npos ? std::string() : rest.substr(comma + 1);
    }
    SaveEdit r;
    std::string id;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto rec = m_saves.find(save_id);
        const std::string game_id = rec != m_saves.end() ? rec->second.game_id : path_utf8(q.file.stem());
        // A Game Boy Advance copy only as a whole save, its clock that of now; an erased flash is none.
        // The clock set aside with any other copy comes back with it.
        std::string clock_note;
        if (!set_aside_form(format_for_game(game_id), q.file, unix_now(), &data, err, &clock_note)) return SaveEdit::BadChecksum;
        if (!clock_note.empty())
            PV_LOG("set-aside copy %s recovered without its clock: %s", path_utf8(dir).c_str(), clock_note.c_str());
        if (rec != m_saves.end()) {
            marks.linked = marks.linked || rec->second.linked;
            for (const std::string& g : rec->second.gifts)
                if (std::find(marks.gifts.begin(), marks.gifts.end(), g) == marks.gifts.end()) marks.gifts.push_back(g);
        }
        r = add_save_locked(game_id, &data, "", false, &id, err, &marks);
    }
    if (r != SaveEdit::Ok) return r;
    if (new_id) *new_id = id;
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
    if (!m_rom_folder.empty()) {
        Json scan = Json::object();
        scan.set("folder", m_rom_folder);
        scan.set("version", kRomScanVersion);
        Json files = Json::array();
        for (const RomEntry& e : m_rom_files) {
            Json f = Json::object();
            f.set("path", e.path);
            f.set("size", (double)e.size);
            f.set("mtime", e.mtime);
            if (!e.game_id.empty()) f.set("gameId", e.game_id);
            if (!e.inner.empty()) f.set("inner", e.inner);
            if (!e.sha1.empty()) f.set("sha1", e.sha1);
            if (!e.like.empty()) f.set("like", e.like);
            if (!e.like_detail.empty()) f.set("likeDetail", e.like_detail);
            if (!e.problem.empty()) f.set("problem", e.problem);
            if (!e.disc_id.empty()) f.set("discId", e.disc_id);
            if (e.disc_revision >= 0) f.set("discRevision", e.disc_revision);
            if (!e.ra_hash.empty()) f.set("raHash", e.ra_hash);
            if (e.bios) f.set("bios", true);
            if (!e.ds_file.empty()) f.set("dsFile", e.ds_file);
            if (e.not_rom) f.set("notRom", true);
            if (!e.not_game.empty()) f.set("notGame", e.not_game);
            if (!e.not_game_label.empty()) f.set("notGameLabel", e.not_game_label);
            files.push_back(f);
        }
        scan.set("files", files);
        j.set("romScan", scan);
    }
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
        if (kv.second.linked) s.set("linked", true);
        if (!kv.second.gifts.empty()) {
            Json gifts = Json::array();
            for (const std::string& g : kv.second.gifts) gifts.push_back(g);
            s.set("gifts", gifts);
        }
        if (!kv.second.layout.empty()) s.set("layout", kv.second.layout);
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
        if (kv.second.storing) l.set("storing", true);
        locks.set(kv.first, l);
    }
    j.set("locks", locks);
    std::string e;
    bool ok = m_write_metadata ? m_write_metadata(m_paths.library(), j.dump(), &e)
                               : platform::write_text_atomic(m_paths.library(), j.dump(), &e);
    if (!ok && e.empty()) e = "cannot write " + path_utf8(m_paths.library());
    if (!ok) PV_LOG("cannot write library.json: %s", e.c_str());
    if (err) *err = e;
    return ok;
}

} // namespace pv::app
