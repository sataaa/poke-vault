#include "Sha1.hpp"

#include <algorithm>
#include <cstring>

namespace pv::platform {

namespace {

inline uint32_t rotl(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }

} // namespace

Sha1::Sha1() : m_h{0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0} {}

void Sha1::block(const uint8_t* p) {
    uint32_t w[80];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 80; i++) w[i] = rotl(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = m_h[0], b = m_h[1], c = m_h[2], d = m_h[3], e = m_h[4];
    for (int i = 0; i < 80; i++) {
        uint32_t f, k;
        if (i < 20) f = (b & c) | (~b & d), k = 0x5A827999;
        else if (i < 40) f = b ^ c ^ d, k = 0x6ED9EBA1;
        else if (i < 60) f = (b & c) | (b & d) | (c & d), k = 0x8F1BBCDC;
        else f = b ^ c ^ d, k = 0xCA62C1D6;
        const uint32_t t = rotl(a, 5) + f + e + k + w[i];
        e = d, d = c, c = rotl(b, 30), b = a, a = t;
    }
    m_h[0] += a, m_h[1] += b, m_h[2] += c, m_h[3] += d, m_h[4] += e;
}

void Sha1::update(const void* data, size_t size) {
    const uint8_t* p = (const uint8_t*)data;
    m_total += size;
    if (m_buf_len) {
        const size_t take = std::min(size, 64 - m_buf_len);
        memcpy(m_buf + m_buf_len, p, take);
        m_buf_len += take, p += take, size -= take;
        if (m_buf_len < 64) return;
        block(m_buf);
        m_buf_len = 0;
    }
    for (; size >= 64; p += 64, size -= 64) block(p);
    memcpy(m_buf, p, size);
    m_buf_len = size;
}

std::array<uint8_t, 20> Sha1::finish() {
    const uint64_t bits = m_total * 8;
    const uint8_t one = 0x80, zero = 0;
    update(&one, 1);
    while (m_buf_len != 56) update(&zero, 1);
    uint8_t len[8];
    for (int i = 0; i < 8; i++) len[i] = (uint8_t)(bits >> (56 - 8 * i));
    update(len, 8);
    std::array<uint8_t, 20> out{};
    for (int i = 0; i < 5; i++)
        for (int j = 0; j < 4; j++) out[(size_t)i * 4 + j] = (uint8_t)(m_h[i] >> (24 - 8 * j));
    return out;
}

std::string Sha1::finish_hex() {
    static const char* hex = "0123456789abcdef";
    std::string s;
    for (uint8_t b : finish()) s += hex[b >> 4], s += hex[b & 15];
    return s;
}

std::string sha1_hex(const void* data, size_t size) {
    Sha1 h;
    h.update(data, size);
    return h.finish_hex();
}

} // namespace pv::platform
