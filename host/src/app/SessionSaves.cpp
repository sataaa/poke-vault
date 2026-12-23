#include "SessionSaves.hpp"

#include <algorithm>
#include <functional>

#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "DolphinSession.hpp"
#include "N64Stage.hpp"

namespace pv::app {

namespace {

std::string lower_ext(const fs::path& p) {
    std::string ext = p.extension().string();
    for (char& c : ext) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return ext;
}

// The game a Game Boy Advance save in Dolphin's folder belongs to: Dolphin names it after the ROM
// ("<ROM file name without extension>-2.sav"). Empty when no scanned ROM has that name.
std::string gba_save_game(const SaveLibrary& library, const fs::path& save) {
    const std::string stem = platform::path_utf8(save.stem());
    for (const RomEntry& e : library.rom_scan(nullptr)) {
        if (e.game_id.empty()) continue;
        for (const std::string& name : {e.path, e.inner})
            if (!name.empty() && platform::path_utf8(platform::path_from_utf8(name).stem()) + "-2" == stem) return e.game_id;
    }
    return {};
}

// Whether `file` holds exactly the bytes of one of the game's saves: nothing to keep then.
bool same_as_a_save(const SaveLibrary& library, const std::string& game, const fs::path& file) {
    bool ok = false;
    const std::vector<uint8_t> data = platform::read_bytes(file, &ok);
    if (!ok) return false;
    std::vector<std::string> ids;
    if (has_own_save(game)) ids.push_back(library.cartridge_save(game)); // never listed with the others
    for (const SaveRecord& r : library.saves_for_game(game)) ids.push_back(r.id);
    for (const std::string& id : ids) {
        bool read = false;
        if (!id.empty() && platform::read_bytes(library.canonical_path(id), &read) == data && read) return true;
    }
    return false;
}

// Whether `file` holds exactly the bytes of a copy already set aside for this save's game.
bool already_set_aside(const SaveLibrary& library, const std::string& save, const fs::path& file) {
    bool ok = false;
    const std::vector<uint8_t> data = platform::read_bytes(file, &ok);
    if (!ok) return false;
    std::string game = save;
    if (const auto r = library.record(save)) game = r->game_id;
    for (const QuarantinedCopy& q : library.list_quarantined(game)) {
        bool read = false;
        if (platform::read_bytes(q.file, &read) == data && read) return true;
    }
    return false;
}

bool all_digits(const std::string& s) { return !s.empty() && s.find_first_not_of("0123456789") == std::string::npos; }

// The game a session folder is of: "<game>-<n>", or "<game>-<n>-<date>-<time>" for one kept because a
// copy could not be set aside. Empty for any other folder: not the app's to remove.
std::string game_of_slot(std::string name) {
    auto cut = [&name] { // the last part, digits only, off the name
        const size_t dash = name.rfind('-');
        if (dash == std::string::npos || dash == 0 || !all_digits(name.substr(dash + 1))) return std::string();
        const std::string part = name.substr(dash + 1);
        name.resize(dash);
        return part;
    };
    const std::string last = cut();
    if (last.empty()) return {};
    const std::string slot = name;
    if (last.size() == 6 && cut().size() == 8 && !cut().empty()) return name;
    return slot;
}

} // namespace

bool clear_session_slot(SaveLibrary& library, const std::string& game, const std::string& instance, std::string* err) {
    const fs::path dir = library.paths().sessions() / platform::path_from_utf8(instance);
    const fs::path saves = dir / "saves";
    auto fail = [&](const std::string& why) {
        if (err) *err = why;
        PV_LOG("[%s] session folder kept: %s", instance.c_str(), why.c_str());
        return false;
    };
    // Its copies are what the next start of the app finishes storing.
    if (library.store_waiting_in(instance)) return fail("its saves wait to finish storing at the next start");
    std::error_code ec;
    struct Copy {
        fs::path file;
        std::string save; // under this save's name; its game is what recovery creates a save of
    };
    std::vector<Copy> copies;
    // A partial listing may miss a copy: nothing is removed then.
    auto list = [&](const fs::path& folder, bool deep, const std::function<void(const fs::path&)>& take) {
        if (!fs::exists(folder, ec)) {
            ec.clear();
            return true;
        }
        std::error_code e;
        if (deep) {
            for (auto it = fs::recursive_directory_iterator(folder, e); !e && it != fs::recursive_directory_iterator(); it.increment(e))
                if (it->is_regular_file(ec)) take(it->path());
        } else {
            for (auto it = fs::directory_iterator(folder, e); !e && it != fs::directory_iterator(); it.increment(e))
                take(it->path());
        }
        if (e) return fail(platform::path_utf8(folder) + ": " + e.message());
        return true;
    };
    // The game runtime's save files.
    // A plain file (not a link, not a folder): only those are set aside.
    auto plain = [](const fs::path& p) {
        std::error_code e;
        return fs::symlink_status(p, e).type() == fs::file_type::regular;
    };
    // The game runtime's files: its saves (.srm, .eep, .fla, .sra, .mpk ...) and whatever else it left
    // there, in any folder of its own, all set aside. A clock (.rtc) beside its .srm goes with it.
    if (!list(saves, true, [&](const fs::path& p) {
            if (!plain(p)) return;
            if (lower_ext(p) == ".rtc") {
                fs::path srm = p;
                srm.replace_extension(".srm");
                std::error_code e;
                if (fs::is_regular_file(srm, e)) return;
            }
            copies.push_back({p, game});
        }))
        return false;
    // Dolphin's: every file in its GameCube folder (the memory card files, whatever their names), but
    // the console's own settings (SRAM.raw, no game's), and the Game Boy Advance saves.
    const fs::path user = dir / "User";
    if (!list(user / "GC", true, [&](const fs::path& p) {
            if (!plain(p)) return;
            if (p.parent_path() == user / "GC" && platform::path_utf8(p.filename()) == "SRAM.raw") return;
            copies.push_back({p, game});
        }))
        return false;
    if (!list(dolphin::gba_saves_dir(user), false, [&](const fs::path& p) {
            if (!plain(p)) return;
            const std::string g = lower_ext(p) == ".sav" ? gba_save_game(library, p) : std::string();
            copies.push_back({p, g.empty() ? "unknown-game-boy-advance" : g});
        }))
        return false;
    for (const Copy& c : copies) {
        // A copy that is a save as the library has it is no progress of its own.
        if (same_as_a_save(library, c.save, c.file)) continue;
        // One already set aside (a start before this one set it aside, then could not remove the folder).
        if (already_set_aside(library, c.save, c.file)) {
            fs::remove(c.file, ec);
            ec.clear();
            continue;
        }
        // The original slot is unknown. Recovery always creates a new save for this game.
        if (library.quarantine(c.save, instance, c.file, err).empty())
            return fail(err && !err->empty() ? *err : "cannot set aside " + platform::path_utf8(c.file));
    }
    ec.clear();
    // Then the Transfer Pak cartridge's copy left in a stage: the cartridge is moved only once
    // every copy of the game went aside, and nothing is removed while one of them is still in the folder.
    const n64::Stage stage = n64::stage_plan(dir, game);
    const fs::file_status cart_status = fs::status(stage.cart_save, ec);
    if (cart_status.type() == fs::file_type::not_found) ec.clear();
    if (fs::is_regular_file(cart_status)) {
        // It goes back to the save it came from; with no note, or one naming no save here, it is
        // kept under a name that says so.
        std::string cart = n64::staged_cart_save_id(stage);
        if (cart.empty() || !library.record(cart)) {
            PV_LOG("[%s] the Transfer Pak cartridge's copy names %s: set aside as an unknown cartridge", instance.c_str(),
                   cart.empty() ? "no save" : ("an unknown save '" + cart + "'").c_str());
            cart = "unknown-cartridge";
        }
        if (library.quarantine(cart, instance, stage.cart_save, err).empty())
            return fail(err && !err->empty() ? *err : "cannot set aside " + platform::path_utf8(stage.cart_save));
    } else if (ec) {
        return fail(platform::path_utf8(stage.cart_save) + ": " + ec.message());
    }
    fs::remove_all(dir, ec);
    if (ec) return fail(platform::path_utf8(dir) + ": " + ec.message());
    return true;
}

int clear_leftover_sessions(SaveLibrary& library) {
    const fs::path root = library.paths().sessions();
    std::error_code ec;
    std::vector<std::string> slots;
    for (auto it = fs::directory_iterator(root, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        std::error_code e;
        // A link or junction is not a folder the app made: left alone.
        if (it->symlink_status(e).type() == fs::file_type::directory) slots.push_back(platform::path_utf8(it->path().filename()));
    }
    int cleared = 0;
    for (const std::string& instance : slots) {
        const std::string game = game_of_slot(instance);
        if (game.empty()) continue;
        std::string err;
        if (clear_session_slot(library, game, instance, &err)) {
            PV_LOG("[%s] session folder left by an earlier run: cleared", instance.c_str());
            cleared++;
        }
    }
    return cleared;
}

LinkSave take_link_save(const fs::path& named, const fs::path& working, std::string* err) {
    std::error_code ec;
    if (named.empty() || named.lexically_normal() == working.lexically_normal() || !fs::is_regular_file(named, ec)) return LinkSave::InPlace;
    // Through a temporary file: a copy that breaks off never leaves half a save in its place.
    bool read = false;
    const std::vector<uint8_t> data = platform::read_bytes(named, &read);
    if (!read) *err = "cannot read " + platform::path_utf8(named);
    return read && platform::write_file_atomic(working, data.data(), data.size(), err) ? LinkSave::Taken : LinkSave::Failed;
}

SessionSaves::Open SessionSaves::open() {
    // One save or several: a game starts only once its locks are in library.json. Without them a
    // host that ended early would not find the working copies again.
    switch (m_library.acquire_all(m_uses, m_instance_id, &m_problem_save, &m_error)) {
    case LockResult::Ok: break;
    case LockResult::InUse: return Open::InUse;
    case LockResult::NoSuchSave: return Open::Failed;
    case LockResult::Waiting:
        m_waiting_save = true;
        return Open::Failed;
    case LockResult::NotRecorded:
        PV_LOG("[%s] not started: the save locks could not be recorded: %s", m_instance_id.c_str(), m_error.c_str());
        m_not_recorded = true;
        return Open::Failed;
    }
    m_locked = true;
    for (const SaveUse& u : m_uses) {
        if (u.port > 0) {
            const std::optional<SaveRecord> r = m_library.record(u.save_id);
            // A whole Game Boy save of its own game's generation and layout (Red, Blue, Yellow; Gold and
            // Silver; Crystal), of a game this Transfer Pak takes; format and validity from one read.
            const SaveFormat f = r ? format_for_game(r->game_id) : SaveFormat::Unknown;
            bool read = false;
            std::vector<uint8_t> data = platform::read_bytes(m_library.canonical_path(u.save_id), &read);
            const SaveFormat in_file = read ? detect_format(data) : SaveFormat::Unknown;
            const bool game_boy = f == SaveFormat::Gen1 || f == SaveFormat::GoldSilver || f == SaveFormat::Crystal;
            const bool taken = !m_cart_games_set || (r && std::find(m_cart_games.begin(), m_cart_games.end(), r->game_id) != m_cart_games.end());
            const bool whole = game_boy && taken && in_file == f && summarize_bytes(std::move(data)).valid;
            if (!whole) {
                m_problem_save = u.save_id;
                m_error = "save '" + u.save_id + "' cannot be used in a Transfer Pak";
                return Open::Unusable;
            }
        }
    }
    for (const SaveUse& u : m_uses) {
        std::string err;
        if (!m_library.backup_before_session(u.save_id, &err)) {
            if (err.empty()) err = "unknown error";
            PV_LOG("[%s] backup of save '%s' failed: %s", m_instance_id.c_str(), u.save_id.c_str(), err.c_str());
            m_backup_error += (m_backup_error.empty() ? "" : "; ") + err;
        }
    }
    for (const SaveUse& u : m_uses) {
        if (!m_library.prepare_working_copy(u.save_id, u.working, &m_error)) {
            m_problem_save = u.save_id;
            return Open::Failed;
        }
    }
    return Open::Ok;
}

CommitResult SessionSaves::commit() { return m_library.commit_all(m_uses); }

NotOpened SessionSaves::not_opened(Open opened) const {
    if (opened == Open::InUse) return {SessionProblem::SaveInUse, m_problem_save};
    if (opened == Open::Failed && m_not_recorded) return {SessionProblem::SaveNotRecorded, m_error};
    if (opened == Open::Failed && m_waiting_save) return {SessionProblem::SaveWaiting, m_problem_save};
    return {SessionProblem::SavePrepareFailed, m_error};
}

bool SessionSaves::changed() const {
    for (const SaveUse& u : m_uses)
        if (m_library.differs_from_canonical(u.save_id, u.working)) return true;
    return false;
}

std::vector<SetAside> SessionSaves::set_aside() {
    std::vector<SetAside> out;
    m_error.clear();
    for (const SaveUse& u : m_uses) {
        // A copy the next start needs to finish storing its set stays where it is.
        if (m_locked && m_library.store_waiting(u.save_id)) continue;
        std::string err;
        const fs::path file = m_library.quarantine(u.save_id, m_instance_id, u.working, &err);
        if (!file.empty()) out.push_back({u.save_id, file});
        if (!err.empty()) m_error += (m_error.empty() ? "" : "; ") + err;
    }
    return out;
}

bool SessionSaves::waiting() const {
    if (!m_locked) return false;
    for (const SaveUse& u : m_uses)
        if (m_library.store_waiting(u.save_id)) return true;
    return false;
}

void SessionSaves::close() {
    if (m_locked) m_library.release_all(m_uses);
    m_locked = false;
}

} // namespace pv::app
