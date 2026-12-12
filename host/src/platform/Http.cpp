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

#else

HttpOutcome http_get(const std::string&, uint64_t, const std::function<bool(const HttpHead&)>&,
                     const std::function<bool(const void*, size_t)>&, const std::atomic<bool>&) {
    return {HttpResult::Unsupported, 0, "no HTTP client on this platform"};
}

#endif

} // namespace pv::platform
