#include "RuntimeInstall.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>

#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "../platform/Sha256.hpp"
#include "Json.hpp"

namespace pv::app {

using platform::path_utf8;

namespace {

constexpr uint64_t kMargin = 64ull << 20; // free space kept beyond what setup needs

double now_s() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

uint64_t mb_up(uint64_t bytes) { return (bytes + (1 << 20) - 1) >> 20; }

fs::path rel_path(const fs::path& root, const std::string& rel) { return root / platform::path_from_utf8(rel); }

bool is_program(const fs::path& p) {
    std::string ext = path_utf8(p.extension());
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return ext == ".exe" || ext == ".dll";
}

// The app's copy of the Visual C++ runtime: every file and its manifest. False (with why) when
// there is no full copy; a file that does not match the manifest is `damaged`.
bool app_vc_copy(const fs::path& dir, std::vector<std::pair<std::string, std::string>>* want, std::string* why) {
    std::error_code ec;
    if (dir.empty() || !fs::is_directory(dir, ec)) {
        *why = "the app has no vc-runtime folder";
        return false;
    }
    for (const std::string& name : vc_runtime_files())
        if (!fs::is_regular_file(dir / name, ec)) {
            *why = "the app has no " + name;
            return false;
        }
    if (!parse_vc_manifest(platform::read_text(dir / kVcManifest), want)) {
        *why = std::string("the app's ") + kVcManifest + " is missing or incomplete";
        return false;
    }
    return true;
}

} // namespace

bool copy_vc_file(const fs::path& from, const fs::path& to, const std::string& sha, std::string* err) {
    std::error_code ec;
    fs::create_directories(to.parent_path(), ec);
    fs::path tmp = to;
    tmp += ".new";
    fs::remove(tmp, ec);
    fs::copy_file(from, tmp, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        *err = "cannot copy " + path_utf8(from) + ": " + ec.message();
        fs::remove(tmp, ec);
        return false;
    }
    const std::string got = platform::sha256_file(tmp);
    if (got != sha) {
        *err = path_utf8(from) + (got.empty() ? ": its copy cannot be read" : ": its SHA-256 " + got + " is not the manifest's " + sha);
        fs::remove(tmp, ec);
        return false;
    }
    fs::rename(tmp, to, ec);
    if (ec) {
        *err = "cannot put " + path_utf8(to) + " in place: " + ec.message();
        fs::remove(tmp, ec);
        return false;
    }
    return true;
}

namespace {

uint64_t count_files(const fs::path& root) {
    std::error_code ec;
    uint64_t n = 0;
    for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_regular_file(ec)) n++;
    return n;
}

uint64_t existing_size(const fs::path& p) {
    std::error_code ec;
    const auto n = fs::file_size(p, ec);
    return ec ? 0 : (uint64_t)n;
}

uint64_t real_free_space(const fs::path& p) {
    fs::path at = p;
    std::error_code ec;
    while (!at.empty() && !fs::exists(at, ec)) {
        const fs::path up = at.parent_path();
        if (up == at) break;
        at = up;
    }
    const fs::space_info s = fs::space(at, ec);
    return ec ? UINT64_MAX : (uint64_t)s.available;
}

} // namespace

RuntimePaths::RuntimePaths(fs::path install_dir) : install(std::move(install_dir)) {
    if (!install.empty()) work = install.parent_path() / (install.filename().native() + fs::path("-setup").native());
}

fs::path default_runtime_dir(const fs::path& exe_dir) { return exe_dir.parent_path() / "retroarch"; }

int runtime_percent(const RuntimeStatus& s) {
    if (s.total == 0) return 0;
    return (int)std::min<uint64_t>(100, s.done * 100 / s.total);
}

RuntimeInstall::RuntimeInstall(RuntimePins pins, RuntimePaths paths, Hooks hooks)
    : m_pins(std::move(pins)), m_paths(std::move(paths)), m_hooks(std::move(hooks)) {
    if (!m_hooks.fetch) m_hooks.fetch = platform::http_get;
    if (!m_hooks.unpack)
        m_hooks.unpack = [](const fs::path& archive, const fs::path& dest, int strip, const std::vector<std::string>& members,
                            const std::atomic<bool>& cancel, const std::function<void()>& tick) {
            return platform::unpack_archive(archive, dest, strip, members, cancel, tick);
        };
    if (!m_hooks.free_space) m_hooks.free_space = real_free_space;
}

RuntimeInstall::~RuntimeInstall() {
    m_cancel = true;
    if (m_worker.joinable()) m_worker.join();
}

void RuntimeInstall::bump() { m_status.revision++; }

