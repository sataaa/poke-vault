// The saves of one running game, kept together from start to end: locked, backed up
// and copied, and at the end stored, or set aside, all of them.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "SaveLibrary.hpp"
#include "SessionPolicy.hpp"

namespace pv::app {

// A working copy that was set aside under quarantine/.
struct SetAside {
    std::string save_id;
    fs::path file;
};

// Before reusing a slot, preserve any runtime save missed by stale-lock recovery.
bool clear_session_slot(SaveLibrary& library, const std::string& game, const std::string& instance, std::string* err);

// At start, before any game runs: every session folder a previous run left (the app was killed or
// crashed) is cleared as its slot would be, its runtime saves set aside first. Returns how many went.
int clear_leftover_sessions(SaveLibrary& library);

// A linked Game Boy Advance game may save into another file than its working copy: `named`, the last
// one RetroArch's log names. Once RetroArch has ended, however it ended, that file becomes the working
// copy, whole or not at all, before anything is stored or set aside.
enum class LinkSave {
    InPlace, // the log names no other file, or one that was never written
    Taken,
    Failed,  // `err` says why; `named` still holds the save
};
LinkSave take_link_save(const fs::path& named, const fs::path& working, std::string* err);

// Why a game does not start when its saves could not be opened, with the raw text for Details.
struct NotOpened {
    SessionProblem problem = SessionProblem::None;
    std::string technical;
};

class SessionSaves {
public:
    enum class Open {
        Ok,
        InUse,    // another game has one of them
        Unusable, // a save for a Transfer Pak is empty or damaged
        Failed,   // a save is missing, a copy could not be made, or the locks not be recorded
    };

    SessionSaves(SaveLibrary& library, std::string instance_id, std::vector<SaveUse> uses)
        : m_library(library), m_instance_id(std::move(instance_id)), m_uses(std::move(uses)) {}

    // The games the Nintendo 64 game's Transfer Pak takes: a save of any other game is refused for a
    // port, whatever the picker let through.
    void take_carts_of(std::vector<std::string> games) {
        m_cart_games = std::move(games);
        m_cart_games_set = true;
    }

    // Locks every save or none, then backs up and copies each one. A failed backup does not
    // stop the game, see backup_error(). After a failure the caller still calls close().
    Open open();
    const std::string& problem_save() const { return m_problem_save; }
    const std::string& error() const { return m_error; }
    const std::string& backup_error() const { return m_backup_error; }
    // open() failed because library.json could not be written: nothing was locked (see error()).
    bool locks_not_recorded() const { return m_not_recorded; }
    // open() failed because a save was left half stored by an earlier session and waits for the
    // next start of the app (problem_save()).
    bool save_waiting() const { return m_waiting_save; }
    // What a session tells of an open() that was not Ok, whichever emulator it starts.
    NotOpened not_opened(Open opened) const;

    CommitResult commit();
    // Moves every working copy to quarantine/. The ones that could not be moved stay where they are: see error().
    std::vector<SetAside> set_aside();
    // Storing left the saves half stored: they keep their locks and working copies (set_aside()
    // leaves them, close() keeps them) until the next start of the app finishes the set.
    bool waiting() const;
    // Whether any working copy is not what the library has.
    bool changed() const;
    // Gives the saves back. Call it last.
    void close();

    bool is_open() const { return m_locked; }
    const std::vector<SaveUse>& uses() const { return m_uses; }

private:
    SaveLibrary& m_library;
    std::string m_instance_id;
    std::vector<SaveUse> m_uses;
    bool m_locked = false;
    std::vector<std::string> m_cart_games;
    bool m_cart_games_set = false;
    bool m_not_recorded = false;
    bool m_waiting_save = false;
    std::string m_problem_save, m_error, m_backup_error;
};

} // namespace pv::app
