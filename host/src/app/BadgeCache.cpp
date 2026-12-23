#include "BadgeCache.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <thread>
#include <utility>

#include "../platform/Fs.hpp"
#include "../platform/Http.hpp"

namespace pv::app::badges {

std::string badge_key(const std::string& name) {
    if (name.empty() || name.size() > 32) return {};
    for (char c : name)
        if (!(std::isalnum((unsigned char)c) || c == '_' || c == '-')) return {};
    return name;
}

std::vector<std::pair<std::string, std::string>> merge_wants(const std::vector<std::pair<std::string, std::string>>& first,
                                                             const std::vector<std::pair<std::string, std::string>>& then) {
    std::vector<std::pair<std::string, std::string>> out;
    std::set<std::string> seen;
    for (const auto* v : {&first, &then})
        for (const auto& w : *v)
            if (!w.first.empty() && !w.second.empty() && seen.insert(w.first).second) out.push_back(w);
    return out;
}

std::string badge_url(const cheevos::Achievement& a, bool loopback_ok) {
    const std::string& u = a.badge_url;
    if (u.rfind("https://media.retroachievements.org/", 0) == 0) return u;
    if (loopback_ok && u.rfind("http://127.0.0.1:", 0) == 0) return u;
    const std::string key = badge_key(a.badge);
    if (key.empty()) return {};
    return std::string(kMediaBadgeBase) + key + ".png";
}

bool may_fetch(bool signed_in, bool refused, bool achievements_on) { return signed_in && !refused && achievements_on; }

bool looks_like_png(const std::string& b) { return b.size() >= 8 && b.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0; }

fs::path cache_dir(const fs::path& data_root) { return data_root / "badges"; }

Cache::Cache(fs::path dir, uint64_t cap) : m_dir(std::move(dir)), m_cap(cap) {}

fs::path Cache::file_of(const std::string& key) const { return m_dir / (key + ".png"); }

bool Cache::has(const std::string& key) const {
    if (badge_key(key).empty()) return false;
    std::error_code ec;
    const fs::path f = file_of(key);
    if (!fs::is_regular_file(f, ec) || fs::file_size(f, ec) < 8) return false;
    std::string head = platform::read_text(f).substr(0, 8);
    return looks_like_png(head);
}

bool Cache::store(const std::string& key, const std::string& bytes) {
    if (badge_key(key).empty()) return false;
    std::error_code ec;
    fs::create_directories(m_dir, ec);
    std::string err;
    if (!platform::write_text_atomic(file_of(key), bytes, &err)) return false;
    evict(key);
    return true;
}

void Cache::touch(const std::string& key) {
    std::error_code ec;
    fs::last_write_time(file_of(key), fs::file_time_type::clock::now(), ec);
}

bool Cache::damaged(const std::string& key) {
    std::error_code ec;
    fs::remove(file_of(key), ec);
    return m_refetched.insert(key).second;
}

uint64_t Cache::size() const {
    uint64_t n = 0;
    std::error_code ec;
    if (!fs::is_directory(m_dir, ec)) return 0;
    for (const auto& e : fs::directory_iterator(m_dir, ec))
        if (e.is_regular_file(ec)) n += e.file_size(ec);
    return n;
}

void Cache::evict(const std::string& keep) {
    std::error_code ec;
    if (!fs::is_directory(m_dir, ec)) return;
    struct F {
        fs::path p;
        fs::file_time_type t;
        uint64_t size;
    };
    std::vector<F> files;
    uint64_t total = 0;
    for (const auto& e : fs::directory_iterator(m_dir, ec)) {
        if (!e.is_regular_file(ec)) continue;
        const uint64_t s = e.file_size(ec);
        total += s;
        files.push_back({e.path(), e.last_write_time(ec), s});
    }
    if (total <= m_cap) return;
    std::sort(files.begin(), files.end(), [](const F& a, const F& b) { return a.t < b.t; });
    const fs::path kept = keep.empty() ? fs::path() : file_of(keep);
    for (const F& f : files) {
        if (total <= m_cap) break;
        if (!keep.empty() && f.p == kept) continue;
        fs::remove(f.p, ec);
        total -= f.size;
    }
}

bool Cache::forget_all() {
    std::error_code ec;
    fs::remove_all(m_dir, ec);
    m_refetched.clear();
    return !fs::exists(m_dir, ec);
}

Fetched http_getter(const std::string& url, const std::atomic<bool>& cancel) {
    Fetched f;
    bool too_long = false;
    const platform::HttpOutcome o = platform::http_get(
        url, 0, [&](const platform::HttpHead& h) { f.status = h.status; return h.status == 200; },
        [&](const void* p, size_t n) {
            if (f.bytes.size() + n > kPictureMax) {
                too_long = true;
                return false;
            }
            f.bytes.append((const char*)p, n);
            return true;
        },
        cancel);
    f.status = o.status ? o.status : f.status;
    f.offline = o.result == platform::HttpResult::Offline || o.result == platform::HttpResult::Unsupported;
    f.ok = o.result == platform::HttpResult::Ok && !too_long && looks_like_png(f.bytes);
    f.detail = too_long ? "longer than a badge" : o.detail;
    return f;
}

struct Fetcher::State {
    fs::path dir;
    Getter get;
    int gap_ms = kFetchGapMs;
    std::mutex m;
    std::condition_variable cv;
    std::deque<std::pair<std::string, std::string>> queue;
    std::set<std::string> busy, failed, done_keys;
    std::vector<std::string> done;
    std::string note;
    bool noted = false;
    bool working = false;
    bool offline = false; // resting after an offline answer, until forget_failures()
    std::mutex store_m;   // held while a picture is stored: once stop is set under it, none is
    std::atomic<bool> stop{false};
    std::chrono::steady_clock::time_point pause_until{};
};

Fetcher::Fetcher(fs::path dir, Getter get, int gap_ms) : m_state(std::make_shared<State>()) {
    m_state->dir = std::move(dir);
    m_state->get = std::move(get);
    m_state->gap_ms = gap_ms;
    std::thread([s = m_state]() {
        Cache cache(s->dir);
        auto last = std::chrono::steady_clock::now() - std::chrono::hours(1);
        while (!s->stop) {
            std::pair<std::string, std::string> job;
            {
                std::unique_lock<std::mutex> lock(s->m);
                s->working = false;
                s->cv.wait(lock, [&] { return s->stop || (!s->queue.empty() && !s->offline); });
                if (s->stop) break;
                job = s->queue.front();
                s->queue.pop_front();
                s->busy.insert(job.first);
                s->working = true;
            }
            // Gentle: a little apart, and a minute's rest after the host asked for one (429).
            auto due = std::max(last + std::chrono::milliseconds(s->gap_ms), s->pause_until);
            while (std::chrono::steady_clock::now() < due && !s->stop) std::this_thread::sleep_for(std::chrono::milliseconds(10));
            if (s->stop) break;
            last = std::chrono::steady_clock::now();
            const Fetched f = s->get(job.second, s->stop);
            bool stored = false;
            if (f.ok) {
                // Never after the Fetcher is dropped (Sign out removes the folder right after).
                std::lock_guard<std::mutex> guard(s->store_m);
                if (s->stop) break;
                stored = cache.store(job.first, f.bytes);
            }
            std::lock_guard<std::mutex> lock(s->m);
            s->busy.erase(job.first);
            if (stored) {
                s->done.push_back(job.first);
                s->done_keys.insert(job.first);
            } else {
                s->failed.insert(job.first);
                if (f.offline) s->offline = true; // no more tries (each would wait out its timeout) until asked again
                if (f.status == 429) s->pause_until = std::chrono::steady_clock::now() + std::chrono::seconds(60);
                if (!s->noted) {
                    s->noted = true;
                    s->note = "badge " + job.first + " not fetched (" +
                              (f.offline ? std::string("offline") : f.status ? "HTTP " + std::to_string(f.status) : f.detail) +
                              "); placeholders for pictures that fail, said once";
                }
            }
        }
        std::lock_guard<std::mutex> lock(s->m);
        s->working = false;
    }).detach();
}

Fetcher::~Fetcher() {
    {
        std::lock_guard<std::mutex> guard(m_state->store_m); // a picture being stored is done first
        m_state->stop = true;
    }
    m_state->cv.notify_all();
}

void Fetcher::want(const std::vector<std::pair<std::string, std::string>>& wanted) {
    std::lock_guard<std::mutex> lock(m_state->m);
    m_state->queue.clear();
    std::set<std::string> seen;
    Cache cache(m_state->dir);
    for (const auto& w : wanted) {
        if (badge_key(w.first).empty() || w.second.empty() || !seen.insert(w.first).second) continue;
        if (m_state->busy.count(w.first) || m_state->failed.count(w.first) || m_state->done_keys.count(w.first)) continue;
        if (cache.has(w.first)) continue;
        m_state->queue.push_back(w);
    }
    if (!m_state->queue.empty()) m_state->cv.notify_all();
}

std::vector<std::string> Fetcher::take_done() {
    std::lock_guard<std::mutex> lock(m_state->m);
    return std::exchange(m_state->done, {});
}

std::string Fetcher::take_failure_note() {
    std::lock_guard<std::mutex> lock(m_state->m);
    return std::exchange(m_state->note, {});
}

bool Fetcher::idle() const {
    std::lock_guard<std::mutex> lock(m_state->m);
    return (m_state->queue.empty() || m_state->offline) && !m_state->working;
}

void Fetcher::forget_failures() {
    std::lock_guard<std::mutex> lock(m_state->m);
    m_state->failed.clear();
    m_state->offline = false;
    m_state->cv.notify_all();
}

void Fetcher::fail(const std::string& key) {
    std::lock_guard<std::mutex> lock(m_state->m);
    m_state->failed.insert(key);
    m_state->done_keys.erase(key);
}

bool Fetcher::offline() const {
    std::lock_guard<std::mutex> lock(m_state->m);
    return m_state->offline;
}

void Fetcher::retry(const std::string& key) {
    std::lock_guard<std::mutex> lock(m_state->m);
    m_state->failed.erase(key);
    m_state->done_keys.erase(key);
}

} // namespace pv::app::badges