RuntimeStatus RuntimeInstall::status() const {
    std::lock_guard lock(m_mutex);
    RuntimeStatus s = m_status;
    if (s.state == RuntimeState::Busy) {
        const double t = now_s();
        s.phase_seconds = t - m_phase_start;
        const uint64_t moved = s.done > m_phase_base ? s.done - m_phase_base : 0;
        if (s.phase_seconds >= 3.0 && moved > 0 && s.total > s.done)
            s.eta_seconds = (double)(s.total - s.done) * s.phase_seconds / (double)moved;
    }
    return s;
}

bool RuntimeInstall::ready() const {
    std::lock_guard lock(m_mutex);
    return m_status.installed_set > 0 && m_status.bad_files.empty();
}

bool RuntimeInstall::busy() const {
    std::lock_guard lock(m_mutex);
    return m_status.state == RuntimeState::Busy || m_status.state == RuntimeState::Paused;
}

bool RuntimeInstall::any_partial() const {
    std::error_code ec;
    for (const auto& a : m_pins.archives) {
        const fs::path f = m_paths.downloads() / a.name;
        if (fs::exists(f, ec) || fs::exists(fs::path(f).concat(".part"), ec)) return true;
    }
    return false;
}

void RuntimeInstall::probe() {
    std::lock_guard lock(m_mutex);
    probe_locked();
}

// Reads the marker and checks that every program it lists is there. With the lock held.
void RuntimeInstall::probe_locked() {
    std::error_code ec;
    // An earlier run stopped in the middle of the swap: the old install goes back.
    if (!fs::exists(m_paths.install, ec) && fs::exists(m_paths.old(), ec)) {
        fs::rename(m_paths.old(), m_paths.install, ec);
        PV_LOG("runtime: put back the install an interrupted swap had set aside%s", ec ? (" (failed: " + ec.message() + ")").c_str() : "");
    }
    if (!m_running) {
        fs::remove_all(m_paths.staging(), ec);
        fs::remove_all(m_paths.old(), ec);
    }
    RuntimeStatus& s = m_status;
    s.job = RuntimeJob::None;
    s.phase = RuntimePhase::None;
    s.done = s.total = 0;
    s.eta_seconds = -1;
    s.error = RuntimeError::None;
    s.part.clear();
    s.details.clear();
    s.need_mb = 0;
    s.bad_files.clear();
    s.installed_set = 0;
    s.installed_name.clear();
    m_marker_files.clear();
    std::string perr;
    const Json j = Json::parse(platform::read_text(m_paths.marker()), &perr);
    if (perr.empty() && j["setVersion"].as_int(0) > 0 && j["files"].is_object()) {
        s.installed_set = j["setVersion"].as_int(0);
        s.installed_name = j["name"].as_string("");
        for (const auto& [rel, sha] : j["files"].members())
            if (is_safe_relative_path(rel)) m_marker_files.push_back({rel, sha.as_string("")});
        if (!m_running) refresh_vc_runtime_locked();
        for (const auto& [rel, sha] : m_marker_files)
            if (!fs::is_regular_file(rel_path(m_paths.install, rel), ec)) s.bad_files.push_back(rel);
    }
    if (s.installed_set == 0) s.state = RuntimeState::Missing;
    else if (!s.bad_files.empty()) s.state = RuntimeState::Damaged;
    else if (s.installed_set < m_pins.set_version) s.state = RuntimeState::UpdateAvailable;
    else s.state = RuntimeState::Ready;
    s.resumable = any_partial();
    bump();
}

// --- jobs -------------------------------------------------------------------

void RuntimeInstall::download() {
    std::lock_guard lock(m_mutex);
    if (m_running) return;
    start(RuntimeJob::Install, Source::Network);
}

void RuntimeInstall::use_folder(const fs::path& dir) {
    std::lock_guard lock(m_mutex);
    if (m_running) return;
    start(RuntimeJob::Install, Source::Folder, dir);
}

void RuntimeInstall::check_files() {
    std::lock_guard lock(m_mutex);
    if (m_running || m_status.installed_set == 0) return;
    start(RuntimeJob::Check, Source::Network);
}

void RuntimeInstall::repair() {
    std::lock_guard lock(m_mutex);
    if (m_running || m_status.installed_set == 0) return;
    start(RuntimeJob::Repair, Source::Network);
}

void RuntimeInstall::update() {
    std::lock_guard lock(m_mutex);
    if (m_running) return;
    start(RuntimeJob::Update, Source::Network);
}

void RuntimeInstall::resume() {
    std::lock_guard lock(m_mutex);
    if (m_running || m_status.state != RuntimeState::Paused) return;
    start(m_last_job, m_last_source, m_last_folder);
}

