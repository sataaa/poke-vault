#include "Http.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

#include <vector>

#include "Win32Util.hpp"

#pragma comment(lib, "winhttp.lib")
#endif

namespace pv::platform {

void HttpAbort::abort() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_aborted = true;
#ifdef _WIN32
    // Closing the request ends a call that waits on it (WinHTTP's own way to cancel).
    if (m_request) WinHttpCloseHandle((HINTERNET)m_request);
#endif
    m_request = nullptr;
}

bool HttpAbort::adopt(void* request) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_aborted) return false;
    m_request = request;
    return true;
}

bool HttpAbort::release() {
    std::lock_guard<std::mutex> lock(m_mutex);
    const bool mine = m_request != nullptr;
    m_request = nullptr;
    return mine;
}

#ifdef _WIN32

namespace {

struct Handle {
    HINTERNET h = NULL;
    ~Handle() {
        if (h) WinHttpCloseHandle(h);
    }
};

bool offline_error(DWORD e) {
    switch (e) {
    case ERROR_WINHTTP_NAME_NOT_RESOLVED:
    case ERROR_WINHTTP_CANNOT_CONNECT:
    case ERROR_WINHTTP_TIMEOUT:
    case ERROR_WINHTTP_CONNECTION_ERROR:
    case ERROR_WINHTTP_RESEND_REQUEST:
    case ERROR_WINHTTP_AUTO_PROXY_SERVICE_ERROR:
        return true;
    default:
        return false;
    }
}

// The TLS connection or the server's certificate failed (not a lost connection).
bool secure_error(DWORD e) {
    switch (e) {
    case ERROR_WINHTTP_SECURE_FAILURE:
    case ERROR_WINHTTP_SECURE_CHANNEL_ERROR:
    case ERROR_WINHTTP_SECURE_INVALID_CERT:
    case ERROR_WINHTTP_SECURE_CERT_DATE_INVALID:
    case ERROR_WINHTTP_SECURE_CERT_CN_INVALID:
    case ERROR_WINHTTP_SECURE_INVALID_CA:
    case ERROR_WINHTTP_SECURE_CERT_REV_FAILED:
    case ERROR_WINHTTP_SECURE_CERT_REVOKED:
    case ERROR_WINHTTP_SECURE_CERT_WRONG_USAGE:
        return true;
    default:
        return false;
    }
}

HttpOutcome fail(DWORD e, const char* what) {
    HttpOutcome o;
    o.result = offline_error(e) ? HttpResult::Offline : HttpResult::HttpError;
    o.detail = std::string(what) + ": " + win_error(e) + " (" + std::to_string(e) + ")";
    return o;
}

// "bytes 100-199/1000" -> 1000
uint64_t content_range_total(HINTERNET req) {
    wchar_t buf[128] = {};
    DWORD len = sizeof buf;
    if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_CONTENT_RANGE, WINHTTP_HEADER_NAME_BY_INDEX, buf, &len, WINHTTP_NO_HEADER_INDEX))
        return 0;
    const wchar_t* slash = wcschr(buf, L'/');
    return slash && slash[1] != L'*' ? wcstoull(slash + 1, nullptr, 10) : 0;
}

} // namespace

