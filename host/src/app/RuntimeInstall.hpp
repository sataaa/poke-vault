// The game runtime install: the one module that writes <PV_ROOT>\retroarch\. Setup, the
// footer progress pill and the Game runtime page all show its status.
//
// Every way in takes the same path: the archives (downloaded, or found in a folder the
// player chose) are checked against their pins, unpacked into a staging folder, every
// pinned program in it is checked again, and only then is the staging folder moved into
// place. A file that does not match is never installed.
//
// The work runs on one worker thread; the UI reads status() every frame.
#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../platform/Http.hpp"
#include "../platform/Unpack.hpp"
#include "RuntimePins.hpp"

namespace pv::app {

namespace fs = std::filesystem;

struct RuntimePaths {
    fs::path install; // <PV_ROOT>\retroarch
    fs::path work;    // <PV_ROOT>\retroarch-setup: partial downloads, staging, the old install during a swap

    explicit RuntimePaths(fs::path install_dir = {});
    fs::path downloads() const { return work / "downloads"; }
    fs::path staging() const { return work / "staging"; }
    fs::path old() const { return work / "old"; }
    fs::path marker() const { return install / kMarker; }
    static constexpr const char* kMarker = "pokevault-runtime.json";
};

enum class RuntimeState {
    Missing,         // nothing installed (a partial download may wait: `resumable`)
    Busy,            // a job runs: see `job` and `phase`
    Paused,          // a download job waits for Resume
    Ready,
    Damaged,         // Check files found missing or changed programs (`bad_files`)
    UpdateAvailable, // installed, and the app ships a newer pinned set
    Failed,          // the last job failed: `error`; what was installed before is untouched
};
enum class RuntimeJob { None, Install, Check, Repair, Update };
enum class RuntimePhase { None, Download, Check, Unpack };
enum class RuntimeError {
    None,
    Offline,          // no connection
    FileGone,         // the server no longer has the pinned file (404, or a different size)
    Mismatch,         // a file's SHA-256 differs from its pin
    DiskFull,         // `need_mb` more are needed
    Unpack,           // Windows could not unpack an archive
    FolderIncomplete, // the chosen folder lacks a part (`part`)
    Write,            // a file could not be written or moved
    Server,           // the server answered with an error
};

struct RuntimeStatus {
    RuntimeState state = RuntimeState::Missing;
    RuntimeJob job = RuntimeJob::None;
    RuntimePhase phase = RuntimePhase::None;
    uint64_t done = 0, total = 0; // bytes (Download, Check) or files (Unpack) of this phase
    double phase_seconds = 0;     // time in this phase
    double eta_seconds = -1;      // time left, once it can be told (after 3 s); -1 otherwise
    bool from_folder = false;
    bool resumable = false;       // a partial or finished download waits in the setup folder
    RuntimeState before = RuntimeState::Missing; // where Cancel and a failure lead back to
    RuntimeError error = RuntimeError::None;
    std::string part;             // the archive or file an error is about
    uint64_t need_mb = 0;         // DiskFull
    std::string details;          // technical text for Details / Copy
    std::vector<std::string> bad_files;
    int installed_set = 0;
    std::string installed_name;   // "RetroArch 1.22.2", empty when nothing is installed
    uint64_t revision = 0;        // changes whenever anything above does
};

// Copies one Visual C++ runtime file to a temporary file beside `to`, checks its SHA-256 against
// `sha` (the manifest's) and only then moves it into place. False with the reason.
bool copy_vc_file(const fs::path& from, const fs::path& to, const std::string& sha, std::string* err);

class RuntimeInstall {
public:
    // Seams for tests; empty members use the real thing.
    struct Hooks {
        std::function<platform::HttpOutcome(const std::string& url, uint64_t offset,
                                            const std::function<bool(const platform::HttpHead&)>& on_head,
                                            const std::function<bool(const void*, size_t)>& on_data,
                                            const std::atomic<bool>& cancel)>
            fetch;
        std::function<platform::UnpackOutcome(const fs::path& archive, const fs::path& dest, int strip,
                                              const std::vector<std::string>& members, const std::atomic<bool>& cancel,
                                              const std::function<void()>& tick)>
            unpack;
        std::function<uint64_t(const fs::path&)> free_space;
        // The app's own copy of the Visual C++ runtime files Dolphin needs (vc_runtime_files()) and
        // its manifest, copied beside Dolphin when it is installed. Empty, or a file or the manifest
        // missing: Dolphin uses the runtime installed on the PC.
        fs::path vc_runtime;
    };