void RuntimeInstall::retry() {
    std::lock_guard lock(m_mutex);
    if (m_running || m_last_job == RuntimeJob::None) return;
    start(m_last_job, m_last_source, m_last_folder);
}

void RuntimeInstall::pause() {
    std::lock_guard lock(m_mutex);
    if (!m_running || m_status.phase != RuntimePhase::Download) return;
    m_pause = true;
    m_cancel = true;
}

void RuntimeInstall::cancel() {
    {
        std::lock_guard lock(m_mutex);
        if (!m_running) {
            if (m_status.state == RuntimeState::Paused || m_status.state == RuntimeState::Failed) probe_locked();
            return;
        }
        m_pause = false;
        m_cancel = true;
    }
}

void RuntimeInstall::wait_idle() {
    if (m_worker.joinable()) m_worker.join();
}

// With the lock held.
void RuntimeInstall::start(RuntimeJob job, Source source, const fs::path& folder) {
    if (m_worker.joinable()) m_worker.join(); // the last one has finished: m_running is false
    m_cancel = false;
    m_pause = false;
    m_running = true;
    m_last_job = job;
    m_last_source = source;
    m_last_folder = folder;
    RuntimeStatus& s = m_status;
    if (s.state != RuntimeState::Busy && s.state != RuntimeState::Paused && s.state != RuntimeState::Failed) s.before = s.state;
    s.state = RuntimeState::Busy;
    s.job = job;
    s.phase = RuntimePhase::None;
    s.done = s.total = 0;
    s.from_folder = source == Source::Folder;
    s.error = RuntimeError::None;
    s.part.clear();
    s.details.clear();
    s.need_mb = 0;
    bump();
    m_worker = std::thread([this, job, source, folder] { run(job, source, folder); });
}

void RuntimeInstall::run(RuntimeJob job, Source source, fs::path folder) {
    bool ok = false;
    PV_LOG("runtime: %s started%s", job == RuntimeJob::Install ? "install" : job == RuntimeJob::Check ? "check" : job == RuntimeJob::Repair ? "repair" : "update",
           source == Source::Folder ? (" from " + path_utf8(folder)).c_str() : "");
    try {
        switch (job) {
        case RuntimeJob::Install: ok = run_install(source, folder, false); break;
        case RuntimeJob::Update: ok = run_install(source, folder, true); break;
        case RuntimeJob::Check: ok = run_check(); break;
        case RuntimeJob::Repair: ok = run_repair(); break;
        case RuntimeJob::None: break;
        }
    } catch (const std::exception& e) {
        fail(RuntimeError::Write, "", e.what());
    }
    std::error_code ec;
    fs::remove_all(m_paths.staging(), ec);
    std::lock_guard lock(m_mutex);
    m_running = false;
    if (m_cancel) {
        if (m_pause) {
            m_status.state = RuntimeState::Paused;
            m_status.eta_seconds = -1;
            m_status.resumable = true;
            PV_LOG("runtime: paused at %llu of %llu bytes", (unsigned long long)m_status.done, (unsigned long long)m_status.total);
            bump();
        } else {
            PV_LOG("runtime: cancelled");
            probe_locked();
        }
        return;
    }
    if (m_status.error != RuntimeError::None) {
        const RuntimeError e = m_status.error;
        const std::string part = m_status.part, details = m_status.details;
        const uint64_t need = m_status.need_mb;
        probe_locked(); // what is installed stays as it was
        m_status.state = RuntimeState::Failed;
        m_status.error = e;
        m_status.part = part;
        m_status.details = details;
        m_status.need_mb = need;
        PV_LOG("runtime: failed (%d) %s: %s", (int)e, part.c_str(), details.c_str());
        bump();
        return;
    }
    if (!ok) { // nothing failed and nothing was cancelled: should not happen
        probe_locked();
        return;
    }
    const std::vector<std::string> bad = m_status.bad_files;
    probe_locked();
    if (job == RuntimeJob::Check && !bad.empty()) {
        m_status.bad_files = bad;
        m_status.state = RuntimeState::Damaged;
    }
    PV_LOG("runtime: done, %s", m_status.state == RuntimeState::Damaged ? "damaged" : "ready");
    bump();
}

// --- status -----------------------------------------------------------------

void RuntimeInstall::set_phase(RuntimePhase p, uint64_t total, uint64_t done) {
    std::lock_guard lock(m_mutex);
    m_status.phase = p;
    m_status.total = total;
    m_status.done = done;
    m_status.eta_seconds = -1;
    m_phase_start = now_s();
    m_phase_base = done;
    bump();
}

void RuntimeInstall::set_progress(uint64_t done) {
    std::lock_guard lock(m_mutex);
    m_status.done = done;
    bump();
}

