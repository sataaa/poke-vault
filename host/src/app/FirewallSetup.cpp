#include "FirewallSetup.hpp"

#include <cctype>
#include <filesystem>

#include "../platform/Fs.hpp"

namespace pv::app {

platform::FwRuleSpec firewall_rule_for(const std::string& program) {
    return {kFirewallRuleName, kFirewallRuleGroup, kFirewallRuleDescription, program};
}

namespace {

std::string fold(const std::string& s) {
    std::string out = s;
    for (char& c : out) {
        if (c == '/') c = '\\';
        else c = (char)std::tolower((unsigned char)c);
    }
    return out;
}

} // namespace

bool same_program_path(const std::string& a, const std::string& b) { return !a.empty() && fold(a) == fold(b); }

bool commands_protected(const std::string& program) {
    std::vector<platform::FwRule> rules;
    return platform::fw_list(kFirewallRuleName, program, &rules).result == platform::FwResult::Ok &&
           evaluate_firewall(rules, program) == FwState::Ok && platform::fw_profiles_protected();
}

FwState evaluate_firewall(const std::vector<platform::FwRule>& rules, const std::string& program) {
    int ours = 0, good = 0;
    for (const platform::FwRule& r : rules) {
        if (r.name != kFirewallRuleName) continue;
        ours++;
        if (same_program_path(r.program, program) && r.inbound && r.block && r.enabled && r.protocol == "any" &&
            r.profiles == 7 && r.unrestricted) good++;
    }
    if (ours == 0) return FwState::Missing;
    return ours == 1 && good == 1 ? FwState::Ok : FwState::Stale;
}

bool helper_program_ok(const std::string& program, std::string* why) {
    auto no = [&](const char* text) {
        if (why) *why = text;
        return false;
    };
    const std::string p = fold(program);
    if (p.size() < 4 || !std::isalpha((unsigned char)p[0]) || p[1] != ':' || p[2] != '\\') return no("not an absolute path on a drive");
    if (p.find('"') != std::string::npos) return no("the path holds a quote");
    // No "." or ".." parts: the path must name the file directly.
    size_t start = 3;
    for (;;) {
        const size_t end = p.find('\\', start);
        const std::string part = p.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (part.empty() || part == "." || part == "..") return no("the path has an empty, \".\" or \"..\" part");
        if (end == std::string::npos) break;
        start = end + 1;
    }
    const size_t slash = p.rfind('\\');
    if (p.substr(slash + 1) != "retroarch.exe") return no("the program is not retroarch.exe");
    return true;
}

std::string helper_command_line(FwAction action, const std::string& program, const std::string& report) {
    std::string line;
    switch (action) {
    case FwAction::Add: line = "add --program \"" + program + "\""; break;
    case FwAction::Remove: line = "remove"; break;
    case FwAction::Status: line = "status --program \"" + program + "\""; break;
    case FwAction::None: return "";
    }
    if (!report.empty()) line += " --report \"" + report + "\"";
    return line;
}

bool parse_helper_args(const std::vector<std::string>& args, HelperArgs* out, std::string* err) {
    *out = {};
    if (args.empty()) return *err = "no action", false;
    if (args[0] == "add") out->action = FwAction::Add;
    else if (args[0] == "remove") out->action = FwAction::Remove;
    else if (args[0] == "status") out->action = FwAction::Status;
    else return *err = "unknown action: " + args[0], false;
    for (size_t i = 1; i < args.size(); i++) {
        if (args[i] == "--program" && i + 1 < args.size()) out->program = args[++i];
        else if (args[i] == "--report" && i + 1 < args.size()) out->report = args[++i];
        else if (args[i] == "--dry-run") out->dry_run = true;
        else return *err = "unknown argument: " + args[i], false;
    }
    if (out->action != FwAction::Remove) {
        if (out->program.empty()) return *err = "--program is needed", false;
        std::string why;
        if (!helper_program_ok(out->program, &why)) return *err = "refused program path: " + why, false;
    }
    return true;
}

// --- the model -------------------------------------------------------------------

FirewallSetup::FirewallSetup(std::string program, std::string helper, std::string report, Hooks hooks)
    : m_program(std::move(program)), m_helper(std::move(helper)), m_report(std::move(report)), m_hooks(std::move(hooks)) {
    if (!m_hooks.list) m_hooks.list = platform::fw_list;
    if (!m_hooks.elevate) {
        const std::string helper_exe = m_helper, report_file = m_report;
        m_hooks.elevate = [helper_exe, report_file](FwAction action, const std::string& program) {
            std::error_code ec;
            if (!report_file.empty()) std::filesystem::remove(platform::path_from_utf8(report_file), ec);
            platform::ElevateOutcome o = platform::run_elevated(helper_exe, helper_command_line(action, program, report_file));
            if (!report_file.empty() && o.result == platform::ElevateResult::Done) {
                std::string text = platform::read_text(platform::path_from_utf8(report_file));
                while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
                if (!text.empty()) o.detail = text;
            }
            return o;
        };
    }
}

FirewallSetup::~FirewallSetup() { wait_idle(); }

FirewallStatus FirewallSetup::status() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_status;
}

