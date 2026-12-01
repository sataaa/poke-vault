#include "SessionPolicy.hpp"

namespace pv::app {

bool flush_allows_commit(bool acked, uint32_t status) { return acked && status == 0; }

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