void RuntimeInstall::fail(RuntimeError e, const std::string& part, const std::string& details, uint64_t need_mb) {
    std::lock_guard lock(m_mutex);
    if (m_status.error != RuntimeError::None) return; // the first cause counts
    m_status.error = e;
    m_status.part = part;
    m_status.details = details;
    m_status.need_mb = need_mb;
    bump();
}

bool RuntimeInstall::enough_space(uint64_t need_bytes) {
    const uint64_t free = m_hooks.free_space(m_paths.work);
    if (free >= need_bytes + kMargin) return true;
    fail(RuntimeError::DiskFull, "",
         "need " + std::to_string(mb_up(need_bytes + kMargin)) + " MB on the drive of " + path_utf8(m_paths.work) + ", " +
             std::to_string(free >> 20) + " MB free",
         mb_up(need_bytes + kMargin - std::min(free, need_bytes + kMargin)));
    return false;
}

// --- install ----------------------------------------------------------------

// Downloads one archive to <name>.part, from where an earlier attempt stopped.
bool RuntimeInstall::download_archive(const PinnedArchive& a, const fs::path& final_path) {
    const fs::path part = fs::path(final_path).concat(".part");
    std::error_code ec;
    uint64_t have = existing_size(part);
    if (have > a.size) {
        fs::remove(part, ec);
        have = 0;
    }
    if (have == a.size) return true;
    uint64_t before;
    {
        std::lock_guard lock(m_mutex);
        before = m_status.done - std::min(m_status.done, have);
    }
    std::ofstream out;
    bool size_changed = false, write_failed = false, too_long = false;
    uint64_t server_total = 0;
    auto open = [&](bool append) {
        out.close();
        out.clear();
        out.open(part, std::ios::binary | (append ? std::ios::app : std::ios::trunc));
        return (bool)out;
    };
    if (!open(have > 0)) {
        fail(RuntimeError::Write, a.name, "cannot write " + path_utf8(part));
        return false;
    }
    if (have > 0) PV_LOG("runtime: %s continues from byte %llu", a.name.c_str(), (unsigned long long)have);
    const platform::HttpOutcome r = m_hooks.fetch(
        a.url, have,
        [&](const platform::HttpHead& h) {
            if (h.total != 0 && h.total != a.size) {
                size_changed = true;
                server_total = h.total;
                return false;
            }
            if (h.offset != have) { // no range support: from the start
                PV_LOG("runtime: the server sent %s from byte 0, not %llu: starting it again", a.name.c_str(), (unsigned long long)have);
                have = 0;
                if (!open(false)) {
                    write_failed = true;
                    return false;
                }
                set_progress(before);
            }
            return true;
        },
        [&](const void* data, size_t n) {
            if (have + n > a.size) {
                too_long = true;
                return false;
            }
            out.write((const char*)data, (std::streamsize)n);
            if (!out) {
                write_failed = true;
                return false;
            }
            have += n;
            set_progress(before + have);
            return true;
        },
        m_cancel);
    out.close();
    switch (r.result) {
    case platform::HttpResult::Ok:
        if (have != a.size) {
            fail(RuntimeError::Offline, a.name, "the connection ended at byte " + std::to_string(have) + " of " + std::to_string(a.size));
            return false;
        }
        return true;
    case platform::HttpResult::Cancelled: return false;
    case platform::HttpResult::Offline: fail(RuntimeError::Offline, a.name, r.detail); return false;
    case platform::HttpResult::NotFound:
        fail(RuntimeError::FileGone, a.name, r.detail);
        return false;
    case platform::HttpResult::Stopped:
        if (size_changed) {
            fs::remove(part, ec);
            fail(RuntimeError::FileGone, a.name,
                 a.url + " is now " + std::to_string(server_total) + " bytes; the pinned file has " + std::to_string(a.size));
        } else if (too_long) {
            fs::remove(part, ec);
            fail(RuntimeError::Mismatch, a.name, a.url + " sent more than the pinned " + std::to_string(a.size) + " bytes");
        } else {
            fail(RuntimeError::Write, a.name, "cannot write " + path_utf8(part));
        }
        return false;
    case platform::HttpResult::HttpError:
    case platform::HttpResult::Unsupported:
        fail(RuntimeError::Server, a.name, r.detail);
        return false;
    }
    return false;
}

