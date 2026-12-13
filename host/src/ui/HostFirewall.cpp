// The firewall rule in the UI: the last setup step and the Firewall rule row of the Game
// runtime page. Both draw the one FirewallSetup status; Continue, Fix and Remove each lead to
// one Windows permission prompt, and saying No to it is not an error.
#include <thread>

#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"

namespace pv::ui {

using app::FwLast;
using app::FwState;

namespace {

String u8(const std::string& s) { return Unicode::FromUTF8(s); }

// --firewall-stub: rules kept in memory and a fixed answer to the "prompt". Nothing is
// elevated and no rule changes; the window checks use it.
app::FirewallSetup::Hooks stub_hooks(const std::string& spec, const std::string& program) {
    struct Stub {
        std::mutex m;
        std::vector<platform::FwRule> rules;
        std::string answer;
    };
    auto st = std::make_shared<Stub>();
    const size_t comma = spec.find(',');
    const std::string rule = spec.substr(0, comma);
    st->answer = comma == std::string::npos ? "decline" : spec.substr(comma + 1);
    auto ours = [](const std::string& p) {
        platform::FwRule r;
        r.name = app::kFirewallRuleName;
        r.program = p;
        r.inbound = r.block = r.enabled = r.unrestricted = true;
        r.protocol = "any";
        r.profiles = 7;
        return r;
    };
    if (rule == "ok") st->rules.push_back(ours(program));
    else if (rule == "stale") st->rules.push_back(ours("C:\\Old\\retroarch\\retroarch.exe"));
    app::FirewallSetup::Hooks h;
    h.list = [st](const std::string&, const std::string&, std::vector<platform::FwRule>* out) {
        std::lock_guard<std::mutex> lock(st->m);
        *out = st->rules;
        return platform::FwOutcome{platform::FwResult::Ok, ""};
    };
    h.elevate = [st, ours](app::FwAction action, const std::string& p) {
        std::this_thread::sleep_for(std::chrono::milliseconds(600)); // the prompt is up for a moment
        std::lock_guard<std::mutex> lock(st->m);
        if (st->answer == "decline") return platform::ElevateOutcome{platform::ElevateResult::Declined, 0, "stub: the prompt was declined"};
        if (st->answer == "refuse") return platform::ElevateOutcome{platform::ElevateResult::Done, (unsigned long)app::kHelperNotAllowed, "stub: not allowed"};
        st->rules.clear();
        if (action == app::FwAction::Add) st->rules.push_back(ours(p));
        return platform::ElevateOutcome{platform::ElevateResult::Done, 0, "stub: done"};
    };
    return h;
}

} // namespace

void HostApp::init_firewall() {
    const std::filesystem::path install = m_runtime ? m_runtime->paths().install
                                          : (m_opts.runtime_dir ? *m_opts.runtime_dir : app::default_runtime_dir(platform::exe_dir()));
    const std::string exe = m_runtime ? m_runtime->pins().executable : std::string("retroarch.exe");
    const std::string program = platform::path_utf8((install / platform::path_from_utf8(exe)).lexically_normal());
    const std::string helper = platform::path_utf8(platform::exe_dir() / app::kFirewallHelperExe);
    const std::string report = platform::path_utf8(m_paths.logs() / "firewall-helper.txt");
    app::FirewallSetup::Hooks hooks;
    if (!m_opts.firewall_stub.empty()) {
        hooks = stub_hooks(m_opts.firewall_stub, program);
        PV_LOG("firewall: stubbed (%s), no prompt and no rule change", m_opts.firewall_stub.c_str());
    }
    m_fw = std::make_unique<app::FirewallSetup>(program, helper, report, std::move(hooks));
    m_fw->refresh();
}

void HostApp::poll_firewall() {
    if (!m_fw) return;
    const app::FirewallStatus before = m_fws;
    m_fws = m_fw->status();
    if (m_fw_copied_t >= 0) m_fw_copied_t += g_ui.dt;
    if (!m_fws.reading && !m_fws.working && (before.reading || before.working || before.state != m_fws.state))
        PV_LOG("firewall: rule %s for %s (%d rules seen)",
               m_fws.state == FwState::Ok ? "ok" : m_fws.state == FwState::Missing ? "missing" : m_fws.state == FwState::Stale ? "stale" : "unknown",
               m_fw->program().c_str(), (int)m_fws.rules.size());
    if (before.working && !m_fws.working) {
        m_fw_details = false;
        const char* what = m_fws.action == app::FwAction::Add ? "add" : "remove";
        switch (m_fws.last) {
        case FwLast::Done: {
            PV_LOG("firewall: %s done", what);
            g_ui.play(Sfx::Chime);
            break;
        }
        case FwLast::Declined: PV_LOG("firewall: %s declined at the prompt", what); break;
        case FwLast::Refused: {
            PV_LOG("firewall: %s not allowed: %s", what, m_fws.details.c_str());
            g_ui.play(Sfx::Error);
            break;
        }
        case FwLast::Failed: {
            PV_LOG("firewall: %s failed: %s", what, m_fws.details.c_str());
            g_ui.play(Sfx::Error);
            break;
        }
        case FwLast::None: break;
        }
    }
}

String HostApp::firewall_outcome_text() const {
    switch (m_fws.last) {
    case FwLast::Declined: return tr(Str::FwDeclined);
    case FwLast::Refused: return tr(Str::FwRefused);
    case FwLast::Failed: return tr(Str::FwFailed);
    case FwLast::Done:
    case FwLast::None: break;
    }
    return U"";
}

// --- the setup step ----------------------------------------------------------

void HostApp::draw_firewall_step(const RectF& body, const RectF& primary_slot, bool keys, bool* leave) {
    const Theme& t = T();
    const app::FirewallStatus& s = m_fws;
    const double x = body.x + px(40), w = body.w - px(80);
    text_box(tr(Str::FwStepBody), 24, RectF{x, body.y + px(26), w, px(110)}, t.ink);
    text(tr(Str::FwStepAsk), 26, Vec2{x, body.y + px(146)}, t.ink);
    if (m_fw) text_box(tr(Str::FwStepDetail).replaced(U"{}", u8(m_fw->program())), 15, RectF{x, body.y + px(190), w, px(44)}, t.ink_muted);

    const bool ok = s.state == FwState::Ok && !s.working;
    const bool trouble = !s.working && (s.last == FwLast::Refused || s.last == FwLast::Failed);
    enum { kPrimary = 1, kSkip, kDetails, kCopy };
    std::vector<UiButton> buttons;
    String primary;
    if (ok || !m_fw) primary = tr(Str::RtDone);
    else if (s.last == FwLast::Declined || trouble) primary = tr(Str::RtTryAgain);
    else primary = tr(Str::FwContinue);
    const double pw = pill_width(primary, 24, 40);
    const RectF pr{primary_slot.x + primary_slot.w - pw, primary_slot.y, pw, primary_slot.h};
    m_step_primary_x = pr.x;
    auto secondary = [&](double bx, double by, const String& label, int id) {
        const RectF r{bx, by, pill_width(label, 20, 26), px(52)};
        buttons.push_back({r, label, ButtonKind::Secondary, true, id, 20});
        return r;
    };

    const double y = body.y + px(240);
    if (s.working) {
        text_box(tr(Str::FwWaiting), 22, RectF{x, y + px(6), w, px(60)}, t.ink);
    } else if (ok) {
        const String label = tr(Str::FwPillOk);
        const RectF pill{x, y + px(10), pill_width(label, 20, 22), px(44)};
        pill.rounded(pill.h / 2).draw(with_alpha(t.success, 0.14));
        text_center(label, 20, pill.center(), t.success_text);
        text_box(tr(Str::FwDoneLine), 22, RectF{pill.x + pill.w + px(16), pill.y + px(8), w - pill.w - px(16), px(60)}, t.ink);
    } else if (trouble) {
        text_box(firewall_outcome_text(), 22, RectF{x, y, w, px(64)}, t.warning_text);
        const RectF d = secondary(x, y + px(72), m_fw_details ? tr(Str::HideDetails) : tr(Str::Details), kDetails);
        const String copy = m_fw_copied_t >= 0 && m_fw_copied_t < 1.5 ? tr(Str::Copied) : tr(Str::Copy);
        const RectF c = secondary(d.x + d.w + px(12), d.y, copy, kCopy);
        secondary(c.x + c.w + px(12), d.y, tr(Str::FwSkip), kSkip);
        if (m_fw_details) {
            const RectF box{x, d.y + px(64), w, px(84)};
            box.rounded(px(12)).draw(t.surface_alt);
            text_box(u8(s.details), 15, box.stretched(-px(14), -px(10)), t.ink);
        }
    } else {
        if (s.last == FwLast::Declined) text_box(tr(Str::FwDeclined), 22, RectF{x, y, w, px(40)}, t.ink);
        const RectF k = secondary(x, y + px(48), tr(Str::FwSkip), kSkip);
        if (s.last != FwLast::Declined) text_box(tr(Str::FwSkipNote), 18, RectF{k.x + k.w + px(16), k.y + px(14), w - k.w - px(16), px(40)}, t.ink_muted);
    }
    buttons.push_back({pr, primary, ButtonKind::Primary, !s.working, kPrimary, 24});
    if (m_step_focus == 0) m_step_focus = kPrimary;
    int pressed = run_buttons(buttons, m_step_focus, keys);
    if (m_fw_press_continue && m_fw && !s.working && !s.reading && m_step_t > 1.0) {
        m_fw_press_continue = false; // --open setup-firewall-continue
        pressed = kPrimary;
    }
    switch (pressed) {
    case kPrimary:
        if (ok || !m_fw) *leave = true;
        else if (!running()) m_fw->add();
        g_ui.play(Sfx::Tick);
        break;
    case kSkip:
        PV_LOG("firewall: step skipped");
        *leave = true;
        break;
    case kDetails: m_fw_details = !m_fw_details; break;
    case kCopy:
        Clipboard::SetText(firewall_outcome_text() + U"\n" + u8(s.details));
        m_fw_copied_t = 0;
        break;
    default: break;
    }
}

// --- the Game runtime page row -------------------------------------------------

namespace {
enum { kFwFix = 900, kFwRemove, kFwDetails, kFwCopy };
}

double HostApp::draw_firewall_row(double x0, double y, double cw, std::vector<UiButton>& buttons) {
    const Theme& t = T();
    const app::FirewallStatus& s = m_fws;
    const double row_h = px(76);
    const RectF r{x0, y, cw, row_h};
    RoundRect rr = r.rounded(px(18));
    rr.drawShadow(Vec2{0, px(4)}, px(14), 0, t.shadow);
    rr.draw(t.surface);
    text_left_center(tr(Str::FwRow), 24, Vec2{r.x + px(24), r.center().y}, t.ink);

    String label;
    int tone = 0; // 1 ok, -1 warning, 0 neutral
    if (!m_fw || (s.state == FwState::Unknown && (s.reading || s.working))) label = tr(Str::FwPillChecking);
    else if (s.state == FwState::Ok) label = tr(Str::FwPillOk), tone = 1;
    else if (s.state == FwState::Missing) label = tr(Str::FwPillMissing), tone = -1;
    else if (s.state == FwState::Stale) label = tr(Str::FwPillStale), tone = -1;
    else label = tr(Str::FwPillUnknown), tone = -1;

    const bool ok = s.state == FwState::Ok;
    const String act = ok ? tr(Str::FwRemove) : tr(Str::FwFix);
    const double aw = pill_width(act, 20, 26);
    const RectF ab{r.x + r.w - px(24) - aw, r.center().y - px(26), aw, px(52)};
    buttons.push_back({ab, act, ok ? ButtonKind::Secondary : ButtonKind::Primary, m_fw && !s.working && !s.reading && !running(), ok ? kFwRemove : kFwFix, 20});
    const double pw = pill_width(label, 18, 18);
    const RectF p{ab.x - px(16) - pw, r.center().y - px(20), pw, px(40)};
    p.rounded(p.h / 2).draw(tone > 0 ? with_alpha(t.success, 0.14) : tone < 0 ? with_alpha(t.warning, 0.16) : with_alpha(t.ink_muted, 0.12));
    text_center(label, 18, p.center(), tone > 0 ? t.success_text : tone < 0 ? t.warning_text : t.ink_muted);
    y += row_h + px(10);

    // One line under the row: waiting, what went wrong, or why the rule matters.
    const double x = x0 + px(8), w = cw - px(16);
    if (s.working) {
        text_left_center(tr(Str::FwWaiting), 18, Vec2{x, y + px(16)}, t.ink);
        y += px(40);
    } else if (s.last == FwLast::Refused || s.last == FwLast::Failed) {
        text_left_center(firewall_outcome_text(), 18, Vec2{x, y + px(16)}, t.warning_text);
        y += px(40);
        const String det = m_fw_details ? tr(Str::HideDetails) : tr(Str::Details);
        const String copy = m_fw_copied_t >= 0 && m_fw_copied_t < 1.5 ? tr(Str::Copied) : tr(Str::Copy);
        const RectF d{x, y, pill_width(det, 18, 22), px(44)};
        buttons.push_back({d, det, ButtonKind::Secondary, true, kFwDetails, 18});
        buttons.push_back({RectF{d.x + d.w + px(10), y, pill_width(copy, 18, 22), px(44)}, copy, ButtonKind::Secondary, true, kFwCopy, 18});
        if (m_fw_details) text_fit(u8(s.details), 15, 12, Vec2{d.x + d.w + pill_width(copy, 18, 22) + px(30), y + px(12)}, w - d.w * 2 - px(40), t.ink_muted);
        y += px(54);
    } else if (!ok && !s.reading) {
        const String line = s.state == FwState::Stale ? tr(Str::FwStaleLine) : s.last == FwLast::Declined ? tr(Str::FwDeclined) : tr(Str::FwPageWarning);
        text_left_center(line, 18, Vec2{x, y + px(16)}, t.warning_text);
        y += px(40);
    }
    return y + px(8);
}

void HostApp::firewall_page_press(int id) {
    if (!m_fw || (running() && (id == kFwFix || id == kFwRemove))) return;
    switch (id) {
    case kFwFix: m_fw->add(); break;
    case kFwRemove: m_fw->remove(); break;
    case kFwDetails: m_fw_details = !m_fw_details; break;
    case kFwCopy:
        Clipboard::SetText(firewall_outcome_text() + U"\n" + u8(m_fws.details));
        m_fw_copied_t = 0;
        break;
    default: break;
    }
}

} // namespace pv::ui
