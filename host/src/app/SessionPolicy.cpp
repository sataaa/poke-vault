#include "SessionPolicy.hpp"

#include "CableRelay.hpp"

namespace pv::app {

PlayRoute play_route(const std::string& system, const std::string& core, bool has_session_layout, bool has_rom) {
    if (has_session_layout && has_rom && ((system == "gb" && core == "gambatte") || (system == "gba" && core == "mgba") ||
                                       (system == "n64" && core == "mupen64plus_next") || (system == "gc" && core == "dolphin")))
        return PlayRoute::Runtime;
    return PlayRoute::None;
}

bool has_session_layout(const std::string& game_id) {
    const SaveFormat f = format_for_game(game_id);
    // Stadium and Stadium 2: their own save as the core's .srm, one cartridge beside the ROM (a Gen 2
    // cartridge without its clock block, which stays in the library).
    // Gen 3: the 128 KiB flash as mGBA's .srm (its clock is the computer's).
    return f == SaveFormat::Gen1 || f == SaveFormat::GoldSilver || f == SaveFormat::Crystal || f == SaveFormat::Stadium ||
           is_gen3_format(f) || f == SaveFormat::GameCube;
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