// Finds one archive: downloaded and checked, or in the player's folder.
bool RuntimeInstall::obtain(const PinnedArchive& a, Source source, const fs::path& folder, Obtained* out) {
    std::error_code ec;
    out->pin = &a;
    out->archive.clear();
    out->tree.clear();
    fs::path file;
    bool ours = false;
    if (source == Source::Network) {
        file = m_paths.downloads() / a.name;
        ours = true;
        if (!fs::exists(file, ec)) file = fs::path(file).concat(".part");
    } else {
        file = folder / a.name;
        if (!fs::is_regular_file(file, ec)) {
            // An unpacked copy: every pinned program at its place, in the folder or in its root folder.
            for (const fs::path& t : {folder, folder / platform::path_from_utf8(a.root)}) {
                bool all = true;
                for (const auto& f : a.files)
                    if (!fs::is_regular_file(rel_path(t, a.inner(f.first)), ec)) {
                        all = false;
                        break;
                    }
                if (all) {
                    out->tree = t;
                    return true;
                }
            }
            fail(RuntimeError::FolderIncomplete, a.name, path_utf8(folder) + " has neither " + a.name + " nor an unpacked copy of it");
            return false;
        }
    }
    const uint64_t size = existing_size(file);
    if (size != a.size) {
        if (ours) fs::remove(file, ec);
        fail(RuntimeError::Mismatch, a.name, path_utf8(file) + " has " + std::to_string(size) + " bytes; the pinned file has " + std::to_string(a.size));
        return false;
    }
    uint64_t base;
    {
        std::lock_guard lock(m_mutex);
        base = m_status.done;
    }
    const std::string sha = platform::sha256_file(file, [&](uint64_t n) { set_progress(base + n); }, &m_cancel);
    if (m_cancel) return false;
    if (sha != a.sha256) {
        if (ours) fs::remove(file, ec);
        fail(RuntimeError::Mismatch, a.name,
             path_utf8(file) + ": SHA-256 " + (sha.empty() ? std::string("unreadable") : sha) + ", pinned " + a.sha256);
        return false;
    }
    if (ours && file.extension() == ".part") {
        const fs::path final_path = m_paths.downloads() / a.name;
        fs::rename(file, final_path, ec);
        if (ec) {
            fail(RuntimeError::Write, a.name, "cannot rename " + path_utf8(file) + ": " + ec.message());
            return false;
        }
        file = final_path;
    }
    out->archive = file;
    return true;
}

// Unpacks or copies every part into `dest`. With `only`, just those install paths.
bool RuntimeInstall::unpack_into(const std::vector<Obtained>& parts, const fs::path& dest, const std::vector<std::string>* only) {
    std::error_code ec;
    fs::remove_all(dest, ec);
    fs::create_directories(dest, ec);
    if (ec) {
        fail(RuntimeError::Write, "", "cannot create " + path_utf8(dest) + ": " + ec.message());
        return false;
    }
    uint64_t total = 0;
    for (const Obtained& o : parts) {
        if (only) {
            for (const std::string& rel : *only) total += o.pin->holds(rel);
        } else {
            total += o.pin->unpack_all ? o.pin->unpacked_files : o.pin->files.size();
        }
    }
    set_phase(RuntimePhase::Unpack, std::max<uint64_t>(total, 1));
    double last_count = 0;
    auto tick = [&]() {
        const double t = now_s();
        if (t - last_count < 0.5) return;
        last_count = t;
        set_progress(std::min(count_files(dest), total));
    };
    for (const Obtained& o : parts) {
        const PinnedArchive& a = *o.pin;
        std::vector<std::string> rels; // empty: everything
        if (only) {
            for (const std::string& rel : *only)
                if (a.holds(rel)) rels.push_back(rel);
            if (rels.empty()) continue;
        } else if (!a.unpack_all) {
            for (const auto& f : a.files) rels.push_back(f.first);
        }
        if (!o.archive.empty()) {
            std::vector<std::string> members;
            for (const std::string& rel : rels) members.push_back(a.member(rel));
            const fs::path into = a.dest.empty() ? dest : rel_path(dest, a.dest);
            fs::create_directories(into, ec);
            const platform::UnpackOutcome u = m_hooks.unpack(o.archive, into, a.root.empty() ? 0 : 1, members, m_cancel, tick);
            if (m_cancel) return false;
            if (!u.ok) {
                fail(RuntimeError::Unpack, a.name, u.detail);
                return false;
            }
        } else {
            // Copy from the unpacked folder: data files, and the programs that are pinned.
            auto copy_one = [&](const fs::path& from, const std::string& rel) {
                const fs::path to = rel_path(dest, rel);
                fs::create_directories(to.parent_path(), ec);
                fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
                if (ec) {
                    fail(RuntimeError::Write, a.name, "cannot copy " + path_utf8(from) + ": " + ec.message());
                    return false;
                }
                return true;
            };
            if (!rels.empty()) {
                for (const std::string& rel : rels) {
                    if (m_cancel || !copy_one(rel_path(o.tree, a.inner(rel)), rel)) return false;
                    tick();
                }
            } else {
                for (fs::recursive_directory_iterator it(o.tree, ec), end; !ec && it != end; it.increment(ec)) {
                    if (m_cancel) return false;
                    if (!it->is_regular_file(ec)) continue;
                    std::string generic = path_utf8(it->path().lexically_relative(o.tree));
                    std::replace(generic.begin(), generic.end(), '\\', '/');
                    if (generic == RuntimePaths::kMarker) continue;
                    if (!a.dest.empty()) generic = a.dest + "/" + generic;
                    if (is_program(it->path()) && !a.holds(generic)) continue; // only pinned programs
                    if (!copy_one(it->path(), generic)) return false;
                    tick();
                }
                if (ec) {
                    fail(RuntimeError::Write, a.name, "cannot read " + path_utf8(o.tree) + ": " + ec.message());
                    return false;
                }
            }
        }
    }
    set_progress(total);
    return true;
}

