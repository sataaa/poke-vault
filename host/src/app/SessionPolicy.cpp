#include "SessionPolicy.hpp"

#include "CableRelay.hpp"

namespace pv::app {

PlayRoute play_route(const std::string& system, const std::string& core, bool has_session_layout, bool has_rom) {
    return has_session_layout && has_rom && supported_runtime(system, core) ? PlayRoute::Runtime : PlayRoute::None;
}

bool has_session_layout(const std::string& game_id) {
    // Every save layout but "none": the Game Boy cartridge RAM (with its clock for Gold, Silver and
    // Crystal), the Gen 3 flash as mGBA's .srm, Stadium's own save as the core's .srm (with one
    // Transfer Pak cartridge beside the ROM), a GameCube memory card file, a plain battery save.
    return format_for_game(game_id) != SaveFormat::Unknown;
}

bool super_game_boy_game(const std::string& game_id) { return game_id == "pokered" || game_id == "pokeblue"; }

CoreChoice core_for_start(const CatalogGame& game, bool with_cable, bool sgb_allowed) {
    if (!with_cable && sgb_allowed && game.super_game_boy && game.platform == "gb" && game.core == "gambatte" &&
        super_game_boy_game(game.id))
        return {"mgba", true};
    return {game.core, false};
}

bool on_gambatte_for_cable(const CatalogGame& game, bool with_cable, bool sgb_allowed) {
    return with_cable && core_for_start(game, false, sgb_allowed).super_game_boy && !core_for_start(game, true, sgb_allowed).super_game_boy;
}

bool restart_allowed(SessionEnd end, const std::string& commit_error) {
    return end == SessionEnd::TurnedOff && commit_error.empty();
}

RelaunchStep relaunch_step(SessionEnd end, const std::string& commit_error, bool unlocks_taken, bool closing,
                           bool turn_off_wanted) {
    if (closing || turn_off_wanted || !restart_allowed(end, commit_error)) return RelaunchStep::End;
    return unlocks_taken ? RelaunchStep::Start : RelaunchStep::Wait;
}

bool wants_link_port(const std::string& game_id, bool super_game_boy, bool has_relay) {
    return has_relay && !super_game_boy && runtime_link_game(game_id);
}

OffTimes off_times(bool has_own_save, bool closing) {
    if (!closing) return {3000, 2000};
    return has_own_save ? OffTimes{3000, 1500} : OffTimes{900, 900};
}

int closing_budget_ms(bool has_own_save, int paks) {
    const OffTimes t = off_times(has_own_save, true);
    return t.flush + t.exit + (paks > 0 ? 500 : 0);
}

bool exit_allows_commit(bool exited, uint32_t exit_code) { return exited && exit_code == 0; }

SessionEnd turn_off_end(bool exited_cleanly, bool commit_failed) {
    return exited_cleanly && !commit_failed ? SessionEnd::TurnedOff : SessionEnd::ForcedOff;
}

bool should_quarantine(SessionEnd end, bool copy_differs_from_canonical) {
    switch (end) {
    case SessionEnd::TurnedOff: return false;
    case SessionEnd::BootFailed: return copy_differs_from_canonical;
    default: return true;
    }
}

bool dolphin_set_aside(SessionEnd end, bool ran, bool changed) {
    if (!ran) return changed && end != SessionEnd::TurnedOff;
    return should_quarantine(end, changed);
}

bool dolphin_closed_by_player(uint32_t exit_code) { return exit_code == 0; }

bool dolphin_remove_folder(bool scrubbed, bool keep) { return scrubbed && !keep; }

bool dolphin_achievements_ended(bool had_account, bool scrubbed, bool removed) { return had_account && (!scrubbed || !removed); }

} // namespace pv::app
