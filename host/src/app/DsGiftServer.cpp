#include "DsGiftServer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>

#include "../platform/Sha1.hpp"
#include "Gen45Save.hpp"

namespace pv::app::wfc {

namespace {

constexpr size_t kMostRequest = 64 * 1024, kMostRecord = 18 * 1024, kMostHandshake = 64 * 1024;

void put(Bytes& b, uint64_t v, int size) {
    for (int i = size - 1; i >= 0; i--) b.push_back((uint8_t)(v >> (8 * i)));
}
void add(Bytes& b, const Bytes& more) { b.insert(b.end(), more.begin(), more.end()); }
void add(Bytes& b, const void* p, size_t n) { b.insert(b.end(), (const uint8_t*)p, (const uint8_t*)p + n); }
uint32_t be(const uint8_t* p, int size) {
    uint32_t v = 0;
    for (int i = 0; i < size; i++) v = v << 8 | p[i];
    return v;
}
Bytes sha1(const Bytes& b) {
    platform::Sha1 h;
    h.update(b.data(), b.size());
    const auto d = h.finish();
    return Bytes(d.begin(), d.end());
}
Bytes md5(const Bytes& b) {
    const auto d = wfc::md5(b.data(), b.size());
    return Bytes(d.begin(), d.end());
}

constexpr char kBase64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

Bytes base64_decode(const std::string& s) {
    Bytes out;
    uint32_t v = 0;
    int bits = 0;
    for (const char c : s) {
        const char* at = c ? std::strchr(kBase64, c) : nullptr;
        if (!at) continue; // padding, line ends
        v = v << 6 | (uint32_t)(at - kBase64);
        if ((bits += 6) >= 8) out.push_back((uint8_t)(v >> (bits -= 8)));
    }
    return out;
}
// The service's own base64: its padding is '*'.
std::string base64_field(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i += 3) {
        const uint32_t n = (uint32_t)std::min<size_t>(3, s.size() - i);
        uint32_t v = 0;
        for (uint32_t k = 0; k < 3; k++) v = v << 8 | (k < n ? (uint8_t)s[i + k] : 0);
        for (uint32_t k = 0; k < 4; k++) out += k <= n ? kBase64[(v >> (18 - 6 * k)) & 63] : '*';
    }
    return out;
}

std::string url_decode(const std::string& s) {
    auto hex = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size() && hex(s[i + 1]) >= 0 && hex(s[i + 2]) >= 0) {
            out += (char)(hex(s[i + 1]) * 16 + hex(s[i + 2]));
            i += 2;
        } else out += s[i];
    }
    return out;
}

std::string lower(std::string s) {
    for (char& c : s) c = c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
    return s;
}

std::string field(const Request& r, const char* name) {
    const auto it = r.fields.find(name);
    return it == r.fields.end() ? std::string() : it->second;
}

} // namespace

std::array<uint8_t, 16> md5(const void* data, size_t size) {
    static const auto K = [] {
        std::array<uint32_t, 64> k{};
        for (int i = 0; i < 64; i++) k[(size_t)i] = (uint32_t)std::floor(std::fabs(std::sin((double)(i + 1))) * 4294967296.0);
        return k;
    }();
    static constexpr int R[4][4] = {{7, 12, 17, 22}, {5, 9, 14, 20}, {4, 11, 16, 23}, {6, 10, 15, 21}};
    Bytes m((const uint8_t*)data, (const uint8_t*)data + size);
    m.push_back(0x80);
    while (m.size() % 64 != 56) m.push_back(0);
    for (int i = 0; i < 8; i++) m.push_back((uint8_t)((uint64_t)size * 8 >> (8 * i)));
    uint32_t h[4] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476};
    for (size_t at = 0; at < m.size(); at += 64) {
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
        for (int i = 0; i < 64; i++) {
            uint32_t f;
            int g;
            if (i < 16) f = (b & c) | (~b & d), g = i;
            else if (i < 32) f = (d & b) | (~d & c), g = (5 * i + 1) % 16;
            else if (i < 48) f = b ^ c ^ d, g = (3 * i + 5) % 16;
            else f = c ^ (b | ~d), g = 7 * i % 16;
            const uint8_t* w = m.data() + at + 4 * g;
            f += a + K[(size_t)i] + ((uint32_t)w[0] | (uint32_t)w[1] << 8 | (uint32_t)w[2] << 16 | (uint32_t)w[3] << 24);
            a = d, d = c, c = b;
            const int r = R[i / 16][i % 4];
            b += f << r | f >> (32 - r);
        }
        h[0] += a, h[1] += b, h[2] += c, h[3] += d;
    }
    std::array<uint8_t, 16> out{};
    for (int i = 0; i < 16; i++) out[(size_t)i] = (uint8_t)(h[i / 4] >> (8 * (i % 4)));
    return out;
}

