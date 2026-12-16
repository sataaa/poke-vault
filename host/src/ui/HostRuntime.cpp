// The game runtime in the UI: the progress pill, the setup step, the Game runtime page under
// Settings and the small pill in the top bar. All of them draw the one RuntimeInstall status.
#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "HostApp.hpp"
#include "Strings.hpp"

namespace pv::ui {

using app::RuntimeError;
using app::RuntimePhase;
using app::RuntimeState;

namespace {

String u8(const std::string& s) { return Unicode::FromUTF8(s); }
String u8(const std::filesystem::path& p) { return Unicode::FromUTF8(platform::path_utf8(p)); }
String fill(const String& pattern, const String& arg) { return pattern.replaced(U"{}", arg); }
String fill2(String pattern, const String& a, const String& b) { return pattern.replaced(U"{0}", a).replaced(U"{1}", b); }

String mb(uint64 bytes) { return Format((bytes + (1 << 19)) >> 20); }

String time_left(double s) {
    if (s < 60) return fill(tr(Str::RtSeconds), Format(std::max(1, (int)std::ceil(s / 5) * 5)));
    return fill(tr(Str::RtMinutes), Format((int)std::ceil(s / 60)));
}

String phase_name(const app::RuntimeStatus& s) {
    switch (s.phase) {
    case RuntimePhase::Download: return tr(Str::RtPhaseDownload);
    case RuntimePhase::Check: return tr(Str::RtPhaseCheck);
    case RuntimePhase::Unpack: return tr(Str::RtPhaseUnpack);
    case RuntimePhase::None: break;
    }
    return tr(Str::RtPhaseStarting);
}

// "42 % · 85 of 432 MB · about 2 min left"
String numbers(const app::RuntimeStatus& s) {
    const int pct = app::runtime_percent(s);
    String n = s.phase == RuntimePhase::Unpack || s.phase == RuntimePhase::None
                   ? fill(tr(Str::RtNumbersPercent), Format(pct))
                   : tr(Str::RtNumbersMb).replaced(U"{0}", Format(pct)).replaced(U"{1}", mb(s.done)).replaced(U"{2}", mb(s.total));
    if (s.state == RuntimeState::Busy && s.eta_seconds >= 0) n += U" · " + fill(tr(Str::RtTimeLeft), time_left(s.eta_seconds));
    return n;
}

} // namespace

// --- model ------------------------------------------------------------------

void HostApp::init_runtime() {
    const std::filesystem::path pins_file = platform::exe_dir() / "runtime.json";
    app::RuntimePins pins;
    std::string err;
    if (!app::parse_runtime_pins(platform::read_text(pins_file), &pins, &err)) {
        PV_LOG("game runtime: %s (%s)", err.c_str(), platform::path_utf8(pins_file).c_str());
        return;
    }
    const std::filesystem::path dir = m_opts.runtime_dir ? *m_opts.runtime_dir : app::default_runtime_dir(platform::exe_dir());
    app::RuntimeInstall::Hooks hooks;
    hooks.vc_runtime = platform::exe_dir() / "vc-runtime";
    if (test_offline()) {
        // A check that answers the folder dialogs works offline: a press that would download is refused.
        hooks.fetch = [](const std::string& url, uint64_t, const std::function<bool(const platform::HttpHead&)>&,
                         const std::function<bool(const void*, size_t)>&, const std::atomic<bool>&) {
            PV_LOG("--pick-folder: no download in a check (%s)", url.c_str());
            return platform::HttpOutcome{platform::HttpResult::Offline, 0, "no download in a check"};
        };
    }
    m_runtime = std::make_unique<app::RuntimeInstall>(std::move(pins), app::RuntimePaths(dir), std::move(hooks));
    m_runtime->probe();
    m_rt = m_runtime->status();
    PV_LOG("game runtime: %s in %s (state %d, installed set %d, partial download %s)", m_runtime->pins().name.c_str(),
           platform::path_utf8(dir).c_str(), (int)m_rt.state, m_rt.installed_set, m_rt.resumable ? "yes" : "no");
}

void HostApp::poll_runtime() {
    if (!m_runtime) return;
    const app::RuntimeJob was = m_rt.job;
    const bool was_busy = m_rt.state == RuntimeState::Busy;
    m_rt = m_runtime->status();
    if (was_busy && m_rt.state != RuntimeState::Busy) {
        m_rt_check_done = was == app::RuntimeJob::Check && m_rt.state != RuntimeState::Failed;
        m_rt_details = false;
        if (m_rt.state == RuntimeState::Ready) g_ui.play(Sfx::Chime);
        else if (m_rt.state == RuntimeState::Failed || m_rt.state == RuntimeState::Damaged) g_ui.play(Sfx::Error);
    }
}

bool HostApp::runtime_ready() const { return m_runtime && m_rt.installed_set > 0 && m_rt.bad_files.empty(); }

String HostApp::play_block_reason() const {
    if (runtime_ready()) return U"";
    if (m_rt.installed_set > 0 && !m_rt.bad_files.empty()) return tr(Str::PlayRuntimeDamaged);
    return tr(Str::PlayNeedsRuntime);
}

void HostApp::runtime_pick_folder() {
    if (!m_runtime) return;
    if (std::filesystem::path answer; test_folder_answer("runtime", answer)) {
        if (answer.empty()) return;
        m_runtime->use_folder(answer);
        g_ui.play(Sfx::Tick);
        return;
    }
    const Optional<FilePath> dir = Dialog::SelectFolder(U"", tr(Str::RtPickFolder));
    if (!dir) return;
    m_runtime->use_folder(platform::path_from_utf8(dir->toUTF8()));
    g_ui.play(Sfx::Tick);
}

void HostApp::open_runtime_page() {
    if (m_tab != Tab::Settings) switch_tab(Tab::Settings);
    else if (!m_rt_page) begin_page_change(1);
    m_rt_page = true;
    m_rt_focus = 0;
    m_rt_check_done = false;
    m_tab_t = 0;
    m_zone = Zone::Content;
    if (m_fw) m_fw->refresh(); // rules may have changed outside the app
}

void HostApp::close_runtime_page() {
    begin_page_change(-1);
    m_rt_page = false;
    m_tab_t = 0;
    m_set_focus = m_rt_return_row;
    m_rt_return_row = kSettingsRuntimeRow;
    g_ui.play(Sfx::Tick);
}

// --- shared drawing ----------------------------------------------------------

// The pill: phase name above-left, the numbers above-right, the bar below.
void HostApp::draw_runtime_progress(const RectF& r, bool compact) {
    const Theme& t = T();
    const app::RuntimeStatus& s = m_rt;
    const bool paused = s.state == RuntimeState::Paused;
    const double label = compact ? 18 : 22;
    String left = phase_name(s);
    if (paused) left = tr(Str::RtPaused) + U" · " + left;
    text_left_center(left, label, Vec2{r.x, r.y + px(label * 0.6)}, t.ink);
    text_right_center(numbers(s), compact ? 16 : 18, Vec2{r.x + r.w, r.y + px(label * 0.6)}, t.ink_muted);
    const RectF track{r.x, r.y + px(label * 1.2 + 10), r.w, px(16)};
    track.rounded(track.h / 2).draw(t.surface_alt);
    const double k = s.total ? std::clamp((double)s.done / (double)s.total, 0.0, 1.0) : 0.0;
    if (s.phase == RuntimePhase::None && s.state == RuntimeState::Busy) {
        // Starting: a short sweep, with the words beside it, never a bare spinner.
        const double x = Periodic::Sawtooth0_1(1.2s);
        const RectF seg{track.x + (track.w - track.w * 0.25) * x, track.y, track.w * 0.25, track.h};
        seg.rounded(seg.h / 2).draw(with_alpha(t.accent, 0.6));
    } else if (k > 0) {
        RectF{track.x, track.y, std::max(track.h, track.w * k), track.h}.rounded(track.h / 2).draw(paused ? with_alpha(t.accent, 0.5) : t.accent);
    }
}

// One gentle sentence for what went wrong.
String HostApp::runtime_error_text() const {
    const String part = u8(m_rt.part);
    switch (m_rt.error) {
    case RuntimeError::Offline: return tr(Str::RtErrOffline);
    case RuntimeError::FileGone: return fill(tr(Str::RtErrGone), part);
    case RuntimeError::Mismatch: return fill(tr(Str::RtErrMismatch), part);
    case RuntimeError::DiskFull: return fill(tr(Str::RtErrDiskFull), Format(m_rt.need_mb));
    case RuntimeError::Unpack: return tr(Str::RtErrUnpack);
    case RuntimeError::FolderIncomplete: return fill(tr(Str::RtErrFolder), part);
    case RuntimeError::Write: return tr(Str::RtErrWrite);
    case RuntimeError::Server: return tr(Str::RtErrServer);
    case RuntimeError::None: break;
    }
    return U"";
}

// Buttons that the keyboard walks through: Tab / arrows move, Enter or Space presses.
int HostApp::run_buttons(const std::vector<UiButton>& buttons, int& focus, bool keys) {
    std::vector<int> usable;
    for (size_t i = 0; i < buttons.size(); i++)
        if (buttons[i].enabled) usable.push_back((int)i);
    int pos = -1;
    for (size_t i = 0; i < usable.size(); i++)
        if (buttons[usable[i]].id == focus) pos = (int)i;
    if (pos < 0 && !usable.empty()) {
        pos = 0;
        focus = buttons[usable[0]].id;
    }
    int pressed = -1;
    if (keys && !usable.empty()) {
        const bool back = nav_left() || nav_up() || (key_tab() && KeyShift.pressed());
        const bool next = nav_right() || nav_down() || (key_tab() && !KeyShift.pressed());
        if (back) pos = (pos + (int)usable.size() - 1) % (int)usable.size();
        if (next) pos = (pos + 1) % (int)usable.size();
        if (back || next) g_ui.play(Sfx::Tick);
        focus = buttons[usable[pos]].id;
        if (nav_enter() || key_space()) pressed = focus;
    }
    for (const UiButton& b : buttons) {
        if (b.toggle) {
            const ScopedColorMul2D dim{ColorF{1, b.enabled ? 1.0 : kDisabledAlpha}};
            if (toggle_switch(b.r, b.on, keys && b.id == focus) && b.enabled) pressed = b.id;
        } else if (pill_button(b.r, b.label, b.kind, keys && b.id == focus, b.enabled, b.font)) {
            pressed = b.id;
        }
    }
    return pressed;
}

// The error box: sentence, then Details / Copy (and the details when open).
void HostApp::draw_runtime_error(const RectF& area) {
    const Theme& t = T();
    text_box(runtime_error_text(), 22, RectF{area.x, area.y, area.w, px(64)}, t.warning_text);
    if (m_rt_details) {
        const RectF box{area.x, area.y + px(70), area.w, area.h - px(70)};
        box.rounded(px(12)).draw(t.surface_alt);
        text_box(u8(m_rt.details), 15, box.stretched(-px(14), -px(10)), t.ink);
    }
}

// --- the setup step ----------------------------------------------------------

// The body of step 2 and the footer's primary. Returns what the player chose to leave with.
void HostApp::draw_runtime_step(const RectF& body, const RectF& primary_slot, bool keys, bool* leave) {
    const Theme& t = T();
    const app::RuntimeStatus& s = m_rt;
    const double x = body.x + px(40), w = body.w - px(80);
    text_box(tr(Str::RtStepBody), 24, RectF{x, body.y + px(26), w, px(80)}, t.ink);
    if (m_runtime) {
        text(fill(tr(Str::RtStepSize), mb(m_runtime->pins().download_size())), 26, Vec2{x, body.y + px(112)}, t.ink);
        text_fit(fill(tr(Str::RtStepWhere), u8(m_runtime->paths().install)), 17, 13, Vec2{x, body.y + px(164)}, w, t.ink_muted);
    }
    const bool busy = s.state == RuntimeState::Busy || s.state == RuntimeState::Paused;
    const bool ready = runtime_ready();
    const bool failed = s.state == RuntimeState::Failed;

    enum { kPrimary = 1, kFolder, kNotNow, kPause, kCancel, kDetails, kCopy };
    std::vector<UiButton> buttons;
    String primary;
    if (busy || ready || !m_runtime) primary = tr(Str::OnboardNext); // the ROMs folder step follows
    else if (failed) primary = tr(Str::RtTryAgain);
    else primary = s.resumable ? tr(Str::RtContinue) : tr(Str::RtDownload);
    const double pw = pill_width(primary, 24, 40);
    const RectF pr{primary_slot.x + primary_slot.w - pw, primary_slot.y, pw, primary_slot.h};
    m_step_primary_x = pr.x;

    const double y = body.y + px(196);
    auto secondary = [&](double bx, double by, const String& label, int id, bool enabled = true) {
        const RectF r{bx, by, pill_width(label, 20, 26), px(52)};
        buttons.push_back({r, label, ButtonKind::Secondary, enabled, id, 20});
        return r;
    };
    if (busy) {
        const RectF bar{x, y + px(4), w, px(56)};
        draw_runtime_progress(bar, false);
        const RectF p = secondary(x, y + px(82), s.state == RuntimeState::Paused ? tr(Str::RtResume) : tr(Str::RtPause), kPause,
                                  s.state == RuntimeState::Paused || s.phase == RuntimePhase::Download);
        secondary(p.x + p.w + px(12), p.y, tr(Str::RtCancel), kCancel);
        text_box(tr(Str::RtStepGoOn), 18, RectF{x, y + px(148), w, px(50)}, t.ink_muted);
    } else if (ready) {
        const RectF pill{x, y + px(10), pill_width(U"✓ " + u8(m_runtime->pins().version), 20, 22), px(44)};
        pill.rounded(pill.h / 2).draw(with_alpha(t.success, 0.14));
        text_center(U"✓ " + u8(m_runtime->pins().version), 20, pill.center(), t.success_text);
        text_left_center(tr(Str::RtReadyLine), 22, Vec2{pill.x + pill.w + px(16), pill.center().y}, t.ink);
    } else if (failed) {
        draw_runtime_error(RectF{x, y, w, px(150)});
        const RectF f = secondary(x, y + (m_rt_details ? px(160) : px(76)), tr(Str::RtUseFolderInstead), kFolder);
        const RectF d = secondary(f.x + f.w + px(12), f.y, m_rt_details ? tr(Str::HideDetails) : tr(Str::Details), kDetails);
        const String copy = m_rt_copied_t >= 0 && m_rt_copied_t < 1.5 ? tr(Str::Copied) : tr(Str::Copy);
        const RectF c = secondary(d.x + d.w + px(12), f.y, copy, kCopy);
        secondary(c.x + c.w + px(12), f.y, tr(Str::RtNotNow), kNotNow);
    } else {
        if (s.resumable) text_box(tr(Str::RtResumeOffer), 18, RectF{x, y - px(8), w, px(30)}, t.ink_muted);
        const RectF f = secondary(x, y + px(30), tr(Str::RtUseFolder), kFolder, m_runtime != nullptr);
        secondary(f.x + f.w + px(12), f.y, tr(Str::RtNotNow), kNotNow);
        text_box(tr(Str::RtStepLater), 18, RectF{x, f.y + px(66), w, px(30)}, t.ink_muted);
    }
    buttons.push_back({pr, primary, ButtonKind::Primary, true, kPrimary, 24});
    if (m_step_focus == 0) m_step_focus = kPrimary;
    switch (run_buttons(buttons, m_step_focus, keys)) {
    case kPrimary:
        if (busy || ready || !m_runtime) *leave = true;
        else if (failed) m_runtime->retry();
        else m_runtime->download();
        g_ui.play(Sfx::Tick);
        break;
    case kFolder: runtime_pick_folder(); break;
    case kNotNow: *leave = true; break;
    case kPause:
        if (s.state == RuntimeState::Paused) m_runtime->resume();
        else m_runtime->pause();
        g_ui.play(Sfx::Tick);
        break;
    case kCancel:
        m_runtime->cancel();
        g_ui.play(Sfx::Tick);
        break;
    case kDetails: m_rt_details = !m_rt_details; break;
    case kCopy:
        Clipboard::SetText(runtime_error_text() + U"\n" + u8(m_rt.details));
        m_rt_copied_t = 0;
        break;
    default: break;
    }
}

// --- the Game runtime page ------------------------------------------------------

void HostApp::draw_runtime_page() {
    const Theme& t = T();
    const app::RuntimeStatus& s = m_rt;
    const RectF area = content_area();
    const double W = page_w();
    const double cw = px(1100);
    const double x0 = std::round((W - cw) / 2);
    const bool keys = m_zone == Zone::Content && page_has_keys() && Scene::FrameCount() != m_keys_used_frame;
    const bool busy = s.state == RuntimeState::Busy || s.state == RuntimeState::Paused;
    const bool games_on = running();
    const String version = m_runtime ? u8(m_runtime->pins().version) : U"";

    enum { kBack = 1, kCheck, kRepair, kUpdate, kDownload, kFolder, kPause, kCancel, kRetry, kDetails, kCopy, kSource0 };
    std::vector<UiButton> buttons;
    auto add = [&](const RectF& r, const String& label, ButtonKind kind, int id, bool enabled = true, double font = 20) {
        buttons.push_back({r, label, kind, enabled, id, font});
        return r;
    };

    double y = area.y + px(26);
    const String back = tr(Str::RtPageBack);
    add(RectF{x0, y, pill_width(back, 20, 26), px(52)}, back, ButtonKind::Secondary, kBack);
    text_left_center(tr(Str::SetGameRuntime), 32, Vec2{x0 + pill_width(back, 20, 26) + px(24), y + px(26)}, t.ink);
    y += px(52 + 30);

    // Status rows: a pill each, the action beside it.
    const double row_h = px(76);
    auto row = [&](double yy, const String& label) {
        const RectF r{x0, yy, cw, row_h};
        RoundRect rr = r.rounded(px(18));
        rr.drawShadow(Vec2{0, px(4)}, px(14), 0, t.shadow);
        rr.draw(t.surface);
        text_left_center(label, 24, Vec2{r.x + px(24), r.center().y}, t.ink);
        return r;
    };
    auto status_pill = [&](const RectF& r, double right, const String& label, bool ok) {
        const double pw = pill_width(label, 18, 18);
        const RectF p{right - pw, r.center().y - px(20), pw, px(40)};
        p.rounded(p.h / 2).draw(with_alpha(ok ? t.success : t.warning, ok ? 0.14 : 0.16));
        text_center(label, 18, p.center(), ok ? t.success_text : t.warning_text);
        return p;
    };
    String rt_label, cores_label;
    bool rt_ok = false;
    if (busy && s.installed_set == 0) rt_label = tr(Str::RtPillWorking);
    else if (s.installed_set == 0) rt_label = tr(Str::RtPillMissing);
    else if (!s.bad_files.empty()) rt_label = tr(Str::RtPillDamaged);
    else rt_label = U"✓ " + u8(m_runtime ? (s.installed_name.empty() ? m_runtime->pins().version : s.installed_name) : std::string()), rt_ok = true;
    if (rt_ok && s.installed_set < (m_runtime ? m_runtime->pins().set_version : 0)) rt_label += U" · " + tr(Str::RtPillUpdate);
    {
        const RectF r = row(y, tr(Str::RtRowRuntime));
        const String check = tr(Str::RtCheckFiles);
        const RectF cb = add(RectF{r.x + r.w - px(24) - pill_width(check, 20, 26), r.center().y - px(26), pill_width(check, 20, 26), px(52)},
                             check, ButtonKind::Secondary, kCheck, s.installed_set > 0 && !busy);
        status_pill(r, cb.x - px(16), rt_label, rt_ok && s.bad_files.empty());
        y += row_h + px(12);
    }
    {
        const RectF r = row(y, tr(Str::RtRowCores));
        bool cores_ok = s.installed_set > 0;
        for (const std::string& b : s.bad_files)
            if (b.rfind("cores/", 0) == 0) cores_ok = false;
        cores_label = cores_ok ? U"✓ " + tr(Str::RtCoresList) : (s.installed_set == 0 ? tr(Str::RtPillMissing) : tr(Str::RtPillDamaged));
        status_pill(r, r.x + r.w - px(24), cores_label, cores_ok);
        y += row_h + px(12);
    }
    y = draw_firewall_row(x0, y, cw, buttons) + px(4);
    y = draw_achievements_row(x0, y, cw, buttons) + px(4);

    // What is going on, and what can be done about it.
    const double x = x0 + px(8), w = cw - px(16);
    const String turn_off = tr(Str::RtGamesRunning);
    if (busy) {
        draw_runtime_progress(RectF{x, y, w, px(56)}, false);
        y += px(76);
        const String p = s.state == RuntimeState::Paused ? tr(Str::RtResume) : tr(Str::RtPause);
        const RectF pb = add(RectF{x, y, pill_width(p, 20, 26), px(52)}, p, ButtonKind::Secondary, kPause,
                             s.state == RuntimeState::Paused || s.phase == RuntimePhase::Download);
        const String c = tr(Str::RtCancel);
        add(RectF{pb.x + pb.w + px(12), y, pill_width(c, 20, 26), px(52)}, c, ButtonKind::Secondary, kCancel);
        y += px(76);
    } else if (s.state == RuntimeState::Failed) {
        draw_runtime_error(RectF{x, y, w, m_rt_details ? px(170) : px(64)});
        y += m_rt_details ? px(186) : px(76);
        const String retry = tr(Str::RtTryAgain), folder = tr(Str::RtUseFolderInstead), det = m_rt_details ? tr(Str::HideDetails) : tr(Str::Details);
        const String copy = m_rt_copied_t >= 0 && m_rt_copied_t < 1.5 ? tr(Str::Copied) : tr(Str::Copy);
        const bool blocked = games_on && s.installed_set > 0; // Repair and Update would change what runs
        const RectF a = add(RectF{x, y, pill_width(retry, 20, 26), px(52)}, retry, ButtonKind::Primary, kRetry, !blocked);
        const RectF b = add(RectF{a.x + a.w + px(12), y, pill_width(folder, 20, 26), px(52)}, folder, ButtonKind::Secondary, kFolder, !blocked);
        const RectF d = add(RectF{b.x + b.w + px(12), y, pill_width(det, 20, 26), px(52)}, det, ButtonKind::Secondary, kDetails);
        add(RectF{d.x + d.w + px(12), y, pill_width(copy, 20, 26), px(52)}, copy, ButtonKind::Secondary, kCopy);
        if (blocked) text_left_center(turn_off, 18, Vec2{x, y + px(72)}, t.ink_muted);
        y += px(96);
    } else if (s.installed_set == 0) {
        const String dl = s.resumable ? tr(Str::RtContinue) : tr(Str::RtDownload), folder = tr(Str::RtUseFolder);
        text(fill(tr(Str::RtStepSize), m_runtime ? mb(m_runtime->pins().download_size()) : U"?"), 24, Vec2{x, y}, t.ink);
        y += px(48);
        const RectF a = add(RectF{x, y, pill_width(dl, 20, 26), px(52)}, dl, ButtonKind::Primary, kDownload, m_runtime != nullptr);
        add(RectF{a.x + a.w + px(12), y, pill_width(folder, 20, 26), px(52)}, folder, ButtonKind::Secondary, kFolder, m_runtime != nullptr);
        y += px(76);
    } else if (!s.bad_files.empty()) {
        text(fill(tr(Str::RtDamagedLine), Format(s.bad_files.size())), 22, Vec2{x, y}, t.warning_text);
        y += px(44);
        const String rep = tr(Str::RtRepair);
        const RectF a = add(RectF{x, y, pill_width(rep, 20, 26), px(52)}, rep, ButtonKind::Primary, kRepair, !games_on);
        if (games_on) text_left_center(turn_off, 18, Vec2{a.x + a.w + px(16), a.center().y}, t.ink_muted);
        y += px(76);
    } else if (m_runtime && s.installed_set < m_runtime->pins().set_version) {
        text(fill(tr(Str::RtUpdateLine), u8(m_runtime->pins().name)), 22, Vec2{x, y}, t.ink);
        y += px(44);
        const String up = tr(Str::RtUpdate);
        const RectF a = add(RectF{x, y, pill_width(up, 20, 26), px(52)}, up, ButtonKind::Primary, kUpdate, !games_on);
        if (games_on) text_left_center(turn_off, 18, Vec2{a.x + a.w + px(16), a.center().y}, t.ink_muted);
        y += px(76);
    } else if (m_rt_check_done) {
        text(tr(Str::RtCheckedOk), 22, Vec2{x, y}, t.success_text);
        y += px(44);
    }

    // Where it lives, and whose work it is.
    if (m_runtime) {
        if (s.installed_set > 0) {
            text_fit(fill(tr(Str::RtWhere), u8(m_runtime->paths().install)), 17, 13, Vec2{x, y + px(10)}, w, t.ink_muted);
            y += px(36);
        }
        String names;
        for (const auto& c : m_runtime->pins().credits)
            names += (names.isEmpty() ? U"" : U" · ") + u8(c.name) + U" (" + u8(c.licence) + U")";
        text_box(fill(tr(Str::RtCredit), names), 17, RectF{x, y + px(6), w, px(50)}, t.ink_muted);
        y += px(60);
        double sx = x;
        int i = 0;
        for (const auto& c : m_runtime->pins().credits) {
            const String label = fill(tr(Str::RtSource), u8(c.name));
            const RectF r{sx, y, pill_width(label, 16, 18), px(40)};
            add(r, label, ButtonKind::Secondary, kSource0 + i, true, 16);
            sx += r.w + px(10);
            i++;
        }
    }

    // For the window check: where the page's content ends, against the bottom of its area.
    {
        const double end = y + (m_runtime ? px(40) : 0);
        const int end_px = (int)std::ceil(end), bottom = (int)std::floor(area.y + area.h);
        if (end_px != m_rt_logged_end) {
            m_rt_logged_end = end_px;
            PV_LOG("game runtime page: content ends at %d of %d (%s)", end_px, bottom, end_px <= bottom ? "all shown" : "cut off");
        }
    }

    // Up from the first button goes to the tabs, as on the Settings page.
    if (keys && m_rt_focus == kBack && nav_up()) {
        m_zone = Zone::Tabs;
        m_tab_focus = (int)m_tab;
        m_keys_used_frame = Scene::FrameCount();
        return;
    }
    if (std::exchange(m_rt_at_ra, false)) m_rt_focus = m_ra ? kRaSignOut : kRaSignIn;
    if (m_rt_focus == 0) m_rt_focus = kBack;
    const int pressed = run_buttons(buttons, m_rt_focus, keys);
    switch (pressed) {
    case -1: break;
    case kBack: close_runtime_page(); break;
    case kCheck: m_rt_check_done = false, m_runtime->check_files(); break;
    case kRepair: m_runtime->repair(); break;
    case kUpdate: m_runtime->update(); break;
    case kDownload: m_runtime->download(); break;
    case kFolder: runtime_pick_folder(); break;
    case kPause:
        if (s.state == RuntimeState::Paused) m_runtime->resume();
        else m_runtime->pause();
        break;
    case kCancel: m_runtime->cancel(); break;
    case kRetry: m_runtime->retry(); break;
    case kDetails: m_rt_details = !m_rt_details; break;
    case kCopy:
        Clipboard::SetText(runtime_error_text() + U"\n" + u8(m_rt.details));
        m_rt_copied_t = 0;
        break;
    default:
        if (pressed >= 900) {
            firewall_page_press(pressed);
            break;
        }
        if (pressed >= kRaSignIn && pressed < 900) {
            achievements_page_press(pressed);
            break;
        }
        if (m_runtime && pressed >= kSource0 && pressed - kSource0 < (int)m_runtime->pins().credits.size())
            System::LaunchBrowser(u8(m_runtime->pins().credits[pressed - kSource0].source));
        break;
    }
    if (pressed != -1 && pressed != kBack) g_ui.play(Sfx::Tick);
}

// The small pill in the top bar while the runtime is on its way. Returns its left edge.
double HostApp::draw_runtime_top_pill(double right) {
    if (!m_runtime || (m_rt.state != RuntimeState::Busy && m_rt.state != RuntimeState::Paused)) return right;
    const Theme& t = T();
    const String label = fill(tr(Str::RtTopPill), phase_name(m_rt) + U" " + fill(tr(Str::RtNumbersPercent), Format(app::runtime_percent(m_rt))));
    const double w = pill_width(label, 17, 18) + px(8);
    const RectF r{right - w, px(36) - px(22), w, px(44)};
    const Feel f = feel(r);
    r.rounded(r.h / 2).draw(ColorF{1, 0.10});
    draw_feel(r.rounded(r.h / 2), f, true);
    const double k = m_rt.total ? std::clamp((double)m_rt.done / (double)m_rt.total, 0.0, 1.0) : 0.0;
    RectF{r.x + px(14), r.y + r.h - px(9), (r.w - px(28)) * k, px(3)}.draw(t.band_ink);
    text_center(label, 17, r.center() - Vec2{0, px(2)}, t.band_ink);
    if (f.over) {
        Cursor::RequestStyle(CursorStyle::Hand);
        tooltip_offer(key_of(r), r, tr(Str::TipRuntimePill), false);
    }
    if (f.fired) open_runtime_page();
    return r.x;
}

} // namespace pv::ui