HttpOutcome http_get(const std::string& url, uint64_t offset, const std::function<bool(const HttpHead&)>& on_head,
                     const std::function<bool(const void*, size_t)>& on_data, const std::atomic<bool>& cancel) {
    const std::wstring wurl = widen(url);
    URL_COMPONENTS uc = {sizeof uc};
    wchar_t host[256] = {}, path[2048] = {};
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) return fail(GetLastError(), "bad address");
    const bool https = uc.nScheme == INTERNET_SCHEME_HTTPS;

    Handle session{WinHttpOpen(L"PokeVault", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.h) session.h = WinHttpOpen(L"PokeVault", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session.h) return fail(GetLastError(), "WinHttpOpen");
    // Resolve, connect, send: 15 s each; a silent connection: 20 s.
    WinHttpSetTimeouts(session.h, 15000, 15000, 15000, 20000);
    Handle connect{WinHttpConnect(session.h, host, uc.nPort, 0)};
    if (!connect.h) return fail(GetLastError(), "WinHttpConnect");
    Handle req{WinHttpOpenRequest(connect.h, L"GET", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                  https ? WINHTTP_FLAG_SECURE : 0)};
    if (!req.h) return fail(GetLastError(), "WinHttpOpenRequest");
    std::wstring headers;
    if (offset > 0) headers = L"Range: bytes=" + std::to_wstring(offset) + L"-\r\n";
    if (cancel) return {HttpResult::Cancelled, 0, "cancelled"};
    if (!WinHttpSendRequest(req.h, headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.c_str(), headers.empty() ? 0 : (DWORD)-1L,
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0))
        return fail(GetLastError(), "sending the request");
    if (!WinHttpReceiveResponse(req.h, NULL)) return fail(GetLastError(), "waiting for the answer");

    HttpOutcome out;
    {
        DWORD code = 0, len = sizeof code;
        if (WinHttpQueryHeaders(req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &len,
                                WINHTTP_NO_HEADER_INDEX))
            out.status = (int)code;
    }
    HttpHead head;
    head.status = out.status;
    if (out.status == 404 || out.status == 410) {
        out.result = HttpResult::NotFound;
        out.detail = "HTTP " + std::to_string(out.status) + " for " + url;
        return out;
    }
    if (out.status == 206) {
        head.offset = offset;
        head.total = content_range_total(req.h);
    } else if (out.status == 200) {
        head.offset = 0;
        wchar_t buf[64] = {};
        DWORD len = sizeof buf;
        if (WinHttpQueryHeaders(req.h, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, buf, &len, WINHTTP_NO_HEADER_INDEX))
            head.total = wcstoull(buf, nullptr, 10);
    } else {
        out.result = HttpResult::HttpError;
        out.detail = "HTTP " + std::to_string(out.status) + " for " + url;
        return out;
    }
    if (on_head && !on_head(head)) {
        out.result = HttpResult::Stopped;
        out.detail = "stopped after the answer";
        return out;
    }
    std::vector<char> buf(256 * 1024);
    for (;;) {
        if (cancel) return {HttpResult::Cancelled, out.status, "cancelled"};
        DWORD got = 0;
        if (!WinHttpReadData(req.h, buf.data(), (DWORD)buf.size(), &got)) {
            HttpOutcome f = fail(GetLastError(), "reading");
            f.status = out.status;
            return f;
        }
        if (got == 0) break;
        if (!on_data(buf.data(), got)) {
            out.result = HttpResult::Stopped;
            out.detail = "stopped while reading";
            return out;
        }
    }
    out.result = HttpResult::Ok;
    return out;
}

