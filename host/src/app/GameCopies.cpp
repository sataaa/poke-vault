#include "GameCopies.hpp"

#include <algorithm>

#include "SaveLibrary.hpp"

namespace pv::app::copies {

std::string session_id(const std::string& game_id, int copy) {
    return copy <= 1 ? game_id : game_id + "#" + std::to_string(copy);
}

std::string game_of_session(const std::string& session_id) { return session_id.substr(0, session_id.find('#')); }

int copy_of_session(const std::string& session_id) {
    const size_t at = session_id.find('#');
    if (at == std::string::npos || at + 1 >= session_id.size()) return 1;
    int n = 0;
    for (size_t i = at + 1; i < session_id.size(); i++) {
        if (session_id[i] < '0' || session_id[i] > '9' || n > 1000) return 1;
        n = n * 10 + (session_id[i] - '0');
    }
    return n >= 1 ? n : 1;
}

int next_copy(const std::vector<int>& running) {
    for (int n = 1; n <= kMaxCopies; n++)
        if (std::find(running.begin(), running.end(), n) == running.end()) return n;
    return 0;
}

bool second_copy_offered(bool self_link, bool handheld, int copies_running, bool at_cap, bool start_waiting) {
    return self_link && handheld && copies_running == 1 && !at_cap && !start_waiting;
}

bool copy_gets_account(int copy) { return copy <= 1; }

std::optional<SessionAccount> account_for_copy(int copy, const std::optional<SessionAccount>& signed_in) {
    return copy_gets_account(copy) ? signed_in : std::nullopt;
}

std::string save_to_play(const Start* start, const std::string& cartridge) {
    return start && !start->save_id.empty() ? start->save_id : cartridge;
}

Start restart_of(int copy, const std::string& save_playing) { return Start{copy < 1 ? 1 : copy, save_playing}; }

std::vector<SaveChoice> save_choices(const std::vector<SaveRecord>& saves, const std::string& cartridge,
                                     const std::function<bool(const std::string&)>& locked) {
    std::vector<SaveChoice> out;
    out.push_back(SaveChoice{});
    for (const SaveRecord& r : saves) {
        SaveChoice c;
        c.save_id = r.id;
        c.in_use = locked && locked(r.id);
        c.in_cartridge = r.id == cartridge;
        out.push_back(std::move(c));
    }
    return out;
}

bool can_pick(const std::vector<SaveChoice>& rows, int row) {
    return row >= 0 && row < (int)rows.size() && !rows[(size_t)row].in_use;
}

int first_choice(const std::vector<SaveChoice>&) { return 0; }

int keep_choice(const std::vector<SaveChoice>& before, int picked, const std::vector<SaveChoice>& fresh) {
    if (picked <= 0 || picked >= (int)before.size()) return 0;
    const std::string& id = before[(size_t)picked].save_id;
    for (int i = 1; i < (int)fresh.size(); i++)
        if (fresh[(size_t)i].save_id == id) return can_pick(fresh, i) ? i : 0;
    return 0;
}

} // namespace pv::app::copies
