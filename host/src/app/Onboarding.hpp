// The first run's steps, in order, and the RetroAchievements step's choices. Pure: the window
// draws them (HostOnboarding.cpp).
#pragma once

#include <string>

namespace pv::app::onboard {

enum class Step { Name, Runtime, Roms, Achievements, Firewall };
inline constexpr int kSteps = 5;

Step step_at(int index);     // out of range: the nearest end
int index_of(Step step);
// The step after `index`, or -1 when the steps are done; the step before (never below the first).
int next_step(int index);
int back_step(int index);
// Where the first run starts: a new profile at its name; a profile that has one at the game
// runtime; --open setup-achievements or setup-firewall(-continue) at that step.
int start_step(bool have_profile, const std::string& open);
bool opens_setup(const std::string& open); // an --open value that starts on the setup steps

// The RetroAchievements step: optional, never blocking.
enum class RaView {
    Pitch,     // signed out: the pitch, Sign in, Create a free account, Skip for now
    SigningIn, // the sign-in card's request is on its way
    Failed,    // the last try failed (wrong password, offline, ...): its line shown, Skip still there
    SignedIn,  // the account's name, the subsets note, and Next
};
RaView ra_view(bool signed_in, bool busy, bool failed);
// The primary: Sign in until the account is there, then Next.
enum class RaPrimary { SignIn, Next };
RaPrimary ra_primary(RaView view);
// What a press does from this view.
enum class RaPress { Primary, CreateAccount, Skip };
enum class RaAction { OpenSignIn, OpenCreatePage, Leave, None };
RaAction ra_action(RaView view, RaPress press);
// Skip for now shows until the account is there (and stays usable while a request is out).
bool ra_skip_shown(RaView view);

// Account creation on the site.
inline constexpr const char* kCreateAccountUrl = "https://retroachievements.org/createaccount.php";

} // namespace pv::app::onboard