std::string md5_hex(const std::string& s) {
    std::string out;
    for (const uint8_t b : md5(s.data(), s.size())) {
        char t[3];
        std::snprintf(t, sizeof t, "%02x", b);
        out += t;
    }
    return out;
}

Rc4::Rc4(const Bytes& key) {
    for (int i = 0; i < 256; i++) m_s[(size_t)i] = (uint8_t)i;
    if (key.empty()) return;
    uint8_t j = 0;
    for (size_t i = 0; i < 256; i++) {
        j = (uint8_t)(j + m_s[i] + key[i % key.size()]);
        std::swap(m_s[i], m_s[j]);
    }
}

void Rc4::apply(uint8_t* data, size_t size) {
    for (size_t k = 0; k < size; k++) {
        m_i++;
        m_j = (uint8_t)(m_j + m_s[m_i]);
        std::swap(m_s[m_i], m_s[m_j]);
        data[k] ^= m_s[(uint8_t)(m_s[m_i] + m_s[m_j])];
    }
}

Bytes dns_reply(const uint8_t* q, size_t size) {
    if (size < 17 || size > 512 || (q[2] & 0x80) || be(q + 4, 2) != 1) return {};
    size_t at = 12;
    while (at < size && q[at]) {
        if (q[at] > 63) return {};
        at += q[at] + 1u;
    }
    if (at + 5 > size) return {};
    const size_t end = at + 5;
    Bytes out(q, q + 2);
    add(out, {0x81, 0x80, 0, 1, 0, 1, 0, 0, 0, 0});
    add(out, q + 12, end - 12);
    add(out, {0xC0, 0x0C, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4});
    add(out, kHostAddress.data(), 4);
    return out;
}

Bytes status_reply(const uint8_t* q, size_t size) {
    return size && q[0] == 0x09 ? Bytes{0xFE, 0xFD, 0x09, 0, 0, 0, 0} : Bytes{};
}

Bytes wifi_settings() {
    // Three long entries (512 bytes each), then three short ones (256 each); only the first short one is set.
    Bytes b(3 * 512 + 3 * 256, 0);
    for (size_t i = 0; i < 3; i++) {
        b[i * 512 + 0xE7] = 0xFF; // not set up
        uint8_t* ap = b.data() + 3 * 512 + i * 256;
        ap[0xE7] = i ? 0xFF : 0x00;
        ap[0xEF] = 0x01;
        if (i) continue;
        std::memcpy(ap + 0x40, "melonAP", 7);
        std::memcpy(ap + 0xC8, kHostAddress.data(), 4);
        std::memcpy(ap + 0xCC, kHostAddress.data(), 4);
    }
    return b;
}

// --- the secure connection ------------------------------------------------------------------

void Ssl3::fail(const std::string& why) {
    if (ended()) return;
    m_step = Step::Failed;
    m_error = why;
}

Bytes Ssl3::hash(const Bytes& b) const { return m_sha ? sha1(b) : md5(b); }

Bytes Ssl3::mac(const Bytes& secret, uint64_t seq, uint8_t type, const uint8_t* data, size_t size) const {
    const size_t pad = m_sha ? 40 : 48;
    Bytes in = secret;
    in.insert(in.end(), pad, 0x36);
    put(in, seq, 8);
    in.push_back(type);
    put(in, size, 2);
    add(in, data, size);
    Bytes outer = secret;
    outer.insert(outer.end(), pad, 0x5C);
    add(outer, hash(in));
    return hash(outer);
}

Bytes Ssl3::finished(const char* who) const {
    Bytes out;
    for (const bool sha : {false, true}) {
        const size_t pad = sha ? 40 : 48;
        Bytes in = m_said;
        add(in, who, 4);
        add(in, m_master);
        in.insert(in.end(), pad, 0x36);
        Bytes outer = m_master;
        outer.insert(outer.end(), pad, 0x5C);
        add(outer, sha ? sha1(in) : md5(in));
        add(out, sha ? sha1(outer) : md5(outer));
    }
    return out;
}

