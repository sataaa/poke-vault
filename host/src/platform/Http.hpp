// One HTTP(S) GET at a time, with resume from a byte offset, and one small form POST. Windows:
// WinHTTP, which ships with Windows. The callers are the game runtime setup, after the player
// agreed to it, and the RetroAchievements sign-in the player starts.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>

namespace pv::platform {

enum class HttpResult {
    Ok,
    Cancelled,   // `cancel` was set
    Offline,     // no connection: name not resolved, cannot connect, timed out, connection lost
    NotFound,    // 404 or 410: the file is gone
    HttpError,   // any other status, or a broken response
    Stopped,     // a callback returned false
    Unsupported, // no HTTP on this platform
};

struct HttpHead {
    int status = 0;
    uint64_t offset = 0; // where the body starts in the file: the requested offset for 206, else 0
    uint64_t total = 0;  // size of the whole file, 0 when the server does not say
};

struct HttpOutcome {
    HttpResult result = HttpResult::HttpError;
    int status = 0;
    std::string detail; // technical text for the Details box
};

// GETs `url`, asking for the bytes from `offset` on when it is above 0. A server that ignores
// the range answers 200 and the body starts at 0 (head.offset says so). `on_head` sees the
// answer before any body byte; `on_data` gets the body in pieces. Either may return false to stop.
HttpOutcome http_get(const std::string& url, uint64_t offset, const std::function<bool(const HttpHead&)>& on_head,
                     const std::function<bool(const void*, size_t)>& on_data, const std::atomic<bool>& cancel);

struct HttpReply {
    HttpResult result = HttpResult::HttpError;
    int status = 0;
    std::string body;   // the answer's body, whatever the status (at most the caller's limit)
    std::string detail; // technical text: never the request's body
    bool secure_failure = false; // the TLS connection or the server's certificate failed
    bool too_long = false;       // the answer was longer than the caller's limit
    int retry_after = 0;         // seconds the server asked to wait (Retry-After in seconds; 0: none)
};

// Stops a POST from another thread: abort() closes the request at once, so a call waiting on
// the network returns within moments, whatever its timeout.
class HttpAbort {
public:
    void abort();
    bool aborted() const { return m_aborted.load(); }
    // For http_post_form: the request it waits on (false when already aborted), and the request
    // back when it is done (true when it is still its to close).
    bool adopt(void* request);
    bool release();

private:
    std::mutex m_mutex;
    void* m_request = nullptr;
    std::atomic<bool> m_aborted{false};
};

// POSTs `form` (application/x-www-form-urlencoded) to `url` with this User-Agent. Only https
// (TLS 1.2 or newer), or plain http to 127.0.0.1; never a redirect. What is sent stays out of
// every error text. A 127.0.0.1 address goes straight there, never through a proxy. A longer
// answer than `max_body` bytes is refused.
HttpReply http_post_form(const std::string& url, const std::string& form, const std::string& user_agent, HttpAbort& abort,
                         int timeout_ms = 15000, size_t max_body = 64 * 1024);

} // namespace pv::platform
