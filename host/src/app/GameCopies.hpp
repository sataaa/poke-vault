// Two copies of one game at once (the Trading Card Games duel and trade with a copy of
// themselves): which copy a start is, what a session is called, which saves the second copy may
// take and where the account goes. Plain rules, no Windows or Siv3D code, so they can be tested
// on their own.
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "RetroArchConfig.hpp"

namespace pv::app {

struct SaveRecord;

namespace copies {

// At most this many copies of one game run at once (the stage's four handhelds count each copy).
constexpr int kMaxCopies = 2;

// A running game's session id: its game id, with its copy number after the first
// ("poketcg" for the first copy, "poketcg#2" for the second).
std::string session_id(const std::string& game_id, int copy);
// And back: the game id and the copy number of a session id (a plain game id is its first copy).
std::string game_of_session(const std::string& session_id);
int copy_of_session(const std::string& session_id);

// The copy number a new start of a game takes, given the copies of it already running: the lowest
// one free (1 when none runs), 0 when kMaxCopies already run.
int next_copy(const std::vector<int>& running);

// Whether a running game's menu offers "Play a second copy": a handheld game whose cable group
// links it with itself, with one copy running, room on the stage and no other start waiting.
bool second_copy_offered(bool self_link, bool handheld, int copies_running, bool at_cap, bool start_waiting);

// Only the first copy plays with the RetroAchievements account: one account never runs one game
// twice at once (the service's rules), and no unlock is counted twice.
bool copy_gets_account(int copy);
// What a copy starts with: the account signed in for the first copy, none for any other.
std::optional<SessionAccount> account_for_copy(int copy, const std::optional<SessionAccount>& signed_in);

// A start that is not simply a game's first copy on its cartridge's save: which copy, and the save
// it plays (empty: the cartridge's).
struct Start {
    int copy = 1;
    std::string save_id;
};
// The save a start plays: its own when it names one, else the cartridge's.
std::string save_to_play(const Start* start, const std::string& cartridge);
// A running copy starting again (another core, the cable): the same copy on the same save, so a
// second copy never lands on the cartridge's save nor takes the first copy's number.
Start restart_of(int copy, const std::string& save_playing);

// A row of the second copy's save picker: a save of the game, or a new empty save (save_id empty).
struct SaveChoice {
    std::string save_id; // empty: a new empty save
    bool in_use = false; // a running game holds it: shown, never picked
    bool in_cartridge = false;
};
// The picker's rows: a new empty save first, then every save of the game (oldest first, as the
// library lists them), each marked in use when `locked` says a running game holds it.
std::vector<SaveChoice> save_choices(const std::vector<SaveRecord>& saves, const std::string& cartridge,
                                     const std::function<bool(const std::string&)>& locked);
// Whether row `row` can start the second copy: a free save, or the new empty save. One save, one
// running copy: a save in use is refused.
bool can_pick(const std::vector<SaveChoice>& rows, int row);
// The row the picker opens on: the new empty save (row 0), which never takes the other copy's game.
int first_choice(const std::vector<SaveChoice>& rows);
// The saves changed while the picker is open: the row of the save that was picked among `fresh`
// (still free), else the new empty save.
int keep_choice(const std::vector<SaveChoice>& before, int picked, const std::vector<SaveChoice>& fresh);

} // namespace copies
} // namespace pv::app