void Ssl3::out(uint8_t type, const uint8_t* data, size_t size) {
    constexpr size_t kPart = 8192;
    for (size_t at = 0; at < size; at += kPart) {
        const size_t n = std::min(kPart, size - at);
        Bytes part(data + at, data + at + n);
        if (m_locked_out) {
            add(part, mac(m_mac_out, m_seq_out++, type, data + at, n));
            m_rc_out.apply(part.data(), part.size());
        }
        add(m_out, {type, 3, 0});
        put(m_out, part.size(), 2);
        add(m_out, part);
    }
}

void Ssl3::say(uint8_t type, const Bytes& body) {
    Bytes m{type};
    put(m, body.size(), 3);
    add(m, body);
    add(m_said, m);
    out(22, m.data(), m.size());
}

void Ssl3::feed(const uint8_t* data, size_t size) {
    if (ended()) return;
    add(m_in, data, size);
    while (!ended() && m_in.size() >= 5) {
        const size_t n = be(m_in.data() + 3, 2);
        if (n > kMostRecord || m_in[1] != 3) return fail("not a secure connection of a DS");
        if (m_in.size() < 5 + n) return;
        const uint8_t type = m_in[0];
        Bytes body(m_in.begin() + 5, m_in.begin() + 5 + (ptrdiff_t)n);
        m_in.erase(m_in.begin(), m_in.begin() + 5 + (ptrdiff_t)n);
        record(type, std::move(body));
    }
}

void Ssl3::record(uint8_t type, Bytes body) {
    if (m_locked_in) {
        const size_t h = m_sha ? 20 : 16;
        if (body.size() < h) return fail("a short record");
        m_rc_in.apply(body.data(), body.size());
        const Bytes got(body.end() - (ptrdiff_t)h, body.end());
        body.resize(body.size() - h);
        if (got != mac(m_mac_in, m_seq_in++, type, body.data(), body.size())) return fail("a record with a wrong check");
    }
    if (type == 21) { // an alert: closing (0), or the game refuses
        if (body.size() == 2 && body[1] == 0) m_step = Step::Closed;
        else fail("the game refused the connection (alert " + std::to_string(body.size() == 2 ? body[1] : -1) + ")");
    } else if (type == 20) {
        if (m_step != Step::Cipher || body != Bytes{1}) return fail("an unexpected change of cipher");
        m_locked_in = true;
        m_step = Step::Finished;
    } else if (type == 22) {
        if (m_step == Step::Open || m_step == Step::Cipher) return fail("an unexpected handshake");
        add(m_messages, body);
        if (m_messages.size() > kMostHandshake) return fail("a handshake too long");
        while (!ended() && m_messages.size() >= 4) {
            const size_t n = 4 + be(m_messages.data() + 1, 3);
            if (m_messages.size() < n) return;
            const Bytes m(m_messages.begin(), m_messages.begin() + (ptrdiff_t)n);
            m_messages.erase(m_messages.begin(), m_messages.begin() + (ptrdiff_t)n);
            message(m);
        }
    } else if (type == 23) {
        if (!open()) return fail("data before the connection stood");
        m_plain.append(body.begin(), body.end());
    } else {
        fail("an unknown record");
    }
}

void Ssl3::message(const Bytes& m) {
    if (m_step == Step::Hello && m[0] == 1) return hello(m);
    if (m_step == Step::Key && m[0] == 16) return key_exchange(m);
    if (m_step == Step::Finished && m[0] == 20) {
        if (Bytes(m.begin() + 4, m.end()) != finished("CLNT")) return fail("the game's check of the handshake is wrong");
        add(m_said, m);
        const uint8_t one = 1;
        out(20, &one, 1);
        m_locked_out = true;
        say(20, finished("SRVR"));
        m_step = Step::Open;
        return;
    }
    fail("an unexpected handshake message");
}

