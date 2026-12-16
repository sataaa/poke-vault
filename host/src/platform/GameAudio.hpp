// The level and mute of a game's own sound in Windows' mixer: every render session of its
// process, on every output device (also one picked in Windows' per-app sound settings).
// Used on a game's window thread (COM initialised there).
#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <audiopolicy.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdint>
#include <vector>

#include "Log.hpp"

namespace pv::platform {

// Inspect the render sessions for this game's PID, including endpoints chosen
// in Windows' per-app audio settings. Refresh as streams or devices change.
class GameAudio {
    template <class T> using ComPtr = Microsoft::WRL::ComPtr<T>;

public:
    void update(DWORD pid, int gain, int64_t now) {
        if (now >= m_refresh) {
            m_refresh = now + (m_sessions.empty() ? 32 : 500);
            refresh(pid);
            m_applied = -2;
        }
        if (gain == m_applied) return;
        bool applied = !m_sessions.empty();
        for (auto& volume : m_sessions) {
            if (gain < 0) {
                if (FAILED(volume->SetMute(TRUE, nullptr))) applied = false;
            } else if (FAILED(volume->SetMasterVolume(gain / 100.0f, nullptr)) ||
                       FAILED(volume->SetMute(FALSE, nullptr))) {
                applied = false;
            }
        }
        if (!applied) return;
        if (m_previous != gain) {
            PV_LOG("game audio pid %lu: %s, level %d", pid, gain < 0 ? "muted" : "audible", std::max(0, gain));
            m_previous = gain;
        }
        m_applied = gain;
    }

private:
    void refresh(DWORD pid) {
        m_sessions.clear();
        if (!m_devices && FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                                IID_PPV_ARGS(m_devices.GetAddressOf())))) return;
        ComPtr<IMMDeviceCollection> devices;
        if (FAILED(m_devices->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, devices.GetAddressOf()))) return;
        UINT count = 0;
        if (FAILED(devices->GetCount(&count))) return;
        for (UINT i = 0; i < count; ++i) {
            ComPtr<IMMDevice> device;
            ComPtr<IAudioSessionManager2> manager;
            ComPtr<IAudioSessionEnumerator> sessions;
            int n = 0;
            if (FAILED(devices->Item(i, device.GetAddressOf())) ||
                FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_INPROC_SERVER, nullptr,
                                        reinterpret_cast<void**>(manager.GetAddressOf()))) ||
                FAILED(manager->GetSessionEnumerator(sessions.GetAddressOf())) || FAILED(sessions->GetCount(&n))) continue;
            for (int j = 0; j < n; ++j) {
                ComPtr<IAudioSessionControl> control;
                ComPtr<IAudioSessionControl2> process;
                ComPtr<ISimpleAudioVolume> volume;
                DWORD owner = 0;
                if (SUCCEEDED(sessions->GetSession(j, control.GetAddressOf())) &&
                    SUCCEEDED(control.As(&process)) && process->GetProcessId(&owner) == S_OK && owner == pid &&
                    SUCCEEDED(control.As(&volume))) m_sessions.push_back(std::move(volume));
            }
        }
    }
    ComPtr<IMMDeviceEnumerator> m_devices;
    std::vector<ComPtr<ISimpleAudioVolume>> m_sessions;
    int64_t m_refresh = 0;
    int m_applied = -2, m_previous = -2;
};

} // namespace pv::platform
