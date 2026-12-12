// One HTTP(S) GET at a time, with resume from a byte offset. Windows: WinHTTP, which ships
// with Windows. The only caller is the game runtime setup, after the player agreed to it.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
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

} // namespace pv::platform
