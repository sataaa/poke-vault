#include "RetroArchCommands.hpp"

#include <charconv>
#include <cstdio>
#include <fstream>
#include <iterator>

#include "../app/LoopbackPort.hpp"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "ws2_32.lib")
#endif

namespace pv::platform {

namespace retroarch {

namespace {

std::string_view word(std::string_view& text) {
    constexpr auto spaces = " \r\n\t";
    const size_t start = text.find_first_not_of(spaces);
    if (start == text.npos) return {};
    text.remove_prefix(start);
    const auto token = text.substr(0, text.find_first_of(spaces));
    text.remove_prefix(token.size());
    return token;
}

bool hex(std::string_view token, uint32_t* value) {
    if (token.empty()) return false;
    const char* end = token.data() + token.size();
    const auto r = std::from_chars(token.data(), end, *value, 16);
    return r.ec == std::errc{} && r.ptr == end;
}

} // namespace

std::string read_request(uint32_t address, uint32_t length) {
    // Keep the reply inside a single UDP datagram, including the address and separators.
    if (!length || length > 16384 || length - 1 > UINT32_MAX - address) return {};
    char buffer[64];
    std::snprintf(buffer, sizeof buffer, "READ_CORE_MEMORY %x %u", address, length);
    return buffer;
}

bool memory_reply(std::string_view text, uint32_t address, uint32_t length, std::vector<uint8_t>* out) {
    if (!out) return false;
    out->clear();
    uint32_t received = 0;
    if (!length || word(text) != "READ_CORE_MEMORY" || !hex(word(text), &received) || received != address)
        return false;
    std::vector<uint8_t> bytes;
    while (bytes.size() < length) {
        const auto token = word(text);
        uint32_t value = 0;
        if (token.size() != 2 || !hex(token, &value)) return false;
        bytes.push_back(static_cast<uint8_t>(value));
    }
    if (!word(text).empty()) return false;
    out->swap(bytes);
    return true;
}

bool status_reply(std::string_view text) {
    if (word(text) != "GET_STATUS") return false;
    const auto state = word(text);
    return state == "PLAYING" || state == "PAUSED";
}

bool tools_may_attach(std::string_view cfg, uint16_t command_port) {
    if (cfg.empty() || !command_port) return false;
    bool on = false, same_port = false;
    const std::string port_value = "\"" + std::to_string(command_port) + "\"";
    size_t start = 0;
    while (start < cfg.size()) {
        size_t end = cfg.find('\n', start);
        if (end == std::string_view::npos) end = cfg.size();
        std::string_view line = cfg.substr(start, end - start);
        start = end + 1;
        while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) line.remove_prefix(1);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.remove_suffix(1);
        auto value_of = [&](std::string_view key, std::string_view* value) {
            if (line.rfind(key, 0) != 0) return false;
            std::string_view rest = line.substr(key.size());
            while (!rest.empty() && (rest.front() == ' ' || rest.front() == '\t')) rest.remove_prefix(1);
            if (rest.empty() || rest.front() != '=') return false;
            rest.remove_prefix(1);
            while (!rest.empty() && (rest.front() == ' ' || rest.front() == '\t')) rest.remove_prefix(1);
            *value = rest;
            return true;
        };
        std::string_view v;
        if (value_of("cheevos_enable", &v)) on = v.find("true") != std::string_view::npos;
        if (value_of("network_cmd_port", &v)) same_port = v == port_value;
    }
    return !on && same_port;
}

} // namespace retroarch

#ifdef _WIN32
namespace {

sockaddr_in local_address(uint16_t port) {
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(port);
    return addr;
}

struct UdpSocket {
    SOCKET fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    UdpSocket() = default;
    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;
    ~UdpSocket() {
        if (fd != INVALID_SOCKET) closesocket(fd);
    }

    bool connect_to(uint16_t port) const {
        const auto addr = local_address(port);
        return fd != INVALID_SOCKET && connect(fd, (const sockaddr*)&addr, sizeof addr) == 0;
    }