HttpReply http_post_form(const std::string& url, const std::string& form, const std::string& user_agent, HttpAbort& abort,
                         int timeout_ms, size_t max_body) {
    HttpReply out;
    auto failed = [&](DWORD e, const char* what) {
        const HttpOutcome f = fail(e, what);
        out.secure_failure = !abort.aborted() && secure_error(e);
        out.result = abort.aborted() ? HttpResult::Cancelled : f.result;
        out.detail = abort.aborted() ? "cancelled" : f.detail;
        return out;
    };
    auto refused = [&](const char* why) {
        out.result = HttpResult::HttpError;
        out.detail = why;
        return out;
    };
    const std::wstring wurl = widen(url);
    URL_COMPONENTS uc = {sizeof uc};
    wchar_t host[256] = {}, path[2048] = {};
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) return failed(GetLastError(), "bad address");
    const bool https = uc.nScheme == INTERNET_SCHEME_HTTPS;
    const bool loopback = wcscmp(host, L"127.0.0.1") == 0;
    // A password goes only over TLS, or to this PC.
    if (!https && !(loopback && uc.nScheme == INTERNET_SCHEME_HTTP)) return refused("refused: not https");
    const std::wstring ua = widen(user_agent);
    Handle session{WinHttpOpen(ua.c_str(), loopback ? WINHTTP_ACCESS_TYPE_NO_PROXY : WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                               WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.h && !loopback)
        session.h = WinHttpOpen(ua.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session.h) return failed(GetLastError(), "WinHttpOpen");
    if (https) {
#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3
#define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3 0x00002000
#endif
        // TLS 1.2 at least (1.3 where Windows has it).
        DWORD tls = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
        if (!WinHttpSetOption(session.h, WINHTTP_OPTION_SECURE_PROTOCOLS, &tls, sizeof tls)) {
            tls = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
            if (!WinHttpSetOption(session.h, WINHTTP_OPTION_SECURE_PROTOCOLS, &tls, sizeof tls))
                return failed(GetLastError(), "TLS 1.2");
        }
    }
    WinHttpSetTimeouts(session.h, timeout_ms, timeout_ms, timeout_ms, timeout_ms);
    Handle connect{WinHttpConnect(session.h, host, uc.nPort, 0)};
    if (!connect.h) return failed(GetLastError(), "WinHttpConnect");
    const HINTERNET req = WinHttpOpenRequest(connect.h, L"POST", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                             https ? WINHTTP_FLAG_SECURE : 0);
    if (!req) return failed(GetLastError(), "WinHttpOpenRequest");
    // From here abort() may close the request from another thread; whoever closes it owns it.
    if (!abort.adopt(req)) {
        WinHttpCloseHandle(req);
        out.result = HttpResult::Cancelled;
        out.detail = "cancelled";
        return out;
    }
    struct Release {
        HttpAbort& a;
        HINTERNET h;
        ~Release() {
            if (a.release()) WinHttpCloseHandle(h);
        }
    } release{abort, req};
    // No cookies, no stored credentials, no redirect to another place.
    DWORD off = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_REDIRECTS;
    WinHttpSetOption(req, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off);
    const wchar_t* headers = L"Content-Type: application/x-www-form-urlencoded\r\n";
    if (!WinHttpSendRequest(req, headers, (DWORD)-1L, (LPVOID)form.data(), (DWORD)form.size(), (DWORD)form.size(), 0))
        return failed(GetLastError(), "sending the request");
    if (!WinHttpReceiveResponse(req, NULL)) return failed(GetLastError(), "waiting for the answer");
    {
        DWORD code = 0, len = sizeof code;
        if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &len,
                                 WINHTTP_NO_HEADER_INDEX)) {
            failed(GetLastError(), "reading the status");
            if (out.result == HttpResult::Offline) out.result = HttpResult::HttpError; // an answer came: not "offline"
            return out;
        }
        out.status = (int)code;
        DWORD wait = 0, wlen = sizeof wait;
        if (WinHttpQueryHeaders(req, WINHTTP_QUERY_RETRY_AFTER | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &wait, &wlen,
                                WINHTTP_NO_HEADER_INDEX))
            out.retry_after = (int)std::min<DWORD>(wait, 3600);
    }
    char buf[8192];
    for (;;) {
        DWORD got = 0;
        if (!WinHttpReadData(req, buf, sizeof buf, &got)) {
            const int status = out.status;
            failed(GetLastError(), "reading");
            out.status = status;
            return out;
        }
        if (got == 0) break;
        if (out.body.size() + got > max_body) {
            out.too_long = true;
            out.body.clear();
            return refused("the answer is too long");
        }
        out.body.append(buf, got);
    }
    out.result = out.status == 200 ? HttpResult::Ok : out.status == 404 || out.status == 410 ? HttpResult::NotFound : HttpResult::HttpError;
    if (out.result != HttpResult::Ok) out.detail = "HTTP " + std::to_string(out.status);
    return out;
}

#else

HttpReply http_post_form(const std::string&, const std::string&, const std::string&, HttpAbort&, int, size_t) {
    HttpReply r;
    r.result = HttpResult::Unsupported;
    r.detail = "no HTTP client on this platform";
    return r;
}

HttpOutcome http_get(const std::string&, uint64_t, const std::function<bool(const HttpHead&)>&,
                     const std::function<bool(const void*, size_t)>&, const std::atomic<bool>&) {
    return {HttpResult::Unsupported, 0, "no HTTP client on this platform"};
}

#endif

} // namespace pv::platform
