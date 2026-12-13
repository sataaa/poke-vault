// The firewall rule for the game runtime: one inbound block rule for the installed
// retroarch.exe, so Windows never asks about the network while a game runs, and nothing
// outside this computer reaches it. Games talk to the app over 127.0.0.1 only.
//
// Status is read without administrator rights. Adding and removing go through the helper
// (pv-firewall.exe), which Windows starts after its permission prompt: one prompt per action.
// The setup step and the Game runtime page both draw this one model; its work runs on a
// worker thread and the UI reads status() every frame.
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../platform/Firewall.hpp"

namespace pv::app {

// The rule Poke Vault owns. Its name is fixed and holds no user data.
inline constexpr const char* kFirewallRuleName = "Poke Vault game runtime";
inline constexpr const char* kFirewallRuleGroup = "Poke Vault";
inline constexpr const char* kFirewallRuleDescription =
    "Keeps other computers from reaching the game runtime that Poke Vault starts. "
    "Poke Vault talks to its games only inside this computer.";
inline constexpr const char* kFirewallHelperExe = "pv-firewall.exe";

platform::FwRuleSpec firewall_rule_for(const std::string& program);

// What the rules say about `program`.
enum class FwState {
    Unknown, // not read yet, or the read failed
    Ok,      // exactly one rule of ours: inbound, block, enabled, every protocol and profile, for `program`
    Missing, // no rule of ours
    Stale,   // a rule of ours, but for another path (moved folder) or changed; Fix replaces it
};
bool commands_protected(const std::string& program); // always reads the real policy before launch
FwState evaluate_firewall(const std::vector<platform::FwRule>& rules, const std::string& program);

// Same file path for Windows: no case, either slash.
bool same_program_path(const std::string& a, const std::string& b);

// A path the helper accepts: absolute on a drive ("C:\..."), no network share, no "." or ".."
// parts, file name retroarch.exe. False with `why`.
bool helper_program_ok(const std::string& program, std::string* why);

// The helper's command line and its exit codes.
enum class FwAction { None, Add, Remove, Status };
struct HelperArgs {
    FwAction action = FwAction::None;
    std::string program;
    std::string report; // --report FILE: the helper writes what it did there (the app shows it in Details)
    bool dry_run = false;
};
// UTF-8, quoted. `report` may be empty.
std::string helper_command_line(FwAction action, const std::string& program, const std::string& report = {});
bool parse_helper_args(const std::vector<std::string>& args, HelperArgs* out, std::string* err);
enum HelperExit : int {
    kHelperDone = 0,
    kHelperUsage = 2,      // bad arguments, or a program path it refuses
    kHelperNotAllowed = 3, // Windows said no (not elevated, or the computer's policy)
    kHelperPolicy = 4,     // group policy decides the rules
    kHelperFailed = 5,     // any other firewall error
    kHelperWrongFile = 6,  // the program is not the pinned retroarch.exe
};

// How the last Continue / Fix / Remove ended.
enum class FwLast {
    None,
    Done,
    Declined, // the player said No to Windows' prompt: not an error
    Refused,  // the computer does not allow it (policy, not an administrator)
    Failed,   // anything else: see details
};

struct FirewallStatus {
    FwState state = FwState::Unknown;
    bool reading = false; // a status read is under way
    bool working = false; // an add or remove is under way (Windows' prompt may be up)
    FwAction action = FwAction::None; // what `working` or `last` is about
    FwLast last = FwLast::None;
    std::string details; // technical text for Details / Copy
    std::vector<platform::FwRule> rules; // every rule seen for our name or our program
    uint64_t revision = 0;
};

class FirewallSetup {
public:
    struct Hooks {
        std::function<platform::FwOutcome(const std::string& name, const std::string& program, std::vector<platform::FwRule>*)> list;
        std::function<platform::ElevateOutcome(FwAction action, const std::string& program)> elevate;
    };

    // `program`: the installed retroarch.exe (it need not exist yet). `helper`: pv-firewall.exe.
    // `report`: a file the helper may write its outcome to (read back for Details), or empty.
    FirewallSetup(std::string program, std::string helper, std::string report = {}, Hooks hooks = {});
    ~FirewallSetup();
    FirewallSetup(const FirewallSetup&) = delete;
    FirewallSetup& operator=(const FirewallSetup&) = delete;

    const std::string& program() const { return m_program; }
    FirewallStatus status() const;
    bool busy() const;

    void refresh(); // read the rules again (no rights needed)
    void add();     // one prompt: replace our rule(s) with the one for `program`
    void remove();  // one prompt: remove our rule(s)
    void wait_idle();

private:
    void start(FwAction action);
    void run(FwAction action);
    void read_rules(); // reads the rules and stores what they say

    std::string m_program, m_helper, m_report;
    Hooks m_hooks;
    mutable std::mutex m_mutex;
    FirewallStatus m_status;
    std::thread m_worker;
    std::atomic<bool> m_running{false};
};

} // namespace pv::app
