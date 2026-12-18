#include "Inflate.hpp"

#include <algorithm>

#include <array>
#include <cstring>
#include <functional>

namespace pv::platform {

namespace {

constexpr int kMaxBits = 15;
constexpr int kFastBits = 10;

struct Huffman {
    uint16_t count[kMaxBits + 1]{};
    uint16_t symbol[320]{};
    uint16_t fast[1 << kFastBits]{}; // (length << 9) | symbol for codes up to kFastBits long, 0: use the slow path
};

// Builds the decoding tables from code lengths. False when the lengths ask for more codes
// than exist. An incomplete set is allowed (a single distance code is valid DEFLATE).
bool build(Huffman& h, const uint8_t* lengths, int n) {
    std::memset(h.count, 0, sizeof h.count);
    std::memset(h.fast, 0, sizeof h.fast);
    for (int i = 0; i < n; i++) h.count[lengths[i]]++;
    h.count[0] = 0;
    int left = 1;
    for (int len = 1; len <= kMaxBits; len++) {
        left <<= 1;
        left -= h.count[len];
        if (left < 0) return false;
    }
    uint16_t offs[kMaxBits + 2]{};
    for (int len = 1; len <= kMaxBits; len++) offs[len + 1] = (uint16_t)(offs[len] + h.count[len]);
    for (int i = 0; i < n; i++)
        if (lengths[i]) h.symbol[offs[lengths[i]]++] = (uint16_t)i;
    // Canonical codes, shortest first; the stream holds them most significant bit first.
    int code = 0, index = 0;
    for (int len = 1; len <= kFastBits; len++) {
        for (int k = 0; k < h.count[len]; k++, code++, index++) {
            int rev = 0;
            for (int b = 0; b < len; b++) rev |= ((code >> b) & 1) << (len - 1 - b);
            for (int fill = rev; fill < (1 << kFastBits); fill += 1 << len)
                h.fast[fill] = (uint16_t)(len << 9 | h.symbol[index]);
        }
        code <<= 1;
    }
    return true;
}

constexpr uint16_t kLenBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr uint8_t kLenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr uint16_t kDistBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr uint8_t kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

// A head-only decode stops with this once its buffer is full.
const char* const kFull = "full";
// A streamed decode stops with this when its sink wants no more.
const char* const kStopped = "stopped";
// A streamed decode keeps the last 64 KiB in a ring (DEFLATE refers back at most 32 KiB) and hands
// them on 32 KiB at a time.
constexpr size_t kRing = 0x10000, kRingMask = kRing - 1, kChunk = 0x8000;

class Decoder {
public:
    Decoder(const uint8_t* in, size_t size, uint8_t* out, size_t out_size, bool head = false)
        : m_in(in), m_size(size), m_out(out), m_cap(out_size), m_head(head) {}
    // Streamed: the packed bytes are pulled from `pull` as they are needed, and at most `out_size`
    // unpacked bytes go to `sink` in order, through a ring of kRing bytes at `ring`.
    Decoder(const InflatePull* pull, uint8_t* ring, size_t out_size, const InflateSink* sink)
        : m_in(nullptr), m_size(0), m_out(ring), m_cap(out_size), m_head(false), m_pull(pull), m_sink(sink),
          m_inbuf(0x10000) {}

    // 0 ok, else the reason.
    const char* run(const std::atomic<bool>* cancel) {
        for (;;) {
            if (cancel && cancel->load()) return "cancelled";
            uint32_t last, type;
            if (!bits(1, &last) || !bits(2, &type)) return "the data ends early";
            const char* why = nullptr;
            if (type == 0) why = stored();
            else if (type == 1) why = fixed();
            else if (type == 2) why = dynamic();
            else why = "a block of an unknown type";
            if (why) return why;
            if (last) return nullptr;
        }
    }
    size_t written() const { return m_pos; }
    // Streamed: hands on what is left in the ring. False when the sink wants no more.
    bool finish() { return flush(m_pos - m_flushed); }

private:
    const uint8_t* m_in;
    size_t m_size, m_next = 0;
    uint8_t* m_out;
    size_t m_cap, m_pos = 0;
    bool m_head; // only the first m_cap bytes are wanted: a full buffer ends the decode
    const char* full() const { return m_head ? kFull : "more data than the file should have"; }
    uint64_t m_buf = 0;
    int m_have = 0;
    const InflatePull* m_pull = nullptr;
    const InflateSink* m_sink = nullptr; // set: streamed, m_out is the ring
    std::vector<uint8_t> m_inbuf;
    size_t m_flushed = 0; // streamed: bytes handed to the sink

