#include "../platform/RetroArchProcess.hpp"
#include "../platform/RetroArchCommands.hpp"

#include "DistributionCart.hpp"

#include <chrono>
#include <vector>

#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "../platform/Win32Util.hpp"
#include "AchievementProgress.hpp"
#include "FirewallSetup.hpp"
#include "LoopbackPort.hpp"
#include "RetroArchConfig.hpp"
#include "RomScan.hpp"

namespace pv::app {

using platform::path_utf8;

namespace {
constexpr auto kLook = std::chrono::milliseconds(100);
constexpr auto kBootTimeout = std::chrono::seconds(15);
} // namespace

DistributionCart::DistributionCart(DistributionCartSettings settings) : m_settings(std::move(settings)) {
    m_thread = std::thread([this] { run(); });
}

DistributionCart::~DistributionCart() {
    stop();
    if (m_thread.joinable()) m_thread.join();
}

void DistributionCart::stop() {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stop = true;
    }
    m_wake.notify_all();
}

void DistributionCart::run() {
    const std::string why = play();
    m_running = false;
    if (!why.empty()) m_state = NetplayState::Failed;
    m_ended = true;
    std::error_code ec;
    if (!m_settings.dir.empty()) fs::remove_all(m_settings.dir, ec);
    PV_LOG("event cartridge: ended%s%s", why.empty() ? "" : ": ", why.c_str());
}

std::string DistributionCart::play() {
    std::error_code ec;
    std::string err;
    const RomSource source = locate_in_zip(m_settings.source);
    {
        std::vector<uint8_t> rom;
        if (!read_rom(source, &rom, &err)) return err;
    }
    // Its folder: nothing of an earlier run stays (its save is its own and is never kept).
    fs::remove_all(m_settings.dir, ec);
    for (const std::string& sub : session_subfolders()) {
        fs::create_directories(m_settings.dir / sub, ec);
        if (ec) return path_utf8(m_settings.dir / sub) + ": " + ec.message();
    }
    RetroArchSession cfg;
    cfg.runtime = m_settings.install;
    cfg.dir = m_settings.dir;
    cfg.core = kLinkCore;
    cfg.wireless = true;
    cfg.muted = true;
    cfg.volume = 0;
    cfg.controller_index = -1; // no keys and no controller reach it
    cfg.width = 240;
    cfg.height = 160;
    cfg.spawn_x = GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN) + 64; // beyond every screen
    if (!platform::write_text_atomic(session_config_file(cfg.dir), retroarch_cfg(cfg), &err) ||
        !platform::write_text_atomic(session_core_options_file(cfg.dir), core_options_cfg(cfg), &err))
        return err;
    // A link host listens on every address: never without the block rule, looked at right before the start.
    if (!commands_protected(path_utf8(m_settings.exe.lexically_normal()))) return "no verified block rule: it is not started";
    LoopbackPort port;
    if (!port.claim(platform::free_tcp_port)) return "no free port for the link";

    platform::RetroArchLaunch launch;
    launch.instance_id = "event-cart";
    launch.exe = m_settings.exe;
    launch.config = session_config_file(cfg.dir);
    launch.core = m_settings.core;
    launch.content = source.file.wstring();
    if (!source.inner.empty()) launch.content += L"#" + platform::path_from_utf8(source.inner).wstring();
    launch.session_dir = cfg.dir;
    launch.owner = (HWND)m_settings.owner;
    launch.arguments = netplay_arguments(NetplayRole::Host, port.get());
    if (m_stop) return "";
    platform::RetroArchProcess ra(launch); // its destructor ends it
    ra.set_audio(0, true);
    if (!ra.spawn(&err)) return err;
    PV_LOG("event cartridge: started as the link's host on port %u", (unsigned)port.get());

    cheevos::LogTail tail;
    const auto began = std::chrono::steady_clock::now();
    for (;;) {
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            if (m_wake.wait_for(lock, kLook, [&] { return m_stop.load(); })) return "";
        }
        if (ra.process_exited()) return "it ended by itself (exit code " + std::to_string(ra.exit_code()) + ")";
        if (!m_running && ra.window_ready()) {
            m_port = port.get();
            m_running = true;
        }
        if (!m_running && std::chrono::steady_clock::now() - began > kBootTimeout) return "no picture in time";
        const std::string lines = tail.read_new(session_log_file(cfg.dir));
        if (lines.empty()) continue;
        const NetplayState was = m_state.load(), now = netplay_state_in_log(NetplayRole::Host, lines, was);
        if (now == was) continue;
        m_state = now;
        PV_LOG("event cartridge: %s", now == NetplayState::Listening ? "listens"
                                      : now == NetplayState::Joined  ? "the game joined"
                                      : now == NetplayState::Left    ? "the game left"
                                                                     : "the link could not be made");
        if (now == NetplayState::Failed) return "RetroArch could not host the link";
    }
}

} // namespace pv::app