    bool send_text(std::string_view text) const {
        return send(fd, text.data(), (int)text.size(), 0) == (int)text.size();
    }
};

uint16_t free_udp_port() {
    UdpSocket probe;
    auto addr = local_address(0);
    int size = sizeof addr;
    if (bind(probe.fd, (const sockaddr*)&addr, size) || getsockname(probe.fd, (sockaddr*)&addr, &size)) return 0;
    return ntohs(addr.sin_port);
}

// Use a fresh connected UDP socket for each request. Winsock filters unrelated
// senders, and a delayed reply cannot satisfy the next request after a timeout.
std::string query(uint16_t port, std::string_view request, int timeout_ms) {
    if (!port || request.empty() || timeout_ms <= 0) return {};
    UdpSocket socket;
    const DWORD timeout = (DWORD)timeout_ms;
    if (!socket.connect_to(port) ||
        setsockopt(socket.fd, SOL_SOCKET, SO_RCVTIMEO, (const char*)&timeout, sizeof timeout) ||
        !socket.send_text(request)) return {};
    char reply[65536];
    const int n = recv(socket.fd, reply, sizeof reply, 0);
    return n > 0 ? std::string(reply, n) : std::string();
}

} // namespace

uint16_t free_tcp_port() {
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data)) return 0;
    uint16_t port = 0;
    // Asked of loopback only (this program never binds another address). The port is given back
    // before RetroArch binds it, so another program may take it in between: RetroArch then logs
    // that it cannot listen, and the app ends the link with a message (it never retries in secret).
    const SOCKET fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd != INVALID_SOCKET) {
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        int size = sizeof addr;
        if (!bind(fd, (const sockaddr*)&addr, size) && !getsockname(fd, (sockaddr*)&addr, &size)) port = ntohs(addr.sin_port);
        closesocket(fd);
    }
    WSACleanup();
    return port;
}

struct RetroArchCommands::Impl {
    app::LoopbackPort command, pad;
    std::unique_ptr<UdpSocket> sender;
    bool started = false;
    bool achievements = false;
    ~Impl() {
        sender.reset();
        if (started) WSACleanup();
    }
};

RetroArchCommands::RetroArchCommands() = default;
RetroArchCommands::~RetroArchCommands() = default;

bool RetroArchCommands::open(bool test_mode, bool achievements) {
    if (m_impl) return false;
    auto p = std::make_unique<Impl>();
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data)) return false;
    p->started = true;
    p->achievements = achievements;
    if (!p->command.claim(free_udp_port)) return false;
    if (test_mode && !achievements) {
        if (!p->pad.claim(free_udp_port)) return false;
        p->sender = std::make_unique<UdpSocket>();
        if (!p->sender->connect_to(p->pad.get())) return false;
    }
    m_impl = std::move(p);
    return true;
}

bool RetroArchCommands::attach(uint16_t command_port, uint16_t pad_port, const std::filesystem::path& session_config) {
    std::string cfg;
    {
        std::ifstream in(session_config, std::ios::binary);
        if (in) cfg.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    if (m_impl || !command_port || !retroarch::tools_may_attach(cfg, command_port)) return false;
    auto p = std::make_unique<Impl>();
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data)) return false;
    p->started = true;
    if (!p->command.claim([&] { return command_port; })) return false;
    if (pad_port) {
        if (!p->pad.claim([&] { return pad_port; })) return false;
        p->sender = std::make_unique<UdpSocket>();
        if (!p->sender->connect_to(p->pad.get())) return false;
    }
    m_impl = std::move(p);
    return true;
}

uint16_t RetroArchCommands::port() const { return m_impl ? m_impl->command.get() : 0; }
uint16_t RetroArchCommands::pad_port() const { return m_impl ? m_impl->pad.get() : 0; }

