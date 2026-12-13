// Windows Defender Firewall: reading the rules that name a program, adding and removing the one
// rule Poke Vault owns, and starting the helper that does the changing with administrator rights.
//
// Reading needs no rights. Adding and removing do: only pv-firewall.exe, started elevated, calls
// them. Off Windows every call reports Unsupported.
#pragma once

#include <string>
#include <vector>

namespace pv::platform {

// One rule as Windows lists it.
struct FwRule {
    std::string name;
    std::string program; // the rule's program path, empty when it applies to every program
    bool inbound = true;
    bool block = false;
    bool enabled = true;
    std::string protocol; // "any", "tcp", "udp" or the number
    bool unrestricted = false; // all addresses and interfaces, no service restriction
    int profiles = 0;     // bit mask: 1 domain, 2 private, 4 public
};

enum class FwResult {
    Ok,
    NotAllowed,  // access denied: not elevated, or the computer's policy forbids it
    PolicyLocks, // group policy decides the rules; ones added here would not apply
    Failed,      // any other error (see detail)
    Unsupported, // not Windows
};

struct FwOutcome {
    FwResult result = FwResult::Failed;
    std::string detail; // technical text for the Details box
};

// The rule we write. Everything but the program is fixed.
struct FwRuleSpec {
    std::string name, group, description, program;
};

// Every rule whose name is `name` or whose program is `program` (compared without case;
// either may be empty to skip that test).
bool fw_profiles_protected(); // all profiles enabled, no excluded interfaces, local rules effective
FwOutcome fw_list(const std::string& name, const std::string& program, std::vector<FwRule>* out);

// Removes every rule named spec.name, then adds the one inbound block rule (all protocols,
// all profiles) for spec.program. Needs administrator rights.
FwOutcome fw_replace(const FwRuleSpec& spec);

// Removes every rule named `name`. Needs administrator rights. Removing nothing is Ok.
FwOutcome fw_remove(const std::string& name);

// Starts `exe` with `args` through the Windows elevation prompt and waits until it ends.
enum class ElevateResult { Done, Declined, CannotStart, Unsupported };
struct ElevateOutcome {
    ElevateResult result = ElevateResult::CannotStart;
    unsigned long exit_code = 0;
    std::string detail;
};
ElevateOutcome run_elevated(const std::string& exe, const std::string& args); // UTF-8

} // namespace pv::platform
