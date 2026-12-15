// A pretend sign-in service for the checks: one HTTP/1.1 listener bound to 127.0.0.1 only (no
// other address, so Windows asks nothing), on a port the system picks, answering each request
// with what the test's handler returns. It never reaches the real service. Windows only.
#pragma once

#ifdef _WIN32

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#pragma comment(lib, "ws2_32.lib")

namespace fake_account {

struct Request {
    std::string method, path, user_agent, content_type, body;
};

struct Answer {
    int status = 200;
    std::string body;
    std::string content_type = "application/json";
    std::string location; // a Location header, for a redirect
};

class Server {
public:
    using Handler = std::function<Answer(const Request&)>;

    explicit Server(Handler handler) : m_handler(std::move(handler)) {}
    ~Server() { stop(); }
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    // Listens on 127.0.0.1; returns the port, 0 when it could not.
    uint16_t start() {
        WSADATA data{};
        if (WSAStartup(MAKEWORD(2, 2), &data)) return 0;
        m_wsa = true;
        m_listen = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (m_listen == INVALID_SOCKET) return 0;
        BOOL one = TRUE;
        setsockopt(m_listen, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char*)&one, sizeof one);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        a.sin_port = 0;
        int size = sizeof a;
        if (bind(m_listen, (const sockaddr*)&a, sizeof a) || listen(m_listen, 4) || getsockname(m_listen, (sockaddr*)&a, &size)) return 0;
        m_port = ntohs(a.sin_port);
        m_thread = std::thread([this] { serve(); });
        return m_port;
    }

    void stop() {
        m_stop = true;
        if (m_listen != INVALID_SOCKET) {
            closesocket(m_listen);
            // m_listen stays as it was for the thread's last accept(), which now fails at once.
        }
        if (m_thread.joinable()) m_thread.join();
        m_listen = INVALID_SOCKET;
        if (m_wsa) WSACleanup();
        m_wsa = false;
    }

    uint16_t port() const { return m_port; }
    std::string url() const { return "http://127.0.0.1:" + std::to_string(m_port) + "/dorequest.php"; }
    // What arrived, in order.
    std::vector<Request> requests() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_requests;
    }

private:
    static std::string header(const std::string& head, const char* name) {
        const std::string want = std::string("\r\n") + name + ":";
        std::string lower = head;
        for (char& c : lower) c = (char)tolower((unsigned char)c);
        std::string lw = want;
        for (char& c : lw) c = (char)tolower((unsigned char)c);
        const size_t at = lower.find(lw);
        if (at == std::string::npos) return {};
        size_t v = at + lw.size();
        while (v < head.size() && head[v] == ' ') v++;
        const size_t end = head.find("\r\n", v);
        return head.substr(v, end == std::string::npos ? std::string::npos : end - v);
    }

    void serve() {
        // accept() waits; stop() closes the listener, which ends the wait.
        while (!m_stop) {
            SOCKET c = accept(m_listen, nullptr, nullptr);
            if (c == INVALID_SOCKET) {
                if (m_stop) break;
                Sleep(10);
                continue;
            }
            DWORD timeout = 3000;
            setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (const char*)&timeout, sizeof timeout);
            std::string in;
            char buf[4096];
            size_t head_end = std::string::npos, need = 0;
            for (;;) {
                const int n = recv(c, buf, sizeof buf, 0);
                if (n <= 0) break;
                in.append(buf, n);
                if (head_end == std::string::npos && (head_end = in.find("\r\n\r\n")) != std::string::npos)
                    need = head_end + 4 + (size_t)atoi(header(in.substr(0, head_end + 2), "Content-Length").c_str());
                if (head_end != std::string::npos && in.size() >= need) break;
            }
            Request r;
            if (head_end != std::string::npos) {
                const std::string head = in.substr(0, head_end + 2);
                const size_t sp1 = head.find(' '), sp2 = head.find(' ', sp1 + 1);
                r.method = head.substr(0, sp1);
                r.path = head.substr(sp1 + 1, sp2 - sp1 - 1);
                r.user_agent = header(head, "User-Agent");
                r.content_type = header(head, "Content-Type");
                r.body = in.substr(head_end + 4);
            }
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                m_requests.push_back(r);
            }
            const Answer a = m_handler(r);
            const std::string out = "HTTP/1.1 " + std::to_string(a.status) + " X\r\nContent-Type: " + a.content_type +
                                    (a.location.empty() ? std::string() : "\r\nLocation: " + a.location) + "\r\nContent-Length: " + std::to_string(a.body.size()) + "\r\nConnection: close\r\n\r\n" + a.body;
            send(c, out.data(), (int)out.size(), 0);
            shutdown(c, SD_SEND);
            closesocket(c);
        }
    }

    Handler m_handler;
    std::atomic<bool> m_stop{false};
    SOCKET m_listen = INVALID_SOCKET;
    bool m_wsa = false;
    uint16_t m_port = 0;
    std::thread m_thread;
    mutable std::mutex m_mutex;
    std::vector<Request> m_requests;
};

} // namespace fake_account

#endif // _WIN32
