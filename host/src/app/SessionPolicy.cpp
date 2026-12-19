#include "SessionPolicy.hpp"

#include "CableRelay.hpp"
#include "Collection.hpp"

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

CoreChoice core_for_start(const CatalogGame& game, bool with_cable, bool sgb_allowed) {
    if (!with_cable && sgb_allowed && game.super_game_boy && game.platform == "gb" && game.core == "gambatte" &&
        collection::super_game_boy_title(game.id))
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

OffTimes off_times(bool has_own_save, bool closing) {
    if (!closing) return {3000, 2000};
    return has_own_save ? OffTimes{3000, 1500} : OffTimes{900, 900};
}

int closing_budget_ms(bool has_own_save, int paks, bool hurry) {
    const OffTimes t = off_times(has_own_save, true);
    return t.flush + t.exit + (hurry ? 0 : kSlowQuitExtraMs) + 500 + (paks > 0 ? 500 : 0);
}

QuitWait quit_wait(const OffTimes& times, const QuitSigns& s) {
    if (s.kill_asked) return QuitWait::GiveUp;
    const int64_t limit = (int64_t)times.flush + times.exit;
    if (s.elapsed_ms < limit) return QuitWait::Wait;
    if (s.hurry || s.elapsed_ms >= limit + kSlowQuitExtraMs) return QuitWait::GiveUp;
    // Past the usual limit: still writing or logging, or already past its save and unloading.
    if (s.since_work_ms >= 0 && s.since_work_ms < kQuitQuietMs) return QuitWait::Wait;
    return s.past_save ? QuitWait::Wait : QuitWait::GiveUp;
}

bool quit_log_past_save(const std::string& log) {
    const size_t unloading = log.rfind("[Core] Unloading game");
    if (unloading == std::string::npos) return false;
    const size_t began = log.rfind("[SRAM] Saving RAM");
    if (began == std::string::npos) return true; // nothing written through RetroArch
    const size_t done = log.rfind("[SRAM] Saved successfully");
    return done != std::string::npos && done > began && unloading > done;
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

bool gba_restart_ask_stands(bool game_on_stage, bool turning_off, bool has_gba) { return game_on_stage && !turning_off && has_gba; }

GbaResetNote gba_reset_note(int sent_before, int sent_now, int failed_before, int failed_now, double waited_s) {
    if (sent_now > sent_before) return GbaResetNote::Restarted;
    if (failed_now > failed_before || waited_s > kGbaResetNoteWaitS) return GbaResetNote::Failed;
    return GbaResetNote::Wait;
}

GbaRestartStep gba_restart_step(const GbaRestartWait& w) {
    if (!w.game_on_stage || w.turning_off || w.dialog_open) return GbaRestartStep::Drop;
    if (w.was_shown && w.shown_s < 0) return GbaRestartStep::Drop; // its window went again
    if (w.shown_s >= kGbaRestartSettleS && w.ours_in_front) return GbaRestartStep::Restart;
    return w.waited_s > kGbaRestartWaitS ? GbaRestartStep::Drop : GbaRestartStep::Wait;
}

} // namespace pv::app
