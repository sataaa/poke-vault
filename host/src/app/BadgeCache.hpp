// Badge pictures: fetched from RetroAchievements' media host (public pictures, no account) only
// while the player is signed in with achievements on, kept in <data>\badges keyed by the badge's
// name (a changed badge gets a new name), at most 64 MiB, the least used going first. One picture
// at a time on a thread of its own, a little apart; failures are said once and asked again only on
// Refresh or once the service is reached again.
#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "AchievementProgress.hpp"

namespace pv::app::badges {

namespace fs = std::filesystem;

inline constexpr const char* kMediaBadgeBase = "https://media.retroachievements.org/Badge/";
inline constexpr uint64_t kCacheCap = 64ull << 20;
inline constexpr size_t kPictureMax = 512u << 10; // a badge is a few KiB; anything past this is not one
inline constexpr int kFetchGapMs = 150;

// The cache key of a badge name: letters, digits, '_' and '-', at most 32; "" when it is not one.
std::string badge_key(const std::string& name);
// Where its picture comes from: the answer's own address when it is the media host's (or, for the
// checks' pretend service, `loopback_ok` and http://127.0.0.1:...), else built from the name.
// "" when there is none.
std::string badge_url(const cheevos::Achievement& a, bool loopback_ok);
// Pictures are fetched only for a signed-in account the service has not refused, with
// achievements on.
bool may_fetch(bool signed_in, bool refused, bool achievements_on);
// The bytes start like a PNG file.
bool looks_like_png(const std::string& bytes);

// The pictures to fetch: those of the unlock toasts first (each shows only a few seconds), then
// the panel's, each key once.
std::vector<std::pair<std::string, std::string>> merge_wants(const std::vector<std::pair<std::string, std::string>>& first,
                                                             const std::vector<std::pair<std::string, std::string>>& then);

// <data>\badges
fs::path cache_dir(const fs::path& data_root);

class Cache {
public:
    explicit Cache(fs::path dir, uint64_t cap = kCacheCap);
    const fs::path& dir() const { return m_dir; }
    fs::path file_of(const std::string& key) const;
    bool has(const std::string& key) const; // a stored picture that starts like a PNG
    // Stores a picture (atomically), then removes the least used ones until the cache is under its
    // cap (never the one just stored). False when it could not be written.
    bool store(const std::string& key, const std::string& bytes);
    // Marks it used now (its file's time), so it goes last.
    void touch(const std::string& key);
    // The picture could not be read: its file goes. True the first time (fetch it again), false
    // after that (it stays a placeholder this run).
    bool damaged(const std::string& key);
    uint64_t size() const; // bytes stored
    void evict(const std::string& keep = {});
    bool forget_all(); // Sign out: every picture goes

private:
    fs::path m_dir;
    uint64_t m_cap;
    std::set<std::string> m_refetched;
};

// What one fetch gave.
struct Fetched {
    bool ok = false;
    int status = 0;
    bool offline = false; // no connection
    std::string bytes;
    std::string detail;
};
using Getter = std::function<Fetched(const std::string& url, const std::atomic<bool>& cancel)>;
// The real one: an HTTPS GET of at most kPictureMax bytes.
Fetched http_getter(const std::string& url, const std::atomic<bool>& cancel);

// The worker: wants are replaced each time (rows scrolled away drop out), fetched one at a time
// `gap_ms` apart, stored in the cache. Dropping it stops it at once.
class Fetcher {
public:
    Fetcher(fs::path dir, Getter get = http_getter, int gap_ms = kFetchGapMs);
    ~Fetcher();
    Fetcher(const Fetcher&) = delete;
    Fetcher& operator=(const Fetcher&) = delete;
    // (key, url) pairs in order of need; keys already stored, in flight or failed this run are skipped.
    void want(const std::vector<std::pair<std::string, std::string>>& wanted);
    // Keys stored since the last call.
    std::vector<std::string> take_done();
    // A line for host.log about the first failure (once a run), "" otherwise.
    std::string take_failure_note();
    bool idle() const;
    // A refresh, or the service reached again: failed pictures may be asked again, and the queue
    // paused by an offline answer goes on.
    void forget_failures();
    void retry(const std::string& key); // a damaged picture removed: it may be fetched once more
    void fail(const std::string& key);  // a picture that does not decode: a placeholder for the run
    // The last fetch found no connection: the queue rests until forget_failures().
    bool offline() const;

private:
    struct State;
    std::shared_ptr<State> m_state;
};

} // namespace pv::app::badges