bool RuntimeInstall::add_vc_runtime(const fs::path& root, std::vector<std::pair<std::string, std::string>>* files,
                                    const std::vector<std::string>* only) {
    if (!m_pins.dolphin.present() || m_hooks.vc_runtime.empty()) return true;
    std::vector<std::pair<std::string, std::string>> want;
    std::string why;
    if (!app_vc_copy(m_hooks.vc_runtime, &want, &why)) {
        PV_LOG("runtime: %s: Dolphin uses the PC's Visual C++ runtime", why.c_str());
        return true;
    }
    for (const auto& [name, sha] : want) {
        const std::string rel = m_pins.dolphin.folder() + "/" + name;
        if (only && std::find(only->begin(), only->end(), rel) == only->end()) continue;
        std::string err;
        if (!copy_vc_file(m_hooks.vc_runtime / name, rel_path(root, rel), sha, &err)) {
            fail(err.find("SHA-256") != std::string::npos ? RuntimeError::Mismatch : RuntimeError::Write, name, err);
            return false;
        }
        if (m_cancel) return false;
        files->push_back({rel, sha});
    }
    return true;
}

void RuntimeInstall::refresh_vc_runtime_locked() {
    if (!m_pins.dolphin.present() || m_hooks.vc_runtime.empty() || m_status.installed_set == 0) return;
    std::vector<std::pair<std::string, std::string>> want;
    std::string why;
    if (!app_vc_copy(m_hooks.vc_runtime, &want, &why)) return;
    std::vector<std::pair<std::string, std::string>> replaced;
    for (const auto& [name, sha] : want) {
        const std::string rel = m_pins.dolphin.folder() + "/" + name;
        for (auto& [mrel, msha] : m_marker_files) {
            if (mrel != rel || msha == sha) continue;
            // The app ships another (newer) runtime than the one beside Dolphin: it takes its place.
            std::string err;
            if (!copy_vc_file(m_hooks.vc_runtime / name, rel_path(m_paths.install, rel), sha, &err)) {
                PV_LOG("runtime: %s not replaced by the app's newer copy: %s", rel.c_str(), err.c_str());
                continue;
            }
            msha = sha;
            replaced.push_back({rel, sha});
            PV_LOG("runtime: %s replaced by the app's newer copy", rel.c_str());
        }
    }
    update_marker_locked(replaced);
}

void RuntimeInstall::update_marker_locked(const std::vector<std::pair<std::string, std::string>>& changed) {
    if (changed.empty()) return;
    for (const auto& [rel, sha] : changed)
        for (auto& [mrel, msha] : m_marker_files)
            if (mrel == rel) msha = sha;
    std::string perr;
    Json j = Json::parse(platform::read_text(m_paths.marker()), &perr);
    if (!perr.empty() || !j["files"].is_object()) return;
    Json files = j["files"];
    for (const auto& [rel, sha] : changed) files.set(rel, sha);
    j.set("files", files);
    std::string err;
    if (!platform::write_text_atomic(m_paths.marker(), j.dump(), &err)) PV_LOG("runtime: the marker was not updated: %s", err.c_str());
}

bool RuntimeInstall::verify_tree(const fs::path& root, const std::vector<std::pair<std::string, std::string>>& files,
                                 const std::string& part_hint) {
    for (const auto& [rel, pin] : files) {
        if (m_cancel) return false;
        const fs::path p = rel_path(root, rel);
        const std::string sha = platform::sha256_file(p, {}, &m_cancel);
        if (m_cancel) return false;
        if (sha != pin) {
            const PinnedArchive* a = m_pins.archive_of(rel);
            fail(RuntimeError::Mismatch, a ? a->name : part_hint,
                 rel + ": SHA-256 " + (sha.empty() ? std::string("missing") : sha) + ", pinned " + pin);
            return false;
        }
    }
    return true;
}