void Ssl3::hello(const Bytes& m) {
    if (m.size() < 41) return fail("a short hello");
    m_client_random.assign(m.begin() + 6, m.begin() + 38);
    size_t at = 39 + (size_t)m[38];
    if (at + 2 > m.size()) return fail("a short hello");
    const size_t n = be(m.data() + at, 2);
    at += 2;
    if (at + n > m.size()) return fail("a short hello");
    bool sha = false, md = false;
    for (size_t i = 0; i + 1 < n; i += 2) {
        const uint32_t c = be(m.data() + at + i, 2);
        sha = sha || c == 5; // RSA, RC4, SHA-1
        md = md || c == 4;   // RSA, RC4, MD5
    }
    if (!sha && !md) return fail("no cipher in common");
    m_sha = sha;
    add(m_said, m);
    m_server_random.assign(32, 0);
    m_keys.random(m_server_random.data(), m_server_random.size());
    Bytes hi{3, 0};
    add(hi, m_server_random);
    add(hi, {0, 0, (uint8_t)(m_sha ? 5 : 4), 0});
    say(2, hi);
    Bytes list;
    for (const Bytes& c : m_keys.chain) {
        put(list, c.size(), 3);
        add(list, c);
    }
    Bytes certs;
    put(certs, list.size(), 3);
    add(certs, list);
    say(11, certs);
    say(14, {});
    m_step = Step::Key;
}

void Ssl3::key_exchange(const Bytes& m) {
    // SSL 3.0 sends the secret bare; some send its length first, as TLS does.
    Bytes secret(m.begin() + 4, m.end());
    if (secret.size() > 2 && be(secret.data(), 2) == secret.size() - 2) secret.erase(secret.begin(), secret.begin() + 2);
    Bytes pre;
    if (!m_keys.decrypt(secret, &pre) || pre.size() != 48) return fail("the game's secret does not decrypt");
    auto spread = [](const Bytes& k, const Bytes& a, const Bytes& b, int parts) {
        Bytes out;
        for (int i = 0; i < parts; i++) {
            Bytes in((size_t)i + 1, (uint8_t)('A' + i));
            add(in, k), add(in, a), add(in, b);
            Bytes outer = k;
            add(outer, sha1(in));
            add(out, md5(outer));
        }
        return out;
    };
    m_master = spread(pre, m_client_random, m_server_random, 3);
    const Bytes keys = spread(m_master, m_server_random, m_client_random, 6);
    const size_t h = m_sha ? 20 : 16;
    auto part = [&](size_t from, size_t n) { return Bytes(keys.begin() + (ptrdiff_t)from, keys.begin() + (ptrdiff_t)(from + n)); };
    m_mac_in = part(0, h), m_mac_out = part(h, h);
    m_rc_in = Rc4(part(2 * h, 16)), m_rc_out = Rc4(part(2 * h + 16, 16));
    add(m_said, m);
    m_step = Step::Cipher;
}

void Ssl3::send(const std::string& plain) {
    if (open()) out(23, (const uint8_t*)plain.data(), plain.size());
}

void Ssl3::close() {
    if (!open()) return;
    const uint8_t bye[2] = {1, 0};
    out(21, bye, 2);
    m_step = Step::Closed;
}

Bytes Ssl3::take_out() { return std::exchange(m_out, {}); }
std::string Ssl3::take_plain() { return std::exchange(m_plain, {}); }

// --- the sign-in and the download -----------------------------------------------------------

bool gen5_gift_ok(const Bytes& f) {
    if (f.size() != kGen5GiftSize) return false;
    const uint16_t sum = (uint16_t)(f[0x2CE] | f[0x2CF] << 8);
    return gen45::crc16(f.data(), 0x2CE) == sum && gen5_gift_games(f) != 0 && gen5_gift_card(f) != 0;
}

uint32_t gen5_gift_games(const Bytes& f) {
    return f.size() < 0xD0 ? 0 : (uint32_t)f[0xCC] | (uint32_t)f[0xCD] << 8 | (uint32_t)f[0xCE] << 16 | (uint32_t)f[0xCF] << 24;
}

int gen5_gift_card(const Bytes& f) { return f.size() < 0xB2 ? 0 : f[0xB0] | f[0xB1] << 8; }

// A Pokémon as Gen 4 stores it: 8 bytes in the clear, four blocks of 32 in an order its first word picks,
// masked from its check sum, then the party's part, masked from that word.
namespace {
void gen4_mask(uint8_t* b, size_t size, uint32_t x) {
    for (size_t i = 0; i < size; i += 2) {
        x = x * 0x41C64E6Du + 0x6073u;
        b[i] ^= (uint8_t)(x >> 16);
        b[i + 1] ^= (uint8_t)(x >> 24);
    }
}
} // namespace