bool FirewallSetup::busy() const { return m_running; }

void FirewallSetup::wait_idle() {
    if (m_worker.joinable()) m_worker.join();
}

void FirewallSetup::refresh() { start(FwAction::Status); }
void FirewallSetup::add() { start(FwAction::Add); }
void FirewallSetup::remove() { start(FwAction::Remove); }

void FirewallSetup::start(FwAction action) {
    if (m_running) return;
    wait_idle();
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (action == FwAction::Status) m_status.reading = true;
        else {
            m_status.working = true;
            m_status.action = action;
            m_status.last = FwLast::None;
            m_status.details.clear();
        }
        m_status.revision++;
    }
    m_running = true;
    m_worker = std::thread([this, action] { run(action); });
}

void FirewallSetup::read_rules() {
    std::vector<platform::FwRule> rules;
    const platform::FwOutcome o = m_hooks.list(kFirewallRuleName, m_program, &rules);
    std::lock_guard<std::mutex> lock(m_mutex);
    m_status.reading = false;
    m_status.rules = rules;
    if (o.result == platform::FwResult::Ok) m_status.state = evaluate_firewall(rules, m_program);
    else {
        m_status.state = FwState::Unknown;
        if (m_status.details.empty()) m_status.details = "reading the firewall rules: " + o.detail;
    }
    m_status.revision++;
}

void FirewallSetup::run(FwAction action) {
    if (action != FwAction::Status) {
        const platform::ElevateOutcome e = m_hooks.elevate(action, m_program);
        FwLast last = FwLast::Failed;
        std::string details = e.detail;
        switch (e.result) {
        case platform::ElevateResult::Declined: last = FwLast::Declined; break;
        case platform::ElevateResult::CannotStart:
        case platform::ElevateResult::Unsupported: last = FwLast::Failed; break;
        case platform::ElevateResult::Done:
            if (e.exit_code == kHelperDone) last = FwLast::Done;
            else if (e.exit_code == kHelperNotAllowed || e.exit_code == kHelperPolicy) last = FwLast::Refused;
            else last = FwLast::Failed;
            if (e.exit_code != kHelperDone) {
                details = (e.detail.empty() ? std::string() : e.detail + "\n") + "pv-firewall.exe ended with code " + std::to_string(e.exit_code) +
                          (e.exit_code == kHelperNotAllowed  ? " (Windows did not allow the change)"
                           : e.exit_code == kHelperPolicy    ? " (group policy decides the firewall rules)"
                           : e.exit_code == kHelperWrongFile ? " (retroarch.exe is not the pinned file)"
                           : e.exit_code == kHelperUsage     ? " (the helper refused its arguments)"
                                                             : " (firewall error)");
            }
            break;
        }
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_status.last = last;
            m_status.details = details;
            m_status.revision++;
        }
    }
    read_rules();
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        // The helper said it worked: the rules must agree.
        if (m_status.last == FwLast::Done && m_status.working) {
            const bool want_ok = m_status.action == FwAction::Add;
            const bool agrees = want_ok ? m_status.state == FwState::Ok : m_status.state == FwState::Missing;
            if (!agrees) {
                m_status.last = FwLast::Failed;
                m_status.details = want_ok ? "the helper finished, but the rule is not there" : "the helper finished, but a rule is still there";
            }
        }
        m_status.working = false;
        m_status.revision++;
    }
    m_running = false;
}

} // namespace pv::app
