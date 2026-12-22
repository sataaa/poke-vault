#include "DsGiftHost.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

#include <windows.h>

#include <bcrypt.h>

#include <algorithm>
#include <list>
#include <optional>

#include "../app/Json.hpp"
#include "Fs.hpp"
#include "Log.hpp"

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "bcrypt.lib")

namespace pv::platform {

namespace wfc = pv::app::wfc;
using wfc::Bytes;

namespace {

constexpr ULONG kKeyBits = 1024; // what a DS takes

bool ok(NTSTATUS s) { return s >= 0; }

struct Rsa {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_KEY_HANDLE key = nullptr;
    Rsa() { BCryptOpenAlgorithmProvider(&alg, BCRYPT_RSA_ALGORITHM, nullptr, 0); }
    ~Rsa() {
        if (key) BCryptDestroyKey(key);
        if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    }
    Rsa(const Rsa&) = delete;
    Rsa& operator=(const Rsa&) = delete;
    bool load(const Bytes& blob) {
        return alg && ok(BCryptImportKeyPair(alg, nullptr, BCRYPT_RSAPRIVATE_BLOB, &key, (PUCHAR)blob.data(), (ULONG)blob.size(), 0));
    }
};

// The player's key as CNG takes it.
Bytes key_blob(const wfc::RsaKey& k) {
    BCRYPT_RSAKEY_BLOB h{};
    h.Magic = BCRYPT_RSAPRIVATE_MAGIC;
    h.BitLength = (ULONG)(k.n.size() * 8);
    h.cbPublicExp = (ULONG)k.e.size();
    h.cbModulus = (ULONG)k.n.size();
    h.cbPrime1 = (ULONG)k.p.size();
    h.cbPrime2 = (ULONG)k.q.size();
    Bytes b((const uint8_t*)&h, (const uint8_t*)&h + sizeof h);
    for (const Bytes* part : {&k.e, &k.n, &k.p, &k.q}) b.insert(b.end(), part->begin(), part->end());
    return b;
}

void wipe(Bytes& b) {
    if (!b.empty()) SecureZeroMemory(b.data(), b.size());
    b.clear();
}

std::string hex(const Bytes& b) {
    static constexpr char d[] = "0123456789abcdef";
    std::string s;
    for (const uint8_t c : b) s += d[c >> 4], s += d[c & 15];
    return s;
}
Bytes unhex(const std::string& s) {
    auto v = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
    if (s.size() % 2 || s.size() > 32768) return {};
    Bytes b;
    for (size_t i = 0; i < s.size(); i += 2) {
        if (v(s[i]) < 0 || v(s[i + 1]) < 0) return {};
        b.push_back((uint8_t)(v(s[i]) * 16 + v(s[i + 1])));
    }
    return b;
}

void random_bytes(uint8_t* p, size_t n) { BCryptGenRandom(nullptr, p, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG); }

} // namespace

DsKeysProblem make_ds_keys(const Bytes& certificate, const Bytes& private_key, DsGiftKeys* out, std::string* err) {
    wfc::Certificate top;
    if (!wfc::parse_certificate(certificate, &top)) return DsKeysProblem::NoCertificate;
    if (top.common_name != kDsCertificateName) return DsKeysProblem::WrongCertificate;
    wfc::RsaKey k;
    if (!wfc::parse_private_key(private_key, &k)) return wfc::key_is_encrypted(private_key) ? DsKeysProblem::KeyLocked : DsKeysProblem::NoKey;
    Rsa own, dump;
    Bytes blob = key_blob(k);
    const bool fits = k.n == top.n && dump.load(blob);
    wipe(blob);
    for (Bytes* part : {&k.d, &k.p, &k.q}) wipe(*part);
    if (!fits) return DsKeysProblem::KeyDoesNotFit;

    auto failed = [&](const char* what) {
        if (err) *err = what;
        return DsKeysProblem::Failed;
    };
    if (!own.alg || !ok(BCryptGenerateKeyPair(own.alg, &own.key, kKeyBits, 0)) || !ok(BCryptFinalizeKeyPair(own.key, 0))) return failed("no key could be made");
    ULONG n = 0;
    DsGiftKeys made;
    if (!ok(BCryptExportKey(own.key, nullptr, BCRYPT_RSAPRIVATE_BLOB, nullptr, 0, &n, 0))) return failed("the key could not be read");
    made.key.resize(n);
    if (!ok(BCryptExportKey(own.key, nullptr, BCRYPT_RSAPRIVATE_BLOB, made.key.data(), n, &n, 0))) return failed("the key could not be read");
    BCRYPT_RSAKEY_BLOB h;
    std::memcpy(&h, made.key.data(), sizeof h);
    const uint8_t* e = made.key.data() + sizeof h;
    const Bytes own_e(e, e + h.cbPublicExp), own_n(e + h.cbPublicExp, e + h.cbPublicExp + h.cbModulus);
    Bytes serial(8);
    random_bytes(serial.data(), serial.size());
    serial[0] = (uint8_t)((serial[0] & 0x7F) | 0x40);
    const Bytes leaf = wfc::make_certificate(own_n, own_e, top, serial, [&](const std::array<uint8_t, 20>& digest) {
        BCRYPT_PKCS1_PADDING_INFO pad{BCRYPT_SHA1_ALGORITHM};
        Bytes sig(top.n.size());
        ULONG got = 0;
        if (!ok(BCryptSignHash(dump.key, &pad, (PUCHAR)digest.data(), (ULONG)digest.size(), sig.data(), (ULONG)sig.size(), &got, BCRYPT_PAD_PKCS1))) return Bytes{};
        sig.resize(got);
        return sig;
    });
    if (leaf.empty()) return failed("the certificate could not be signed");
    made.chain = {leaf, top.der};
    *out = std::move(made);
    return DsKeysProblem::None;
}

DsGiftKeys load_ds_keys(const std::filesystem::path& file) {
    DsGiftKeys k;
    const app::Json j = app::Json::parse(read_text(file), nullptr);
    k.key = unhex(j["key"].as_string(""));
    for (const char* name : {"certificate", "signedBy"})
        if (Bytes b = unhex(j[name].as_string("")); !b.empty()) k.chain.push_back(std::move(b));
    Rsa rsa;
    if (!k.ok() || !rsa.load(k.key)) return {};
    return k;
}

bool store_ds_keys(const std::filesystem::path& file, const DsGiftKeys& keys, std::string* err) {
    if (!keys.ok()) return false;
    const std::string s = "{\n  \"key\": \"" + hex(keys.key) + "\",\n  \"certificate\": \"" + hex(keys.chain[0]) + "\",\n  \"signedBy\": \"" + hex(keys.chain[1]) + "\"\n}\n";
    return write_file_atomic(file, s.data(), s.size(), err);
}

// ---------------------------------------------------------------------------

namespace {

constexpr size_t kMostConnections = 24;
constexpr ULONGLONG kQuietMs = 30000, kFriendQuietMs = 240000;

struct Connection {
    SOCKET s = INVALID_SOCKET;
    int port = 0;
    ULONGLONG last = 0;
    bool closing = false; // once everything is sent
    std::string in;       // the request so far
    Bytes out;
    std::optional<wfc::Ssl3> tls;
    wfc::Profile profile;
};

std::string clock_text() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    char b[32];
    std::snprintf(b, sizeof b, "%04d%02d%02d%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return b;
}

} // namespace

struct DsGiftHost::Impl {
    bool wsa = false;
    Rsa rsa;
    SOCKET names = INVALID_SOCKET, status = INVALID_SOCKET;            // UDP
    std::vector<std::pair<int, SOCKET>> listeners;                     // TCP
    std::list<Connection> open;
    ~Impl() {
        for (Connection& c : open) closesocket(c.s);
        for (auto& [port, s] : listeners) closesocket(s);
        for (const SOCKET s : {names, status})
            if (s != INVALID_SOCKET) closesocket(s);
        if (wsa) WSACleanup();
    }
};

DsGiftHost::DsGiftHost(DsGiftKeys keys, wfc::Offer offer) : m_keys(std::move(keys)), m_offer(std::move(offer)) {}

DsGiftHost::~DsGiftHost() { stop(); }

void DsGiftHost::stop() {
    m_stop = true;
    if (m_thread.joinable()) m_thread.join();
    m_impl.reset();
}

bool DsGiftHost::start(std::string* err) {
    auto fail = [&](const std::string& why) {
        if (err) *err = why;
        m_impl.reset();
        return false;
    };
    m_impl = std::make_unique<Impl>();
    WSADATA w;
    if (WSAStartup(MAKEWORD(2, 2), &w) != 0) return fail("no network");
    m_impl->wsa = true;
    if (!m_impl->rsa.load(m_keys.key)) return fail("the service's key cannot be used");
    auto bound = [&](int type, int port, SOCKET* out) {
        const SOCKET s = socket(AF_INET, type, 0);
        if (s == INVALID_SOCKET) return false;
        // Never shared with another program, and never reached from outside this PC.
        const BOOL alone = TRUE;
        setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char*)&alone, sizeof alone);
        u_long on = 1;
        ioctlsocket(s, FIONBIO, &on);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons((u_short)port);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (bind(s, (const sockaddr*)&a, sizeof a) != 0 || (type == SOCK_STREAM && listen(s, 8) != 0)) {
            closesocket(s);
            return false;
        }
        *out = s;
        return true;
    };
    if (!bound(SOCK_DGRAM, 53, &m_impl->names)) return fail("port 53 is taken by another program");
    if (!bound(SOCK_DGRAM, 27900, &m_impl->status)) return fail("port 27900 is taken by another program");
    for (const int port : {80, 443, 29900}) {
        SOCKET s = INVALID_SOCKET;
        if (!bound(SOCK_STREAM, port, &s)) return fail("port " + std::to_string(port) + " is taken by another program");
        m_impl->listeners.push_back({port, s});
    }
    m_running = true;
    m_thread = std::thread([this] {
        run();
        m_running = false;
    });
    return true;
}

