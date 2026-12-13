#include "SessionSaves.hpp"

#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"

namespace pv::app {

bool clear_session_slot(SaveLibrary& library, const std::string& game, const std::string& instance, std::string* err) {
    const fs::path dir = library.paths().sessions() / platform::path_from_utf8(instance);
    const fs::path saves = dir / "saves";
    std::error_code ec;
    std::vector<fs::path> copies;
    if (fs::exists(saves, ec)) {
        for (auto it = fs::directory_iterator(saves, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
            auto ext = it->path().extension().string();
            for (char& c : ext) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
            if (ext == ".srm") copies.push_back(it->path());
        }
    }
    if (!ec) {
        for (const auto& copy : copies) {
            // The original slot is unknown. Recovery always creates a new save for this game.
            if (library.quarantine(game, instance, copy, err).empty()) {
                if (err && err->empty()) *err = "cannot set aside " + platform::path_utf8(copy);
                return false;
            }
        }
        fs::remove_all(dir, ec);
    }
    if (ec && err) *err = platform::path_utf8(dir) + ": " + ec.message();
    return !ec;
}

SessionSaves::Open SessionSaves::open() {
    // One save alone plays on even when library.json cannot be written; several depend on it.
    const bool got = m_uses.size() == 1 ? m_library.acquire(m_uses[0].save_id, m_instance_id, m_uses[0].working)
                                        : m_library.acquire_all(m_uses, m_instance_id, &m_problem_save, &m_error);
    if (!got) {
        if (m_uses.size() == 1) m_problem_save = m_uses[0].save_id;
        return m_problem_save.empty() ? Open::Failed : Open::InUse;
    }
    m_locked = true;
    for (const SaveUse& u : m_uses) {
        if (u.port > 0) {
            const std::optional<SaveRecord> r = m_library.record(u.save_id);
            if (!r || format_for_game(r->game_id) != SaveFormat::Gen1 || !m_library.summarize(u.save_id).gen1) {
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
        if (!m_library.prepare_working_copy(u.save_id, u.working, &m_error, u.clock)) {
            m_problem_save = u.save_id;
            return Open::Failed;
        }
    }
    return Open::Ok;
}

CommitResult SessionSaves::commit() { return m_library.commit_all(m_uses); }

bool SessionSaves::changed() const {
    for (const SaveUse& u : m_uses)
        if (m_library.differs_from_canonical(u.save_id, u.working)) return true;
    return false;
}

std::vector<SetAside> SessionSaves::set_aside() {
    std::vector<SetAside> out;
    m_error.clear();
    for (const SaveUse& u : m_uses) {
        std::string err;
        const fs::path file = m_library.quarantine(u.save_id, m_instance_id, u.working, &err);
        if (!file.empty()) out.push_back({u.save_id, file});
        if (!err.empty()) m_error += (m_error.empty() ? "" : "; ") + err;
    }
    return out;
}

void SessionSaves::close() {
    if (m_locked) m_library.release_all(m_uses);
    m_locked = false;
}

} // namespace pv::app
