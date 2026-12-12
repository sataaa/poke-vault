// The link cable as a loopback relay: two Gambatte "Network Client" games connect to it on
// 127.0.0.1 and it passes their bytes on, unchanged and in order.
//
// Gambatte's link is lock-step: a game that sends a byte as the clock master waits (inside its
// emulation) for the other game's answer. When the other game stays silent for 250 ms, the
// relay answers 0xFF (an empty port) for it and drops that game's late answer, so neither
// window freezes.
//
// Frames are 2 bytes: [data, flag]. Flag 0x80 is an answer; anything else is a request from
// the clock master.
#pragma once

#include <winsock2.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>

struct CableRelay {
    int port = 0;
    double timeout_ms = 250;
    std::atomic<bool> stop{false}, listening{false};
    std::atomic<int> connected{0}, accepted{0}; // connected now; connections ever accepted
    std::atomic<uint64_t> bytes[2]{}, stand_ins{0}, dropped_late{0};
    std::function<void(const std::string&)> log = [](const std::string&) {};
    std::function<double()> now;

    // Binds 127.0.0.1 on the first free port of [first, last] (sets `port`). Gambatte offers only
    // the ports 56400 to 56420 for its link. False when none is free.
    bool open(int first = 56400, int last = 56420) {
        sockaddr_in a{};
        for (port = first; port <= last; port++) {
            m_listen = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            a = {};
            a.sin_family = AF_INET;
            a.sin_port = htons((u_short)port);
            a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // this computer only
            BOOL excl = TRUE;
            setsockopt(m_listen, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (char*)&excl, sizeof excl);
            if (bind(m_listen, (sockaddr*)&a, sizeof a) == 0 && listen(m_listen, 4) == 0) break;
            closesocket(m_listen);
            m_listen = INVALID_SOCKET;
        }
        if (m_listen == INVALID_SOCKET) return false;
        u_long nb = 1;
        ioctlsocket(m_listen, FIONBIO, &nb);
        listening = true;
        log("relay: listening on 127.0.0.1:" + std::to_string(port));
        return true;
    }

    void run() {
        SOCKET peer[2] = {INVALID_SOCKET, INVALID_SOCKET};
        std::string part[2];
        double pending[2] = {0, 0}; // side i waits for an answer since this time
        int discard[2] = {0, 0};    // late answers of side i to throw away
        auto drop = [&](int i, const char* why) {
            closesocket(peer[i]);
            peer[i] = INVALID_SOCKET;
            part[i].clear();
            pending[i] = 0;
            discard[i] = 0;
            pending[1 - i] = 0;
            connected--;
            log("relay: side " + std::to_string(i) + " " + why);
        };
        auto send2 = [&](int i, uint8_t d, uint8_t f) {
            char b[2] = {(char)d, (char)f};
            if (peer[i] != INVALID_SOCKET) send(peer[i], b, 2, 0);
        };
        while (!stop) {
            for (int i = 0; i < 2; i++)
                if (peer[i] == INVALID_SOCKET) {
                    SOCKET s = accept(m_listen, NULL, NULL);
                    if (s != INVALID_SOCKET) {
                        BOOL one = TRUE;
                        setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char*)&one, sizeof one);
                        peer[i] = s;
                        connected++;
                        accepted++;
                        log("relay: side " + std::to_string(i) + " connected");
                    }
                }
            const double t = now();
            for (int i = 0; i < 2; i++)
                if (pending[i] && t - pending[i] > timeout_ms) {
                    send2(i, 0xFF, 0x80); // the other game did not answer in time: answer for it
                    pending[i] = 0;
                    discard[1 - i]++;
                    stand_ins++;
                }
            fd_set rs;
            FD_ZERO(&rs);
            int n = 0;
            for (SOCKET p : peer)
                if (p != INVALID_SOCKET) {
                    FD_SET(p, &rs);
                    n++;
                }
            if (!n) {
                Sleep(2);
                continue;
            }
            timeval tv{0, 1000};
            if (select(0, &rs, NULL, NULL, &tv) <= 0) continue;
            for (int i = 0; i < 2; i++) {
                if (peer[i] == INVALID_SOCKET || !FD_ISSET(peer[i], &rs)) continue;
                char buf[4096];
                const int r = recv(peer[i], buf, sizeof buf, 0);
                if (r <= 0) {
                    drop(i, "left");
                    continue;
                }
                bytes[i] += r;
                part[i].append(buf, r);
                const int j = 1 - i;
                size_t k = 0;
                for (; k + 1 < part[i].size(); k += 2) {
                    const uint8_t d = (uint8_t)part[i][k], f = (uint8_t)part[i][k + 1];
                    if (f == 0x80) { // an answer from i to j's request
                        if (discard[i] > 0) {
                            discard[i]--;
                            dropped_late++;
                            continue;
                        }
                        if (pending[j]) {
                            send2(j, d, f);
                            pending[j] = 0;
                        }
                        continue;
                    }
                    // a request from i
                    if (peer[j] == INVALID_SOCKET) {
                        send2(i, 0xFF, 0x80); // nobody plugged in
                        continue;
                    }
                    if (discard[i] > 0) discard[i]--; // i took j's stale request as its answer
                    send2(j, d, f);
                    if (pending[j]) pending[j] = 0; // crossed requests: each reads the other's as its answer
                    else pending[i] = t ? t : 1;
                }
                part[i].erase(0, k);
            }
        }
        for (SOCKET p : peer)
            if (p != INVALID_SOCKET) closesocket(p);
        closesocket(m_listen);
    }

private:
    SOCKET m_listen = INVALID_SOCKET;
};
