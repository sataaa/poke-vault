#include "SessionSaves.hpp"

#include <algorithm>

#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "N64Stage.hpp"

namespace pv::app {

bool clear_session_slot(SaveLibrary& library, const std::string& game, const std::string& instance, std::string* err) {
    const fs::path dir = library.paths().sessions() / platform::path_from_utf8(instance);
    const fs::path saves = dir / "saves";
    auto fail = [&](const std::string& why) {
        if (err) *err = why;
        PV_LOG("[%s] session folder kept: %s", instance.c_str(), why.c_str());
        return false;
    };
    std::error_code ec;
    std::vector<fs::path> copies;
    if (fs::exists(saves, ec)) {
        std::error_code list;
        for (auto it = fs::directory_iterator(saves, list); !list && it != fs::directory_iterator(); it.increment(list)) {
            auto ext = it->path().extension().string();
            for (char& c : ext) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
            if (ext == ".srm") copies.push_back(it->path());
        }
        // A partial listing may miss a copy: nothing is removed then.
        if (list) return fail(platform::path_utf8(saves) + ": " + list.message());
    }
    ec.clear();
    // The game's own copies first, then the Transfer Pak cartridge's copy left in a stage: the
    // cartridge is moved only once every copy of the game went aside, and nothing is removed
    // while one of them is still in the folder.
    for (const auto& copy : copies) {
        // The original slot is unknown. Recovery always creates a new save for this game.
        if (library.quarantine(game, instance, copy, err).empty())
            return fail(err && !err->empty() ? *err : "cannot set aside " + platform::path_utf8(copy));
    }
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
