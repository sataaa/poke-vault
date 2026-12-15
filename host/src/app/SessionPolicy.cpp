#include "SessionPolicy.hpp"

namespace pv::app {

PlayRoute play_route(const std::string& system, const std::string& core, bool has_session_layout, bool has_rom) {
    if (has_session_layout && has_rom && ((system == "gb" && core == "gambatte") || (system == "gba" && core == "mgba") ||
                                       (system == "n64" && core == "mupen64plus_next")))
        return PlayRoute::Runtime;
    return PlayRoute::None;
}

bool has_session_layout(const std::string& game_id) {
    const SaveFormat f = format_for_game(game_id);
    // Stadium and Stadium 2: their own save as the core's .srm, one cartridge beside the ROM (a Gen 2
    // cartridge without its clock block, which stays in the library).
    // Gen 3: the 128 KiB flash as mGBA's .srm (its clock is the computer's).
    return f == SaveFormat::Gen1 || f == SaveFormat::GoldSilver || f == SaveFormat::Crystal || f == SaveFormat::Stadium ||
           is_gen3_format(f);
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

} // namespace pv::app