bool RetroArchCommands::owned_by(uint32_t process_id) const {
    if (!port() || !process_id) return false;
    bool command = false, pad = !pad_port();
    const auto inspect = [&](const auto* table) {
        for (DWORD i = 0; i < table->dwNumEntries; ++i) {
            const auto& row = table->table[i];
            const auto number = ntohs((u_short)row.dwLocalPort);
            if (number != port() && (!pad_port() || number != pad_port())) continue;
            if (row.dwOwningPid != process_id) return false;
            if (number == port()) command = true;
            if (number == pad_port()) pad = true;
        }
        return true;
    };
    for (ULONG family : {AF_INET, AF_INET6}) {
        // The table can grow between calls. Never trust a partial view of the two families.
        std::vector<uint8_t> buffer(4096);
        for (int attempt = 0;; ++attempt) {
            DWORD size = (DWORD)buffer.size();
            const DWORD rc = GetExtendedUdpTable(buffer.data(), &size, FALSE, family, UDP_TABLE_OWNER_PID, 0);
            if (rc == NO_ERROR) break;
            if (rc != ERROR_INSUFFICIENT_BUFFER || attempt >= 2) return false;
            buffer.resize(size + 4096);
        }
        if (family == AF_INET) {
            if (!inspect((const MIB_UDPTABLE_OWNER_PID*)buffer.data())) return false;
        } else if (!inspect((const MIB_UDP6TABLE_OWNER_PID*)buffer.data())) return false;
    }
    return command && pad;
}

bool RetroArchCommands::status(int timeout_ms) const {
    return retroarch::status_reply(query(port(), "GET_STATUS", timeout_ms));
}

bool RetroArchCommands::request_save_and_status() const {
    // A save reply is distinct from the status barrier. Neither proves that
    // the file is durable, so the host still waits for clean process exit.
    UdpSocket socket;
    const DWORD timeout = 250;
    if (!port() || !socket.connect_to(port()) ||
        setsockopt(socket.fd, SOL_SOCKET, SO_RCVTIMEO, (const char*)&timeout, sizeof timeout) ||
        !socket.send_text("SAVE_FILES") || !socket.send_text("GET_STATUS")) return false;
    char reply[4096];
    for (int i = 0; i < 2; ++i) {
        const int n = recv(socket.fd, reply, sizeof reply, 0);
        if (n <= 0) break;
        if (retroarch::status_reply(std::string_view(reply, n))) return true;
    }
    return false;
}

bool RetroArchCommands::read(uint32_t address, uint32_t length, std::vector<uint8_t>* out, int timeout_ms) const {
    return retroarch::memory_reply(query(port(), retroarch::read_request(address, length), timeout_ms), address, length, out);
}

bool RetroArchCommands::button(int id, bool down) const {
    if (!m_impl || m_impl->achievements) return false;
    if (!pad_port() || id < 0 || id > 15) return false;
    // Network gamepad packet on Windows: player, device, index, RetroPad id, state, padding.
    struct Packet { int32_t player, device, index, id; uint16_t state, padding; };
    static_assert(sizeof(Packet) == 20);
    const Packet packet{0, 1, 0, id, (uint16_t)down, 0};
    return send(m_impl->sender->fd, (const char*)&packet, sizeof packet, 0) == sizeof packet;
}

bool RetroArchCommands::write(uint32_t address, const std::vector<uint8_t>& bytes) const {
    if (!m_impl || m_impl->achievements) return false;
    if (!pad_port() || bytes.empty() || bytes.size() > 256 || bytes.size() - 1 > UINT32_MAX - address) return false;
    char buffer[64];
    std::snprintf(buffer, sizeof buffer, "WRITE_CORE_MEMORY %x", address);
    std::string request = buffer;
    for (uint8_t b : bytes) {
        std::snprintf(buffer, sizeof buffer, " %02x", (unsigned)b);
        request += buffer;
    }
    UdpSocket socket;
    return socket.connect_to(port()) && socket.send_text(request);
}

bool RetroArchCommands::screenshot() const {
    if (!m_impl || m_impl->achievements) return false;
    if (!pad_port()) return false;
    UdpSocket socket;
    return socket.connect_to(port()) && socket.send_text("SCREENSHOT");
}

bool RetroArchCommands::fast_forward() const {
    if (!m_impl || m_impl->achievements) return false;
    if (!pad_port()) return false;
    UdpSocket socket;
    return socket.connect_to(port()) && socket.send_text("FAST_FORWARD");
}

#endif // _WIN32

} // namespace pv::platform