    void refill() {
        while (m_have <= 56) {
            if (m_next >= m_size && !pull()) break;
            m_buf |= (uint64_t)m_in[m_next++] << m_have;
            m_have += 8;
        }
    }
    bool pull() {
        if (!m_pull) return false;
        m_size = (*m_pull)(m_inbuf.data(), m_inbuf.size());
        m_in = m_inbuf.data();
        m_next = 0;
        return m_size > 0;
    }
    // Streamed: hands `n` bytes of the ring on (in two pieces where they wrap).
    bool flush(size_t n) {
        while (n > 0) {
            const size_t at = m_flushed & kRingMask, piece = std::min(n, kRing - at);
            if (!(*m_sink)(m_out + at, piece)) return false;
            m_flushed += piece;
            n -= piece;
        }
        return true;
    }
    // Streamed: one byte, or `len` bytes from `d` back. 0 ok, else why the decode ends.
    const char* put(uint8_t b) {
        m_out[m_pos++ & kRingMask] = b;
        return m_pos - m_flushed >= kChunk && !flush(kChunk) ? kStopped : nullptr;
    }
    const char* copy_back(size_t d, size_t len) {
        if (d > kRing / 2) return "a distance before the start";
        for (size_t i = 0; i < len; i++, m_pos++) m_out[m_pos & kRingMask] = m_out[(m_pos - d) & kRingMask];
        return m_pos - m_flushed >= kChunk && !flush(kChunk) ? kStopped : nullptr;
    }
    bool bits(int n, uint32_t* v) {
        if (m_have < n) refill();
        if (m_have < n) return false;
        *v = n ? (uint32_t)(m_buf & ((1ull << n) - 1)) : 0;
        m_buf >>= n;
        m_have -= n;
        return true;
    }
    // -1 when the code is not valid or the data ends.
    int decode(const Huffman& h) {
        if (m_have < kMaxBits) refill();
        const uint16_t e = h.fast[m_buf & ((1u << kFastBits) - 1)];
        if (e && (e >> 9) <= m_have) {
            m_buf >>= e >> 9;
            m_have -= e >> 9;
            return e & 0x1FF;
        }
        int code = 0, first = 0, index = 0;
        for (int len = 1; len <= kMaxBits; len++) {
            uint32_t b;
            if (!bits(1, &b)) return -1;
            code |= (int)b;
            const int count = h.count[len];
            if (code - count < first) return h.symbol[index + (code - first)];
            index += count;
            first += count;
            first <<= 1;
            code <<= 1;
        }
        return -1;
    }
    const char* stored() {
        // To the next byte boundary, then LEN and its complement.
        const int skip = m_have % 8;
        m_buf >>= skip;
        m_have -= skip;
        uint32_t len, nlen;
        if (!bits(16, &len) || !bits(16, &nlen)) return "the data ends early";
        if ((len ^ 0xFFFF) != nlen) return "a stored block with a bad length";
        if (m_sink) { // byte by byte through the bit buffer, which pulls more as it runs dry
            if (len > m_cap - m_pos) return "more data than the file should have";
            for (; len > 0; len--) {
                uint32_t b;
                if (!bits(8, &b)) return "the data ends early";
                if (const char* why = put((uint8_t)b)) return why;
            }
            return nullptr;
        }
        // Bytes still in the bit buffer come first.
        while (len > 0 && m_have >= 8) {
            if (m_pos >= m_cap) return full();
            m_out[m_pos++] = (uint8_t)m_buf;
            m_buf >>= 8;
            m_have -= 8;
            len--;
        }
        if (m_head && len > m_cap - m_pos) {
            const size_t room = std::min<size_t>(m_cap - m_pos, m_size - m_next);
            std::memcpy(m_out + m_pos, m_in + m_next, room);
            m_pos += room;
            return m_pos == m_cap ? kFull : "the data ends early";
        }
        if (len > m_size - m_next) return "the data ends early";
        if (len > m_cap - m_pos) return "more data than the file should have";
        std::memcpy(m_out + m_pos, m_in + m_next, len);
        m_pos += len;
        m_next += len;
        return nullptr;
    }
    const char* codes(const Huffman& lit, const Huffman& dist) {
        for (;;) {
            int sym = decode(lit);
            if (sym < 0) return "a bad code";
            if (sym < 256) {
                if (m_pos >= m_cap) return full();
                if (!m_sink) m_out[m_pos++] = (uint8_t)sym;
                else if (const char* why = put((uint8_t)sym)) return why;
                continue;
            }
            if (sym == 256) return nullptr;
            sym -= 257;
            if (sym >= 29) return "a bad length code";
            uint32_t extra;
            if (!bits(kLenExtra[sym], &extra)) return "the data ends early";
            const size_t want = kLenBase[sym] + extra;
            const int ds = decode(dist);
            if (ds < 0 || ds >= 30) return "a bad distance code";
            if (!bits(kDistExtra[ds], &extra)) return "the data ends early";
            const size_t d = kDistBase[ds] + extra;
            if (d > m_pos) return "a distance before the start";
            if (m_sink) {
                if (want > m_cap - m_pos) return "more data than the file should have";
                if (const char* why = copy_back(d, want)) return why;
                continue;
            }
            size_t len = want;
            if (len > m_cap - m_pos) {
                if (!m_head) return "more data than the file should have";
                len = m_cap - m_pos; // the part that fits; the decode ends below
            }
            uint8_t* o = m_out + m_pos;
            const uint8_t* from = o - d;
            if (d >= len) std::memcpy(o, from, len);
            else
                for (size_t i = 0; i < len; i++) o[i] = from[i];
            m_pos += len;
            if (len < want) return kFull;
        }
    }
    const char* fixed() {
        static const std::array<Huffman, 2> tables = [] {
            std::array<Huffman, 2> t;
            uint8_t l[288];
            for (int i = 0; i < 144; i++) l[i] = 8;
            for (int i = 144; i < 256; i++) l[i] = 9;
            for (int i = 256; i < 280; i++) l[i] = 7;
            for (int i = 280; i < 288; i++) l[i] = 8;
            build(t[0], l, 288);
            for (int i = 0; i < 30; i++) l[i] = 5;
            build(t[1], l, 30);
            return t;
        }();
        return codes(tables[0], tables[1]);
    }
    const char* dynamic() {
        uint32_t hlit, hdist, hclen;
        if (!bits(5, &hlit) || !bits(5, &hdist) || !bits(4, &hclen)) return "the data ends early";
        const int nlen = (int)hlit + 257, ndist = (int)hdist + 1, ncode = (int)hclen + 4;
        if (nlen > 286 || ndist > 30) return "too many codes";
        static constexpr uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        uint8_t lengths[320] = {};
        for (int i = 0; i < ncode; i++) {
            uint32_t v;
            if (!bits(3, &v)) return "the data ends early";
            lengths[order[i]] = (uint8_t)v;
        }
        Huffman lencode, lit, dist;
        if (!build(lencode, lengths, 19)) return "bad code lengths";
        std::memset(lengths, 0, sizeof lengths);
        int i = 0;
        while (i < nlen + ndist) {
            const int sym = decode(lencode);
            if (sym < 0) return "a bad code length code";
            if (sym < 16) {
                lengths[i++] = (uint8_t)sym;
                continue;
            }
            uint8_t len = 0;
            uint32_t rep;
            if (sym == 16) {
                if (i == 0) return "a repeat with nothing before it";
                len = lengths[i - 1];
                if (!bits(2, &rep)) return "the data ends early";
                rep += 3;
            } else if (sym == 17) {
                if (!bits(3, &rep)) return "the data ends early";
                rep += 3;
            } else {
                if (!bits(7, &rep)) return "the data ends early";
                rep += 11;
            }
            if (i + (int)rep > nlen + ndist) return "too many code lengths";
            while (rep--) lengths[i++] = len;
        }
        if (lengths[256] == 0) return "no end-of-block code";
        if (!build(lit, lengths, nlen) || !build(dist, lengths + nlen, ndist)) return "bad code lengths";
        return codes(lit, dist);
    }
};

} // namespace

bool inflate_raw(const uint8_t* data, size_t size, size_t expected, std::vector<uint8_t>* out, std::string* err,
                 const std::atomic<bool>* cancel) {
    out->assign(expected, 0);
    Decoder d(data, size, out->data(), expected);
    const char* why = d.run(cancel);
    if (!why && d.written() != expected) why = "less data than the file should have";
    if (why) {
        out->clear();
        if (err) *err = why;
        return false;
    }
    return true;
}

bool inflate_head(const uint8_t* data, size_t size, size_t n, std::vector<uint8_t>* out, std::string* err) {
    out->assign(n, 0);
    Decoder d(data, size, out->data(), n, true);
    const char* why = d.run(nullptr);
    if (why == kFull) why = nullptr;
    if (why) {
        out->clear();
        if (err) *err = why;
        return false;
    }
    out->resize(d.written());
    return true;
}

bool inflate_stream(const InflatePull& pull, size_t max_out, const InflateSink& sink, std::string* err) {
    std::vector<uint8_t> ring(kRing);
    Decoder d(&pull, ring.data(), max_out, &sink);
    const char* why = d.run(nullptr);
    if (!why && !d.finish()) why = kStopped;
    if (why && why != kStopped) {
        if (err) *err = why;
        return false;
    }
    return true;
}

uint32_t crc32(const void* data, size_t size, uint32_t crc) {
    static const std::array<uint32_t, 256> table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    const uint8_t* p = (const uint8_t*)data;
    crc = ~crc;
    for (size_t i = 0; i < size; i++) crc = table[(crc ^ p[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

} // namespace pv::platform