bool RuntimeInstall::run_install(Source source, const fs::path& folder, bool update) {
    (void)update;
    std::error_code ec;
    fs::create_directories(m_paths.downloads(), ec);
    if (ec) {
        fail(RuntimeError::Write, "", "cannot create " + path_utf8(m_paths.downloads()) + ": " + ec.message());
        return false;
    }
    // Space: what is left to download, plus the install.
    uint64_t to_download = 0, download_total = 0, present = 0;
    if (source == Source::Network) {
        for (const auto& a : m_pins.archives) {
            if (fs::exists(m_paths.downloads() / a.name, ec)) continue;
            const uint64_t have = std::min(existing_size(fs::path(m_paths.downloads() / a.name).concat(".part")), a.size);
            download_total += a.size;
            present += have;
            to_download += a.size - have;
        }
    }
    if (!enough_space(to_download + m_pins.installed_size())) return false;

    if (source == Source::Network && download_total > 0) {
        set_phase(RuntimePhase::Download, download_total, present);
        for (const auto& a : m_pins.archives) {
            const fs::path final_path = m_paths.downloads() / a.name;
            if (fs::exists(final_path, ec)) continue;
            if (!download_archive(a, final_path)) return false;
        }
    }
    // Check: every archive against its pin (an unpacked folder: its programs).
    uint64_t check_total = 0;
    for (const auto& a : m_pins.archives) check_total += a.size;
    set_phase(RuntimePhase::Check, check_total);
    std::vector<Obtained> parts(m_pins.archives.size());
    uint64_t checked = 0;
    for (size_t i = 0; i < m_pins.archives.size(); i++) {
        const PinnedArchive& a = m_pins.archives[i];
        if (!obtain(a, source, folder, &parts[i])) return false;
        if (!parts[i].tree.empty() && !verify_tree(parts[i].tree, a.files, a.name)) return false;
        checked += a.size;
        set_progress(checked);
    }
    // Unpack into staging, check every program there, and move it into place.
    if (!unpack_into(parts, m_paths.staging(), nullptr)) return false;
    std::vector<std::pair<std::string, std::string>> all;
    for (const auto& a : m_pins.archives) all.insert(all.end(), a.files.begin(), a.files.end());
    if (!verify_tree(m_paths.staging(), all, "")) return false;
    if (!add_vc_runtime(m_paths.staging(), &all)) return false;
    Json marker = Json::object();
    marker.set("setVersion", m_pins.set_version);
    marker.set("name", m_pins.name);
    marker.set("version", m_pins.version);
    Json files = Json::object();
    for (const auto& [rel, sha] : all) files.set(rel, sha);
    marker.set("files", files);
    std::string err;
    if (!platform::write_text_atomic(m_paths.staging() / RuntimePaths::kMarker, marker.dump(), &err)) {
        fail(RuntimeError::Write, "", err);
        return false;
    }
    if (m_cancel) return false;
    fs::remove_all(m_paths.old(), ec);
    const bool had = fs::exists(m_paths.install, ec);
    if (had) {
        fs::rename(m_paths.install, m_paths.old(), ec);
        if (ec) {
            fail(RuntimeError::Write, "", "cannot move " + path_utf8(m_paths.install) + " aside: " + ec.message());
            return false;
        }
    }
    fs::create_directories(m_paths.install.parent_path(), ec);
    fs::rename(m_paths.staging(), m_paths.install, ec);
    if (ec) {
        const std::string why = ec.message();
        if (had) fs::rename(m_paths.old(), m_paths.install, ec);
        fail(RuntimeError::Write, "", "cannot move the new runtime into " + path_utf8(m_paths.install) + ": " + why);
        return false;
    }
    fs::remove_all(m_paths.old(), ec);
    fs::remove_all(m_paths.downloads(), ec);
    fs::remove(m_paths.work, ec); // only when nothing else is in it
    PV_LOG("runtime: %s installed in %s", m_pins.name.c_str(), path_utf8(m_paths.install).c_str());
    return true;
}

bool RuntimeInstall::run_check() {
    std::vector<std::pair<std::string, std::string>> files;
    {
        std::lock_guard lock(m_mutex);
        files = m_marker_files;
    }
    uint64_t total = 0;
    for (const auto& f : files) total += existing_size(rel_path(m_paths.install, f.first));
    set_phase(RuntimePhase::Check, std::max<uint64_t>(total, 1));
    std::vector<std::string> bad;
    uint64_t done = 0;
    for (const auto& [rel, pin] : files) {
        const fs::path p = rel_path(m_paths.install, rel);
        const std::string sha = platform::sha256_file(p, [&](uint64_t n) { set_progress(done + n); }, &m_cancel);
        if (m_cancel) return false;
        done += existing_size(p);
        if (sha != pin) {
            bad.push_back(rel);
            PV_LOG("runtime: %s %s", rel.c_str(), sha.empty() ? "is missing" : "does not match its pin");
        }
    }
    std::lock_guard lock(m_mutex);
    m_status.bad_files = bad;
    return true;
}