void DsGiftHost::reach(Stage s) {
    if (s <= m_stage.load()) return;
    m_stage = s;
    PV_LOG("gift service: %s", s == Stage::Given ? "the game has the gift" : s == Stage::SignedIn ? "the game has signed in" : "the game has connected");
}

void DsGiftHost::run() {
    Impl& d = *m_impl;
    std::string buf(8192, '\0');
    auto keys = [&] {
        wfc::Ssl3::Keys k;
        k.chain = m_keys.chain;
        k.random = random_bytes;
        k.decrypt = [&d](const Bytes& secret, Bytes* plain) {
            plain->assign(512, 0);
            ULONG n = 0;
            const bool good = ok(BCryptDecrypt(d.rsa.key, (PUCHAR)secret.data(), (ULONG)secret.size(), nullptr, nullptr, 0, plain->data(),
                                               (ULONG)plain->size(), &n, BCRYPT_PAD_PKCS1));
            plain->resize(good ? n : 0);
            return good;
        };
        return k;
    };
    auto datagrams = [&](SOCKET s, Bytes (*reply)(const uint8_t*, size_t)) {
        for (int i = 0; i < 16; i++) {
            sockaddr_in from{};
            int len = sizeof from;
            const int n = recvfrom(s, buf.data(), (int)buf.size(), 0, (sockaddr*)&from, &len);
            if (n < 0) return;
            const Bytes a = reply((const uint8_t*)buf.data(), (size_t)n);
            m_bytes += (uint64_t)n + a.size();
            if (a.empty()) continue;
            sendto(s, (const char*)a.data(), (int)a.size(), 0, (const sockaddr*)&from, len);
            if (s == d.names) reach(Stage::Connected);
        }
    };
    auto web = [&](Connection& c) {
        wfc::Request r;
        const int got = wfc::take_request(c.in, &r);
        if (got == 0) return;
        if (got < 0) {
            c.closing = true;
            return;
        }
        Bytes token(30);
        random_bytes(token.data(), token.size());
        const std::string a = wfc::answer(r, m_offer, clock_text(), hex(token));
        PV_LOG("gift service: %s%s on port %d", r.path.substr(0, 40).c_str(), r.fields.count("action") ? (" " + r.fields["action"].substr(0, 16)).c_str() : "", c.port);
        if (c.tls) {
            c.tls->send(a);
            c.tls->close();
        } else {
            c.out.insert(c.out.end(), a.begin(), a.end());
        }
        c.closing = true;
        if (r.path == "/ac") reach(Stage::SignedIn);
        if (wfc::fetches_gift(r, m_offer)) reach(Stage::Given);
    };
    while (!m_stop) {
        fd_set in, out;
        FD_ZERO(&in);
        FD_ZERO(&out);
        FD_SET(d.names, &in);
        FD_SET(d.status, &in);
        for (const auto& [port, s] : d.listeners) FD_SET(s, &in);
        for (const Connection& c : d.open) {
            if (!c.closing) FD_SET(c.s, &in);
            if (!c.out.empty()) FD_SET(c.s, &out);
        }
        timeval wait{0, 100000};
        if (select(0, &in, &out, nullptr, &wait) == SOCKET_ERROR) {
            PV_LOG("gift service: ended (error %d)", WSAGetLastError());
            return;
        }
        if (FD_ISSET(d.names, &in)) datagrams(d.names, wfc::dns_reply);
        if (FD_ISSET(d.status, &in)) datagrams(d.status, wfc::status_reply);
        const ULONGLONG now = GetTickCount64();
        for (Connection& c : d.open) {
            bool gone = now - c.last > (c.port == 29900 ? kFriendQuietMs : kQuietMs);
            if (FD_ISSET(c.s, &in)) {
                const int n = recv(c.s, buf.data(), (int)buf.size(), 0);
                if (n > 0) {
                    c.last = now;
                    m_bytes += (uint64_t)n;
                    if (c.port == 29900) {
                        const std::string a = c.profile.feed(buf.substr(0, (size_t)n));
                        c.out.insert(c.out.end(), a.begin(), a.end());
                        c.closing = c.profile.ended();
                    } else if (c.tls) {
                        c.tls->feed((const uint8_t*)buf.data(), (size_t)n);
                        c.in += c.tls->take_plain();
                        if (c.tls->open()) web(c);
                        const Bytes a = c.tls->take_out();
                        c.out.insert(c.out.end(), a.begin(), a.end());
                        if (!c.tls->error().empty()) PV_LOG("gift service: a secure connection ended: %s", c.tls->error().c_str());
                        c.closing = c.closing || c.tls->ended();
                    } else {
                        c.in.append(buf.data(), (size_t)n);
                        web(c);
                    }
                } else if (n == 0 || WSAGetLastError() != WSAEWOULDBLOCK) {
                    gone = true;
                }
            }
            if (!c.out.empty() && !gone) {
                const int n = send(c.s, (const char*)c.out.data(), (int)c.out.size(), 0);
                if (n > 0) {
                    m_bytes += (uint64_t)n;
                    c.out.erase(c.out.begin(), c.out.begin() + n);
                } else if (WSAGetLastError() != WSAEWOULDBLOCK) {
                    gone = true;
                }
            }
            if (c.closing && c.out.empty() && !gone) {
                shutdown(c.s, SD_SEND); // everything said gets there first
                gone = true;
            }
            if (gone) {
                closesocket(c.s);
                c.s = INVALID_SOCKET;
            }
        }
        d.open.remove_if([](const Connection& c) { return c.s == INVALID_SOCKET; });
        for (const auto& [port, l] : d.listeners) {
            if (!FD_ISSET(l, &in)) continue;
            const SOCKET s = accept(l, nullptr, nullptr);
            if (s == INVALID_SOCKET) continue;
            if (d.open.size() >= kMostConnections) {
                closesocket(s);
                continue;
            }
            u_long on = 1;
            ioctlsocket(s, FIONBIO, &on);
            Connection& c = d.open.emplace_back();
            c.s = s;
            c.port = port;
            c.last = now;
            if (port == 443) c.tls.emplace(keys());
            if (port == 29900) {
                const std::string hi = c.profile.hello();
                c.out.assign(hi.begin(), hi.end());
            }
        }
    }
}

} // namespace pv::platform