    RuntimeInstall(RuntimePins pins, RuntimePaths paths, Hooks hooks = {});
    ~RuntimeInstall(); // cancels and waits for the worker
    RuntimeInstall(const RuntimeInstall&) = delete;
    RuntimeInstall& operator=(const RuntimeInstall&) = delete;

    // Reads what is installed (marker file, programs present), without hashing. Also finishes
    // or undoes a swap that an earlier run left half done. Call once at start, while idle.
    void probe();

    RuntimeStatus status() const;
    const RuntimePins& pins() const { return m_pins; }
    const RuntimePaths& paths() const { return m_paths; }
    bool ready() const;  // games may start: Ready or UpdateAvailable
    bool busy() const;   // a job runs or waits paused

    // Each starts a job unless one is running. The player's press is the consent.
    void download();                      // install from the network, resuming partial files
    void use_folder(const fs::path& dir); // install from the pinned archives (or an unpacked RetroArch) in `dir`
    void check_files();                   // hash every installed program
    void repair();                        // fetch again only what Check files found bad
    void update();                        // install the newer pinned set
    void pause();                         // during a download: stop, keep the partial file
    void resume();                        // continue a paused download
    void cancel();                        // stop any job; partial downloads stay for next time
    void retry();                         // the failed job again, from the same source

    void wait_idle(); // tests: until the worker has finished

private:
    enum class Source { Network, Folder };
    struct Obtained {
        const PinnedArchive* pin = nullptr;
        fs::path archive; // a checked archive file, or
        fs::path tree;    // the root of an unpacked copy (folder source)
    };

    void start(RuntimeJob job, Source source, const fs::path& folder = {});
    void run(RuntimeJob job, Source source, fs::path folder);
    bool run_install(Source source, const fs::path& folder, bool update);
    bool run_check();
    bool run_repair();
    bool obtain(const PinnedArchive& a, Source source, const fs::path& folder, Obtained* out);
    bool download_archive(const PinnedArchive& a, const fs::path& final_path);
    bool unpack_into(const std::vector<Obtained>& parts, const fs::path& dest, const std::vector<std::string>* only);
    // Copies the Visual C++ runtime beside Dolphin in `root`; adds what it copied to `files`.
    bool add_vc_runtime(const fs::path& root, std::vector<std::pair<std::string, std::string>>* files,
                        const std::vector<std::string>* only = nullptr);
    // The app ships a runtime other than the one beside Dolphin (its manifest's hashes differ from
    // the marker's): the app's copy replaces it and the marker records it. With the lock held.
    void refresh_vc_runtime_locked();
    void update_marker_locked(const std::vector<std::pair<std::string, std::string>>& changed);
    bool verify_tree(const fs::path& root, const std::vector<std::pair<std::string, std::string>>& files, const std::string& part_hint);
    bool enough_space(uint64_t need_bytes);
    void probe_locked();
    bool any_partial() const;

    // Status updates (all take the lock).
    void set_phase(RuntimePhase p, uint64_t total, uint64_t done = 0);
    void set_progress(uint64_t done);
    void fail(RuntimeError e, const std::string& part, const std::string& details, uint64_t need_mb = 0);
    void bump(); // revision++; call with the lock held

    RuntimePins m_pins;
    RuntimePaths m_paths;
    Hooks m_hooks;
    mutable std::mutex m_mutex;
    RuntimeStatus m_status;
    double m_phase_start = 0;
    uint64_t m_phase_base = 0; // bytes already there when the phase started (resumed downloads)
    std::thread m_worker;
    std::atomic<bool> m_cancel{false};
    std::atomic<bool> m_pause{false};
    std::atomic<bool> m_running{false};
    RuntimeJob m_last_job = RuntimeJob::None; // for Resume and Try again
    Source m_last_source = Source::Network;
    fs::path m_last_folder;
    std::vector<std::string> m_installed_files; // from the marker: what Check files hashes
    std::vector<std::pair<std::string, std::string>> m_marker_files;
};

// Install folder from the app folder: <exe dir>\..\retroarch.
fs::path default_runtime_dir(const fs::path& exe_dir);

// "Download" · "Check" · "Unpack": the progress numbers as the pill shows them.
int runtime_percent(const RuntimeStatus& s);

} // namespace pv::app