bool RuntimeInstall::run_repair() {
    int installed_set;
    std::vector<std::string> bad;
    {
        std::lock_guard lock(m_mutex);
        installed_set = m_status.installed_set;
        bad = m_status.bad_files;
    }
    if (installed_set != m_pins.set_version) return run_install(Source::Network, {}, true); // an older set: install the current one
    if (bad.empty()) {
        if (!run_check()) return false;
        std::lock_guard lock(m_mutex);
        bad = m_status.bad_files;
        if (bad.empty()) return true;
    }
    std::error_code ec;
    // The Visual C++ runtime beside Dolphin comes from the app's own copy again.
    std::vector<std::string> vc_bad;
    for (const std::string& rel : bad)
        if (!m_pins.archive_of(rel)) vc_bad.push_back(rel);
    if (!vc_bad.empty()) {
        std::vector<std::pair<std::string, std::string>> copied;
        if (!add_vc_runtime(m_paths.install, &copied, &vc_bad)) return false;
        {
            // The app's copy is the one Dolphin gets, also when it is newer than the one installed.
            std::lock_guard lock(m_mutex);
            update_marker_locked(copied);
        }
        for (const auto& [rel, sha] : copied) {
            bad.erase(std::remove(bad.begin(), bad.end(), rel), bad.end());
            PV_LOG("runtime: repaired %s", rel.c_str());
        }
        if (copied.size() != vc_bad.size()) {
            fail(RuntimeError::FolderIncomplete, "vc-runtime", "the app has no copy of the Visual C++ runtime to repair it from");
            return false;
        }
        if (bad.empty()) {
            std::lock_guard lock(m_mutex);
            m_status.bad_files.clear();
            return true;
        }
    }
    fs::create_directories(m_paths.downloads(), ec);
    std::vector<const PinnedArchive*> needed;
    for (const std::string& rel : bad) {
        const PinnedArchive* a = m_pins.archive_of(rel);
        if (a && std::find(needed.begin(), needed.end(), a) == needed.end()) needed.push_back(a);
    }
    uint64_t to_download = 0, download_total = 0, present = 0;
    for (const PinnedArchive* a : needed) {
        if (fs::exists(m_paths.downloads() / a->name, ec)) continue;
        const uint64_t have = std::min(existing_size(fs::path(m_paths.downloads() / a->name).concat(".part")), a->size);
        download_total += a->size;
        present += have;
        to_download += a->size - have;
    }
    if (!enough_space(to_download)) return false;
    if (download_total > 0) {
        set_phase(RuntimePhase::Download, download_total, present);
        for (const PinnedArchive* a : needed)
            if (!fs::exists(m_paths.downloads() / a->name, ec) && !download_archive(*a, m_paths.downloads() / a->name)) return false;
    }
    uint64_t check_total = 0;
    for (const PinnedArchive* a : needed) check_total += a->size;
    set_phase(RuntimePhase::Check, check_total);
    std::vector<Obtained> parts(needed.size());
    for (size_t i = 0; i < needed.size(); i++)
        if (!obtain(*needed[i], Source::Network, {}, &parts[i])) return false;
    if (!unpack_into(parts, m_paths.staging(), &bad)) return false;
    std::vector<std::pair<std::string, std::string>> want;
    for (const std::string& rel : bad)
        if (const PinnedArchive* a = m_pins.archive_of(rel))
            for (const auto& f : a->files)
                if (f.first == rel) want.push_back(f);
    if (!verify_tree(m_paths.staging(), want, "")) return false;
    for (const auto& [rel, sha] : want) {
        const fs::path to = rel_path(m_paths.install, rel);
        fs::create_directories(to.parent_path(), ec);
        fs::rename(rel_path(m_paths.staging(), rel), to, ec);
        if (ec) {
            fail(RuntimeError::Write, rel, "cannot replace " + path_utf8(to) + ": " + ec.message());
            return false;
        }
        PV_LOG("runtime: repaired %s", rel.c_str());
    }
    fs::remove_all(m_paths.downloads(), ec);
    fs::remove(m_paths.work, ec);
    std::lock_guard lock(m_mutex);
    m_status.bad_files.clear();
    return true;
}

} // namespace pv::app
