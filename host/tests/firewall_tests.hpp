// Tests of the firewall rule logic: what the rules mean, the helper's arguments, and the model
// with a pretended prompt. None of them creates or changes a firewall rule; on Windows one
// test only reads the rules.
#pragma once

#include "app/FirewallSetup.hpp"
#include "platform/Firewall.hpp"

namespace firewall_tests {

using app::FwAction;
using app::FwLast;
using app::FwState;

inline platform::FwRule our_rule(const std::string& program) {
    platform::FwRule r;
    r.name = app::kFirewallRuleName;
    r.program = program;
    r.inbound = r.block = r.enabled = r.unrestricted = true;
    r.protocol = "any";
    r.profiles = 7;
    return r;
}

const std::string kProgram = "D:\\games\\poke-vault\\retroarch\\retroarch.exe";

inline void test_firewall_evaluate() {
    CHECK(app::evaluate_firewall({}, kProgram) == FwState::Missing);
    CHECK(app::evaluate_firewall({our_rule(kProgram)}, kProgram) == FwState::Ok);
    // Windows keeps the path as written: case and slashes do not matter.
    CHECK(app::evaluate_firewall({our_rule("d:/GAMES/poke-vault/retroarch/RetroArch.exe")}, kProgram) == FwState::Ok);
    // Moved root or another install: stale.
    CHECK(app::evaluate_firewall({our_rule("C:\\Old\\retroarch\\retroarch.exe")}, kProgram) == FwState::Stale);
    // Two of ours (one good): not exactly one rule, so Fix tidies up.
    CHECK(app::evaluate_firewall({our_rule(kProgram), our_rule(kProgram)}, kProgram) == FwState::Stale);
    CHECK(app::evaluate_firewall({our_rule(kProgram), our_rule("C:\\x\\retroarch.exe")}, kProgram) == FwState::Stale);
    // Changed by hand: off, allow, outbound, one protocol, fewer profiles.
    auto changed = [&](auto f) {
        platform::FwRule r = our_rule(kProgram);
        f(r);
        return app::evaluate_firewall({r}, kProgram);
    };
    CHECK(changed([](platform::FwRule& r) { r.enabled = false; }) == FwState::Stale);
    CHECK(changed([](platform::FwRule& r) { r.block = false; }) == FwState::Stale);
    CHECK(changed([](platform::FwRule& r) { r.inbound = false; }) == FwState::Stale);
    CHECK(changed([](platform::FwRule& r) { r.protocol = "udp"; }) == FwState::Stale);
    CHECK(changed([](platform::FwRule& r) { r.profiles = 4; }) == FwState::Stale);
    CHECK(changed([](platform::FwRule& r) { r.unrestricted = false; }) == FwState::Stale);
    // Other rules for the program (a prompt's allow rule) are not ours and do not count.
    platform::FwRule other = our_rule(kProgram);
    other.name = "retroarch";
    other.block = false;
    CHECK(app::evaluate_firewall({other}, kProgram) == FwState::Missing);
    CHECK(app::evaluate_firewall({other, our_rule(kProgram)}, kProgram) == FwState::Ok);
    CHECK(app::same_program_path("C:\\A\\retroarch.exe", "c:/a/RETROARCH.EXE"));
    CHECK(!app::same_program_path("", ""));
    // The rule we write.
    const platform::FwRuleSpec spec = app::firewall_rule_for(kProgram);
    CHECK(spec.name == "Poke Vault game runtime");
    CHECK(spec.group == "Poke Vault");
    CHECK(spec.program == kProgram);
}

inline void test_firewall_helper_args() {
    std::string why;
    CHECK(app::helper_program_ok(kProgram, &why));
    CHECK(app::helper_program_ok("C:/x/RetroArch.EXE", &why));
    CHECK(!app::helper_program_ok("retroarch.exe", &why));
    CHECK(!app::helper_program_ok("\\\\server\\share\\retroarch.exe", &why));
    CHECK(!app::helper_program_ok("C:\\x\\..\\Windows\\retroarch.exe", &why));
    CHECK(!app::helper_program_ok("C:\\x\\.\\retroarch.exe", &why));
    CHECK(!app::helper_program_ok("C:\\x\\\\retroarch.exe", &why));
    CHECK(!app::helper_program_ok("C:\\Windows\\notepad.exe", &why));
    CHECK(!app::helper_program_ok("C:\\x\\retroarch.exe.bat", &why));
    CHECK(!app::helper_program_ok("C:\\x\"y\\retroarch.exe", &why));

    // The app's command line comes back the same (Windows splits it at the quotes).
    auto split = [](const std::string& line) {
        std::vector<std::string> out;
        std::string cur;
        bool quoted = false, any = false;
        for (char c : line) {
            if (c == '"') quoted = !quoted, any = true;
            else if (c == ' ' && !quoted) {
                if (any || !cur.empty()) out.push_back(cur);
                cur.clear();
                any = false;
            } else cur += c;
        }
        if (any || !cur.empty()) out.push_back(cur);
        return out;
    };
    app::HelperArgs a;
    std::string err;
    const std::string spaced = "D:\\My Games\\poke vault\\retroarch\\retroarch.exe";
    CHECK(app::parse_helper_args(split(app::helper_command_line(FwAction::Add, spaced, "D:\\data dir\\logs\\fw.txt")), &a, &err));
    CHECK(a.action == FwAction::Add && a.program == spaced && a.report == "D:\\data dir\\logs\\fw.txt" && !a.dry_run);
    CHECK(app::parse_helper_args(split(app::helper_command_line(FwAction::Remove, spaced)), &a, &err));
    CHECK(a.action == FwAction::Remove && a.program.empty());
    CHECK(app::parse_helper_args({"add", "--program", kProgram, "--dry-run"}, &a, &err) && a.dry_run);
    CHECK(app::parse_helper_args({"status", "--program", kProgram}, &a, &err) && a.action == FwAction::Status);
    CHECK(!app::parse_helper_args({}, &a, &err));
    CHECK(!app::parse_helper_args({"add"}, &a, &err));                                      // no program
    CHECK(!app::parse_helper_args({"add", "--program", "C:\\cmd.exe"}, &a, &err));          // not retroarch.exe
    CHECK(!app::parse_helper_args({"allow", "--program", kProgram}, &a, &err));             // no such action
    CHECK(!app::parse_helper_args({"add", "--program", kProgram, "--profile", "x"}, &a, &err));
}

// A pretended firewall and prompt, counting what the model asks for.
struct FakeFirewall {
    std::mutex m;
    std::vector<platform::FwRule> rules;
    platform::ElevateResult answer = platform::ElevateResult::Done;
    unsigned long exit_code = 0;
    bool apply = true; // the helper really changes the rules
    bool read_fails = false;
    int delay_ms = 0; // the prompt stays up this long
    int prompts = 0, reads = 0;
    std::vector<std::pair<FwAction, std::string>> asked;