Bytes gen4_gift(const Bytes& card) {
    constexpr size_t kPage = 0x104, kHead = 80, kPokemon = 8, kBlocks = 128, kPokemonSize = 236;
    if (card.size() != kGen4CardSize) return {};
    const int kind = card[0] | card[1] << 8;
    if (kind < 1 || kind > 15 || (card[0x150] | card[0x151] << 8) == 0) return {};
    Bytes c = card;
    if (kind == 1 || kind == 2 || kind == 13) { // a Pokémon, an egg, a film's Pokémon
        uint8_t* p = &c[kPokemon];
        const auto sum_of = [](const uint8_t* b) {
            uint16_t sum = 0;
            for (size_t i = 0; i < kBlocks; i += 2) sum = (uint16_t)(sum + (b[i] | b[i + 1] << 8));
            return sum;
        };
        const uint16_t sum = (uint16_t)(p[6] | p[7] << 8);
        if (sum_of(p + 8) == sum) {
            const uint32_t word = (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
            std::array<int, 4> order{0, 1, 2, 3};
            for (unsigned i = (word >> 13 & 31) % 24; i; i--) std::next_permutation(order.begin(), order.end());
            const Bytes plain(p + 8, p + 8 + kBlocks);
            for (size_t i = 0; i < 4; i++) std::copy_n(plain.begin() + order[i] * 32, 32, p + 8 + i * 32);
            gen4_mask(p + 8, kBlocks, sum);
            gen4_mask(p + 8 + kBlocks, kPokemonSize - 8 - kBlocks, word);
        } else { // scrambled already, or not a Pokémon
            Bytes plain(p + 8, p + 8 + kBlocks);
            gen4_mask(plain.data(), plain.size(), sum);
            if (sum_of(plain.data()) != sum) return {};
        }
    }
    Bytes out(c.begin() + kPage, c.begin() + kPage + kHead);
    out.insert(out.end(), c.begin(), c.end());
    return out;
}

Bytes served_gift(const Bytes& file) { return gen5_gift_ok(file) ? file : gen4_gift(file); }

int served_card(const Bytes& served) {
    return served.size() == kGen4GiftSize ? served[0x4C] | served[0x4D] << 8 : gen5_gift_card(served);
}

int take_request(std::string& buffer, Request* out) {
    const size_t head = buffer.find("\r\n\r\n");
    if (head == std::string::npos) return buffer.size() > kMostRequest ? -1 : 0;
    Request r;
    size_t line_end = buffer.find("\r\n"), length = 0;
    const std::string first = buffer.substr(0, line_end);
    const size_t a = first.find(' '), b = a == std::string::npos ? a : first.find(' ', a + 1);
    if (b == std::string::npos) return -1;
    r.method = first.substr(0, a);
    r.path = first.substr(a + 1, b - a - 1);
    while (line_end < head) {
        const size_t from = line_end + 2;
        line_end = std::min(buffer.find("\r\n", from), head);
        const std::string l = buffer.substr(from, line_end - from);
        const size_t colon = l.find(':');
        if (colon == std::string::npos) continue;
        const std::string name = lower(l.substr(0, colon));
        const size_t v = l.find_first_not_of(" \t", colon + 1);
        const std::string value = v == std::string::npos ? "" : l.substr(v);
        if (name == "host") r.host = lower(value);
        if (name == "content-length") {
            if (value.empty() || value.size() > 6 || value.find_first_not_of("0123456789") != std::string::npos) return -1;
            length = (size_t)std::stoul(value);
        }
    }
    if (length > kMostRequest) return -1;
    if (buffer.size() < head + 4 + length) return 0;
    const std::string body = buffer.substr(head + 4, length);
    buffer.erase(0, head + 4 + length);
    for (size_t at = 0; at < body.size();) {
        const size_t end = std::min(body.find('&', at), body.size());
        const std::string kv = body.substr(at, end - at);
        at = end + 1;
        const size_t eq = kv.find('=');
        if (eq == std::string::npos) continue;
        const Bytes v = base64_decode(url_decode(kv.substr(eq + 1)));
        r.fields[kv.substr(0, eq)] = std::string(v.begin(), v.end());
    }
    *out = std::move(r);
    return 1;
}

bool fetches_gift(const Request& r, const Offer& offer) {
    return r.path == "/download" && lower(field(r, "action")) == "contents" && field(r, "contents") == offer.name;
}

std::string answer(const Request& r, const Offer& offer, const std::string& now, const std::string& token) {
    std::string body = "ok", type = "text/plain", more;
    const std::string action = lower(field(r, "action"));
    if (r.path == "/ac") {
        std::vector<std::pair<std::string, std::string>> f{{"retry", "0"}, {"datetime", now}, {"locator", "gamespy.com"}};
        if (action == "acctcreate") {
            f.push_back({"returncd", "002"});
            f.push_back({"userid", "0000000000123"});
        } else if (action == "login") {
            f.push_back({"returncd", "001"});
            f.push_back({"challenge", "A1B2C3D4"});
            f.push_back({"token", "NDS" + token});
        } else if (action == "svcloc") {
            f.push_back({"returncd", "007"});
            f.push_back({"statusdata", "Y"});
            f.push_back({"svchost", kServerName}); // the name in the certificate
            f.push_back({"servicetoken", "NDS" + token});
        }
        body.clear();
        for (const auto& [k, v] : f) body += (body.empty() ? "" : "&") + k + "=" + base64_field(v);
        body += "\r\n";
    } else if (r.path == "/download") {
        more = "X-DLS-Host: http://127.0.0.1/\r\n";
        if (action == "count") body = "1";
        else if (action == "list") {
            // Gen 5 lists what a file is and the games it is for; Gen 4 only its name and size.
            char mask[16] = "";
            const bool gen4 = offer.file.size() == kGen4GiftSize;
            if (!gen4) std::snprintf(mask, sizeof mask, "%08X", (unsigned)gen5_gift_games(offer.file));
            body = offer.name + "\t\t" + (gen4 ? "" : field(r, "attr1")) + "\t" + mask + "\t\t" + std::to_string(offer.file.size()) + "\r\n";
        } else if (action == "contents") {
            type = "application/x-dsdl";
            more += "Content-Disposition: attachment; filename=\"" + offer.name + "\"\r\n";
            body = fetches_gift(r, offer) ? std::string(offer.file.begin(), offer.file.end()) : std::string();
        }
    }
    return "HTTP/1.1 200 OK\r\nContent-Type: " + type + "\r\nNODE: wifiappe1\r\n" + more + "Content-Length: " + std::to_string(body.size()) +
           "\r\nConnection: close\r\n\r\n" + body;
}

// --- the friend service ---------------------------------------------------------------------

namespace {
constexpr const char* kServerChallenge = "ABCDEFGHIJ";
constexpr const char* kNick = "1vcqlaudIRAJ";
constexpr const char* kEnd = "\\final\\";
} // namespace

std::string Profile::hello() const { return std::string("\\lc\\1\\challenge\\") + kServerChallenge + "\\id\\1" + kEnd; }

std::string Profile::feed(const std::string& data) {
    m_buffer += data;
    if (m_buffer.size() > kMostRequest) {
        m_ended = true;
        return {};
    }
    std::string out;
    for (size_t end; !m_ended && (end = m_buffer.find(kEnd)) != std::string::npos;) {
        const std::string m = m_buffer.substr(0, end);
        m_buffer.erase(0, end + std::strlen(kEnd));
        // \name\value\name\value...
        std::vector<std::string> parts;
        for (size_t at = m.find('\\'); at != std::string::npos;) {
            const size_t next = m.find('\\', at + 1);
            parts.push_back(m.substr(at + 1, next == std::string::npos ? next : next - at - 1));
            at = next;
        }
        if (parts.empty()) continue;
        std::map<std::string, std::string> f;
        for (size_t i = 0; i + 1 < parts.size(); i += 2) f[parts[i]] = parts[i + 1];
        const std::string& what = parts[0];
        auto id = [&](const char* otherwise) { return f["id"].empty() ? std::string(otherwise) : f["id"]; };
        if (what == "login") {
            const std::string h = md5_hex("A1B2C3D4");
            const std::string proof = md5_hex(h + std::string(48, ' ') + f["authtoken"] + kServerChallenge + f["challenge"] + h);
            out += "\\lc\\2\\sesskey\\11223344\\proof\\" + proof + "\\userid\\123\\profileid\\1001\\uniquenick\\" + kNick + "\\lt\\" +
                   std::string(22, 'A') + "__\\id\\" + id("1") + kEnd;
        } else if (what == "getprofile") {
            std::string names;
            for (const auto& [k, v] : m_names) names += "\\" + k + "\\" + v;
            out += "\\pi\\\\profileid\\" + (f["profileid"].empty() ? "1001" : f["profileid"]) + "\\nick\\" + kNick + "\\userid\\123\\email\\" + kNick +
                   "@nds\\sig\\" + std::string(32, 'a') + "\\uniquenick\\" + kNick + "\\pid\\11" + names +
                   "\\lon\\0.000000\\lat\\0.000000\\loc\\\\id\\" + id("2") + kEnd;
        } else if (what == "updatepro") {
            for (const char* k : {"firstname", "lastname"})
                if (f.count(k)) m_names[k] = f[k];
        } else if (what == "ka") {
            out += std::string("\\ka\\") + kEnd;
        } else if (what == "logout") {
            m_ended = true;
        }
    }
    return out;
}

// --- certificates ---------------------------------------------------------------------------

namespace {

struct Der {
    uint8_t tag = 0;
    const uint8_t* at = nullptr; // from the tag on
    const uint8_t* body = nullptr;
    size_t size = 0;
};

// Takes one value off [p, end).
bool der(const uint8_t*& p, const uint8_t* end, Der* out) {
    if (end - p < 2) return false;
    out->at = p;
    out->tag = p[0];
    size_t n = p[1];
    p += 2;
    if (n & 0x80) {
        const size_t k = n & 0x7F;
        if (k == 0 || k > 3 || (size_t)(end - p) < k) return false;
        n = be(p, (int)k);
        p += k;
    }
    if ((size_t)(end - p) < n) return false;
    out->body = p;
    out->size = n;
    p += n;
    return true;
}
bool der(const uint8_t*& p, const uint8_t* end, uint8_t tag, Der* out) { return der(p, end, out) && out->tag == tag; }

Bytes integer(const Der& d) {
    size_t i = 0;
    while (i < d.size && d.body[i] == 0) i++;
    return Bytes(d.body + i, d.body + d.size);
}

Bytes wrap(uint8_t tag, const Bytes& body) {
    Bytes b{tag};
    if (body.size() < 0x80) b.push_back((uint8_t)body.size());
    else if (body.size() < 0x100) add(b, {0x81, (uint8_t)body.size()});
    else {
        b.push_back(0x82);
        put(b, body.size(), 2);
    }
    add(b, body);
    return b;
}
Bytes number(const Bytes& v) {
    Bytes b;
    if (v.empty() || (v[0] & 0x80)) b.push_back(0);
    add(b, v);
    return wrap(0x02, b);
}
Bytes join(std::initializer_list<Bytes> parts) {
    Bytes b;
    for (const Bytes& p : parts) add(b, p);
    return b;
}
Bytes text(uint8_t tag, const std::string& s) { return wrap(tag, Bytes(s.begin(), s.end())); }

const Bytes kRsa{0x30, 0x0D, 0x06, 0x09, 0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x01, 0x01, 0x05, 0x00};     // rsaEncryption
const Bytes kSha1Rsa{0x30, 0x0D, 0x06, 0x09, 0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x01, 0x05, 0x05, 0x00}; // sha1WithRSAEncryption
const Bytes kCommonName{0x55, 0x04, 0x03};

// The bytes of the PEM block with one of these names, or the file itself when it is DER.
Bytes pem_or_der(const Bytes& file, std::initializer_list<const char*> names) {
    if (!file.empty() && file[0] == 0x30) return file;
    const std::string s(file.begin(), file.end());
    for (const char* name : names) {
        const std::string begin = std::string("-----BEGIN ") + name + "-----", end = std::string("-----END ") + name + "-----";
        const size_t a = s.find(begin), b = a == std::string::npos ? a : s.find(end, a);
        if (b == std::string::npos) continue;
        const std::string inner = s.substr(a + begin.size(), b - a - begin.size());
        if (inner.find(':') != std::string::npos) return {}; // "Proc-Type: 4,ENCRYPTED"
        return base64_decode(inner);
    }
    return {};
}

} // namespace

bool key_is_encrypted(const Bytes& file) {
    const std::string s(file.begin(), file.end());
    return s.find("ENCRYPTED") != std::string::npos;
}

bool parse_private_key(const Bytes& file, RsaKey* out) {
    if (file.size() > kMostRequest) return false;
    Bytes b = pem_or_der(file, {"RSA PRIVATE KEY", "PRIVATE KEY"});
    for (int depth = 0; depth < 2; depth++) {
        const uint8_t *p = b.data(), *end = p + b.size();
        Der seq, d;
        if (!der(p, end, 0x30, &seq)) return false;
        p = seq.body, end = p + seq.size;
        if (!der(p, end, 0x02, &d)) return false; // the version
        const uint8_t* first = p;
        if (!der(p, end, &d)) return false;
        if (d.tag == 0x30) { // "PRIVATE KEY": the kind of key, then the RSA key itself
            const Bytes kind(d.at, d.body + d.size);
            Der inner;
            if (kind != kRsa || !der(p, end, 0x04, &inner)) return false;
            b = Bytes(inner.body, inner.body + inner.size);
            continue;
        }
        p = first;
        RsaKey k;
        for (Bytes* v : {&k.n, &k.e, &k.d, &k.p, &k.q}) {
            if (!der(p, end, 0x02, &d)) return false;
            *v = integer(d);
            if (v->empty()) return false;
        }
        if (k.n.size() < 64 || k.n.size() > 512) return false;
        *out = std::move(k);
        return true;
    }
    return false;
}

bool parse_certificate(const Bytes& file, Certificate* out) {
    if (file.size() > kMostRequest) return false;
    const Bytes b = pem_or_der(file, {"CERTIFICATE"});
    const uint8_t *p = b.data(), *end = p + b.size();
    Der cert, tbs, d;
    if (!der(p, end, 0x30, &cert)) return false;
    Certificate c;
    c.der.assign(cert.at, cert.body + cert.size);
    p = cert.body, end = p + cert.size;
    if (!der(p, end, 0x30, &tbs)) return false;
    p = tbs.body, end = p + tbs.size;
    if (!der(p, end, &d)) return false;
    if (d.tag == 0xA0 && !der(p, end, &d)) return false;              // the version, then the serial number
    if (d.tag != 0x02 || !der(p, end, 0x30, &d) || !der(p, end, 0x30, &d) || !der(p, end, 0x30, &d)) return false; // algorithm, issuer, dates
    if (!der(p, end, 0x30, &d)) return false;                         // the subject
    c.subject.assign(d.at, d.body + d.size);
    for (const uint8_t *q = d.body, *qe = q + d.size; q < qe;) {
        Der set, pair, oid, value;
        if (!der(q, qe, 0x31, &set)) return false;
        const uint8_t* s = set.body;
        if (!der(s, set.body + set.size, 0x30, &pair)) return false;
        s = pair.body;
        if (!der(s, pair.body + pair.size, 0x06, &oid) || !der(s, pair.body + pair.size, &value)) return false;
        if (Bytes(oid.body, oid.body + oid.size) == kCommonName) c.common_name.assign(value.body, value.body + value.size);
    }
    Der info, bits, key;
    if (!der(p, end, 0x30, &info)) return false;
    p = info.body, end = p + info.size;
    if (!der(p, end, 0x30, &d) || !der(p, end, 0x03, &bits) || bits.size < 2 || bits.body[0] != 0) return false;
    p = bits.body + 1, end = bits.body + bits.size;
    if (!der(p, end, 0x30, &key)) return false;
    p = key.body, end = p + key.size;
    if (!der(p, end, 0x02, &d)) return false;
    c.n = integer(d);
    if (!der(p, end, 0x02, &d)) return false;
    c.e = integer(d);
    *out = std::move(c);
    return true;
}

Bytes make_certificate(const Bytes& n, const Bytes& e, const Certificate& issuer, const Bytes& serial,
                       const std::function<Bytes(const std::array<uint8_t, 20>& digest)>& sign) {
    const Bytes name = wrap(0x30, wrap(0x31, wrap(0x30, join({wrap(0x06, kCommonName), text(0x13, kServerName)}))));
    const Bytes dates = wrap(0x30, join({text(0x17, "000101000000Z"), text(0x17, "491231235959Z")}));
    Bytes key{0};
    add(key, wrap(0x30, join({number(n), number(e)})));
    const Bytes tbs = wrap(0x30, join({number(serial), kSha1Rsa, issuer.subject, dates, name, wrap(0x30, join({kRsa, wrap(0x03, key)}))}));
    platform::Sha1 h;
    h.update(tbs.data(), tbs.size());
    const Bytes signature = sign(h.finish());
    if (signature.empty()) return {};
    Bytes bits{0};
    add(bits, signature);
    return wrap(0x30, join({tbs, kSha1Rsa, wrap(0x03, bits)}));
}

} // namespace pv::app::wfc
