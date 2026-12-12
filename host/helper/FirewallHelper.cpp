// pv-firewall.exe: adds or removes the one Windows firewall rule Poke Vault owns, an inbound
// block rule for the game runtime's retroarch.exe. The app starts it through Windows'
// permission prompt with exactly one action; it changes nothing else.
//
//   pv-firewall add    --program <...\retroarch.exe> [--report FILE] [--dry-run]
//   pv-firewall remove [--report FILE] [--dry-run]
//   pv-firewall status --program <...\retroarch.exe>
//
// add      replaces every rule named "Poke Vault game runtime" with the one for that program.
//          The program must be called retroarch.exe, sit on a local drive and, when it is
//          there already, match the SHA-256 pinned in runtime.json beside this helper.
// remove   removes every rule of that name.
// status   lists the rules for that name or program and what they mean (no rights needed).
// --dry-run prints the exact change without making it (no rights needed).
// --report  also writes the outcome to FILE, for the app's Details box.
//
// Exit codes: 0 done, 2 bad arguments, 3 Windows did not allow it, 4 group policy decides the
// rules, 5 another firewall error, 6 the program is not the pinned retroarch.exe.
#include <cstdio>
#include <string>
#include <vector>

#include "app/FirewallSetup.hpp"
#include "app/RuntimePins.hpp"
#include "platform/Firewall.hpp"
#include "platform/Fs.hpp"
#include "platform/Sha256.hpp"
#include "platform/Win32Util.hpp"

using namespace pv;

namespace {

std::string g_report_file, g_report;

void say(const std::string& line) {
    std::printf("%s\n", line.c_str());
    g_report += line + "\n";
}

int finish(int code) {
    if (!g_report_file.empty()) platform::write_text_atomic(platform::path_from_utf8(g_report_file), g_report);
    std::fflush(stdout);
    return code;
}

const char* profiles_text(int p) {
    switch (p & 7) {
    case 7: return "domain, private, public";
    case 0: return "none";
    default: return "some";
    }
}

void list_rules(const std::vector<platform::FwRule>& rules) {
    if (rules.empty()) {
        say("  (none)");
        return;
    }
    for (const auto& r : rules)
        say("  \"" + r.name + "\" " + (r.inbound ? "inbound" : "outbound") + " " + (r.block ? "block" : "allow") + " " + r.protocol +
            " [" + profiles_text(r.profiles) + "]" + (r.enabled ? "" : " (off)") + " " + (r.program.empty() ? "(every program)" : r.program));
}

int from(const platform::FwOutcome& o) {
    switch (o.result) {
    case platform::FwResult::Ok: return app::kHelperDone;
    case platform::FwResult::NotAllowed: return app::kHelperNotAllowed;
    case platform::FwResult::PolicyLocks: return app::kHelperPolicy;
    case platform::FwResult::Failed:
    case platform::FwResult::Unsupported: break;
    }
    return app::kHelperFailed;
}

// The program, when it is there, must be the pinned retroarch.exe.
bool pinned_program(const std::string& program, std::string* why) {
    std::error_code ec;
    const auto path = platform::path_from_utf8(program);
    if (!std::filesystem::exists(path, ec)) return true; // still downloading: the rule may come first
    app::RuntimePins pins;
    std::string err;
    if (!app::parse_runtime_pins(platform::read_text(platform::exe_dir() / "runtime.json"), &pins, &err))
        return *why = "runtime.json beside the helper: " + err, false;
    const app::PinnedArchive* a = pins.archive_of(pins.executable);
    std::string want;
    if (a)
        for (const auto& [rel, sha] : a->files)
            if (rel == pins.executable) want = sha;
    if (want.empty()) return *why = "runtime.json has no pin for " + pins.executable, false;
    const std::string got = platform::sha256_file(path);
    if (got != want) return *why = "SHA-256 " + got + " is not the pinned " + want, false;
    return true;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    std::vector<std::string> args;
    for (int i = 1; i < argc; i++) args.push_back(platform::narrow(argv[i]));
    app::HelperArgs a;
    std::string err;
    if (!app::parse_helper_args(args, &a, &err)) {
        say("pv-firewall: " + err);
        say("usage: pv-firewall add --program <...\\retroarch.exe> [--report FILE] [--dry-run]");
        say("       pv-firewall remove [--report FILE] [--dry-run]");
        say("       pv-firewall status --program <...\\retroarch.exe>");
        return finish(app::kHelperUsage);
    }
    g_report_file = a.report;
    const std::string name = app::kFirewallRuleName;

    std::vector<platform::FwRule> rules;
    const platform::FwOutcome listed = platform::fw_list(name, a.action == app::FwAction::Remove ? std::string() : a.program, &rules);

    if (a.action == app::FwAction::Status) {
        if (listed.result != platform::FwResult::Ok) {
            say("cannot read the rules: " + listed.detail);
            return finish(from(listed));
        }
        say("rules for \"" + name + "\" or " + a.program + ":");
        list_rules(rules);
        const app::FwState s = app::evaluate_firewall(rules, a.program);
        say(std::string("state: ") + (s == app::FwState::Ok ? "ok" : s == app::FwState::Missing ? "missing" : s == app::FwState::Stale ? "stale" : "unknown"));
        return finish(app::kHelperDone);
    }

    if (a.action == app::FwAction::Add) {
        if (!pinned_program(a.program, &err)) {
            say("refused: " + a.program + ": " + err);
            return finish(app::kHelperWrongFile);
        }
        const platform::FwRuleSpec spec = app::firewall_rule_for(a.program);
        if (a.dry_run) {
            say("dry run: nothing is changed.");
            say("would remove every rule named \"" + name + "\" (now:");
            std::vector<platform::FwRule> ours;
            for (const auto& r : rules)
                if (r.name == name) ours.push_back(r);
            list_rules(ours);
            say(") and add:");
            say("  Name:        " + spec.name);
            say("  Group:       " + spec.group);
            say("  Program:     " + spec.program);
            say("  Direction:   inbound");
            say("  Action:      block");
            say("  Protocol:    any");
            say("  Profiles:    domain, private, public");
            say("  Interfaces:  all");
            say("  Enabled:     yes");
            say("  Description: " + spec.description);
            say("other rules that name this program (left alone):");
            std::vector<platform::FwRule> others;
            for (const auto& r : rules)
                if (r.name != name) others.push_back(r);
            list_rules(others);
            return finish(app::kHelperDone);
        }
        const platform::FwOutcome o = platform::fw_replace(spec);
        say(o.result == platform::FwResult::Ok ? "added: \"" + name + "\" inbound block for " + a.program : "not added: " + o.detail);
        return finish(from(o));
    }

    // remove
    if (a.dry_run) {
        say("dry run: nothing is changed.");
        say("would remove every rule named \"" + name + "\":");
        list_rules(rules);
        return finish(app::kHelperDone);
    }
    const platform::FwOutcome o = platform::fw_remove(name);
    say(o.result == platform::FwResult::Ok ? "removed every rule named \"" + name + "\"" : "not removed: " + o.detail);
    return finish(from(o));
}