    app::FirewallSetup::Hooks hooks() {
        app::FirewallSetup::Hooks h;
        h.list = [this](const std::string& name, const std::string&, std::vector<platform::FwRule>* out) {
            std::lock_guard<std::mutex> lock(m);
            reads++;
            CHECK(name == app::kFirewallRuleName);
            if (read_fails) return platform::FwOutcome{platform::FwResult::Failed, "read failed"};
            *out = rules;
            return platform::FwOutcome{platform::FwResult::Ok, ""};
        };
        h.elevate = [this](FwAction action, const std::string& program) {
            if (delay_ms) std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms));
            std::lock_guard<std::mutex> lock(m);
            prompts++;
            asked.push_back({action, program});
            platform::ElevateOutcome o{answer, exit_code, "fake"};
            if (answer == platform::ElevateResult::Done && exit_code == 0 && apply) {
                std::vector<platform::FwRule> kept;
                for (const auto& r : rules)
                    if (r.name != app::kFirewallRuleName) kept.push_back(r);
                rules = kept;
                if (action == FwAction::Add) rules.push_back(our_rule(program));
            }
            return o;
        };
        return h;
    }
};

inline void test_firewall_setup_flow() {
    FakeFirewall fake;
    app::FirewallSetup fw(kProgram, "C:\\app\\pv-firewall.exe", "", fake.hooks());
    CHECK(fw.status().state == FwState::Unknown);
    fw.refresh();
    fw.wait_idle();
    CHECK(fw.status().state == FwState::Missing);
    CHECK(fake.prompts == 0); // reading never asks Windows

    // Continue, and the player says No at the prompt: not an error, nothing changed.
    fake.answer = platform::ElevateResult::Declined;
    fw.add();
    fw.wait_idle();
    CHECK(fake.prompts == 1);
    CHECK(fw.status().last == FwLast::Declined);
    CHECK(fw.status().state == FwState::Missing);
    CHECK(!fw.status().working);

    // The computer does not allow it.
    fake.answer = platform::ElevateResult::Done;
    fake.exit_code = app::kHelperNotAllowed;
    fw.add();
    fw.wait_idle();
    CHECK(fake.prompts == 2);
    CHECK(fw.status().last == FwLast::Refused);
    CHECK(fw.status().details.find("code 3") != std::string::npos);
    fake.exit_code = app::kHelperPolicy;
    fw.add();
    fw.wait_idle();
    CHECK(fw.status().last == FwLast::Refused);

    // Other failures: the helper refused the file, or could not start.
    fake.exit_code = app::kHelperWrongFile;
    fw.add();
    fw.wait_idle();
    CHECK(fw.status().last == FwLast::Failed);
    fake.answer = platform::ElevateResult::CannotStart;
    fw.add();
    fw.wait_idle();
    CHECK(fw.status().last == FwLast::Failed);

    // Accepted: exactly one rule, for our program; one prompt.
    fake.answer = platform::ElevateResult::Done;
    fake.exit_code = 0;
    const int before = fake.prompts;
    fw.add();
    fw.wait_idle();
    CHECK(fake.prompts == before + 1);
    CHECK(fw.status().last == FwLast::Done);
    CHECK(fw.status().state == FwState::Ok);
    CHECK(fake.rules.size() == 1);
    CHECK(fake.asked.back().first == FwAction::Add && fake.asked.back().second == kProgram);

    // Remove: one prompt, the rule is gone and the row warns again.
    fw.remove();
    fw.wait_idle();
    CHECK(fake.prompts == before + 2);
    CHECK(fw.status().last == FwLast::Done);
    CHECK(fw.status().state == FwState::Missing);
    CHECK(fake.rules.empty());

    // A stale rule (old folder) is replaced by Fix with one prompt.
    fake.rules = {our_rule("C:\\Old\\retroarch\\retroarch.exe")};
    fw.refresh();
    fw.wait_idle();
    CHECK(fw.status().state == FwState::Stale);
    fw.add();
    fw.wait_idle();
    CHECK(fw.status().state == FwState::Ok);
    CHECK(fake.rules.size() == 1 && app::same_program_path(fake.rules[0].program, kProgram));

    // The helper says done but the rule is not there: reported, not believed.
    fake.rules.clear();
    fake.apply = false;
    fw.add();
    fw.wait_idle();
    CHECK(fw.status().last == FwLast::Failed);
    CHECK(fw.status().state == FwState::Missing);
    fake.apply = true;

    // A failed read: unknown, with details, never a prompt.
    const int prompts = fake.prompts;
    fake.read_fails = true;
    fw.refresh();
    fw.wait_idle();
    CHECK(fw.status().state == FwState::Unknown);
    CHECK(fake.prompts == prompts);
    fake.read_fails = false;

    // One job at a time: a second press while the first runs is ignored.
    fake.answer = platform::ElevateResult::Declined;
    fake.delay_ms = 200;
    fw.add();
    CHECK(fw.status().working);
    fw.add();
    fw.remove();
    fw.wait_idle();
    CHECK(fake.prompts == prompts + 1);
}

#ifdef _WIN32
// Reads the real rules: allowed without rights, changes nothing.
inline void test_firewall_read_only() {
    std::vector<platform::FwRule> rules;
    const platform::FwOutcome o = platform::fw_list("Poke Vault test rule that does not exist",
                                                    "C:\\nowhere\\poke-vault-test\\retroarch.exe", &rules);
    CHECK(o.result == platform::FwResult::Ok);
    CHECK(rules.empty());
}
#endif

} // namespace firewall_tests
