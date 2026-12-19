#include "Onboarding.hpp"

namespace pv::app::onboard {

Step step_at(int index) {
    if (index <= 0) return Step::Name;
    if (index >= kSteps - 1) return Step::Firewall;
    return static_cast<Step>(index);
}

int index_of(Step step) { return static_cast<int>(step); }

int next_step(int index) { return index + 1 < kSteps ? (index < 0 ? 0 : index + 1) : -1; }

int back_step(int index) { return index > 0 ? index - 1 : 0; }

bool opens_setup(const std::string& open) {
    return open == "setup-runtime" || open == "setup-achievements" || open.rfind("setup-firewall", 0) == 0;
}

int start_step(bool have_profile, const std::string& open) {
    if (!have_profile) return index_of(Step::Name);
    if (open.rfind("setup-firewall", 0) == 0) return index_of(Step::Firewall);
    if (open == "setup-achievements") return index_of(Step::Achievements);
    return index_of(Step::Runtime);
}

RaView ra_view(bool signed_in, bool busy, bool failed) {
    if (signed_in) return RaView::SignedIn;
    if (busy) return RaView::SigningIn;
    return failed ? RaView::Failed : RaView::Pitch;
}

RaPrimary ra_primary(RaView view) { return view == RaView::SignedIn ? RaPrimary::Next : RaPrimary::SignIn; }

RaAction ra_action(RaView view, RaPress press) {
    switch (press) {
    case RaPress::Primary:
        if (view == RaView::SignedIn) return RaAction::Leave;
        return view == RaView::SigningIn ? RaAction::None : RaAction::OpenSignIn;
    case RaPress::CreateAccount: return view == RaView::SignedIn ? RaAction::None : RaAction::OpenCreatePage;
    case RaPress::Skip: return view == RaView::SignedIn ? RaAction::None : RaAction::Leave;
    }
    return RaAction::None;
}

bool ra_skip_shown(RaView view) { return view != RaView::SignedIn; }

} // namespace pv::app::onboard
